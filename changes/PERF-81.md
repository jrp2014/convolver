<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-81

## Changed

- Performance (PERF-81): the AVX2 direct filter uses a fixed loop for
  full 64-frame chunks. The [direct sum](../docs/develop/fft-measurements.md#direct-filtering-on-avx2)
  took 37–57% less time in isolation on Linux x86-64 with the same output
  bits. Shorter chunks keep the existing loop.

## Decisions: Direction

- **17 December 2026.** jrp split the AVX2 direct sum out of PERF-68
  for independent review and the [kernel rounding check](../TODO.md#kernel-rounding).
