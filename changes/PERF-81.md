<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-81

## Changed

- Performance (PERF-81): with the AVX2 kernels on x86-64, the direct sum
  of a filter's first taps takes 29–47% less time for each full 64-frame
  chunk, with the same output bit for bit (measured on Linux with GCC 13.3
  and Clang 23; MSVC and Apple Clang not measured). At Latency 0 in
  64-frame callbacks the median callback took 3.6–7.7% less time. See
  [the direct sum of full chunks](../docs/develop/fft-measurements.md#the-direct-sum-of-full-chunks).

## For contributors

- Benchmarks (PERF-81): `convolver_kernel_benchmark --direct TAPS FRAMES
  SECONDS [--baseline]` times the direct sum of one chunk.
- Tests (PERF-81): `native.engine` checks that both kernel sets give the
  same direct sum bit for bit for chunks of 1, 33, 63, 64, 65 and 128
  frames, and that a full 64-frame chunk matches two 32-frame chunks.

## Done

- [x] **PERF-81 — Sum full 64-frame chunks of the direct sum in
  registers.** 17 December 2026, PR #698, split from PR #686 on jrp's
  request
  ([measurement](../docs/develop/fft-measurements.md#the-direct-sum-of-full-chunks)).
