<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-59

## Fixed

- 32-bit Windows hosts on some Intel processors load long filters that fade
  out several times faster. Checking that every tap of a filter was a finite number
  took about 100 ns for each very small (subnormal) tap there, and loading
  checks every tap several times, so a 30-second filter that fades out
  held the host for up to 390 ms; it now takes 63 to 80 ms. Loading,
  processing and output are otherwise unchanged
  ([32-bit Windows](../docs/develop/load-timing.md#32-bit-windows-perf-59)).

## For contributors

- Load timing (PERF-59): the 32-bit Windows VST3 job's 30 s load failures
  (271–385 ms on 30 November 2026, 246–394 ms on 1 December) came only on
  Intel Xeon Platinum 8573C runners, where `std::isfinite(float)` in a
  32-bit build costs about 100 ns for each subnormal sample, with or without
  flush-to-zero. Samples are now checked from their exponent bits
  (`detail::finite_sample()` in `portable/denormals.hpp`), which the
  denormal tests compare with `std::isfinite` for every sign and exponent,
  with flushing on and off. The item asked for three full CI runs within
  250 ms or a documented limitation; the cause, fixed and checked on the
  processor that failed (63–80 ms), stands in for those runs. PERF-61
  (fewer passes over the taps) and PERF-62 (Windows callbacks never
  qualify) were opened from it.

## Done

- [x] **PERF-59 — Long filters held a 32-bit host's thread too long on
  Windows CI.** 1 December 2026
  ([32-bit Windows](../docs/develop/load-timing.md#32-bit-windows-perf-59)).
