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
