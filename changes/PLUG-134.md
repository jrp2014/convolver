<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-134

## Fixed

- Plug-ins (PLUG-134): in a low window the Response plot shows whole. At
  560 by 420 its lower edge was cut and faded, with the frequencies and
  the lowest level under it, on macOS and Windows. The plot now gives up
  height to stay clear of the edge, and where the levels beside it would
  touch, every second or third is written. See
  [the window](../docs/use/plugin-window.md).

## Done

- [x] **PLUG-134 — The plot whole in a low window.** 29 December 2026,
  PR #957 ([the window](../docs/use/plugin-window.md)).
