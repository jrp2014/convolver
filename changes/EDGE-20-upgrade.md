<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-20, a project saved by 1.5.0

## For contributors

- Tests (EDGE-20): `vst3.upgrade` also opens a REAPER project that the
  published 1.5.0 saved with speaker settings (state version 7): names, trims,
  delays, polarity, a mute and **Never play unfiltered sound**. The current
  build differs from 1.5.0's own render by 5.2e-08 at most, where 1e-05 is
  allowed
  ([files from released builds](../tests/upgrade/README.md)).
