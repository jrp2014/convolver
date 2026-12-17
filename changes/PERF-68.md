<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-68

## Changed

- Performance (PERF-68): in calls of up to 64 frames, the engine can
  move a transform one boundary earlier when it predicts a smaller peak.
  Larger calls keep the original schedule. Across 12 workloads on the
  [M5 Max](../docs/develop/fft-measurements.md#m5-max-scheduler-results),
  median recurring peak time fell 7.29% with Accelerate and 10.95% with
  PFFFT. Mean time changed little and the samples matched bit for bit.
  The Accelerate 2-to-6 crossover's recurring peak rose by 167 ns.

## For contributors

- DSP (PERF-68): an early inverse now writes directly into its stage's
  spent sum. This saves a copy without increasing the buffer size.
  `native.fft` checks the result bit for bit after reusing FFT scratch
  and checks the saved product in PFFFT's own bin order (FFT-10).
- Tests (PERF-68): for four workloads, `native.engine_stress` checks
  that moving a transform preserves the output bits and total modelled
  work, lowers the modelled peak and never exceeds the larger cost of
  the two adjacent callbacks. Calls of 128, 192 and 256 frames retain
  the original schedule. `convolver_callback_peaks_benchmark` times
  both schedules in one engine, switching every cycle.
- Benchmarks (PERF-68): select `peaks` in Workload measurements to compare
  the schedules on Linux, macOS and Windows, including VS 2022 and
  2026 on x64 and Win32, and native MSVC and ClangCL on Windows
  ARM64. Each job checks sample equality
  and saves the trial CSV and per-workload medians. See the
  [hosted measurements](../docs/develop/fft-measurements.md#hosted-callback-comparisons)
  and the [Mac controls](../docs/develop/fft-measurements.md#tracing-the-mac-regressions)
  for the original copy cost and the variation between identical
  schedules. The [rerun](../docs/develop/fft-measurements.md#writing-early-inverses-directly)
  covers the direct write and the comparison with Zita. See also
  [the same matrix after FFT-10](../docs/develop/fft-measurements.md#callback-comparison-after-fft-10)
  with the merged Zita benchmark and the
  [last boundary and Ooura checks](../docs/develop/fft-measurements.md#last-boundary-and-ooura).
  The [Windows ARM64 comparison](../docs/develop/fft-measurements.md#native-windows-arm64-msvc-after-fft-11)
  covers both compilers after FFT-11.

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
- **17 December 2026.** jrp accepted the [M5 Max crossover
  regression](../docs/develop/fft-measurements.md#m5-max-scheduler-results)
  of 167 ns (+1.27%) in return for lower recurring peaks across the
  other workloads with little change in average time and identical
  samples. Keep the portable scheduler without a machine-specific
  exception. The AVX2 direct sum landed separately in PERF-81 (#698).
