<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-92

## For contributors

- Plug-in windows (PLUG-92): the settings' edits (one host edit open at a
  time, the box typed in, a reset, a setting held while a Gain mode plays,
  typed text set or refused) are `SettingEdits` in the shared window model,
  which `native.window_model` now tests on every system; the macOS and
  Windows windows keep only how their controls report a drag, a click or
  typing. The labels both windows write (Copy Diagnostics, Recent Filters
  and the rest) are written once, in `words`. Nothing a user sees changes.
  See [the shared macOS window](../docs/develop/architecture.md#the-shared-macos-window).

## Done

- [x] **PLUG-92 — The windows' setting edits and labels written once.**
  11 December 2026 ([architecture](../docs/develop/architecture.md#the-shared-macos-window)).
