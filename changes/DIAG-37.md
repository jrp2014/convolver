<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-37

## For contributors

- The [inspection CLI](../docs/use/command-line-checks.md) (DIAG-37)
  writes each JSON field with its value and shares one loop for arrays
  of objects. A single flag now tracks commas at every nesting depth.

## Done

- [x] **DIAG-37 — Simplify inspection JSON writing.** 13 December 2026,
  PR #648 ([command-line checks](../docs/use/command-line-checks.md)).
