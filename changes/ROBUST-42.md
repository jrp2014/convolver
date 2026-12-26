<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-42

## For contributors

- The change fragment and maintenance tests prevent background Git
  maintenance from removing a lock while they copy a fixture. Workspace
  tests reuse the clone and Git failure helpers (ROBUST-42).

## Done

- [x] **ROBUST-42 — Keep Git test templates stable during copies.**
  26 December 2026 ([maintenance tests](../tests/maintenance_tests.py),
  [change fragment tests](../tests/fold_changes_tests.py)).
