<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# ROBUST-47

## For contributors

- The file tests read the inspected WAV header and the bytes of a saved
  VST3 preset directly. RAW input and output share one table of sample
  names, and preset writers share the filter name checks (ROBUST-47).

## Done

- [x] **ROBUST-47 — Check the stored component and inspected header directly.**
  26 December 2026 ([sound files](../portable/sound_files.cpp),
  [preset tests](../tests/native/preset_tests.cpp)).
