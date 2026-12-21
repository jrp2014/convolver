<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-2

## Added

- Plug-in windows (EDGE-2): the window can be made wider and taller where
  the host lets a plug-in window be resized, from 560 points wide up to
  1,600. The plot takes the extra room, and in a window 760 points wide
  or wider, where the line has room, **Show Cursor** and **Copy Data** sit
  beside **Plot shows** instead of under **Plot options**. The window opens at the size it was
  last given. See [the plug-in window](../docs/use/plugin-window.md).

## For contributors

- Window model (EDGE-2): `fit_height()` shares out the height a window is
  given between the plot and the parts that scroll, and `window_width()`
  keeps a width within 560 to 1,600, and `layout::options_beside_width`
  is the width from which the controls may stand beside Plot shows; both
  windows use them, and
  `native.window_model` checks them. `vst3.editor` (macOS and Windows)
  resizes the window and checks the plot, the options' places, the least
  size and the size remembered; `au.editor` checks the view following its
  host's window.
