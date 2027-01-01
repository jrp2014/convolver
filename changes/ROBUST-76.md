<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-76

## Fixed

- Plug-ins (ROBUST-76). When a route was right at the −40 dB threshold,
  reordering the other inputs could change both the
  [reported delay](../docs/use/plugin-settings.md#report-filter-delay)
  and whether [Bypass](../docs/use/plugin-settings.md#bypass) passed the
  dry signal or faded to silence.

## For contributors

- Tests (ROBUST-76). Check which routes count either side of the threshold
  and compare the delay with a direct measurement at every half sample.

## Done

- [x] **ROBUST-76 — Count the same feeds for delay and Bypass in any input order.**
  1 January 2027, PR #989
  ([plug-in contract](../docs/develop/plugin-contract.md#report-filter-delay)).
