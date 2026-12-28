<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# EDGE-22

## Added

- Command line (EDGE-22): `convolver --combine room.cfg crossover.cfg
  --output both.cfg` makes one filter of two or more that the sound goes
  through in turn, such as a room correction and then a crossover. It writes
  a new `.cfg` with one WAV beside it, which plays wherever a `.cfg` does,
  and never replaces a file
  ([combining filters](../docs/use/command-line.md#combining-filters)).

## Fixed

- Plug-ins on macOS and Windows (EDGE-22): **Save Aligned Copy…** refused a
  few delays of seconds, such as one of 3050.01 ms at 44.1 kHz, as ones a
  `.cfg` cannot hold. It now writes every one up to 12 seconds.

## Done

- [x] **EDGE-22 — Combine filters offline.** 28 December 2026, PR #935
  ([combining filters](../docs/use/command-line.md#combining-filters)).
