<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# COMPAT-1

## For contributors

- Tests (COMPAT-1): the upgrade tests keep the files of the published
  1.3.22, its LV2 and Audio Unit state included, which match 1.2.19's byte
  for byte, their records and the examples' README apart, and a REAPER
  project saved with the published 1.2.19 in the 1.3.22 smoke test, which
  `vst3.upgrade` restores and compares with 1.2.19's own render.
  `capture.py` leaves out the package's Try an Example filters (about
  60 MiB), which no upgrade case plays
  ([files from released builds](../tests/upgrade/README.md)).
