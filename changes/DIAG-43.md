<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-43

## Added

- VST3 (DIAG-43) reports the last Bypass, Mix and Gain edits, the changes the
  host delivered to the processor and the targets used for the last audio
  in **Copy Diagnostics**. It flags differences between the controls and
  the last audio. See [Report a problem](../docs/use/report-a-problem.md).

## Changed

- The [VSTHost guide](../docs/use/plugin-hosts.md#vsthost) explains why
  the host's Bypass menu can stay clear when Convolver passes dry audio.
- The [Carla notes](../docs/use/plugin-hosts.md#carla) say that Carla
  2.5.10 gives the VST3 window no way to change Bypass, Mix or Gain, which
  the window now shows by putting the control back.

## Fixed

- VST3 (DIAG-43) restores Bypass, Mix and Gain in the window when the
  host refuses an edit. A full queue in VSTHost could leave Bypass ticked
  and Mix at 0% while the filter still played. See
  [VSTHost](../docs/use/plugin-hosts.md#vsthost).

## For contributors

- VST3 (DIAG-43) tests a host that delays, omits or rejects an edit and
  compares the diagnostics with an impulse and its echo. See
  [VST3 tests](../docs/develop/plugin-testing.md#vst3-tests).

## Done

- [x] **DIAG-43 — Trace VST3 Bypass, Mix and Gain from editor to audio in Copy
  Diagnostics.** 16 December 2026, PR #694
  ([VST3 tests](../docs/develop/plugin-testing.md#vst3-tests)).
