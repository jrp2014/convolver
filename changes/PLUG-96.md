<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-96

## Changed

- Auto-Reload checks for changes to filter files in the background
  while the plug-in window is open. The first check can detect an edit
  made during or just after loading, and it notices an edit or a
  replacement that keeps the file's size and modification time (PLUG-96).

## Done

- [x] **PLUG-96 — Keep periodic file checks off the window thread.**
  12 December 2026 ([plug-in window](../docs/use/plugin-window.md)).
