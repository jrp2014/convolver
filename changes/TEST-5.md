<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-5

## For contributors

- Tests (TEST-5): `vst3.adapter` builds its processors, buses and blocks
  through shared helpers instead of repeating each step, with the same
  cases and checks. A measurement of the codebase found no thousand-line
  cut in the product's code
  ([codebase size](../docs/archive/reviews/2026-12-20-codebase-size.md)).

## Done

- [x] **TEST-5 — Shorter VST3 adapter tests.** From jrp's question of 20
  December 2026 on shrinking the codebase. 20 December 2026
  ([codebase size](../docs/archive/reviews/2026-12-20-codebase-size.md)).
