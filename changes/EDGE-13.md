<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-13

## Added

- **Report filter delay** tells the host the delay of a filter that delays
  every frequency alike, such as a linear-phase crossover, beside Latency, so
  that the host can line up other tracks. The dry sound in Mix and Bypass is
  then as late as the filtered sound. For any other filter Convolver says why
  there is no delay to report.

## Done

- [x] **EDGE-13 — Report a filter's own delay, as an option.** 28 December 2026,
  PR #936 ([Report filter delay](../docs/use/plugin-settings.md#report-filter-delay)).
