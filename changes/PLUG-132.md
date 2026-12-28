<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-132

## Fixed

- Plug-ins on macOS and Windows (PLUG-132): in Response, a long name beside
  the plot, such as "Front left, all frequencies" with **Show Bands**, was
  cut off in the middle of a letter, however wide the window. A wide window
  now shows it whole, and one too small for it ends the name in an ellipsis.

## For contributors

- PLUG-132: `end_label_room()` gives both windows the names' room, and
  `curve_names()` in `vst3.editor` reads the drawn plot on macOS and Windows.

## Done

- [x] **PLUG-132 — Whole curve names beside the plot.** 28 December 2026.
