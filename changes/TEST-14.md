<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-14

## For contributors

- Tests (TEST-14): copy a pre-initialized template bare/clone Git repository
  pair in `tests/maintenance_tests.py` instead of running `git init`, `clone`,
  `commit`, and `push` in every test method, and run the isolated `Workspace`
  subprocess tests across a worker pool.

## Done

- [x] **TEST-14 — Reuse a template Git fixture and parallelize isolated
  `Workspace` tests in `maintenance_tests.py`.** 25 December 2026.
