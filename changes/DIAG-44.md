<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-44

## Changed

- Plug-in window (DIAG-44): after a failed replacement, **Could not load**
  names the choice and **Still playing** names the active filter. Folders
  distinguish files with the same name. For a list you also see which entry
  plays and which list it comes from. See [what the window shows](../docs/use/plugin-window.md#what-the-window-shows).

## Done

- [x] **DIAG-44 — Tell a refused file apart from the filter that keeps
  playing.** 19 December 2026, PR #709 ([plug-in window](../docs/use/plugin-window.md#what-the-window-shows)).

## Decisions: Diagnostics

- **19 December 2026.** After the 1.4.14 Mac smoke test, jrp chose separate
  “Could not load” and “Still playing” lines in the plug-in window. Show
  enough of the folders to identify each file. When a list plays, name
  the entry and its list. Keep full paths in Technical details.
