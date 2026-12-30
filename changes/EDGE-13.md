<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-13

## Added

- **Report filter delay** (EDGE-13) tells the host the delay of a filter that delays
  every frequency alike, such as a linear-phase crossover, beside Latency, so
  that the host can line up other tracks. The dry sound in Mix and Bypass is
  then as late as the filtered sound. For any other filter Convolver says why
  there is no delay to report.

## Host look

- EDGE-13: In REAPER, choose a linear-phase filter for Convolver, tick Report
  filter delay beside Latency, and play a second track without Convolver beside
  this one. Does REAPER's Performance Meter show the filter's delay as the
  plug-in's, and do the two tracks play together?
- EDGE-13: Deeper check window-layout: the Latency row has one more tick box,
  Report filter's delay. Is the row whole in the smallest window?

## Done

- [x] **EDGE-13 — Report a filter's own delay, as an option.** 28 December 2026,
  PR #936 ([Report filter delay](../docs/use/plugin-settings.md#report-filter-delay)).
