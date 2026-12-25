<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# HOST-29

## For contributors

- HOST-29 — Wait for the owned REAPER process to exit between result checks. A quick
  exit should no longer cost a full half-second sleep.

## Done

- [x] **HOST-29 — Wake the REAPER check when its child exits.**
  25 December 2026, PR #808 ([REAPER checks](../docs/develop/host-testing.md#reaper-from-one-command)).
