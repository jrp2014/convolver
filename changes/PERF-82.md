<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-82

## Changed

- Performance (PERF-82): the direct sum of a filter's first taps now takes
  the full-chunk path of PERF-81 with every kernel set, not only AVX2, with
  the same output bit for bit. A full 64-frame chunk takes 67–68% less time
  in the Mac's arm64 build (measured on a hosted runner) and 1–12% less in
  the 32-bit Windows package, measured with both Visual Studio 2022 and
  the newer MSVC on hosted runners; with GCC and Clang it takes 17–52%
  less on ARM64 and 30–50% less with the SSE2 kernels of x86-64 CPUs
  without AVX2. See
  [every kernel set](../docs/develop/fft-measurements.md#every-kernel-set).

## Done

- [x] **PERF-82 — The direct sum's full-chunk path for every kernel set.**
  17 December 2026, PR #701, on jrp's request to try NEON after PERF-81
  ([measurement](../docs/develop/fft-measurements.md#every-kernel-set)).
