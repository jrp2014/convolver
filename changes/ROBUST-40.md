<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-40

## For contributors

- The VST3 adapter tests share processor setup, connection and audio buffer
  helpers. The Audio Unit tests use one helper to read the current Status
  text and another to decode the window's report (ROBUST-40).

## Done

- [x] **ROBUST-40 — Simplify setup and property reads in the plug-in adapter
  tests.** 26 December 2026 ([VST3](../tests/vst3/adapter_tests.cpp),
  [Audio Unit](../tests/au/adapter_tests.cpp)).
