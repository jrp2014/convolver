<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-89

## Changed

- Matrices (PERF-89). When a matrix shares inputs and several paths feed
  the same output at unity gain, Convolver can combine their results
  before transforming them back to samples. This reduces processing work
  during playback and filter changes. The wait when switching filters
  stays the same.

## Done

- [x] **PERF-89 — Share inverse transforms in matrix filters.**
  1 January 2027, PR #992
  ([engine](../docs/develop/architecture.md#processing-data-flow)).
