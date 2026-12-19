<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-4

## For contributors

- Filter comparison (EDGE-4) has a private processor for preparing
  corrections, matching their wet levels by attenuation and switching
  with a crossfade. The plug-ins do not offer these controls yet.
- Engine delay lines now reset in constant time per channel. A prepared
  comparison limits the other buffers cleared at a switch.

## Decisions: Plug-in behaviour

- **19 December 2026.** For prepared filter comparisons (EDGE-4), keep
  the playing filter at full level while the incoming one builds up its
  history. A deterministic wait is acceptable, a gap in the music is not.
  Set the wait at preparation, independently of callback size and machine
  load, then crossfade over 5.33 ms. Test delayed impulses, linear-phase
  corrections and rapid switches
  ([filter banks plan](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#what-switching-sounds-like)).
