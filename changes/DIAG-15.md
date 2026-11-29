<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-15

## Fixed

- Plug-ins (DIAG-15): the window's status word tooltip (VST3 and Audio
  Unit) and the VST3 window's Bypass checkbox tooltip follow what Status
  says bypass plays. They said the input passes whatever played, so with a
  crossover, after a failed load, or with a filter the plug-in could not
  start, the window said bypass let the audio through while Status and the
  log said the outputs were silent. They now say the outputs are silent,
  and why. The window's message no longer says a filter the plug-in could
  not start keeps playing after a later request is refused. See
  [bypass](../docs/use/plugins.md#bypass).

## For contributors

- Tests (DIAG-15): `native.host_report`'s `bypass_follows_status` checks
  both tooltips against Status for a crossover, a failed first load, a
  filter that could not start (and a request refused after it), an
  equal-count filter, and no filter on equal and unequal tracks. The
  report carries `bypass_silence` (report encoding 4).

## Done

- [x] **DIAG-15 — The window's bypass wording follows Status.**
  29 November 2026, from John's look at the window before the first signed
  preview.
