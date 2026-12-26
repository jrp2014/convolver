<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# PLUG-112

## For contributors

- The [Linux plug-in window plan](../docs/project/plans/2026-12-22-linux-plugin-window.md)
  compares the toolkits a Linux window could use and proposes a window
  program that the plug-in starts and the host shows inside its plug-in
  window; the [trial](../docs/archive/test-results/2026-12-22-linux-window-trial/README.md)
  behind it is archived, and so is the
  [VSTGUI view tried beside the prototype](../docs/archive/test-results/2026-12-24-linux-window-vstgui-trial/README.md)
  on 24 December 2026. PLUG-112 is its step 1, the prototype. The plan
  absorbs the filter chooser proposal of 21 December 2026 (pull request
  770): what hosts offer today, four convolution plug-ins' choosers, the
  file dialog and sandboxes, use without a display, the host journeys that
  count as working and the LV2 checks.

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
  Hiding the editor also closes its file dialog and invalidates any
  pending choice, even if the host has already shown the editor again.
  The plug-in itself keeps one plain X11 window in the host's for as long
  as the view is attached
  ([the holder](../docs/project/plans/2026-12-22-linux-plugin-window.md#the-holder)),
  through libxcb, which it loads only when a host opens the window: the
  plug-in's library still names no desktop library, and scans, loads and
  plays without a display.

- The prototype's journey also passes under GNOME's and KDE's window
  managers, and with GTK's file dialog, which Qt shows on a GNOME desktop
  ([the record](../docs/archive/test-results/2026-12-24-linux-window-managers/README.md)).
  With that dialog the keyboard went to the host when it closed; the
  window now waits for the dialog to go, and `window.face.qt6.gtk-dialog`
  runs the journey with it where Qt's GTK platform theme is installed.

- The prototype has a second window program, drawn with GTK 4
  (`convolver-window-gtk4`, built where GTK 4 is installed and started
  when `CONVOLVER_WINDOW_FACE=gtk4` names it), to the same messages and
  behaviour as the Qt 6 one, and the same journey runs against both in
  CI. The journey gained for both: Tab going round the window's
  controls, the host's window at an odd size at 200%, what is drawn
  following a control on a screen that says what GNOME's says (where the
  GTK 4 window had stopped at its first picture), and a stand-in for the
  plug-in that tells each face a file name that is not UTF-8. Where a
  Mutter before version 50 is installed, each face also runs once under
  it. [The record](../docs/archive/test-results/2026-12-25-linux-window-gtk4-face/README.md)
  has the two side by side.

- The prototype was tried on 26 December 2026 as far as a cloud machine
  allows: both window programs in GNOME's and KDE's Wayland sessions, in
  Ardour 8.4, Carla 2.5.8 and Qtractor 1.7.1, with the desktop portal's
  file dialog and with the Orca screen reader
  ([the record](../docs/archive/test-results/2026-12-26-linux-window-desktops/README.md),
  which also lists what still needs a real desktop). The journey can now
  run in a Wayland session (`--window-manager mutter-wayland` or
  `kwin-wayland`), and CTest runs each program once in GNOME's where
  `mutter` and `Xwayland` are installed. One fault was fixed: in the Qt 6
  program a click on **Choose Filter…** in the instant after its dialog
  closed did nothing. Left open: Qt cannot close the portal's dialog when
  the host hides its window, and three notes on what Orca reads.
  `tests/window/desktop_try.sh` prepares an Ubuntu desktop for what is
  left (sound, a real pointer and keyboard, the desktop's own scaling,
  Orca speaking), prints the steps and gathers a report.

- That script was run on 26 December 2026 on an Ubuntu 26.04 desktop
  (GNOME on Wayland, 64-bit Arm, in a virtual machine) with Ardour 9
  ([the record](../docs/archive/test-results/2026-12-26-linux-window-ubuntu-vm/README.md)).
  Both window programs played the filter, took **Bypass** by a click and
  by Space, and got the keyboard back after the file dialog five times in
  five; a session saved with the Qt 6 program reopened as it was. Two
  automated tests of the GTK 4 program failed there. The cause: with the
  font that "sans" means on an Ubuntu desktop (Noto Sans, at 10 points)
  GTK 4.22's Cairo renderer leaves a pixel or two of a line's earlier
  words beside the new ones. The GTK 4 program now draws its windows
  whole each time, the journey checks for such leftovers and asks for
  Noto Sans, and CI's window job installs it. The journey also ends the
  helper programs that a desktop's file services start through its
  session bus, which had kept two tests waiting.

- A pull request that changes only the Linux window's folders
  (`plugins/window/`, `tests/window/`) runs the VST3 workflow alone, and a
  ready one stays on the Linux jobs
  ([one format's pull requests](../docs/develop/ci.md#pull-requests-for-one-plug-in-format)).

## Decisions: Direction

- **22 December 2026.** The Linux plug-in window is prototyped as a
  separate window program that the plug-in starts, with Qt 6, GTK 4 and
  web-page faces: step 1 of the
  [Linux window plan](../docs/project/plans/2026-12-22-linux-plugin-window.md#steps),
  PLUG-112. It ships nothing and runs ahead of the choice of 10 November
  2026 that the Linux window waits until Linux VST3 users ask. jrp picks
  the face, or the VSTGUI fallback, from its record; until then the choice
  of 25 October 2026 (VSTGUI as a stop-gap on Linux) stood unreplaced (his
  choice of 24 December is below).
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
- **22 December 2026.** The plug-in owns the holder, the window of
  Convolver's that stays in the host's whatever the window program does
  ([the holder](../docs/project/plans/2026-12-22-linux-plugin-window.md#the-holder)):
  jrp chose it over a second program that would own it, on five
  conditions. XCB on a connection private to the opening, not Xlib; every
  X11 operation on the editor thread through the host's run loop; no
  watcher program, kept connection or `XKillClient`; scanning and rendering
  without an X server or installed desktop libraries; and tests of repeated
  opening, the window program crashing, the host destroying its window,
  several instances and the X server's places for clients coming back,
  against a deliberately limited X server. The second program stays in
  reserve if a connection inside the host proves unreliable. This replaces
  "no desktop libraries in the plug-in" with "no toolkit, and libxcb loaded
  only when a window opens".
- **22 December 2026.** The [Linux window plan](../docs/project/plans/2026-12-22-linux-plugin-window.md)
  is the one plan for VST3-13 and LV2-6. The filter chooser proposal of 21
  December 2026 (pull request 770) is closed once its useful material is in
  that plan: filter selection, refusal messages and what still plays; the
  file dialog and sandboxes, including files that configurations refer to;
  keyboard access and use without a display; VST3's missing chooser as
  distinct from LV2's host-provided one; and VSTGUI as a fallback with the
  compact window as an option. VST3-13 and LV2-6 stay open for
  implementation.
- **24 December 2026.** The Linux plug-in window stays a separate window
  program drawn with Qt 6, and is not moved to a VSTGUI view inside the
  host. jrp asked for the two to be compared first and chose with
  [both tried side by side](../docs/archive/test-results/2026-12-24-linux-window-vstgui-trial/README.md)
  in a plain X11 host and two Ardours: opening the VSTGUI view with the X
  server's places for clients all taken ended the host, its file dialog
  held the host's window thread until it closed, a screen reader was given
  nothing, and the plug-in no longer loaded with one desktop library
  absent; the window program passed each of those. His answer was to that
  one question, the route. It is the later choice where it differs from
  that of 25 October 2026 (VSTGUI as a stop-gap on Linux). He was not
  asked about, and did not change, the order of fallbacks he set on 22
  December (above) or which face the program has (Qt 6, GTK 4 or the web
  page), which is still to pick.
- **24 December 2026.** The window program always starts without the
  host's `LD_LIBRARY_PATH` and `LD_PRELOAD`, in every host
  ([what the window program is given](../docs/project/plans/2026-12-22-linux-plugin-window.md#what-the-window-program-is-given)).
  jrp turned down an exception that would give it back the environment
  Ardour's packages save before changing it: that is a detail of Ardour's
  launcher and no public contract, one rule behaves the same in every
  host and is what Carla does for the programs it starts, and the only
  user it would help runs Ardour's package with a Qt found through
  `LD_LIBRARY_PATH` alone. The log says what happened if anyone does, and
  the rule can be looked at again then.
- **24 December 2026.** The GTK 4 face is added to the prototype before
  the Qt 6 window program is merged. Asked what should happen next to its
  pull request, with three reviews answered and its checks passed, jrp
  chose that over readying it for merge as it was and over keeping it a
  draft until someone tries it on a real desktop. It stays a draft; the
  face is still to pick, now with
  [both side by side](../docs/project/plans/2026-12-22-linux-plugin-window.md#the-two-faces-side-by-side).
