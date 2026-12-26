<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-4-cnvs7

## For contributors

- Saved state (EDGE-4, EDGE-20, EDGE-12): the codec for
  [version 7](../docs/develop/plugin-state-format.md#version-7), which holds
  a bank of filters, output settings, **Never play unfiltered sound** and
  samples packed as 16-bit or 24-bit integers. No plug-in reads or writes it
  yet, so projects and presets are unchanged, and a version 7 state is still
  refused as newer.
