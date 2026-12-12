<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-90

## Added

- Guides (DOC-90): [how Convolver processes audio](../docs/use/processing.md),
  a new page that explains how a filter is split into directly summed taps
  and blocks of 64 to 16384 frames, what a larger Latency saves, the
  precision and its measured error, what costs processor time and what
  costs nothing, six ways to make a heavy setup lighter, how to measure a
  filter's cost on your own computer with a timed render, and why
  Convolver has no clock of its own. Concepts now links to it.

## Done

- [x] **DOC-90 — Explain how Convolver processes audio, and how to tune it.**
  12 December 2026, PR #640 ([processing](../docs/use/processing.md)).
