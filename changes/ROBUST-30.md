<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-30

## Fixed

- The LV2 plug-in could stay on Loading and show the wrong file when the
  host had no room for the worker's reply. The status now shows the result
  and the file chooser names the filter that plays (ROBUST-30).

## Done

- [x] **ROBUST-30 — Recover LV2 worker replies the host refuses.**
  25 December 2026 ([LV2 tests](../docs/develop/plugin-testing.md#lv2-tests)).
