<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-112

## For contributors

- The [Linux plug-in window plan](../docs/project/plans/2026-12-22-linux-plugin-window.md)
  compares the toolkits a Linux window could use and proposes a window
  program that the plug-in starts and the host shows inside its plug-in
  window; the [trial](../docs/archive/test-results/2026-12-22-linux-window-trial/README.md)
  behind it is archived. PLUG-112 is its step 1, the prototype.

## Decisions: Direction

- **22 December 2026.** The Linux plug-in window is prototyped as a
  separate window program that the plug-in starts, with Qt 6, GTK 4 and
  web-page faces: step 1 of the
  [Linux window plan](../docs/project/plans/2026-12-22-linux-plugin-window.md#steps),
  PLUG-112. It ships nothing and runs ahead of the choice of 10 November
  2026 that the Linux window waits until Linux VST3 users ask. jrp picks
  the face, or the VSTGUI fallback, from its record; until then the choice
  of 25 October 2026 (VSTGUI as a stop-gap on Linux) stands unreplaced.
