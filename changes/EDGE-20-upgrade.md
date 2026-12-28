<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-20, a project saved by 1.5.0

## For contributors

- Tests (EDGE-20): `upgrade.cli`, `vst3.upgrade` and `lv2.upgrade` also open a
  REAPER project that the published 1.5.0 saved with speaker settings (state
  version 7): names, trims, delays, polarity, a mute and **Never play
  unfiltered sound**. It plays within 5.3e-08 of the calculated output's peak,
  where 1e-05 is allowed
  ([files from released builds](../tests/upgrade/README.md)).
