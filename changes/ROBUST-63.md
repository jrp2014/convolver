<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-63

## Fixed

- The Response view's Decay plot draws each point of a decay curve at the
  frame the analysis took it at (ROBUST-63). A point was up to one frame
  early, about 21 microseconds at 48 kHz; the levels and the decay times
  were already right.

## For contributors

- Static analysis runs about a hundred more clang-tidy checks on the
  portable sources and the LV2 adapter (ROBUST-63): every bugprone check of
  clang-tidy 23 that finds defects rather than style, among them an
  exception leaving a `noexcept` function, dangling handles and unused
  results, and a few others. `.clang-tidy` names each check, and the eight
  bugprone checks it leaves out with the reason. The whole portable set
  took 76 s on a 4-core cloud session, against 71 s for the earlier three
  checks. See
  [formatting and analysis](../CONTRIBUTING.md#formatting-and-analysis).

## Done

- [x] **ROBUST-63 — Run the defect-finding clang-tidy checks, not three of
  them.** 27 December 2026, from the audit of v1.4.116
  ([formatting and analysis](../CONTRIBUTING.md#formatting-and-analysis)).
