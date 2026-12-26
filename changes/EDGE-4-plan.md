<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-4-plan

## For contributors

- Plans (EDGE-4, VST3-2, EDGE-12): the
  [filter banks plan](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#phased-delivery)
  covers what remains: two filters running together, so that a switch
  leaves no hole in the sound, then blind comparison, then up to eight
  filters and the host's controls, with
  [version 7 of the saved state](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#version-7-byte-by-byte)
  set out byte by byte.

## Decisions: Direction

- **26 December 2026.** Filter banks arrive in this order: two filters
  compared completely, then blind comparison, then up to eight slots with
  host switching. Both filters run all the time, so a switch leaves no hole
  in the sound. **No filter** may be one side wherever unfiltered playback
  is safe, never for a crossover, which replaces the 12 December 2026 rule
  that Bypass is never offered. **Match timing** is offered when two filters
  differ by 1 ms or more and is always on in a blind comparison. **Match
  levels** starts on when a second filter is added, which replaces "off by
  default", attenuates to the quieter filter and shows both adjustments. See
  the [filter banks plan](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#jrps-decisions).

## Decisions: Plug-in behaviour

- **26 December 2026.** When a comparison ends, the filter kept stays at the
  level just heard: any reduction that matching gave it moves into Gain, the
  window says so and it can be undone, and nothing gets louder suddenly.
  Comparing leaves Auto-Reload running, with Before fixed and Now following
  each save; only a blind comparison pauses it. Blind rounds repeat, each
  drawn independently, with **I Prefer This One**, **No Preference** and
  **Again**, and are counted until Reveal, for the session only. A filter
  that replaces one during playback warms up first while the old one plays
  on, for its tail or 3 seconds, whichever is shorter; the window shows that
  it is pending, and the newest of several requests wins. See the
  [filter banks plan](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#jrps-decisions).

## Decisions: Identities and file formats

- **26 December 2026.** Version 7 of the saved state (CNVS 7) holds filter
  banks, output settings, **Never play unfiltered sound** and 16-bit and
  24-bit samples together. It is written only by a state that needs it, and
  1.4.99 and earlier refuse such a state and play silence. What **Match
  levels** adds is worked out from the saved loudness and the settings in
  force, before the first block. A state that does not record output settings
  or the protection box leaves the instance's own as they are. The 64 MiB
  limit stays and counts everything the instance would save. LV2's
  `filter_slot` port starts at **As saved**, then A to H. Its compatibility
  tests pass before anything that writes it ships. See
  [version 7, byte by byte](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#version-7-byte-by-byte).
