<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-15

## Fixed

- Audio output (ROBUST-15): a speaker map refused by libsndfile leaves an
  existing destination intact and a new destination absent.

## For contributors

- ROBUST-15: share configuration-list selection between loading and inspection,
  bounded reads, command-line entry points, UTF-8 validation, FFT setup caches
  and window facts. The window watches the individual file names in the report.

## Done

- [x] **ROBUST-15 — Core code written once.** 6 December 2026,
  [#529](https://github.com/jrp2014/convolver/pull/529)
  ([architecture](../docs/develop/architecture.md)).

## Decisions: Configuration and sound

- **6 December 2026.** Check the requested speaker map with libsndfile before
  opening the real output. Refusing a map preserves both an existing file and
  the absence of a new one (jrp, ROBUST-15).
