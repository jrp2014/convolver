<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-96

## Changed

- Auto-Reload checks for changes to filter files in the background
  while the plug-in window is open. The first check can detect an edit
  made during or just after loading, and it notices a file replaced by
  another of the same size and modification time (PLUG-96).

## Done

- [x] **PLUG-96 — Keep periodic file checks off the window thread.**
  12 December 2026 ([plug-in window](../docs/use/plugin-window.md)).

## Decisions: Plug-in behaviour

- **13 December 2026.** Auto-Reload notices an edit that keeps a file's
  size and modification time through the file's identity (volume and
  file number), read with the size and time, not through the system's
  file notifications (#637, closed) and not through the change time:
  a permissions or tag change alone does not reload the filter, and an
  in-place rewrite that sets its old size and time back needs Reload. See
  the [plug-in window](../docs/use/plugin-window.md).
