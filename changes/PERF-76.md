<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-76

## Fixed

- When `--compare` rereads files to explain a difference, it stops if a
  sample rate, channel count or length has changed (PERF-76).

## For contributors

- Inspection checks UTF-8 while writing JSON. Single-digit unsigned routes
  and delays no longer need a stream to read a number (PERF-76).

## Done

- [x] **PERF-76 — Simplify inspection and comparison reports.** 14 December
  2026, PR #669 ([inspecting and comparing files](../docs/use/command-line-checks.md)).
