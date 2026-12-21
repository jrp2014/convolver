<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-110

## Decisions: Plug-in behaviour

- **21 December 2026.** The plug-in window's frame is stable: "Once
  opened, the plug-in window changes size only when the user or host
  resizes it. Changes to its contents never change its external
  dimensions." The top and playback stay where they are, the workspace
  takes the height between them and scrolls inside it, errors stay
  salient (the explanation may collapse, but what was refused and what
  still plays stay in view), readability governs the layout, and space a
  warning or a disclosure gives back goes to the workspace. The window's
  size becomes an input to its layout. Refinements the same evening: the
  window opens at the size the user last chose, or 560 × 640; the least
  height is measured from the native controls and never from what is
  showing; playback reserves its notes' slots ("a little whitespace is
  preferable to moving controls"); no button to collapse the
  explanation, which keeps the refused file, what still plays and the
  fix in view; the workspace bar stays put and the workspace scrolls,
  avoiding nested scrolling and keeping each workspace's scroll position
  and focus; a host that forces the window smaller keeps everything
  reachable and Bypass in view. "Nothing moves under the user's pointer
  unless the user deliberately moves or resizes it." See the
  [layout policy](../docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#layout-policy).
- **21 December 2026.** The windows keep native AppKit and Win32 controls
  with a layout policy in shared C++, a separate decision from the stable
  frame: first remove the decisions the two windows duplicate, each system
  measuring and drawing its own controls. A custom vector interface is too
  much accessibility work; a WebView is worth a prototype only if demand
  for a Linux window justifies it; a separate inspector may suit advanced
  offline analysis.
