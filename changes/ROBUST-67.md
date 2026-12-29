<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-67

## Fixed

- Command line (ROBUST-67). [Comparing a render](../docs/use/command-line-checks.md)
  now reports a bad argument or a file it cannot open before waiting for
  audio from a pipe. A name starting with two dashes needs a path such as
  `./--take.wav`.
- [Live PCM](../docs/develop/build.md#live-pcm-and-local-control) (ROBUST-67).
  When another controller changes playback, the page clears an unsent filter
  choice along with the old settings. The player checks the exact revision
  number, so rounding cannot make a different revision pass.

## Done

- [x] **ROBUST-67 — Audit command and stream handling and correct the build
  map.** 28 December 2026, PR #949
  ([review](../docs/archive/reviews/2026-12-28-command-and-stream-audit.md)).
