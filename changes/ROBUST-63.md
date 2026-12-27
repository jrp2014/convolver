<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-63

## For contributors

- Static analysis runs about a hundred more clang-tidy checks on the
  portable sources and the LV2 adapter (ROBUST-63): every bugprone check of
  clang-tidy 23 that finds defects rather than style, among them an
  exception leaving a `noexcept` function, dangling handles and unused
  results, and a few others. `.clang-tidy` names each check, and the twelve
  bugprone checks it leaves out with the reason. The whole set took 1 min
  42 s on a 4-core cloud session, where the earlier three took 1 min 56 s
  (CI-135). See
  [formatting and analysis](../CONTRIBUTING.md#formatting-and-analysis).
- The Response view's Decay plot takes each point's frame from the function
  the analysis samples the curve with (ROBUST-63). Its own formula drew a
  point up to one frame early, about 21 microseconds at 48 kHz; the levels
  and the decay times were already right.

## Done

- [x] **ROBUST-63 — Run the defect-finding clang-tidy checks, not three of
  them.** 27 December 2026, from the audit of v1.4.116
  ([formatting and analysis](../CONTRIBUTING.md#formatting-and-analysis)).
