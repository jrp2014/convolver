<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-44

## For contributors

- The Windows VST3 editor uses one Gain mode reading for the controls and
  their note. The editor and plot share UTF-8 conversion, and sliders and
  menu buttons share screen reader setup. The window tests reuse the steps
  for choosing views and waiting for Response (ROBUST-44).

## Done

- [x] **ROBUST-44 — Simplify the Windows editor and its window tests.**
  26 December 2026 ([editor](../plugins/vst3/editor_win.cpp),
  [window tests](../tests/vst3/editor_win_tests.cpp)).
