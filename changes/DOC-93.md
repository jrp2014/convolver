<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-93

## Fixed

- Guides (DOC-93): the 12 December 2026 review of the user guides found
  statements the code contradicts, now corrected. A kept filter that does
  not fit (Mismatch) is silent in bypass and at any Mix on every page
  ([how the plug-ins behave](../docs/use/plugins.md)); a configuration list
  with no entry for the host is kept or refused exactly as a single filter
  that does not fit, also when chosen before the host plays
  ([when a filter does not fit](../docs/use/plugin-filters.md#when-a-filter-does-not-fit),
  [Audacity](../docs/use/audacity.md)); a preset from the host's preset menu
  replaces the playing filter and plays silence until it fits, so the stereo
  walkthrough's step 5 now chooses files during playback and says what a
  preset does ([check a stereo filter](../docs/use/check-a-stereo-filter.md#5-choose-a-filter-that-does-not-fit)).
  Also: the example reverbs under **Try an Example**; Equalizer APO's exact
  sample-rate match and a `.cfg` for a true-stereo IR file, which otherwise
  silences a stereo device ([Equalizer APO](../docs/use/equalizer-apo.md#a-true-stereo-ir-on-a-stereo-device));
  two paths, not one, for a mono IR file on both channels, and a delay
  example that is truncated ([configuration](../docs/use/configuration.md));
  which dither options float output refuses, and 2.9 dB at 22.05 kHz
  ([output formats](../docs/use/command-line-formats.md));
  `--gain-db no-clip` and `auto` described as what they are
  ([your first filter](../docs/use/first-filter.md)); the silence of a
  filter with no gain figure ([settings](../docs/use/plugin-settings.md#settings));
  the full Gain mode names on the first pages; and stale strings (an output
  count no plug-in reaches, the old Audio section name, a 256-frame default
  latency, `--block-size` with `--tune-fft`, a broken step reference).

## Done

- [x] **DOC-93 — Correct the user guides where the code contradicts them.**
  12 December 2026 ([how the plug-ins behave](../docs/use/plugins.md),
  [when a filter does not fit](../docs/use/plugin-filters.md#when-a-filter-does-not-fit)).
