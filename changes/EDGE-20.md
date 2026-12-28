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
