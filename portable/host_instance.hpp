// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "comparison_edit.hpp"
#include "convolver/host.hpp"
#include "host_log.hpp"
#include "host_settling.hpp"
#include "output_settings.hpp"
#include "playing_processor.hpp"
#include "response_worker.hpp"
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

// PLUG-90 and ROBUST-19: the parts every plug-in instance holds around its
// filter, and the steps each format takes with them, so that a format adapter
// keeps only its SDK's calls, threads and notifications. Private to the
// plug-ins; the rules are the adapter contract's
// (docs/develop/plugin-contract.md).
namespace convolver {
namespace detail {
// ROBUST-19: `line`, a string or a callable that returns one, which is called
// here; empty when it cannot be built (memory ran out). Never throws, so a log
// line never refuses a load or stops audio, and no caller needs a try block.
template <class Text> std::string log_text(Text&& line) noexcept {
    try {
        if constexpr (std::is_invocable_v<Text>)
            return std::string(std::forward<Text>(line)());
        else
            return std::string(std::forward<Text>(line));
    } catch (...) {
        return {};
    }
}
} // namespace detail

// ROBUST-19: the lines an instance has for the Convolver log, queued from any
// thread and written by write() outside every other lock, so that writing the
// file never holds up the controls. A line that cannot be built or queued
// (memory ran out) is dropped: a log line never refuses a load or stops audio,
// so no caller needs its own try block. Its lock is a leaf: nothing else is
// taken while it is held.
class HostLines {
  public:
    using Line = std::pair<std::string, bool>; // The text, and whether it is a problem.
    // Queues `line`, a string or a callable that returns one, which is called
    // here. Left out: an empty line, the line queued last, and a problem
    // that repeats the last line under another request number, whatever
    // its preparation time (load_time_sentence(), PERF-16) (GarageBand
    // restored one preset five times in a second on a mono track, and five
    // identical failures pushed the useful lines out of Copy diagnostics,
    // jrp's run of AU-6).
    template <class Text> void add(Text&& line, bool problem = true) noexcept {
        queue(detail::log_text(std::forward<Text>(line)), problem, false);
    }
    // The same for news that is logged each time it happens (faults and
    // calls that played no filter: the log counts them): queued even if it
    // repeats, one queued line for each line of `line` (ROBUST-17).
    template <class Text> void add_each(Text&& line, bool problem = true) noexcept {
        queue(detail::log_text(std::forward<Text>(line)), problem, true);
    }
    bool empty() noexcept;
    // CI-87: writes every queued line to the Convolver log as `tag`, in the
    // order queued. Lines queued by another thread while this one writes
    // wait for this call to finish, so a caller that returns has seen its own
    // lines written. Never throws: a lock that fails leaves the lines queued
    // for the next call.
    void write(const char* tag) noexcept;
    // Drain the queue in order, releasing its lock before writing.
    std::vector<Line> take() noexcept;

    // Tests: called with 0 before the writing lock is taken and with 1 once
    // the lines are taken, before they are written (CI-87).
    static inline void (*writing_for_tests)(int stage) = nullptr;

  private:
    // Out of memory, or the lock failed: the line is dropped.
    void queue(std::string line, bool problem, bool each) noexcept;

    // Declared before lock_, which is taken under it, as the control lock is
    // declared before HostInstance's lines: every instance lock taken under
    // another lies above it in memory, so ThreadSanitizer, which may take a stack
    // mutex at a reused address for another one, sees no cycle between two
    // instances' locks.
    std::mutex writing_; // CI-87: held from taking lines until they are written.
    std::mutex lock_;    // lines_ and last_.
    std::vector<Line> lines_;
    std::string last_;
};

// PLUG-90: one plug-in instance's filter, the processor it plays, what it
// knows of the host's configuration and its log lines, with the steps every
// format takes with them. The adapter owns the threads and the SDK: it holds
// the control lock (Locked) around every step below except the log calls
// (lines and write_log()), publishes
// the latency and tail after each step that may change them, and tells its
// host and window. Nothing here allocates on, locks for or waits on the
// audio thread, which reads playing and settling's played() only.
class HostInstance {
  public:
    // `max_channels`, the format's channel bound; `tag`, the instance in the
    // Convolver log ("VST3 #2").
    HostInstance(int max_channels, std::string tag);
    HostInstance(const HostInstance&) = delete;
    HostInstance& operator=(const HostInstance&) = delete;

    // The control lock, which also frees processors no reader holds any more
    // (PlayingProcessor::reclaim()) and takes over the filter the host's own
    // control chose (EDGE-4, HostFilter::follow()).
    class Locked {
      public:
        explicit Locked(HostInstance& i) : lock_(i.control_) {
            i.playing.reclaim();
            i.follow_host();
        }

      private:
        std::lock_guard<std::mutex> lock_;
    };

    // The control lock if it is free now, freeing processors as Locked does:
    // for calls that must not wait while another holds it preparing a filter
    // (the Audio Unit's window and its bypass).
    class TryLocked {
      public:
        explicit TryLocked(HostInstance& i) : lock_(i.control_, std::try_to_lock) {
            if (lock_.owns_lock()) {
                i.playing.reclaim();
                i.follow_host();
            }
        }
        bool owns() const noexcept {
            return lock_.owns_lock();
        }

      private:
        std::unique_lock<std::mutex> lock_;
    };

    // Under the control lock: the shared adapter contract's control side.
    HostFilter filter;
    // The processor the audio thread plays, with one reader.
    PlayingProcessor<HostProcessor, 1> playing;
    // What the host's starts and stops say about its configuration.
    HostSettling settling;

    HostProcessor* host() const noexcept {
        return playing.newest();
    }

    // EDGE-4, audio thread, before it plays: the host's Filter Slot is at `slot`
    // now, from 0. `p` plays it if the host may choose it; otherwise what plays
    // goes on, and the control side says why.
    void host_slot(HostProcessor& p, std::uint32_t slot) noexcept {
        ask_slot(slot); // First: see ask_for_what_plays().
        take_slot(p);
    }
    // Audio thread, first in each call of a format whose host says only when
    // Filter Slot changes: plays the slot asked for if it was asked for since
    // the last call, or the processor is new to it. Whether it asked `p` for
    // another slot, so that the control side has something to follow.
    bool take_slot(HostProcessor& p) noexcept {
        const bool fresh = std::exchange(served_, p.serial()) != p.serial();
        const auto asked = asked_.load(std::memory_order_acquire);
        const auto slot = slot_of(asked);
        if ((std::exchange(served_request_, asked) == asked && !fresh) || slot >= max_bank_slots ||
            slot == p.chosen_slot())
            return false;
        p.host_select(slot);
        return true;
    }
    // Any thread: the slot Filter Slot is at. A load that is accepted, or a
    // switch in the window, moves it to what plays then, and the adapter tells
    // the host. None before the host has said, for a format that must hear it.
    std::optional<std::uint32_t> asked_slot() const noexcept {
        return held_slot(slot_of(asked_.load(std::memory_order_acquire)));
    }
    // The same as the host is to show it: of two versions of a file that Auto-Reload
    // keeps, one slot stands for both.
    std::optional<std::uint32_t> shown_slot() const noexcept {
        return held_slot(shown_of(asked_.load(std::memory_order_acquire)));
    }
    // Any thread, for a slot the host chose outside its audio calls:
    // take_slot() plays it, or the next control call takes it while nothing does.
    void ask_slot(std::uint32_t slot) noexcept {
        auto last = asked_.load(std::memory_order_relaxed);
        // The host repeating what it shows chooses no version over the other.
        if (shown_of(last) == slot && slot_of(last) != slot)
            return;
        while (!asked_.compare_exchange_weak(last, next_request(last, slot, slot),
                                             std::memory_order_acq_rel, std::memory_order_relaxed))
            ;
    }
    const std::string& tag() const noexcept {
        return tag_;
    }

    // Keep control_ before the log locks (see HostLines).
  private:
    std::mutex control_;
    // EDGE-2 step 7: declared after `filter`, so destroyed before the filter
    // it may be analysing; it waits for its thread, which holds its own
    // reference to the filter in any case.
    ResponseAnalysis analysis_;

  public:
    HostLines lines;
    // Outside the control lock: writes the queued lines (HostLines::write()).
    void write_log() noexcept {
        lines.write(tag_.c_str());
    }
    // DIAG-1: explains the faults the newest processor counted that no earlier
    // call explained, logging them each time. Returns what was
    // new; nothing without a processor.
    HostFaultReport observe_faults() noexcept;
    // Whether the faults are due a look: always unless `only_if_due`, then at
    // most every ten seconds (an open window asks twice a second).
    bool faults_due(bool only_if_due) noexcept;

    // PLUG-10, under the control lock: the newest processor's output meters,
    // for the window and Copy Diagnostics; nullopt while none plays.
    // During a blind comparison they say only that they are hidden (EDGE-4).
    std::optional<HostMeters> meters() const {
        const auto* p = host();
        if (!p)
            return std::nullopt;
        auto m = p->meters();
        if (filter.blind()) {
            m.hidden = true;
            m.outputs.clear();
            m.inputs.clear();
            m.waiting.reset();
        }
        return m;
    }
    // PLUG-10, under the control lock: the window's Clear Peaks.
    void reset_meters() noexcept {
        if (auto* p = host())
            p->reset_meters();
    }

    // EDGE-2 step 7, under the control lock: the response of the filter that
    // plays (HostFilter::filter(), a configuration list's entry for the
    // host), for the window while it shows Response. The first call for a
    // filter starts its analysis on the instance's own low-priority thread
    // and says it is analysing; later calls return it once it is ready.
    // Nothing a load, a switch or the audio thread waits for. With it, that
    // of the filter it is compared with (EDGE-4).
    ResponseAnalysis::Answer response() {
        return analysis_.request(filter.filter(), filter.filter_identity(), filter.partner_filter(),
                                 filter.partner_identity());
    }
    // The window closed or stopped showing Response: the analysis in
    // progress stops. Any thread; needs no lock.
    void stop_response() {
        analysis_.cancel();
    }

    // The host starts the instance for `now`: EDGE-1's list entry for it,
    // a processor built for it and offered to the audio thread, the start
    // recorded, and the line that says what plays logged (a problem when it
    // plays a silent failure or has a notice). If no processor can be built,
    // the failure is recorded and logged instead and false is returned.
    bool start(const HostLayout& now, std::size_t max_frames, const HostSettings&,
               bool bypassed) noexcept;
    // The host stops it: no processor plays. `wait`: until the audio thread
    // holds none, so every one is freed (VST3); otherwise the next
    // control call frees one a call still holds (the Audio Unit: a render's
    // input callback may call into the unit, so it is not waited for under
    // the lock).
    void stop(bool wait) noexcept;
    // An exception building a processor (null: not a std::exception),
    // recorded and logged; a failed first start plays silence.
    void fail_activation(const std::exception* error) noexcept;

    // A request, through HostFilter::load() with the check the host's state
    // asks for (HostSettling::check()): a filter that plays is given the new
    // playback in place. Throws if it is refused, changing nothing; the
    // adapter then calls refuse().
    struct Installed {
        HostChange change;
        HostLoadCheck check = HostLoadCheck::keep_until_suited;
        std::optional<HostLayout> known; // The host's configuration, if known.
        // PERF-72: the request's Latency plays already, in a processor built
        // for it (the overload below); the adapter applies no Latency change.
        bool restarted = false;
        // PLUG-119: Gain mode went from Manual to Estimated for this file
        // (LoudFile): too_loud_db().
        std::optional<double> too_loud_db;
    };
    Installed install(HostState next, const HostRequest& request, const HostLayout& now) {
        return install(std::move(next), request, now, nullptr, nullptr, nullptr);
    }
    // PLUG-119: how install() turns Gain mode to Estimated for a file
    // chosen in the window that is far too loud for the default Gain
    // (too_loud_db()): `settings`, Gain and Gain mode as the window shows
    // them now, and `to_estimated`, which makes Estimated the mode the audio
    // side plays. It is called under the control lock, after the filter is
    // prepared and just before the audio side can take it, so the filter is
    // never heard at 0 dB and a file that fails changes nothing. The adapter
    // then tells the host (Installed::too_loud_db). Never for restored
    // state, a preset with its own settings, or a reload
    // (HostRequest::reloaded). Neither may throw.
    struct LoudFile {
        std::function<HostSettings()> settings;
        std::function<void()> to_estimated;
        bool bypassed; // EDGE-20: for an aligned copy (HostRequest::bypassed).
    };
    // PERF-72: what install() needs to build a new processor when the
    // request's settings bring another Latency than the processor playing, or
    // the filter's own delay is reported and becomes another (EDGE-13):
    // the host's largest block, the settings in use, for a request that brings
    // none, the adapter's bypass, used when the request
    // brings none or the host owns bypass (host_bypass: the Audio Unit, which
    // ignores a state's bypass, HostChange::bypass), and the adapter's test
    // hook for a preparation that fails (prepare).
    struct Restart {
        std::size_t max_frames = 0;
        bool bypassed = false;
        bool host_bypass = false;
        void (*prepare)() = nullptr;
        HostSettings settings{};
    };
    // PERF-72: as install(), but a request whose settings bring another
    // Latency while a processor plays, for the configuration of its last
    // start, prepares the filter once, in a processor built for the new
    // Latency, rather than in the one playing and then again for the
    // Latency. Once the load is accepted, `offer(processor, installed)`
    // applies the adapter's settings from `installed` (its HostChange) and
    // then hands the processor to the audio thread, so that its first block
    // already plays the restored Gain, Gain mode, Mix and bypass, never the
    // old ones with the new filter (jrp's review of PR 696); the line that
    // the Latency changed is logged and the result says so
    // (Installed::restarted). If that processor cannot be built, the
    // processor playing prepares the filter as install() does,
    // and the adapter's Latency change then tries the new Latency again and
    // says why it cannot be applied. A filter with another delay to report
    // cannot play in that one, so then the request is refused. `loud`: see
    // LoudFile.
    template <class Offer>
    Installed install(HostState next, const HostRequest& request, const HostLayout& now,
                      const Restart& restart, const Offer& offer, const LoudFile& loud = {}) {
        static_assert(std::is_nothrow_invocable_v<const Offer&, std::unique_ptr<HostProcessor>,
                                                  const Installed&>,
                      "handing the processor over must not fail (ROBUST-8)");
        std::unique_ptr<HostProcessor> built;
        auto installed = install(std::move(next), request, now, &restart, &built, &loud);
        if (built)
            offer(std::move(built), std::as_const(installed));
        return installed;
    }
    // After install() and the adapter's settings: the line that says what
    // was loaded (accepted_line()). A problem it repeats under another
    // request number is left out (HostLines::add()), as GarageBand restoring
    // one preset five times showed; a note always differs by its number.
    void log_accepted(const Installed&, const HostLayout& now, HostRequestKind,
                      const HostSettings& settings, bool bypassed) noexcept;
    // A refused request: a failed first load plays silence rather than the
    // unfiltered input, without allocating (ROBUST-3, ROBUST-7), and the line
    // that says why is logged.
    void refuse(bool bypassed) noexcept;

    // PLUG-71: a new Latency while a processor plays (change_latency()), for
    // the configuration of the last start; the adapter explains the faults
    // the old processor counted first. `offer` hands the new processor to the
    // audio thread and publishes the timing. The line is logged; returns
    // whether the Latency changed. Nothing without a processor.
    template <class Offer>
    bool change_latency(std::size_t max_frames, const HostSettings& chosen, bool bypassed,
                        void (*prepare)(), const Offer& offer) noexcept {
        const auto& started = settling.last_start();
        if (!host() || !started)
            return false;
        auto change = convolver::change_latency(filter, *started, max_frames, chosen, bypassed,
                                                *host(), prepare, offer);
        lines.add(std::move(change.line), change.problem);
        return change.changed;
    }
    // Whether the processor playing has the Latency of `chosen`, and reports
    // the filter's delay or not as it asks (EDGE-13), from now on if that
    // needs no other processor. False means change_latency(), or, where the
    // plug-in has not started, nothing.
    bool keeps_timing(const HostSettings& chosen) noexcept {
        return host() && host()->latency_frames() == chosen.latency &&
               host()->set_report_filter_delay(chosen.report_filter_delay);
    }
    // EDGE-13: what the host is told beside the Latency: what the processor
    // reports or, with none, the accepted filter's own delay while `on`.
    std::size_t filter_delay(bool on) const noexcept {
        if (const auto* p = host())
            return p->filter_delay_frames();
        try {
            return on ? filter.delay().reported() : 0;
        } catch (...) { // Out of memory: the next start tells the host.
            return 0;
        }
    }
    // EDGE-20: HostFilter's calls of the same names, for the processor that
    // plays; each change is logged, one line for all its outputs.
    Advice set_outputs(std::vector<HostOutputSettings>);
    void set_soloed(std::vector<std::size_t>);
    Advice set_never_unfiltered(bool);
    // What the user did to the outputs in a window, applied to the settings
    // held now and logged as the calls above are.
    OutputEdited edit_outputs(const OutputEdit&);
    // EDGE-4: what the user did to the filters compared in a window, under the
    // settings `chosen` in use, through install() and logged. Why it was
    // refused, and what was installed, when it changed anything: the adapter
    // then gives Installed::change to the processor and the host.
    struct Compared {
        Advice refused{};
        std::optional<Installed> installed{};
    };
    Compared edit_comparison(const ComparisonEdit& edit, const HostSettings& chosen, bool bypassed,
                             const HostLayout& now) {
        return edit_comparison(edit, chosen, bypassed, now, nullptr, nullptr);
    }
    // EDGE-13: the same for an adapter that reports a filter's own delay, which
    // an edit may change: as install() with a Restart, whose settings are
    // `chosen`.
    template <class Offer>
    Compared edit_comparison(const ComparisonEdit& edit, const HostSettings& chosen, bool bypassed,
                             const HostLayout& now, Restart restart, const Offer& offer) {
        restart.settings = chosen;
        std::unique_ptr<HostProcessor> built;
        auto done = edit_comparison(edit, chosen, bypassed, now, &restart, &built);
        if (built)
            offer(std::move(built), std::as_const(*done.installed));
        return done;
    }
    // PLUG-64: a new Gain mode, logged (change_gain_mode()).
    void change_gain_mode(const HostSettings& chosen) noexcept;
    // EDGE-14: Match loudness turned on or off, logged.
    void change_match_loudness(const HostSettings& chosen) noexcept;
    // PLUG-119: too_loud_db() of the accepted file, while the Gain mode it
    // changed still stands, for the report's note (HostReportFacts).
    std::optional<double> turned_down_db() const noexcept {
        return turned_down_db_;
    }

  private:
    // install()'s work; with `restart`, `built` receives the processor built
    // for the request's Latency, ready to offer.
    Installed install(HostState next, const HostRequest&, const HostLayout& now,
                      const Restart* restart, std::unique_ptr<HostProcessor>* built,
                      const LoudFile* loud);
    Compared edit_comparison(const ComparisonEdit&, const HostSettings& chosen, bool bypassed,
                             const HostLayout& now, const Restart* restart,
                             std::unique_ptr<HostProcessor>* built);

    // Under the control lock: HostFilter::follow(), and its line for the log.
    void follow_host() noexcept {
        follow_host(host());
    }
    void follow_host(const HostProcessor* processor) noexcept;
    // After an accepted load, which `processor` plays, if any: the slot asked for
    // is the one the load plays. One the host asked for since follow_host(), to
    // the filters before it, stands and is asked for again.
    void ask_for_what_plays(const HostProcessor* processor) noexcept;

    static std::optional<std::uint32_t> held_slot(std::uint32_t slot) noexcept {
        return slot < max_bank_slots ? std::optional(slot) : std::nullopt;
    }
    // The slot asked for and the one to show, max_bank_slots for none, below a
    // count of the requests, so that one for the same slot as before a load is
    // another.
    static constexpr std::uint64_t no_request = max_bank_slots << 4 | max_bank_slots;
    std::atomic<std::uint64_t> asked_{no_request};
    static std::uint32_t slot_of(std::uint64_t request) noexcept {
        return static_cast<std::uint32_t>(request & 15);
    }
    static std::uint32_t shown_of(std::uint64_t request) noexcept {
        return static_cast<std::uint32_t>(request >> 4 & 15);
    }
    static std::uint64_t next_request(std::uint64_t last, std::uint32_t slot,
                                      std::uint32_t shown) noexcept {
        return ((last >> 8) + 1) << 8 | shown << 4 | slot;
    }
    std::uint64_t followed_ = no_request; // Under control_: at follow_host().
    // Audio thread: HostProcessor::serial() and the request at its last call.
    std::uint64_t served_ = 0, served_request_ = no_request;
    const std::string tag_;
    std::chrono::steady_clock::time_point faults_at_{}; // Under control_.
    std::optional<double> turned_down_db_;              // Under control_.
};

} // namespace convolver
