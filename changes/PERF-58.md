<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-58

## Fixed

- Processing (PERF-58): builds for 32-bit x86 compiled for SSE2 arithmetic,
  as Visual Studio compiles 32-bit Windows code by default, now flush
  subnormal numbers to zero while processing, as x86-64 and AArch64 builds
  do. They had kept gradual underflow, so quiet tails and long filters were
  slower, and `native.engine` failed there. No published package is 32-bit,
  and 64-bit builds compile to the same code as before. See
  [subnormal numbers](../docs/develop/architecture.md#subnormal-numbers).

## For contributors

- Tests (PERF-58): `native.denormals` fails on an x86 or AArch64 build that
  has no flush control.

## Done

- [x] **PERF-58 — Flush subnormal numbers on 32-bit x86.** 30 November 2026,
  PR #443.
  `portable/denormals.hpp` sets MXCSR's FTZ and DAZ bits on 32-bit x86 with
  SSE2 float arithmetic, as on x86-64; a 32-bit Linux build passed all 18 native tests,
  worst error 3.46e-7 of peak
  ([subnormal numbers](../docs/develop/architecture.md#subnormal-numbers)).
