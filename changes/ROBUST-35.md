<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-35

## For contributors

- The CI scope tests now share one Git command helper. Release tests
  share the package defaults and policy loading. Removed unused test
  data, duplicate checks and redundant build settings (ROBUST-35).

## Done

- [x] **ROBUST-35 — Simplify tooling and release test setup.**
  25 December 2026 ([CI scope tests](../tests/ci_scope_tests.py),
  [release tests](../tests/release/prepare_release_tests.py)).
