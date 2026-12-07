// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-39 step 2: one rule for when the host has settled its sample rate and
// channels, for the adapters whose hosts may restore state before they choose
// them (VST3 and the Audio Unit; LV2 always knows them).
//
// Each adapter feeds the same three events and asks two questions:
// - started(): the host started the plug-in with a configuration (VST3
//   setActive(true), the Audio Unit's Initialize);
// - played(): audio with samples was processed (the audio thread; one
//   relaxed atomic store, no lock, no allocation);
// - stopped(): the host stopped it (VST3 setActive(false), Cleanup);
// - known(): the host's configuration if it counts as known, to check
//   requests against (HostFilter::load()'s `host`);
// - check(): what a request that does not suit that configuration means
//   (HostFilter::load()'s HostLoadCheck); a chosen single filter is read for
//   that configuration only when it is settled (any answer but
//   keep_until_suited); a configuration list is kept whole and chooses its
//   entry at each start (EDGE-1).
//
// A file chosen in the window follows one rule in both formats (PLUG-27,
// jrp, 20 November 2026): it is refused for not suiting the host only while
// the host is playing audio through the plug-in with its configuration
// (started, and audio processed in this start: playing(); PLUG-41);
// otherwise it is
// kept and checked when the host starts with its configuration, as a preset
// is. Audacity 4.0.2 sets its window's copy up at 44.1 kHz and starts it only
// for a moment to pass on parameter edits, whatever rate the project plays
// at, so a 48 kHz filter chosen there before playback was refused (jrp's
// Audacity run, 20 November 2026).
//
// PLUG-84 (jrp, 6 December 2026): restored state, and a session the host
// opens, is always kept and judged at each start (keep_until_suited), in
// both formats, so no host order needs telling apart: a start on placeholder
// buses before a project is restored (REAPER; jrp's crossover retest, 7
// November 2026), or a JUCE host's 44.1 kHz layout probe before it prepares
// to play, at most shows Mismatch until a start suits the filter. Before
// PLUG-84 VST3 refused restored state once audio had played with the
// configuration (HostBinding::activation) and the Audio Unit whenever its
// formats were bound (HostBinding::rendering).
//
// The configuration counts as known while the host has the plug-in started,
// and, stopped, while it is still that of the last start in which audio was
// processed, in both formats: an unrendered start (the JUCE probe, or a
// start for a moment that processes nothing) never stands for the host's
// settings once it stops, so a restore then waits for the next start rather
// than being judged against it.
//
// The control-side members are used under the adapter's control lock;
// played() may run on the audio thread at the same time.
#pragma once
#include "convolver/host.hpp"
#include <atomic>
#include <optional>

namespace convolver {

class HostSettling {
  public:
    void started(const HostLayout& now) noexcept {
        started_ = now;
        active_ = true;
        played_now_.store(false, std::memory_order_relaxed);
    }
    void played() noexcept {
        played_now_.store(true, std::memory_order_relaxed);
    }
    void stopped() noexcept {
        active_ = false;
        if (played_now_.load(std::memory_order_relaxed))
            committed_ = started_;
    }

    // `now`: the configuration the host has set. While started it is the
    // host's; stopped, it counts only while it still matches the last start
    // in which audio was processed.
    std::optional<HostLayout> known(const HostLayout& now) const noexcept {
        if (active_ || (committed_ && same_configuration(*committed_, now)))
            return now;
        return std::nullopt;
    }
    // PLUG-27 (jrp, 20 and 21 November 2026): whether the host is playing
    // audio through the plug-in now: started, and audio processed in this
    // start. Adapters confirm a chosen filter's check (HostFilter::confirm())
    // only when they see this on a control call while the host is still
    // running the plug-in, never at the stop, so a brief start such as
    // Audacity 4.0.2's FlushParameters (start, one block, stop, with no
    // control call between) confirms nothing, without guessing which starts
    // are brief.
    bool playing() const noexcept {
        return active_ && played_now_.load(std::memory_order_relaxed);
    }
    // Whether the host has the plug-in started now (PLUG-89: VST3 refuses a
    // new rate or layout while it is).
    bool active() const noexcept {
        return active_;
    }
    // The configuration of the current or last start, which processors are
    // built for (VST3 builds one for a new Latency with it).
    const std::optional<HostLayout>& last_start() const noexcept {
        return started_;
    }
    HostLoadCheck check(HostRequestKind kind) const noexcept {
        // PLUG-27, both formats: a chosen file is refused for not suiting
        // the host only while the host plays audio in this start, and then
        // only while a filter that suits it plays (PLUG-42). PLUG-84:
        // restored state and a session are always kept and judged at each
        // start.
        if (kind == HostRequestKind::chosen_file && playing())
            return HostLoadCheck::keep_unless_one_plays;
        return HostLoadCheck::keep_until_suited;
    }

  private:
    bool active_ = false;
    std::optional<HostLayout> started_;   // The current or last start.
    std::optional<HostLayout> committed_; // The last start in which audio was processed.
    std::atomic<bool> played_now_{false}; // Audio processed in this start.
};

} // namespace convolver
