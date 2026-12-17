<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-82

## Changed

- Performance (PERF-82): the direct sum of a filter's first taps now takes
  the full-chunk path of PERF-81 with every kernel set, not only AVX2. A
  full 64-frame chunk takes 67% less time on Apple silicon (measured on a
  hosted runner), 17–52% less on other ARM64 machines with GCC and Clang,
  and 36–45% less with the SSE2 kernels used by x86-64 CPUs without AVX2,
  with the same output bit for bit. MSVC builds, the Windows packages
  among them, took the same time as before. See
  [every kernel set](../docs/develop/fft-measurements.md#every-kernel-set).

## Done

- [x] **PERF-82 — The direct sum's full-chunk path for every kernel set.**
  17 December 2026, on jrp's request to try NEON after PERF-81
  ([measurement](../docs/develop/fft-measurements.md#every-kernel-set)).
