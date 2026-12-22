<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-6

## For contributors

- Tests (TEST-6): on Windows `vst3.editor` ended with exit code 0xc0000409
  and no message when its UI Automation listener took more than two seconds
  to start on a busy machine: its thread was still running when the failure
  was thrown. On a loaded 32-bit Windows runner this ended 36 of 108 runs,
  each stopped in the listener's start, and none with the listener's thread
  joined. The listener and each announcement now have 30 seconds, the test
  prints how long they took, and a slow or failed start names the operation
  and the elapsed time; a listener started late on purpose checks this. The
  same exit code on `main` at 1301e0d (22 December 2026) left no dump, so
  that it was this is inferred. See
  [plug-in tests](../docs/develop/plugin-testing.md#plug-in-format-tests).

## Done

- [x] **TEST-6 — Report a slow start of the Windows window test's listener.**
  22 December 2026, PR #783: the listener's thread is stopped and joined
  when the start fails, and the message names the operation and the elapsed
  time ([window test](../tests/vst3/editor_win_tests.cpp)).
