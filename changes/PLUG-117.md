<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-117

## For contributors

- Plug-in window (PLUG-117): `frame_change()` in `portable/window_model`
  names the kind of change since the last layout (a display update, a
  choice above the plot, content, a workspace, a resize) from what the
  layout was made for (`FrameKey`), and `keeps_layout()` says which keep
  it. Both windows decide whether to keep their layout through it, in
  place of each one's own flags; what they lay out is unchanged.

## Done

- [x] **PLUG-117 — Four kinds of change, each with its own effect.**
  24 December 2026
  ([plug-in contract](../docs/develop/plugin-contract.md#format-notes)).
