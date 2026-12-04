<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# DIAG-27

## Fixed

- Windows (DIAG-27): when the Convolver log cannot be written, the lines
  that go to the debugger output instead keep non-ASCII text, such as a
  file name with accents, rather than showing it in the ANSI code page.

## Done

- [x] **DIAG-27 — Debugger output on Windows in UTF-16.** 4 December 2026
  ([status and log](../docs/develop/plugin-diagnostics.md#status-and-log)).
