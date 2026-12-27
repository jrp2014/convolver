<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-4-cnvs7

## For contributors

- Saved state (EDGE-4, EDGE-20, EDGE-12): the codec for
  [version 7](../docs/develop/plugin-state-format.md#version-7), which holds
  a bank of filters, output settings, **Never play unfiltered sound** and
  samples packed as 16-bit or 24-bit integers. The plug-ins read and write
  its output settings and that box; a state that holds a
  bank is still refused as newer, and one with neither keeps its older
  version.
