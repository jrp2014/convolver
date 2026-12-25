<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-13

## For contributors

- Build and tests (TEST-13): compile `CONVOLVER_SANITIZERS=ON` Debug targets
  with `-O1` (keeping `-fno-omit-frame-pointer` and active assertions), add the
  response and decay-time tests to CTest's `COST` list, and let
  `CMakePresets.json` build with Ninja's default parallelism and test with 4
  jobs instead of 2.

## Done

- [x] **TEST-13 — Compile sanitizer Debug builds with `-O1` and schedule
  analysis tests by cost.** 25 December 2026
  ([build guide](../docs/develop/build.md#sanitizer-build-for-changes)).
