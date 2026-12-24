<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-50

## Changed

- Convolver log (DIAG-50): the first line of each session, and the
  Software line of **Copy Diagnostics**, say whether the 32-bit or 64-bit
  build is running and the plug-in file the host loaded, for example
  `Session: Convolver 1.4.72 (64-bit x86), … loaded from C:\Program
  Files\Common Files\VST3\Convolver.vst3\Contents\x86_64-win\Convolver.vst3.`
  A log now shows which installed copy a host chose; when the system does
  not name the file, the line says so rather than naming the host program.
  See
  [the Convolver log](../docs/use/plugin-status.md#the-convolver-log).

## Fixed

- VST3 on Windows (DIAG-50): **Technical details** end with their last line,
  without the empty line or two that could follow it. The window measured
  the text with DrawText, which breaks lines in other places than the box
  does and counted the line after the last line break.

## For contributors

- Tests (DIAG-50): `native.host` checks that the session line names the
  test program's word size and its own file; `vst3.editor` checks that
  Technical details' last line ends less than a line above the box's
  bottom, and moves the focus off the details toggle before checking that
  taking it from elsewhere scrolls the toggle into view.

## Done

- [x] **DIAG-50 — Which file and architecture a log session ran.**
  23 December 2026, PR #789
  ([the Convolver log](../docs/use/plugin-status.md#the-convolver-log)).
