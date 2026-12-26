<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-38

## For contributors

- The native host tests (ROBUST-38) share the code that runs callbacks,
  checks rejected inputs and compares saved state. The tests still supply
  their own input channels, expected results and failure conditions.

## Done

- [x] **ROBUST-38 — Consolidate repeated host and saved-state test code.**
  26 December 2026 ([host tests](../tests/native/host_tests.cpp),
  [state tests](../tests/native/state_tests.cpp)).
