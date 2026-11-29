<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Finished TODO items through 0.22.0

Archived on 29 November 2026. These 99 items were already listed as done
in 0.22.0. Their entries come from the [TODO list](../../../TODO.md#done)
at `4656486b` (0.22.17), with relative links adjusted for this folder.
Earlier entries are in the [archive index](README.md).

- [x] **REL-16 — A release-notes merge makes the tag.** 27 November 2026,
  found preparing the tenth preview, PR #351
  ([source versioning](../../develop/versioning.md#automatic-patch-versions)).
- [x] **PLUG-67 — Window fixes from the first-pass review.** 27 November
  2026, from jrp's first-pass review of 0.18.27 to 0.18.34, PR #347
  ([Convolver's window](../../use/plugins.md#convolvers-window)).
- [x] **VST3-31 — Restored values at the host's first read, and no other
  filter's name saved.** 27 November 2026, from jrp's first-pass review of
  0.18.27 to 0.18.34 and §2.1 of his review of `7bd024f`, PR #345
  ([plug-in contract](../../develop/plugin-contract.md)).
- [x] **IO-17 — A filter or input from a pipe that is read more than once.**
  27 November 2026, PR #349
  ([input files](../../use/command-line.md#input-files)).
- [x] **REL-15 — Production gate: covered evidence and a boolean switch.**
  27 November 2026, from jrp's first-pass review of 0.18.27 to 0.18.34,
  PR #348 ([production gates](../../develop/releasing.md#production-gates)).
- [x] **IO-16 — Pipes named by path as input or filter.** Found in the IO-12
  review, 27 November 2026, PR #346
  ([input files](../../use/command-line.md#input-files)).
- [x] **PLUG-66 — Routing brackets decided from the routes.** 27 November
  2026, from jrp's review of `d6d03ec9` (simplification 3), PR #341
  ([Convolver's window](../../use/plugins.md#convolvers-window)).
- [x] **IO-12 — Float samples in an extensible Wave64 file.** 27 November
  2026, from jrp's review of `ca12f773`, PR #335
  ([input files](../../use/command-line.md#input-files)). The libsndfile
  report is drafted for jrp to post.
- [x] **EDGE-18 — No output-count remedy that cannot help.** jrp's review
  of `d6d03ec9`, 27 November 2026, PR #340
  ([configurations](../../use/configuration.md)).
- [x] **PLUG-59 — Preset data without a borrowed state.** jrp's review of
  `d6d03ec9`, 27 November 2026, PR #343
  ([architecture](../../develop/architecture.md)).
- [x] **DOC-28 — Split the folded details' description.** jrp's review of
  `d6d03ec9`, 27 November 2026, PR #344
  ([Convolver's window](../../use/plugins.md#convolvers-window)).
- [x] **IO-15 — Remove an unfinished preset.** jrp's review of `d6d03ec9`,
  27 November 2026, PR #339 ([plug-in presets](../../use/presets.md)).
- [x] **REL-14 — Next preview's notes from 0.18.29.** jrp's reviews of
  `d6d03ec9` and `9f9debed`, 27 November 2026, PR #342
  ([releasing](../../develop/releasing.md#publishing-an-unsigned-preview)).
- [x] **PLUG-65 — One source for the Gain mode and Latency help.**
  27 November 2026, from jrp's review of `ca12f773`
  ([architecture](../../develop/architecture.md#the-shared-macos-window)).
- [x] **DIAG-12 — Window text not taken apart from the log's sentences.**
  27 November 2026, from jrp's review of `547e2dd8` (section 3), PR #318
  ([status and log](../../develop/plugin-contract.md#status-and-log)).
- [x] **PERF-28 — Check and encode a preset's state once for every
  format.** 27 November 2026, from jrp's duplication review of `547e2dd8`,
  PR #320
  ([presets](../../use/presets.md)).
- [x] **PLUG-63 — The accepted filter's figures in one record.** 27 November
  2026 (#337, [host.hpp](../../../include/convolver/host.hpp)).
- [x] **REL-13 — Release-notes text outside the release script.** jrp's
  review of `7bd024f`, 27 November 2026, PR #336
  ([releasing](../../develop/releasing.md#publishing-an-unsigned-preview)).
- [x] **IO-13 — Paths too long for Windows named as such.** Found 26
  November 2026 with a preset test on the Windows runners (PR #308); jrp
  asked for the item. PR #332
  ([output safety](../../use/command-line.md#output-safety)).
- [x] **PERF-27 — Peak and noise gain in one pass.** jrp's review of
  `7bd024f`, 26 November 2026, PR #323
  ([implementation map](../../develop/architecture.md)).
- [x] **PLUG-51 — Every output's routes.** 26 November 2026, PR #315
  ([Convolver's window](../../use/plugins.md#convolvers-window)).
- [x] **PLUG-57 — Mono filters laid out on each channel only where they are
  built.** jrp's review of `7bd024f`, 26 November 2026, PR #330
- [x] **PLUG-58 — The VST3 controller reads only a restored state's
  header.** jrp's review of `7bd024f`, 26 November 2026, PR #331
- [x] **IO-14 — One definition of each RAW format's sample width.**
  27 November 2026, from jrp's duplication review of `547e2dd8`, PR #329
  ([RAW streams](../../use/command-line.md#raw-streams)).
- [x] **PLUG-62 — One accepted-load log line for every format.** 26 November
  2026 (#325, [host_log.hpp](../../../portable/host_log.hpp)).
- [x] **PLUG-61 — One processor-start step for every format.** 26 November
  2026 (#321, [host.hpp](../../../include/convolver/host.hpp)).
- [x] **PLUG-60 — One way to build a HostProcessor.** 26 November 2026
  (#317, [host.hpp](../../../include/convolver/host.hpp)).
- [x] **EDGE-17 — One routing decision for loading and `--inspect`.**
  jrp's review of `547e2dd`, 26 November 2026, PR #327
  ([implementation map](../../develop/architecture.md)).
- [x] **PERF-26 — Saves from a snapshot, encoded outside the lock.** jrp's
  review of `7bd024f`, 26 November 2026, PR #319
  ([host state](../../develop/plugin-contract.md#host-state)).
- [x] **REL-12 — Release notes from the evidence.** jrp's review of
  `7bd024f`, 26 November 2026, PR #314
  ([production gates](../../develop/releasing.md#production-gates)).
- [x] **PLUG-64 — One step for a new Gain mode in every format.**
  27 November 2026, from jrp's duplication review of `547e2dd8`, PR #328
  ([settings](../../develop/plugin-contract.md#settings)).
- [x] **PERF-25 — Saved samples in one copy.** jrp's review of `7bd024f`,
  26 November 2026, PR #310
  ([host state](../../develop/plugin-contract.md#host-state)).
- [x] **PLUG-56 — Option-click reset that holds to the release.** jrp's
  review of `7bd024f`, 26 November 2026, PR #309
  ([the window](../../use/plugins.md#convolvers-window)).
- [x] **PLUG-55 — Numbers that do not follow the host's locale.** jrp's
  review of `7bd024f`, 26 November 2026, PR #309
  ([the window](../../use/plugins.md#convolvers-window)).
- [x] **PLUG-54 — Refuse a `--name` a preset cannot keep.** jrp's reviews
  of `7bd024f`, 26 November 2026, PR #308
  ([make a preset](../../use/presets.md#make-a-preset)).
- [x] **PERF-24 — Plug-in mixing as one formula.** 26 November 2026
  (#313, [HostProcessor](../../../portable/host_processor.cpp)).
- [x] **VST3-30 — A pending Latency or Gain mode kept as one record.**
  27 November 2026, from jrp's duplication review of `547e2dd8`, PR #326
  ([settings](../../develop/plugin-contract.md#settings)).
- [x] **PERF-23 — The noise estimate in large blocks again.** 26 November
  2026 (#311, [offline blocks](../../develop/fft-measurements.md#offline-blocks)).
- [x] **DIAG-13 — One record for a kept filter that cannot play.** jrp's
  duplication review of `547e2dd8`, 26 November 2026, PR #322
  ([states and transitions](../../develop/plugin-contract.md#states-and-transitions)).
- [x] **DOC-27 — One authoritative table for what plays, is saved and
  shows.** jrp's review of `547e2dd8`, 26 November 2026
  ([states and transitions](../../develop/plugin-contract.md#states-and-transitions)).
- [x] **CI-55 — The engine stress test's time limit fits the slowest
  build.** 27 November 2026, PR #324
  ([native production tests](../../develop/testing.md#native-production-tests)).
- [x] **EDGE-16 — Ambisonics B-format recognised in RF64, Wave64 and after
  many chunks.** jrp's review of `7bd024f`, 26 November 2026, PR #307
  ([mono and true-stereo IR files](../../use/configuration.md#mono-and-true-stereo-ir-files)).
- [x] **PLUG-53 — The preset's own name as the window's heading.** jrp's
  choice of 26 November 2026, from the window's design review, with one
  shared preset name in the host state. 26 November 2026, PR #304
  ([the window](../../use/plugins.md#convolvers-window)).
- [x] **PLUG-52 — The window's design review of 26 November 2026.** jrp
  chose findings 1 to 8, 10 and 11, and then the Gain mode names (finding
  9). 26 November 2026, PR #300
  ([the window](../../use/plugins.md#convolvers-window)).
- [x] **REL-11 — Clean installs on the oldest systems CI offers.** 26 November
  2026, PR #302
  ([publishing](../../develop/releasing.md#publishing-an-unsigned-preview)).
- [x] **VST3-29 — Keep host edits with their connection, and restores made
  off the UI thread out of the controller's way.** 25 November 2026, from
  jrp's review of `main` since `v0.18.16`
  ([adapter contract](../../develop/plugin-contract.md#settings)).
- [x] **DIAG-11 — Word a declined channel layout as an offer.** 25 November
  2026 (jrp asked for it after the HOST-12 soak's log).
- [x] **HOST-12 — A long REAPER soak with reverb returns.** 25 November
  2026, PRs #288 and #294; jrp's run on the 0.18.23 candidate: no new
  underrun ([record](../reviews/2026-11-25-host12-reaper-soak.md)).
- [x] **DOC-26 — Bring the host evidence on the status page up to date.**
  25 November 2026 ([status](../../project/status.md)).
- [x] **VST3-28 — Keep a pending VST3 choice with the connection it was
  made on.** 25 November 2026, from jrp's review of `777299f3`
  ([adapter contract](../../develop/plugin-contract.md#settings)).
- [x] **EDGE-3 — Reverb file layouts without a configuration.** 25 November
  2026, PR #292 ([configuration](../../use/configuration.md#mono-and-true-stereo-ir-files)).
- [x] **PERF-21 — An everyday load budget.** 25 November 2026, PR #284
  ([the everyday budget](../../develop/fft-measurements.md#the-everyday-budget)).
- [x] **DOC-25 — Correct and tighten the README and user guides.**
  25 November 2026, PR #291 ([configuration](../../use/configuration.md#reverb-responses)).
- [x] **VST3-27 — Pair the VST3 controller only through its current
  connection.** 25 November 2026, from jrp's review of `33971caf`
  ([adapter contract](../../develop/plugin-contract.md#status-and-log)).
- [x] **FFT-5 — Estimate's overflow decided the same in every build.**
  25 November 2026, PR #286
  ([extreme levels and the FFTW plan](../../develop/fft-measurements.md#extreme-levels-and-the-fftw-plan)).
- [x] **VST3-26 — The VST3 controller calls its processor directly.** 24
  November 2026, from jrp's step back after VST3-18 and VST3-19
  ([adapter contract](../../develop/plugin-contract.md#settings)).
- [x] **VST3-25 — Generated sequences for the two VST3 halves.** 24 November
  2026, from jrp's review of the shared-processor proposal
  ([VST3 tests](../../develop/testing.md#vst3-tests)).
- [x] **VST3-19 — Let an accepted preset win over a Latency or Gain mode
  chosen before it.** 24 November 2026, PR #279, jrp's review of 0.18.14
  ([adapter contract](../../develop/plugin-contract.md)).
- [x] **VST3-22 — A damaged report leaves Status as it was.** 24 November
  2026, jrp's review of 0.18.14
  ([adapter contract](../../develop/plugin-contract.md)).
- [x] **VST3-21 — Windows Gain note in the notes' small type.** 24 November
  2026, jrp's review of 0.18.14
  ([settings](../../use/plugins.md#settings)).
- [x] **VST3-20 — Restore digest without a second copy of the filter.**
  24 November 2026, jrp's review of 0.18.14
  ([adapter contract](../../develop/plugin-contract.md)).
- [x] **VST3-18 — Keep settings changed after a refused preset when its
  answer arrives late.** 23 November 2026, PR #278, jrp's review of 0.18.12
  ([adapter contract](../../develop/plugin-contract.md)).
- [x] **CI-53 — Later pushes carry a passed result forward.** 21 November
  2026, PR #264 ([drafts and later pushes](../../develop/testing.md#drafts-and-later-pushes)).
- [x] **CI-54 — Drafts run Lint and the Linux jobs.** 21 November 2026,
  PR #264 ([drafts and later pushes](../../develop/testing.md#drafts-and-later-pushes)).
- [x] **DOC-21 — Fewer pushes and review rounds for simple changes.**
  21 November 2026, PR #264 ([while working](../../develop/workflow.md#while-working),
  [which changes need a review](../../develop/workflow.md#which-changes-need-one)).
- [x] **DOC-24 — What to expect, for each use.** 23 November 2026, PR #277
  ([README](../../../README.md#what-to-expect)).
- [x] **DOC-23 — Record performance then and now.** 22 November 2026,
  PR #270 ([measurements](../../develop/fft-measurements.md#performance-then-and-now)).
- [x] **PLUG-50 — Gain mode in the Gain row; one Choose Filter menu.**
  22 November 2026, PR #273 ([Convolver's
  window](../../use/plugins.md#convolvers-window)).
- [x] **PLUG-49 — Keep a waiting configuration list when Audacity starts
  playback.** 22 November 2026, PR #271, jrp's live session on 0.18.10
  ([loading a filter](../../use/plugins.md#loading-a-filter)).
- [x] **PLUG-48 — Keep the shown settings when a restored preset is
  refused.** 22 November 2026, PR #271, jrp's live session on 0.18.10
  ([adapter contract](../../develop/plugin-contract.md)).
- [x] **HOST-11 — One command for the REAPER checks.** 22 November 2026,
  PRs #245, #251, #255 and #274; jrp's run on 0.18.10 built from the
  published tag ([REAPER from one command](../../develop/host-testing.md#reaper-from-one-command)).
- [x] **PLUG-47 — Add a list read again by itself to Recent.** 21 November
  2026, PR #269, jrp's review of the 0.18 candidate
  ([loading a filter](../../use/plugins.md#loading-a-filter)).
- [x] **PLUG-46 — Report a stopped plug-in's tail at the filter's own
  rate.** 21 November 2026, PR #269, jrp's review of the 0.18 candidate
  ([adapter contract](../../develop/plugin-contract.md)).
- [x] **AU-19 — Show an uninitialized Audio Unit's Latency as selected for
  the next start.** 21 November 2026, PR #269, jrp's review of the 0.18
  candidate ([Status](../../use/plugins.md#status-and-the-convolver-log)).
- [x] **PLUG-44 — Say each fact once in the window and host views.** 21
  November 2026, PR #267, jrp's choice of items 1 to 12 from the
  interface review of the same day
  ([window](../../use/plugins.md#convolvers-window)).
- [x] **DOC-22 — Host-testing steps that match the 0.18 defaults.**
  21 November 2026, PR #268
  ([host testing](../../develop/host-testing.md#prepare-the-mac)).
- [x] **REL-10 — Make the example echo clearly audible.** 21 November 2026,
  PR #266 ([plug-in examples](../../../examples/plugin-presets/README.md)).
- [x] **CI-52 — Time limits for the fuzz and version jobs.** 21 November
  2026, PR #263
  ([fuzz smoke tests](../../develop/testing.md#fuzz-smoke-tests-and-longer-campaigns)).
- [x] **PLUG-42 — Keep a filter refused only for the host's channels or
  rate.** 21 November 2026, PR #258, jrp's decision of the same day (found
  in Ardour 8.4 by HOST-10): VST3 and the Audio Unit refuse a filter that
  does not suit the host only while one that suits it plays; otherwise
  they keep it, save it as the filter and play it at the next start that
  suits it ([contract](../../develop/plugin-contract.md#loading-and-failure)).
- [x] **DOC-20 — Shared records without merge conflicts.** 21 November
  2026, PR #257
  ([change fragments](../../develop/workflow.md#change-fragments)).
- [x] **DIAG-10 — Status says what the window says.** 21 November 2026,
  PR #261 ([plug-ins](../../use/plugins.md#status-and-the-convolver-log),
  [decision](../../project/decisions.md#diagnostics)).
- [x] **PLUG-24 — `HostProcessor` in its own source file.** 21 November
  2026, PR #260 ([architecture](../../develop/architecture.md#components-and-source-of-truth)).
- [x] **CI-51 — One Audio Unit job instead of three.** 21 November 2026,
  PR #259 ([CI triggers](../../develop/testing.md#ci-triggers)).
- [x] **CI-50 — The VST3 lifecycle test's time limit matches the other
  formats'.** 21 November 2026, PR #259
  ([lifecycle sequences](../../develop/testing.md#lifecycle-sequences-plug-7)).
- [x] **CI-49 — Advisory upstream lilv off pull requests; Monday runs
  staggered.** 21 November 2026, PR #259
  ([pre-releases](../../develop/build.md#pre-releases-and-newer-upstream-versions)).
- [x] **PLUG-39 — One consolidation of the load and restore path.** 21
  November 2026, PRs #200, #205, #213, #217, #219, #224, #226, #230 to
  #232, #236, #246, #250 and #256 ([plan](../plans/2026-11-13-load-restore-consolidation.md),
  [adapter contract](../../develop/plugin-contract.md#replacement-and-threads)).
- [x] **HOST-10 — Ardour's VST3 channels and settings.** 21 November 2026,
  PR #247: on Ardour's default Strict-I/O tracks mono and stereo play; a
  crossover needs the LV2 on a Flexible-I/O track, where the VST3 gets 2
  in, 2 out (a mono filter plays once its outputs are set by hand); the
  VST3's Gain mode and Latency are hidden
  ([plug-ins](../../use/plugins.md#ardour)).
- [x] **VST3-17 — Audacity keeps a filter chosen in the window.** 21
  November 2026, PRs #177, #233 and #252: jrp's Audacity pass on 0.16.14
  ([in Audacity](../../use/first-sound-in-a-host.md#in-audacity),
  [record](../reviews/2026-11-21-vst3-17-audacity-pass.md));
  the drafted upstream issue stays in the project files for jrp.
- [x] **PLUG-40 — Keep a refused list's advice current.** 21 November
  2026, PR #252: a list refused before the host's settings were known is
  read again by itself once the window sees the host playing, and says the
  settings are known meanwhile
  ([plug-ins](../../use/plugins.md#loading-a-filter)).
- [x] **PLUG-41 — A chosen file waits for audio in this start.** 21
  November 2026, PR #252, from jrp's review of the same day: VST3 no longer
  refuses a file chosen after a restart from the earlier start's audio, and
  an Audio Unit render of zero frames no longer counts as playing
  ([contract](../../develop/plugin-contract.md#loading-and-failure)).
- [x] **PERF-3 — One measurement exercise: budgets, supported workloads and
  published evidence.** 21 November 2026, PR #248
  ([supported workloads](../../develop/fft-measurements.md#supported-workloads),
  [limits](../../use/limits.md#filter-length-channels-and-processor-load)).
- [x] **PLUG-30 — One rule for state a busy lock makes a call skip.**
  21 November 2026, PR #236, with PLUG-39 step 4a
  ([calls that do not wait for the control lock](../../develop/plugin-contract.md#calls-that-do-not-wait-for-the-control-lock)).
- [x] **CI-48 — No GCC 12 warnings from our sources in the Linux package.** 21
  November 2026, PR #244
  ([compilers and CI machines](../../develop/build.md#compilers-and-ci-machines)).
- [x] **CI-47 — Every plug-in target builds with the same warnings.** 21
  November 2026, PR #243
  ([compilers and CI machines](../../develop/build.md#compilers-and-ci-machines)).
- [x] **AU-18 — Render the Audio Unit in the hosts' orders of events.** 21
  November 2026, PR #242 ([AVAudioEngine render](../../develop/testing.md#avaudioengine-render)).
- [x] **HOST-9 — Play the VST3 and a saved Latency in the Ardour test.** 21
  November 2026, PR #237 ([Ardour, headless](../../develop/testing.md#ardour-headless)).
- [x] **PLUG-27 — Read a chosen filter before the host's audio settings
  are known.** 21 November 2026, PR #233: a chosen file waits ("Filter
  selected. Waiting for the host's audio settings.") until the host plays
  ([plug-ins](../../use/plugins.md#loading-a-filter)); checked in Audacity
  on 0.16.14 ([record](../reviews/2026-11-21-vst3-17-audacity-pass.md)).
- [x] **CI-46 — The VST3 plug-in builds with the others' warnings.** 20
  November 2026, PR #235
  ([compilers and CI machines](../../develop/build.md#compilers-and-ci-machines)).
- [x] **DOC-19 — Shorter project records.** 21 November 2026, PRs #238 to
  #241 ([recording progress](../../develop/workflow.md#recording-progress-in-todo)).
