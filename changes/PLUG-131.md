<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-131

## Fixed

- PLUG-131: a Gain of 0 dB reads 0 in the VST3 plug-in's windows in a
  host that keeps settings in single precision. Ardour gave 0 dB back as
  7.15e-07 dB and the windows' Gain box showed "0.000001", while Status,
  the log and the sound already took it as 0 dB. The windows now read
  Gain as the processor does, so a Gain within 0.00001 dB of 0 is 0 dB
  in all of them.

## Done

- [x] **PLUG-131 — A new instance's Gain can read 0.000001 dB.**
  27 December 2026, PR #892
  ([the record](../docs/archive/test-results/2026-12-27-linux-window-ubuntu-desktop/README.md#the-gain-box)).
