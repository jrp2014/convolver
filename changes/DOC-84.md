<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-84

## For contributors

- TODO (DOC-84): jrp's spring-clean of 12 December 2026. Twenty long open
  items are cut back to what remains, why and when they are done, with
  their earlier text
  [archived](../docs/archive/todo/2026-12-12-open-item-history.md);
  PLUG-83 merges into PLUG-88, its last open follow-up; PLUG-11, HOST-6,
  PERF-18, PERF-19 and CI-32 are closed; DIAG-33 and CI-59 move to Ready;
  the finished order step and the 22 done lines of 8 to 11 December
  [move to the archive](../docs/archive/todo/2026-12-12-done-items.md).

## Done

- [x] **DOC-84 — Spring-clean the TODO list.** 12 December 2026
  ([open item history](../docs/archive/todo/2026-12-12-open-item-history.md)).
- [x] **PLUG-83 — Check that each host and plug-in state is needed.**
  12 December 2026: PLUG-84 to PLUG-87 and PLUG-89 are done, and the last
  follow-up, PLUG-88, carries the
  [plan](../docs/project/plans/2026-12-06-plug-83-host-state-review.md)
  until jrp decides it.
- [x] **PLUG-11 — FFT planning in FFTW-built plug-ins (optional).** Closed
  12 December 2026 by jrp: no release ships FFTW-built plug-ins, and with
  estimate plans FFTW was already cheaper than Ooura where the transforms
  matter ([measurements](../docs/develop/fft-measurements.md#supported-workloads)).
- [x] **HOST-6 — Explain an Ardour export 16 frames early.** Closed
  12 December 2026 by jrp: seen once in about 300 runs on 6 November 2026
  and not since; a repeat reopens it
  ([Ardour tests](../docs/develop/plugin-testing.md#ardour-headless)).
- [x] **PERF-18 — Performance regressions measured apart from CI.** Closed
  12 December 2026 by jrp: `compare_engines.py` builds both revisions and
  times them in alternating rounds on one machine, keeping every row
  ([measurements](../docs/develop/fft-measurements.md)).
- [x] **PERF-19 — Copies of whole configurations on the control side.**
  Closed 12 December 2026 by jrp: no profile has shown one in preparation
  time or peak memory.
- [x] **CI-32 — Run the most extreme numerical cases less often.** Closed
  12 December 2026 by jrp: dormant since 12 November; CI-82 keeps the idea
  as one way to spend fewer macOS minutes.
