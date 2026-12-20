<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-5

## For contributors

- Tests (TEST-5): `vst3.adapter` prepares, starts, stops and connects its
  processors, builds its blocks and states and rewinds its streams through
  shared helpers instead of repeating each step: 372 fewer lines of code
  (6,756 to 6,384, by `cloc`), with the same cases and checks. Six faults
  put into the VST3 processor failed the same cases before and after. A
  measurement of the codebase found no thousand-line cut in the product's
  code ([codebase size](../docs/archive/reviews/2026-12-20-codebase-size.md)).

## Done

- [x] **TEST-5 — Shorter VST3 adapter tests.** From jrp's question of 20
  December 2026 on shrinking the codebase. 20 December 2026, PR #748
  ([codebase size](../docs/archive/reviews/2026-12-20-codebase-size.md)).
