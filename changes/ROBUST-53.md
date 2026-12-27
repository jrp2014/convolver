<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-53

## For contributors

- The release tests (ROBUST-53) now use the same helper to render and
  compare first-use examples with the relocated and installed tools. The
  Windows side-by-side test uses one helper to record file paths and
  SHA-256 hashes for each installation and the folders they share.

## Done

- [x] **ROBUST-53 — Share the first-use and Windows file checks in the
  release tests.** 26 December 2026, from the codebase audit of v1.4.82
  ([candidate checks](../docs/develop/releasing.md#candidates)).
