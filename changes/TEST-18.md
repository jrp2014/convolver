<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-18

## For contributors

- Debug builds with `CONVOLVER_SANITIZERS=ON` now use `-O1` to reduce
  test time. They retain frame pointers, debug information and assertions.

## Done

- [x] **TEST-18 — Compile sanitizer Debug builds with `-O1`.** 25 December 2026, PR #838
  ([build guide](../docs/develop/build.md#sanitizer-build-for-changes)).
