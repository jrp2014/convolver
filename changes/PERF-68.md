<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-68

## Changed

- Performance (PERF-68): in hosts that call Convolver every 64 frames,
  when several of a filter's calculations would fall on the same
  callback, the largest one can now be done a callback early, but only
  when that makes the busier callback lighter. Measured on Linux, a lone
  instance's busiest recurring callback fell by 3.8–22% for stereo room
  correction, filters of six and eight channels with one path per output,
  and reverbs, with the same average CPU and the same output bit for bit;
  a 2-to-6 crossover, a short filter and a full 8×8 matrix were
  unchanged. Larger host buffers keep the schedule as it was. The AVX2
  direct filter also sums full 64-frame chunks in a fixed loop, with the
  same arithmetic. See
  [avoiding simultaneous transforms](../docs/develop/fft-measurements.md#avoiding-simultaneous-transforms).

## For contributors

- DSP (PERF-68): an early inverse now writes directly into its stage's
  spent sum. This saves a copy without increasing the buffer size.
  `native.fft` checks the result bit for bit after reusing FFT scratch
  and checks the saved product in PFFFT's own bin order (FFT-10).
- Tests (PERF-68): `native.engine_stress` checks that moving a transform
  never makes a callback the busier one (a 2-to-6 crossover did, in the
  first version of this change), keeps the total and the output bits, and
  lowers the peak, for four workloads, and that calls of 128, 192 and 256
  frames keep the old schedule exactly. `convolver_callback_peaks_benchmark`
  times both schedules in one engine, switching every cycle;
  `detail::EngineAccess::look_ahead` switches them.
- Benchmarks (PERF-68): select `peaks` in Workload measurements to compare
  the schedules on Linux, macOS and Windows, including VS 2022 and
  2026 on x64 and Win32, and native MSVC and ClangCL on Windows
  ARM64. Each job checks sample
  equality and saves the trial CSV and per-workload medians. See the
  [hosted measurements](../docs/develop/fft-measurements.md#hosted-callback-comparisons)
  and the [Mac controls](../docs/develop/fft-measurements.md#tracing-the-mac-regressions)
  for the original copy cost and the variation between identical
  schedules. The [rerun](../docs/develop/fft-measurements.md#writing-early-inverses-directly)
  covers the direct write and the comparison with Zita. See also
  [the same matrix after FFT-10](../docs/develop/fft-measurements.md#callback-comparison-after-fft-10)
  with the merged Zita benchmark and the
  [last boundary and Ooura checks](../docs/develop/fft-measurements.md#last-boundary-and-ooura).

## Decisions: Direction

- **15 December 2026.** PERF-68 resumes, split from the combined PR #686:
  the PFFFT bin order and the Zita benchmark go in their own pull
  requests (#690, #689). jrp makes measured performance the acceptance
  test, not the engine's cost model: repeatable improvements across
  representative workloads on both FFT backends, the average kept, the
  same numerical results and a regression test for the crossover. If that
  needs substantial complexity or machine-specific tuning, the scheduler
  change is abandoned and the other two pull requests stay. See
  [avoiding simultaneous transforms](../docs/develop/fft-measurements.md#avoiding-simultaneous-transforms).
