<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-37

## Fixed

- The response analysis thread (ROBUST-37) can report memory exhaustion
  without allocating another message on that thread. A second allocation
  failure could previously terminate the host.

## Done

- [x] **ROBUST-37 — Defer the memory diagnostic to the caller when analysis
  runs out of memory.** 25 December 2026
  ([response worker](../portable/response_worker.cpp)).
