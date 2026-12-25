<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-17

## For contributors

- Tests (TEST-17): eliminate redundant per-test Git repository initialization,
  Python interpreter stand-in subprocesses, and 1-second sleep waits across
  `tests/versioning_tests.py`, `tests/signing_secrets_tests.py`,
  `tests/apt_install_tests.py`, `tests/fold_changes_tests.py`, and
  `tests/release/prepare_release_tests.py`, while preserving real Git/CLI/tool
  coverage.

## Done

- [x] **TEST-17 — Reuse template fixtures and in-process fakes across five
  Python pre-commit test suites.** 25 December 2026.
