<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-14

## For contributors

- Maintenance tests build a Git repository pair once per worker process.
  Each test has its own copy and points its clone at its private origin.

## Done

- [x] **TEST-14 — Reuse a Git fixture per worker in `maintenance_tests.py`.**
  25 December 2026, PR #839.
