// SPDX-License-Identifier: GPL-2.0-or-later
// HostProcessor: the plug-ins' audio path (buffering, Gain, Mix, bypass,
// mute, filter replacement and fault counting). HostFilter and the
// rest of the shared adapter contract are in host.cpp.
#include "convolver/host.hpp"
#include "denormals.hpp"
#include "engine_access.hpp"
#include "host_common.hpp"
#include "output_stage.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <mutex>
#include <new>
#include <numbers>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

namespace convolver {
using detail::clamp_gain_db;
using detail::clamp_mix;
using detail::clamp_width;
using detail::gain_from_db;
// PLUG-17: HostProcessor's transitions last the same time at every sample
// rate. Gain, mix, bypass and mute ramp linearly for 64 frames' worth at
// 48 kHz (1.33 ms), and a replacement, once it has waited (EDGE-4), fades in
// for 256 frames' worth (5.33 ms), so 48 kHz plays exactly as the fixed frame
// counts did (PLUG-16).
namespace {
constexpr int reference_rate = 48000;
constexpr std::size_t setting_ramp_at_reference = 64;
constexpr std::size_t crossfade_at_reference = 256;
// EDGE-4 (jrp, 26 December 2026): a replacement hears the music silently for
// its declared tail, at most this long, while the filter before plays on, so
// that it fades in with the sound it depends on.
constexpr std::size_t longest_wait_seconds = 3;
// Frames at `rate` lasting as long as `frames` at the reference rate, to the
// nearest frame and at least 1.
constexpr std::size_t frames_at(int rate, std::size_t frames) noexcept {
    if (rate <= 0)
        return frames; // The engine refuses the rate anyway.
    const auto scaled = (static_cast<std::uint64_t>(rate) * frames + reference_rate / 2) /
                        static_cast<std::uint64_t>(reference_rate);
    return std::max<std::size_t>(1, static_cast<std::size_t>(scaled));
}
static_assert(frames_at(48000, 64) == 64 && frames_at(48000, 256) == 256);
static_assert(frames_at(44100, 64) == 59 && frames_at(96000, 256) == 512);
static_assert(frames_at(8000, 64) == 11 && frames_at(768000, 256) == 4096);
// PERF-56: the most frames the scratch buffers hold. A longer callback is
// processed in chunks of this many, so the scratch does not grow with the
// host's largest block (up to max_block_frames).
constexpr std::size_t process_chunk = 1024;
// PERF-55: each processor's number for detail::EngineAccess::stagger_schedule, so that
// instances playing together do their largest work in different callbacks.
// A processor takes the lowest number no other living processor holds, so a
// lone instance is number 0, unshifted, and plays as the command line does;
// the second living one is 1, and so on. One bit each for the first 64,
// then numbers counting up from 64.
std::atomic<std::uint64_t> living{0}, beyond{64};
struct Instance {
    std::uint64_t number;
    Instance() noexcept : number(take()) {}
    ~Instance() {
        if (number < 64)
            living.fetch_and(~(std::uint64_t{1} << number), std::memory_order_acq_rel);
    }
    Instance(const Instance&) = delete;
    Instance& operator=(const Instance&) = delete;
    static std::uint64_t take() noexcept {
        auto bits = living.load(std::memory_order_relaxed);
        while (~bits) {
            const auto free = static_cast<std::uint64_t>(std::countr_one(bits));
            if (living.compare_exchange_weak(bits, bits | (std::uint64_t{1} << free),
                                             std::memory_order_acq_rel, std::memory_order_relaxed))
                return free;
        }
        return beyond.fetch_add(1, std::memory_order_relaxed);
    }
};
} // namespace
// PERF-50: frees the filters the processors' audio threads retire (a
// replaced filter once its crossfade ends), off the audio thread and
// without waiting for a control call, so a replaced engine does not stay
// allocated until the host saves or another filter loads. One thread for
// the loaded library: a publication made while audio plays starts it, it
// looks every `period` while any processor still has a filter to retire,
// and then it returns, so a library loaded and closed many times (as
// lv2.lifecycle does) seldom pays for it. The last living processor joins
// it, so no thread outlives the library, and a close waits at most for one
// pass of freeing, never for a queued request (#424 made LV2's close wait
// for one). If the thread cannot start, the control side's collect() calls
// still free them, as before.
class HostProcessor::Reclaimer {
  public:
    // Built in static storage and never destroyed, so a processor destroyed
    // after static destruction (by a later exit handler) still finds it; the
    // closer's destructor, at the point of exit or unload where a static
    // reclaimer's would run, ends the thread for good and frees what the
    // reclaimer allocated, so unloading the library leaks nothing.
    static Reclaimer& shared() noexcept {
        alignas(Reclaimer) static std::array<std::byte, sizeof(Reclaimer)> storage;
        static Reclaimer* const reclaimer = ::new (static_cast<void*>(storage.data())) Reclaimer;
        static const Closer closer{*reclaimer};
        return *reclaimer;
    }
    Reclaimer(const Reclaimer&) = delete;
    Reclaimer& operator=(const Reclaimer&) = delete;
    // Control side, at construction and destruction.
    void enter() noexcept {
        const std::lock_guard lock(mutex_);
        ++living_;
    }
    void leave(const Impl* impl) noexcept {
        std::unique_lock lock(mutex_);
        std::erase(watched_, impl);
        if (--living_ == 0)
            stop(lock);
    }
    // Control side, after a publication: `impl` has a filter to retire.
    void watch(Impl* impl) noexcept {
        const std::lock_guard lock(mutex_);
        if (closed_) // At exit: collect() still frees it.
            return;
        if (std::ranges::find(watched_, impl) == watched_.end()) {
            try {
                watched_.push_back(impl);
            } catch (...) { // Out of memory: collect() still frees it.
                return;
            }
        }
        start();
    }

  private:
    struct Closer {
        Reclaimer& reclaimer;
        ~Closer() {
            reclaimer.close();
        }
    };
    Reclaimer() = default;
    static constexpr std::chrono::milliseconds period{25};
    void run() noexcept;
    // At exit or unload, with processors perhaps still alive and watched:
    // nothing is watched or started again, and the thread is waited for,
    // except on Windows.
    void close() noexcept {
#if defined(_WIN32) && defined(_MSC_VER)
        // At process exit Windows has already ended every other thread, the
        // reclaimer perhaps while it held the lock, which then never frees.
        std::unique_lock lock(mutex_, std::try_to_lock);
        if (!lock.owns_lock())
            return;
        closed_ = true;
        std::vector<Impl*>().swap(watched_);
        // ROBUST-20: never waited for here. The Microsoft C runtime's thread
        // start (_beginthreadex, under the std::thread of MSVC and clang-cl)
        // holds this library until the
        // thread's function returns, so a host's FreeLibrary with a leaked,
        // watched processor leaves it loaded rather than unloading it here
        // (vst3.unload). This runs, under the loader lock, only once that
        // function has returned: at exit, where the thread has ended; on the
        // thread itself, as it lets the library go, where a join would throw
        // and end the host; or on another thread while it ends, where a join
        // would wait for the loader lock this thread holds.
        stopping_ = true;
        if (worker_.joinable())
            worker_.detach();
#else
#ifdef _WIN32
        // A MinGW build (winpthreads), which no package uses: nothing holds
        // the library while the thread runs, so it is waited for, as before
        // ROBUST-20, rather than left running code that unloads.
        std::unique_lock lock(mutex_, std::try_to_lock);
        if (!lock.owns_lock())
            return;
#else
        std::unique_lock lock(mutex_);
#endif
        closed_ = true;
#ifndef _WIN32
        // ROBUST-21: a processor's leave() may be joining the thread outside
        // the lock (stop()); this waits until it has ended (closed_ first,
        // so the joiner does not start another).
        joined_.wait(lock, [this] { return !joining_; });
#endif
        std::vector<Impl*>().swap(watched_);
        stop(lock);
#endif
    }
    // Under the lock: a thread for the watched processors, unless one runs.
    void start() noexcept {
        if (running_ || joining_)
            return;
        // A thread that ran out of work has returned, or is returning
        // without the lock, so joining it here takes no time.
        if (worker_.joinable())
            worker_.join();
        try {
            worker_ = std::thread([this] { run(); });
            running_ = true;
        } catch (...) { // No thread (or no memory): collect() still frees them.
            watched_.clear();
        }
    }
    // Under the lock: ends the thread and waits for it (outside the lock,
    // as it takes the lock to see `stopping_`).
    void stop(std::unique_lock<std::mutex>& lock) noexcept {
        if (!worker_.joinable())
            return;
        stopping_ = true;
        wake_.notify_one();
        // FFT-11: move construction here led to std::terminate at shutdown
        // with MSVC 19.52 on ARM64. Swap leaves worker_ empty under the lock.
        std::thread worker;
        worker.swap(worker_);
        joining_ = true;
        lock.unlock();
        worker.join();
        lock.lock();
        joining_ = false;
        joined_.notify_all();
        stopping_ = false;
        // A processor built meanwhile may have asked for it.
        if (!watched_.empty() && !closed_)
            start();
    }
    std::mutex mutex_;
    std::condition_variable wake_, joined_;
    std::vector<Impl*> watched_;
    std::size_t living_ = 0;
    // The thread has work or is waking for it; once nothing is watched it
    // returns, so the last processor to go seldom has to wait for it.
    bool stopping_ = false, running_ = false, closed_ = false;
    bool joining_ = false; // stop() waits for the thread outside the lock.
    std::thread worker_;
};
struct HostProcessor::Impl {
    // More silence than any wait: before the first frame.
    static constexpr std::size_t all_silent = std::numeric_limits<std::size_t>::max() / 2;
    static std::size_t longest_wait(int at_rate) noexcept {
        return longest_wait_seconds * static_cast<std::size_t>(at_rate);
    }
    struct Prepared {
        Engine engine;
        // Whether this filter has a dry signal (input c to output c), as
        // HostPlayback says: decided by HostFilter, never from the counts here.
        bool dry;
        bool unfiltered; // EDGE-20: HostPlayback::unfiltered.
        // PLUG-10: the linear gain each GainMode plays for this filter (Set's
        // entry unused), as applied_gain_db() gives it; 0 (silence) where
        // there is none. Why there is none stays on the control side, in
        // FilterGains. Atomic, as update_gains() changes them while the
        // filter plays.
        std::array<std::atomic<float>, gain_mode_count> figure{1.f, 1.f, 1.f};
        Prepared* next_retired = nullptr;
        std::uint64_t number = 0; // Publications are numbered from 1, in order.
        // EDGE-4: which of the pair it is, and another handed over with it.
        std::size_t slot = 0;
        Prepared* with = nullptr;
        // The slot to play from here on, with its request's number (`choice`),
        // when the publication chooses one.
        std::uint64_t chooses = 0;
        // EDGE-4: how much of its tail it hears before it fades in when it
        // replaces what plays, after the Latency block whose output it has not
        // made yet (wait_for()); beside what plays it hears all of `tail`.
        std::size_t wait, tail;
        // Audio thread: how much of that is left.
        std::size_t left = 0;
        // EDGE-4: No filter as a side of a comparison (HostPlayback::plain).
        bool plain;
        // HostPlayback::level_db, 0 when the filter has none and is not
        // matched, and offset_db, as factors.
        std::atomic<float> loudness, offset;
        // EDGE-4: the settings that came with it (HostPlayback::settings).
        std::optional<HostSettings> settings;
        bool unknown_settings; // HostPlayback::unknown_settings.
        bool at_once;          // HostPlayback::at_once.
        bool apart;            // HostPlayback::apart.
        // EDGE-14: what Match loudness multiplies Gain by in Manual mode.
        std::atomic<float> match_loudness{1};
        // EDGE-26: whether Width acts on it: two inputs, two outputs and a dry
        // signal, so that each output is its own input's.
        bool widens;
        // PLUG-23: the engine has the filter's inputs; when the host has
        // more, process() gives it only the filter's (PERF-56: no widened
        // copy of the configuration).
        // PERF-55: the engines of one slot have the same stagger.
        // `c`: the filter of `p` as it plays (with_played()).
        Prepared(const Configuration& c, const HostPlayback& p, std::size_t block,
                 std::uint64_t instance)
            : engine(c, block), dry(p.dry), unfiltered(p.unfiltered),
              wait(p.at_once ? 0 : std::min(engine.tail_frames(), longest_wait(c.sample_rate))),
              tail(engine.tail_frames()), plain(p.plain), settings(p.settings),
              unknown_settings(p.unknown_settings), at_once(p.at_once), apart(p.apart),
              widens(p.dry && !p.unfiltered && !p.plain && c.input_channels == 2 &&
                     c.output_channels == 2) {
            if (const auto hook = preparing_filter_for_tests)
                hook();
            detail::EngineAccess::stagger_schedule(engine, instance);
            set_gains(p.gains);
            set_level(p.level_db, p.offset_db);
        }
        void set_level(const std::optional<double>& level_db, double offset_db) noexcept {
            loudness.store(level_db ? gain_from_db(*level_db) : 0.f, std::memory_order_release);
            offset.store(gain_from_db(offset_db), std::memory_order_release);
        }
        bool has_level(const std::optional<double>& level_db, double offset_db) const noexcept {
            return loudness.load(std::memory_order_relaxed) ==
                       (level_db ? gain_from_db(*level_db) : 0.f) &&
                   offset.load(std::memory_order_relaxed) == gain_from_db(offset_db);
        }
        // Control thread; the audio thread reads them (relaxed: each figure
        // stands alone, and the ramp hides when it is seen).
        void set_gains(const FilterGains& gains) noexcept {
            const auto place = [&](GainMode which, const std::optional<double>& gain_db) {
                const auto i = static_cast<std::size_t>(which);
                figure[i].store(gain_db ? gain_from_db(*gain_db) : 0.f, std::memory_order_relaxed);
            };
            place(GainMode::estimate, gains.estimate_db);
            place(GainMode::no_clipping, gains.no_clipping_db);
            match_loudness.store(gain_from_db(match_loudness_db(gains)), std::memory_order_relaxed);
        }
    };
    static_assert(std::atomic<float>::is_always_lock_free);
    static_assert(std::atomic<Prepared*>::is_always_lock_free);
    static_assert(std::atomic<std::size_t>::is_always_lock_free);
    static_assert(std::atomic<std::uint64_t>::is_always_lock_free);
    const int rate;
    const std::size_t inputs, outputs;
    std::atomic<std::size_t> maximum{0};
    const std::size_t chunk, block;
    // EDGE-13: HostProcessor::filter_delay_frames(), and how late the dry
    // signal is with the Latency. `latest_delay`, on the control side, is what
    // the newest playback has to report (reports_delay).
    std::size_t latest_delay;
    const std::size_t own_delay, dry_line = block + own_delay;
    const Instance instance; // PERF-55.
    // PLUG-17: the ramps' and the crossfade's lengths at this rate.
    const std::size_t setting_ramp = frames_at(rate, setting_ramp_at_reference);
    const std::size_t crossfade = frames_at(rate, crossfade_at_reference);
    // Audio thread. EDGE-4: the filters of a comparison, both running (one
    // alone without a comparison); `current`, one of them, plays or takes over
    // next. `previous` plays on while `current` waits and fades out as it
    // fades in: the other of the pair, which stays, or one replaced or
    // removed, which is then retired.
    std::array<Prepared*, 2> slots{};
    Prepared* current = nullptr;
    Prepared* previous = nullptr;
    // The newest publication taken, and the newest taken when no filter was on
    // its way out: what came with a later one waits for that to go.
    std::uint64_t taken = 0, alone = 0;
    // The request for a slot followed last: its number, and in the lowest bit
    // the slot.
    std::uint64_t chosen = 0;
    // The newest request: select(), or one a publication brings
    // (Prepared::chooses), which the audio thread follows only from there.
    std::atomic<std::uint64_t> choice{0};
    static constexpr std::uint64_t brought_choice = 2, first_choice = 4;
    static std::uint64_t number_of(std::uint64_t request) noexcept {
        return request / first_choice;
    }
    // Control side: remove() empties the slot of what was published before
    // this number, and which slots are then filled, a bit each.
    std::array<std::atomic<std::uint64_t>, 2> removed_below{};
    std::atomic<unsigned> filled{1};
    // Odd while the control side holds what it took back from `pending`
    // (take_back()), until the rest of it is pending again.
    std::atomic<std::uint64_t> handing{0};
    // HostProcessor::set_match_levels().
    std::atomic<bool> matching{false};
    // Control side: the filter each slot was given last. Only the control
    // side publishes and removes, and a filter is retired only after one of
    // the two, so these are alive for update_gains().
    std::array<Prepared*, 2> latest{};
    // Control side: the last publication of a session the host opened.
    std::uint64_t opened = 0;
    std::atomic<Prepared*> pending{nullptr}, retired{nullptr};
    // PLUG-119: the publication that brings a new Gain mode, `brought_mode`
    // (bring_gain_mode()). One that replaces it while it waits has a higher
    // number, and brings the mode instead.
    std::atomic<std::uint64_t> mode_waits_for{0};
    // PERF-50: publications publish() replaced while still pending (the
    // control side writes), and filters retired (whoever retires them).
    // Every other one, and the filter the processor was built with, is retired
    // exactly once when it is replaced or removed, so those that are neither
    // retired nor dropped are the `filled` slots once nothing is to come.
    std::atomic<std::uint64_t> dropped{0}, retirements{0};
    // Whether nothing more will be retired and what was retired has been
    // freed. `dropped` before `published`, which publish() counts first, so
    // a publication in progress only makes it later.
    bool settled() const noexcept {
        const auto lost = dropped.load(std::memory_order_acquire);
        const auto made = published.load(std::memory_order_acquire);
        return retirements.load(std::memory_order_acquire) + lost +
                       static_cast<unsigned>(
                           std::popcount(filled.load(std::memory_order_acquire))) ==
                   made + 1 &&
               !retired.load(std::memory_order_acquire);
    }
    std::atomic<std::size_t> tail{0};
    std::atomic<std::uint64_t> published{0}; // Publications so far (control writes).
    // DIAG-1: HostFaults, counted by the audio thread and read anywhere.
    std::atomic<std::uint64_t> rejected_input{0}, output_overflow{0}, invalid_call{0};
    // The fault total at the last clear_faults() (control writes), and at the
    // last fault_signalled() (audio thread writes).
    std::atomic<std::uint64_t> faults_cleared{0}, faults_signalled{0};
    std::uint64_t fault_total() const noexcept {
        return rejected_input.load(std::memory_order_relaxed) +
               output_overflow.load(std::memory_order_relaxed) +
               invalid_call.load(std::memory_order_relaxed);
    }
    bool faults_since_clear() const noexcept {
        return fault_total() > faults_cleared.load(std::memory_order_acquire);
    }
    static void count(std::atomic<std::uint64_t>& n) noexcept {
        // One writer (the audio thread), so a load and a store suffice.
        n.store(n.load(std::memory_order_relaxed) + 1, std::memory_order_relaxed);
    }
    // PLUG-10: the output meters (HostMeters), one for each output. Only the
    // audio thread changes them (and reset() while no audio runs), once a
    // chunk, between two writes of `meter_writes` (a sequence lock): odd
    // while it changes them, so meters() retries a read that overlapped a
    // change and every reading is of one moment. Clear Peaks only asks
    // (`meter_resets`); the audio thread starts the peaks, counts and frames
    // afresh at its next chunk and records that in `meter_resets_done`, and
    // until then a reader shows them as reset. A magnitude is held as its
    // float's bits. The writer stores each figure with release order and
    // the reader loads it with acquire order, so a reader that sees one new
    // figure then sees the sequence odd or moved. No fences: ThreadSanitizer
    // cannot follow them (GCC's -Wtsan, CI-107). It costs nothing on x86 and
    // a few ordered stores per chunk on Arm.
    struct OutputMeter {
        std::atomic<std::uint32_t> peak{0}, level{0};
        std::atomic<std::uint64_t> overs{0};
    };
    static_assert(std::atomic<std::uint32_t>::is_always_lock_free);
    std::unique_ptr<OutputMeter[]> meters;
    std::atomic<std::uint64_t> metered{0}; // Frames since the last reset.
    std::atomic<std::uint64_t> meter_writes{0};
    std::atomic<std::uint64_t> meter_resets{0}, meter_resets_done{0};
    // EDGE-23: HostMeters::processing, written only by the audio thread
    // (count_time(), offline_call()) between two writes of `timing_writes`,
    // a sequence lock as `meter_writes` is (and with the same release and
    // acquire orders, without fences), so meters() reads every figure of
    // one moment: never a call counted in one figure and not yet in
    // another, or figures from both sides of a reset (jrp's audit of PR 697,
    // 17 December 2026). A reset that reset_meters() asked for
    // (`meter_resets`) is honoured at the next call and recorded in
    // `timing_resets_done`; until then a reader shows the figures as reset.
    std::atomic<std::uint64_t> timed_calls{0}, timed_ns{0}, longest_ns{0}, overruns{0},
        timed_frames{0}, timing_resets_done{0}, timing_writes{0};
    std::atomic<std::uint64_t> budget_ns{0}; // The time of `maximum` frames at `rate`.
    bool timing_reset_pending() const noexcept {
        return meter_resets.load(std::memory_order_acquire) !=
               timing_resets_done.load(std::memory_order_acquire);
    }
    // Audio thread: `change` to the figures, inside the sequence lock,
    // after starting them afresh if a reset was asked for.
    template <class Change> void write_timing(const Change& change) noexcept {
        constexpr auto relaxed = std::memory_order_relaxed;
        constexpr auto release = std::memory_order_release;
        const auto sequence = timing_writes.load(relaxed);
        timing_writes.store(sequence + 1, relaxed);
        const auto asked = meter_resets.load(std::memory_order_acquire);
        if (asked != timing_resets_done.load(relaxed)) {
            for (auto* n : {&timed_calls, &timed_ns, &longest_ns, &overruns, &timed_frames})
                n->store(0, release);
            offline_seen.store(false, release);
            timing_resets_done.store(asked, release);
        }
        change();
        timing_writes.store(sequence + 2, release);
    }
    // Audio thread: what each channel played in the chunk being made.
    std::vector<float> chunk_peak;
    std::vector<std::uint64_t> chunk_overs;
    std::vector<char> chunk_zero;
    // The level's fall over one frame, as the exponent of e.
    double meter_fall = 0;
    bool meters_reset_pending() const noexcept {
        return meter_resets.load(std::memory_order_acquire) !=
               meter_resets_done.load(std::memory_order_acquire);
    }
    // Audio thread: the chunk's chunk_peak and chunk_overs, `n` frames over
    // which the level falls by `fall` (a factor), into the meters, first
    // starting them afresh if Clear Peaks asked.
    void publish_meters(std::size_t n, float fall, bool first_heard) noexcept {
        const auto sequence = meter_writes.load(std::memory_order_relaxed);
        meter_writes.store(sequence + 1, std::memory_order_relaxed);
        const auto asked = meter_resets.load(std::memory_order_acquire);
        const bool now = asked != meter_resets_done.load(std::memory_order_relaxed);
        // EDGE-4: a load asks for peaks of the new filter alone, which are
        // those from when it is first heard, so they start again then.
        if (now && (waiting() || pending.load(std::memory_order_relaxed)))
            meters_follow = true;
        const bool reset = now || (first_heard && meters_follow);
        if (first_heard)
            meters_follow = false;
        for (std::size_t c = 0; c < outputs; ++c) {
            auto& m = meters[c];
            const auto held =
                reset ? 0.f : std::bit_cast<float>(m.peak.load(std::memory_order_relaxed));
            m.peak.store(std::bit_cast<std::uint32_t>(std::max(held, chunk_peak[c])),
                         std::memory_order_release);
            const auto overs = reset ? 0 : m.overs.load(std::memory_order_relaxed);
            m.overs.store(overs + chunk_overs[c], std::memory_order_release);
            const auto fallen =
                std::bit_cast<float>(m.level.load(std::memory_order_relaxed)) * fall;
            m.level.store(std::bit_cast<std::uint32_t>(std::max(fallen, chunk_peak[c])),
                          std::memory_order_release);
        }
        const auto frames = reset ? 0 : metered.load(std::memory_order_relaxed);
        metered.store(frames + n, std::memory_order_release);
        if (reset)
            meter_resets_done.store(asked, std::memory_order_release);
        meter_writes.store(sequence + 2, std::memory_order_release);
    }
    // PERF-7: one run of `chunk` frames for each channel, so the engines
    // read and write them in place (detail::EngineAccess::process_checked): the host's
    // input, checked and as float, the new and old filters' output, and the
    // dry signal's delay line (`dry_line` frames for each output).
    std::vector<float> input, wet, old_wet, dry;
    std::vector<float> unheard_wet; // EDGE-4: of the pair's filter that does not play.
    // Where each channel's run starts; an input is null while the host
    // gives none, which the engine reads as silence without scanning it.
    std::vector<const float*> input_at;
    std::vector<float*> wet_at, old_at, unheard_at;
    // PERF-7: the outputs (the first 64) whose every sample the last call
    // wrote was zero (silent_outputs()).
    std::uint64_t silent = 0;
    // PERF-24: each frame's shares of wet, old_wet and the dry signal.
    std::vector<double> wet_share, old_share, dry_share;
    std::vector<double> width_at, old_width_at; // EDGE-26: and each filter's width.
    std::size_t dry_position = 0, fade = 0;
    // EDGE-4: which publication the audio thread took last, how long it still
    // waits, and the last one heard, for waiting_frames(); and how much less
    // one published now would wait (saved_wait()).
    std::atomic<std::uint64_t> adopted{0}, heard{0};
    std::atomic<std::size_t> wait_left{0}, published_wait{0}, saving{0};
    // The same for a request for a slot: the last one followed, and how long
    // the filter that does not play would still wait if it were asked for.
    std::atomic<std::uint64_t> followed{0};
    std::atomic<std::size_t> partner_wait{0};
    // The slot heard now, the one fading in during a crossfade.
    std::atomic<std::size_t> playing_slot{0};
    // Whether the last publication is for the slot that plays or is to play.
    std::atomic<bool> published_plays{true};
    // Beside `held_gain`; here to keep the padding low. Whether the filter left
    // alone brings settings, which are `held_gain` and the others.
    std::atomic<GainMode> held_mode{GainMode::set};
    std::atomic<bool> held_brings{false};
    // The outgoing filter plays as it did until it has gone (retarget()).
    bool previous_keeps = false;
    // The publication that brings settings: until it is adopted, what plays
    // keeps its own (take_settings()).
    std::atomic<std::uint64_t> settings_wait_for{0};
    // How long the input has been silent, up to the longest wait: a filter
    // that arrives has missed nothing there. Nothing was heard before the start.
    std::size_t silent_input = 0;
    // PLUG-10: the gain and mix the adapter set (audio thread), and the values
    // playing, which ramp to them over setting_ramp frames.
    double set_db = 0;
    // PLUG-10: through a replacement the filter fading out has its own gain
    // (previous_*), which ramps to its own target in the current mode as
    // `gain` does for the new one: a mode or Gain change during the
    // crossfade never makes either jump. The new filter starts at its own
    // target (ROBUST-24); in Manual mode both then ramp to the same target.
    std::size_t gain_ramp = 0, mix_ramp = 0, previous_gain_ramp = 0, previous_mix_ramp = 0;
    float gain = 1, gain_target = 1, gain_step = 0;
    float previous_gain = 1, previous_gain_target = 1, previous_gain_step = 0;
    // EDGE-4: settings as the audio thread plays them.
    struct Played {
        float gain = 1;
        GainMode mode = GainMode::set;
        float mix = 1;
        bool match_loudness = false; // EDGE-14
        float width = 1;             // EDGE-26
        bool operator==(const Played&) const = default;
    };
    static Played played(const HostSettings& s) noexcept {
        return {gain_from_db(clamp_gain_db(s.gain_db)), s.gain_mode,
                static_cast<float>(clamp_mix(s.mix)), s.match_loudness,
                static_cast<float>(clamp_width(s.width))};
    }
    // Field by field. Hosts hand back values they keep as a share of the
    // range in single precision, so a little beside is the same.
    using Fields = std::array<bool, 5>;
    static Fields same_fields(const Played& a, const Played& b) noexcept {
        return {std::abs(a.gain - b.gain) <= 1e-4f * b.gain, a.mode == b.mode,
                std::abs(a.mix - b.mix) <= 1e-5f, a.match_loudness == b.match_loudness,
                std::abs(a.width - b.width) <= 1e-5f};
    }
    static bool all_of(const Fields& fields) noexcept {
        return std::ranges::all_of(fields, std::identity{});
    }
    // Whether each field is the same in at least one of several comparisons.
    template <class... Rest> static bool each_in_one(Fields first, const Rest&... rest) noexcept {
        for (std::size_t i = 0; i < first.size(); ++i)
            first[i] = (first[i] || ... || rest[i]);
        return all_of(first);
    }
    static bool same_settings(const Played& a, const Played& b) noexcept {
        return all_of(same_fields(a, b));
    }
    // `given`, for the control side (new_settings()), with `given_mode`.
    std::atomic<float> given_gain{1}, given_mix{1}, given_width{1};
    // The settings the adapter gave last, those that play, what the outgoing
    // filter plays, and those `current` arrived to and brought. While
    // `previous_holds` (below) the outgoing filter stays as it was: the
    // settings that play came with the one that waits (its preset's, or
    // PLUG-119's mode for a file far too loud), so they are for it alone. A
    // setting that is neither the old one nor one of those is the user's, and
    // the outgoing filter follows it.
    Played given, applied, previous_played, at_adoption, brought;
    // The most the outgoing filter may play at once Gain mode has changed, or
    // when the host restores settings of its own with a filter: its own figure
    // in another mode, or a Gain worked out for the filter that waits, may be
    // far louder, and it could play for seconds.
    float previous_ceiling = std::numeric_limits<float>::infinity();
    // What level matching makes of the current filter's gain, and what it made
    // of the outgoing one's when that still played alone.
    float match = 1, previous_match = 1;
    // While `previous_keeps`: its gain then, and the Gain setting that came for
    // the filter left alone.
    float kept_gain = 1, kept_at = 1;
    // The mix of the outgoing filter, which ramps as `mix` does.
    float previous_mix = 1, previous_mix_target = 1, previous_mix_step = 0;
    // EDGE-26: the width playing, and the outgoing filter's, ramp as the mixes
    // do.
    float width = 1, width_target = 1, width_step = 0;
    float previous_width = 1, previous_width_target = 1, previous_width_step = 0;
    std::size_t width_ramp = 0, previous_width_ramp = 0;
    // PLUG-119: whether a publication still to be taken brings a new mode
    // (bring_gain_mode()); it may still wait for a crossfade to end.
    bool mode_waits() const noexcept {
        return taken < mode_waits_for.load(std::memory_order_acquire);
    }
    // The gain `p`, one of the slots', plays at with the current settings.
    float target_gain(const Prepared& p) const noexcept {
        if (is_held(p)) {
            const auto with = held_settings();
            return own_gain(p, with) * held_level.load(std::memory_order_relaxed);
        }
        return target_gain(p, applied) * matched(p);
    }
    // EDGE-4: how far level matching turns `p` down: to the quieter of the
    // two, each at its own gain. A filter without a loudness, or silent in
    // this mode, takes no part. Exactly 1 for the quieter one.
    float matched(const Prepared& p) const noexcept {
        if (!slots[0] || !slots[1] || !matching.load(std::memory_order_relaxed))
            return 1;
        const auto level = [this](const Prepared& of) {
            return target_gain(of, applied) *
                   of.loudness.load(std::memory_order_acquire); // Before any new hold.
        };
        const float own = level(p), other = level(*slots[p.slot ^ 1]);
        return own > 0 && other > 0 && other < own ? other / own : 1.f;
    }
    // EDGE-4, HostPlayback::left_alone: hold() counts here, and the audio thread
    // the last one that ended and for how many frames of the newest the
    // adapter's settings were others.
    std::atomic<std::uint64_t> hold_asked{0}, hold_dropped{0};
    std::uint64_t hold_ended = 0, hold_seen = 0;
    std::size_t held_frames = 0;
    std::atomic<std::uint64_t> held_number{0}; // Prepared::number
    std::atomic<float> held_level{1}, held_gain{1}, held_mix{1}, held_width{1};
    // What the filter left alone plays at.
    Played held_settings() const noexcept {
        if (!held_brings.load(std::memory_order_relaxed))
            return applied;
        return {held_gain.load(std::memory_order_relaxed),
                held_mode.load(std::memory_order_relaxed), held_mix.load(std::memory_order_relaxed),
                held_match_loudness.load(std::memory_order_relaxed),
                held_width.load(std::memory_order_relaxed)};
    }
    // Audio thread, after settings_held().
    bool holding() const noexcept {
        return hold_seen != hold_ended;
    }
    bool is_held(const Prepared& p) const noexcept {
        return holding() && p.number == held_number.load(std::memory_order_relaxed);
    }
    // Audio thread: whether a filter left alone plays at the settings that go
    // with it, and those of before (`applied`) are the other's, which goes. That
    // is until it is alone and the adapter has given them, in one call or, from
    // a host that divides them, in a few: for a second at most, and for a
    // twentieth once one is neither what it was nor what goes with the filter,
    // as then the user or automation changed it. Without any to wait for, all
    // it holds is the level the filter was matched to, until the other has gone.
    bool settings_held() noexcept {
        const auto asked = hold_asked.load(std::memory_order_acquire);
        if (asked == hold_ended)
            return false;
        if (asked != std::exchange(hold_seen, asked))
            held_frames = 0;
        const bool brings = held_brings.load(std::memory_order_relaxed);
        const auto with = held_settings();
        const bool alone_now = is_held(*current) && !slots[current->slot ^ 1];
        const bool others = !each_in_one(same_fields(given, applied), same_fields(given, with));
        const auto longest = static_cast<std::size_t>(others ? rate / 20 : rate);
        const bool ends = asked <= hold_dropped.load(std::memory_order_acquire) ||
                          (alone_now && same_settings(given, with)) ||
                          (brings && held_frames >= longest);
        if (ends)
            hold_ended = asked;
        return !ends && brings;
    }
    // Audio thread: whether a filter has been left alone since the last look.
    bool look_for_hold() noexcept {
        if (hold_asked.load(std::memory_order_acquire) == hold_seen)
            return false;
        settings_held();
        return true;
    }
    // Audio thread: what matching makes of `p`, or while a filter is left
    // alone, `was` for the other. The control side changes what a filter is
    // matched to only after it has asked for a hold, so the look comes last.
    float matched_or(float was, const Prepared& p) noexcept {
        const auto now = matched(p);
        look_for_hold();
        return !holding() ? now : is_held(p) ? 1.f : was;
    }
    // The adapter's settings play from here on, unless they may have come with
    // a filter that is still to be adopted (after a crossfade).
    void take_settings() noexcept {
        if (settings_held() || taken < settings_wait_for.load(std::memory_order_acquire))
            return;
        const auto mode = applied.mode;
        applied = given;
        if (mode_waits())
            applied.mode = mode;
    }
    // Before level matching: the Gain setting, or the filter's own figure (0,
    // silence, when there is none), with the filter's own offset.
    static float target_gain(const Prepared& p, const Played& with) noexcept {
        return own_gain(p, with) * p.offset.load(std::memory_order_acquire);
    }
    static float own_gain(const Prepared& p, const Played& with) noexcept {
        if (p.plain)
            return 1.f;
        if (with.mode != GainMode::set)
            return p.figure[static_cast<std::size_t>(with.mode)].load(std::memory_order_relaxed);
        return with.match_loudness ? with.gain * p.match_loudness.load(std::memory_order_relaxed)
                                   : with.gain;
    }
    // Mix ramps as set; each filter applies it only if it has a dry signal
    // (process()), so a replacement that changes that never jumps.
    float mix = 1, mix_target = 1, mix_step = 0;
    // Bypass and mute ramp by whole frames, counted out of setting_ramp, so
    // they end exactly at 0 and 1 at every rate (PLUG-18): a float step
    // summed setting_ramp times can miss by about 1e-6.
    // The dry signal's share: setting_ramp under bypass, 0 otherwise.
    std::size_t dry_frames = 0;
    // mute(): the current filter's level ramps to 0; the level of the filter
    // being faded out keeps ramping if it was muted. Exactly setting_ramp
    // (level 1) otherwise, so an unmuted filter's output is unchanged.
    std::size_t level_frames = setting_ramp, previous_level_frames = setting_ramp;
    float share(std::size_t frames) const noexcept {
        return static_cast<float>(frames) / static_cast<float>(setting_ramp);
    }
    // EDGE-20: while `apart` and once the filter before has gone, the frames
    // left for the outputs' delays and settings to change in silence.
    std::size_t rest = 0;
    bool muted = false, previous_muted = false;
    // Here to keep the padding low. EDGE-4: the outgoing filter keeps its
    // settings, or its mix alone (HostPlayback::unknown_settings);
    // the meters start again when the waiting filter is first heard.
    bool previous_holds = false, previous_mix_holds = false, meters_follow = false;
    std::atomic<bool> signal_held{false}; // DIAG-1: beside `faults_signalled`.
    // PLUG-119: the mode a publication brings (`mode_waits_for`). Manual is
    // none: the mode has been chosen since (drop_brought_gain_mode()).
    std::atomic<GainMode> brought_mode{GainMode::set};
    std::atomic<GainMode> given_mode{GainMode::set}; // Beside `given_gain`.
    std::atomic<bool> given_match_loudness{false}, held_match_loudness{false}; // EDGE-14
    // Publications below this number were made before mute(), and are silent.
    // Only a filter published after it ends the silence.
    std::uint64_t muted_below = 0;
    // silence() (ROBUST-3): the publications to mute, plus one, for the
    // audio thread to apply at its next call; 0 when none is waiting.
    std::atomic<std::uint64_t> silence_through{0};
    // EDGE-20: set_never_unfiltered(). Unfiltered sound may play once this
    // publication plays alone: 0 at once, `never` while the box is on. And
    // how far it still plays: all of setting_ramp, or ramping to 0 and back.
    static constexpr std::uint64_t never = std::numeric_limits<std::uint64_t>::max();
    std::atomic<std::uint64_t> unfiltered_after{0};
    std::size_t unfiltered_frames = setting_ramp;
    // EDGE-20: what each output plays after everything above.
    // Built once the constructor has checked the channels and the rate.
    std::optional<detail::OutputStage> stage;
    // EDGE-20: for the control side, the last publication that played alone
    // for so long that no output's delay reads what came before.
    std::atomic<std::uint64_t> heard_alone{0};
    bool bypass = false;
    bool started = false; // Audio processed since construction or reset.
    // EDGE-20: HostPlayback::apart: whether the current filter's level waits
    // for the one before to go, then for `rest`, or ramps up. No other filter
    // takes over meanwhile. Here to keep the padding low.
    bool apart = false;
    // PERF-50: `started`, for the control side. A filter published while
    // no audio plays is installed at the first callback, retiring the one
    // it replaces then, so only one published while audio plays is retired
    // later (after its crossfade) and needs the reclaimer.
    std::atomic<bool> playing{false};
    // EDGE-23: an offline render's call came (offline_call()), with the
    // timing figures above; here, beside `playing`, to keep the padding low.
    std::atomic<bool> offline_seen{false};
    // EDGE-13: whether the settings ask for the filter's delay to be reported.
    // Control side.
    bool reports_delay;
    // PERF-50: counted among the living processors from here until the
    // destructor's first line; declared last, so a constructor that throws
    // leaves too.
    struct Registration {
        Impl* impl;
        explicit Registration(Impl* i) noexcept : impl(i) {
            Reclaimer::shared().enter();
        }
        ~Registration() {
            leave();
        }
        Registration(const Registration&) = delete;
        Registration& operator=(const Registration&) = delete;
        void leave() noexcept {
            if (impl)
                Reclaimer::shared().leave(std::exchange(impl, nullptr));
        }
    } registration{this};
    bool set_max_frames(std::size_t frames) noexcept {
        if (rate <= 0 || !frames || frames > max_block_frames ||
            std::max(inputs, outputs) * frames > HostProcessor::max_block_samples)
            return false;
        budget_ns.store(static_cast<std::uint64_t>(std::llround(static_cast<double>(frames) * 1e9 /
                                                                static_cast<double>(rate))),
                        std::memory_order_relaxed);
        maximum.store(frames, std::memory_order_release);
        return true;
    }
    Impl(const Configuration& c, const HostPlayback& p, std::size_t maximum_, std::size_t block_,
         const HostSettings& settings, std::size_t inputs_)
        : rate(c.sample_rate), inputs(std::max(inputs_, c.input_channels)),
          outputs(c.output_channels), chunk(std::min(maximum_, process_chunk)), block(block_),
          latest_delay(p.own_delay_frames),
          own_delay(settings.report_filter_delay ? latest_delay : 0),
          reports_delay(settings.report_filter_delay) {
        if (!c.input_channels || !outputs || inputs > max_channel_count ||
            outputs > max_channel_count || !set_max_frames(maximum_) ||
            (inputs_ && inputs_ < c.input_channels) || (p.dry && outputs > inputs))
            throw std::invalid_argument("invalid host channel count or callback capacity");
        auto prepared = std::make_unique<Prepared>(c, p, block, instance.number);
        stage.emplace(outputs, max_output_delay_frames(rate), chunk, setting_ramp, crossfade);
        input.resize(inputs * chunk);
        wet.resize(outputs * chunk);
        old_wet.resize(wet.size());
        unheard_wet.resize(wet.size());
        input_at.resize(inputs);
        for (std::size_t channel = 0; channel < outputs; ++channel) {
            wet_at.push_back(wet.data() + channel * chunk);
            old_at.push_back(old_wet.data() + channel * chunk);
            unheard_at.push_back(unheard_wet.data() + channel * chunk);
        }
        wet_share.resize(chunk);
        old_share.resize(chunk);
        dry_share.resize(chunk);
        width_at.resize(chunk);
        old_width_at.resize(chunk);
        dry.resize(outputs * dry_line);
        meters = std::make_unique<OutputMeter[]>(outputs);
        chunk_peak.resize(outputs);
        chunk_overs.resize(outputs);
        chunk_zero.resize(outputs);
        meter_fall = output_meter_fall_db / 20 * std::numbers::ln10 / rate;
        tail.store(prepared->engine.tail_frames());
        current = slots[0] = latest[0] = prepared.release();
        set_db = clamp_gain_db(settings.gain_db);
        applied = given = played(settings);
        given_gain.store(given.gain, std::memory_order_relaxed);
        given_mix.store(given.mix, std::memory_order_relaxed);
        given_mode.store(given.mode, std::memory_order_relaxed);
        given_match_loudness.store(given.match_loudness, std::memory_order_relaxed);
        given_width.store(given.width, std::memory_order_relaxed);
        gain = gain_target = target_gain(*current);
        mix = mix_target = applied.mix;
        width = width_target = applied.width;
        silent_input = all_silent;
        saving.store(silent_input, std::memory_order_relaxed);
    }
    // Control thread, just before publish(): HostProcessor::bring_gain_mode().
    void bring_gain_mode(GainMode with) noexcept {
        brought_mode.store(with, std::memory_order_relaxed);
        mode_waits_for.store(published.load(std::memory_order_relaxed) + 1,
                             std::memory_order_release);
    }
    // EDGE-4, audio thread: whether nothing of `current` has been heard yet.
    bool waiting() const noexcept {
        return previous && current->left;
    }
    bool stays(const Prepared* p) const noexcept {
        return p == slots[0] || p == slots[1];
    }
    // The one of the pair that neither plays nor takes over next.
    Prepared* partner() const noexcept {
        for (auto* const p : slots)
            if (p && p != current && p != previous)
                return p;
        return nullptr;
    }
    // EDGE-4, audio thread: whether what plays is silent whatever the input:
    // muted (a failed load), without a gain in this mode, or no filter while
    // unfiltered sound may not play.
    bool nothing_plays() const noexcept {
        const auto none = [this](const Prepared& p, bool mute, float at, float to, float mixed) {
            return mute || (p.unfiltered && !unfiltered_frames) ||
                   (at == 0 && to == 0 && !(p.dry && mixed < 1));
        };
        return previous ? none(*previous, previous_muted, previous_gain, previous_gain_target,
                               previous_mix_target)
                        : none(*current, muted, gain, gain_target, mix_target);
    }
    // Audio thread: how much less than its tail a new filter need wait.
    std::size_t saved_wait() const noexcept {
        return nothing_plays() ? all_silent : silent_input;
    }
    std::size_t wait_for(std::size_t tail_heard, std::size_t saved) const noexcept {
        return block + tail_heard - std::min(tail_heard, saved);
    }
    // EDGE-4, audio thread: what the outgoing filter plays at.
    void settle_previous(const Played& before) noexcept {
        if (previous_holds) {
            if (each_in_one(same_fields(applied, previous_played),
                            same_fields(applied, at_adoption), same_fields(applied, brought)))
                return;
            previous_holds = false;
        }
        // Neither may a match given up, as the loud reverb it held down plays.
        if (applied.mode != previous_played.mode || applied.mode != before.mode ||
            applied.match_loudness != previous_played.match_loudness ||
            applied.match_loudness != before.match_loudness)
            previous_ceiling = std::min(previous_ceiling, previous_gain_target);
        previous_played = applied;
    }
    void ramp_previous_gain(float to) noexcept {
        if (to == previous_gain_target)
            return;
        previous_gain_target = to;
        previous_gain_step = (to - previous_gain) / static_cast<float>(setting_ramp);
        previous_gain_ramp = setting_ramp;
    }
    // Audio thread, at the start of a call: a new gain or mix starts a ramp.
    // `before` is what the last call played.
    void retarget(const Played& before) noexcept {
        // One going from beside a filter left alone keeps its matching, as what
        // it is matched to changes first.
        const auto aim = [this] {
            return !holding() || is_held(*current) ? target_gain(*current)
                                                   : target_gain(*current, applied) * match;
        };
        auto wanted = aim();
        // A filter left alone since this call began has its new offset already.
        if (look_for_hold())
            wanted = aim();
        match = matched_or(match, *current);
        if (wanted != gain_target) {
            gain_target = wanted;
            gain_step = (gain_target - gain) / static_cast<float>(setting_ramp);
            gain_ramp = setting_ramp;
        }
        // One whose settings are now another's plays as it did until it has gone.
        // Only a Gain turned down since acts on it too, by as much.
        if (previous && !previous_keeps && is_held(*current) &&
            held_brings.load(std::memory_order_relaxed)) {
            previous_keeps = true;
            kept_gain = previous_gain_target;
            kept_at = held_settings().gain;
        }
        if (previous && previous_keeps) {
            const bool lower = !holding() && !previous_holds && applied.mode == GainMode::set &&
                               applied.gain < kept_at;
            ramp_previous_gain(lower ? kept_gain * (applied.gain / kept_at) : kept_gain);
        } else if (previous) {
            settle_previous(before);
            const auto& p = previous_played;
            // One on its way out, or with settings of its own, is matched as
            // it was; the other of the pair as the pair is now.
            if (!previous_holds && stays(previous))
                previous_match = matched_or(previous_match, *previous);
            else if (!holding() && !matching.load(std::memory_order_relaxed))
                previous_match = 1;
            const auto t =
                is_held(*previous)
                    ? target_gain(*previous)
                    : std::min(previous_ceiling, target_gain(*previous, p) * previous_match);
            ramp_previous_gain(t);
            if (p.mix != previous_mix_target && !previous_mix_holds) {
                previous_mix_target = p.mix;
                previous_mix_step = (p.mix - previous_mix) / static_cast<float>(setting_ramp);
                previous_mix_ramp = setting_ramp;
            }
            if (p.width != previous_width_target && !previous_mix_holds) {
                previous_width_target = p.width;
                previous_width_step = (p.width - previous_width) / static_cast<float>(setting_ramp);
                previous_width_ramp = setting_ramp;
            }
        }
        if (const auto t = is_held(*current) ? held_settings().mix : applied.mix; t != mix_target) {
            mix_target = t;
            mix_step = (t - mix) / static_cast<float>(setting_ramp);
            mix_ramp = setting_ramp;
        }
        if (const auto t = is_held(*current) ? held_settings().width : applied.width;
            t != width_target) {
            width_target = t;
            width_step = (t - width) / static_cast<float>(setting_ramp);
            width_ramp = setting_ramp;
        }
    }
    ~Impl() {
        registration.leave(); // The reclaimer no longer reads this one.
        if (!stays(previous))
            delete previous;
        for (auto* const p : slots)
            delete p;
        drop(pending.load());
        collect();
    }
    void collect() noexcept {
        free(retired.exchange(nullptr, std::memory_order_acq_rel));
    }
    // Frees what was published and never taken; returns how many.
    static std::uint64_t drop(Prepared* item) noexcept {
        std::uint64_t n = 0;
        for (; item; ++n)
            delete std::exchange(item, item->with);
        return n;
    }
    static void free(Prepared* item) noexcept {
        while (item) {
            auto* next = item->next_retired;
            delete item;
            item = next;
        }
    }
    // EDGE-13: whether the delay reported stays as it is with this playback,
    // and once it does, what later ones are compared with.
    bool same_filter_delay(const HostPlayback& p) const noexcept {
        return own_delay == (reports_with(p.settings) ? p.own_delay_frames : 0);
    }
    bool reports_with(const std::optional<HostSettings>& s) const noexcept {
        return s ? s->report_filter_delay : reports_delay;
    }
    void took_delay(std::size_t frames, const std::optional<HostSettings>& s) noexcept {
        latest_delay = frames;
        reports_delay = reports_with(s);
    }
    std::unique_ptr<Prepared> prepare(const Configuration& c, const HostPlayback& p,
                                      std::size_t slot) const {
        if (c.sample_rate != rate || !c.input_channels || c.input_channels > inputs ||
            c.output_channels != outputs || (p.dry && outputs > inputs))
            throw std::invalid_argument("replacement must preserve sample rate and channels");
        if (slot >= slots.size())
            throw std::invalid_argument("a processor plays two filters at most");
        // Slot 1 is half a period of the schedule from slot 0 (72 times the
        // golden ratio is 0.4984 past a whole number), so that a pair does not
        // do the largest work of both engines in one callback.
        auto prepared = std::make_unique<Prepared>(c, p, block, instance.number + (slot ? 72 : 0));
        prepared->slot = slot;
        return prepared;
    }
    // Control side: the slot whose filter is the one to be heard.
    std::size_t to_play() const noexcept {
        const auto last = static_cast<std::size_t>(choice.load(std::memory_order_relaxed) & 1);
        return latest[last] ? last : last ^ 1;
    }
    // Control side: the slot that holds the filter of `p`, if HostFilter found
    // it to be one of those held and it may play on.
    std::optional<std::size_t> held(const HostPlayback& p) const noexcept {
        const auto slot = to_play() ^ (p.playing ? 0U : 1U);
        return (p.playing || p.compared) && !faults_since_clear() && latest[slot]
                   ? std::optional(slot)
                   : std::nullopt;
    }
    // Control side: whether update() would leave the level of what `slot`
    // holds as it is.
    bool as_loud(const HostPlayback& p, std::size_t slot, bool match_levels) const noexcept {
        return latest[slot]->has_level(match_levels ? p.level_db : std::nullopt, p.offset_db);
    }
    // The same for both sides of `p`, the first in `slot`; one alone changes
    // nothing for the one that goes.
    bool pair_as_loud(const HostPlayback& p, std::size_t slot) const noexcept {
        return !p.partner ||
               (as_loud(p, slot, p.match_levels) && as_loud(*p.partner, slot ^ 1, p.match_levels));
    }
    // Control side, before the other goes and before anything of the filter
    // published as `number` changes: it is to be alone, `offset_db` from what it
    // plays at with `settings`, or without any with those in use.
    void hold(std::uint64_t number, double offset_db,
              const std::optional<HostSettings>& settings) noexcept {
        const auto with = settings ? played(*settings) : Played{};
        held_number.store(number, std::memory_order_relaxed);
        held_brings.store(settings.has_value(), std::memory_order_relaxed);
        held_level.store(gain_from_db(offset_db), std::memory_order_relaxed);
        held_gain.store(with.gain, std::memory_order_relaxed);
        held_mode.store(with.mode, std::memory_order_relaxed);
        held_mix.store(with.mix, std::memory_order_relaxed);
        held_match_loudness.store(with.match_loudness, std::memory_order_relaxed);
        held_width.store(with.width, std::memory_order_relaxed);
        hold_asked.store(hold_asked.load(std::memory_order_relaxed) + 1, std::memory_order_release);
    }
    // Control side: something else decides the levels from here on.
    void drop_hold() noexcept {
        hold_dropped.store(hold_asked.load(std::memory_order_relaxed), std::memory_order_release);
    }
    // Control side: whether `p` brings settings other than those the adapter
    // gave last, or may.
    bool new_settings(const HostPlayback& p) const noexcept {
        return p.unknown_settings ||
               (p.settings && !same_settings(played(*p.settings),
                                             {given_gain.load(std::memory_order_relaxed),
                                              given_mode.load(std::memory_order_relaxed),
                                              given_mix.load(std::memory_order_relaxed),
                                              given_match_loudness.load(std::memory_order_relaxed),
                                              given_width.load(std::memory_order_relaxed)}));
    }
    // Control side: whether the other of the pair may take over from what
    // plays, for `p`, with nothing changed but which one plays. Anything else
    // would act on the one that plays, during the crossfade and for as long as
    // the other still waits.
    bool only_switches(const HostPlayback& p, std::size_t to) const noexcept {
        return !new_settings(p) && pair_as_loud(p, to);
    }
    // Control side: the figures of the filter `slot` holds.
    void update(const HostPlayback& p, std::size_t slot, bool match_levels = true) noexcept {
        latest[slot]->set_gains(p.gains);
        latest[slot]->set_level(match_levels ? p.level_db : std::nullopt, p.offset_db);
    }
    // The next request for `slot`.
    std::uint64_t request(std::size_t slot, std::uint64_t flag) noexcept {
        auto last = choice.load(std::memory_order_relaxed);
        std::uint64_t next = 0;
        do
            next = (number_of(last) + 1) * first_choice + slot;
        while (!choice.compare_exchange_weak(last, next | flag, std::memory_order_acq_rel,
                                             std::memory_order_relaxed));
        return next;
    }
    // Control side: takes back what the audio thread has not taken yet and
    // frees what of it is for the slots `gone`. The rest is returned, to be
    // pending again before `handing` is made even.
    Prepared* take_back(std::array<bool, 2> gone, Prepared* heir = nullptr) noexcept {
        ++handing;
        Prepared* kept = nullptr;
        std::uint64_t lost = 0;
        for (auto* p = pending.exchange(nullptr); p;) {
            auto* const next = std::exchange(p->with, nullptr);
            // Settings that came with a filter the audio thread never took
            // are in place all the same, so what plays still keeps its own,
            // and a slot it chose is still the one to play.
            if (heir) {
                heir->chooses = std::max(heir->chooses, p->chooses);
                if (gone[p->slot] && !heir->settings && !heir->unknown_settings) {
                    heir->settings = p->settings;
                    heir->unknown_settings = p->unknown_settings;
                }
            }
            if (gone[p->slot]) {
                delete p;
                ++lost;
            } else {
                kept = p;
            }
            p = next;
        }
        dropped.store(dropped.load(std::memory_order_relaxed) + lost, std::memory_order_release);
        return kept;
    }
    // Control side: what take() has `p` wait when it is to play: its whole
    // tail unless it replaces the filter that plays.
    std::size_t wait_beside(const Prepared& p) const noexcept {
        return p.slot == playing_slot.load(std::memory_order_relaxed) ? p.wait : p.tail;
    }
    // Control side: `prepared` for its slot, and `beside` for the other, both
    // taken by the audio thread in the same call. `chooses`: its slot plays
    // from then on.
    void publish(std::unique_ptr<Prepared> prepared, std::unique_ptr<Prepared> beside = nullptr,
                 bool chooses = false) noexcept {
        collect();
        if (chooses)
            prepared->chooses = request(prepared->slot, brought_choice);
        std::array<bool, 2> given_to{};
        std::uint64_t number = published.load(std::memory_order_relaxed);
        // Counted before it is handed over: an audio thread that sees the new
        // count also sees what the control side did before publishing.
        for (auto* p : {beside.get(), prepared.get()}) {
            if (!p)
                continue;
            given_to[p->slot] = true;
            p->number = ++number;
            // Conservative tail never shrinks during a session, including
            // transitions, and is the longer of the pair's.
            tail.store(std::max(tail.load(), p->tail));
            latest[p->slot] = p;
            filled.fetch_or(1u << p->slot, std::memory_order_release);
        }
        auto* const kept = take_back(given_to, prepared.get());
        prepared->with = beside ? beside.release() : kept;
        // EDGE-4: what the session before played does not go on for a file that
        // follows the session's own filter before that is heard.
        if (prepared->at_once)
            opened = number;
        else if (heard.load(std::memory_order_acquire) < opened) {
            opened = number;
            prepared->wait = 0;
        }
        const bool plays = prepared->slot == to_play();
        if (plays)
            published_wait.store(chooses ? prepared->wait : wait_beside(*prepared),
                                 std::memory_order_relaxed);
        if (plays || !kept)
            published_plays.store(plays, std::memory_order_relaxed);
        if (prepared->settings || prepared->unknown_settings)
            settings_wait_for.store(number, std::memory_order_release);
        published.store(number, std::memory_order_release);
        pending.store(prepared.release());
        ++handing;
        watch();
    }
    // Control side: empties a slot while the other is filled.
    bool remove(std::size_t slot) noexcept {
        if (!latest[slot] || !latest[slot ^ 1])
            return false;
        collect();
        // First, so that select() on another thread refuses the slot.
        filled.fetch_and(~(1u << slot));
        // Asked for from now on, not when the audio thread finds the slot
        // empty: another filter may have it by then, to be heard when asked.
        if ((choice.load(std::memory_order_relaxed) & 1) == slot)
            request(slot ^ 1, 0);
        std::array<bool, 2> gone{};
        gone[slot] = true;
        auto* const kept = take_back(gone);
        latest[slot] = nullptr;
        // The filter left is the one to play.
        if (kept)
            published_wait.store(wait_beside(*kept), std::memory_order_relaxed);
        published_plays.store(kept != nullptr, std::memory_order_relaxed);
        removed_below[slot].store(published.load(std::memory_order_relaxed) + 1,
                                  std::memory_order_release);
        if (kept)
            pending.store(kept);
        ++handing;
        watch();
        return true;
    }
    // PERF-50: a filter retired later, after a crossfade, is freed by the
    // reclaimer; one retired at the first callback is freed here at the next
    // publication, or by the adapter's control calls.
    void watch() noexcept {
        if (playing.load(std::memory_order_relaxed))
            Reclaimer::shared().watch(this);
    }
    // The audio producer only links; the control consumer owns deletion.
    // Collection must never hold up adoption of another pending filter.
    void retire(Prepared* item) noexcept {
        auto* head = retired.load(std::memory_order_relaxed);
        do {
            item->next_retired = head;
        } while (!retired.compare_exchange_strong(head, item, std::memory_order_release,
                                                  std::memory_order_relaxed));
        // After the item is linked, so settled() never misses it. reset()
        // retires too, on whichever thread the adapter calls it.
        retirements.fetch_add(1, std::memory_order_acq_rel);
    }
    void reset() noexcept {
        started = false;
        // A reset breaks the stream, so a transition in progress has nothing
        // left to fade: the newer filter plays at once, and a filter published
        // before the next audio is installed directly. The older filter is only
        // linked here; the control thread deletes it.
        leave_previous();
        // PERF-50: after the retirement, so a reclaimer that sees audio
        // stopped also sees (and frees) the filter retired here.
        playing.store(false, std::memory_order_release);
        for (auto* const p : slots)
            if (p) {
                p->engine.reset();
                p->left = 0;
            }
        level_frames = muted ? 0 : setting_ramp;
        apart = false;
        rest = 0;
        std::ranges::fill(dry, 0.f);
        dry_position = 0;
        fade = 0;
        dry_frames = bypass ? setting_ramp : 0;
        stage->reset();
        // The stream starts again: the settings apply at once, without ramps.
        take_settings();
        gain = gain_target = target_gain(*current);
        mix = mix_target = applied.mix;
        width = width_target = applied.width;
        gain_ramp = mix_ramp = width_ramp = 0;
        silent_input = all_silent;
        saving.store(silent_input, std::memory_order_relaxed);
        note_transition();
        // PLUG-10: nothing plays until the host starts again.
        const auto sequence = meter_writes.load(std::memory_order_relaxed);
        meter_writes.store(sequence + 1, std::memory_order_relaxed);
        for (std::size_t c = 0; c < outputs; ++c)
            meters[c].level.store(0, std::memory_order_release);
        // EDGE-4: the filter that waited plays from here on.
        if (meters_follow) {
            for (std::size_t c = 0; c < outputs; ++c) {
                meters[c].peak.store(0, std::memory_order_release);
                meters[c].overs.store(0, std::memory_order_release);
            }
            metered.store(0, std::memory_order_release);
            meters_follow = false;
        }
        meter_writes.store(sequence + 2, std::memory_order_release);
    }
    // EDGE-4: for waiting_frames().
    void note_transition() noexcept {
        const auto* const other = partner();
        partner_wait.store(other ? other->left : 0, std::memory_order_relaxed);
        wait_left.store(waiting() ? current->left + 1 : 0, std::memory_order_relaxed);
        playing_slot.store((waiting() ? previous : current)->slot, std::memory_order_relaxed);
        followed.store(number_of(chosen), std::memory_order_release);
        adopted.store(taken, std::memory_order_release);
        if (!waiting())
            heard.store(taken, std::memory_order_release);
    }
    // Audio thread: `previous` has gone: it runs on as the other of the pair,
    // or is retired.
    void leave_previous() noexcept {
        if (previous && !stays(previous))
            retire(previous);
        if (previous) {
            if (apart)
                rest = stage->changing();
            // It has its settings from here on, and later only switches.
            for (auto* const p : slots)
                if (p)
                    p->apart = false;
        }
        previous = nullptr;
        previous_level_frames = setting_ramp;
        previous_muted = false;
        alone = taken;
    }
    // Audio thread, never during a crossfade: the filter of the requested slot
    // takes over once it has heard enough, or at once before any audio. The
    // one that plays, asked for again, plays on.
    void follow(const Played& was) noexcept {
        // Empty, if it was removed, or is filled and still to be taken: the
        // other plays, and the request stands.
        auto* const next = slots[chosen & 1] ? slots[chosen & 1] : slots[~chosen & 1];
        turn_to(next, was);
    }
    // Audio thread: whether everything published so far has been taken or
    // dropped. The control side fills `pending` and `handing` counts what it
    // does to it, so nothing was held back if it read the same and even on
    // both sides of an empty `pending`.
    bool nothing_to_come() const noexcept {
        const auto before = handing.load();
        return before % 2 == 0 && !pending.load() && handing.load() == before;
    }
    // `was`: the settings that played until now.
    void turn_to(Prepared* next, const Played& was) noexcept {
        if (next == current)
            return;
        look_for_hold(); // It may say what `next` plays at.
        if (next == previous) {
            // Nobody has heard the other yet, so nothing changes.
            current = std::exchange(previous, nullptr);
            level_frames = previous_level_frames;
            muted = previous_muted;
            gain = previous_gain;
            gain_target = previous_gain_target;
            gain_step = previous_gain_step;
            gain_ramp = previous_gain_ramp;
            mix = previous_mix;
            mix_target = previous_mix_target;
            mix_step = previous_mix_step;
            mix_ramp = previous_mix_ramp;
            width = previous_width;
            width_target = previous_width_target;
            width_step = previous_width_step;
            width_ramp = previous_width_ramp;
            apart = false;
            leave_previous();
            return;
        }
        if (started && !previous) {
            previous = current;
            previous_level_frames = level_frames;
            previous_muted = muted;
            // PLUG-10: the outgoing filter carries on with its gain and mix,
            // ramps included.
            previous_gain = gain;
            previous_gain_target = gain_target;
            previous_gain_step = gain_step;
            previous_gain_ramp = gain_ramp;
            previous_mix = mix;
            previous_mix_target = mix_target;
            previous_mix_step = mix_step;
            previous_mix_ramp = mix_ramp;
            previous_width = width;
            previous_width_target = width_target;
            previous_width_step = width_step;
            previous_width_ramp = width_ramp;
            previous_played = was;
            previous_match = match;
            previous_ceiling = std::numeric_limits<float>::infinity();
            previous_holds = previous_mix_holds = previous_keeps = false;
        }
        // Otherwise nobody has heard `current`: it still waits, or no audio
        // has played (initial restoration), when the new one plays directly,
        // so output follows it from the first frame.
        current = next;
        fade = 0;
        // PLUG-23: the new filter may have a dry signal when the old one had
        // none, or the reverse; each one's dry share fades with it
        // (process()). The delay line needs no clearing: a new filter is heard
        // only after at least one block, the line's whole length, and the line
        // is written throughout it.
        // A filter published before mute() is as silenced as the one it
        // replaces (jrp's contract: silent until the next published filter
        // takes over; PLUG-7 found the adoption of an earlier publication
        // lifting it).
        muted = next->number < muted_below;
        apart = previous && next->apart;
        level_frames = muted || apart ? 0 : setting_ramp;
        if (previous) {
            if (nothing_plays())
                next->left = std::min(next->left, block);
            // The new filter starts at its own gain in the current mode,
            // without a ramp: it is silent until its wait ends and then fades
            // in from nothing, so the crossfade covers the change. ROBUST-24:
            // in Manual mode too, as a ramp still running belongs to the
            // outgoing filter; a ramp from Clip-safe or Estimated starts at
            // that filter's figure, which could be far above what suits this
            // one.
            gain = gain_target = target_gain(*next);
            gain_ramp = 0;
            if (is_held(*next)) {
                mix = mix_target = held_settings().mix;
                width = width_target = held_settings().width;
                mix_ramp = width_ramp = 0;
            }
        }
    }
    // Audio thread, never during a crossfade: what was published and removed
    // since. `last_applied` is what the last call played.
    void take(const Played& last_applied) noexcept {
        std::array<Prepared*, 4> replaced{};
        auto out = replaced.begin();
        const auto before = taken;
        Prepared* const given_now = pending.exchange(nullptr, std::memory_order_acq_rel);
        for (auto* p = given_now; p; p = p->with) {
            *out++ = std::exchange(slots[p->slot], p);
            taken = std::max(taken, p->number);
            if (p->chooses && number_of(p->chooses) >= number_of(chosen))
                chosen = p->chooses;
        }
        for (std::size_t slot = 0; slot < slots.size(); ++slot)
            if (slots[slot] && slots[slot ^ 1] &&
                slots[slot]->number < removed_below[slot].load(std::memory_order_acquire))
                *out++ = std::exchange(slots[slot], nullptr);
        // What was published and removed before it could be taken is not to
        // come, so nothing waits for it.
        const auto below = std::max(removed_below[0].load(std::memory_order_acquire),
                                    removed_below[1].load(std::memory_order_acquire));
        if (below > taken + 1 && nothing_to_come())
            taken = below - 1;
        if (out == replaced.begin()) {
            take_settings();
            if (!previous)
                alone = taken;
            return;
        }
        // PLUG-119: the first filter from the one that brings a mode on plays
        // in it at once: the adapter may have read its setting just before the
        // change. The next call plays what the adapter gives then. The filter
        // that played keeps its gain until it is gone: its own in that mode
        // may be louder.
        const auto waits_for = mode_waits_for.load(std::memory_order_acquire);
        const bool brings_mode = before < waits_for && taken >= waits_for;
        take_settings();
        if (brings_mode) {
            const auto mode = brought_mode.load(std::memory_order_relaxed);
            applied.mode = mode == GainMode::set ? given.mode : mode;
        }
        auto* const target = slots[chosen & 1] ? slots[chosen & 1] : slots[~chosen & 1];
        const auto heard_slot = (previous ? previous : current)->slot;
        Prepared* arrives = nullptr;
        for (auto* p = given_now; p;) {
            // EDGE-4: less the silence it has missed nothing in, and the
            // Latency alone while nothing plays that could go on. Only what
            // replaces the filter that plays, or a restored pair, may be
            // heard before its whole tail; a comparison waits for all of it.
            const bool replaces = p->slot == heard_slot || p->chooses;
            p->left = !started ? 0
                               : wait_for(p == target && replaces ? p->wait : p->tail,
                                          p == target ? saved_wait() : silent_input);
            if (p == target)
                arrives = p;
            p = std::exchange(p->with, nullptr);
        }
        turn_to(target, last_applied);
        if (previous && arrives) {
            at_adoption = applied;
            if (const auto& with = arrives->settings) {
                brought = played(*with);
                previous_holds = true;
            } else if (brings_mode) {
                brought = previous_played;
                brought.mode = applied.mode;
                previous_holds = true;
            } else if (arrives->unknown_settings) {
                previous_ceiling = std::min(previous_ceiling, previous_gain_target);
                previous_mix_holds = true;
            }
        }
        for (auto* const p : replaced)
            if (p && p != previous)
                retire(p);
        if (!previous)
            alone = taken;
    }
    // EDGE-26, audio thread: `n` frames of a filter's two outputs at the width
    // `at` gives each (all of them the first one's when `steady`): the middle
    // (L + R) / 2 and the side (L - R) / 2, the side turned down below 1 and
    // the middle above it. An output's two shares never add up to more than 1,
    // so neither can its peak. At 1 the samples stay as they are.
    static void widen(const std::vector<float*>& outputs_at, const std::vector<double>& at,
                      std::size_t n, bool steady) noexcept {
        if (steady && at[0] == 1)
            return;
        float *const left = outputs_at[0], *const right = outputs_at[1];
        const auto one = [&](std::size_t t, double own, double other) {
            const double l = left[t], r = right[t];
            left[t] = static_cast<float>(own * l + other * r);
            right[t] = static_cast<float>(other * l + own * r);
        };
        const auto shares = [](double w) {
            const double middle = w > 1 ? 1 / w : 1, side = w > 1 ? 1 : w;
            return std::pair{(middle + side) / 2, (middle - side) / 2};
        };
        if (steady) {
            const auto [own, other] = shares(at[0]);
            for (std::size_t t = 0; t < n; ++t)
                one(t, own, other);
            return;
        }
        for (std::size_t t = 0; t < n; ++t)
            if (at[t] != 1) {
                const auto [own, other] = shares(at[t]);
                one(t, own, other);
            }
    }
    // Audio thread. Before any audio since construction or reset there is
    // nothing to ramp from, so the silence starts at once: the first frame
    // heard is already silent, as a filter published then is installed
    // directly.
    void mute(std::uint64_t through) noexcept {
        muted_below = std::max(muted_below, through + 1);
        // The filter being faded out mutes if it was published up to
        // `through`, also when silence(through) arrives after the audio
        // thread adopted a later publication.
        if (previous && previous->number <= through)
            previous_muted = true;
        // A filter published after `through` is already playing: nothing
        // more to mute.
        if (current && current->number > through)
            return;
        muted = true;
        if (!started)
            level_frames = 0;
    }
    template <class T>
    bool process(std::span<const T* const> in, std::span<T* const> out,
                 std::size_t frames) noexcept {
        if (frames > maximum.load(std::memory_order_acquire) || in.size() > inputs ||
            out.size() > outputs) {
            silent = 0; // Nothing written, nothing promised.
            count(invalid_call);
            return false;
        }
        // Bits stay set for the outputs whose samples are all zero (all of
        // them after a call with no frames).
        silent = outputs < 64 ? (std::uint64_t{1} << outputs) - 1 : ~std::uint64_t{0};
        // Before adopting a pending filter, so that one published after
        // silence() ends it and one published before stays silent.
        if (const auto through = silence_through.exchange(0, std::memory_order_acquire))
            mute(through - 1);
        if (!frames)
            return true;
        // PERF-50: before the adoption's exchange, which carries it to a
        // publication that follows, so that one sees audio playing.
        if (!started)
            playing.store(true, std::memory_order_relaxed);
        // What plays keeps its gain until the filter that brings a new mode
        // takes over, although the adapter has given the mode already.
        const auto last_applied = is_held(*current) ? held_settings() : applied;
        take_settings();
        // EDGE-4: the newest request wins, also over one that still waits,
        // which was never heard; the filter that plays goes on.
        if (const auto asked = choice.load(std::memory_order_acquire);
            !(asked & brought_choice) && number_of(asked) > number_of(chosen))
            chosen = asked;
        if (previous ? waiting() : !apart) {
            take(last_applied);
            follow(last_applied);
        }
        retarget(last_applied);
        // EDGE-20: after the pending filter, never before it: what the control
        // side set before publishing a filter is then in place when that
        // filter first plays.
        // One to play apart takes its own set along: a newer one waits until its
        // outputs have changed, and with the filter of a newer one on its way
        // it does not start.
        if (!apart || (previous ? !fade : !rest))
            stage->adopt(!started, alone, (waiting() ? previous : current)->number);
        if (apart && previous && !fade && stage->awaited() > taken)
            current->left = std::max(current->left, frames + 1);
        const auto allowed_after = unfiltered_after.load(std::memory_order_relaxed);
        if (!started) {
            // Before any audio since construction or reset there is nothing
            // to ramp from: settings changed since then apply at once, as
            // reset() applies them. A latency used to hide these ramps, but
            // at zero latency the first frames are heard (PERF-2).
            dry_frames = bypass ? setting_ramp : 0;
            unfiltered_frames = allowed_after > alone ? 0 : setting_ramp;
            gain = gain_target;
            mix = mix_target;
            width = width_target;
            gain_ramp = mix_ramp = width_ramp = 0;
        }
        started = true;
        if (holding() && !same_settings(given, held_settings()))
            held_frames += frames;
        const bool transition = previous || adopted.load(std::memory_order_relaxed) != taken ||
                                followed.load(std::memory_order_relaxed) != number_of(chosen) ||
                                playing_slot.load(std::memory_order_relaxed) != current->slot;
        bool invalid_input = false, invalid_output = false;
        // PERF-56: a callback longer than the scratch is processed in chunks;
        // every ramp, the crossfade and the dry delay carry across them.
        for (std::size_t offset = 0; offset < frames;) {
            // EDGE-4: a request made during a crossfade is followed from the
            // frame after it, whatever the callback's size.
            if (!previous && !apart)
                follow(applied);
            // A chunk is heard from the new filter throughout or not at all.
            const bool unheard = waiting();
            // EDGE-20: what waits for the filter before to go starts at the
            // frame after its last, whatever the callback's size.
            auto n = std::min({frames - offset, chunk, stage->release(!previous, alone)});
            const bool filtered_only = allowed_after > alone;
            if (unheard)
                n = std::min(n, current->left);
            else if (previous && (stage->used() || (slots[0] && slots[1]) ||
                                  (filtered_only && allowed_after != never)))
                n = std::min(n, crossfade - fade);
            if (apart && !previous)
                n = std::min(n, rest ? rest : setting_ramp - level_frames);
            const bool first_heard = previous && !unheard && !fade;
            // PERF-7: each input checked once, here, in its own type (a
            // finite float is always within float range), and the engine
            // trusts it. A channel the host does not give is zeros for the
            // dry signal and null for the engines; with none at all, the
            // engines get no input, which is silence.
            bool any_input = false, sound = false;
            for (std::size_t c = 0; c < inputs; ++c) {
                float* const to = input.data() + c * chunk;
                const T* const from = c < in.size() ? in[c] : nullptr;
                input_at[c] = from ? to : nullptr;
                if (!from) {
                    std::fill_n(to, n, 0.f);
                    continue;
                }
                any_input = true;
                for (std::size_t t = 0; t < n; ++t) {
                    const T v = from[offset + t];
                    bool valid = std::isfinite(v);
                    if constexpr (!std::is_same_v<T, float>)
                        valid = valid && std::abs(v) <= std::numeric_limits<float>::max();
                    invalid_input = invalid_input || !valid;
                    to[t] = valid ? static_cast<float>(v) : 0.f;
                    sound |= to[t] != 0;
                }
            }
            silent_input = sound ? 0 : std::min(silent_input + n, all_silent);
            // PLUG-23: an engine with fewer inputs than the host reads the
            // host's first inputs, one for each of the filter's, and the
            // others are ignored (a filter with a dry signal has as many
            // outputs as inputs, so the dry signal reads only those).
            const auto run = [&](Engine& engine, const std::vector<float*>& to) noexcept {
                const auto from =
                    any_input
                        ? std::span<const float* const>(input_at).first(engine.input_channels())
                        : std::span<const float* const>();
                detail::EngineAccess::process_checked(engine, from, to, n);
            };
            run(current->engine, wet_at);
            if (previous)
                run(previous->engine, old_at);
            // EDGE-4: the other of the pair hears everything too.
            if (auto* const other = partner()) {
                run(other->engine, unheard_at);
                other->left -= std::min(other->left, n);
            }
            // EDGE-4: 0 times an infinite value is not 0, and what nobody hears
            // yet must not stop what plays.
            if (unheard)
                for (auto* const to : wet_at)
                    std::fill_n(to, n, 0.f);
            // PERF-24: each output sample is one sum, the same for every
            // transition: the new filter's output (wet), the old filter's during
            // a replacement (old_wet) and the dry signal, each times a share that
            // depends only on the frame. The shares come first, a frame at a
            // time, as the ramps advance; then each channel is mixed with them.
            // PERF-7: in the steady state (over 99.9% of callbacks) nothing
            // ramps, so every frame's shares are the first frame's, and the
            // mix reads the wet and dry ones as constants. The outgoing
            // filter's gain may still be ramping, but nothing reads it until
            // a replacement sets it afresh.
            const bool steady = !previous && !gain_ramp && !mix_ramp && !width_ramp &&
                                dry_frames == (bypass ? setting_ramp : 0) &&
                                unfiltered_frames == (filtered_only ? 0 : setting_ramp) && !apart &&
                                (!muted || !level_frames);
            const std::size_t varying = steady ? 1 : n;
            for (std::size_t t = 0; t < varying; ++t) {
                float blend = 1;
                if (previous) {
                    if (unheard) {
                        blend = 0;
                    } else {
                        fade = std::min(crossfade, fade + 1);
                        blend = static_cast<float>(fade) / static_cast<float>(crossfade);
                    }
                }
                if (bypass && dry_frames < setting_ramp)
                    ++dry_frames;
                else if (!bypass && dry_frames)
                    --dry_frames;
                if (filtered_only && unfiltered_frames)
                    --unfiltered_frames;
                else if (!filtered_only && unfiltered_frames < setting_ramp)
                    ++unfiltered_frames;
                if (gain_ramp && --gain_ramp)
                    gain += gain_step;
                else
                    gain = gain_target;
                if (previous_gain_ramp && --previous_gain_ramp)
                    previous_gain += previous_gain_step;
                else
                    previous_gain = previous_gain_target;
                if (mix_ramp && --mix_ramp)
                    mix += mix_step;
                else
                    mix = mix_target;
                if (previous_mix_ramp && --previous_mix_ramp)
                    previous_mix += previous_mix_step;
                else
                    previous_mix = previous_mix_target;
                if (width_ramp && --width_ramp)
                    width += width_step;
                else
                    width = width_target;
                if (previous_width_ramp && --previous_width_ramp)
                    previous_width += previous_width_step;
                else
                    previous_width = previous_width_target;
                if (muted && level_frames)
                    --level_frames;
                else if (!muted && apart && !previous && !rest)
                    ++level_frames;
                if (previous_muted && previous_level_frames)
                    --previous_level_frames;
                // PLUG-23: each filter mixes with its own dry rule: Mix applies
                // only to a filter with a dry signal (otherwise it is fully
                // wet), and bypass passes the dry signal only as far as such a
                // filter plays. While a filter with a dry signal replaces one
                // without, or the reverse, each one's wet and dry shares fade
                // with the crossfade, so neither bypass nor Mix jumps. A muted
                // filter's dry share ramps and stays silent with it (a failed
                // first load passes nothing, with one output too).
                const bool dry_now = current->dry, dry_before = previous && previous->dry;
                const double now = blend, before = 1.0 - now;
                // EDGE-20: with no unfiltered sound allowed, every filter plays
                // as one without a dry signal does, and an empty instance's
                // input not at all: `allowed` is its share, 1 for a filter.
                const double unfiltered = share(unfiltered_frames);
                // EDGE-26: with none allowed, one speaker's sound may not reach
                // another's either.
                width_at[t] = 1 + (double(width) - 1) * unfiltered;
                old_width_at[t] = 1 + (double(previous_width) - 1) * unfiltered;
                const auto mix_of = [&](const Prepared* p, bool has_dry, float at) {
                    if (!has_dry || p->plain)
                        return 1.;
                    return p->unfiltered || unfiltered_frames == setting_ramp
                               ? double(at)
                               : 1.0 - (1.0 - at) * unfiltered;
                };
                const double mix_now = mix_of(current, dry_now, mix);
                const double mix_before = mix_of(previous, dry_before, previous_mix);
                const double allowed = current->unfiltered ? unfiltered : 1.;
                const double allowed_before = previous && previous->unfiltered ? unfiltered : 1.;
                const double level = share(level_frames);
                const double previous_level = previous ? share(previous_level_frames) : 1.0;
                const double gain_before = previous ? previous_gain : gain;
                // Bypass's share of the output, and what it passes: the dry
                // signal of whichever filters have one, as far as each plays.
                const double bypassed = share(dry_frames);
                const double passed =
                    (dry_now ? now * level : 0.0) + (dry_before ? before * previous_level : 0.0);
                const double played = 1.0 - bypassed;
                wet_share[t] = played * now * mix_now * gain * level * allowed;
                old_share[t] =
                    played * before * mix_before * gain_before * previous_level * allowed_before;
                dry_share[t] =
                    played * (now * (1.0 - mix_now) * level * allowed +
                              before * (1.0 - mix_before) * previous_level * allowed_before) +
                    bypassed * passed * unfiltered;
            }
            if (current->widens && !unheard)
                widen(wet_at, width_at, n, steady);
            if (previous && previous->widens)
                widen(old_at, old_width_at, n, false);
            // Bypass passes input c to output c when the filter has a dry
            // signal (dry_signal_rule()); otherwise it plays silence on every
            // output, as a crossover must not send full-range audio to a
            // driver. With a dry signal, outputs <= inputs.
            // EDGE-13: a line as long as a filter's own delay is filled whatever
            // plays, for the filter that follows.
            const bool any_dry =
                current->dry || (previous && previous->dry) || (own_delay && outputs <= inputs);
            // The old filter's output only while it plays: what it last wrote
            // may be infinite, and 0 times that is not 0.
            const bool fading = previous != nullptr;
            const auto fall = static_cast<float>(std::exp(-meter_fall * static_cast<double>(n)));
            // One output loop, built twice: with the shares as constants it
            // reads no share array. The sums are the same, so the output is
            // the same bit for bit (native.host's long_callbacks_chunked).
            const auto mix_outputs = [&](auto wet_at_frame, auto dry_at_frame) {
                for (std::size_t c = 0; c < outputs; ++c) {
                    T* const to = c < out.size() ? out[c] : nullptr;
                    const float* const new_wet = wet_at[c];
                    const float* const old = old_at[c];
                    // Only with a dry signal, which needs this output's input.
                    const float* const host_input = any_dry ? input.data() + c * chunk : nullptr;
                    float* const line = dry.data() + c * dry_line;
                    std::size_t position = dry_position;
                    bool zero = true;
                    float peak = 0; // PLUG-10: what this channel played in this chunk.
                    std::uint64_t overs = 0;
                    for (std::size_t t = 0; t < n; ++t) {
                        const float dry_input = any_dry ? host_input[t] : 0.f;
                        float dry_value =
                            dry_input; // At zero latency the dry signal is not delayed.
                        if (dry_line) {
                            dry_value = line[position];
                            line[position] = dry_input;
                            if (++position == dry_line)
                                position = 0;
                        }
                        // With the defaults (gain 1, mix 1, no transition) the wet
                        // share is exactly 1 and the others 0, so every value is the
                        // filter's output, as before the settings existed.
                        double value = wet_at_frame(t) * new_wet[t] + dry_at_frame(t) * dry_value;
                        if (fading)
                            value += old_share[t] * old[t];
                        if (!std::isfinite(value) ||
                            std::abs(value) > std::numeric_limits<float>::max()) {
                            value = 0;
                            invalid_output = true;
                        }
                        const auto sample = static_cast<T>(value);
                        zero = zero && sample == 0;
                        // PLUG-10: what the host receives, in its own type.
                        const T magnitude = std::abs(sample);
                        peak = std::max(peak, static_cast<float>(magnitude));
                        overs += magnitude > T(1) ? 1 : 0;
                        if (to)
                            to[offset + t] = sample;
                    }
                    chunk_zero[c] = zero;
                    // A channel the host gave no buffer for reaches nobody, so
                    // it reads as silence.
                    chunk_peak[c] = to ? peak : 0;
                    chunk_overs[c] = to ? overs : 0;
                }
            };
            if (steady)
                mix_outputs([w = wet_share[0]](std::size_t) { return w; },
                            [d = dry_share[0]](std::size_t) { return d; });
            else
                mix_outputs([&](std::size_t t) { return wet_share[t]; },
                            [&](std::size_t t) { return dry_share[t]; });
            if (dry_line)
                dry_position = (dry_position + n) % dry_line;
            // EDGE-20: each output's own settings, and what the host then
            // receives, for the meters and the silence flag.
            for (std::size_t c = 0; c < outputs; ++c) {
                T* const to = c < out.size() && out[c] ? out[c] + offset : nullptr;
                if (const auto played = stage->process(c, to, n)) {
                    chunk_peak[c] = played->peak;
                    chunk_overs[c] = played->overs;
                    chunk_zero[c] = played->zero;
                }
                if (!chunk_zero[c] && c < 64)
                    silent &= ~(std::uint64_t{1} << c);
            }
            stage->advance(n);
            if (!previous && stage->clear() && heard_alone.load(std::memory_order_relaxed) != alone)
                heard_alone.store(alone, std::memory_order_release);
            publish_meters(n, fall, first_heard);
            if (unheard)
                current->left -= n;
            // Retired as soon as its crossfade ends, as a run of shorter
            // callbacks would.
            if (previous && fade == crossfade)
                leave_previous();
            else if (rest)
                rest -= n;
            else if (apart && !previous)
                apart = !muted && level_frames < setting_ramp;
            offset += n;
        }
        saving.store(saved_wait(), std::memory_order_relaxed);
        if (transition)
            note_transition();
        if (invalid_input)
            count(rejected_input);
        if (invalid_output) {
            count(output_overflow);
            reset();
        }
        return true;
    }
};
void HostProcessor::Reclaimer::run() noexcept {
    std::unique_lock lock(mutex_);
    while (!stopping_ && !watched_.empty()) {
        if (wake_.wait_for(lock, period, [&] { return stopping_; }))
            break;
        // The retired filters are taken under the lock, so no processor
        // leaves (is destroyed) meanwhile, and freed outside it: freeing an
        // engine can wait (FFTW's planner lock), and a publication or a
        // processor's destruction should not wait with it. A processor whose
        // host stopped (reset()) has nothing left to fade, so it is no
        // longer watched; what its next callback retires is freed at the
        // next publication or collect(), like a filter published while no
        // audio plays.
        Impl::Prepared* taken = nullptr;
        std::erase_if(watched_, [&](Impl* impl) {
            const bool stopped = !impl->playing.load(std::memory_order_acquire);
            auto* item = impl->retired.exchange(nullptr, std::memory_order_acq_rel);
            while (item) {
                auto* next = item->next_retired;
                item->next_retired = taken;
                taken = item;
                item = next;
            }
            return stopped || impl->settled();
        });
        if (taken) {
            lock.unlock();
            Impl::free(taken);
            lock.lock();
        }
    }
    running_ = false;
}
namespace {
std::size_t offered_latency(std::size_t frames) {
    if (std::ranges::find(host_latencies, frames) == host_latencies.end())
        throw std::invalid_argument("the latency " + std::to_string(frames) +
                                    " frames is not one the plug-ins offer (0, or 64 to 4096 "
                                    "frames in powers of two)");
    return frames;
}
// HostPlayback::filter is never null when built by filter_playback() or
// HostFilter; a default-constructed one is refused rather than dereferenced.
// PLUG-57: `use` gets the filter as it plays, laid out on each channel here,
// only where a processor is built from it, and for no longer.
template <class Use> decltype(auto) with_played(const HostPlayback& p, Use&& use) {
    if (!p.filter)
        throw std::invalid_argument("no filter to play");
    if (!p.each_channel && !p.delay_frames)
        return use(*p.filter);
    auto laid_out = p.each_channel ? on_each_channel(*p.filter, p.each_channel) : *p.filter;
    if (p.delay_frames) {
        laid_out.output_delays.resize(laid_out.output_channels);
        for (auto& delay : laid_out.output_delays)
            delay += p.delay_frames;
    }
    return use(laid_out);
}
// LV2-10: HostProcessor::serial(), never repeated in the process.
std::uint64_t next_serial() noexcept {
    static std::atomic<std::uint64_t> last{0};
    return last.fetch_add(1, std::memory_order_relaxed) + 1;
}
} // namespace
namespace {
// EDGE-4: `p` as one side of a comparison: without a level when levels are not
// matched, so that what plays until it is heard keeps its own matching.
HostPlayback side(const HostPlayback& p, bool match_levels) {
    auto one = p;
    one.partner.reset();
    if (!match_levels)
        one.level_db.reset();
    return one;
}
} // namespace
HostProcessor::HostProcessor(const HostPlayback& p, std::size_t maximum,
                             const HostSettings& settings, std::size_t inputs)
    : impl_(with_played(p,
                        [&](const Configuration& c) {
                            return std::make_unique<Impl>(
                                c, side(p, p.match_levels || !p.partner), maximum,
                                offered_latency(settings.latency), settings, inputs);
                        })),
      serial_(next_serial()) {
    if (p.partner)
        publish(prepare(side(*p.partner, p.match_levels), 1));
    set_match_levels(p.match_levels);
}
HostProcessor::HostProcessor(const HostPlayback& p, std::size_t maximum, AnyLatency block)
    : impl_(with_played(p,
                        [&](const Configuration& c) {
                            return std::make_unique<Impl>(c, p, maximum, block.frames,
                                                          HostSettings{}, 0);
                        })),
      serial_(next_serial()) {}
HostProcessor::~HostProcessor() = default;
void HostProcessor::replace(const HostPlayback& p) {
    publish(prepare(p));
}
void HostProcessor::replace(const HostPlayback& p, std::size_t slot) {
    publish(prepare(p, slot));
}
struct HostProcessor::Replacement::Data {
    const Impl* owner = nullptr;
    std::unique_ptr<Impl::Prepared> prepared;
    // EDGE-4, of a whole playback (prepare() without a slot).
    std::unique_ptr<Impl::Prepared> beside; // The other filter, when both are new.
    std::optional<HostPlayback> held{};     // The one that plays on in `held_slot`.
    std::size_t held_slot = 0;
    std::optional<HostSettings> settings{};
    double offset_db = 0;
    bool alone = false, left_alone = false, match_levels = false;
    std::optional<std::size_t> own_delay{}; // HostPlayback::own_delay_frames.
};
HostProcessor::Replacement::Replacement(std::unique_ptr<Data> data) noexcept
    : data_(std::move(data)) {}
HostProcessor::Replacement::Replacement(Replacement&&) noexcept = default;
HostProcessor::Replacement& HostProcessor::Replacement::operator=(Replacement&&) noexcept = default;
HostProcessor::Replacement::~Replacement() = default;
HostProcessor::Replacement HostProcessor::prepare(const HostPlayback& p, std::size_t slot) const {
    auto prepared =
        with_played(p, [&](const Configuration& c) { return impl_->prepare(c, p, slot); });
    // Member by member: Apple Clang lacks parenthesized aggregate initialization.
    auto data = std::make_unique<Replacement::Data>();
    data->owner = impl_.get();
    data->prepared = std::move(prepared);
    return Replacement(std::move(data));
}
HostProcessor::Replacement HostProcessor::prepare(const HostPlayback& p) const {
    // What keep() refused: a filter held where it is wanted plays on beside the
    // new one, unless it still waits: what comes with it now must not reach the
    // one before it. A held one on the other side is prepared again with it, as
    // for a comparison restored whole, and so is one whose level changes, which
    // may change what plays now, and one whose settings do.
    const auto plays = impl_->to_play(), other = plays ^ 1;
    const auto one = side(p, p.match_levels);
    const auto beside = p.partner ? std::optional(side(*p.partner, p.match_levels)) : std::nullopt;
    const bool keeps_other =
        beside && impl_->held(*beside) == other && impl_->as_loud(*beside, other, p.match_levels);
    const bool keeps_one = beside && !keeps_other && impl_->held(one) == plays &&
                           !waiting_frames() && !(p.settings && impl_->new_settings(p));
    auto r = keeps_one ? prepare(*beside, other) : prepare(one, plays);
    if (!same_filter_delay(p)) // After what does not suit this processor at all.
        throw std::invalid_argument("a replacement must keep the filter delay reported");
    auto& data = *r.data_;
    data.own_delay = p.own_delay_frames;
    if (keeps_one || keeps_other) {
        data.held = keeps_one ? one : *beside;
        data.held_slot = keeps_one ? plays : other;
    } else if (beside) {
        data.beside = std::move(prepare(*beside, other).data_->prepared);
    }
    data.alone = !beside;
    data.left_alone = p.left_alone;
    data.settings = p.settings;
    data.offset_db = p.offset_db;
    data.match_levels = p.match_levels;
    return r;
}
void HostProcessor::bring_gain_mode(GainMode mode) noexcept {
    impl_->bring_gain_mode(mode);
}
void HostProcessor::drop_brought_gain_mode() noexcept {
    impl_->brought_mode.store(GainMode::set, std::memory_order_relaxed);
}
void HostProcessor::publish(Replacement&& r) noexcept {
    // A Replacement from another processor, or one already published, is ignored.
    if (r.data_ && r.data_->owner == impl_.get() && r.data_->prepared) {
        auto& data = *r.data_;
        const auto slot = data.prepared->slot;
        const bool pair = data.beside != nullptr;
        impl_->drop_hold();
        // Never turned off for a filter to come: side() leaves out its level,
        // and what plays until then stays matched.
        if (data.match_levels)
            set_match_levels(true);
        if (data.held)
            impl_->update(*data.held, data.held_slot);
        if (data.alone && data.left_alone)
            impl_->hold(impl_->published.load(std::memory_order_relaxed) + 1, data.offset_db,
                        data.settings);
        impl_->publish(std::move(data.prepared), std::move(data.beside), pair);
        if (data.alone)
            impl_->remove(slot ^ 1);
        if (data.own_delay)
            impl_->took_delay(*data.own_delay, data.settings);
    }
    r.data_.reset();
}
bool HostProcessor::publish(Replacement&& r, Replacement&& other, std::size_t plays) noexcept {
    const auto mine = [this](const Replacement& of) {
        return of.data_ && of.data_->owner == impl_.get() && of.data_->prepared;
    };
    const bool pair = mine(r) && mine(other) &&
                      r.data_->prepared->slot != other.data_->prepared->slot && plays < 2;
    if (pair) {
        auto &first = r.data_->prepared, &second = other.data_->prepared;
        if (first->slot != plays)
            std::swap(first, second);
        impl_->publish(std::move(first), std::move(second), true);
    }
    r.data_.reset();
    other.data_.reset();
    return pair;
}
bool HostProcessor::remove(std::size_t slot) noexcept {
    return slot < 2 && impl_->remove(slot);
}
bool HostProcessor::select(std::size_t slot) noexcept {
    if (slot >= 2 || !(impl_->filled.load(std::memory_order_acquire) >> slot & 1))
        return false;
    impl_->request(slot, 0);
    return true;
}
void HostProcessor::set_match_levels(bool on) noexcept {
    impl_->matching.store(on, std::memory_order_relaxed);
}
void HostProcessor::collect() noexcept {
    impl_->collect();
}
bool HostProcessor::has_retired() const noexcept {
    return impl_->retired.load(std::memory_order_acquire) != nullptr;
}
void HostProcessor::reset() noexcept {
    impl_->reset();
}
void HostProcessor::set_bypass(bool value) noexcept {
    impl_->bypass = value;
}
void HostProcessor::set_gain_db(double db) noexcept {
    db = clamp_gain_db(db);
    if (db == impl_->set_db)
        return;
    impl_->set_db = db;
    impl_->given.gain = gain_from_db(db);
    impl_->given_gain.store(impl_->given.gain, std::memory_order_relaxed);
}
void HostProcessor::set_mix(double mix) noexcept {
    impl_->given.mix = static_cast<float>(clamp_mix(mix));
    impl_->given_mix.store(impl_->given.mix, std::memory_order_relaxed);
}
void HostProcessor::set_gain_mode(GainMode mode) noexcept {
    impl_->given.mode = mode;
    impl_->given_mode.store(mode, std::memory_order_relaxed);
}
void HostProcessor::set_match_loudness(bool on) noexcept {
    impl_->given.match_loudness = on;
    impl_->given_match_loudness.store(on, std::memory_order_relaxed);
}
void HostProcessor::set_width(double width) noexcept {
    impl_->given.width = static_cast<float>(clamp_width(width));
    impl_->given_width.store(impl_->given.width, std::memory_order_relaxed);
}
std::size_t HostProcessor::max_output_delay_frames(int rate) noexcept {
    return rate > 0 ? static_cast<std::size_t>(std::llround(rate * max_output_delay_ms / 1000)) : 0;
}
void HostProcessor::set_outputs(std::span<const HostOutputPlay> plays,
                                std::uint64_t after) noexcept {
    impl_->stage->set(plays, after, impl_->heard_alone.load(std::memory_order_acquire));
}
int HostProcessor::sample_rate() const noexcept {
    return impl_->rate;
}
void HostProcessor::set_never_unfiltered(bool on, std::uint64_t after) noexcept {
    auto& allowed = impl_->unfiltered_after;
    // Off already, it may wait for an earlier filter, whose turn comes first.
    allowed.store(on ? Impl::never : std::min(after, allowed.load(std::memory_order_relaxed)),
                  std::memory_order_relaxed);
}
void HostProcessor::update_gains(const FilterGains& gains, std::size_t slot) noexcept {
    if (slot < 2 && impl_->latest[slot])
        impl_->latest[slot]->set_gains(gains);
}
void HostProcessor::update_level(const std::optional<double>& level_db, double offset_db,
                                 std::size_t slot) noexcept {
    if (slot < 2 && impl_->latest[slot])
        impl_->latest[slot]->set_level(level_db, offset_db);
}
bool HostProcessor::keep(const HostPlayback& playback, std::size_t slot) noexcept {
    // HostFilter vouches that the filter is the one published last; a
    // processor that met a fault starts afresh instead, as it did before
    // PLUG-38. A muted processor never plays an accepted filter (mute() and
    // silence() follow a failed first load), so it never gets here. The
    // load's commit then clears the fault baseline as for any accepted load:
    // a fault the audio thread counts between this check and that commit is
    // logged by the next observe() but not shown as Fault, a window of a few
    // instructions on the control side.
    if (!playback.playing || impl_->faults_since_clear() || slot >= 2 || !impl_->latest[slot])
        return false;
    // EDGE-4: while that filter waits, settings that come with it again must
    // not reach the one before, so it starts its wait again with them.
    if (waiting_frames() && (playback.settings || playback.unknown_settings))
        return false;
    impl_->update(playback, slot);
    return true;
}
bool HostProcessor::keep(const HostPlayback& p) noexcept {
    const auto slot = impl_->held(p);
    if (!slot || !same_filter_delay(p) || (p.partner && impl_->held(*p.partner) != (*slot ^ 1)))
        return false;
    const bool switches = *slot != impl_->to_play();
    if (!p.partner && p.left_alone) {
        impl_->hold(impl_->latest[*slot]->number, p.offset_db, p.settings);
    } else if (waiting_frames()) {
        // What plays keeps its settings and level until the filter that waits
        // is heard, and those of that filter would be lost if the other took
        // its turn, so only what changes nothing is kept.
        if (switches || p.settings || p.unknown_settings || !impl_->pair_as_loud(p, *slot) ||
            (p.partner && p.match_levels != impl_->matching.load(std::memory_order_relaxed)))
            return false;
    } else if (switches && !impl_->only_switches(p, *slot)) {
        return false;
    }
    if (p.partner || !p.left_alone)
        impl_->drop_hold();
    impl_->update(p, *slot, p.match_levels);
    if (p.partner) {
        impl_->update(*p.partner, *slot ^ 1, p.match_levels);
        set_match_levels(p.match_levels);
        if (switches)
            select(*slot);
    } else {
        impl_->remove(*slot ^ 1); // The filter left takes over if it did not play.
    }
    impl_->took_delay(p.own_delay_frames, p.settings);
    return true;
}
void HostProcessor::play(const HostPlayback& playback) {
    if (!keep(playback))
        replace(playback);
}
std::optional<std::size_t> HostProcessor::waiting_frames() const noexcept {
    const auto& i = *impl_;
    if (!i.playing.load(std::memory_order_acquire))
        return std::nullopt;
    // A filter to be heard, or a slot asked for, that the audio thread has not
    // taken yet: as long as it would wait now.
    if (i.adopted.load(std::memory_order_acquire) != i.published.load(std::memory_order_acquire) &&
        i.published_plays.load(std::memory_order_acquire))
        return i.wait_for(i.published_wait.load(std::memory_order_relaxed),
                          i.saving.load(std::memory_order_relaxed));
    const auto asked = i.choice.load(std::memory_order_acquire);
    if (!(asked & Impl::brought_choice) &&
        i.followed.load(std::memory_order_acquire) < Impl::number_of(asked) &&
        i.playing_slot.load(std::memory_order_relaxed) != (asked & 1))
        return i.partner_wait.load(std::memory_order_relaxed);
    const auto left = i.wait_left.load(std::memory_order_relaxed);
    return left ? std::optional(left - 1) : std::nullopt;
}
std::size_t HostProcessor::playing_slot() const noexcept {
    return impl_->playing_slot.load(std::memory_order_relaxed);
}
std::uint64_t HostProcessor::publications() const noexcept {
    return impl_->published.load(std::memory_order_acquire);
}
std::uint64_t HostProcessor::playing_publication() const noexcept {
    return impl_->latest[impl_->to_play()]->number;
}
void HostProcessor::mute() noexcept {
    mute(publications());
}
void HostProcessor::mute(std::uint64_t through) noexcept {
    impl_->mute(through);
}
void HostProcessor::silence() noexcept {
    // The control side is the only publisher, so this count is exact.
    silence(impl_->published.load(std::memory_order_relaxed));
}
void HostProcessor::silence(std::uint64_t through) noexcept {
    impl_->silence_through.store(through + 1, std::memory_order_release);
}
std::size_t HostProcessor::latency_frames() const noexcept {
    return impl_->block;
}
std::size_t HostProcessor::filter_delay_frames() const noexcept {
    return impl_->own_delay;
}
bool HostProcessor::same_filter_delay(const HostPlayback& p) const noexcept {
    return impl_->same_filter_delay(p);
}
bool HostProcessor::set_report_filter_delay(bool on) noexcept {
    if (impl_->own_delay != (on ? impl_->latest_delay : 0))
        return false;
    impl_->reports_delay = on;
    return true;
}
std::size_t HostProcessor::tail_frames() const noexcept {
    return impl_->tail.load() + impl_->stage->tail();
}
HostFaults HostProcessor::faults() const noexcept {
    HostFaults f;
    f.rejected_input = impl_->rejected_input.load(std::memory_order_relaxed);
    f.output_overflow = impl_->output_overflow.load(std::memory_order_relaxed);
    f.invalid_call = impl_->invalid_call.load(std::memory_order_relaxed);
    return f;
}
HostFaults HostProcessor::clear_faults() noexcept {
    const auto snapshot = faults();
    impl_->faults_cleared.store(snapshot.total(), std::memory_order_release);
    return snapshot;
}
void HostProcessor::hold_fault_signal(bool held) noexcept {
    impl_->signal_held.store(held, std::memory_order_release);
}
bool HostProcessor::faults_since_clear() const noexcept {
    return impl_->faults_since_clear();
}
bool HostProcessor::fault_to_signal() const noexcept {
    const auto cleared = impl_->faults_cleared.load(std::memory_order_acquire);
    return impl_->fault_total() > cleared &&
           impl_->faults_signalled.load(std::memory_order_relaxed) <= cleared &&
           !impl_->signal_held.load(std::memory_order_acquire);
}
void HostProcessor::fault_signalled() noexcept {
    impl_->faults_signalled.store(impl_->fault_total(), std::memory_order_relaxed);
}
HostMeters HostProcessor::meters() const {
    HostMeters m;
    m.outputs.resize(impl_->outputs);
    m.sample_rate = impl_->rate;
    bool pending = false;
    // A reading that overlapped the audio thread's change (the sequence was
    // odd, or moved) is read again, so the peaks, counts, levels and frames
    // are all of one moment.
    for (;;) {
        const auto before = impl_->meter_writes.load(std::memory_order_acquire);
        if (before % 2) {
            std::this_thread::yield();
            continue;
        }
        for (std::size_t c = 0; c < impl_->outputs; ++c) {
            const auto& from = impl_->meters[c];
            auto& to = m.outputs[c];
            to.peak = std::bit_cast<float>(from.peak.load(std::memory_order_acquire));
            to.level = std::bit_cast<float>(from.level.load(std::memory_order_acquire));
            to.overs = from.overs.load(std::memory_order_acquire);
        }
        m.frames = impl_->metered.load(std::memory_order_acquire);
        pending = impl_->meters_reset_pending();
        if (impl_->meter_writes.load(std::memory_order_relaxed) == before)
            break;
    }
    // EDGE-23: the processing time, all of one moment in the same way.
    auto& time = m.processing;
    for (;;) {
        const auto before = impl_->timing_writes.load(std::memory_order_acquire);
        if (before % 2) {
            std::this_thread::yield();
            continue;
        }
        constexpr auto acquire = std::memory_order_acquire;
        time = {.calls = impl_->timed_calls.load(acquire),
                .nanoseconds = impl_->timed_ns.load(acquire),
                .longest = impl_->longest_ns.load(acquire),
                .overruns = impl_->overruns.load(acquire),
                .frames = impl_->timed_frames.load(acquire),
                .offline = impl_->offline_seen.load(acquire)};
        const bool reset = impl_->timing_reset_pending();
        if (impl_->timing_writes.load(std::memory_order_relaxed) != before)
            continue;
        if (reset) // Asked for and not yet honoured: shown as reset.
            time = {};
        break;
    }
    time.block = max_frames();
    m.waiting = waiting_frames();
    // Clear Peaks was pressed and no audio has come since: as the audio
    // thread will start them, keeping only the level now.
    if (pending) {
        for (auto& o : m.outputs) {
            o.peak = 0;
            o.overs = 0;
        }
        m.frames = 0;
    }
    return m;
}
bool HostProcessor::set_max_frames(std::size_t frames) noexcept {
    return impl_->set_max_frames(frames);
}
std::size_t HostProcessor::max_frames() const noexcept {
    return impl_->maximum.load(std::memory_order_acquire);
}
float HostProcessor::output_level() const noexcept {
    float loudest = 0;
    for (std::size_t c = 0; c < impl_->outputs; ++c)
        loudest = std::max(
            loudest, std::bit_cast<float>(impl_->meters[c].level.load(std::memory_order_relaxed)));
    return loudest;
}
std::uint64_t HostProcessor::output_overs() const noexcept {
    // The audio thread is the meters' writer, so no change can overlap this.
    if (impl_->meters_reset_pending())
        return 0;
    std::uint64_t overs = 0;
    for (std::size_t c = 0; c < impl_->outputs; ++c)
        overs += impl_->meters[c].overs.load(std::memory_order_relaxed);
    return overs;
}
void HostProcessor::reset_meters() noexcept {
    impl_->meter_resets.fetch_add(1, std::memory_order_release);
}
void HostProcessor::count_time(std::chrono::nanoseconds spent, std::size_t frames) noexcept {
    auto& i = *impl_;
    const auto ns = static_cast<std::uint64_t>(std::max<std::chrono::nanoseconds::rep>(
        spent.count(), 0)); // The clock is monotonic; never negative.
    i.write_timing([&] {
        // One writer, so a load and a store suffice.
        constexpr auto relaxed = std::memory_order_relaxed;
        constexpr auto release = std::memory_order_release;
        i.timed_calls.store(i.timed_calls.load(relaxed) + 1, release);
        i.timed_ns.store(i.timed_ns.load(relaxed) + ns, release);
        i.timed_frames.store(i.timed_frames.load(relaxed) + frames, release);
        if (ns > i.longest_ns.load(relaxed))
            i.longest_ns.store(ns, release);
        if (ns > i.budget_ns.load(relaxed))
            i.overruns.store(i.overruns.load(relaxed) + 1, release);
    });
}
void HostProcessor::offline_call() noexcept {
    impl_->write_timing([&] { impl_->offline_seen.store(true, std::memory_order_release); });
}
std::uint64_t HostProcessor::silent_outputs() const noexcept {
    return impl_->silent;
}
void HostProcessor::refuse_call() noexcept {
    Impl::count(impl_->invalid_call);
}
bool HostProcessor::process(std::span<const float* const> in, std::span<float* const> out,
                            std::size_t n) noexcept {
    // PERF-15: the whole call (conversion, gain, mixing and the engines) runs
    // with subnormals flushed to zero; the host's mode is restored on return.
    const detail::ScopedFlushDenormals flush;
    return impl_->process(in, out, n);
}
bool HostProcessor::process(std::span<const double* const> in, std::span<double* const> out,
                            std::size_t n) noexcept {
    // PERF-15: the whole call (conversion, gain, mixing and the engines) runs
    // with subnormals flushed to zero; the host's mode is restored on return.
    const detail::ScopedFlushDenormals flush;
    return impl_->process(in, out, n);
}
} // namespace convolver
