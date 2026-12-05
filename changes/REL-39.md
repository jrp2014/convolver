<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# REL-39

## Changed

- REL-39: C++ callers set the engine latency for inspection with `InspectionOptions::latency_frames` (formerly `block_frames`). The command-line option and inspection JSON keep their existing names.

## Done

- [x] **REL-39 — Name the C++ inspection option for its engine latency.** 5 December 2026, PR #536 ([library guide](../docs/develop/library.md#inspecting-configurations)).
