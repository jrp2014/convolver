<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-32

## For contributors

- The parser retains the locations it uses for diagnostics and drops
  unused token copies. The response summaries and window share formatting
  functions directly. The window uses the host status enum and a missing
  report has no status. CLI entry points no longer forward through
  single-use templates (ROBUST-32).

## Done

- [x] **ROBUST-32 — Remove unused data and forwarding functions in the
  portable implementation.** 25 December 2026
  ([components](../docs/develop/architecture.md#components-and-source-of-truth)).
