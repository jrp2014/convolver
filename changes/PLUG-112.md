<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-112

## For contributors

- The [Linux plug-in window plan](../docs/project/plans/2026-12-22-linux-plugin-window.md)
  compares the toolkits a Linux window could use and proposes a window
  program that the plug-in starts and the host shows inside its plug-in
  window; the [trial](../docs/archive/test-results/2026-12-22-linux-window-trial/README.md)
  behind it is archived. PLUG-112 is its step 1, the prototype. The plan
  absorbs the filter chooser proposal of 21 December 2026 (pull request
  770): what hosts offer today, four convolution plug-ins' choosers, the
  file dialog and sandboxes, use without a display, the host journeys that
  count as working and the LV2 checks; VST3-13 and LV2-6 now point to it.

- The prototype itself (opt-in, `CONVOLVER_BUILD_LINUX_WINDOW`; nothing
  released is built with it): a Qt 6 window program that the VST3 plug-in
  starts and the host shows in its plug-in window, the VST3 view that owns
  it, and tests of both, in CI as the "Linux window prototype" job.
  [The Linux window prototype](../docs/develop/build.md#the-linux-window-prototype)
  says how to build and try it, and the plan's
  [who owns what](../docs/project/plans/2026-12-22-linux-plugin-window.md#who-owns-what)
  is its design: the host's X11 window alone decides the window's size and
  life, one opening has four states and is never restarted in place (after its
  program ends, the user reopening the window brings it back, also in a
  host that only hides its window and one that destroys its own window
  with the program's, as Ardour does both; until then the window says
  that it has stopped), a
  failure stays with its own opening unless it is evidence about the whole
  host, the window is sent a bounded summary instead of the whole report,
  and a file choice made before a project was restored is discarded.

## Decisions: Direction

- **22 December 2026.** The Linux plug-in window is prototyped as a
  separate window program that the plug-in starts, with Qt 6, GTK 4 and
  web-page faces: step 1 of the
  [Linux window plan](../docs/project/plans/2026-12-22-linux-plugin-window.md#steps),
  PLUG-112. It ships nothing and runs ahead of the choice of 10 November
  2026 that the Linux window waits until Linux VST3 users ask. jrp picks
  the face, or the VSTGUI fallback, from its record; until then the choice
  of 25 October 2026 (VSTGUI as a stop-gap on Linux) stands unreplaced.
- **22 December 2026.** After his reviews of the first prototype, jrp set
  its order: the lifecycle and the messages between the plug-in and the
  window program are designed first, with one owner for each piece of
  state
  ([who owns what](../docs/project/plans/2026-12-22-linux-plugin-window.md#who-owns-what)),
  and the code follows the design. The Qt 6 face lands first; the GTK 4
  face and the web page follow it and are not dropped. An ordinary window
  that the desktop manages, shown by the same program, is the first
  fallback if the window cannot be made to behave inside a host's own, and
  VSTGUI the second.
- **22 December 2026.** The [Linux window plan](../docs/project/plans/2026-12-22-linux-plugin-window.md)
  is the one plan for VST3-13 and LV2-6. The filter chooser proposal of 21
  December 2026 (pull request 770) is closed once its useful material is in
  that plan: filter selection, refusal messages and what still plays; the
  file dialog and sandboxes, including files that configurations refer to;
  keyboard access and use without a display; VST3's missing chooser as
  distinct from LV2's host-provided one; and VSTGUI as a fallback with the
  compact window as an option. VST3-13 and LV2-6 stay open for
  implementation.
