<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Finished TODO items, 12 to 21 December 2026

Archived on 21 December 2026 (DOC-103), when the repository was tidied for
newcomers. These 134 entries come from the [TODO list](../../../TODO.md#done)
at `82fbd793` (1.4.53) unchanged, newest first, and each is in the
[changelog](../../../CHANGELOG.md). Relative links are adjusted for this
folder. Earlier entries are in the [archive index](README.md).

- [x] **TEST-4 — Run one named case of the big test programs.** 21
  December 2026, PR #759: `native.host`, `vst3.adapter`, `au.adapter`,
  `lv2.adapter` and `native.cli` take case names; every case of the four
  that build on Linux passed when run alone
  ([test cases](../../../tests/native/cases.hpp)).
- [x] **PLUG-105 — Shared editor behaviour after Option E.** 21 December
  2026, PR #758, before the Windows window's first check in a host, at
  jrp's request ([architecture](../../develop/architecture.md#the-shared-macos-window)).
- [x] **EDGE-27 — Decide when a decay curve supports a decay time.** 21
  December 2026, PR #752 ([decay times](../../use/command-line-checks.md#decay-times)).
- [x] **API-4 — Named options for loading a configuration.** 21 December
  2026, PR #757: `detail::LoadOptions` replaces the positional pointers
  and flags of `detail::load_configuration()` and `filter_file_state()` at
  the 14 calls that passed them; the other calls the item
  counted use the public overloads, which take a selection and at most two
  outputs, and are left as they are
  ([sound files](../../../portable/sound_files.hpp)).
- [x] **ROBUST-25 — Stop the stream player cleanly on an early Ctrl-C.**
  21 December 2026, PR #755: the address is printed after the control
  server starts, so an interrupt once it appears always shuts the server
  down first
  ([stream player](../../../scripts/stream_player.py)).
- [x] **ROBUST-24 — Start a new filter at its own gain in Manual mode.**
  21 December 2026, PR #755: a filter adopted during Manual's gain ramp
  no longer fades in with the outgoing filter's Clip-safe figure; found by
  the overnight soak ([host processor](../../../portable/host_processor.cpp)).
- [x] **CI-122 — Match the Audio Unit PFFFT selection to the tests it
  builds.** 20 December 2026, PR #749
  ([scope](../../develop/ci.md#portable-code-on-a-ready-pull-request)).
- [x] **PERF-85 — Steady-state mixing without per-chunk fills.** 21
  December 2026, PR #753: when nothing ramps, `HostProcessor` mixes with
  the first frame's wet and dry shares as constants instead of copying
  them, and the outgoing filter's unread share, through the chunk; 4.2–8.4%
  less time per frame with short filters, the output the same bit for bit
  ([host processor](../../../portable/host_processor.cpp)).
- [x] **CI-123 — Turn off a failing source outside Ubuntu instead of
  dropping Ubuntu mirrors.** 20 December 2026, PR #751
  ([CI](../../develop/ci.md#action-versions-and-dependency-caches)).
- [x] **TEST-5 — Shorter VST3 adapter tests.** From jrp's question of 20
  December 2026 on shrinking the codebase. 20 December 2026, PR #748
  ([codebase size](../reviews/2026-12-20-codebase-size.md)).
- [x] **PERF-84 — Validate a filter once when loading.** 20 December
  2026, PR #750: each filter of a restored list is validated once, when
  decoded (preparing the entry that plays still reads its taps); the
  restore benchmark shows 133 ms before and 103 ms after
  ([state codec](../../../portable/state.cpp)).
- [x] **CI-121 — Check open pull requests for duplicate TODO IDs.**
  20 December 2026, PR #747
  ([checks](../../develop/workflow.md#automated-checks)).
- [x] **CI-115 — Run the Audio Unit PFFFT tests on relevant pull requests.**
  20 December 2026, PR #744
  ([scope](../../develop/ci.md#portable-code-on-a-ready-pull-request)).
- [x] **DIAG-47 — VST3 refusal details.** 20 December 2026, PR #746: a
  test showed a refused call explained with an older refusal's figures;
  every refused call is now recorded under a sequence count
  ([VST3 processor](../../../plugins/vst3/processor.cpp)).
- [x] **CI-120 — Cast the AU editor tests' views without silencing
  -Wold-style-cast.** 20 December 2026, PR #745
  ([compilers](../../develop/build.md#compilers-and-ci-machines)).
- [x] **CI-119 — Tidy the Python warning suppressions.** 20 December 2026,
  PR #745 ([supporting libraries](../../develop/build.md#supporting-libraries)).
- [x] **CI-118 — Build the CLI's file type names without GCC 12.3's
  -Wrestrict pragma.** 20 December 2026, PR #745
  ([compilers](../../develop/build.md#compilers-and-ci-machines)).
- [x] **CI-117 — Give the decimal text test's printf reference literal
  formats.** 20 December 2026, PR #745
  ([compilers](../../develop/build.md#compilers-and-ci-machines)).
- [x] **CI-116 — Write --compare's numbers without a non-literal
  format.** 20 December 2026, PR #745
  ([compilers](../../develop/build.md#compilers-and-ci-machines)).
- [x] **DOC-101 — Explain how to use the PipeWire output after creating
  it.** 20 December 2026 ([PipeWire](../../use/pipewire.md#start-the-device)).
- [x] **DOC-102 — Collect host compatibility results and harness limits.**
  20 December 2026, PR #739 ([host compatibility](../../project/host-compatibility.md)).
- [x] **DIAG-46 — LV2 fault-report ordering.** 20 December 2026, PR #741:
  the total is recorded before the report is scheduled, and a test checks
  each fault is reported once on the same and a replacement processor
  ([LV2 adapter](../../../plugins/lv2/plugin.cpp)).
- [x] **AU-23 — Audio Unit control-lock and format races.** 20 December
  2026, PR #736 ([threads of each adapter](../../develop/architecture.md#threads-of-each-adapter)).
- [x] **PLUG-107 — Name the button that clears the meters plainly.** 20
  December 2026, PR #733 ([Convolver's window](../../use/plugin-window.md#what-the-window-shows)).
- [x] **VST3-42 — Status reaches hosts that keep their own copy.** 20
  December 2026, PR #729 ([plug-in diagnostics](../../develop/plugin-diagnostics.md)).
- [x] **REL-53 — Name the encoding of every text file the Python reads or
  writes.** 19 December 2026, PR #723
  ([automated checks](../../develop/workflow.md#automated-checks)).
- [x] **REL-52 — Write the release build information as valid JSON
  whatever the flags hold.** 19 December 2026, PR #723
  ([candidates](../../develop/releasing.md#candidates)).
- [x] **REL-51 — Make the installers from the source archive's own
  files.** 19 December 2026, PR #723
  ([candidates](../../develop/releasing.md#candidates)).
- [x] **HOST-24 — VST3 host setup and activation.**
  19 December 2026, PR #724 ([adapter contract](../../develop/plugin-contract.md#vst3-setup-and-transport-host-24)).
- [x] **DIAG-45 — Improve the contrast of “Could not load” on macOS.**
  19 December 2026, PR #720 ([plug-in window](../../use/plugin-window.md#what-the-window-shows)).
- [x] **HOST-8 — Stop accepting Ardour's abort after session creation.**
  19 December 2026, PR #719 ([Ardour tests](../../develop/plugin-testing.md#ardour-headless)).
- [x] **PLUG-101 — Validate the Option E window's design.** 19 December
  2026, PR #663 ([filter banks plan](../../project/plans/2026-12-12-filter-banks-outputs-and-display.md#phased-delivery)).
- [x] **REL-50 — Reuse the candidate run's clean machines in the draft
  release.** 19 December 2026, PR #718
  ([publishing](../../develop/releasing.md#publishing-an-unsigned-preview)).
- [x] **DOC-99 — Simplify the first-use guides and plug-in messages and
  demonstrate command-line pipelines and benchmarks.** 19 December 2026,
  PR #715 ([README](../../../README.md)).
- [x] **PLUG-103 — Keep `HostFilter`'s state once.** 19 December 2026,
  PR #716 ([states and transitions](../../develop/plugin-contract.md#states-and-transitions)).
- [x] **DOC-100 — Split the plug-in state-event table by responsibility.**
  19 December 2026, PR #716 ([states and transitions](../../develop/plugin-contract.md#states-and-transitions)).
- [x] **REL-48 — Make the release checks say what they checked.** 19 December 2026, PR #712
  ([publishing](../../develop/releasing.md#publishing-an-unsigned-preview)).
- [x] **REL-47 — Draft the release evidence from what CI and the smoke test
  recorded.** 19 December 2026, PR #712
  ([releasing](../../develop/releasing.md#drafting-the-release-evidence)).
- [x] **DIAG-44 — Tell a refused file apart from the filter that keeps
  playing.** 19 December 2026, PR #709 ([plug-in window](../../use/plugin-window.md#what-the-window-shows)).
- [x] **CI-101 — Build the candidates after a merge only when the pull
  request rules would.** 19 December 2026
  ([when pull requests build the candidates](../../develop/ci.md#when-pull-requests-build-the-candidates)).
- [x] **ROBUST-23 — Find why one audio file took over 2 s to open.** 18
  December 2026, PR #705: the time was spent in the fuzz harness's `open()`
  of its scratch file, before libsndfile read anything, most likely a disk
  stall; the input itself reads in under a millisecond
  ([overnight fuzzing](../../develop/testing.md#overnight-fuzzing)).
- [x] **REL-46 — Ship the Try an Example filters once per download.**
  15 December 2026 ([where to find them](../../use/first-sound-in-a-host.md#where-the-examples-are)).
- [x] **DOC-98 — Document Bypass and Mix in 32-bit VSTHost.**
  18 December 2026, PR #704
  ([waveforms and traces](../test-results/2026-12-18-vsthost-parameters/README.md)).
- [x] **EDGE-23 — Show whether the computer keeps up.** 17 December 2026
  ([the plug-in window](../../use/plugin-window.md#what-the-window-shows)).
- [x] **PERF-72 — One preparation for a restore that changes Latency.**
  17 December 2026 ([Latency and tail](../../use/plugin-settings.md#latency-and-tail)).
- [x] **PERF-83 — Try plain arithmetic in the AVX2 kernels.** 17 December
  2026, on jrp's request to try TODO's kernel rounding guidance
  ([measurements](../../develop/fft-measurements.md#plain-arithmetic-in-the-avx2-kernels)).
- [x] **PERF-82 — The direct sum's full-chunk path for every kernel set.**
  17 December 2026, PR #701, on jrp's request to try NEON after PERF-81
  ([measurement](../../develop/fft-measurements.md#every-kernel-set)).
- [x] **PERF-81 — Sum full 64-frame chunks of the direct sum in
  registers.** 17 December 2026, PR #698, split from PR #686 on jrp's
  request
  ([measurement](../../develop/fft-measurements.md#the-direct-sum-of-full-chunks)).
- [x] **FFT-11 — Investigate Windows ARM64 MSVC output mismatches.**
  16 December 2026, PR #691
  ([results and reproduction](../../develop/fft-backends.md#windows-arm64-and-msvc-1952)).
- [x] **DIAG-43 — Trace VST3 Bypass, Mix and Gain from editor to audio in Copy
  Diagnostics.** 16 December 2026, PR #694
  ([VST3 tests](../../develop/plugin-testing.md#vst3-tests)).
- [x] **PERF-79 — Compare the engine with Zita.** 15 December 2026
  ([method and results](../../develop/fft-measurements.md#comparison-with-zita-convolver)).
- [x] **FFT-10 — Keep PFFFT's own bin order for the engine's products.**
  15 December 2026, split from PR #686
  ([PFFFT adapter](../../develop/fft-backends.md#pffft-on-linux-and-windows),
  [measurement](../../develop/fft-measurements.md#pffft-bin-order)).
- [x] **API-3 — Use the C++20 library where it reads better.** 16 December
  2026, PR #692, from jrp's question whether Convolver makes full use of
  newer standard library features
  ([dependency choices](../../develop/architecture.md#dependency-choices)).
- [x] **CI-111 — Build with the newest GCC release and the next Clang
  overnight.** 16 December 2026, PR #688
  ([compilers](../../develop/build.md#compilers-and-ci-machines)).
- [x] **CI-110 — Run the night's packages on the release's clean
  machines.** 16 December 2026, PR #688
  ([overnight full CI](../../develop/ci.md#overnight-full-ci)).
- [x] **CI-109 — Fuzz for longer overnight and keep the corpus between
  nights.** 16 December 2026, PR #688
  ([overnight fuzzing](../../develop/testing.md#overnight-fuzzing)).
- [x] **CI-108 — Run the stress and soak tests overnight, under ASan and
  ThreadSanitizer, with a new seed each night.** 16 December 2026, PR #688
  ([overnight soaks](../../develop/testing.md#overnight-soaks)).
- [x] **LV2-16 — Port groups and wider LV2 layouts.** 15 December 2026:
  port groups on every fixed layout, and 4→4, 9→9, 12→12, 16→16 and
  Ambisonic 4→4, 9→9 and 16→16
  ([plug-in identities](../../develop/plugin-identities.md#channel-layouts)).
- [x] **DOC-97 — Mention ZestBay in the user guides.** 15 December 2026,
  PR #678 ([ZestBay](../../use/plugin-hosts.md#zestbay)).
- [x] **HOST-23 — Play every LV2 layout in headless Jalv, and the LV2 and
  VST3 plug-ins in headless Carla, in the overnight CI.** 15 December 2026,
  PR #677 ([Jalv, headless](../../develop/plugin-testing.md#jalv-headless),
  [Carla, headless](../../develop/plugin-testing.md#carla-headless)).
- [x] **CI-107 — Maximise compiler warnings and fix them.** 15 December
  2026, PR #679 ([build](../../develop/build.md#compilers-and-ci-machines)).
- [x] **TEST-2 — A faster sanitizer test run.** From jrp's request of 13
  December 2026 for a codebase review that removes redundancy and
  verbosity and sets speed targets. 13 December 2026.
- [x] **PERF-76 — Faster command-line renders.** From jrp's codebase
  review of 13 December 2026. 13 December 2026
  ([measurements](../../develop/fft-measurements.md#command-line-renders)).
- [x] **API-2 — One scratch and accessor path for the FFT backends.** From jrp's codebase review of
  13 December 2026: the backends' four copies of the scratch check became
  one, with output, saved state and messages unchanged. 13 December 2026.
- [x] **TEST-3 — Reuse adapter test setup.** 14 December 2026, PR #670
  ([plug-in format tests](../../develop/plugin-testing.md#plug-in-format-tests)).
- [x] **PERF-77 — Simplify inspection and comparison reports.** 14 December
  2026, PR #669 ([inspecting and comparing files](../../use/command-line-checks.md)).
- [x] **DOC-96 — Bring the convolver comparisons up to date.**
  14 December 2026, PR #672
  ([plan](../../project/plans/2026-11-06-edges-over-other-convolvers.md#the-products-compared)).
- [x] **PERF-78 — Find shared filters by binary search.** 14 December 2026,
  PR #671 ([engine preparation](../../develop/architecture.md#processing-data-flow)).
- [x] **CI-106 — No eval in workspace.sh.** From a Skylos scan of 13
  December 2026, whose other findings were false positives. 13 December
  2026, PR #667 ([maintenance scripts](../../../scripts/maintenance/README.md#the-local-workspace)).
- [x] **CI-105 — Recognise squash merges in update-main.** 13 December
  2026, PR #666 ([maintenance scripts](../../../scripts/maintenance/README.md#the-local-workspace)).
- [x] **DIAG-42 — Say "gain", not "figure", in the Status text.** Found
  by an outside review of 13 December 2026. 13 December 2026, PR #662
  ([status and the Convolver log](../../use/plugin-status.md)).
- [x] **DIAG-41 — Leave out a refusal's reason once the host's settings
  have changed.** Found by an outside review of 13 December 2026, deferred
  from DIAG-39. 13 December 2026, PR #662
  ([plug-in window](../../use/plugin-window.md)).
- [x] **ROBUST-22 — Let Auto-Reload follow an edited `.cfg` whose old IR
  has gone.** 13 December 2026
  ([plug-in window](../../use/plugin-window.md)).
- [x] **REL-45 — Require a clean exit from each timing run of the
  release's responsiveness qualification.** 13 December 2026
  ([responsiveness qualification](../../develop/releasing.md#responsiveness-qualification)).
- [x] **CI-104 — Run the apt installation script and its tests under
  macOS's Bash 3.2.** 13 December 2026.
- [x] **DIAG-40 — A Silent status for a filter whose outputs are
  silent.** jrp asked what the badge should say instead of Active for a
  filter that plays as silence (after DIAG-39). 13 December 2026
  ([status and the Convolver log](../../use/plugin-status.md)).
- [x] **PLUG-100 — Recent Filters entries that look alike.**
  13 December 2026 ([the plug-in window](../../use/plugin-window.md)).
- [x] **DIAG-38 — The Mix note while a chosen filter waits for the host.**
  13 December 2026: the contradiction jrp saw on 1.2.19 was the rule
  DIAG-34 had since fixed; a test replaying Audacity's order now covers it
  ([status messages](../../use/plugin-status.md)).
- [x] **CI-59 — Check whether the full CI rules helped.** 13 December 2026
  ([record](../reviews/2026-12-13-ci-59-cancelled-macos-minutes.md)).
- [x] **DIAG-39 — Plain, complete window messages for a new user.** An
  outside walkthrough of the plug-in window, checked against the code. 13
  December 2026, PR #654
  ([Convolver's window](../../use/plugin-window.md#what-the-window-shows)).
- [x] **PLUG-95 — Improve keyboard access, file choice and long reports.**
  12 December 2026 ([plug-in window](../../use/plugin-window.md)).
- [x] **PLUG-96 — Keep periodic file checks off the window thread.**
  12 December 2026 ([plug-in window](../../use/plugin-window.md)).
- [x] **TEST-1 — Test behaviour instead of incidental wording.**
  13 December 2026, PR #650 ([testing](../../develop/testing.md)).
- [x] **PLUG-98 — Simplify the shared host state and adapter paths.**
  13 December 2026, PR #649
  ([plug-in state](../../develop/plugin-state-format.md)).
- [x] **PERF-74 — Bound work on filter paths.** 13 December 2026, PR #647
  ([configuration files](../../use/configuration.md)).
- [x] **DIAG-36 — Bound routing text and preserve validation errors.**
  13 December 2026, PR #646 ([diagnostics](../../develop/plugin-diagnostics.md)).
- [x] **PLUG-77 — The gap under Mix in the macOS window.** 13 December
  2026, PR #653, closed by jrp on the screenshots of 1.2.19
  ([record](../reviews/2026-12-13-mac-todo-session.md)).
- [x] **DIAG-37 — Simplify inspection JSON writing.** 13 December 2026,
  PR #648 ([command-line checks](../../use/command-line-checks.md)).
- [x] **DOC-95 — Fill the gaps the review of the user guides found.**
  12 December 2026 ([troubleshooting](../../use/troubleshooting.md#a-plug-in-refuses-a-filter-or-the-output-clips)).
- [x] **DOC-94 — Make the user guides plainer and keep repository detail out of them.**
  12 December 2026 ([settings](../../use/plugin-settings.md#gain-mode),
  [using Convolver](../../use/README.md)).
- [x] **DOC-93 — Correct the user guides where the code contradicts them.**
  12 December 2026 ([how the plug-ins behave](../../use/plugins.md),
  [when a filter does not fit](../../use/plugin-filters.md#when-a-filter-does-not-fit)).
- [x] **API-1 — Separate host internals and support moving open streams.**
  12 December 2026 ([library](../../develop/library.md#writing-files)).
- [x] **PERF-73 — Avoid repeated work during playback and filter loading.**
  12 December 2026 ([loading filters](../../use/plugin-window.md)).
- [x] **DOC-85 — Explain Gain and Mix automation.** 12 December 2026
  ([settings](../../use/plugin-settings.md#settings)).
- [x] **ROBUST-1 — Longer fuzz and transition stress.** 12 December 2026
  ([native production tests](../../develop/testing.md#native-production-tests),
  [the fuzz guide](../../../tests/fuzz/README.md)).
- [x] **PLUG-29 — Keep the Recent list out of the log folder.** 12 December
  2026 ([the window](../../use/plugin-window.md#what-the-window-shows)).
- [x] **PERF-16 — Loading stages timed inside the plug-in.** 12 December
  2026 ([load timing](../../develop/load-timing.md)).
- [x] **LV2-15 — Write the PipeWire configuration from the command line.**
  12 December 2026, tried with PipeWire 1.6.11
  ([system-wide filtering with PipeWire](../../use/pipewire.md#add-the-room-correction-device)).
- [x] **LV2-14 — Name the playing file after a refused one.** Found while
  trying Jalv for LV2-4, 12 December 2026
  ([LV2 filter files](../../use/plugin-lv2.md#lv2-filter-files)).
- [x] **CFG-5 — Resolve a linked configuration's names beside the real
  file.** Found with Carla for LV2-4, 12 December 2026
  ([paths and configuration lists](../../use/configuration.md#paths-and-configuration-lists)).
- [x] **DIAG-35 — The same exit statuses from every command-line tool, and a
  message for a fractional sample rate.** 12 December 2026, PR #643
  ([exit status](../../use/command-line.md#exit-status)).
- [x] **PLUG-94 — Match Try an Example's hint and Reload to the menu.**
  12 December 2026
  ([Convolver's window](../../use/plugin-window.md#what-the-window-shows)).
- [x] **LV2-13 — Run the LV2 tests in a macOS sanitizer build.** 12 December
  2026 ([plug-in testing](../../develop/plugin-testing.md)).
- [x] **IO-25 — Refuse to write over a file named after a list's chosen
  entry.** 12 December 2026
  ([output safety](../../use/command-line.md#output-safety)).
- [x] **DIAG-34 — Make the plug-ins' messages match what they hide, list and
  cut.** 12 December 2026 ([status](../../use/plugin-status.md)).
- [x] **DIAG-33 — Say in the red box why GarageBand refused a file in
  Downloads.** 12 December 2026, PR #624
  ([Convolver's window](../../use/plugin-window.md#what-the-window-shows)).
- [x] **DOC-92 — Add an index to the user guide.** 12 December 2026, PR #640
  ([index](../../use/index-of-terms.md)).
- [x] **DOC-91 — Add worked configuration examples.** 12 December 2026, PR #640
  ([configuration examples](../../use/configuration-examples.md)).
- [x] **DOC-90 — Explain how Convolver processes audio, and how to tune it.**
  12 December 2026, PR #640 ([processing](../../use/processing.md)).
- [x] **DOC-89 — Complete the command-line and `.cfg` reference.**
  12 December 2026, PR #640
  ([options](../../use/command-line.md#options),
  [fields](../../use/configuration.md#fields-and-their-checks)).
- [x] **DOC-88 — A guide for people who publish impulse responses.**
  12 December 2026 ([publish filters](../../use/publish-filters.md)).
- [x] **DOC-87 — Reposition Convolver as the reference player for impulse
  responses.** 12 December 2026: the README's opening and four
  demonstrations, the edges plan by task and BruteFIR's evidence, and
  jrp's new order of the edges
  ([README](../../../README.md#four-demonstrations),
  [plan](../../project/plans/2026-11-06-edges-over-other-convolvers.md#ranked-edges-to-build)).
- [x] **GAIN-6 — Avoid cancellation in the Estimated gain calculation.**
  12 December 2026 ([gain](../../use/plugin-settings.md#settings)).
- [x] **REL-44 — Qualify release responsiveness in the release's macOS CI
  job.** 12 December 2026, PR #621
  ([releasing](../../develop/releasing.md#responsiveness-qualification)).
- [x] **DOC-86 — Document the latest-release dependency policy.**
  12 December 2026
  ([supporting libraries](../../develop/build.md#supporting-libraries)).
- [x] **ROBUST-21 — Adapter, window and file hardening from the external
  review of 1.2.24.** 12 December 2026. Each finding was checked against
  the code first; those that were not defects are listed in the pull
  request, and the twice-prepared restore is PERF-72.
- [x] **HOST-19 — Install for the account in the smoke test, and say what
  the password is for.** 12 December 2026
  ([smoke test for a release](../../develop/host-testing.md#smoke-test-for-a-release)).
- [x] **CI-103 — Run the overnight CI and its watchdog only after a new
  commit, and rerun a night that failed outside the project.** 12 December 2026
  ([overnight full CI](../../develop/ci.md#overnight-full-ci)).
- [x] **DOC-84 — Spring-clean the TODO list.** 12 December 2026
  ([open item history](2026-12-12-open-item-history.md)).
- [x] **PLUG-83 — Check that each host and plug-in state is needed.**
  12 December 2026: PLUG-84 to PLUG-87 and PLUG-89 are done, and the last
  follow-up, PLUG-88, carries the
  [plan](../../project/plans/2026-12-06-plug-83-host-state-review.md)
  until jrp decides it.
- [x] **PLUG-11 — FFT planning in FFTW-built plug-ins (optional).** Closed
  12 December 2026 by jrp: no release ships FFTW-built plug-ins, and with
  estimate plans FFTW was already cheaper than Ooura where the transforms
  matter ([measurements](../../develop/fft-measurements.md#supported-workloads)).
- [x] **HOST-6 — Explain an Ardour export 16 frames early.** Closed
  12 December 2026 by jrp: seen once in about 300 runs on 6 November 2026
  and not since; a repeat reopens it
  ([Ardour tests](../../develop/plugin-testing.md#ardour-headless)).
- [x] **PERF-18 — Performance regressions measured apart from CI.** Closed
  12 December 2026 by jrp: `compare_engines.py` builds both revisions and
  times them in alternating rounds on one machine, keeping every row
  ([measurements](../../develop/fft-measurements.md)).
- [x] **PERF-19 — Copies of whole configurations on the control side.**
  Closed 12 December 2026 by jrp: no profile has shown one in preparation
  time or peak memory.
- [x] **CI-32 — Run the most extreme numerical cases less often.** Closed
  12 December 2026 by jrp: dormant since 12 November; CI-82 keeps the idea
  as one way to spend fewer macOS minutes.
- [x] **PLUG-10 — Meters.** 12 December 2026, PR #613: the output peak, the
  samples over full scale and each output's level, measured on the audio
  thread without locking or allocating, in both windows (with Reset
  Peaks), Copy Diagnostics and two LV2 output ports
  ([Convolver's window](../../use/plugin-window.md#what-the-window-shows)).
- [x] **CI-99 — Leave a slow Ubuntu mirror instead of waiting on it.**
  12 December 2026
  ([dependency caches](../../develop/ci.md#action-versions-and-dependency-caches)).
- [x] **CI-98 — Run the full CI overnight on `main`, with an owner, issue
  alerts and a watchdog.** 12 December 2026
  ([overnight full CI](../../develop/ci.md#overnight-full-ci)).
- [x] **CI-97 — Keep the publication dry run's macOS and Windows clean
  machines off draft pull requests.** 12 December 2026
  ([publishing](../../develop/releasing.md#publishing-an-unsigned-preview)).
- [x] **CI-96 — Compare a carried page's first-use commands instead of
  counting the page as code.** 12 December 2026
  ([drafts and later pushes](../../develop/ci.md#drafts-and-later-pushes)).
- [x] **CI-102 — Save compiler caches only on `main`, holding one build.**
  12 December 2026
  ([compiler cache](../../develop/ci.md#compiler-cache)).
- [x] **PERF-69 — Find why the macOS load timings never qualify, and make
  an unqualified run conspicuous.** 12 December 2026, PR #616
  ([load timing](../../develop/load-timing.md#the-audio-threads-scheduling)).
- [x] **AU-22 — A filter chosen from Downloads refused in GarageBand.**
  12 December 2026, PR #617 ([GarageBand](../../use/plugin-hosts.md#garageband)).
  Apple's Audio Unit hosting process never lets a plug-in read Downloads or
  the Desktop; the window refuses such a file, keeps the filter playing and
  asks for a copy in Music, as jrp's 1.2.19 smoke test showed. Naming the
  folder in the red box itself is DIAG-33.
- [x] **PLUG-45 — Try an example from the Choose Filter menu.** 12 December
  2026. With lists in the bundle in place of presets (jrp's choice), the
  checks are `native.try_examples` and the `vst3.editor` and `au.editor`
  tests choosing an example
  ([first sound](../../use/first-sound-in-a-host.md#try-an-example)).
