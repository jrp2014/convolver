<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-50

## For contributors

- Releases (REL-50): "Draft preview release" no longer runs the nine clean
  machines again when the candidate run on the tag already passed them on
  the same files, listed the same way; it runs only those that did not pass
  there, or whose entry has changed since the tag, and names the ones it
  reused. `-f rerun_clean_machines=true` runs them all. See
  [publishing](../docs/develop/releasing.md#publishing-an-unsigned-preview).

## Done

- [x] **REL-50 — Reuse the candidate run's clean machines in the draft
  release.** 19 December 2026, PR #718
  ([publishing](../docs/develop/releasing.md#publishing-an-unsigned-preview)).
