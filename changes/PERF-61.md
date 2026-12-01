<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-61

## Changed

- Plug-ins (PERF-61): a long filter loads a little sooner, most of all in
  32-bit hosts. A new filter's taps are read once fewer, and the 32-bit
  build works out the filter's identity in two thirds to four fifths of the
  time: for a 30 s stereo filter, those passes took 3.0 to 8.3 ms less on
  32-bit Windows CI runners, and 1.2 ms less in the 64-bit build. Sound, saved state and the
  filter's identity are unchanged. See
  [32-bit Windows](../docs/develop/load-timing.md#32-bit-windows-perf-59).

## For contributors

- Benchmarks (PERF-61): `convolver_vst3_restore_benchmark` times the
  identity's hash and the tail as HostFilter now finds them.

## Done

- [x] **PERF-61 — Load a long filter with fewer passes over its taps.**
  1 December 2026, PR #471
  ([32-bit Windows](../docs/develop/load-timing.md#32-bit-windows-perf-59)).
