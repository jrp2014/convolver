<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-88

## Changed

- Plug-ins (PERF-88). When you [choose two idle filters](../docs/use/compare-two-filters.md#switch-from-the-host-or-among-more-than-two),
  they catch up one at a time. This reduces the peak processing load.
  You hear the first after its usual wait. The second is ready later.

## Fixed

- Plug-ins (PERF-88). A blind round keeps the music silent until both
  filters are ready, even when preparing the comparison takes longer than
  half a second. A switch that interrupts another while a longer filter
  loads takes effect at the same sample whatever the host's block size.

## Done

- [x] **PERF-88 — Take turns catching up and hide both waits in a blind round.**
  1 January 2027, PR #991
  ([plug-in contract](../docs/develop/plugin-contract.md#a-bank-of-up-to-eight)).
