<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-20

## Added

- The plug-in window on macOS and Windows (EDGE-20): Speakers shows the peak of
  the sound coming into Convolver, and warns when it is over full scale before
  the filter, or only reaches it and may already be clipped. When both the
  input and an output are over, the advice is to lower the level coming in, not
  the Gain. **Copy Diagnostics** has the figure too. See
  [the input's peak](../docs/use/plugin-window.md#input-peak).

## For contributors

- EDGE-20: `HostMeters::inputs` holds each input's peak and its samples at full
  scale, and the encoding of the meters is 5.

## Done

- [x] **EDGE-20 — An Outputs panel: mute, solo, trim, delay, polarity and
  meters.** 28 December 2026, PRs #901, #913, #918 and #943: each output's
  controls, level and peak, **Never play unfiltered sound**, **Save Aligned
  Copy…** and the input's peak, in the macOS and Windows windows; the settings
  in words in the Linux window, whose full panel is parked as EDGE-28
  ([line up speakers](../docs/use/line-up-speakers.md)).
