<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Finished TODO items, 8 to 11 December 2026

Archived on 12 December 2026 (DOC-84), in jrp's spring-clean. These 22
entries come from the [TODO list](../../../TODO.md#done) at `74c0e61`
(1.2.24) unchanged, and each is in the [changelog](../../../CHANGELOG.md).
Relative links are adjusted for this folder. Earlier entries are in the
[archive index](README.md).

- [x] **DIAG-32 — Keep errors through to the window, log and CLI.**
  11 December 2026, PR #608 ([diagnostics](../../develop/plugin-diagnostics.md)).
  The GarageBand check of the wording was AU-22's.
- [x] **PLUG-92 — Remove the duplicated rules in the host layer.** 11
  December 2026, PR #607 ([implementation map](../../develop/architecture.md#components-and-source-of-truth)).
- [x] **PLUG-93 — The windows' setting edits and labels written once.**
  11 December 2026 ([architecture](../../develop/architecture.md#the-shared-macos-window)).
- [x] **ROBUST-16 — A silent render after reopening, once.** 11 December
  2026: no cause found, and seven `reaper_check.py` runs since 1.2.7, five
  of them under the same load, passed with both renders within
  −135.52 dB, so jrp closed it
  ([record](../../archive/reviews/2026-12-11-mac-todo-session.md#robust-16-reaper-from-one-command-under-load)).
- [x] **REL-43 — The installer named the wrong installed version.**
  11 December 2026: opened again, the 1.2.7 installer's notice named the
  installed versions, so the earlier 0.23.2 was a one-off; jrp closed it
  ([record](../../archive/reviews/2026-12-11-mac-todo-session.md#rel-43-the-installers-notice)).
- [x] **COMPAT-1 — Files from released builds.** 11 December 2026: fifteen
  previews', 1.0.0's and 1.2.7's files kept and checked, with the LV2 and
  Audio Unit state of thirteen of them and a REAPER project saved with
  0.22.87; later releases keep theirs by the
  [publishing steps](../../develop/releasing.md#publishing-a-preview)
  ([files from released builds](../../../tests/upgrade/README.md)).
- [x] **CI-93 — Script helpers written once.** 11 December 2026, PRs #604
  and #605: one home for the scripts' shared helpers
  (`scripts/helpers.py`), and the REAPER and Ardour Lua in files that
  Selene checks ([lint checks](../../../CONTRIBUTING.md#lint-checks)).
- [x] **DOC-83 — Check the commands in documentation-only changes.**
  10 December 2026
  ([verification](../../develop/workflow.md#verification-for-each-kind-of-change)).
- [x] **CI-95 — Give cloud sessions CI's newest Clang and CMake, and a
  setup status file.** 11 December 2026
  ([compilers](../../develop/build.md#compilers-and-ci-machines)).
- [x] **ROBUST-20 — Unloading the Windows library with an instance left
  alive could hang.** 10 December 2026, PR #601
  ([architecture](../../develop/architecture.md#invariants-to-preserve)).
- [x] **PLUG-91 — Name the folder of a generic filter file in the window.**
  10 December 2026, PR #601 ([Convolver's window](../../use/plugin-window.md#what-the-window-shows)).
- [x] **CI-94 — Unpack pluginval where the runner has no `unzip`.**
  10 December 2026, PR #600
  ([the pluginval step](../../../.github/actions/pluginval/action.yml)).
- [x] **DOC-82 — Split the long user reference pages by task.**
  10 December 2026 ([how the plug-ins behave](../../use/plugins.md)).
- [x] **EDGE-1 — Choose a filter list once for the host's rates and
  channels.** 10 December 2026: parts 1 and 2 (#580, #581) shipped in 1.2.7,
  and jrp's REAPER check of a list passed in its smoke test
  ([record](../../archive/reviews/2026-12-10-release-evidence-1.2.7.md#host-results);
  [configuration lists](../../develop/plugin-contract.md#configuration-lists));
  the window naming only `filter.cfg` became PLUG-91.
- [x] **DOC-81 — Streamline the agent setup around how jrp works.**
  9 December 2026 ([workflow](../../develop/workflow.md#full-ci-runs)).
- [x] **HOST-15 — The live-session helper in the repository.** 8 December
  2026: as the guided release smoke test, `scripts/mac_smoke.sh`, with
  `tests/mac_smoke_tests.py`
  ([host testing](../../develop/host-testing.md#smoke-test-for-a-release)).
- [x] **PERF-8 — Split spectra straight from the FFT.** 8 December 2026,
  #589: split forward and inverse entry points on `RealFft`, used by the
  engine; bit-identical; 4.5% less time per frame with Accelerate on a
  GitHub macOS runner, 2–7% with Ooura on Linux
  ([FFT contract](../../develop/fft-backends.md#selection-and-contract)).
- [x] **PERF-7 — One input check on the plug-in audio path.** 8 December
  2026, #589: one check of the host's samples, planar buffers through the
  engine, steady-state shares computed once, silent outputs noted while
  mixing; bit-identical, 7–10% less time per frame in the callback benchmark
  ([processing data flow](../../develop/architecture.md#processing-data-flow)).
- [x] **PERF-50 — Free a replaced filter's engine soon after its crossfade.**
  8 December 2026, #589: one shared thread frees retired filters within
  about 25 ms of each crossfade's end, in every format, without making a
  close wait ([architecture](../../develop/architecture.md#invariants-to-preserve)).
- [x] **ROBUST-19 — One never-throwing log path.** 8 December 2026, PR #591
  ([plug-in diagnostics](../../develop/plugin-diagnostics.md#status-and-log)).
- [x] **PLUG-90 — One instance core for the plug-in formats.** 8 December
  2026, PR #591 ([architecture](../../develop/architecture.md#components-and-source-of-truth)).
- [x] **DOC-80 — Audit and tighten the project documentation.**
  8 December 2026 ([documentation guide](../../develop/documentation.md)).
