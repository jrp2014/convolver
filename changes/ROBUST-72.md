<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-72

## Fixed

- Plug-ins (ROBUST-72). In a [blind test](../docs/use/compare-two-filters.md#3-choose-without-knowing-which-is-which),
  switching sides could give the change away by extending the pause in
  hosts that process long blocks of audio.
- Plug-ins (ROBUST-72). An overflowing filter could interrupt the dry
  signal at 0% Mix or reset its replacement as the crossfade ended.

## For contributors

- Plug-ins (ROBUST-72). Gain, Mix and Width share one ramp implementation.
  Playback, diagnostics and alignment check Width against the same channel
  layout. Slot changes keep the mapping and permissions in one atomic word.

## Done

- [x] **ROBUST-72 — Keep playback transitions consistent across callback sizes.**
  1 January 2027, PR #984 ([plug-in contract](../docs/develop/plugin-contract.md)).
