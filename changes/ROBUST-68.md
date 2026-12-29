<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-68

## Fixed

- Plug-ins (ROBUST-68): a preset that a host saved over the file being compared
  as Before and Now plays, and is saved, as it is when you choose it. Read
  again by Auto-Reload or **Reload**, it could leave no filter playing, make
  the project impossible to save, or play without the level or the delay it was
  saved with. The last could also happen without a comparison.
- Plug-ins (ROBUST-68): a project can be saved while two versions of a
  configuration list are compared with **Match timing** on, whichever of the
  list's filters plays.
- No published version had either fault (ROBUST-68). See
  [compare a file before and after an edit](../docs/use/compare-two-filters.md#compare-a-file-before-and-after-an-edit).

## Done

- [x] **ROBUST-68 — A preset saved over a file being compared can lose its filter.** 29 December
  2026, PR #962
  ([compare a file before and after an edit](../docs/use/compare-two-filters.md#compare-a-file-before-and-after-an-edit)).
