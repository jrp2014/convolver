<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-22

## Fixed

- Plug-in window (ROBUST-22): Auto-Reload While Window Is Open reloads an
  edited `.cfg` or list even when a file it named before has gone, and then
  watches the files it names now. Before, a `.cfg` edited to name another
  IR, with the old IR then removed, was never reloaded, nor were any later
  edits, until Reload was pressed. A file that has gone, with nothing else
  changed, still leaves the playing filter alone, and a reload that fails
  keeps it playing. Found by an outside review on 13 December 2026. See the
  [plug-in window](../docs/use/plugin-window.md).

## Done

- [x] **ROBUST-22 — Let Auto-Reload follow an edited `.cfg` whose old IR
  has gone.** 13 December 2026
  ([plug-in window](../docs/use/plugin-window.md)).
