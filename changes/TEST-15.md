<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-15

## For contributors

- Tests (TEST-15): reuse a warm compiler-probed CMake build directory per
  worker thread across cases in `tests/release/compile_options_tests.py`,
  running every case through real CMake and its file API without repeating
  compiler detection 32 times.

## Done

- [x] **TEST-15 — Reuse warm CMake workspaces in parallel across
  `compile_options_tests.py`.** 25 December 2026.
