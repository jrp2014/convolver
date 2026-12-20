<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-46

## For contributors

- LV2 (DIAG-46): the fault total `run()` records after scheduling a report
  can land after the one `work()` records, with a synchronous or quick
  worker. It is never more than was logged, and `HostFilter::observe()`
  returns each fault once, so no report is lost or given twice; the comment
  on `faults_reported` now says so, and `lv2.adapter`'s
  `fault_reports_once_each` checks that the invalid samples reported add
  up to those sent, with synchronous, immediate and threaded workers.

## Done

- [x] **DIAG-46 — LV2 fault-report ordering.** 20 December 2026, no
  report can be lost or given twice; the comment states the invariant
  ([LV2 adapter](../plugins/lv2/plugin.cpp)).
