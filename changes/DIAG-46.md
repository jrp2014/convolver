<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-46

## For contributors

- LV2 (DIAG-46): `run()` now records the fault total a report covers
  before scheduling it, and puts the old total back if the queue refuses,
  so the total `work()` records after logging always lands last. Before,
  a worker thread pre-empted at the wrong moment could leave the replaced
  processor's total in place, holding back the next processor's reports
  until its count passed it. `HostFilter::observe()` already returned each
  fault once, so nothing was logged twice. `lv2.adapter`'s
  `fault_reports_once_each` checks that the invalid samples reported add up
  to those sent, on one processor and on the one a new Latency builds, with
  synchronous, immediate and threaded workers, and after the queue refuses
  a report. A fault the replaced processor counts after the control side
  last observed it is still never logged (DIAG-48).

## Done

- [x] **DIAG-46 — LV2 fault-report ordering.** 20 December 2026, PR #741:
  the total is recorded before the report is scheduled, and a test checks
  each fault is reported once on the same and a replacement processor
  ([LV2 adapter](../plugins/lv2/plugin.cpp)).
