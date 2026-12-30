<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# COMPAT-1

## For contributors

- Tests (COMPAT-1): the upgrade tests keep the files of the published
  1.6.19, its LV2 and Audio Unit state included. They match 1.5.0's byte for
  byte, but for the examples' README and the first-use preset that now holds
  its whole list, both changed on purpose
  ([files from released builds](../tests/upgrade/README.md)).
