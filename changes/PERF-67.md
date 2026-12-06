<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-67

## Changed

- Plug-in performance (PERF-67): keep the cached report on repeated Manual
  gain-mode updates, and read fewer VST3 automation queues during audio
  processing. Mac plug-in windows reuse unchanged Audio rows. Windows
  VST3 windows reuse their drawing pens and brushes when painting.

## For contributors

- PERF-67: the VST3 restore benchmark can measure silent filters and filters
  that start with a long stretch of silence. The six load and window
  measurements are recorded in [PR #528](https://github.com/jrp2014/convolver/pull/528).

## Done

- [x] **PERF-67 — Smaller load and window costs.** 6 December 2026,
  [PR #528](https://github.com/jrp2014/convolver/pull/528)
  ([plug-in testing](../docs/develop/plugin-testing.md)).
