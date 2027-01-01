<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-75

## Fixed

- Plug-ins (ROBUST-75). [Report filter delay](../docs/use/plugin-settings.md#report-filter-delay)
  could tell the host a delay one sample off, or none, for some linear-phase
  filters with several routes. The order of the routes and nearly silent ones
  could change the answer. Now neither does, and no search is cut short.

## For contributors

- Tests (ROBUST-75). Check that the delay stays the same when channels and
  paths are reordered, paths are split, delays are written as silence, and
  quiet routes are added.

## Done

- [x] **ROBUST-75 — Find a filter's delay whatever the order of its routes.**
  1 January 2027, PR #PRNUM
  ([plug-in contract](../docs/develop/plugin-contract.md#report-filter-delay)).
