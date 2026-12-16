<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-68

## Changed

- Performance (PERF-68): when several of a filter's calculations would
  fall on the same 64-frame callback, the largest one can now be done a
  callback early, but only when that makes the busier callback lighter.
  On Linux a lone instance's busiest recurring callback fell by 4–22% for
  room correction, matrices and reverbs, with the same average CPU and the
  same output bit for bit. The AVX2 direct filter also sums full 64-frame
  chunks in a fixed loop, with the same arithmetic. See
  [avoiding simultaneous transforms](../docs/develop/fft-measurements.md#avoiding-simultaneous-transforms).

## For contributors

- Tests (PERF-68): `native.engine_stress` checks that moving a transform
  never makes a callback the busier one (a 2-to-6 crossover did, in the
  first version of this change), keeps the total and the output bits, and
  lowers the peak, for four workloads. `convolver_callback_peaks_benchmark`
  times both schedules in one engine, switching every cycle;
  `detail::EngineAccess::look_ahead` switches them.
