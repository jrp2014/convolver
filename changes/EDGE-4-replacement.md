<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-4, replacing a filter

## Changed

- Changing filters while audio plays (EDGE-4): the sound no longer drops out.
  The old filter plays on until the new one has heard the music it depends
  on, for as long as the new filter lasts and at most 3 seconds, and then
  they crossfade. Before, the new filter faded in at once with nothing to
  play from: a linear-phase filter of 65,536 taps was silent for about 740 ms
  and a room correction dropped by 46 dB. This holds for Choose Filter,
  Reload, Auto-Reload and presets, in every format. The Convolver log says
  when the new filter plays. See
  [replacing a filter](../docs/use/plugin-filters.md#replacing-a-filter).

## For contributors

- `HostProcessor` (EDGE-4): a replacement waits for the new filter's tail;
  `waiting_frames()` and `HostMeters::waiting` say how long is left, and
  `HostPlayback` carries the settings that came with a filter
  ([replacement and threads](../docs/develop/plugin-contract.md#replacement-and-threads)).
