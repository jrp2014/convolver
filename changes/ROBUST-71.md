<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-71

## Fixed

- Plug-ins (ROBUST-71). Choosing an aligned copy keeps the original playing
  when [Width would change the sound](../docs/use/line-up-speakers.md#4-take-the-alignment-to-another-program)
  or the copy would start matching loudness.
  In the window, [Match loudness](../docs/use/plugin-settings.md#match-loudness)
  stays on if clearing it would raise the level at minimum Gain. At maximum
  Gain the window reports the drop in level.
- Plug-ins (ROBUST-71). The [crossover guide](../docs/use/crossovers-and-bypass.md#stay-safe)
  explains how to keep bass out of the tweeter when the protection switch is
  unavailable. Leave Width and Mix at 100% and Bypass off.
- LV2 (ROBUST-71). The metadata for all 15 layouts now declares the project
  type required for the maintainer field.

## Changed

- Guide (ROBUST-71). [First sound](../docs/use/first-sound-in-a-host.md)
  shows how to start on each system. New pictures show the window,
  comparison, Reverb, output settings and sample-rate messages.

## Done

- [x] **ROBUST-71 — Protect playback levels and correct the release guide.**
  31 December 2026, PR #982 ([settings](../docs/use/plugin-settings.md#match-loudness)).

## Host look

- ROBUST-71: With monitoring muted, choose a loud stereo reverb in REAPER.
  Tick Match loudness and check that it turns the filter down. Set Gain to
  −100 dB and try to clear Match loudness. Does the box stay ticked with
  a note under Gain explaining why?
