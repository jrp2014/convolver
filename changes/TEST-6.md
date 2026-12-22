<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-6

## For contributors

- Tests (TEST-6): on Windows `vst3.editor` no longer ends without a message
  when its UI Automation listener takes more than two seconds to start. It
  waits up to 30 seconds and then says that the listener did not start. It
  also names each step as it begins, so that a crash shows where it happened.
  The plug-ins are unchanged.

## Done

- [x] **TEST-6 — Report a slow start of the Windows window test's listener.**
  22 December 2026: the test's `Heard` stops and joins its thread when the
  listener is too slow, instead of ending the program
  ([window test](../tests/vst3/editor_win_tests.cpp)).
