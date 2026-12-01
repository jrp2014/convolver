<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-32

## For contributors

- Performance (PERF-32): closed without a change. A first block of 4,096
  frames instead of 64 for the noise estimate's offline engine saved
  nothing on the measured workloads: the estimate's stages, transforms and
  multiply-adds stayed the same, and the per-frame work does not depend on
  the step. Recorded in
  [offline blocks](../docs/develop/fft-measurements.md#offline-blocks).

## Done

- [x] **PERF-32 — Larger first blocks offline.** 1 December 2026, PR #477,
  closed without a change
  ([offline blocks](../docs/develop/fft-measurements.md#offline-blocks)).
