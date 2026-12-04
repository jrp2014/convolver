<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-23

## Fixed

- LV2 plug-in (DIAG-23): when the host starts the plug-in in Estimated
  before the filter's estimate is known, the log names the estimate that
  plays from the first sample ("Gain mode set to Estimated: gain -1.4 dB
  (Estimated)."). It used to say the Clip-safe figure plays until the
  estimate is found, which never happened: the start waits for the
  estimate, and no line said so. A filter restored while the plug-in is
  stopped gets "The filter's estimate is ready" whether the estimate
  arrives before or after the start. The VST3 plug-in and the Audio Unit
  already named it in their "Started at" line. See
  [the Gain mode](../docs/use/plugins.md#settings).

## For contributors

- Tests (DIAG-23): `lv2.adapter` checks the log and the level of an
  activation in Estimated, both after the first restore and after a
  restore while inactive, with filters whose estimate no instance has
  cached; `vst3.adapter`'s `estimate_waits` checks that the activation's
  "Started at" line names the estimate. See the
  [adapter contract](../docs/develop/plugin-contract.md#settings).

## Done

- [x] **DIAG-23 — Name the figure an activation in Estimated plays.**
  3 December 2026, PR #502 ([adapter contract](../docs/develop/plugin-contract.md#settings)).
