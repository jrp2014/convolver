<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-107

## Changed

- Plug-ins (PLUG-107): the window's **Reset Peaks** button is now **Clear
  Peaks**, in both windows, their notes and Copy Diagnostics. Its tooltip
  says what it clears (the peaks, the count of samples over full scale and
  the Processing time figures), that measuring starts again at once, and
  that the sound and settings stay as they are. See
  [Convolver's window](../docs/use/plugin-window.md#what-the-window-shows).

## Done

- [x] **PLUG-107 — Name the button that clears the meters plainly.** 20
  December 2026, PR #733 ([Convolver's window](../docs/use/plugin-window.md#what-the-window-shows)).

## Decisions: Plug-in behaviour

- **20 December 2026.** The window's button that starts the level and
  processing measurements afresh is called **Clear Peaks**, not Reset
  Peaks, which did not say what it does (jrp, after the v1.4.31 Mac smoke:
  "It names exactly what gets cleared"), with a tooltip that says
  measuring starts again at once and the sound and settings stay as they
  are. The planned Outputs panel's reset uses the same name, replacing it
  in the 12 December 2026 Outputs panel entry. See
  [Convolver's window](../docs/use/plugin-window.md#what-the-window-shows).
