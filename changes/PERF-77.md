<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-77

## Fixed

- When `--compare` rereads files to explain a difference, it stops if a
  sample rate, channel count or length has changed (PERF-77).

## For contributors

- Inspection checks UTF-8 while writing JSON. Single-digit unsigned routes
  and delays no longer need a stream to read a number (PERF-77).

## Done

- [x] **PERF-77 — Simplify inspection and comparison reports.** 14 December
  2026, PR #669 ([inspecting and comparing files](../docs/use/command-line-checks.md)).
