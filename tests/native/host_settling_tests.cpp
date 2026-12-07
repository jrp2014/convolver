// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-39 step 2, PLUG-84: when the host has settled its rate and channels
// (HostSettling). The expected answers are the adapter contract's "state that
// arrives before the host is configured", written out here, for the hosts'
// orders that made each rule: REAPER's placeholder start, a JUCE host's
// 44.1 kHz probe and Audacity's brief start of its window's copy. The
// adapters' own tests (vst3.adapter restored_while_host_settles, au.adapter
// layout_probe_before_restore) and the lifecycle runners replay those orders
// through each format's API.
#include "cases.hpp"
#include "host_settling.hpp"
#include "require.hpp"
#include <iostream>
#include <stdexcept>
#include <string>

using namespace convolver;

namespace {
using ::convolver::test::require;
const HostLayout stereo{48000, 2, 2}, six{48000, 6, 6}, probe{44100, 2, 2};

bool known_as(const HostSettling& s, const HostLayout& now) {
    const auto k = s.known(now);
    return k && same_configuration(*k, now);
}

// PLUG-84 (jrp, 6 December 2026): restored state, and a session the host
// opens, is kept whatever the host has done, and judged at each start.
// Before PLUG-84 VST3 refused it once audio had played with the
// configuration and the Audio Unit whenever its formats were bound; the
// surviving check of what a refusal protected, a file chosen while a
// suiting filter plays, is chosen_file() below and native.host
// kept_unless_one_plays.
void restored_state_kept() {
    HostSettling s;
    const auto kept = [&] {
        for (const auto kind : {HostRequestKind::restore, HostRequestKind::session})
            if (s.check(kind) != HostLoadCheck::keep_until_suited)
                return false;
        return true;
    };
    require(kept(), "restored state refused before any start");
    // REAPER reopening a project: started on stereo buses, state restored,
    // stopped, given the track's six channels, started again and played.
    s.started(stereo);
    require(kept(), "restored state refused before audio played");
    s.stopped();
    s.started(six);
    s.played();
    require(kept(), "restored state refused while the host plays");
    s.stopped();
    require(kept(), "restored state refused after audio played");
    s.started(six);
    require(kept(), "restored state refused at a restart with the same buses");
}

// Both formats: the configuration is known while started, and after a stop
// only while it is that of the last start in which audio was processed. A
// JUCE host's probe (initialized at 44.1 kHz, stopped unrendered) and
// setupProcessing alone never count.
void known_after_audio() {
    HostSettling s;
    require(!s.known(probe) && !s.last_start(), "known before any start");
    s.started(probe);
    require(known_as(s, probe), "not known while started");
    s.stopped();
    require(!s.known(probe), "an unrendered probe counts as the host's settings");
    // The project's own configuration, played.
    s.started(stereo);
    s.played();
    s.stopped();
    require(known_as(s, stereo), "played configuration not known after the stop");
    require(!s.known(probe) && !s.known(six), "known at other settings");
    // A later unrendered start at other settings leaves the played ones.
    s.started(probe);
    s.stopped();
    require(known_as(s, stereo) && !s.known(probe), "an unrendered start replaced the played one");
    require(s.last_start() && same_configuration(*s.last_start(), probe), "last start");
}

// PLUG-27, both formats: a chosen file is checked as settled for not suiting
// the host (keep_unless_one_plays, PLUG-42) only while the host plays audio
// through the plug-in (started, and audio has played with that
// configuration); otherwise it waits and is checked at the next start. Audacity 4.0.2's order for
// its window's copy: set up at 44.1 kHz, started for a moment with one block of silence to pass on
// an edit, stopped, while the project plays at 48 kHz in other copies.
void chosen_file() {
    HostSettling s;
    const auto chosen = [&] { return s.check(HostRequestKind::chosen_file); };
    require(chosen() == HostLoadCheck::keep_until_suited, "refused before any start");
    s.started(probe);
    require(chosen() == HostLoadCheck::keep_until_suited, "refused while started before any audio");
    s.played();
    require(s.playing(), "audio processed while started is not the host playing");
    require(chosen() == HostLoadCheck::keep_unless_one_plays,
            "waits for the host while it plays audio");
    s.stopped();
    require(chosen() == HostLoadCheck::keep_until_suited && !s.playing(), "refused while stopped");
    // A host that keeps the plug-in started and plays (REAPER). A new
    // start has processed nothing yet.
    s.started(stereo);
    require(!s.playing(), "playing at a start before any audio");
    s.played();
    require(chosen() == HostLoadCheck::keep_unless_one_plays,
            "waits for the host while it plays audio again");
    s.stopped();
    s.started(stereo);
    require(!s.playing(), "a restart with the same configuration counted as playing");
    // jrp's review of 21 November 2026: a file chosen after that restart,
    // before its first block, waits like one chosen before any audio.
    require(chosen() == HostLoadCheck::keep_until_suited,
            "a choice after a restart refused before audio in this start");
    s.played();
    require(chosen() == HostLoadCheck::keep_unless_one_plays,
            "waits for the host while it plays after the restart");
}

// Calls a host makes out of order bind nothing they should not: a stop
// before any start, and a second start without a stop, which counts as a
// start with the new configuration.
void out_of_order() {
    HostSettling s;
    s.stopped();
    require(!s.known(stereo) && !s.last_start(), "a stop before any start bound something");
    s.started(stereo);
    s.played();
    s.started(six);
    require(known_as(s, six), "the second start is not the host's configuration");
    s.stopped();
    require(!s.known(stereo) && !s.known(six),
            "a start without a stop, or one with no audio, still counts");
    require(s.check(HostRequestKind::restore) == HostLoadCheck::keep_until_suited,
            "restored state after a second start without a stop");
}
} // namespace

int main() {
    if (test::run_cases({
            {"restored_state_kept", restored_state_kept},
            {"known_after_audio", known_after_audio},
            {"chosen_file", chosen_file},
            {"out_of_order", out_of_order},
        }))
        return 1;
    std::cout << "host settling tests passed\n";
    return 0;
}
