<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-78

## Changed

- Convolver searches fewer filters when preparing large matrices (PERF-78).
  A 32-input, 32-output Eigenmike matrix took 12% less time to prepare on
  an Apple M5 Max. The output stayed bit-identical
  ([measurements](../docs/develop/fft-measurements.md#finding-shared-filters)).

## Done

- [x] **PERF-78 — Find shared filters by binary search.** 14 December 2026,
  PR #671 ([engine preparation](../docs/develop/architecture.md#processing-data-flow)).
