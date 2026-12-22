<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-2

## Added

- Plug-in windows (EDGE-2): the window can be made wider and taller where
  the host lets a plug-in window be resized, from 560 points wide with no
  widest. The plot, the Routing table and file names take the extra
  width; messages, notes and Technical details stay as wide as in the
  smallest window (lines of about 75 characters), and the Gain, Mix and
  Latency rows keep their controls together, so a wider window is never harder to read. In a window 760
  points wide or wider, where the line has room, **Show Cursor** and
  **Copy Data** sit beside **Plot shows** instead of under **Plot
  options**. The window opens at the size it was last given. See [the
  plug-in window](../docs/use/plugin-window.md#opening-the-window).

## For contributors

- Window model (EDGE-2): `fit_height()` shares out the height a window is
  given between the plot and the parts that scroll; `window_width()`
  keeps a width no less than 560; `reading_width()` keeps prose and the
  settings' rows to about `layout::line_characters` (75) a line; and
  `layout::options_beside_width` is the width from which the controls may
  stand beside Plot shows. Both windows use them, and
  `native.window_model` checks them. `vst3.editor` (macOS and Windows)
  resizes the window and checks the plot, the options' places, the least
  size, the size remembered, and at laptop, desktop and ultrawide widths
  (1,280, 1,920 and 3,440) that prose, the Gain row and the buttons keep
  a readable size and nothing leaves the window; `au.editor` checks the view following its
  host's window.

## Decisions: Plug-in behaviour

- **21 December 2026.** The plug-in window has no widest width: "readability
  the constraint on the contents, and available screen space the
  constraint on the window". The Response plot uses all the width; the
  Routing and speaker tables widen their columns where useful; Technical
  details and error messages keep to about 70 to 80 characters a line;
  file names and paths use the width to cut less; Gain, Mix and Latency
  keep their labels, controls and values together; buttons keep their
  natural size. The 560-point least width stays, and the 1,600 points of
  the plan's test range is not a limit. Acceptance: making the window
  wider never makes it harder to read or operate, tested at laptop,
  desktop and ultrawide sizes on macOS and Windows. See [the plug-in
  window](../docs/use/plugin-window.md#opening-the-window).
