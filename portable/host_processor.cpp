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
#include <cassert>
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
// rate. Gain, Mix, Width, bypass and mute ramp linearly for 64 frames' worth at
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
// EDGE-4: a filter of a bank that was idle hears the last of the input so many
// times faster than real time before it plays. Its own engine sets the pace,
// from one (no replay) to sixteen, independently of the callback (PERF-87).
std::size_t catch_up_of(const Engine& engine) noexcept {
    constexpr std::size_t fastest = 16, budget = 65536;
    using Access = detail::EngineAccess;
    const auto work =
        std::max<std::size_t>(Access::work_per_frame(engine, Access::Work::replay_budget), 1);
    return std::clamp<std::size_t>(budget / work, 1, fastest);
}
// How long one that has to have heard `whole` frames waits if all of them were
// kept. What came since counts too, so the oldest are left out.
constexpr std::size_t caught_up_after(std::size_t whole, std::size_t catch_up) noexcept {
    return whole / catch_up + (whole % catch_up ? 1 : 0);
}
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
    // EDGE-4: each processor numbers the filters it holds by place, 0 to 7.
    static constexpr std::size_t places = max_bank_slots, no_place = places;
    // EDGE-4: the last of the input, for a filter that starts late.
    struct History {
        std::vector<float> samples; // `frames` for each input.
        std::size_t frames;
        History(std::size_t channels, std::size_t frames_)
            : samples(channels * frames_), frames(frames_) {}
    };
    enum class Feed { idle, live, from_history };
    struct Prepared {
        // None for a filter that is only known (HostPlayback::unprepared).
        std::optional<Engine> engine;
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
        // EDGE-4: its place, and another handed over with it.
        std::size_t place = 0;
        Prepared* with = nullptr;
        // The request that came with it (`choice`), when the publication
        // chooses what plays.
        std::uint64_t chooses = 0;
        // EDGE-4: how much of its tail it hears before it fades in when it
        // replaces what plays, after the Latency block whose output it has not
        // made yet (wait_for()); beside what plays it hears all of `tail`.
        std::size_t wait, tail;
        std::size_t catch_up = 1; // catch_up_of() its engine.
        // Audio thread: how much of that is left; how much of what `history`
        // holds it has yet to hear; and whether it is given the input at all.
        std::size_t left = 0, behind = 0;
        // Only a filter started from history can yield its turn. A fresh
        // load needs every incoming sample, even during another's fade.
        Feed feed = Feed::idle;
        bool runs() const noexcept {
            return feed != Feed::idle;
        }
        bool can_yield() const noexcept {
            return feed == Feed::from_history && left;
        }
        // EDGE-4: No filter as a side of a comparison (HostPlayback::plain).
        bool plain;
        // HostPlayback::level_db, 0 when the filter has none and is not
        // matched, and offset_db, as factors.
        std::atomic<float> loudness, offset;
        // EDGE-4: the settings that came with it (HostPlayback::settings).
        std::optional<HostSettings> settings;
        bool unknown_settings; // HostPlayback::unknown_settings.
        // They came with a whole playback (Replacement::Data::whole), so they
        // are for whichever of its filters is to be heard.
        bool for_all = false;
        // What plays goes with the publication this came with, so whichever of
        // its filters is to be heard waits for `wait` alone.
        bool replaces = false;
        bool at_once; // HostPlayback::at_once.
        bool apart;   // HostPlayback::apart.
        // EDGE-14: what Match loudness multiplies Gain by in Manual mode.
        std::atomic<float> match_loudness{1};
        // EDGE-26: whether Width acts on it: two inputs, two outputs and a dry
        // signal, so that each output is its own input's.
        bool widens;
        // PLUG-23: the engine has the filter's inputs; when the host has
        // more, process() gives it only the filter's (PERF-56: no widened
        // copy of the configuration).
        // PERF-55: the engines of one slot have the same stagger.
        // `c`: the filter of `p` as it plays (with_played()); null when it is
        // only known.
        Prepared(const Configuration* c, const HostPlayback& p, std::size_t block,
                 std::uint64_t instance)
            : dry(p.dry), unfiltered(p.unfiltered), wait(0), tail(0), plain(p.plain),
              settings(p.settings), unknown_settings(p.unknown_settings), at_once(p.at_once),
              apart(p.apart),
              widens(c && detail::width_rule(*c, p.dry && !p.unfiltered && !p.plain).applies()) {
            if (c) {
                engine.emplace(*c, block);
                tail = engine->tail_frames();
                catch_up = catch_up_of(*engine);
                wait = p.at_once ? 0 : std::min(tail, longest_wait(c->sample_rate));
                if (const auto hook = preparing_filter_for_tests)
                    hook();
                detail::EngineAccess::stagger_schedule(*engine, instance);
            }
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
            const auto store = [&](GainMode which, const std::optional<double>& gain_db) {
                const auto i = static_cast<std::size_t>(which);
                figure[i].store(gain_db ? gain_from_db(*gain_db) : 0.f, std::memory_order_relaxed);
            };
            store(GainMode::estimate, gains.estimate_db);
            store(GainMode::no_clipping, gains.no_clipping_db);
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
    // Audio thread. EDGE-4: the filters held, one alone without a comparison;
    // `current`, one of them, plays or takes over next. `previous` plays on
    // while `current` waits and fades out as it fades in: another one held,
    // which stays, or one replaced or removed, which is then retired. `beside`
    // is the one `current` is compared with, perhaps `previous`: it hears
    // everything too, to be heard at once. The others are idle (start()).
    std::array<Prepared*, places> slots{};
    Prepared* current = nullptr;
    Prepared* previous = nullptr;
    Prepared* beside = nullptr;
    // The newest publication taken, and the newest taken when no filter was on
    // its way out: what came with a later one waits for that to go.
    std::uint64_t taken = 0, alone = 0;
    // A request for what plays (request_word()): the one followed last.
    std::uint64_t chosen;
    // The newest: select(), or one a publication brings (Prepared::chooses),
    // which the audio thread follows only from there.
    std::atomic<std::uint64_t> choice;
    static constexpr std::uint64_t brought_choice = 128;
    // Its number, whether a publication brings it, what is to run beside the
    // one that plays (no_place: as switching leaves it) and that one's place.
    static std::uint64_t request_word(std::uint64_t number, std::size_t place,
                                      std::size_t with) noexcept {
        return number << 8 | static_cast<std::uint64_t>(with << 3 | place);
    }
    static std::uint64_t number_of(std::uint64_t request) noexcept {
        return request >> 8;
    }
    static std::size_t place_of(std::uint64_t request) noexcept {
        return static_cast<std::size_t>(request & 7);
    }
    static std::size_t beside_of(std::uint64_t request) noexcept {
        return static_cast<std::size_t>(request >> 3 & 15);
    }
    // Control side writes, any thread reads. A host choice must see both
    // the slot permutation and its permissions from the same publication.
    class SlotMap {
        static_assert(places == 8);
        static constexpr unsigned bits = 3, offered_at = bits * places;
        static constexpr std::uint32_t mask = (1U << offered_at) - 1;
        std::uint32_t word = 0;

        bool permutation() const noexcept {
            unsigned seen = 0;
            for (std::size_t i = 0; i < places; ++i)
                seen |= 1U << slot_at(i);
            return seen == (1U << places) - 1;
        }

      public:
        constexpr SlotMap() noexcept {
            for (std::size_t i = 0; i < places; ++i)
                word |= static_cast<std::uint32_t>(i) << (bits * i);
        }
        bool operator==(const SlotMap&) const = default;
        std::size_t slot_at(std::size_t place) const noexcept {
            assert(place < places);
            return (word >> (bits * place)) & (places - 1);
        }
        std::size_t place_for(std::size_t slot) const noexcept {
            assert(slot < places);
            for (std::size_t i = 0; i < places - 1; ++i)
                if (slot_at(i) == slot)
                    return i;
            assert(slot_at(places - 1) == slot);
            return places - 1;
        }
        // A swap keeps even the empty places a permutation.
        void assign(std::size_t place, std::size_t slot) noexcept {
            const auto other = place_for(slot);
            const auto change = static_cast<std::uint32_t>(slot_at(place) ^ slot);
            word ^= (change << (bits * place)) | (change << (bits * other));
        }
        bool offered(std::size_t place) const noexcept {
            return (word >> (offered_at + place)) & 1;
        }
        SlotMap with_offers(unsigned allowed) const noexcept {
            assert(permutation() && allowed < (1U << places));
            auto map = *this;
            map.word = (word & mask) | (allowed << offered_at);
            return map;
        }
    };
    static_assert(sizeof(SlotMap) == sizeof(std::uint32_t) &&
                  std::atomic<SlotMap>::is_always_lock_free);
    std::atomic<SlotMap> slot_map{SlotMap{}};

    // The host may only choose No filter with protection off.
    struct Offers {
        unsigned available = 0, guarded = 0;
        void add(const HostPlayback& p, std::size_t place) noexcept {
            if (p.offered)
                available |= 1U << place;
            if (p.guarded)
                guarded |= 1U << place;
        }
        unsigned allowed(bool protect) const noexcept {
            return protect ? available & ~guarded : available;
        }
    };
    Offers offers;
    bool withholds = false;
    // The control thread is the only writer.
    void refresh_offers() noexcept {
        const auto map = slot_map.load(std::memory_order_relaxed);
        slot_map.store(map.with_offers(offers.allowed(withholds)), std::memory_order_release);
    }
    // HostProcessor::set_match_levels(). Here to keep the padding low.
    std::atomic<bool> matching{false};
    std::size_t slot_at(std::size_t place) const noexcept {
        return slot_map.load(std::memory_order_acquire).slot_at(place);
    }
    std::size_t place_for(std::size_t slot) const noexcept {
        return slot_map.load(std::memory_order_acquire).place_for(slot);
    }
    // Control side, of a bank whose slots then have the places of `map`: the
    // place of the slot the host chose since request `asked`
    // (HostPlayback::asked), or none if it did not or may not choose it there.
    std::optional<std::size_t> chosen_since(const std::optional<std::uint64_t>& asked,
                                            SlotMap map) const noexcept {
        const auto last = choice.load(std::memory_order_acquire);
        if (!asked || number_of(last) == *asked)
            return std::nullopt;
        const auto place = map.place_for(slot_at(place_of(last)));
        return map.offered(place) ? std::optional(place) : std::nullopt;
    }
    // Control side: remove() empties the place of what was published before
    // this number. Which places are then filled, and which of those can play, a
    // bit each.
    std::array<std::atomic<std::uint64_t>, places> removed_below{};
    std::atomic<unsigned> filled, playable;
    // Odd while the control side holds what it took back from `pending`
    // (take_back()), until the rest of it is pending again.
    std::atomic<std::uint64_t> handing{0};
    // Control side: the filter each place was given last. Only the control
    // side publishes and removes, and a filter is retired only after one of
    // the two, so these are alive for update_gains().
    std::array<Prepared*, places> latest{};
    // Their tails, and how fast each catches up, for waiting_frames().
    std::array<std::atomic<std::size_t>, places> tails{}, catch_ups{};
    // EDGE-4: with a filter that is idle, the input it will start with. The
    // control side hands over a longer one and frees the one before, which
    // the audio thread gives back once nothing reads it.
    std::unique_ptr<History> history;
    std::atomic<History*> new_history{nullptr}, old_history{nullptr};
    std::atomic<std::size_t> history_frames{0}; // Of the newest.
    // Audio thread: where it is written next, how much of it is, and how much
    // input came in all since the start.
    std::size_t history_at = 0, history_held = 0, input_frames = 0;
    std::vector<const float*> history_from;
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
    // a publication in progress only makes it later. A history just being
    // handed back may be missed: the next publication frees it.
    bool settled() const noexcept {
        const auto lost = dropped.load(std::memory_order_acquire);
        const auto made = published.load(std::memory_order_acquire);
        return retirements.load(std::memory_order_acquire) + lost +
                       static_cast<unsigned>(
                           std::popcount(filled.load(std::memory_order_acquire))) ==
                   made + 1 &&
               !retired.load(std::memory_order_acquire) &&
               !new_history.load(std::memory_order_acquire) &&
               !old_history.load(std::memory_order_acquire);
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
    // EDGE-20: and one for each input (HostInputMeter), changed with them.
    struct InputMeter {
        std::atomic<std::uint32_t> peak{0};
        std::atomic<std::uint64_t> full{0};
    };
    std::unique_ptr<InputMeter[]> input_meters;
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
    // And what each input received in it.
    std::vector<HostInputMeter> chunk_input;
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
        for (std::size_t c = 0; c < inputs; ++c) {
            auto& m = input_meters[c];
            const auto held =
                reset ? 0.f : std::bit_cast<float>(m.peak.load(std::memory_order_relaxed));
            m.peak.store(std::bit_cast<std::uint32_t>(std::max(held, chunk_input[c].peak)),
                         std::memory_order_release);
            const auto full = reset ? 0 : m.full.load(std::memory_order_relaxed);
            m.full.store(full + chunk_input[c].full, std::memory_order_release);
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
    // The same for a request: the last one followed, with what runs beside, and
    // how long that one would still wait if it were asked for.
    std::atomic<std::uint64_t> followed;
    std::atomic<std::size_t> partner_wait{0};
    // The place of what is heard now, the one fading in during a crossfade.
    std::atomic<std::size_t> playing_place;
    // Whether the last publication is for the place that plays or is to play.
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
    double set_db = 0; // Last Gain given by the adapter.
    // EDGE-4: settings as the audio thread plays them.
    struct Played {
        float gain = 1;
        GainMode mode = GainMode::set;
        float mix = 1;
        bool match_loudness = false; // EDGE-14
        float width = 1;             // EDGE-26
        bool operator==(const Played&) const = default;
    };
    // PLUG-10: retarget from the last sample heard. Repeating a target
    // at each callback must not restart the ramp. Land exactly on the
    // target. Count back from the endpoint in double: accumulating
    // rounded float steps can overshoot and reverse on the last frame.
    struct Ramp {
        float value = 1, target = 1;
        double step = 0;
        std::size_t left = 0;

        void reset(float to) noexcept {
            value = target = to;
            left = 0;
        }
        void aim(float to, std::size_t frames) noexcept {
            if (to == target)
                return;
            target = to;
            step = (static_cast<double>(to) - value) / static_cast<double>(frames);
            left = frames;
        }
        void advance() noexcept {
            if (left)
                value =
                    --left ? static_cast<float>(target - step * static_cast<double>(left)) : target;
        }
    };
    // A replacement carries all three ramps with the outgoing filter.
    // Each side chooses its gain separately. Mix and Width follow the
    // settings even on a filter that does not use them.
    struct Ramps {
        Ramp gain, mix, width;

        void reset(float level, const Played& settings) noexcept {
            gain.reset(level);
            mix.reset(settings.mix);
            width.reset(settings.width);
        }
        void aim_mix_and_width(const Played& settings, std::size_t frames) noexcept {
            mix.aim(settings.mix, frames);
            width.aim(settings.width, frames);
        }
        bool steady() const noexcept {
            return !gain.left && !mix.left && !width.left;
        }
        void advance() noexcept {
            gain.advance();
            mix.advance();
            width.advance();
        }
    };
    Ramps ramps, outgoing;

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
    // PLUG-119: whether a publication still to be taken brings a new mode
    // (bring_gain_mode()); it may still wait for a crossfade to end.
    bool mode_waits() const noexcept {
        return taken < mode_waits_for.load(std::memory_order_acquire);
    }
    // Whether `current` is the only filter held.
    bool alone_held() const noexcept {
        return std::ranges::count(slots, nullptr) == places - 1;
    }
    // The gain `p`, one of those held, plays at with the current settings.
    float target_gain(const Prepared& p) const noexcept {
        if (is_held(p)) {
            const auto with = held_settings();
            return own_gain(p, with) * held_level.load(std::memory_order_relaxed);
        }
        return target_gain(p, applied) * matched(p);
    }
    // EDGE-4: how far level matching turns `p` down: to the quietest filter
    // held, each at its own gain. One without a loudness, or silent in this
    // mode, takes no part. Exactly 1 for the quietest.
    float matched(const Prepared& p) const noexcept {
        if (!matching.load(std::memory_order_relaxed))
            return 1;
        const auto level = [this](const Prepared& of) {
            return target_gain(of, applied) *
                   of.loudness.load(std::memory_order_acquire); // Before any new hold.
        };
        const float own = level(p);
        float quietest = own;
        for (const auto* const other : slots)
            if (other && other != &p)
                if (const float its = level(*other); its > 0)
                    quietest = std::min(quietest, its);
        return own > 0 && quietest < own ? quietest / own : 1.f;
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
        const bool alone_now = is_held(*current) && alone_held();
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
    // EDGE-4: pause(): the frames asked for, for the audio thread to take; the
    // frames of silence left; and how far all that is heard plays, up to
    // setting_ramp.
    std::atomic<std::size_t> pause_asked{0};
    // PLUG-140: a blind pause survives a stream reset, both before the
    // audio thread takes it and while it counts down. Preparation can
    // finish before either, or hold the last silent frame indefinitely.
    std::atomic<bool> blind_asked{false}, preparing_draw{false};
    // The pauses may overlap. A reset ends only the ordinary one.
    struct PauseFrames {
        std::size_t ordinary = 0, blind = 0;
        bool active() const noexcept {
            return ordinary || blind;
        }
        void cover(std::size_t frames) noexcept {
            auto& left = blind ? blind : ordinary;
            left = std::max(left, frames);
        }
        void advance(bool hold) noexcept {
            const std::size_t last = hold ? 1 : 0;
            if (ordinary > last)
                --ordinary;
            if (blind > last)
                --blind;
        }
    } pause_left;
    std::size_t pause_level = setting_ramp;
    // PERF-88: the request and publications this pause already covers.
    struct PausePlan {
        std::uint64_t request, publication;
        std::size_t wait;
        std::uint64_t elapsed = 0;
    };
    std::optional<PausePlan> covered;
    std::vector<float> pause_share; // Of each frame of a chunk.
    bool muted = false, previous_muted = false;
    // Here to keep the padding low. EDGE-4: the outgoing filter keeps its
    // settings, or just Mix and Width (HostPlayback::unknown_settings);
    // the meters start again when the waiting filter is first heard.
    bool previous_holds = false, previous_mix_and_width_hold = false, meters_follow = false;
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
    static std::size_t checked_slot(std::size_t slot) {
        if (slot >= places)
            throw std::invalid_argument("a processor plays eight filters at most");
        return slot;
    }
    Impl(const Configuration& c, const HostPlayback& p, std::size_t maximum_, std::size_t block_,
         const HostSettings& settings, std::size_t inputs_)
        : rate(c.sample_rate), inputs(std::max(inputs_, c.input_channels)),
          outputs(c.output_channels), chunk(std::min(maximum_, process_chunk)), block(block_),
          latest_delay(p.own_delay_frames),
          own_delay(settings.report_filter_delay ? latest_delay : 0),
          chosen(request_word(0, checked_slot(p.slot), no_place)), choice(chosen),
          filled(1U << p.slot), playable(filled.load()), followed(chosen), playing_place(p.slot),
          reports_delay(settings.report_filter_delay) {
        if (!c.input_channels || !outputs || inputs > max_channel_count ||
            outputs > max_channel_count || !set_max_frames(maximum_) ||
            (inputs_ && inputs_ < c.input_channels) || (p.dry && outputs > inputs))
            throw std::invalid_argument("invalid host channel count or callback capacity");
        const auto place = p.slot;
        auto prepared = std::make_unique<Prepared>(&c, p, block, staggered(place));
        stage.emplace(outputs, max_output_delay_frames(rate), chunk, setting_ramp, crossfade);
        input.resize(inputs * chunk);
        wet.resize(outputs * chunk);
        old_wet.resize(wet.size());
        unheard_wet.resize(wet.size());
        input_at.resize(inputs);
        history_from.resize(inputs);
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
        pause_share.resize(chunk);
        dry.resize(outputs * dry_line);
        meters = std::make_unique<OutputMeter[]>(outputs);
        input_meters = std::make_unique<InputMeter[]>(inputs);
        chunk_input.resize(inputs);
        chunk_peak.resize(outputs);
        chunk_overs.resize(outputs);
        chunk_zero.resize(outputs);
        meter_fall = output_meter_fall_db / 20 * std::numbers::ln10 / rate;
        tail.store(prepared->tail);
        tails[place].store(prepared->tail, std::memory_order_relaxed);
        catch_ups[place].store(prepared->catch_up, std::memory_order_relaxed);
        prepared->place = place;
        prepared->feed = Feed::live;
        current = slots[place] = latest[place] = prepared.release();
        set_db = clamp_gain_db(settings.gain_db);
        applied = given = played(settings);
        given_gain.store(given.gain, std::memory_order_relaxed);
        given_mix.store(given.mix, std::memory_order_relaxed);
        given_mode.store(given.mode, std::memory_order_relaxed);
        given_match_loudness.store(given.match_loudness, std::memory_order_relaxed);
        given_width.store(given.width, std::memory_order_relaxed);
        ramps.reset(target_gain(*current), applied);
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
        return p && slots[p->place] == p;
    }
    // The one of the pair that neither plays nor takes over next.
    Prepared* partner() const noexcept {
        return beside == previous ? nullptr : beside;
    }
    // EDGE-4, audio thread: whether what plays is silent whatever the input:
    // muted (a failed load), without a gain in this mode, or no filter while
    // unfiltered sound may not play.
    bool nothing_plays() const noexcept {
        const auto none = [this](const Prepared& p, bool mute, const Ramps& r) {
            return mute || (p.unfiltered && !unfiltered_frames) ||
                   (r.gain.value == 0 && r.gain.target == 0 && !(p.dry && r.mix.target < 1));
        };
        return previous ? none(*previous, previous_muted, outgoing) : none(*current, muted, ramps);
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
            previous_ceiling = std::min(previous_ceiling, outgoing.gain.target);
        previous_played = applied;
    }
    // Audio thread, at the start of a call: retarget both filters.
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
        ramps.gain.aim(wanted, setting_ramp);
        // One whose settings are now another's plays as it did until it has gone.
        // Only a Gain turned down since acts on it too, by as much.
        if (previous && !previous_keeps && is_held(*current) &&
            held_brings.load(std::memory_order_relaxed)) {
            previous_keeps = true;
            kept_gain = outgoing.gain.target;
            kept_at = held_settings().gain;
        }
        if (previous && previous_keeps) {
            const bool lower = !holding() && !previous_holds && applied.mode == GainMode::set &&
                               applied.gain < kept_at;
            outgoing.gain.aim(lower ? kept_gain * (applied.gain / kept_at) : kept_gain,
                              setting_ramp);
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
            outgoing.gain.aim(t, setting_ramp);
            if (!previous_mix_and_width_hold)
                outgoing.aim_mix_and_width(p, setting_ramp);
        }
        ramps.aim_mix_and_width(is_held(*current) ? held_settings() : applied, setting_ramp);
    }
    ~Impl() {
        registration.leave(); // The reclaimer no longer reads this one.
        if (!stays(previous))
            delete previous;
        for (auto* const p : slots)
            delete p;
        drop(pending.load());
        delete new_history.load();
        collect();
    }
    void collect() noexcept {
        free(retired.exchange(nullptr, std::memory_order_acq_rel));
        delete old_history.exchange(nullptr, std::memory_order_acq_rel);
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
    // PERF-55 and EDGE-4: the places are an eighth of the schedule's period
    // apart, the first two half of it (72 times the golden ratio is 0.4984 past
    // a whole number), so that filters that run together do not do their
    // largest work in one callback.
    std::uint64_t staggered(std::size_t place) const noexcept {
        constexpr std::array<std::uint64_t, places> by{0, 72, 146, 74, 162, 90, 164, 92};
        return instance.number + by[place];
    }
    // `c` is null for a filter that is only known.
    std::unique_ptr<Prepared> prepare(const Configuration* c, const HostPlayback& p,
                                      std::size_t place) const {
        if (c && (c->sample_rate != rate || !c->input_channels || c->input_channels > inputs ||
                  c->output_channels != outputs || (p.dry && outputs > inputs)))
            throw std::invalid_argument("replacement must preserve sample rate and channels");
        auto prepared = std::make_unique<Prepared>(c, p, block, staggered(place));
        prepared->place = place;
        return prepared;
    }
    // Control side: the input to keep for a bank that then holds the places of
    // `playable_then`, the longest tail among them; null when what there is
    // does. Two filters both hear everything and need none.
    std::unique_ptr<History> longer_history(unsigned playable_then, std::size_t longest) const {
        const auto frames = longest + block + chunk;
        if (std::popcount(playable_then) < 3 ||
            frames <= history_frames.load(std::memory_order_relaxed))
            return nullptr;
        return std::make_unique<History>(inputs, frames);
    }
    void publish(std::unique_ptr<History> next) noexcept {
        if (!next)
            return;
        history_frames.store(next->frames, std::memory_order_relaxed);
        delete new_history.exchange(next.release(), std::memory_order_acq_rel);
    }
    // The lowest place but `other` whose filter can play, or no_place.
    static std::size_t lowest(unsigned of, std::size_t other) noexcept {
        of &= ~(1U << other);
        return of ? static_cast<std::size_t>(std::countr_zero(of)) : no_place;
    }
    // Control side: the place whose filter is the one to be heard.
    std::size_t to_play() const noexcept {
        const auto can = playable.load(std::memory_order_relaxed);
        const auto last = place_of(choice.load(std::memory_order_relaxed));
        return can >> last & 1 ? last : lowest(can, last);
    }
    // Control side: the place of the filter that is to run beside that one, or
    // no_place, as the audio thread will find it (pair_up()).
    std::size_t to_compare() const noexcept {
        const auto can = playable.load(std::memory_order_relaxed);
        const auto plays = to_play();
        const auto asked = choice.load(std::memory_order_relaxed),
                   done = followed.load(std::memory_order_acquire);
        const auto suits = [&](std::size_t place) {
            return place != plays && place < places && (can >> place & 1);
        };
        for (const auto place :
             {beside_of(asked), playing_place.load(std::memory_order_relaxed), beside_of(done)})
            if (suits(place))
                return place;
        return lowest(can, plays);
    }
    // Control side: the place that holds the filter of `p`, if HostFilter found
    // it to be one of those held. The caller asks once whether any may play on
    // (faults_since_clear()), as the audio thread may count a fault meanwhile.
    std::optional<std::size_t> held(const HostPlayback& p) const noexcept {
        if (!p.held || *p.held >= places)
            return std::nullopt;
        const auto place = place_for(*p.held);
        return latest[place] && latest[place]->engine.has_value() != p.unprepared
                   ? std::optional(place)
                   : std::nullopt;
    }
    // Control side: whether update() would leave the level of what `place`
    // holds as it is.
    bool as_loud(const HostPlayback& p, std::size_t place, bool match_levels) const noexcept {
        return latest[place]->has_level(match_levels ? p.level_db : std::nullopt, p.offset_db);
    }
    // A filter held that a playback names, and its place.
    struct Kept {
        const HostPlayback* playback = nullptr;
        std::size_t place = 0;
    };
    // The same for every filter of a playback; one alone changes nothing for
    // those that go.
    bool all_as_loud(std::span<const Kept> all, bool match_levels) const noexcept {
        return all.size() == 1 || std::ranges::all_of(all, [&](const Kept& one) {
                   return as_loud(*one.playback, one.place, match_levels);
               });
    }
    // Whether `test` holds for each filter of a whole playback.
    template <class Test> static bool each_of(const HostPlayback& p, const Test& test) {
        return test(p) && (!p.partner || test(*p.partner)) && std::ranges::all_of(p.idle, test);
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
    // Control side: the figures of the filter `place` holds.
    void update(const HostPlayback& p, std::size_t place, bool match_levels = true) noexcept {
        latest[place]->set_gains(p.gains);
        latest[place]->set_level(match_levels ? p.level_db : std::nullopt, p.offset_db);
    }
    // The next request, for `place` with `with` beside it.
    std::uint64_t request(std::size_t place, std::size_t with, std::uint64_t flag) noexcept {
        auto last = choice.load(std::memory_order_relaxed);
        std::uint64_t next = 0;
        do
            next = request_word(number_of(last) + 1, place, with);
        while (!choice.compare_exchange_weak(last, next | flag, std::memory_order_acq_rel,
                                             std::memory_order_relaxed));
        return next;
    }
    // Any thread: asks for the filter in `slot`, if it can play and, for the
    // host, is one it may choose. A load that gives slots other places, or
    // changes which the host may choose, makes a request of its own after it
    // (keep(), publish()): it decides, or this one starts again and sees it.
    bool select(std::size_t slot, bool host) noexcept {
        auto last = choice.load(std::memory_order_acquire);
        for (;;) {
            const auto word = slot_map.load(std::memory_order_acquire);
            const auto place = word.place_for(slot);
            if ((host && !word.offered(place)) ||
                !(playable.load(std::memory_order_acquire) >> place & 1))
                return false;
            if (choice.compare_exchange_weak(last,
                                             request_word(number_of(last) + 1, place, no_place),
                                             std::memory_order_acq_rel, std::memory_order_acquire))
                return true;
        }
    }
    // Control side: takes back what the audio thread has not taken yet and
    // frees what of it is for the places `gone`. The rest is returned, to be
    // pending again before `handing` is made even.
    Prepared* take_back(unsigned gone, Prepared* heir = nullptr) noexcept {
        ++handing;
        Prepared* kept = nullptr;
        auto** last = &kept;
        std::uint64_t lost = 0;
        bool settings_of_all = false, lost_unknown = false;
        std::optional<HostSettings> lost_settings;
        for (auto* p = pending.exchange(nullptr); p;) {
            auto* const next = std::exchange(p->with, nullptr);
            const bool goes = gone >> p->place & 1;
            // Settings that came with a filter the audio thread never took,
            // or that is not the one to be heard any more, are in place all
            // the same, so what plays still keeps its own,
            // and what it chose is still what is to play.
            if (heir) {
                heir->chooses = std::max(heir->chooses, p->chooses);
                if ((goes || p->chooses) && !heir->settings && !heir->unknown_settings) {
                    heir->settings = p->settings;
                    heir->unknown_settings = p->unknown_settings;
                    heir->for_all = p->for_all;
                }
            }
            if (goes) {
                if (!heir && p->for_all) {
                    settings_of_all = true;
                    lost_settings = p->settings;
                    lost_unknown = p->unknown_settings;
                }
                delete p;
                ++lost;
            } else {
                *last = p;
                last = &p->with;
            }
            p = next;
        }
        // A bank's settings are for its other filters too.
        if (settings_of_all && kept && !kept->settings && !kept->unknown_settings) {
            kept->settings = lost_settings;
            kept->unknown_settings = lost_unknown;
            kept->for_all = true;
        }
        dropped.store(dropped.load(std::memory_order_relaxed) + lost, std::memory_order_release);
        return kept;
    }
    // Control side: what take() has `p` wait when it is to play: its whole
    // tail unless it replaces the filter that plays.
    std::size_t wait_beside(const Prepared& p) const noexcept {
        return replaces(p, playing_place.load(std::memory_order_relaxed)) ? p.wait : p.tail;
    }
    // Whether `p` replaces the filter of the place `plays`. A request that
    // comes with it may be for another place: it is then only added.
    static bool replaces(const Prepared& p, std::size_t plays) noexcept {
        return p.replaces || p.place == plays || (p.chooses && place_of(p.chooses) == p.place);
    }
    // Control side: what is published for the filter to be heard, or null.
    const Prepared* heard_from(const Prepared* p) const noexcept {
        const auto plays = to_play();
        while (p && p->place != plays)
            p = p->with;
        return p;
    }
    // Control side: `prepared`, each for its place, all taken by the audio
    // thread in the same call; the last is the one the playback is about.
    // `chooses`: a request that comes with them, or 0.
    void publish(std::span<std::unique_ptr<Prepared>> prepared,
                 std::uint64_t chooses = 0) noexcept {
        collect();
        auto* const first = prepared.back().get();
        first->chooses = chooses;
        unsigned given_to = 0, can_play = 0;
        std::uint64_t number = published.load(std::memory_order_relaxed);
        // Counted before it is handed over: an audio thread that sees the new
        // count also sees what the control side did before publishing.
        for (const auto& p : prepared) {
            given_to |= 1U << p->place;
            can_play |= (p->engine ? 1U : 0U) << p->place;
            p->number = ++number;
            // Conservative tail never shrinks during a session, including
            // transitions, and is the longest of those held.
            tail.store(std::max(tail.load(), p->tail));
            tails[p->place].store(p->tail, std::memory_order_relaxed);
            catch_ups[p->place].store(p->catch_up, std::memory_order_relaxed);
            latest[p->place] = p.get();
        }
        filled.fetch_or(given_to, std::memory_order_release);
        playable.store((playable.load(std::memory_order_relaxed) & ~given_to) | can_play,
                       std::memory_order_release);
        auto* const kept = take_back(given_to, first);
        // One chain: `first`, the others, then what was kept.
        auto* chain = kept;
        for (auto& p : prepared) {
            p->with = chain;
            chain = p.release();
        }
        // EDGE-4: what the session before played does not go on for a file that
        // follows the session's own filter before that is heard.
        if (first->at_once || heard.load(std::memory_order_acquire) < opened) {
            opened = number;
            for (auto* p = first; p != kept; p = p->with)
                p->wait = 0;
        }
        const auto* const plays = heard_from(chain);
        const bool heard_new = plays && (given_to >> plays->place & 1);
        if (heard_new)
            published_wait.store(wait_beside(*plays), std::memory_order_relaxed);
        if (heard_new || !kept)
            published_plays.store(heard_new, std::memory_order_relaxed);
        if (first->settings || first->unknown_settings)
            settings_wait_for.store(number, std::memory_order_release);
        published.store(number, std::memory_order_release);
        pending.store(chain);
        ++handing;
        watch();
    }
    // Control side: empties the places `gone`, a bit each, of those filled,
    // while another filter that can play is held. If the one that plays goes,
    // that of place `next` is heard, or the one beside it.
    bool remove(unsigned gone, std::size_t next = no_place) noexcept {
        const auto before = filled.load(std::memory_order_relaxed);
        gone &= before;
        const auto left = playable.load(std::memory_order_relaxed) & ~gone;
        if (!gone || !left)
            return false;
        collect();
        const auto with = next < places ? next : to_compare();
        // First, so that select() on another thread refuses them.
        playable.fetch_and(~gone);
        offers.available &= ~gone;
        offers.guarded &= ~gone;
        refresh_offers();
        filled.fetch_and(~gone);
        // Asked for from now on, not when the audio thread finds the place
        // empty: another filter may have it by then, to be heard when asked.
        if (gone >> place_of(choice.load(std::memory_order_relaxed)) & 1)
            request(with < places && (left >> with & 1) ? with : lowest(left, no_place), no_place,
                    0);
        auto* const kept = take_back(gone);
        for (std::size_t place = 0; place < places; ++place)
            if (gone >> place & 1) {
                latest[place] = nullptr;
                removed_below[place].store(published.load(std::memory_order_relaxed) + 1,
                                           std::memory_order_release);
            }
        const auto* const plays = heard_from(kept);
        if (plays)
            published_wait.store(wait_beside(*plays), std::memory_order_relaxed);
        published_plays.store(plays != nullptr, std::memory_order_relaxed);
        if (kept)
            pending.store(kept);
        ++handing;
        drop_history();
        watch();
        return true;
    }
    // Control side: two filters both hear everything, so with no third that can
    // play the input kept goes.
    void drop_history() noexcept {
        if (std::popcount(playable.load(std::memory_order_relaxed)) > 2 ||
            !history_frames.load(std::memory_order_relaxed))
            return;
        try {
            publish(std::make_unique<History>(inputs, 0));
        } catch (...) { // Out of memory: it stays.
        }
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
                if (p->runs()) // start() resets one that is idle.
                    p->engine->reset();
                p->left = p->behind = 0;
            }
        start_beside(); // It may have been waiting for a fade to end.
        history_at = history_held = input_frames = 0;
        level_frames = muted ? 0 : setting_ramp;
        apart = false;
        rest = 0;
        pause_asked.store(0, std::memory_order_relaxed);
        // Preserve the blind round, not a plan based on discarded audio.
        // There is no old stream to fade out after a reset.
        covered.reset();
        pause_left.ordinary = 0;
        pause_level = pause_left.active() ? 0 : setting_ramp;
        std::ranges::fill(dry, 0.f);
        dry_position = 0;
        fade = 0;
        dry_frames = bypass ? setting_ramp : 0;
        stage->reset();
        // The stream starts again: the settings apply at once, without ramps.
        take_settings();
        ramps.reset(target_gain(*current), applied);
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
            for (std::size_t c = 0; c < inputs; ++c) {
                input_meters[c].peak.store(0, std::memory_order_release);
                input_meters[c].full.store(0, std::memory_order_release);
            }
            metered.store(0, std::memory_order_release);
            meters_follow = false;
        }
        meter_writes.store(sequence + 2, std::memory_order_release);
    }
    // What `followed` says: the request, with the places it came to.
    std::uint64_t pair() const noexcept {
        return request_word(number_of(chosen), current->place, beside ? beside->place : no_place);
    }
    // EDGE-4: for waiting_frames().
    void note_transition() noexcept {
        const auto* const other = partner();
        partner_wait.store(other ? still_to_hear(*other) : 0, std::memory_order_relaxed);
        wait_left.store(waiting() ? current->left + 1 : 0, std::memory_order_relaxed);
        playing_place.store((waiting() ? previous : current)->place, std::memory_order_relaxed);
        followed.store(pair(), std::memory_order_release);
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
        let_rest();
    }
    // EDGE-4, audio thread: a filter that neither plays nor runs beside the
    // one that does is given no input from here on.
    void let_rest() noexcept {
        for (auto* const p : slots)
            if (p && p != current && p != previous && p != beside)
                p->feed = Feed::idle;
    }
    // EDGE-4, audio thread: an idle filter runs from here on. Rather than wait
    // for its whole tail, it hears the last of the input, as far as it was
    // kept, faster than it goes on (catch_up_of()): a number of frames that
    // depends on the stream and on when a filter was loaded, never on how fast
    // the machine is. From the end of that wait it plays as if it had always run.
    void start(Prepared& p, bool at_once) noexcept {
        p.engine->reset(); // In a time that does not depend on its length.
        p.feed = started ? Feed::from_history : Feed::live;
        const auto from = !started ? Start{} : at_once ? Start{0, block} : start_in(p, 0);
        p.behind = from.behind;
        p.left = from.left;
    }
    // How much of the input kept a filter hears first, and how long it waits.
    struct Start {
        std::size_t behind = 0, left = 0;
    };
    // EDGE-4, audio thread: whether the filter asked for need not hear its tail,
    // as nothing plays that could go on. One beside it has to (PERF-88), and both
    // do in a blind pause.
    bool need_not_wait() const noexcept {
        return !pause_left.active() && nothing_plays();
    }
    // EDGE-4, audio thread: what start() would say `after` more frames.
    Start start_in(const Prepared& p, std::size_t after) const noexcept {
        // Less a chunk, which keep_input() writes over the oldest: a shorter
        // history than this filter needs may be here until take_history().
        const auto kept = history && history->frames > chunk
                              ? std::min(history_held + after, history->frames - chunk)
                              : std::size_t{0};
        const auto there_was = std::min(input_frames + after, all_silent);
        // PERF-87: by the end it has heard `whole` frames or all there were.
        // The frames it skips have left its tail by then.
        const auto whole = p.tail + block;
        if (p.catch_up <= 1)
            return {0, there_was ? whole : 0};
        const auto behind = std::min({whole - caught_up_after(whole, p.catch_up), kept, there_was});
        if (behind < there_was)
            return {behind, whole - behind};
        return {behind, behind ? caught_up_after(behind, p.catch_up - 1) : 0};
    }
    // PERF-88, audio thread: how long the filter beside the one that plays
    // would wait if it were asked for now.
    std::size_t still_to_hear(const Prepared& p) const noexcept {
        return p.runs() ? p.left : need_not_wait() ? block : start_in(p, 0).left;
    }
    // PERF-88, audio thread: the filter beside the one that plays runs from here
    // on, unless it does. During a replacement it waits for the one before to
    // have gone, so that no two filters catch up at once and none does while
    // two others play. The input kept is as long as any filter needs, whenever
    // it starts.
    void start_beside() noexcept {
        if (beside && !beside->runs() && !previous)
            start(*beside, false);
    }
    // EDGE-4, audio thread, after `current` or what is held changed: what runs
    // beside it. The one a request names, or the one heard before, or as it was.
    void pair_up() noexcept {
        const auto can = [this](const Prepared* p) {
            return stays(p) && p != current && p->engine;
        };
        if (const auto asked = beside_of(chosen); asked < places && can(slots[asked]))
            beside = slots[asked];
        else if (can(previous))
            beside = previous;
        else if (!can(beside)) {
            const auto found = std::ranges::find_if(slots, can);
            beside = found == slots.end() ? nullptr : *found;
        }
        // PERF-88: one that still catches up makes room for what is to play, and
        // starts again after it. What it heard is lost, never what it needs.
        if (auto* const other = partner(); previous && other && other->can_yield())
            other->feed = Feed::idle;
        start_beside();
        let_rest();
    }
    // Audio thread: the filter asked for. Its place is empty if it was removed,
    // or is filled and still to be taken: the first of the others plays, and the
    // request stands.
    Prepared* asked_for() const noexcept {
        const auto can = [](const Prepared* p) { return p && p->engine; };
        auto* const p = slots[place_of(chosen)];
        return can(p) ? p : *std::ranges::find_if(slots, can);
    }
    // Audio thread, never during a crossfade: the filter asked for takes over
    // once it has heard enough, or at once before any audio. The one that plays,
    // asked for again, plays on.
    void follow(const Played& was) noexcept {
        turn_to(asked_for(), was);
        pair_up();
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
        // Plan before changing any engine, even for a draw that keeps the pair.
        if (pause_left.active() && !pause_level)
            cover_switch(*next);
        if (next == current)
            return;
        look_for_hold(); // It may say what `next` plays at.
        if (!next->runs())
            start(*next, need_not_wait());
        if (stays(current)) // Unless pair_up() finds another.
            beside = current;
        if (next == previous) {
            // Nobody has heard the other yet, so nothing changes.
            current = std::exchange(previous, nullptr);
            level_frames = previous_level_frames;
            muted = previous_muted;
            ramps = outgoing;
            apart = false;
            leave_previous();
            return;
        }
        if (started && !previous) {
            previous = current;
            previous_level_frames = level_frames;
            previous_muted = muted;
            outgoing = ramps;
            previous_played = was;
            previous_match = match;
            previous_ceiling = std::numeric_limits<float>::infinity();
            previous_holds = previous_mix_and_width_hold = previous_keeps = false;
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
            if (need_not_wait() && !next->behind)
                next->left = std::min(next->left, block);
            // The new filter starts at its own gain in the current mode,
            // without a ramp: it is silent until its wait ends and then fades
            // in from nothing, so the crossfade covers the change. ROBUST-24:
            // in Manual mode too, as a ramp still running belongs to the
            // outgoing filter; a ramp from Clip-safe or Estimated starts at
            // that filter's figure, which could be far above what suits this
            // one.
            const auto level = target_gain(*next);
            if (is_held(*next))
                ramps.reset(level, held_settings());
            else
                ramps.gain.reset(level);
        }
    }
    bool pause_pending() const noexcept {
        return pause_asked.load(std::memory_order_acquire) ||
               blind_asked.load(std::memory_order_acquire);
    }
    void take_pause() noexcept {
        if (!pause_pending())
            return;
        const auto silence = pause_asked.exchange(0, std::memory_order_acquire);
        const bool blind = blind_asked.exchange(false, std::memory_order_acquire);
        // pause(0) can withdraw the request between the load and the exchange.
        if (!silence && !blind)
            return;
        pause_left.ordinary = std::max(pause_left.ordinary, silence);
        if (blind)
            pause_left.blind = std::max(pause_left.blind, frames_at(rate, reference_rate / 2));
        covered.reset();
        if (!started)
            pause_level = 0;
    }
    // EDGE-4, audio thread: whether what plays is on its way to a pause()'s
    // silence. Nothing newer is taken until it has got there.
    bool pausing() const noexcept {
        return pause_left.active() && pause_level;
    }
    // A blind round names both filters. A plain selection compares with
    // the filter that plays. Read both from the same state before turn_to().
    void cover_switch(const Prepared& first) noexcept {
        if (covered && covered->request == chosen && covered->publication == taken)
            return;
        const auto asked = beside_of(chosen);
        const auto* playing_now = previous ? previous : current;
        const auto* second = asked < places ? slots[asked] : nullptr;
        if (!second || !second->engine || second == &first) {
            // A plain selection keeps the one that plays beside it. On
            // cancellation the other draw is the one that was waiting.
            const auto* other = previous && stays(current) ? current : beside;
            second = playing_now != &first ? playing_now : other;
        }
        covered = PausePlan{chosen, taken, blind_wait(first, second, *playing_now)};
    }
    // PERF-88: the same upper bound for both orders. A running member of
    // the pair keeps the other's progress. If neither plays, either may
    // have to yield its turn and restart. A fresh load runs at normal speed
    // throughout. Nothing advances between the two calculations.
    std::size_t blind_wait(const Prepared& a, const Prepared* b,
                           const Prepared& playing_now) const noexcept {
        const bool switching_pair = &playing_now != &a && &playing_now != b;
        const auto wait = [&](const Prepared& p, std::size_t after) {
            if (!p.runs() || (after && p.can_yield()))
                return start_in(p, after).left;
            return p.left - std::min(p.left, after);
        };
        const auto in_order = [&](const Prepared& first, const Prepared& second) {
            const auto first_done = wait(first, 0) + crossfade;
            const auto more = wait(second, first_done);
            return more ? first_done + more + crossfade : first_done;
        };
        if (!b)
            return wait(a, 0) + crossfade;
        if (!switching_pair)
            return std::max(wait(a, 0), wait(*b, 0)) + crossfade;
        return std::max(in_order(a, *b), in_order(*b, a));
    }
    // Whether a pause must go on: something asked for is not heard yet.
    bool awaits_more() const noexcept {
        return preparing_draw.load(std::memory_order_acquire) || (previous && fade < crossfade) ||
               apart || !nothing_to_come() || !covered ||
               number_of(choice.load(std::memory_order_acquire)) > number_of(covered->request);
    }
    // EDGE-4, audio thread: `n` frames of the outputs from `offset`, through a
    // pause and the two ramps beside it, with what the host then receives.
    template <class T>
    void pause(std::span<T* const> out, std::size_t offset, std::size_t n) noexcept {
        const bool stays_silent = awaits_more();
        for (std::size_t t = 0; t < n; ++t) {
            if (!pause_left.active())
                pause_level = std::min(setting_ramp, pause_level + 1);
            else if (pause_level)
                --pause_level;
            else
                pause_left.advance(stays_silent);
            pause_share[t] = static_cast<float>(pause_level) / static_cast<float>(setting_ramp);
        }
        for (std::size_t c = 0; c < outputs; ++c) {
            T* const to = c < out.size() && out[c] ? out[c] + offset : nullptr;
            if (!to)
                continue;
            chunk_peak[c] = 0;
            chunk_overs[c] = 0;
            chunk_zero[c] = true;
            for (std::size_t t = 0; t < n; ++t) {
                to[t] *= static_cast<T>(pause_share[t]);
                const T magnitude = std::abs(to[t]);
                chunk_peak[c] = std::max(chunk_peak[c], static_cast<float>(magnitude));
                chunk_overs[c] += magnitude > T(1) ? 1 : 0;
                chunk_zero[c] = chunk_zero[c] && to[t] == 0;
            }
        }
    }
    // Audio thread: whether another filter held can play.
    bool another_than(const Prepared* p) const noexcept {
        return std::ranges::any_of(
            slots, [p](const Prepared* other) { return other && other != p && other->engine; });
    }
    // Audio thread, never during a crossfade: what was published and removed
    // since. `last_applied` is what the last call played.
    void take(const Played& last_applied, Prepared* given_now) noexcept {
        std::array<Prepared*, 2 * places> replaced{};
        auto out = replaced.begin();
        const auto before = taken;
        for (auto* p = given_now; p; p = p->with) {
            *out = std::exchange(slots[p->place], p);
            if (*out && *out == beside)
                beside = p;
            ++out;
            taken = std::max(taken, p->number);
            if (p->chooses && number_of(p->chooses) >= number_of(chosen))
                chosen = p->chooses;
        }
        std::uint64_t below = 0;
        for (std::size_t place = 0; place < places; ++place) {
            const auto until = removed_below[place].load(std::memory_order_acquire);
            below = std::max(below, until);
            auto* const p = slots[place];
            if (p && p->number < until && another_than(p))
                *out++ = std::exchange(slots[place], nullptr);
        }
        // What was published and removed before it could be taken is not to
        // come, so nothing waits for it.
        if (below > taken + 1 && nothing_to_come())
            taken = below - 1;
        if (out == replaced.begin()) {
            take_settings();
            if (!previous)
                alone = taken;
            follow(last_applied);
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
        auto* const target = asked_for();
        const auto heard_place = (previous ? previous : current)->place;
        Prepared* arrives = nullptr;
        // What brought the settings in use now, if anything: the filter to be
        // heard, or a bank whose own slot the host left for another.
        const Prepared* brings = nullptr;
        for (auto* p = given_now; p;) {
            // EDGE-4: less the silence it has missed nothing in, and the
            // Latency alone while nothing plays that could go on. Only what
            // replaces the filter that plays, or a restored pair, may be
            // heard before its whole tail; a comparison waits for all of it.
            // During a blind pause compare both full waits, even if one
            // would normally start early as a replacement or after a mute.
            const bool ordinary = p == target && !pause_left.active();
            p->left = !started ? 0
                               : wait_for(ordinary && replaces(*p, heard_place) ? p->wait : p->tail,
                                          ordinary ? saved_wait() : silent_input);
            p->feed = p->engine ? Feed::live : Feed::idle;
            if (p == target)
                arrives = p;
            if (p->for_all && (!brings || p->number > brings->number))
                brings = p;
            p = std::exchange(p->with, nullptr);
        }
        turn_to(target, last_applied);
        if (arrives && (!brings || arrives->settings || arrives->unknown_settings))
            brings = arrives;
        if (previous && brings) {
            at_adoption = applied;
            if (const auto& with = brings->settings) {
                brought = played(*with);
                previous_holds = true;
            } else if (brings_mode) {
                brought = previous_played;
                brought.mode = applied.mode;
                previous_holds = true;
            } else if (brings->unknown_settings) {
                previous_ceiling = std::min(previous_ceiling, outgoing.gain.target);
                previous_mix_and_width_hold = true;
            }
        }
        pair_up(); // Before those that go are freed.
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
    // EDGE-4, audio thread: keeps the chunk's input for start().
    void keep_input(std::size_t n) noexcept {
        input_frames = std::min(input_frames + n, all_silent);
        if (!history || !history->frames)
            return;
        const auto size = history->frames;
        const auto first = std::min(n, size - history_at);
        for (std::size_t c = 0; c < inputs; ++c) {
            const float* const from = input.data() + c * chunk;
            float* const to = history->samples.data() + c * size;
            std::copy_n(from, first, to + history_at);
            std::copy_n(from + first, n - first, to);
        }
        history_at = (history_at + n) % size;
        history_held = std::min(history_held + n, size);
    }
    // EDGE-4, audio thread: `p`, which starts late, hears up to `p.catch_up`
    // times the chunk's `n` frames, the oldest it has not heard first. What it
    // plays into `to` is never heard.
    void catch_it_up(Prepared& p, const std::vector<float*>& to, std::size_t n) noexcept {
        const auto size = history->frames;
        const auto missing = p.behind + n;
        auto at = (history_at + size - missing) % size;
        const auto hears = std::min(missing, p.catch_up * n);
        p.behind = missing - hears;
        for (auto more = hears; more;) {
            const auto part = std::min({more, chunk, size - at});
            for (std::size_t c = 0; c < inputs; ++c)
                history_from[c] = history->samples.data() + c * size + at;
            detail::EngineAccess::process_checked(
                *p.engine,
                std::span<const float* const>(history_from).first(p.engine->input_channels()), to,
                part);
            at = (at + part) % size;
            more -= part;
        }
    }
    // EDGE-4, audio thread: a longer history, or an empty one (remove()), once
    // nothing reads the one before and that can be given back.
    // Return the number of frames to the last read, so a chunk ends there.
    std::size_t take_history() noexcept {
        if (!new_history.load(std::memory_order_relaxed) ||
            old_history.load(std::memory_order_acquire) ||
            (beside && !beside->runs())) // It will read it (start_beside()).
            return 0;
        std::size_t frames = 0;
        for (const auto* p : slots)
            if (p && p->runs() && p->behind && p->catch_up > 1)
                frames = std::max(frames, caught_up_after(p->behind, p->catch_up - 1));
        if (frames)
            return frames;
        std::unique_ptr<History> next(new_history.exchange(nullptr, std::memory_order_acq_rel));
        if (next) {
            history.swap(next);
            old_history.store(next.release(), std::memory_order_release);
            history_at = history_held = 0;
        }
        return 0;
    }
    bool can_take() const noexcept {
        return !pausing() && (previous ? waiting() : !apart);
    }
    // At a callback boundary or when a pause or crossfade first allows it.
    void apply_requests(std::size_t frames) noexcept {
        // What plays keeps its gain until the filter that brings a new mode
        // takes over, although the adapter has given the mode already.
        const auto last_applied = is_held(*current) ? held_settings() : applied;
        take_settings();
        // EDGE-4: the newest request wins, also over one that still waits,
        // which was never heard; the filter that plays goes on.
        const auto asked = choice.load(std::memory_order_acquire);
        auto* offered = pending.load(std::memory_order_acquire);
        // A new round can arrive while a callback finishes a fade. Read
        // its pause *after* the requests it must hide, then claim only
        // the batch we saw. On a race leave the newer batch for next time.
        if (!pause_pending()) {
            if (!pausing() && !(asked & brought_choice) && number_of(asked) > number_of(chosen))
                chosen = asked;
            if (can_take() &&
                pending.compare_exchange_strong(offered, nullptr, std::memory_order_acq_rel))
                take(last_applied, offered);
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
    }
    // After both orders have seen the same history, the actual draw may
    // release it. Stop at the first change to any of these waits.
    std::size_t begin_chunk(std::size_t remaining) noexcept {
        auto n = std::min({remaining, chunk, stage->release(!previous, alone)});
        if (pausing())
            n = std::min(n, pause_level);
        else if (pause_left.active() && covered) {
            // The output settings are adopted after the filters. Account for
            // a longer speaker delay from the original start of this plan.
            const auto safe = covered->wait + stage->longest_delay();
            if (covered->elapsed < safe)
                pause_left.cover(safe - static_cast<std::size_t>(covered->elapsed));
        }
        if (const auto reading = take_history())
            n = std::min(n, reading);
        if (waiting())
            n = std::min(n, current->left);
        else if (previous)
            n = std::min(n, crossfade - fade);
        if (apart && !previous)
            n = std::min(n, rest ? rest : setting_ramp - level_frames);
        if (pause_left.active() && !pause_level && covered)
            covered->elapsed += n;
        return n;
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
        // EDGE-4: before what was asked for after it.
        take_pause();
        bool deferred = !can_take();
        apply_requests(frames);
        auto allowed_after = unfiltered_after.load(std::memory_order_relaxed);
        if (!started) {
            // Before any audio since construction or reset there is nothing
            // to ramp from: settings changed since then apply at once, as
            // reset() applies them. A latency used to hide these ramps, but
            // at zero latency the first frames are heard (PERF-2).
            dry_frames = bypass ? setting_ramp : 0;
            unfiltered_frames = allowed_after > alone ? 0 : setting_ramp;
            ramps.gain.reset(ramps.gain.target);
            ramps.mix.reset(ramps.mix.target);
            ramps.width.reset(ramps.width.target);
        }
        started = true;
        const bool transition = deferred || pause_left.active() || previous ||
                                adopted.load(std::memory_order_relaxed) != taken ||
                                followed.load(std::memory_order_relaxed) != pair() ||
                                playing_place.load(std::memory_order_relaxed) != current->place ||
                                (beside && (beside->left || !beside->runs()));
        bool invalid_input = false, invalid_output = false;
        // PERF-56: a callback longer than the scratch is processed in chunks;
        // every ramp, the crossfade and the dry delay carry across them.
        for (std::size_t offset = 0; offset < frames;) {
            // Take a deferred change on the first eligible frame, even
            // mid-callback after a fade. Only once: the adapter
            // cannot supply a newly brought Gain mode until its next call.
            if (deferred && can_take()) {
                deferred = false;
                apply_requests(frames - offset);
                allowed_after = unfiltered_after.load(std::memory_order_relaxed);
            } else if (offset && !previous && !apart && !pausing()) {
                follow(applied);
            }
            const auto n = begin_chunk(frames - offset);
            const bool unheard = waiting();
            const bool filtered_only = allowed_after > alone;
            if (holding() && !same_settings(given, held_settings()))
                held_frames += n;
            const bool first_heard = previous && !unheard && !fade;
            // PERF-7: each input checked once, here, in its own type (a
            // finite float is always within float range), and the engine
            // trusts it. A channel the host does not give is zeros for the
            // dry signal and null for the engines; with none at all, the
            // engines get no input, which is silence.
            bool any_input = false;
            std::size_t last_sound = 0;
            for (std::size_t c = 0; c < inputs; ++c) {
                float* const to = input.data() + c * chunk;
                const T* const from = c < in.size() ? in[c] : nullptr;
                input_at[c] = from ? to : nullptr;
                chunk_input[c] = {};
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
                }
                // EDGE-20: a finite magnitude's bits are in its order, so whole
                // numbers, which compilers compare several at a time, serve.
                constexpr auto full_scale = std::bit_cast<std::uint32_t>(input_full_scale);
                std::uint32_t most = 0, full = 0; // A chunk's samples fit in 32 bits.
                for (std::size_t t = 0; t < n; ++t) {
                    const auto magnitude = std::bit_cast<std::uint32_t>(to[t]) & 0x7fffffffu;
                    most = std::max(most, magnitude);
                    full += magnitude >= full_scale ? 1 : 0;
                }
                chunk_input[c] = {std::bit_cast<float>(most), full};
                // Count the quiet end of a partly silent chunk too. Skip
                // silent channels and stop at the latest sound already found.
                if (most && last_sound < n) {
                    auto end = n;
                    while (end > last_sound && to[end - 1] == 0)
                        --end;
                    last_sound = end;
                }
            }
            silent_input = last_sound ? n - last_sound : std::min(silent_input + n, all_silent);
            keep_input(n);
            // PLUG-23: an engine with fewer inputs than the host reads the
            // host's first inputs, one for each of the filter's, and the
            // others are ignored (a filter with a dry signal has as many
            // outputs as inputs, so the dry signal reads only those).
            const auto run = [&](Prepared& p, const std::vector<float*>& to) noexcept {
                if (p.behind) {
                    catch_it_up(p, to, n);
                    return;
                }
                auto& engine = *p.engine;
                const auto from =
                    any_input
                        ? std::span<const float* const>(input_at).first(engine.input_channels())
                        : std::span<const float* const>();
                detail::EngineAccess::process_checked(engine, from, to, n);
            };
            run(*current, wet_at);
            if (previous)
                run(*previous, old_at);
            // EDGE-4: the other of the pair hears everything too.
            if (auto* const other = partner(); other && other->runs()) {
                run(*other, unheard_at);
                other->left -= std::min(other->left, n);
            }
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
            const bool steady = !previous && ramps.steady() &&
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
                        ++fade;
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
                ramps.advance();
                if (previous)
                    outgoing.advance();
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
                width_at[t] = 1 + (double(ramps.width.value) - 1) * unfiltered;
                old_width_at[t] = 1 + (double(outgoing.width.value) - 1) * unfiltered;
                const auto mix_of = [&](const Prepared* p, bool has_dry, float at) {
                    if (!has_dry || p->plain)
                        return 1.;
                    return p->unfiltered || unfiltered_frames == setting_ramp
                               ? double(at)
                               : 1.0 - (1.0 - at) * unfiltered;
                };
                const double mix_now = mix_of(current, dry_now, ramps.mix.value);
                const double mix_before = mix_of(previous, dry_before, outgoing.mix.value);
                const double allowed = current->unfiltered ? unfiltered : 1.;
                const double allowed_before = previous && previous->unfiltered ? unfiltered : 1.;
                const double level = share(level_frames);
                const double previous_level = previous ? share(previous_level_frames) : 1.0;
                const double gain_before = previous ? outgoing.gain.value : ramps.gain.value;
                // Bypass's share of the output, and what it passes: the dry
                // signal of whichever filters have one, as far as each plays.
                const double bypassed = share(dry_frames);
                const double passed =
                    (dry_now ? now * level : 0.0) + (dry_before ? before * previous_level : 0.0);
                const double played = 1.0 - bypassed;
                wet_share[t] = played * now * mix_now * ramps.gain.value * level * allowed;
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
            // EDGE-4: a waiting, fully dry or faded-out filter must not
            // spoil what plays. Zero times an infinite sample is not zero.
            const auto contribution = [](double weight, const float* samples, std::size_t t) {
                return weight == 0 ? 0. : weight * samples[t];
            };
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
                        double value =
                            contribution(wet_at_frame(t), new_wet, t) + dry_at_frame(t) * dry_value;
                        if (fading)
                            value += contribution(old_share[t], old, t);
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
            }
            if (pause_left.active() || pause_level < setting_ramp)
                pause(out, offset, n);
            for (std::size_t c = 0; c < std::min(outputs, std::size_t{64}); ++c)
                if (!chunk_zero[c])
                    silent &= ~(std::uint64_t{1} << c);
            stage->advance(n);
            if (!previous && stage->clear() && heard_alone.load(std::memory_order_relaxed) != alone)
                heard_alone.store(alone, std::memory_order_release);
            publish_meters(n, fall, first_heard);
            if (unheard)
                current->left -= n;
            // Retired as soon as its crossfade ends, as a run of shorter
            // callbacks would.
            if (previous && fade == crossfade) {
                leave_previous();
                start_beside();
            } else if (rest)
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
            // Plain memory: nothing to wait for.
            delete impl->old_history.exchange(nullptr, std::memory_order_acq_rel);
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
    one.idle.clear();
    if (!match_levels)
        one.level_db.reset();
    return one;
}
} // namespace
struct HostProcessor::Replacement::Data {
    const Impl* owner = nullptr;
    // The last is the filter to be heard, or the one for a slot.
    std::vector<std::unique_ptr<Impl::Prepared>> prepared;
    std::unique_ptr<Impl::History> history;
    // EDGE-4, of a whole playback (prepare() without a slot): the filters that
    // play on, the slots by place afterwards, a bit for each place that is
    // filled and for each the host may ask for, and the request.
    struct Held {
        std::size_t place;
        HostPlayback playback;
    };
    std::vector<Held> held{};
    bool whole = false;
    Impl::SlotMap slot_map;
    Impl::Offers offers;
    unsigned filled = 0;
    bool withholds = false;
    std::size_t plays = 0, beside = Impl::no_place;
    std::optional<std::uint64_t> asked{};   // HostPlayback::asked.
    std::optional<std::size_t> own_delay{}; // HostPlayback::own_delay_frames.
    std::optional<HostSettings> settings{};
    double offset_db = 0;
    bool alone = false, left_alone = false, match_levels = false, unknown_settings = false;
};
namespace {
// What Impl::prepare() needs of `p`, one filter, for its place.
template <class Impl>
auto prepared_for(const Impl& impl, const HostPlayback& p, std::size_t place) {
    if (p.unprepared)
        return impl.prepare(nullptr, p, place);
    return with_played(p, [&](const Configuration& c) { return impl.prepare(&c, p, place); });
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
    if (p.partner) {
        // The one built plays on: the rest comes as with any other playback.
        auto rest = p;
        rest.held = p.slot;
        rest.settings.reset();
        rest.asked.reset(); // Of another processor.
        publish(prepare(rest));
    }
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
HostProcessor::Replacement::Replacement(std::unique_ptr<Data> data) noexcept
    : data_(std::move(data)) {}
HostProcessor::Replacement::Replacement(Replacement&&) noexcept = default;
HostProcessor::Replacement& HostProcessor::Replacement::operator=(Replacement&&) noexcept = default;
HostProcessor::Replacement::~Replacement() = default;
HostProcessor::Replacement HostProcessor::prepare(const HostPlayback& p, std::size_t slot) const {
    Impl::checked_slot(slot);
    // Member by member: Apple Clang lacks parenthesized aggregate initialization.
    auto data = std::make_unique<Replacement::Data>();
    data->owner = impl_.get();
    const auto place = impl_->place_for(slot);
    data->prepared.push_back(prepared_for(*impl_, p, place));
    const auto others = impl_->playable.load(std::memory_order_relaxed) & ~(1U << place);
    data->history = impl_->longer_history(others | (p.unprepared ? 0U : 1U) << place,
                                          std::max(impl_->tail.load(), data->prepared[0]->tail));
    return Replacement(std::move(data));
}
HostProcessor::Replacement HostProcessor::prepare(const HostPlayback& p) const {
    // What keep() refused. A filter held that is not to be heard plays on beside
    // what is new, unless its level changes, which may change what plays now.
    // One held that is to be heard does if it plays now and brings no other
    // settings, unless it still waits: what comes with it must not reach the
    // one before it. All the rest is prepared, as for a comparison restored
    // whole.
    auto data = std::make_unique<Replacement::Data>();
    data->owner = impl_.get();
    std::vector<const HostPlayback*> all{&p};
    if (p.partner)
        all.push_back(p.partner.get());
    for (const auto& one : p.idle)
        all.push_back(&one);
    if (all.size() > max_bank_slots)
        throw std::invalid_argument("a processor plays eight filters at most");
    std::vector<std::optional<std::size_t>> at(all.size());
    // Once, as in keep(): after a fault every filter starts afresh.
    const bool faults = impl_->faults_since_clear();
    const auto held = [&](const HostPlayback& one) {
        return faults ? std::nullopt : impl_->held(one);
    };
    const bool round = p.blind_round && !impl_->new_settings(p);
    bool others_new = false;
    unsigned taken = 0;
    const auto keep_at = [&](std::size_t i, std::size_t place) {
        at[i] = place;
        taken |= 1U << place;
        data->held.push_back({place, side(*all[i], p.match_levels)});
    };
    for (std::size_t i = 1; i < all.size(); ++i)
        if (const auto place = held(*all[i]);
            place && !(taken >> *place & 1) &&
            (round || impl_->as_loud(*all[i], *place, p.match_levels)))
            keep_at(i, *place);
        else
            others_new = true;
    if (const auto place = held(p); others_new && place && !(taken >> *place & 1) &&
                                    (round || (*place == impl_->to_play() && !waiting_frames() &&
                                               !(p.settings && impl_->new_settings(p)))))
        keep_at(0, *place);
    // The places of the filters that go, and that of the same slot first.
    unsigned named = 0;
    for (std::size_t i = 0; i < all.size(); ++i) {
        const auto slot = all[i]->slot;
        if (slot >= max_bank_slots || (named >> slot & 1))
            throw std::invalid_argument("two filters for one slot, or a slot past H");
        named |= 1U << slot;
        if (const auto place = impl_->place_for(slot); !at[i] && !(taken >> place & 1)) {
            at[i] = place;
            taken |= 1U << place;
        }
    }
    for (auto& place : at)
        if (!place) {
            place = static_cast<std::size_t>(std::countr_one(taken));
            taken |= 1U << *place;
        }
    data->filled = taken;
    // What each place stands for: the slots named, then the others in turn.
    for (std::size_t i = 0; i < all.size(); ++i)
        data->slot_map.assign(*at[i], all[i]->slot);
    for (std::size_t place = 0; place < max_bank_slots; ++place)
        if (!(taken >> place & 1)) {
            const auto spare = static_cast<std::size_t>(std::countr_one(named));
            data->slot_map.assign(place, spare);
            named |= 1U << spare;
        }
    unsigned playable = 0;
    std::size_t longest = 0;
    for (std::size_t i = all.size(); i-- > 0;) {
        const auto place = *at[i];
        data->offers.add(*all[i], place);
        if (std::ranges::none_of(data->held, [&](const auto& h) { return h.place == place; }))
            data->prepared.push_back(prepared_for(*impl_, side(*all[i], p.match_levels), place));
        else
            longest = std::max(longest, impl_->tails[place].load(std::memory_order_relaxed));
        playable |= (all[i]->unprepared ? 0U : 1U) << place;
    }
    for (const auto& one : data->prepared)
        longest = std::max(longest, one->tail);
    data->history = impl_->longer_history(playable, longest);
    data->whole = true;
    data->plays = *at[0];
    data->beside = p.partner && !p.partner->unprepared ? *at[1] : Impl::no_place;
    data->withholds = p.never_unfiltered;
    data->asked = p.asked;
    data->alone = !p.partner;
    data->left_alone = p.left_alone;
    data->settings = p.settings;
    data->unknown_settings = p.unknown_settings;
    data->offset_db = p.offset_db;
    data->match_levels = p.match_levels;
    if (!same_filter_delay(p)) // After what does not suit this processor at all.
        throw std::invalid_argument("a replacement must keep the filter delay reported");
    data->own_delay = p.own_delay_frames;
    return Replacement(std::move(data));
}
void HostProcessor::bring_gain_mode(GainMode mode) noexcept {
    impl_->bring_gain_mode(mode);
}
void HostProcessor::drop_brought_gain_mode() noexcept {
    impl_->brought_mode.store(GainMode::set, std::memory_order_relaxed);
}
void HostProcessor::publish(Replacement&& r) noexcept {
    // A Replacement from another processor, or one already published, is ignored.
    if (r.data_ && r.data_->owner == impl_.get() && !r.data_->prepared.empty()) {
        auto& data = *r.data_;
        impl_->drop_hold();
        // Never turned off for a filter to come: side() leaves out its level,
        // and what plays until then stays matched.
        if (data.match_levels)
            set_match_levels(true);
        for (const auto& held : data.held)
            impl_->update(held.playback, held.place);
        if (data.alone && data.left_alone)
            impl_->hold(impl_->published.load(std::memory_order_relaxed) + 1, data.offset_db,
                        data.settings);
        if (data.own_delay)
            impl_->took_delay(*data.own_delay, data.settings);
        impl_->publish(std::move(data.history));
        std::uint64_t chooses = 0;
        if (data.whole) {
            auto& first = *data.prepared.back();
            // Also if the filter they came with plays on and is not in `prepared`.
            first.unknown_settings = data.unknown_settings;
            first.for_all = first.settings || first.unknown_settings;
            const auto heard = impl_->playing_place.load(std::memory_order_relaxed);
            if (std::ranges::none_of(data.held, [&](const auto& h) { return h.place == heard; }))
                for (const auto& one : data.prepared)
                    one->replaces = true;
            // What the host chose while this was prepared stands.
            const auto word = data.slot_map.with_offers(data.offers.allowed(data.withholds));
            const auto since = impl_->chosen_since(data.asked, word);
            impl_->offers = data.offers;
            impl_->withholds = data.withholds;
            const bool moved = impl_->slot_map.exchange(word, std::memory_order_acq_rel) != word;
            if (!since)
                chooses = impl_->request(data.plays, data.beside, Impl::brought_choice);
            else if (*since != Impl::place_of(impl_->choice.load(std::memory_order_relaxed)))
                chooses = impl_->request(*since, Impl::no_place, Impl::brought_choice);
            else if (moved) // See Impl::select(). The host's own choice still, not the load's.
                impl_->request(*since, Impl::no_place, 0);
        }
        impl_->publish(data.prepared, chooses);
        if (data.whole) {
            impl_->remove(~data.filled, data.plays);
            impl_->drop_history(); // Also if one is held that can not play.
        }
    }
    r.data_.reset();
}
bool HostProcessor::publish(Replacement&& r, Replacement&& other, std::size_t plays) noexcept {
    const auto mine = [this](const Replacement& of) {
        return of.data_ && of.data_->owner == impl_.get() && of.data_->prepared.size() == 1;
    };
    const auto place = plays < max_bank_slots ? impl_->place_for(plays) : Impl::no_place;
    const auto at = [](const Replacement& of) { return of.data_->prepared.front()->place; };
    const bool pair =
        mine(r) && mine(other) && at(r) != at(other) && (at(r) == place || at(other) == place);
    if (pair) {
        auto &first = at(r) == place ? r : other, &second = at(r) == place ? other : r;
        const auto with = at(second);
        // The one to be heard is last.
        std::array<std::unique_ptr<Impl::Prepared>, 2> both{
            std::move(second.data_->prepared.front()), std::move(first.data_->prepared.front())};
        impl_->publish(both, impl_->request(place, with, Impl::brought_choice));
    }
    r.data_.reset();
    other.data_.reset();
    return pair;
}
bool HostProcessor::remove(std::size_t slot) noexcept {
    return slot < max_bank_slots && impl_->remove(1U << impl_->place_for(slot));
}
bool HostProcessor::select(std::size_t slot) noexcept {
    return slot < max_bank_slots && impl_->select(slot, false);
}
HostProcessor::BlindPause::BlindPause(HostProcessor* processor) noexcept : processor_(processor) {
    if (processor_) {
        processor_->impl_->preparing_draw.store(true, std::memory_order_release);
        processor_->impl_->blind_asked.store(true, std::memory_order_release);
    }
}
void HostProcessor::BlindPause::hand_over(HostProcessor& next) noexcept {
    next.impl_->blind_asked.store(true, std::memory_order_release);
    processor_ = nullptr;
}
HostProcessor::BlindPause::~BlindPause() {
    if (processor_)
        processor_->impl_->preparing_draw.store(false, std::memory_order_release);
}
void HostProcessor::pause(std::size_t frames) noexcept {
    impl_->pause_asked.store(frames, std::memory_order_release);
}
bool HostProcessor::host_select(std::size_t slot) noexcept {
    return slot < max_bank_slots && impl_->select(slot, true);
}
std::uint64_t HostProcessor::requests() const noexcept {
    return Impl::number_of(impl_->choice.load(std::memory_order_acquire));
}
std::size_t HostProcessor::chosen_slot() const noexcept {
    return impl_->slot_at(Impl::place_of(impl_->choice.load(std::memory_order_acquire)));
}
HostProcessor::Slots HostProcessor::slots() const noexcept {
    const auto beside = impl_->to_compare();
    return {impl_->slot_at(impl_->to_play()),
            beside < Impl::places ? std::optional(impl_->slot_at(beside)) : std::nullopt};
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
void HostProcessor::withhold_unfiltered(bool on) noexcept {
    // Nothing is asked for anew: a choice in the same moment is one before it.
    impl_->withholds = on;
    impl_->refresh_offers();
}
void HostProcessor::update_gains(const FilterGains& gains, std::size_t slot) noexcept {
    if (auto* const p = slot < max_bank_slots ? impl_->latest[impl_->place_for(slot)] : nullptr)
        p->set_gains(gains);
}
void HostProcessor::update_level(const std::optional<double>& level_db, double offset_db,
                                 std::size_t slot) noexcept {
    if (auto* const p = slot < max_bank_slots ? impl_->latest[impl_->place_for(slot)] : nullptr)
        p->set_level(level_db, offset_db);
}
bool HostProcessor::keep(const HostPlayback& p) noexcept {
    // HostFilter vouches that each filter is one published before and held
    // since; a processor that met a fault starts afresh instead, as it did
    // before PLUG-38. A muted processor never plays an accepted filter (mute()
    // and silence() follow a failed first load), so it never gets here. The
    // load's commit then clears the fault baseline as for any accepted load:
    // a fault the audio thread counts between this check and that commit is
    // logged by the next observe() but not shown as Fault, a window of a few
    // instructions on the control side.
    if (impl_->faults_since_clear())
        return false;
    std::array<Impl::Kept, max_bank_slots> found{};
    std::size_t count = 0;
    unsigned filled = 0, named = 0;
    Impl::Offers offers;
    const auto word_before = impl_->slot_map.load(std::memory_order_relaxed);
    auto map = word_before;
    const bool all = Impl::each_of(p, [&](const HostPlayback& one) {
        const auto place = impl_->held(one);
        if (!place || one.slot >= max_bank_slots || (named >> one.slot & 1) ||
            (filled >> *place & 1))
            return false;
        found[count++] = {&one, *place}; // Places differ, so there is room.
        filled |= 1U << *place;
        named |= 1U << one.slot;
        offers.add(one, *place);
        map.assign(*place, one.slot);
        return true;
    });
    if (!all || !same_filter_delay(p))
        return false;
    const auto kept = std::span<const Impl::Kept>(found).first(count);
    const auto place = kept[0].place;
    const auto beside = p.partner && !p.partner->unprepared ? kept[1].place : Impl::no_place;
    const auto word = map.with_offers(offers.allowed(p.never_unfiltered));
    const auto since = impl_->chosen_since(p.asked, word);
    const auto plays = since.value_or(place);
    const bool switches = plays != impl_->to_play();
    if (p.left_alone) {
        // Beside others, what is left keeps the level it was matched to.
        if (!p.partner)
            impl_->hold(impl_->latest[place]->number, p.offset_db, p.settings);
    } else if (p.blind_round && !impl_->new_settings(p)) {
        // Match levels applies to both sides. Keep their history either
        // way: rebuilding only on a switch would give the draw away.
    } else if (waiting_frames()) {
        // What plays keeps its settings and level until the filter that waits
        // is heard, and those of that filter would be lost if another took
        // its turn, so only what changes nothing is kept.
        if (switches || p.settings || p.unknown_settings ||
            !impl_->all_as_loud(kept, p.match_levels) ||
            (p.partner && p.match_levels != impl_->matching.load(std::memory_order_relaxed)))
            return false;
    } else if (switches && (impl_->new_settings(p) || !impl_->all_as_loud(kept, p.match_levels))) {
        // Anything changed but which one plays would act on the one that plays,
        // during the crossfade and for as long as the other still waits.
        return false;
    }
    if (p.partner || !p.left_alone)
        impl_->drop_hold();
    for (const auto& one : kept)
        impl_->update(*one.playback, one.place, p.match_levels);
    if (p.partner)
        set_match_levels(p.match_levels);
    const bool pairs = beside < Impl::places && beside != impl_->to_compare();
    impl_->offers = offers;
    impl_->withholds = p.never_unfiltered;
    impl_->slot_map.store(word, std::memory_order_release);
    // Both draws must reach cover_switch(), including one that changes nothing.
    if (switches || word != word_before || (!since && (pairs || p.blind_round)))
        impl_->request(plays, since ? Impl::no_place : beside, 0);
    impl_->remove(~filled, plays); // The filter left takes over if it did not play.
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
    const auto asked = i.choice.load(std::memory_order_acquire),
               done = i.followed.load(std::memory_order_acquire);
    if (const auto place = Impl::place_of(asked);
        !(asked & Impl::brought_choice) && Impl::number_of(done) < Impl::number_of(asked) &&
        i.playing_place.load(std::memory_order_relaxed) != place) {
        if (Impl::beside_of(done) == place)
            return i.partner_wait.load(std::memory_order_relaxed);
        // An idle one: at most, before start() says.
        return caught_up_after(i.tails[place].load(std::memory_order_relaxed) + i.block,
                               i.catch_ups[place].load(std::memory_order_relaxed));
    }
    const auto left = i.wait_left.load(std::memory_order_relaxed);
    return left ? std::optional(left - 1) : std::nullopt;
}
std::size_t HostProcessor::playing_slot() const noexcept {
    return impl_->slot_at(impl_->playing_place.load(std::memory_order_relaxed));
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
    m.inputs.resize(impl_->inputs);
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
        for (std::size_t c = 0; c < impl_->inputs; ++c) {
            const auto& from = impl_->input_meters[c];
            m.inputs[c] = {std::bit_cast<float>(from.peak.load(std::memory_order_acquire)),
                           from.full.load(std::memory_order_acquire)};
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
        m.inputs.assign(m.inputs.size(), {});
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
