<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-34

## For contributors

- Tests (TEST-34): on Windows `vst3.editor` and `vst3.pluginval` no longer run
  at the same time. pluginval's window could take the keyboard focus from the
  window test's, which failed once in CI with "a smoothing chosen with the
  keys". Repeated on a Windows runner, the Plot options step failed in 1 of 60
  rounds beside pluginval, with pluginval's window active, and in none of 120
  without it. The step now says what has the focus. The plug-in and what the
  test requires are unchanged
  ([causes of intermittent failures](../docs/develop/ci.md#intermittent-failures)).

## Done

- [x] **TEST-34 — Keep pluginval's window from taking the window test's
  focus.** 28 December 2026
  ([causes of intermittent failures](../docs/develop/ci.md#intermittent-failures)).
