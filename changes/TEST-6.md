<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-6

## For contributors

- Tests (TEST-6): on Windows `vst3.editor` could end with exit code
  0xc0000409 and no message when its UI Automation listener took more than
  two seconds to start. The listener now has 30 seconds, always stops and
  joins its thread, and reports a slow or failed start with the operation
  and the elapsed time; a listener started late on purpose checks this. The
  test also names each step as it begins. The plug-ins are unchanged. See
  [plug-in tests](../docs/develop/plugin-testing.md#plug-in-format-tests).

## Done

- [x] **TEST-6 — Report a slow start of the Windows window test's listener.**
  22 December 2026, PR #783: the listener's thread is stopped and joined
  when the start fails, and the message names the operation and the elapsed
  time ([window test](../tests/vst3/editor_win_tests.cpp)).
