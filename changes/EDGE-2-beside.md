<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-2, Speakers beside Response

## Added

- The plug-in window on macOS and Windows (EDGE-2): **Speakers beside
  Response**, a check box at the end of the **Show** bar in a window wide
  enough for both, keeps the levels and each speaker's settings next to the
  plot. A speaker chosen in one is chosen in the other, and the next window
  remembers the box. See
  [Speakers beside Response](../docs/use/plugin-window.md#speakers-beside-response).
- Response in the plug-in window on macOS and Windows (EDGE-2): a plot wider
  than about 700 points marks the other speakers' largest boost and cut too,
  and lists the trim, delay and polarity set for each speaker. See
  [the window](../docs/use/plugin-window.md#what-the-window-shows).

## For contributors

- Tests (EDGE-2): `au.editor` takes the window through sizes of the host's own,
  across the width where Speakers fits beside Response, and checks that the
  view never answers with a size of its own.
