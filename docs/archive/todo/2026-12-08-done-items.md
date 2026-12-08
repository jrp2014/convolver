<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Finished TODO items, 5 to 8 December 2026

Archived on 8 December 2026 (DOC-80), after the fold for the release after
1.0.0, as jrp decided on 4 December 2026. These 48 entries come from the
[TODO list](../../../TODO.md#done) at `e98d22a9` (1.2.2) unchanged, and each
is in the [changelog](../../../CHANGELOG.md). Relative links are adjusted
for this folder. Earlier entries are in the [archive index](README.md).

- [x] **ROBUST-18 — Hardening from the 7 December code review.** 8 December
  2026, PR #586 ([adapter contract](../../develop/plugin-contract.md#replacement-and-threads)).
- [x] **PLUG-87 — Estimated's figure in closed form, with no search.**
  8 December 2026 ([settings](../../develop/plugin-contract.md#settings)).
- [x] **ROBUST-17 — Name the Audio Unit and LV2 calls that play no
  filter.** 7 December 2026, PR #583: each is counted on the audio thread and
  logged off it, and a render refused while running shows Audio fault, as
  jrp chose for VST3 on 6 December 2026; the SDK's refusals before
  `Render` are seen by the unit's own Render method entry
  ([Status and the Convolver log](../../use/plugins.md#status-and-the-convolver-log)).
- [x] **PLUG-89 — The adapters' own flags against the shared records.**
  7 December 2026: two duplicates merged and two copies of the worker
  request shared; each flag that stays says why; adapter tests unchanged,
  PR #583 ([PLUG-83 plan](../../project/plans/2026-12-06-plug-83-host-state-review.md#plug-89-outcome)).
- [x] **PLUG-86 — The status, log and audio side from one derivation.**
  7 December 2026: one precedence drives the status, the log and the held
  fault signal; the calls that change a failure hold the signal, PR #583
  ([PLUG-83 plan](../../project/plans/2026-12-06-plug-83-host-state-review.md#plug-86-outcome)).
- [x] **PLUG-85 — One ordering for the newest request.** 7 December 2026:
  `next_request()` removed; each other count stays, with its reason in the
  code, PR #583 ([PLUG-83 plan](../../project/plans/2026-12-06-plug-83-host-state-review.md#plug-85-outcome)).
- [x] **CI-92 — Headroom for `native.engine` in slow Debug builds.**
  7 December 2026: the limit is 300 s, as for `native.engine_stress`,
  PR #584.
- [x] **CI-88 — Test Windows release packages on current and older
  Windows.** 8 December 2026: four cases in the release candidates'
  `windows-images` job, each recorded in its job summary, PR #584.
- [x] **CI-79 — Workflow and script steps written once.** 8 December
  2026: pluginval, the compiler cache, test evidence and the SDK fetch
  each have one home in `.github/actions/`, and the moved-sections anchors
  are gone; the scripts' helpers and the REAPER Lua moved to CI-93,
  PR #584.
- [x] **DIAG-31 — Say when Clip-safe plays a filter far too quietly.**
  7 December 2026, [PR #582](https://github.com/jrp2014/convolver/pull/582):
  the Gain row note, the log line and the Theoretical peak
  note in Clip-safe name Estimated when the bound is far above what music
  makes through the filter
  ([settings](../../use/plugins.md#settings)).
- [x] **PLUG-84 — Keep the request and judge it at each start.** 7 December
  2026, PR #580: restored state is always kept in every format and judged
  at each start, Mismatch plays silence, `HostBinding` and one played flag
  removed, awaiting kept, for the reasons the
  [plan](../../project/plans/2026-12-06-plug-83-host-state-review.md#plug-84-outcome)
  gives; PLUG-40's list retry goes with EDGE-1's list code.
- [x] **PERF-55 — Smoother callbacks at small buffers.** 7 December 2026,
  [PR #579](https://github.com/jrp2014/convolver/pull/579):
  the p99 callback of instances playing together fell by 35–53% at
  64-frame callbacks; a lone instance's peaks, set by its largest
  transforms, are unchanged and moved to PERF-68
  ([measurements](../../develop/fft-measurements.md#staggered-instances)).
- [x] **PERF-35 — One spectrum for a mono filter on each channel.**
  7 December 2026, [PR #579](https://github.com/jrp2014/convolver/pull/579):
  the filter's spectra and their preparation fall by the channel count; the
  totals fall by less, for the per-channel histories and the tap copy, which
  stays until a measurement shows it matters
  ([measurements](../../develop/fft-measurements.md#one-filter-shared-by-several-paths)).
- [x] **DOC-79 — Summarise the FFT library findings.** 6 December 2026,
  PR #578 ([FFT backends](../../develop/fft-backends.md)).
- [x] **PLUG-72 — `HostFilter`'s state as one value.** 6 December 2026.
- [x] **PLUG-71 — One live Latency change for every format.**
  6 December 2026.
- [x] **LV2-10 — The shared handover in LV2.** 6 December 2026.
- [x] **CI-87 — Read the activation log reliably in `estimate_waits`.**
  6 December 2026: the VST3 plug-in's own log queue, not a refused open
  ([status and the Convolver log](../../use/plugins.md#status-and-the-convolver-log)).
- [x] **PERF-67 — Smaller load and window costs.** 6 December 2026,
  [PR #528](https://github.com/jrp2014/convolver/pull/528)
  ([plug-in testing](../../develop/plugin-testing.md)).
- [x] **DOC-78 — Bring the README, status and TODO up to date after 1.0.**
  6 December 2026, PR #574 ([status](../../project/status.md)).
- [x] **CI-90 — Replace the two-PR full CI rule.** 6 December 2026,
  PR #575 ([full CI runs](../../develop/workflow.md#full-ci-runs)).
- [x] **ROBUST-15 — Core code written once.** 6 December 2026,
  [#529](https://github.com/jrp2014/convolver/pull/529)
  ([architecture](../../develop/architecture.md)).
- [x] **PLUG-81 — Code the adapters and windows repeat.** The three
  adapters share the estimate result and error wording. VST3 and the
  Audio Unit report the libsndfile version when using that reader.
  VST3 uses the SDK for ID-only messages and owns its Bypass text
  conversion on the parameter. The windows share latency lookup and
  retain their native controls and accessibility.
- [x] **COMPAT-2 — Which released builds' files to keep from 1.0.** 6
  December 2026, PR #571 ([files from released builds](../../../tests/upgrade/README.md#rules)).
- [x] **CI-80 — Test and build code written once.** 6 December 2026,
  PR #526. All existing test cases and CTest registrations are retained.
- [x] **DOC-77 — Set the order of work after 1.0.** 6 December 2026,
  PR #572 ([order after 1.0](../../../TODO.md#order-after-10)).
- [x] **CI-86 — Cut macOS minutes found by the test audit.** 6 December
  2026, PR #562, at jrp's request
  ([which configurations run which tests](../../develop/ci.md#which-configurations-run-which-tests)).
- [x] **REL-1 — Production release checklist.** 6 December 2026, last PRs
  #565 and #567; jrp published 1.0.0 the same day
  ([production gates](../../develop/releasing.md#production-gates)).
- [x] **CI-89 — Warn before deleting a checked-out branch's upstream.**
  6 December 2026 ([branch cleanup](../../../scripts/maintenance/README.md)).
- [x] **CI-83 — Run the Win32 VST3 build in x86 VSTHost.** 6 December
  2026, at jrp’s request ([VST3 tests](../../develop/plugin-testing.md#vst3-tests)).
- [x] **DOC-76 — Show where the Windows installer puts each component.**
  6 December 2026, PR #566 ([installation guide](../../use/install.md#where-the-windows-installer-puts-the-files)).
- [x] **CI-84 — Run fewer platforms on ready portable pull requests.**
  6 December 2026, PR #559, at jrp's decision
  ([portable code](../../develop/ci.md#portable-code-on-a-ready-pull-request)).
- [x] **DOC-75 — Show how to add Convolver to a track in each host.**
  6 December 2026, PR #555, at jrp's request
  ([add Convolver to a track](../../use/add-to-a-track.md)).
- [x] **REL-39 — Name the C++ inspection option for its engine latency.** 5 December 2026, PR #536 ([library guide](../../develop/library.md#inspecting-configurations)).
- [x] **CI-81 — Build the candidates only when a guide's checked content
  changes.** 5 December 2026, PR #551, at jrp's request
  ([documentation-only pull requests](../../develop/ci.md#documentation-only-pull-requests)).
- [x] **DOC-74 — Tell users of the 2006 Windows Convolver which plug-in to
  load.** 5 December 2026, PR #550, at jrp's request
  ([from the 2006 Windows Convolver](../../use/install.md#from-the-2006-windows-convolver)).
- [x] **REL-40 — The systems 1.0 claims, with evidence.** 5 December 2026,
  PR #537. The [candidate minimums](../../develop/releasing.md#candidates),
  [Intel host procedure](../../develop/host-testing.md#intel-mac-host-under-rosetta)
  and [production gates](../../develop/releasing.md#production-gates)
  agree. Qualification of the 1.0 candidate is pending.
- [x] **LV2-11 — Report different render lengths in the restored-state test.** 5 December 2026, PR #534 ([LV2 tests](../../develop/plugin-testing.md#lv2-tests)).
- [x] **DOC-73 — Say what configuration lists are for.** 5 December 2026,
  PR #549, at jrp's request: mention it where the guides describe IR and `.cfg`
  files, without more prominence elsewhere
  ([paths and configuration lists](../../use/configuration.md#paths-and-configuration-lists)).
- [x] **PLUG-82 — A focused value field shows a preset's value.** 5 December
  2026, PR #535 ([plug-in window](../../use/plugin-window.md#what-the-window-shows)).
- [x] **PERF-66 — Stop waiting for an Estimated search slot at once.** 5 December 2026, PR #533 ([Estimated gain](../../develop/plugin-contract.md)).
- [x] **DOC-64 — A website for the user guides at 1.0.** 5 December 2026,
  PR #542; first published from `main` the same day
  ([the user-guide website](../../develop/documentation.md#the-user-guide-website)).
- [x] **DIAG-29 — Cause and Fix for the macOS reader and saved-state errors.**
  5 December 2026, PR #538 ([troubleshooting](../../use/troubleshooting.md)).
- [x] **DIAG-22 — Recognise an `.aupreset` given as a filter.** 5 December
  2026, PR #538 ([presets](../../use/presets.md#messages)).
- [x] **REL-41 — Ship the listening clip in the binary packages.** 5 December
  2026, PR #525 ([smoke test](../../develop/host-testing.md#smoke-test-for-a-preview)).
- [x] **REL-32 — Name the package's example folder for what it holds.**
  5 December 2026, PR #525 ([where the examples are](../../use/first-sound-in-a-host.md#where-the-examples-are)).
- [x] **DOC-67 — Start the checking guides from the installers.** 5 December
  2026, PR #525 ([check a stereo filter in a host](../../use/check-a-stereo-filter.md#1-install-convolver)).
- [x] **DOC-72 — Mac screenshots in the user guides.** 5 December 2026,
  PR #524 ([Convolver's window](../../use/plugin-window.md)), from jrp's
  offer of screenshots and his 0.22.87 smoke-test captures.
