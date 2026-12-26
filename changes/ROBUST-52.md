<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-52

## For contributors

- The Audio Unit and the macOS window lose repeated steps, checks for things
  that cannot happen and code nothing used (ROBUST-52): the Audio Unit lists
  once which properties it tells the host about from the main thread, and the
  window's two source files share their helpers for styled text, VoiceOver
  announcements, straight lines and disclosure triangles
  (`plugins/editor/mac/view_layout.h`). Nothing the window shows or a host
  sees changes.

## Done

- [x] **ROBUST-52 — Remove dead and repeated code in the Audio Unit and the
  macOS window.** 26 December 2026, from the codebase audit of v1.4.82
  ([adapter contract](../docs/develop/plugin-contract.md)).
