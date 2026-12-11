<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-32

## Fixed

- The tools distinguish an inaccessible destination from a file that
  already exists. A failed write keeps the system error even when
  Convolver removes an incomplete preset. A comparison reports when it
  cannot write its verdict.
- The plug-ins give more detail when saving fails. Copy Diagnostics
  reports a failed copy and distinguishes an unreadable log from an empty
  one. A failed read no longer lets a new entry replace the Recent list.

## For contributors

- The Mac smoke test fails if the log has no host evidence or the
  installer cannot put the original plug-ins back.

## Done

- [x] **DIAG-32 — Keep errors through to the window, log and CLI.**
  11 December 2026, PR #608 ([diagnostics](../docs/develop/plugin-diagnostics.md)).
  The GarageBand check of the wording remains under AU-22.
