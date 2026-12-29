<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-135

## Added

- Presets (PLUG-135): `convolver-preset --whole-list LIST.txt OUT.vstpreset`
  keeps every entry of a [list](../docs/use/plugin-filters.md#configuration-lists) in a VST3 or
  Audio Unit preset, as saving a preset in the plug-in does, so the preset
  plays the entry that suits the track: one preset where there was one for
  each sample rate and speaker layout. Without the option a preset still
  holds one filter, the list's first unless you choose another. An LV2
  preset cannot hold a list, and the tool says so. See
  [presets](../docs/use/presets.md).

## Fixed

- Packages (PLUG-135): the first-use example's `first-use-formats.vstpreset`
  plays the filter for the track's sample rate and speakers, stereo at
  96 kHz, stereo at 48 kHz or the crossover to six outputs. It held only
  the list's first, for stereo at 96 kHz, though the notes for 1.2.7 said
  that it held the whole list, so at any other rate it was refused. Your
  projects are not changed; load the new preset to have the others.

## Done

- [x] **PLUG-135 — A preset that keeps the whole list.** 29 December 2026,
  PR #957 ([presets](../docs/use/presets.md)).
