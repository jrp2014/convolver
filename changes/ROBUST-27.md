<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-27

## For contributors

- The user-guide site builder (ROBUST-27) replaces only an unchanged
  previous build and refuses a symbolic link as its destination.
- Workspace cleanup (ROBUST-27) refuses to retire a clone with staged
  changes. Staged changes in a previously retired clone count as local
  work, so deletion requires `--delete-local-work`.

## Done

- [x] **ROBUST-27 — Protect local files during site builds and workspace
  cleanup.** 25 December 2026
  ([site builder](../scripts/build_user_site.py),
  [workspace cleanup](../scripts/maintenance/workspace.sh)).
