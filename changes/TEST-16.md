<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-16

## For contributors

- Tests (TEST-16): cache the read-only tracked-file snapshot across isolation
  checks in `tests/ci_scope_tests.py` and run `Command` test cases through
  `ci_scope.main()` in-process while keeping an explicit subprocess CLI smoke
  test.

## Done

- [x] **TEST-16 — Cache tracked-file scans and run `ci_scope_tests.py` CLI
  cases in-process.** 25 December 2026.
