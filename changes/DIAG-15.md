<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-15

## Changed

- Plug-in window and Copy Diagnostics (DIAG-15): Worst-case peak rounds
  the peak up and the recommended Manual gain down, each to a tenth of a
  decibel: for a filter that doubles the input it shows "up to +6.1 dB" and
  "set Manual gain to −6.1 dB or lower". At the old recommendation of
  −6.0 dB, full-scale input peaked at 1.00237. When Manual cannot go low
  enough, the message offers Clip-safe if the filter has that figure.

## Done

- [x] **DIAG-15 — A usable Manual Gain in the clipping advice.** 29 November
  2026, from the review of 0.22.17 ([plug-in window](../docs/use/plugins.md#convolvers-window)).
