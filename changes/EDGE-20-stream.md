<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-20, output settings in convolver-stream

## For contributors

- `convolver-stream` (EDGE-20, EDGE-21): its control channel and its browser
  page set each output's trim, delay, polarity, mute and solo and **Never
  play unfiltered sound**, together at one block and with a new filter when
  one is loaded
  ([protocol](../docs/develop/build.md#live-pcm-and-local-control)).
