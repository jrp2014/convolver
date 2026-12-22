<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-110

## Changed

- Plug-in window (PLUG-110): the window keeps its size once it opens: only
  you or the host resize it, and nothing it shows makes it grow, shrink or
  move a control under the pointer. The top line and Bypass stay at the
  top with the Show bar right under them, Gain, Gain mode, Mix and Latency
  at the bottom, and Response, Speakers or Details scrolls between them,
  each keeping its place. The notes under Gain and Mix and beside Latency
  always show whole, in room kept for them, as the cursor's readout under
  the plot has. On Windows, the mouse wheel over Gain, Mix, Gain mode or
  Latency scrolls the window unless that control has the focus. It opens
  at the size you last gave it, or 560 × 640. On macOS the cursor's
  readout goes when the focus leaves the plot, unless **Show Cursor** is
  on. See
  [opening the window](../docs/use/plugin-window.md#opening-the-window).

## For contributors

- Plug-in windows (PLUG-110): `frame_layout()`, `least_height()`,
  `opening_size()`, `top_line_fit()`, `explanation_heights()` and
  `kept_message()` in `portable/window_model.hpp` replace `fit_height()`
  and the layout decisions each window made for itself; the Windows panes
  scroll by moving a sheet that holds their controls, as macOS scroll
  views do, instead of laying the window out again; neither VST3 view
  calls `IPlugFrame::resizeView` after opening for anything it shows. On
  Windows a change of display scale (the system's or the host's, never the
  content's) still asks once for the same size in units at the new scale,
  as the VST3 SDK asks of a view that takes `setContentScaleFactor`. The macOS and Windows
  editor tests check that the frame and every playback control stay put
  through loads, refusals, workspaces, disclosures and Gain modes, and that
  a forced short window keeps everything reachable.

## Decisions: Plug-in behaviour

- **22 December 2026.** After the independent review of #772, jrp agreed
  to its four design improvements ("yes, please go for the design
  improvements"): the workspace bar stays still when a problem appears or
  clears; the notes under Gain and Mix (and beside Latency) take one line
  (undone the same day, below); the Windows panes scroll by moving a content window, as macOS
  does; and which parts of the top line give way, how the least height is
  composed and what of a message stays in view are decided once, in the
  shared model. Where the bar goes was not jrp's choice: the bar now sits
  right under the top line (top line, bar, problem, description,
  workspace, playback), which jrp can still change. Giving the
  explanation's height up first made it follow the workspace's content,
  so opening a disclosure moved it under the pointer: the height is now
  shared out only when the size, the problem or the workspace changes,
  and a change inside the workspace scrolls it instead. The problem's
  explanation still gives up height before the plot, as the plan says;
  that order was also settled without jrp, who can change it.
- **22 December 2026.** The notes under Gain and Mix and beside Latency
  keep slots as tall as the longest note, and wrap in full: one line each
  cut "bypass plays silence" from every Mix note at 560 wide.
  "Readability and stability justify the extra 25–30 points. A warning
  that bypass plays silence is important enough to warrant permanent
  space whenever applicable" (jrp). Every note is tested at the least
  width on macOS and Windows.
- **22 December 2026 (a proposal, settled without jrp, who can change
  it).** Plot options becomes a pull-down menu later, as PLUG-111 in
  [TODO](../TODO.md), not in this change: when the plot fills its room,
  the row Plot options opens lies below what the window shows, and a menu
  opens nothing in the window. The alternatives were to leave it, or to
  put the options above the plot.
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
