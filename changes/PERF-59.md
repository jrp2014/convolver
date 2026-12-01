<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-59

## For contributors

- Load timing (PERF-59): the 32-bit Windows VST3 job's 30 s loads of
  30 November 2026 (271–385 ms) did not happen again: at most 60, 110 and
  83 ms in three full CI runs, and 67 ms in four more runs beside x64's
  46 ms. The 32-bit build restores a long filter 1.1 to 2 times as slowly
  as x64 on the same machine, mostly in the passes over every tap, and the
  ratio barely changes with the filter's length; the failure is put down to
  a slow or busy runner. Subnormal taps in the test's 30 s filter cost 3 to
  6 ms on both builds (twelve times longer in an x87 build, which Visual
  C++ does not make). Recorded in
  [32-bit Windows](../docs/develop/load-timing.md#32-bit-windows-perf-59),
  with PERF-61 (fewer passes over the taps) and PERF-62 (Windows callbacks
  never qualify) opened from it.

## Done

- [x] **PERF-59 — Long filters held a 32-bit host's thread too long on
  Windows CI.** 1 December 2026
  ([32-bit Windows](../docs/develop/load-timing.md#32-bit-windows-perf-59)).
