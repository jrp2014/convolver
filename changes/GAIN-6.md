<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# GAIN-6

## Fixed

- Plug-ins (GAIN-6): the window's Worst-case peak line rounds in the safe
  direction, the peak up and the Gain that rules out clipping down, so the
  Gain it names, typed into the Gain box, never clips. It rounded both to
  the nearest 0.1 dB, so for a filter with 2× gain it said "Gain −6.0 dB or
  lower rules out clipping" where −6.02 dB is needed, and full-scale input
  clipped at −6.0 dB; it now says −6.1 dB. See
  [Convolver's window](../docs/use/plugins.md#convolvers-window).

## For contributors

- Tests (GAIN-6): `native.host_report`'s `safe_gain_figure` plays
  full-scale DC through a 2× filter at the Gain the window names (within
  full scale) and at the old figure (beyond it).

## Done

- [x] **GAIN-6 — The Gain that rules out clipping is rounded down.**
  29 November 2026, from John's look at the window before the first signed
  preview.
