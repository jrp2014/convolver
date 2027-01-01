<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-140

## Fixed

- Plug-ins (PLUG-140). If the host resets playback while a
  [blind comparison](../docs/use/compare-two-filters.md#3-choose-without-knowing-which-is-which)
  is being prepared, the previous filter no longer plays briefly and
  gives away the draw.

## Done

- [x] **PLUG-140 — Keep a blind round silent across a host reset.**
  1 January 2027, PR #993
  ([plug-in contract](../docs/develop/plugin-contract.md#comparing-from-the-window)).
