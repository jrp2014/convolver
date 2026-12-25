<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-34

## For contributors

- Native and plug-in tests (ROBUST-34) reuse the engine's bitwise comparison
  helper and the host report formatter. The load timing test now reserves
  its temporary folder before use. The RAW readers validate the sample
  width when opening a file. The I/O test checks all ten supported RAW
  encodings against an independent scalar decoder and verifies that the
  reader refuses PCM8. All registered tests remain in place.

## Done

- [x] **ROBUST-34 — Remove redundant setup and checks from native and
  plug-in tests.** 25 December 2026.
