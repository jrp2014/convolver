<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-92

## Decisions: Direction

- **11 December 2026.** An external review's "heavy portable files" item
  (`host.cpp`, `host.hpp`, `host_report.cpp`) is answered by removing
  duplicated rules inside the files, not by splitting them: a split of
  `host.hpp` or `host.cpp` needs a demonstrable improvement in dependency
  boundaries, and a file's line count alone does not establish one (most of
  `host.hpp` is comments). Such refactors keep audio, saved state and
  diagnostic text unchanged; the Audio Unit's report codec stays, as its
  property crosses as bytes. This confirms the 13 November 2026 decision.
  jrp: "Simplify only, no split." See the
  [implementation map](../docs/develop/architecture.md#components-and-source-of-truth).
