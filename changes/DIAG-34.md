<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-34

## Fixed

- Plug-ins (DIAG-34): while a chosen filter waits after a start that may
  have been at a host's placeholder rate (Audacity's window copy), Mix's
  note and Bypass's help no longer say that the filter does not suit the
  host, which Status and the message rightly leave unsaid; the log still
  records what that start found.
- Plug-ins (DIAG-34): a configuration list that no entry of suits the host
  now names every rate or channel count its entries play at, in Status
  ("Silent, waiting for 44100 or 96000 Hz: the host runs at 48000 Hz."),
  the window's Host sample rate and channels notes and the message about a
  kept list, rather than only the entry it suggests.
- Plug-ins (DIAG-34): a Status line over its 127 characters now gives up,
  in turn, the Latency note, the pointer to the log and the Gain mode's
  figure before it cuts anything, so a warning such as "The filter plays as
  silence" stays whole.
- Plug-in window (DIAG-34): the Gain mode and Theoretical peak tooltips no
  longer say that Estimated passes test noise through the filter; since
  PLUG-87 it is worked out from how loud noise would come out of it.
- Plug-ins (DIAG-34): Copy Diagnostics now includes what the Windows window
  logs about a file dialog that would not open, and what any window logs
  about Recent Filters, which before were logged under tags it left out.
  See [status](../docs/use/plugin-status.md) and
  [reporting a problem](../docs/use/report-a-problem.md).

## For contributors

- Tests (DIAG-34): `native.host_report` checks a placeholder start's notes
  and a list at two rates; `native.host` checks a long Status line; the
  diagnostics test checks the windows' shared lines; `native.journeys`
  expects both of a list's rates. Found in an external review of
  12 December 2026.

## Done

- [x] **DIAG-34 — Make the plug-ins' messages match what they hide, list and
  cut.** 12 December 2026 ([status](../docs/use/plugin-status.md)).
