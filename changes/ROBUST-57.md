<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-57

## For contributors

- Reader tests share binary fixture writers and refusal checks. The
  nesting test uses a valid filter at the end of the list and checks the
  diagnostic, so a missing file cannot stand in for the limit (ROBUST-57).

## Done

- [x] **ROBUST-57 — Consolidate file fixtures and refusal checks.**
  26 December 2026 ([reader tests](../tests/native/audio_toolbox_tests.cpp),
  [nesting cases](../tests/native/limits_tests.cpp)).
