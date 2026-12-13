<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# API-1

## Changed

- C++ callers can move an open audio reader or writer. Compilers can
  warn when a caller ignores a filter analysis or inspection (API-1).

## For contributors

- The installed engine header leaves the prechecked planar path and
  instance scheduling to the private host interface (API-1).

## Done

- [x] **API-1 — Separate host internals and support moving open streams.**
  12 December 2026 ([library](../docs/develop/library.md#writing-files)).
