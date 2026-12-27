<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-131

## Fixed

- PLUG-131: a Gain of 0 dB reads 0 in a host that keeps settings in
  single precision. Ardour gave 0 dB back as 7.15e-07 dB, and every
  window's Gain box, Status and the log showed "0.000001". A value too
  small for one decimal is now written to four decimals at most, in
  Gain, Mix and the gain figures of the Gain modes; a value just inside
  an end of its range still keeps the decimals that tell it from the end.

## Done

- [x] **PLUG-131 — A new instance's Gain can read 0.000001 dB.**
  27 December 2026, PR #892
  ([the record](../docs/archive/test-results/2026-12-27-linux-window-ubuntu-desktop/README.md#the-gain-box)).
