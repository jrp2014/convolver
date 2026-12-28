<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-4, the Linux window

## Added

- Plug-in window on Linux (EDGE-4): compare two filters by ear, as on macOS
  and Windows. The new arrow beside **Choose Filter…** adds a second filter, or
  **No filter**; two rows then show both, with a **Play** button, **Match
  levels** and **Match timing**, and the menu renames, marks and removes one.
  The window opens 560 by 540, 40 taller than before. See
  [compare two filters by ear](../docs/use/compare-two-filters.md).

## For contributors

- EDGE-4: the messages between the Linux plug-in and its window programs are
  version 7. The summary carries the two filters' rows and the filter menu.
  Each control has an act, an encoded `ComparisonEdit` that the program sends
  back unread (`Kind::act`), and `Kind::load_beside` loads a file to compare
  with. `window::Asking` keeps Clear Matching's question too
  ([the plan](../docs/project/plans/2026-12-22-linux-plugin-window.md#the-two-filters-in-the-small-window)).
- EDGE-4: `window.face.*` compares two filters in each window program with the
  mouse and the keyboard, and `vst3.editor` on Linux works the same against the
  real plug-in, with late and malformed acts.
