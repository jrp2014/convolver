<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-45

## For contributors

- The VST3 adapter tests share the steps for sending parameter edits,
  reading Status and Latency, and moving a controller between processors.
  The restore tests check the saved filter in every sequence (ROBUST-45).

## Done

- [x] **ROBUST-45 — Share host operations in the VST3 adapter tests.**
  26 December 2026 ([adapter tests](../tests/vst3/adapter_tests.cpp)).
