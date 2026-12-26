<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-46

## For contributors

- The engine and stress tests share the loop that plays the input and
  drains the tail. Each still computes its own reference output. The
  comparison test now checks the switch between identical filters under
  the allocation guard. The journey tests reuse the same two input
  impulses and report setup (ROBUST-46).

## Done

- [x] **ROBUST-46 — Share playback and setup in the native tests.**
  26 December 2026 ([native tests](../docs/develop/testing.md#native-production-tests)).
