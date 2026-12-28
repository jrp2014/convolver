<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# VST3-13

## For contributors

- Plug-in window on Linux (VST3-13): the published 1.5.0 x86-64 package
  passed in REAPER 7.86 and Ardour 8.4.0 on a machine with no screen, with
  the Qt 6 and the GTK 4 window program: the keyboard, files, settings and
  saved projects. With no display both scanned it, and REAPER rendered. With
  jrp's trial of its source, built for 64-bit Arm, on an Ubuntu desktop, that
  is what the item waited for
  ([record](../docs/archive/reviews/2026-12-27-release-evidence-1.5.0.md#the-linux-window-by-architecture)).

- Tests (TEST-32): a new item for pluginval's editor tests on Linux, which
  still pass `--skip-gui-tests` although the plug-in now has a window there.

## Done

- [x] **VST3-13 — Editor window on Linux.** 28 December 2026: in the
  released Linux package since 1.5.0, from the Qt 6 or the GTK 4 already on
  the computer, and tried in REAPER and Ardour (#892, #917); the three
  faults the desktop trial found are pull request #916
  ([the window on Linux](../docs/use/plugin-window.md#on-linux)).
