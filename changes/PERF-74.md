<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-74

## Changed

- Loading and inspecting filters (PERF-74) checks where a linked
  configuration or list leads once per pass instead of for every
  reference. Paths using the same IR share one file record. List labels
  are compared without making temporary copies of their folders.

## Fixed

- [Recent Filters](../docs/use/plugin-window.md) (PERF-74) skips damaged
  names and limits how much it reads, even if the file contains only blank
  lines or one very long line.

## Done

- [x] **PERF-74 — Bound work on filter paths.** 13 December 2026, PR #647
  ([configuration files](../docs/use/configuration.md)).
