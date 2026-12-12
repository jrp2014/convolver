<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# COMPAT-1

## For contributors

- Tests (COMPAT-1): the upgrade tests keep the files of the published
  1.2.19, its LV2 and Audio Unit state included, which match 1.2.7's byte
  for byte, their records apart, and a REAPER project jrp saved with the
  published 1.2.7 in the 1.2.19 smoke test, which `vst3.upgrade` restores
  and compares with 1.2.7's own render
  ([files from released builds](../tests/upgrade/README.md)).
