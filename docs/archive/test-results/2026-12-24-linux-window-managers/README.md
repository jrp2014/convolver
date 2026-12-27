<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Linux window prototype under GNOME's and KDE's window managers, 24 December 2026

The Qt 6 window program of PLUG-112 (pull request 777) had only been run
under Openbox. Its automated journey
([`tests/window/faces_test.py`](../../../../tests/window/faces_test.py): the
controls through the accessibility interface, the pointer and the
keyboard, the file dialog, a refused file, resizing, a second instance,
the host closing first, the program killed) was run here under the window
managers of GNOME and KDE Plasma, and with the file dialog that Qt shows
on a GNOME desktop. It ships nothing: this is evidence for the
[Linux window plan](../../../project/plans/2026-12-22-linux-plugin-window.md#the-windows-place-and-the-keyboard),
not a host report, so
[host compatibility](../../../project/host-compatibility.md) is unchanged.

## What was run

| | |
| --- | --- |
| Machine | A cloud container, Ubuntu 24.04, x86-64 |
| Display | Xvfb at 2560 × 1600, a session D-Bus and the accessibility bus, as the test starts them. No Wayland. |
| Window managers | Openbox 3.6.1 (the test's own), Mutter 46.2 as an X11 window and compositing manager (`mutter --x11`), and KWin 5.27.11 (`kwin_x11`). The last two stood in for Openbox through a program of that name first in `PATH`. Neither is a GNOME or Plasma session: no shell, panel, settings service or portal ran. |
| Host | The repository's small X11 host (`convolver_vst3_x11_host`) from the sanitizer build |
| Toolkit | Qt 6.4.2; for GTK's dialog, Qt's GTK platform theme (`qt6-gtk-platformtheme` 6.4.2, GTK 3.24.41), chosen with `QT_QPA_PLATFORMTHEME=gtk3` |

## Results

| Run | Openbox | Mutter | KWin |
| --- | --- | --- | --- |
| The journey with Qt's own dialog, at 100% | Passed | Passed | Passed |
| The same at 150% | Passed | Passed | Passed |
| The journey with GTK's dialog, at 100%, before the fix below | Failed, not every run | Failed | Failed |
| The same with the fix | Passed | Passed | Passed |

Two things came of it.

- **The test took a window manager's frame for the dialog.** Mutter draws
  its frames from a program of its own, `mutter-x11-frames`, and gives
  each frame its window's title, so a search for a window titled "Choose
  Filter" found the frame first and the test said the dialog did not
  belong to the host's window. It did. The test now leaves such frames
  out. Nothing in the window program changed for Mutter or KWin.
- **After GTK's file dialog closed, the keyboard went to the host.** The
  window takes the keyboard back a tenth of a second after its dialog
  closes, unless it is with another program's window by then. GTK's
  dialog is shown by GTK's library on a connection of its own in the same
  process, and was still there at that moment, so it was taken for
  another program's window and the keyboard was left alone; the window
  manager then gave it to the host's window, where Space would start a
  transport. Seen under all three window managers. The window now looks
  again while the keyboard is with a window that its own process made on
  another connection. The fault was intermittent: GTK's dialog had gone
  by the first look in about half of its closes under Openbox (the
  independent review of `55f4e9e` counted 71 still there of 130, and 110
  of 130 under Mutter). The runs that found it were not counted: it was
  seen at least once under each window manager, and their logs were
  written over by later runs. Counted afterwards, with the fix taken out
  again, the journey, which then closed the dialog once, failed in three
  runs of four here (two of three under Openbox, one of one under Mutter)
  and two of four in the review. `keyboard-holder` in `vst3.editor` tests the rule
  directly and fails without it, and `keyboard-wait` there tests when the
  window looks again and what it does about what it finds, with no X
  server. `window.face.qt6.gtk-dialog` runs the
  journey in CI and now closes the dialog eight times. After the review
  each look became two, 20 ms apart, and with that the journey no longer
  tells whether the rule is there: with the rule taken out it passed three
  runs of three under Openbox, the dialog having gone by the second look
  at each of 24 closes.

With GTK's dialog one step is left out: closing the dialog and clicking
**Choose Filter…** in one breath. The X server orders a key for GTK's
connection and a click for Qt's only within each connection, so the test
cannot give them in a known order.

## Not checked here

- A whole GNOME or KDE Plasma session, and a file dialog that comes
  through the desktop portal.
- A Wayland session, with the host and the window program through
  XWayland. The headless Weston of
  [22 December](../2026-12-22-linux-window-ardour/README.md#under-xwayland)
  has no input devices, so nothing more could be run there.
- Ardour or any other real host under Mutter or KWin.
- Orca, sound, and the other points of the
  [list of 22 December](../2026-12-22-linux-window-ardour/README.md#not-checked-here).
