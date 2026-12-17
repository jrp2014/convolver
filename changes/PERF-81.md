<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-81

## Changed

- Performance (PERF-81): on x86-64 processors with AVX2, the direct sum
  of a filter's first taps takes 30–47% less time for each full 64-frame
  chunk, with the same output bit for bit. At Latency 0 in 64-frame
  callbacks the median callback took 4–8% less time on Linux. See
  [the direct sum of full chunks](../docs/develop/fft-measurements.md#the-direct-sum-of-full-chunks).

## For contributors

- Benchmarks (PERF-81): `convolver_kernel_benchmark --direct TAPS FRAMES
  SECONDS [--baseline]` times the direct sum of one chunk.
- Tests (PERF-81): `native.engine` checks that both kernel sets give the
  same direct sum bit for bit for chunks of 1 to 128 frames, and that a
  full 64-frame chunk matches two 32-frame chunks.

## Done

- [x] **PERF-81 — Sum full 64-frame chunks of the direct sum in
  registers.** 17 December 2026, split from PR #686
  ([measurement](../docs/develop/fft-measurements.md#the-direct-sum-of-full-chunks)).

## Decisions: Direction

- **17 December 2026.** jrp: "Split and land it". The AVX2 direct sum's
  fixed 64-frame loop leaves PERF-68's scheduler pull request (#686) for
  its own, so it ships whatever happens to the scheduler.
