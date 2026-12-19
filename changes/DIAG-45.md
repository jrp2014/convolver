<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-45

## Fixed

- On macOS, **Could not load** is easier to read in Light mode in the
  VST3 and Audio Unit windows (DIAG-45). It uses the same colour and
  weight as **Still playing**. The red box still explains the problem.

## Done

- [x] **DIAG-45 — Improve the contrast of “Could not load” on macOS.**
  19 December 2026, PR #720 ([plug-in window](../docs/use/plugin-window.md#what-the-window-shows)).

## Decisions: Diagnostics

- **19 December 2026.** For contrast, jrp chose the normal text colour
  and semibold weight for “Could not load” on macOS, keeping the red
  explanation box.
