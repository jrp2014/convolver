<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-41

## For contributors

- The Windows editor shares scroll commands between axes and tooltip
  setup across messages. Its four source files use one Windows target
  header. The Mac header describes the current order of the controls
  (ROBUST-41).

## Done

- [x] **ROBUST-41 — Consolidate editor message handling and SDK setup.**
  26 December 2026 ([Windows editor](../plugins/vst3/editor_win.cpp),
  [Mac view](../plugins/editor/mac/diagnostic_view.h)).
