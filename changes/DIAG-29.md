<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-29

## Changed

- Messages (DIAG-29): errors about a saved project or preset, a
  `.vstpreset`, and a sound file that would not open now say what happened
  in plain words, with a Cause and a Fix. A project cut short says "it ends
  before all of its data" and that it was cut short; a damaged preset says
  which part is damaged, not which chunk; a sound file the macOS reader
  refuses names the Core Audio code only in its Cause; a sound file whose
  header gives an impossible sample rate or channel count says what range
  Convolver reads; a path that cannot be followed says why (a link to
  itself, a path too long, or the system's reason); a sound file, standard
  input or the output that fails part way names it, with the system's words
  in the Cause; an Audio Unit preset that Convolver refuses says why; and a
  `.vstpreset` from a newer Convolver still tells `convolver-preset` users to
  update. See [troubleshooting](../docs/use/troubleshooting.md).

## For contributors

- Messages (DIAG-29): `detail::open_refusal()`, `read_failure()` and
  `unsupported_rate()` in `portable/sound_files.cpp` give both sound-file
  readers one wording, and `portable/io.cpp` uses `read_failure()` for the
  CLI's input. `portable/audio_toolbox.cpp` uses them too; `native.io`
  checks the wording on every platform, and `native.audio_toolbox` checks
  the macOS reader's codes, on macOS only.

## Done

- [x] **DIAG-29 — Cause and Fix for the macOS reader and saved-state errors.**
  5 December 2026, PR #538 ([troubleshooting](../docs/use/troubleshooting.md)).
