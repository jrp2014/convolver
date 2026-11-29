<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-57

## Changed

- Command line (PERF-57): the filter's samples are freed once the engine is
  prepared, so a render holds one copy of the filter fewer while it runs: 11
  MiB less for a 30-second stereo IR at 48 kHz (65 to 54 MB resident on
  Linux). The peak, reached while the engine is prepared, is unchanged, and
  so is the output.

## Done

- [x] **PERF-57 — Free the CLI's filter samples before rendering.** 29
  November 2026, from jrp's own draft: `portable/main.cpp` clears the
  loaded `Configuration` once the `Engine` and the speaker mask are taken
  from it; nothing after that point reads it.
