<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-87

## Changed

- Plug-ins (PERF-87). [Switching to another filter of several](../docs/use/compare-two-filters.md#switch-from-the-host-or-among-more-than-two)
  takes less processing time for filters with many channels or impulse
  responses: an 8 × 8 matrix now needs no more than it does while playing. A
  16-channel correction of 1.4 seconds waits 0.27 seconds instead of 0.20.
  Choosing two filters that were both idle no longer doubles the work: the
  second starts once the first is heard, so it is ready later than before.

## For contributors

- Plug-ins (PERF-87). An idle filter catches up within a budget of operations
  counted from its engine's partitions, and two take turns
  ([measurements](../docs/archive/reviews/2027-01-01-catching-up.md)).

## Done

- [x] **PERF-87 — A cheaper catch-up for dense matrices.**
  1 January 2027, PR #990
  ([plug-in contract](../docs/develop/plugin-contract.md#a-bank-of-up-to-eight)).
