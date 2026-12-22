<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-111

## Changed

- Plug-ins (PLUG-111): in the macOS and Windows windows, **Plot options**
  in Response is a pull-down menu at the end of the Plot shows line, at
  every window width and in every view. It holds **Smoothing** (a submenu,
  named with the smoothing chosen), **Show Cursor**, **Show Paths** and
  **Copy Data**, greyed where they do not apply to the view, and opens
  over the window, so nothing moves and nothing needs scrolling to find.
  The Frequency view now says its smoothing under the plot, such as
  "Smoothing: 1/6 octave.", and after Copy Data the button reads Copied
  for two seconds. Space or Return opens it, in REAPER too, and VoiceOver
  and Narrator read it as a menu button and say whether the data was
  copied. Show Cursor and Copy Data no longer stand on the Plot
  shows line from 760 points, and whether Plot options was open is no
  longer remembered. See
  [Convolver's window](../docs/use/plugin-window.md).

## For contributors

- Plug-in windows (PLUG-111): `plot_menu()`, `plot_options_shown()` and
  `smoothing_title()` in `portable/response_view.hpp` decide the menu's
  items for both windows; `layout::options_beside_width` and
  `ResponsePreferences::options` are gone (a saved `options=` line is
  read as an unknown one). The Windows menu's commands are
  `win::PlotCommand`, also taken as `WM_COMMAND`. `vst3.editor` opens
  the menu itself on both systems. The macOS Routing table no longer adds
  columns to a table that has shown rows, which made AppKit raise an
  exception when Routing was shown a second time or resized; no release
  had that table. The design is archived
  as [Plot options as a pull-down menu](../docs/archive/plans/2026-12-22-plot-options-menu.md).

## Done

- [x] **PLUG-111 — Make Plot options a pull-down menu.** 22 December 2026,
  PR #781 ([window](../docs/use/plugin-window.md)).

## Decisions: Plug-in behaviour

- **22 December 2026.** Plot options becomes a pull-down menu: "Keep all
  four controls in the menu at every width, remove the 760-wide special
  case and remembered open row, and keep Technical details foldable.
  Consistent placement across window sizes makes the controls easier to
  find and simplifies the layout." The four are Smoothing, Show Cursor,
  Show Paths and Copy Data. The alternative was to keep some of them on the
  Plot shows line from 760 wide. jrp then agreed to the design's five
  recommendations: an item that does not apply to the view is greyed, not
  left out; Smoothing is a submenu named with its choice; the Frequency
  view names its smoothing under the plot; Show Cursor stays two clicks,
  with no key of its own; and PLUG-113's level bar fix goes in the same
  pull request, in its own commit. See the
  [design](../docs/archive/plans/2026-12-22-plot-options-menu.md#choices).
