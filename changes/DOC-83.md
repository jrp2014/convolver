<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DOC-83

## For contributors

- Workflow (DOC-83): a documentation-only pull request still gets only Lint
  CI, but its author first checks that each command or script it adds or
  changes, and each one naming something it renames or removes, still works
  on the branch. See the
  [verification table](../docs/develop/workflow.md#verification-for-each-kind-of-change).
  `AGENTS.md` is shorter: its summary of taking on work and its list of
  pages now point to the workflow guide and the reading tables instead of
  repeating them, and keep every rule that applies everywhere.

## Done

- [x] **DOC-83 — Check the commands in documentation-only changes.**
  10 December 2026
  ([verification](../docs/develop/workflow.md#verification-for-each-kind-of-change)).

## Decisions: Documentation

- **10 December 2026.** jrp still approves and merges documentation-only pull
  requests himself; they get light CI (Lint) once the author has checked that
  the scripts in the changed documentation are still valid. See the
  [verification table](../docs/develop/workflow.md#verification-for-each-kind-of-change).
