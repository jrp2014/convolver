<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# API-3

## For contributors

- Code (API-3): diagnostics, in the code and its tests, name their parts
  (`Advice{.problem = ..., .cause = ..., .fix = ...}`), so a swapped cause
  and fix no longer compiles; algorithms take whole ranges (`std::ranges::find(list, x)`);
  integer range checks use `std::in_range` and `std::cmp_equal`, prefix
  checks `starts_with`, and pi, the square root of 2 and the natural
  logarithm of 10 come from `std::numbers`. Audio, saved state and every
  diagnostic's text are unchanged. Why the code stays on C++20 is in
  [dependency choices](../docs/develop/architecture.md#dependency-choices).

## Done

- [x] **API-3 — Use the C++20 library where it reads better.** 16 December
  2026, PR #692, from jrp's question whether Convolver makes full use of
  newer standard library features
  ([dependency choices](../docs/develop/architecture.md#dependency-choices)).
