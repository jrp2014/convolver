<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-59

## For contributors

- The historical host tests now distinguish delayed samples from current
  samples across a buffer wrap. The pipe tests check which convolution
  method handles each stream, including the difference between zero and
  one partition (ROBUST-59).

## Done

- [x] **ROBUST-59 — Detect ignored delays and wrong partition selection in
  the historical tests.** 27 December 2026
  ([historical coverage](../docs/develop/testing.md#historical-coverage)).
