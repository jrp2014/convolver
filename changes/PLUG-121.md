<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-121

## For contributors

- Windows window (PLUG-121): `Editor::arrange()` is split into its parts
  with no change in behaviour. `measure_layout()` measures what every pass
  shares, `lay()` is one pass, and a function for each area lays it out
  from its top and returns where it ends: `lay_top_line()`,
  `lay_body_top()` (the description, the bar and the problem),
  `lay_response()`, `lay_speakers()`, `lay_details()` and
  `lay_playback()`. `arrange()` itself is now the frame: it shares out the
  height between passes (`frame_layout()`) and places the panes. In
  `vst3.editor`'s usability check (every state, size and scale it
  visits), all 261 snapshots (145 of every control's position, 116
  pictures of the window up to 1280 pixels wide) were byte for byte the
  same before and after under Wine.

## Done

- [x] **PLUG-121 — The Windows layout in parts.** 24 December 2026
  ([the Windows window](../docs/develop/plugin-contract.md#format-notes)).
