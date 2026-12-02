<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PERF-64

## Changed

- Plug-ins (PERF-64): an open window, which asks for its report twice a
  second, no longer has an unchanged report built, nor, in the Audio Unit,
  encoded, sent across processes and decoded. A count that moves whenever
  anything in the report may have changed (the filter's state, the host's
  rate and channels, Gain, Mix, Latency, bypass, faults) tells the window
  when to read it, so a change from the host or the window still shows at
  the next read. What the window shows is unchanged.

## For contributors

- Plug-ins (PERF-64): `HostFilter::revision()` moves with every call that
  may change what its getters give (calls a window makes at every read
  only when something changed), `HostReportFacts` compares equal, and
  `HostReportCount` (`portable/host_report.hpp`) gives a report's count.
  VST3's `ProcessorLink::view()` builds the report only for a count other
  than the controller's; the Audio Unit's private property 64003 gives the
  count, which its view reads before the report (property 64000).
- Tests (PERF-64): `native.host_report` (`report_count`), `vst3.adapter`
  (`report_and_files`: no report built for idle reads, one for each
  change), `au.adapter` (`report_count`) and `au.editor` (the window's
  idle refreshes build no report; a host's Gain change builds one).

## Done

- [x] **PERF-64 — Build the window's report only when it changes.** 1
  December 2026, PR #486
  ([plug-in contract](../docs/develop/plugin-contract.md#format-notes)).
