<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# GAIN-6

## Fixed

- Gain (GAIN-6) retains more precision when Auto (Estimated) works out
  the chance of a peak very close to the filter's maximum. The static
  bound and Manual gain are unchanged.

## Done

- [x] **GAIN-6 — Avoid cancellation in the Estimated gain calculation.**
  12 December 2026 ([gain](../docs/use/plugin-settings.md#settings)).
