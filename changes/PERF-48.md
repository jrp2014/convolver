<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-48

## Changed

- Filter loading (PERF-48) sizes the temporary gain-analysis kernel from
  the paths that share an input and output. An unrelated long IR no longer
  makes short shared paths allocate a long buffer.

## Done

- [x] **PERF-48 — Size gain-analysis storage to the contributing paths.**
  29 November 2026, from the review of 0.22.17
  ([load timing](../docs/develop/load-timing.md)).
