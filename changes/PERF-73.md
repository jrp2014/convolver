<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-73

## Changed

- Loading a configuration list reuses the identities already calculated
  for its filters and checks only entries at the requested sample rate.
  Convolver checks the header of a VST3 preset before reading a large
  file for another plug-in (PERF-73).

## Done

- [x] **PERF-73 — Avoid repeated work during filter loading.**
  12 December 2026 ([loading filters](../docs/use/plugin-window.md)).
