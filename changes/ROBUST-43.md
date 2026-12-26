<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-43

## For contributors

- `workspace.sh tidy` (ROBUST-43) could lose work: forgetting a worktree
  whose folder was away, on an unplugged disk for example, dropped the only
  record of a commit made there on no branch. It now keeps the registration
  and says how to save the commit
  ([maintenance](../scripts/maintenance/README.md)).
- `workspace.sh find-clones` (ROBUST-43) goes on past a checkout with no
  commit yet, where it stopped without a word. `host_doctor.py` reports a
  damaged XML file instead of stopping. The documentation link check no
  longer takes a code block opened inside another as the end of the first,
  and `mac_smoke.sh` leaves no `auval` running when it is interrupted.

## Done

- [x] **ROBUST-43 — Correct the maintenance scripts' five faults.**
  26 December 2026, from the codebase audit of v1.4.82
  ([maintenance](../scripts/maintenance/README.md)).
