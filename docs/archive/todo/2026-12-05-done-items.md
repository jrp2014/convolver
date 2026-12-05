<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Finished TODO items, 29 November to 5 December 2026

Archived on 5 December 2026, at the fold before the preview after 0.22.79,
as jrp decided on 4 December 2026. These 166 entries come from the
[TODO list](../../../TODO.md#done) at `0aff9489` (0.22.86) with the fold's
own entries added, and each is in the [changelog](../../../CHANGELOG.md).
Relative links are adjusted for this folder. Earlier entries are in the
[archive index](README.md).

- [x] **DIAG-30 — Glossary wording, LV2 instance names and accessibility
  names from the diagnostics audit of 0.22.79.** 5 December 2026
  ([status and the Convolver log](../../use/plugins.md#status-and-the-convolver-log)).
- [x] **DIAG-28 — The window's labels, the Status words and the Gain mode
  names from the diagnostics audit of 0.22.79.** 4 December 2026
  ([Convolver's window](../../use/plugin-window.md)).
- [x] **ROBUST-14 — Fix the confirmed bugs of the 0.22.80 engineering
  audit.** 4 December 2026, from an external audit
  ([plug-in log](../../develop/plugin-diagnostics.md)).
- [x] **CI-78 — Stop tests repeating work.** 5 December 2026, from the
  engineering audit of 0.22.80 ([testing](../../develop/testing.md)).
- [x] **DIAG-26 — Message wording the diagnostics audit of 0.22.79 found
  wrong.** 4 December 2026, PR #517
  ([Convolver's window](../../use/plugin-window.md)).
- [x] **DIAG-25 — No command-line options or repository paths in the
  plug-ins' messages.** 4 December 2026, PR #517
  ([IR file formats](../../use/configuration.md#ir-file-formats)).
- [x] **DIAG-24 — A retry for a missing estimate that works.** 4 December
  2026, PR #517 ([settings](../../use/plugins.md#settings)).
- [x] **DOC-71 — Keep internal work-item IDs and project jargon out of the
  user guides.** 4 December 2026, PR #520, from jrp's request to clean them up
  ([writing rules](../../develop/documentation.md#writing-rules)).
- [x] **VST3-35 — Text to and from the host through the SDK's
  `StringConvert`.** 4 December 2026
  ([format notes](../../develop/plugin-contract.md#format-notes)).
- [x] **DOC-70 — Typography rule for commands and what users see.** 4
  December 2026
  ([writing rules](../../develop/documentation.md#writing-rules)).
- [x] **DIAG-27 — Debugger output on Windows in UTF-16.** 4 December 2026
  ([status and log](../../develop/plugin-diagnostics.md#status-and-log)).
- [x] **CFG-3 — Read configurations saved in Windows-1252.** Closed 4
  December 2026: UTF-8 stays the only encoding
  ([configuration](../../use/configuration.md)).
- [x] **DOC-69 — Make the docs diagrams readable on GitHub, and add two.**
  4 December 2026, PR #516, from an external review of the diagrams
  ([concepts](../../use/concepts.md)).
- [x] **DOC-68 — Bring the status page and TODO up to date for the path to
  1.0.** 4 December 2026, PR #510 ([status](../../project/status.md)).
- [x] **REL-37 — Name another product's bundle in the macOS installer's
  notice.** 4 December 2026, from an external review of 0.22.41 to 0.22.75
  ([older copies on macOS](../../use/install.md#older-copies-on-macos)).
- [x] **REL-36 — Leave a per-user copy reached through a link.** 4 December
  2026, from an external review of 0.22.41 to 0.22.75
  ([Windows](../../use/install.md#windows)).
- [x] **REL-35 — Run the scripts on Python 3.8 and 3.9 again.** 4 December
  2026, from an external review of 0.22.68 to 0.22.75
  ([compilers and CI machines](../../develop/build.md#compilers-and-ci-machines)).
- [x] **REL-34 — Replace only Convolver's own bundle in Common Files.**
  4 December 2026, from an external review of 0.22.68 to 0.22.75
  ([Windows](../../use/install.md#windows)).
- [x] **REL-38 — Name the Windows runtime beside the download picker.**
  4 December 2026, from an external review of 0.22.41 to 0.22.75.
- [x] **DOC-66 — Correct two of DOC-63's diagrams.** 4 December 2026,
  from an external review of 0.22.41 to 0.22.75
  ([concepts](../../use/concepts.md)).
- [x] **DOC-65 — Make the quick start match the download.** 4 December
  2026, from two external reviews of 0.22.41 to 0.22.75
  ([README](../../../README.md#quick-start)).
- [x] **DOC-63 — Draw how filters, routes and crossovers fit together.** 3
  December 2026
  ([configuration files](../../use/configuration.md#a-crossover-example)).
- [x] **DOC-62 — Lead new users with the installers and a short first
  sound.** 3 December 2026 ([install](../../use/install.md)).
- [x] **DIAG-23 — Name the figure an activation in Estimated plays.**
  3 December 2026, PR #502 ([adapter contract](../../develop/plugin-contract.md#settings)).
- [x] **REL-33 — Let a newcomer pick a download from the release page.** 3
  December 2026
  ([releasing](../../develop/releasing.md#publishing-an-unsigned-preview)).
- [x] **DOC-61 — Put the quick start first for new users.** 3 December
  2026 ([README](../../../README.md#quick-start)).
- [x] **DIAG-21 — The glossary's words in the remaining messages.** 3
  December 2026, PR #501
  ([words Convolver uses](../../use/concepts.md#words-convolver-uses)).
- [x] **REL-31 — Read Windows plug-in metadata with the VST3 SDK.**
  3 December 2026: the SDK's reader in a small program each Windows
  installer carries, adopted because it is simpler overall than REL-30's
  NSIS reader and testable on every platform
  ([what a package holds](../../develop/releasing.md#what-a-package-holds)).
- [x] **CI-77 — Fix the flaky LV2 restored-state test.** 3 December 2026
  ([intermittent failures](../../develop/ci.md#intermittent-failures)).
- [x] **DOC-60 — Explain filters, impulse responses, configurations and
  presets up front.** 3 December 2026, PR #499
  ([concepts](../../use/concepts.md#where-each-comes-from)).
- [x] **REL-30 — Stop old versions lingering after an installation.**
  2 December 2026, from jrp's 0.22.68 smoke test, where an older per-user
  VST3 hid the new all-users one in REAPER
  ([installers](../../use/install.md#installers)).
- [x] **DOC-59 — Prepare the host before a preview's smoke test.** 2
  December 2026
  ([smoke test for a preview](../../develop/host-testing.md#smoke-test-for-a-preview)).
- [x] **CI-75 — A quicker decimal text check.** 2 December 2026
  ([native production tests](../../develop/testing.md#native-production-tests)).
- [x] **CI-76 — Give each plug-in test its own log folder, so that no test
  shares the recent filters.** 2 December 2026
  ([evidence from failed CI runs](../../develop/ci.md#evidence-from-failed-ci-runs)).
- [x] **REL-29 — Check that releases ask for no particular processor.**
  1 December 2026, from jrp's compiler-flag review
  ([candidates](../../develop/releasing.md#candidates)).
- [x] **PERF-65 — Compare the Linux and Windows release compiler flags
  with the callback workloads.** 1 December 2026, from jrp's compiler-flag
  review ([compiler flags](../../develop/fft-measurements.md#compiler-flags)).
- [x] **PERF-54 — Estimates for many different filters at once.**
  2 December 2026, PR #490. Measured, then a larger figure cache and a
  limit on searches at once, as jrp chose; scaling the taps as the offline
  engine copies them was left out (it saves an 11 MiB copy only while each
  engine is built)
  ([measurements](../../develop/fft-measurements.md#many-estimates-at-once)).
- [x] **PERF-49 — Test a largest real-time block of 16,384 frames.**
  2 December 2026, PR #489. Measured on the x86-64 runners, then made the
  default ([measurements](../../develop/fft-measurements.md#largest-block-on-the-x86-64-runners)).
- [x] **PERF-64 — Build the window's report only when it changes.** 1
  December 2026, PR #486
  ([plug-in contract](../../develop/plugin-contract.md#format-notes)).
- [x] **CI-74 — Run the 30 s reverb journeys side by side, and refuse NaN
  in their comparison.** 1 December 2026, PR #485
  ([native production tests](../../develop/testing.md#native-production-tests)).
- [x] **CI-73 — Schedule the long tests and the consumer checks better.**
  1 December 2026, PR #485 ([CI](../../develop/ci.md)).
- [x] **PERF-63 — Read a single filter file once in a playing plug-in.** 1
  December 2026, PR #484
  ([native production tests](../../develop/testing.md#native-production-tests)).
- [x] **PERF-33 — An idle window does nothing.** 1 December 2026, PR #483
  ([plug-in contract](../../develop/plugin-contract.md#format-notes)).
- [x] **CI-62 — No candidate builds for evidence and notes changes.**
  1 December 2026, PR #481
  ([CI](../../develop/ci.md#when-pull-requests-build-the-candidates)).
- [x] **CI-63 — One vcpkg cache step.** 1 December 2026, PR #482
  ([CI](../../develop/ci.md)).
- [x] **PERF-45 — Quicker command-line tools.** 1 December 2026, PR #476
  ([command line](../../use/command-line.md)).
- [x] **PERF-41 — Read and write presets with less memory.** 1 December
  2026, PR #478 ([plug-in presets](../../use/presets.md)).
- [x] **ROBUST-12 — Three small defensive checks.** 1 December 2026,
  PR #479 ([maintenance scripts](../../../scripts/maintenance/README.md)).
- [x] **REL-26 — The packages' VERSION.txt names their release channel.**
  1 December 2026, PR #480
  ([what a package holds](../../develop/releasing.md#what-a-package-holds)).
- [x] **PERF-42 — Decode raw samples in blocks.** 1 December 2026, PR #475
  ([filter files](../../use/configuration.md#filter-files)).
- [x] **PERF-44 — Skip the second pass for a layout that cannot match.**
  1 December 2026, PR #474
  ([configuration](../../use/configuration.md)).
- [x] **PERF-32 — Larger first blocks offline.** 1 December 2026, PR #477,
  closed without a change
  ([offline blocks](../../develop/fft-measurements.md#offline-blocks)).
- [x] **PERF-46 — Smaller loading and rendering costs.** 1 December 2026,
  PR #473
  ([paths and configuration lists](../../use/configuration.md#paths-and-configuration-lists)).
- [x] **PERF-61 — Load a long filter with fewer passes over its taps.**
  1 December 2026, PR #471
  ([32-bit Windows](../../develop/load-timing.md#32-bit-windows)).
- [x] **CI-61 — Build the VST3 adapter once for its tests.** 1 December
  2026 ([build targets](../../develop/architecture.md#build-targets)).
- [x] **PERF-62 — Judge load-timing callbacks on Windows.** 1 December
  2026. From PERF-59
  ([load timing](../../develop/load-timing.md)).
- [x] **PERF-39 — Compare long files in blocks.** 1 December 2026, PR #463
  ([comparing two files](../../use/command-line.md#comparing-two-files)).
- [x] **PERF-40 — Read each sound file's header once.** 1 December 2026
  ([implementation map](../../develop/architecture.md)).
- [x] **PERF-60 — Whole blocks through the spread-block path.** 1 December
  2026. From the optimisation audit of 26 November 2026 (finding 7)
  ([processing](../../develop/architecture.md#processing-data-flow)).
- [x] **PLUG-75 — Stop an estimate before it prepares a long filter.**
  30 November 2026.
  The stop flag is read first in `claim_estimate()`, then before each stage
  of preparation; `portable/attenuation.hpp` names the stages and which run
  to their end ([locks and their order](../../develop/architecture.md#locks-and-their-order)).
- [x] **DIAG-20 — Say plainly that a matching difference is within the
  limit.** 30 November 2026, PR #461, from the status audit of 30 November 2026
  ([comparing two files](../../use/command-line.md#comparing-two-files)).
- [x] **DIAG-18 — `--compare` names a short render beside a level or
  polarity difference.** 30 November 2026, PR #461
  ([comparing two files](../../use/command-line.md#comparing-two-files)).
- [x] **PERF-59 — Long filters held a 32-bit host's thread too long on
  Windows CI.** 1 December 2026
  ([32-bit Windows](../../develop/load-timing.md#32-bit-windows)).
- [x] **PERF-53 — Save and restore state with one copy of the filter.**
  30 November 2026, PR #462
  ([host state](../../develop/plugin-state-format.md#host-state)).
- [x] **CI-72 — A quicker FFT planning test.** 30 November 2026.
  From the optimisation audit of 26 November 2026, which found it taking 46
  of 67 s of a Release CTest run
  ([native production tests](../../develop/testing.md#native-production-tests)).
- [x] **DOC-58 — Superseded records cleared after the signed previews.**
  30 November 2026, PR #457, from jrp's request to clear superseded material
  ([status: checks left](../../project/status.md#checks-left-before-publication)).
- [x] **DOC-47 — Archive the November macOS test results.** 29 November 2026,
  PR #437. The [archive index](../test-results/README.md) lists each run.
- [x] **REL-28 — Publish a 32-bit Windows package.** 30 November 2026,
  PR #454 ([32-bit Windows hosts](../../use/install.md#32-bit-windows-hosts),
  [32-bit Windows build](../../develop/build.md#32-bit-windows),
  [FFT on 32-bit x86](../../develop/fft-backends.md#32-bit-x86)).
- [x] **DOC-57 — Describe other programs neutrally and drop links to
  competing plug-ins.** 30 November 2026, PR #453, at john's request after
  DOC-37 ([writing rules](../../develop/documentation.md#writing-rules)).
- [x] **PERF-58 — Flush subnormal numbers on 32-bit x86.** 30 November 2026,
  PR #443.
  `portable/denormals.hpp` sets MXCSR's FTZ and DAZ bits on 32-bit x86 with
  SSE2 float arithmetic, as on x86-64; a 32-bit Linux build passed all 18 native tests,
  worst error 3.46e-7 of peak
  ([subnormal numbers](../../develop/architecture.md#subnormal-numbers)).
- [x] **CI-71 — Build and test a 32-bit Windows VST3 in CI.** 30 November
  2026, PR #443. A second Windows entry in the VST3 workflow's matrix
  ([VST3 tests](../../develop/plugin-testing.md#vst3-tests),
  [Windows build](../../develop/build.md#windows)).
- [x] **DOC-56 — One home for each rule in AGENTS.md and CONTRIBUTING.md.**
  30 November 2026, PR #452, from john's documentation review of 0.22.16
  ([CONTRIBUTING](../../../CONTRIBUTING.md)).
- [x] **DOC-55 — Old benchmarks and host-test forensics archived.**
  30 November 2026, PR #451, from john's documentation review of 0.22.16
  ([archived reviews](../reviews/README.md)).
- [x] **DOC-54 — The plug-in adapter contract split by topic.** 30 November
  2026, PR #450, phase 2 step 5 of the documentation review of 0.22.16
  ([plug-in diagnostics](../../develop/plugin-diagnostics.md)).
- [x] **DOC-53 — The testing guide split by reader.** 30 November 2026,
  PR #449, phase 2 step 5 of the documentation review of 0.22.16
  ([plug-in tests](../../develop/plugin-testing.md), [CI](../../develop/ci.md)).
- [x] **DOC-52 — A threading and build-target map for contributors.**
  30 November 2026, PR #448, phase 2 step 4 of the documentation review of 0.22.16
  ([threads and locks](../../develop/architecture.md#threads-and-locks)).
- [x] **DOC-51 — The plug-in guide split for reading.** 30 November 2026,
  PR #447, phase 2 step 3 of the documentation review of 0.22.16
  ([Convolver's window](../../use/plugin-window.md)).
- [x] **DOC-42 — One wet instance on an aux bus for a shared room.**
  30 November 2026, PR #447, with the plug-in guide's reorganisation in phase 2 of
  the documentation review of 0.22.16
  ([settings](../../use/plugins.md#settings)).
- [x] **DOC-50 — The limits page lists every known hard limit.** 30 November
  2026, PR #446, phase 2 step 2 of the documentation review of 0.22.16
  ([limits](../../use/limits.md)).
- [x] **DOC-49 — Small fixes from the documentation review.** 30 November
  2026, PR #445, phase 2 step 1 of the documentation review of 0.22.16
  ([install](../../use/install.md#what-a-preview-package-contains)).
- [x] **DOC-48 — Every open item in TODO's priority tables.** 30 November
  2026, from the status audit of 0.22.33
  ([automated checks](../../develop/workflow.md#automated-checks)).
- [x] **FFT-8 — Share the planning checks for Accelerate, Ooura and PFFFT.**
  29 November 2026. The three backends use one implementation for their
  estimate-only planning options and wisdom diagnostics.
- [x] **PLUG-79 — One Latency phrase at 0 frames.** The AU and VST3 windows
  use the same zero-delay wording. Nonzero choices still show the duration
  at the host rate. PR #438.
- [x] **PLUG-78 — Show the retained filter’s playback status.** PR #438.
- [x] **DIAG-19 — Give the first remedy at Choose Filter.** PR #438.
- [x] **REL-27 — Choose a Mac installation destination and see existing
  versions before updating.** 29 November 2026, PR #439
  ([installers](../../use/install.md#installers)).
- [x] **PERF-57 — Free the CLI's filter samples before rendering.** 29
  November 2026, from jrp's own draft: `portable/main.cpp` clears the
  loaded `Configuration` once the `Engine` and the speaker mask are taken
  from it; nothing after that point reads it.
- [x] **PERF-56 — Plug-in scratch of a fixed size.** 29 November 2026, from
  the resource audit of 29 November 2026 (part of PERF-7's notes) and jrp's
  own draft: `HostProcessor` processes a long callback in 1,024-frame chunks
  instead of sizing its scratch to the host's largest block, and no longer
  copies a filter to widen it to a wider host bus.
- [x] **PERF-52 — Trim trailing exact-zero partitions in `Engine`.**
  29 November 2026, from the memory-usage audit.
- [x] **DOC-46 — Record which users the identity leads with.** 29 November
  2026, PR #435, from jrp's answer to the edges plan's decision 8
  ([edges plan](../../project/plans/2026-11-06-edges-over-other-convolvers.md#decisions-for-jrp)).
- [x] **DOC-37 — Compare recurring reverb complaints with current behavior.**
  29 November 2026, in the [comparison plan](../../project/plans/2026-11-06-edges-over-other-convolvers.md#limitations-users-cite).
- [x] **FFT-9 — Resolve the newest stable PFFFT in fresh builds.** Build
  pristine upstream C, report the resolved release, and retain offline
  candidate builds, notices and allocation-failure coverage. See the
  [build guide](../../develop/build.md#fft-backend).
- [x] **PERF-48 — Size gain-analysis storage to the contributing paths.**
  29 November 2026, from the review of 0.22.17
  ([load timing](../../develop/load-timing.md)).
- [x] **DOC-45 — Record the identity the edges build.** 29 November 2026,
  PR #430, from jrp's request to document the traits of an outside analysis
  ([edges plan](../../project/plans/2026-11-06-edges-over-other-convolvers.md#the-identity-these-edges-build)).
- [x] **DIAG-15 — A usable Manual Gain in the clipping advice.** 29 November
  2026, from the review of 0.22.17 ([plug-in window](../../use/plugins.md#convolvers-window)).
- [x] **PERF-51 — Share transient FFT scratch across stages and merge `frequency`/`sum`.**
  29 November 2026, from the memory-usage audit; removes duplicate per-stage
  FFT buffers across all four FFT backends.
- [x] **PERF-43 — Share FFT tables between engines.**
  29 November 2026; caches Accelerate, PFFFT and Ooura read-only setups up to
  2^20 across engines, cutting macOS Accelerate 65k prep time 2.4× and
  removing ~1.8 MiB/instance of duplicate vDSP setup tables.
- [x] **FFT-6 — Compare PFFFT with Accelerate on Apple silicon.** 29
  November 2026: one paired run on jrp's M5 Max; PFFFT 10 to 28% cheaper in
  real time, Accelerate kept as the Mac default; PR #418
  ([measurements](../../develop/fft-measurements.md#pffft-accelerate-and-ooura-on-apple-silicon)).
- [x] **CI-70 — Small fixes to three scripts from the scripts audit.**
  29 November 2026, PR #427, from jrp's check of a scripts audit
  ([scripts](../../../scripts/README.md)).
- [x] **CI-69 — Carry a guide's result only from the commits it was
  tested on.** 29 November 2026, PR #425, from jrp's check of a scripts audit
  ([CI triggers](../../develop/ci.md#ci-triggers)).
- [x] **DOC-44 — Record the resource-usage audit as TODO items.** 29
  November 2026, from an external audit of memory, callback peaks, saving,
  estimates and the window's timer, each claim checked against `main`.
- [x] **DOC-43 — Check the example and script READMEs' links.**
  29 November 2026, PR #426, from jrp's check of a scripts audit
  ([plug-in candidate checks](../../develop/testing.md#plug-in-candidate-checks)).
- [x] **DIAG-16 — Report silence after a failed start and a refused replacement.**
  29 November 2026 ([plug-ins](../../use/plugins.md#status-and-the-convolver-log)).
- [x] **ROBUST-13 — Retire a worktree only with its HEAD saved.**
  29 November 2026, PR #422, from jrp's check of a scripts audit
  ([the local workspace](../../../scripts/maintenance/README.md#the-local-workspace)).
- [x] **HOST-18 — The host doctor's "loaded" means the bundle executable.**
  29 November 2026, PR #423, from jrp's check of a scripts audit
  ([installed plug-ins before a host test](../../../scripts/maintenance/README.md#installed-plug-ins-before-a-host-test)).
- [x] **DIAG-17 — The window's bypass tooltips follow Status.** 29 November
  2026, found beside the failed-start bypass message fix.
- [x] **DOC-41 — Record the review of 0.22.17 as TODO items.** 29 November
  2026, PR #419, from jrp's review before the first signed preview.
- [x] **REL-25 — Check and set the signing secrets from the Mac.** 29
  November 2026, PR #406
  ([the macOS signing secrets](../../../scripts/maintenance/README.md#the-macos-signing-secrets)).
- [x] **DOC-39 — A plainer front door for new users.** 29 November 2026,
  PR #417, from john's documentation review of 0.22.16 ([README](../../../README.md)).
- [x] **DOC-38 — Wrong statements in the contributor build guide.**
  29 November 2026, PR #414, from john's documentation review of 0.22.16
  ([build from source](../../develop/build.md#which-libraries-each-build-uses)).
- [x] **DOC-40 — Wrong and stale statements in the user guides.**
  29 November 2026, PR #413, from john's documentation review of 0.22.16
  ([plug-ins](../../use/plugins.md#settings)).
- [x] **FFT-7 — PFFFT as a Mac build option.** 28 November 2026, at jrp's
  request: Mac plug-ins can be built with PFFFT beside Accelerate, with the
  Audio Unit's notices and CI coverage; Accelerate stays the default
  ([PFFFT](../../develop/fft-backends.md#pffft-on-linux-and-windows)).
- [x] **CI-68 — Workflow comments in step with what they run after FFT-2.**
  28 November 2026, from jrp's request to align the workflows' tags and
  comments.
- [x] **PLUG-74 — Find Estimated's estimate off the host's thread.**
  28 November 2026, PR #395, from the investigation of user-visible
  performance wins ([contract](../../develop/plugin-contract.md#settings)).
- [x] **REL-24 — Require the newest manual tag CI runs to pass before drafting
  a release.** 28 November 2026, PR #399
  ([releasing](../../develop/releasing.md#publishing-an-unsigned-preview)).
- [x] **PERF-47 — Keep the gain figures of the last eight filters loaded in a host session.**
  28 November 2026, PR #394, from the investigation of user-visible
  performance wins ([load timing](../../develop/load-timing.md#a-hosts-playback-start)).
- [x] **FFT-2 — PFFFT as the Linux and Windows plug-ins' FFT.** 28 November
  2026, after measurements on Linux x86-64: 19–38% less CPU per instance
  than Ooura, with the same oracle accuracy; Ooura, FFTW and Accelerate stay
  selectable, and FFT-6 compares PFFFT with Accelerate on the Mac
  ([PFFFT](../../develop/fft-backends.md#pffft-on-linux-and-windows)).
- [x] **CI-67 — One host setup for both windows' Mix-note tests.**
  28 November 2026, PR #389, from jrp's review of the test suite
  ([plug-in format tests](../../develop/plugin-testing.md#plug-in-format-tests)).
- [x] **GAIN-5 — The silent-filter test checks the new gain labels.**
  28 November 2026, from the external audit of 0.22.7.
- [x] **CI-66 — One 24-bit RIFF layout builder for both readers' tests.**
  28 November 2026, PR #387, from jrp's review of the test suite
  ([native tests](../../develop/testing.md#native-production-tests)).
- [x] **REL-23 — The production gate checks evidence links and the release
  channel.** 28 November 2026, from the external release audit of 0.22.7
  ([production gates](../../develop/releasing.md#production-gates)).
- [x] **PERF-31 — The noise estimate's kernel sums without a copy.**
  28 November 2026, from the pre-1.0 review of 0.19.21, PR #391; the
  figures are bit-identical except as decided below, and Audacity's time
  from Play to first sound, which the release audit of 0.22.0 asked for,
  needs jrp's Mac and was not measured
  ([load timing](../../develop/load-timing.md#a-hosts-playback-start)).
- [x] **CI-65 — The package consumer cases say what they prove.**
  28 November 2026, PR #385, from jrp's review of the test suite
  ([package tests](../../develop/library.md#what-verifies-the-package)).
- [x] **PERF-30 — Decode saved state in bulk.** 28 November 2026, from the
  pre-1.0 review of 0.19.21, PR #390: decoding and comparison timed before
  and after, not a whole restore, whose spread between runs is larger than
  the gain; Audacity's time from Play to first sound, which the release
  audit of 0.22.0 asked for, needs jrp's Mac and was not measured
  ([load timing](../../develop/load-timing.md#a-hosts-playback-start)).
- [x] **IO-24 — The output's extension picks its file type.** 28 November
  2026, PR #392, as jrp decided
  ([output formats](../../use/command-line.md#output-formats)).
- [x] **GAIN-4 — Report the gain estimate as a gain.** 28 November 2026,
  PR #392, as jrp decided
  ([gain](../../use/command-line.md#gain-and-attenuation)).
- [x] **PERF-38 — Stream a piped filter to its temporary file.**
  28 November 2026, from the release audit of 0.22.0.
- [x] **PERF-37 — Refuse an existing preset path before reading the
  filter.** 28 November 2026, from the release audit of 0.22.0.
- [x] **PERF-36 — Write a `.vstpreset` without a second copy of the
  filter.** 28 November 2026, from the release audit of 0.22.0.
- [x] **IO-23 — Name presets and read redirected files as the help
  says.** 28 November 2026, from the release audit of 0.22.0.
- [x] **CI-64 — The release tests find themselves.** 28 November 2026, PR #384, from
  jrp's review of the test suite
  ([candidate checks](../../develop/testing.md#plug-in-candidate-checks)).
- [x] **DOC-33 — The preset guide's mono filters and the comparison
  limit.** 28 November 2026, from the release audit of 0.22.0.
- [x] **VST3-34 — A parameter value that is not a number.** 28 November
  2026, PR #383, from Claude's audit of 0.22.0
  ([plug-in contract](../../develop/plugin-contract.md#settings)).
- [x] **DIAG-14 — Messages and option checks from the audit of 0.22.0.**
  28 November 2026, PR #383, from Claude's audit of 0.22.0
  ([output formats](../../use/command-line.md#output-formats)).
- [x] **HOST-16 — Check only Convolver's own bundles for stale loaded
  copies.** 28 November 2026, from the second release audit of 0.22.0,
  PR #380 ([host doctor](../../../scripts/maintenance/README.md#installed-plug-ins-before-a-host-test)).
- [x] **AU-21 — Tell a chosen file's Audio Unit notices on the main
  thread.** 28 November 2026, from the second release audit of 0.22.0,
  PR #380 ([plug-in diagnostics](../../develop/plugin-diagnostics.md#status-and-log)).
- [x] **REL-22 — The macOS uninstaller removes itself and its folder.**
  28 November 2026, from the second audit of 0.22.0
  ([install](../../use/install.md)).
- [x] **REL-21 — No preview wording in a full release's generated text.**
  28 November 2026, from the second audit of 0.22.0
  ([releasing](../../develop/releasing.md#production-gates)).
- [x] **REL-20 — The gate and the release notes accept the same host
  evidence.** 28 November 2026, from the release audit of 0.22.0
  ([production gates](../../develop/releasing.md#production-gates)).
- [x] **IO-22 — A moved-from `Quantizer` stays safe to use.** 28 November
  2026, from the second audit of 0.22.0
  ([package guide](../../develop/library.md#writing-files)).
- [x] **IO-21 — `worst_case_peak()` and `on_each_channel()` validate their
  input.** 28 November 2026, from the second audit of 0.22.0
  ([package guide](../../develop/library.md#writing-files)).
- [x] **IO-20 — Export only `Convolver::core` and `Convolver::io`.**
  28 November 2026, from the second audit of 0.22.0, PR #377
  ([package guide](../../develop/library.md)).
- [x] **IO-19 — A core-only installation over a full one refuses `io`.**
  28 November 2026, from the release audit of 0.22.0, PR #377
  ([package guide](../../develop/library.md#what-verifies-the-package)).
- [x] **IO-18 — Remove superseded I/O names and the preset alias before
  1.0.** 27 November 2026, jrp's decision on the pre-1.0 review of 0.19.21,
  PR #373 ([package guide](../../develop/library.md#writing-files)).
- [x] **PLUG-73 — Window logic shared by macOS and Windows.** 28 November
  2026, from the pre-1.0 review of 0.19.21, at jrp's request, PR #374
  ([architecture](../../develop/architecture.md#the-shared-macos-window)).
- [x] **HOST-14 — Check the installed plug-ins before a host test.**
  27 November 2026, PR #367, at jrp's request; not yet run on a Mac
  ([host doctor](../../../scripts/maintenance/README.md#installed-plug-ins-before-a-host-test)).
- [x] **CI-60 — Retired build logs and results do not expire unasked.**
  28 November 2026, from jrp's review of the merged CI-57 scripts, PR #375
  ([maintenance scripts](../../../scripts/maintenance/README.md)).
- [x] **REL-18 — Release scripts that could pass on bad input.** 28 November
  2026, PR #369 ([plug-in candidate checks](../../develop/testing.md#plug-in-candidate-checks)).
- [x] **PLUG-69 — Warn about a silent filter in the plug-ins.** 28 November
  2026, PR #368, at jrp's request
  ([plug-ins](../../use/plugins.md#channels)).
- [x] **REL-19 — The installed C++ library is the core and I/O.**
  27 November 2026, jrp's decision on the pre-1.0 review of 0.19.21,
  PR #366 ([package guide](../../develop/library.md)).
- [x] **CI-58 — Catch large binary files before they enter Git.** 27 November
  2026, PR #364, at jrp's request
  ([large files](../../develop/workflow.md#large-files)).
- [x] **CI-57 — Maintenance scripts remove only finished work and check
  backups before they expire.** 28 November 2026, PR #363, at jrp's request,
  from his review of CI-56 ([maintenance scripts](../../../scripts/maintenance/README.md)).
- [x] **DOC-32 — Rules for spending full CI runs.** 28 November 2026, PR #370,
  at jrp's request ([full CI runs](../../develop/workflow.md#full-ci-runs)).
- [x] **PLUG-70 — Keep 4 KiB of saved state for metadata before 1.0.**
  27 November 2026, PR #371, jrp's decision on the pre-1.0 review of 0.19.21
  ([size limit](../../use/plugins.md#when-a-filter-does-not-fit)).
- [x] **VST3-32 — Controller pairing off the UI thread, reconnection and a
  retried Latency.** 27 November 2026, from the pre-1.0 review of 0.19.21,
  PR #358 ([plug-in diagnostics](../../develop/plugin-diagnostics.md#status-and-log)).
- [x] **DOC-30 — Plug-in identities page: release status and state
  versions.** 27 November 2026, from the pre-1.0 review of 0.19.21, PR #362
  ([plug-in identities](../../develop/plugin-identities.md)).
- [x] **PLUG-68 — A click on a Windows trackbar drops unfinished typing.**
  27 November 2026, from the pre-1.0 review of 0.19.21, PR #361
  ([Convolver's window](../../use/plugins.md#convolvers-window)).
- [x] **AU-20 — Show a bypass switched while the Audio Unit is busy when
  the Status value does not change.** 27 November 2026, from the pre-1.0
  review of 0.19.21, PR #359
  ([calls that do not wait for the lock](../../develop/plugin-contract.md#calls-that-do-not-wait-for-the-control-lock)).
- [x] **REL-17 — The production gate needs a host test for each plug-in
  format.** 27 November 2026, from the pre-1.0 review of 0.19.21, PR #356
  ([releasing](../../develop/releasing.md#production-gates)).
- [x] **ROBUST-9 — An activation failure is recorded when memory runs out.**
  27 November 2026, from the pre-1.0 review of 0.19.21, PR #354
  ([adapter contract](../../develop/plugin-contract.md#states-and-transitions)).
- [x] **PERF-22 — VST3 restore cost at Audacity's playback start.**
  27 November 2026, PR #360: jrp timed Play in Audacity 4.0.2 with 0.19.21
  (a 1 s filter 6 ms, 30 s 122 ms and 120 s 403 ms later than no effect;
  [raw data](../../benchmarks/2026-11-27-perf22-audacity.csv)). The cloud
  split the plug-in's part; with no simple, safe fix, the delay is
  documented, and a quicker start is the lower-priority PERF-29
  ([load timing](../../develop/load-timing.md#a-hosts-playback-start)).
- [x] **DOC-31 — Document where scripts go, and audit them.** 27 November
  2026, PR #365, at jrp's request
  ([where a script goes](../../develop/architecture.md#where-a-script-goes)).
- [x] **ROBUST-10 — Torture-test impulse responses.** 27 November 2026,
  PR #357, at jrp's request
  ([native tests](../../develop/testing.md#native-production-tests)).
- [x] **ROBUST-11 — A filter that plays as silence.** 27 November 2026,
  PR #357, found by ROBUST-10
  ([gain and attenuation](../../use/command-line.md#gain-and-attenuation)).
- [x] **DOC-29 — Point users to free impulse responses.** 27 November
  2026, PR #353, asked by jrp; links and licences checked that day
  ([free impulse responses](../../use/free-impulse-responses.md)).
- [x] **CI-56 — Maintenance scripts in the repository.** 27 November 2026,
  PR #352, at jrp's request ([maintenance scripts](../../../scripts/maintenance/README.md)).
