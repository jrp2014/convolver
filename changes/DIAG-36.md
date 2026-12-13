<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-36

## Fixed

- Plug-ins (DIAG-36) now keep the engine's reason when it rejects a filter
  during preparation. Very large mixes show route counts in the
  [window](../docs/use/plugin-window.md) and copied diagnostics, so repeated
  routes can no longer turn a small configuration into megabytes of routing
  text. Each output keeps its own delay and playback information.

## Done

- [x] **DIAG-36 — Bound routing text and preserve validation errors.**
  13 December 2026, PR #646 ([diagnostics](../docs/develop/plugin-diagnostics.md)).

## Decisions: Diagnostics

- **13 December 2026.** Keep ordinary routing reports as they are and
  explicitly summarise oversized detail only
  ([plug-in window](../docs/use/plugin-window.md)).
