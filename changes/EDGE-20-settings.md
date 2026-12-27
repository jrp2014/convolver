<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-20, settings in each plug-in

## For contributors

- Output settings (EDGE-20): each plug-in instance now holds its outputs'
  trim, delay, polarity, mute and name and **Never play unfiltered sound**,
  plays them, saves them with the project in state version 7, and shows them
  in the Convolver log and the diagnostics
  ([rules](../docs/develop/plugin-contract.md#output-settings)). No window or
  tool sets them yet, so nothing changes for a project saved today, which
  keeps its state version and its bytes. A project that holds them cannot be
  opened as saved in 1.4.99 or earlier, which plays silence and, if the
  project is saved there, loses the filter
  ([what was observed](../docs/archive/test-results/2026-12-27-state-7-in-1.4.99/README.md)).
