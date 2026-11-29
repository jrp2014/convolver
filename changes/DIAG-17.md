<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-17

## Fixed

- Plug-ins (DIAG-17): the window's status word tooltip (VST3 and Audio
  Unit) and the VST3 window's Bypass checkbox tooltip follow what Status
  says bypass plays. They said the input passes whatever played, so with a
  crossover, after a failed first load, or with a filter the plug-in could
  not start, the window said bypass let the audio through while Status and
  the log said the outputs were silent. They now say the outputs are
  silent, and why. See [bypass](../docs/use/plugins.md#bypass).

## For contributors

- Tests (DIAG-17): `native.host_report`'s `bypass_follows_status` checks
  both tooltips against Status for a crossover, a failed first load, a
  filter that could not start, an equal-count filter, and no filter on
  equal and unequal tracks. The report carries `bypass_silence` (report
  encoding 4).

## Done

- [x] **DIAG-17 — The window's bypass tooltips follow Status.** 29 November
  2026, found beside the failed-start bypass message fix.
