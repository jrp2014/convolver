<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# TEST-32

## For contributors

- Tests (TEST-32): pluginval, an independent plug-in host, now opens the
  Linux plug-in window in CI, once with the Qt 6 and once with the GTK 4
  window program, and changes parameters while it is open
  (`vst3.pluginval.qt6`, `vst3.pluginval.gtk4`). The tests also check that
  the window was on the screen, which pluginval does not look at
  ([pluginval](../docs/develop/plugin-testing.md#pluginval)).

- To do (VST3-54): a new item for a Gain change that pluginval, in a random
  test order, shows being lost when Convolver's Status changes; it does not
  need the window ([TODO](../TODO.md)).

## Done

- [x] **TEST-32 — pluginval's editor tests on Linux.** 28 December 2026: they
  run in CI's Linux window job with the Qt 6 and the GTK 4 program, and
  found no fault in the window
  ([pluginval](../docs/develop/plugin-testing.md#pluginval)).
