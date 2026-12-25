<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-125

## Fixed

- Plug-in window (PLUG-125): choosing a speaker in Response's legend from
  the keyboard keeps the focus on it. The legend's buttons were made again
  at each choice, so the focus was lost, and on Windows Tab then did nothing
  until a click.
- Windows plug-in window (PLUG-125): Tab reaches every speaker in the
  legend, every workspace beside **Show**, and both **Start** and **Whole**.
  It skipped all but the chosen one. Space chooses the one reached.
- Windows plug-in window (PLUG-125): in Impulse, choosing **Start** or
  **Whole** no longer clears the mark on the speaker chosen in the legend. See
  [the plug-in window](../docs/use/plugin-window.md).

## Done

- [x] **PLUG-125 — Keep the keyboard focus in Response's legend.** 25
  December 2026 ([the plug-in window](../docs/use/plugin-window.md)).
