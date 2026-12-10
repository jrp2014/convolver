<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# COMPAT-1

## For contributors

- Tests (COMPAT-1): the upgrade tests keep the files of the published
  1.2.7, its LV2 and Audio Unit state included. They match 1.0.0's byte for
  byte, apart from the records of the release, the new first-use formats
  example, and the crossover example's render in Gain mode Estimated, whose
  figure PLUG-87 changed
  ([files from released builds](../tests/upgrade/README.md)).
