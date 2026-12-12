<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-73

## Changed

- During playback the engine checks for a channel delay once per
  chunk. Channels with no delay skip the delay line (PERF-73).
- Loading a configuration list reuses the identities already calculated
  for its filters and compares candidates within each sample rate.
  Convolver checks the header of a VST3 preset before reading a large
  file for another plug-in (PERF-73).

## Done

- [x] **PERF-73 — Avoid repeated work during playback and filter loading.**
  12 December 2026 ([loading filters](../docs/use/plugin-window.md)).
