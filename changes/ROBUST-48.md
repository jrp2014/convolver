<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-48

## For contributors

- The command-line tools and their Python tests share CMake settings.
  The VST3 installer tools share compiler and linker settings, and
  editor tests reuse their platform settings (ROBUST-48).

## Done

- [x] **ROBUST-48 — Consolidate CMake target and test settings.**
  26 December 2026 ([build](../CMakeLists.txt),
  [VST3](../plugins/vst3/CMakeLists.txt), [AU](../plugins/au/CMakeLists.txt)).
