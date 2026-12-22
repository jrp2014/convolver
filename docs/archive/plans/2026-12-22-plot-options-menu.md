<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Plot options as a pull-down menu

> **Archived 22 December 2026 as done.** PR #781 built the menu on macOS
> and Windows, with jrp's five choices below and the PLUG-113 level bar
> fix. The [window guide](../../use/plugin-window.md) and the
> [adapter contract](../../develop/plugin-contract.md) describe it now.

For jrp, who settled the choices below, and for whoever built
PLUG-111. It describes the Response workspace's
**Plot options** as a pull-down menu in the macOS and Windows plug-in
windows, checked against `main` at 787a353 (22 December 2026). It changes no
code.

**In short:** **Plot options ▾** stands at the end of the **Plot shows**
line at every window width and in every view. It opens a menu with
**Smoothing**, **Show Cursor**, **Show Paths** and **Copy Data**. The menu
opens over the window, so nothing in the window moves and the user never
scrolls to find an option. The row that Plot options opens today goes,
with the 760-wide arrangement and the remembered open row. The shared
layout's held heights stay, because the other disclosures still need them.
jrp agreed to the five recommended choices on 22 December 2026:
[choices](#choices).

Contents: [jrp's decision](#jrps-decision) · [today](#today) ·
[the menu](#the-menu) · [keyboard and screen readers](#keyboard-and-screen-readers) ·
[what goes](#what-goes) · [what stays](#what-stays) ·
[tests and documentation](#tests-and-documentation) ·
[choices](#choices) · [steps](#steps)

## jrp's decision

On 22 December 2026 jrp chose the first of the options the PLUG-111 item
offered: "Keep all four controls in the menu at every width, remove the
760-wide special case and remembered open row, and keep Technical details
foldable. Consistent placement across window sizes makes the controls
easier to find and simplifies the layout."

## Today

- **▸ Plot options** (a disclosure triangle on macOS, a **Show plot
  options** check box on Windows) stands at the end of the Plot shows line,
  under the plot and the cursor's line. It opens a row under that line with
  **Smoothing:** (Frequency only), **Show Cursor**, **Show Paths**
  (Frequency, with several paths to a speaker) and **Copy Data**.
- From 760 wide, where the line has room, Show Cursor and Copy Data move
  onto the Plot shows line, and Plot options appears only in Frequency
  (`layout::options_beside_width`, `placeOptions` and `optionsBeside` on
  macOS, `options_beside_` on Windows).
- Whether the row is open is remembered for the next window (`options=` in
  `response-view.txt`, `ResponsePreferences::options`).
- Since the plot fills its room (PLUG-110), the opened row lies below what
  the window shows, so the user scrolls to find what they opened.

## The menu

The button reads **Plot options** with the system's pull-down arrow: on
macOS a small pull-down `NSPopUpButton`, as **Choose Filter** is; on
Windows a button that drops a `TrackPopupMenu` below itself, as Choose
Filter's arrow does. It stands where the toggle stands now, at the end of
the Plot shows line, at every width and in every view, and is hidden with
the Plot shows line when the workspace shows a message instead of a plot.

```text
Plot shows: [Effective response ▾]                [Plot options ▾]
                                     ┌────────────────────────────┐
                                     │ Smoothing: 1/6 octave    ▸ │
                                     │ ✓ Show Cursor              │
                                     │   Show Paths               │
                                     │ ────────────────────────── │
                                     │   Copy Data                │
                                     └────────────────────────────┘
```

| Item | Kind | Available | What it does |
| --- | --- | --- | --- |
| **Smoothing** | A submenu: None, 1/24 octave, 1/6 octave, 1/3 octave, the chosen one ticked ([choice 2](#choices)) | Frequency | As now |
| **Show Cursor** | Ticked when on | Every view but Routing | As now: the cursor's line keeps its room, so nothing moves |
| **Show Paths** | Ticked when on | Frequency, when the filter has several paths to a speaker | As now |
| **Copy Data** | An action, after a separator | Whenever a plot or the routing table is shown | As now |

What the menu offers is decided once, in shared C++: a function beside
`response_content()` returns each item's name, tick and availability for
the content and preferences, and each window draws those items in its own
menu. That keeps the two windows' menus the same and lets the native tests
check the items without opening a menu. An item that is not available is
greyed ([choice 1](#choices)).

Choosing an item changes the same preference the row's control changes
now, and the plot redraws as it does now. Opening, choosing and closing the
menu change no height in the window: the row's room goes back to the plot
for good.

## Keyboard and screen readers

- **Keys.** Tab reaches Plot options once, where today it reaches up to
  four controls. Space or Return opens the menu; the arrows, Return and Escape work inside it, as in any menu. In REAPER,
  Space reaches the focused button only through VST3-47's key forwarding
  (#780): the Windows `uses_key` and macOS `takeHostKey` paths have to pass
  Space and Return to this button as they do to Choose Filter. Windows runs
  the menu in a modal loop, so the window holds a reference and counts
  `modal_` around it, as Choose Filter does.
- **Names.** VoiceOver and Narrator read "Plot options" as a menu button
  (pop-up button, or split button with no split on Windows), and each item
  with its state: "Show Cursor, checked", "Smoothing: 1/6 octave, submenu",
  a greyed item as unavailable. The build checks both readers in the
  windows' accessibility tests, and Narrator in REAPER in the release smoke.
  As built: Choose Filter itself takes Space alone. On Windows the button's
  own UI Automation element is a "menu button" that says whether its menu
  is open, and Copy Data's answer is announced, as on macOS. The Windows
  test opens the menu with each key and reads the button and the items as a
  screen reader does; the macOS tests open it with each key and check the
  button's name and role, and the items' ticks and greying.
- **Tab order.** Plot shows, then Plot options, then what follows under
  the plot. The Windows window's two Tab orders for the two arrangements
  become one.

## What goes

- `layout::options_beside_width` and its comment.
- macOS (`plugins/editor/mac/response_workspace.mm`): the options row
  (`optionsRow_`, `smoothingRow_`), the disclosure and its caption,
  `placeOptions`, `optionsBeside`, `beside_`, `placed_` and `relayout_`,
  which exists only to place the options again after a width change.
  `_smoothingMenu`, `_cursorButton`, `_pathsButton` and `_dataCopyButton`
  become menu items.
- Windows (`plugins/vst3/editor_win.cpp`): the **Show plot options** check
  box, the row's controls (`r_.smoothing_label`, `r_.smoothing`,
  `r_.cursor_toggle`, `r_.paths`, `r_.copy`), `options_beside_`, the two
  Tab orders and the row's part of the layout.
- `ResponsePreferences::options` and its `options=` line. Reading still
  works both ways: a new window ignores an old file's `options=` line (an
  unknown line keeps its default), and an older window reading a new file
  finds none and keeps the row closed.
- The window guide's paragraph on the 760-wide arrangement.

## What stays

- **The held heights.** `FrameNeeds::held` keeps the plot's and the
  explanation's heights while only the workspace's content changes. Opening
  Plot options was one such change, but **More about this filter**,
  **Decay times by band**, **Technical details**, Speakers' rows and an
  analysis arriving still are, so `held` stays. `refill`, which gives the
  plot the room left again after a choice of View or Input above it, never
  served Plot options, and stays. The menu removes a case `held` handled,
  not the mechanism.
- **Technical details** stays foldable (jrp).
- **Show Bands** (Decay) and Impulse's scale stay where they are: they
  change what one view draws, beside its View, and are not plot options.

## Tests and documentation

- `tests/native/response_view_tests.cpp`: the menu's items, ticks and
  availability in each view, with and without paths; the preferences file
  without `options=`, and an old file with it.
- `tests/vst3/editor_tests.mm`, `tests/au/editor_tests.mm`: the tests that
  open the row (`optionsButton`, `optionsBeside`) become tests that choose
  each item through the button's menu and check the preference, the plot
  and that no control moved; the button's place at 560 and at 960 wide.
- `tests/vst3/editor_win_tests.cpp`: the same through the menu's command
  identifiers, in place of `win::response_options`.
- The [window guide](../../use/plugin-window.md)'s Response section and its
  pictures (they are 1.4.53's and show neither Response nor the menu, so they wait
  for a release that has it; the Windows test keeps one of the open menu,
  `vst3-editor-plot-options.bmp`); the [window steps](../../develop/host-testing.md#the-window-in-a-host)
  that open Plot options; [plug-in testing](../../develop/plugin-testing.md)
  where it names the row.

## Choices

Each had a recommendation. jrp agreed to all five on 22 December 2026:
"Agreed on all five choices", with the level bar fix in its own commit.

1. **Items that do not apply to the view.** Recommended: greyed, so the
   menu holds the same four items in every view, in line with jrp's reason
   for the decision; Apple's and Microsoft's menu guidance greys an item
   that is unavailable now rather than removing it. The alternative is to leave them out,
   so the menu holds only what works, at the cost of a menu whose length
   changes with the view (in Routing, Copy Data alone).
2. **Smoothing as a submenu or in the menu.** Recommended: a submenu whose
   title carries the value ("Smoothing: 1/6 octave"), so the menu has the
   four items and the value shows as soon as it opens; it greys as one item
   outside Frequency. The alternative puts the four widths in the menu
   under a **Smoothing** heading, one step quicker but seven items long,
   with four greyed outside Frequency; Windows menus have no real heading
   (Choose Filter's menu uses a greyed item, which Narrator reads as
   unavailable).
3. **Where the plot says its smoothing.** Today the smoothing shows only
   while the row is open, and the row starts closed below 760 wide; with the
   menu it shows only while the menu is open. Recommended: the Frequency
   caption names it, such as "Smoothed to 1/6 octave.", so the plot
   explains itself, as the caption already says which Plot shows is drawn.
   The alternative leaves the caption as it is.
4. **Show Cursor in two clicks.** Recommended: leave it, as the trade-off
   of jrp's choice; a key for it would be a hidden control. The alternative
   is a key, such as C, that turns the cursor on and off while the plot has
   the focus, named in the plot's help.
5. **The level bar fix in the same pull request.** A speaker's level bar
   can stay full beside "no audio yet" in Response, in both windows
   (PLUG-113). Recommended:
   fix it here, as its own commit and fragment: it is small, in the same
   workspace and tests, and saves a pull request. The alternative is to
   leave it for the next window change.

## Steps

1. This design, in a draft pull request, for jrp's choices.
2. Once #780 (VST3-47, VST3-48, VST3-33), which changes the same files and
   keys, has merged: the menu on both systems, on the same branch and pull
   request, with the tests, the guide and its pictures, and the level bar
   fix.
3. The independent review, then full CI by name, then ready.
4. jrp's REAPER pass of the window steps on the next package checks the
   menu by mouse, keyboard, VoiceOver and Narrator.
