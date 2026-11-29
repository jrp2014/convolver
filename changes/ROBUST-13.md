<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-13

## For contributors

- Maintenance (ROBUST-13): `workspace.sh retire-dir` on a linked worktree
  now saves its HEAD, the branch it has checked out or its detached commit,
  in `NAME-kept/refs.bundle` and moves the folder only once that bundle
  restores it. Before, it moved such a worktree without a bundle, and the
  `tidy` it suggested next pruned the registration that was the last
  reference to a detached commit. It refuses a worktree with staged
  changes, which only the worktree's index records, and a folder whose
  `.git` Git cannot read. A backup step that stops part-way removes the
  temporary refs it made. Every backup step now checks its own result, so `backup`,
  `tidy --apply` and `retire-dir` stop, with an error, when the bundle's
  content hash cannot be recorded, instead of leaving an empty
  `BUNDLE.hash` and reporting success. From jrp's check of a scripts audit
  ([the local workspace](../scripts/maintenance/README.md#the-local-workspace)).

## Done

- [x] **ROBUST-13 — Retire a worktree only with its HEAD saved.**
  29 November 2026, PR #422, from jrp's check of a scripts audit
  ([the local workspace](../scripts/maintenance/README.md#the-local-workspace)).
