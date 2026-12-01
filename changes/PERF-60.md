<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-60

## For contributors

- Engine (PERF-60): a block computed whole now goes through the same steps
  as a spread block, with one boundary, so the engine's separate whole-block
  routine and its tests-only cost count are gone. The `accumulate` kernel
  takes a range of partitions, so spread blocks sum each run of partitions
  due at a boundary in one call, as whole blocks already did. The output is
  bit-identical: it adds in the same order as before.

## Done

- [x] **PERF-60 — Whole blocks through the spread-block path.** 1 December
  2026. From the optimisation audit of 26 November 2026 (finding 7)
  ([processing](../docs/develop/architecture.md#processing-data-flow)).
