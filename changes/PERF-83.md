<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-83

## For contributors

- Measurements (PERF-83): plain C++ arithmetic in place of the AVX2
  kernels' fused multiply-add intrinsics kept accuracy but gained no speed,
  so the intrinsics stay. See
  [plain arithmetic in the AVX2 kernels](../docs/develop/fft-measurements.md#plain-arithmetic-in-the-avx2-kernels).

## Done

- [x] **PERF-83 — Try plain arithmetic in the AVX2 kernels.** 17 December
  2026, on jrp's request to try TODO's kernel rounding guidance
  ([measurements](../docs/develop/fft-measurements.md#plain-arithmetic-in-the-avx2-kernels)).

## Decisions: Configuration and sound

- **17 December 2026.** The AVX2 kernels keep their fused multiply-add
  intrinsics: jrp chose "Keep the FMA intrinsics" over plain arithmetic
  without contraction, which matched the baseline set's output bit for bit
  and kept accuracy but ran 0–7% slower with GCC 13, Clang and Apple Clang
  and up to 20% slower with ClangCL. See
  [plain arithmetic in the AVX2 kernels](../docs/develop/fft-measurements.md#plain-arithmetic-in-the-avx2-kernels)
  (PERF-83).
