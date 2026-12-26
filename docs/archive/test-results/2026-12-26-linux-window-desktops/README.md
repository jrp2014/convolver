<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Linux window prototype in Wayland sessions, three hosts, the portal's dialog and Orca, 26 December 2026

The two window programs of PLUG-112 (pull request 777, Qt 6 and GTK 4)
had been run under window managers on a plain X server, and the Qt one in
Ardour. The
[plan](../../../project/plans/2026-12-22-linux-plugin-window.md#what-step-1-checks-in-real-hosts)
still owed a Wayland session, more hosts, the desktop portal's file
dialog and a screen reader. This is what a cloud machine could show of
them, and [what it could not](#not-checked-and-what-a-cloud-machine-cannot-show).
It ships nothing: this is evidence for the plan, not a host report, so
[host compatibility](../../../project/host-compatibility.md) is unchanged.

## What was run

| | |
| --- | --- |
| Machine | A cloud container, Ubuntu 24.04, x86-64, with no graphics device, sound device, screen, keyboard or pointer. Beside it a copy of Ubuntu 26.04 (`debootstrap`, entered with `chroot`), where the programs built on 24.04 ran against 26.04's libraries. |
| Build | The branch at `5aee4b6`, GCC, Release, FFTW, no sanitizers: the VST3 bundle with both window programs beside its library. The last runs in Wayland sessions had the Qt face's [fix](#what-came-of-it); the hosts, the portal and Orca were run before it. |
| Ubuntu 24.04 | Mutter 46.2, KWin 5.27.11, Openbox 3.6.1, Xwayland 23.2.6, Qt 6.4.2, GTK 4.14.5 |
| Ubuntu 26.04 | Mutter 50.1, KWin 6.6.7, Xwayland 24.1.10, Qt 6.10.2, GTK 4.22.4 |
| Hosts | Ardour 8.4.0 and Carla 2.5.8 from Ubuntu 24.04; Qtractor 1.7.1 built from its tag, on JACK's dummy driver. All three on Xvfb under Openbox. |
| Portal | xdg-desktop-portal 1.18.4 with xdg-desktop-portal-gtk 1.15.1, and Qt's portal platform theme (`qt6-xdgdesktopportal-platformtheme` 6.4.2, `QT_QPA_PLATFORMTHEME=xdgdesktopportal`) |
| Screen reader | Orca 46.1 with speech-dispatcher 0.12, speaking to no sound device; what it said is read from its debug file |
| How | The pointer and the keys through `xdotool` (the X server's XTEST), the controls through the accessibility interface, windows through `xwininfo`, `xprop` and `wmctrl`, what loaded from the Convolver log and the test host's saved state. **Nothing was listened to.** |

Neither Wayland session is a whole GNOME or Plasma desktop: the
compositor ran alone (`mutter --headless --wayland --virtual-monitor
2560x1600`, `kwin_wayland --virtual --xwayland`), with no shell, panel or
settings service. Both window programs ask their toolkit for X11
(`QT_QPA_PLATFORM=xcb`, `GDK_BACKEND=x11`), so in these sessions the
host's window, the holder and the program's window are all windows of
the compositor's X server, XWayland.

## Wayland sessions

The automated journey
([`tests/window/faces_test.py`](../../../../tests/window/faces_test.py))
gained two choices for `--window-manager`, `mutter-wayland` and
`kwin-wayland`, which start the compositor in place of Xvfb and a window
manager. [`runs.txt`](runs.txt) lists every run whose log was kept, in
order, with its result.

| Session | Qt 6 face | GTK 4 face |
| --- | --- | --- |
| GNOME, Mutter 46.2 (24.04), 100% | Passed | Passed |
| GNOME, Mutter 46.2, 150% | Not run | Passed |
| GNOME, Mutter 46.2, 200% | Passed once the test was mended | Passed, but for one run of eight, see [the keyboard](#what-came-of-it) |
| KDE, KWin 5.27.11 (24.04), 100% | Passed | Passed |
| GNOME, Mutter 50.1 (26.04), 100% and 150% | Passed | Passed |
| GNOME, Mutter 50.1, 200% | Passed once the test was mended | Passed once the test was mended |
| KDE, KWin 6.6.7 (26.04), 100% and 200% | Passed | Passed |

The last three rows were run again with the test and the Qt face as
committed, twice each under Mutter and once under KWin, and all sixteen
runs passed. So did both faces at 200% under Mutter 46, and under Openbox
on 26.04.

Two things limit what these runs show. `xdotool`'s pointer and keys are
made inside XWayland and the compositor never sees them, so what a
compositor does with a real click (raise the window, give it the
keyboard) was not exercised: the compositor acted only as XWayland's
window manager. And KWin needed two things that are this machine's, not
the window's: its file capability removed (`setcap -r`; in a container it
could not start with it) and software composing (`KWIN_COMPOSE=Q`; with
OpenGL and no graphics device the X server it starts ends at once).

CTest now runs each face once in GNOME's session where `mutter` and
`Xwayland` are installed (`window.face.qt6.wayland`,
`window.face.gtk4.wayland`). All fourteen window tests passed here in the
sanitizer build, four at a time.

## Three hosts

Each host was driven on Xvfb under Openbox, with both faces in turn
(`CONVOLVER_WINDOW_FACE`). "Followed" means the holder and the program's
window had the host's new size, read with `xwininfo`.

| | Ardour 8.4 | Carla 2.5.8 | Qtractor 1.7.1 |
| --- | --- | --- | --- |
| The window | Opens in Ardour's plug-in window, 700 × 340 with Ardour's strip | Opens in "Convolver (GUI)", 560 × 220 (`carla-single`, the plug-in in Carla's bridge program) | Opens in "Convolver - Track 1" |
| Bypass by a click, then Space | Both toggle it, and the status word follows | The same | The same |
| Choose Filter | The dialog belongs to the host's window and has the keyboard; the chosen file loads (the log's "Loaded a filter" line) and the keyboard returns to Convolver's window | The same | The same |
| The host's window resized | Followed, larger and smaller | Followed | Followed (GTK face; not tried with Qt) |
| The window closed with the dialog open and a file named | Ardour hides it: the dialog went, nothing loaded, the program stayed. Reopened: the same program, the earlier filter, no old dialog, and a new choice loads | Closing Carla's window ends Carla | Qtractor removes the view: the dialog and the program went |
| The window program ended from outside | The log says which signal and that closing and reopening starts it again; that did (GTK face) | Not tried | Not tried |
| The host killed | No window program left | No window program left | No window program left |

The GTK face had not been in a real host before. Pictures:
[Ardour with the GTK face](ardour-8.4-gtk4.png),
[Carla with the GTK face](carla-2.5.8-gtk4.png),
[Qtractor with the Qt face](qtractor-1.7.1-qt6.png).

## The portal's file dialog

With Qt's portal platform theme the Qt face's dialog is drawn by another
program, `xdg-desktop-portal-gtk`. It belonged to the host's window and
had the keyboard, the chosen file loaded, and the keyboard returned to
Convolver's window.

**The face cannot close that dialog.** After the test host hid its
window, and again after it restored a project, the portal's dialog stayed
on the screen. Qt ends its own object and has no hold on the other
program's window. A file then chosen in it was not loaded (the saved
state did not change), which is right, and **nothing was logged**: the
answer never reaches the plug-in. The GTK face is not affected: it shows
GTK's own dialog and never asks the portal. Not fixed here. A face that
asked the portal itself could close its request; that is a larger change
and belongs with the choice of face.

## Orca

Orca read both faces in the repository's test host. In the Qt face: "Bypass
check box checked" and its description, "not checked" after Space, then
by Tab "Details read only text" with its words, "Choose Filter… push
button" and its description, and Bypass again; in the dialog "File name:
text"; after it "Convolver", "Choose Filter… push button". In the GTK
face the same, and also the filter's name as a stop of its own ("room.wav
selected label") and "Choose Filter dialog".

- The status word (**Active**, **Bypassed**, **Load failed**) is reached
  by Tab in neither face, and the filter's name is not in the Qt face.
  Both are in the list a screen reader is offered, which the journey
  reads.
- A filter that has just loaded is not announced. The user hears the
  button again and must go to Details to learn what loaded.
- GTK adds "opens popup" to Details and to its labels, which have a menu.

None of these is changed here: they are for the step that builds the
real window.

## What came of it

- **The failures at 200% under Mutter were the test's.** It moved a
  dialog to a fixed place "clear of the button", and clicked the first
  window after a second had opened. Mutter puts the host's windows
  elsewhere than Openbox and KWin do, and Mutter 50 keeps a dialog whole
  on the screen wherever it is sent, so at 200% the dialog, or the second
  window, covered the button and took the click. The test now moves a
  dialog to one side of the point it is about to click, asks the X server
  which window is at that point, and brings the first window forward
  before clicking it, as a person would.
- **A click on Choose Filter in the instant after Escape did nothing (Qt
  face, fixed).** Found while looking for the cause above. Qt deletes a
  closed dialog a little later, and until then the face took it for an
  open one and raised it. The journey gave Escape and the click in one
  command and passed, because the program had always dealt with Escape
  before the click reached it. It now holds the window program
  (`SIGSTOP`) while the two arrive, so that the program reads them
  together: the Qt face then failed under Openbox too, and passes with
  the fix (the face forgets its dialog when the dialog says it has
  finished). The GTK face already did that, and passed held. A person can
  hardly click that fast; a machine slow enough to leave both waiting
  shows it.
- **CI's first run of the Wayland tests found one more fault of the
  test's.** On `182911d` `window.face.qt6.wayland` passed and
  `window.face.gtk4.wayland` failed, "timed out waiting for the dialog
  opened again to get the keyboard". With the program held, the dialog
  that Escape is about to close is still on the screen when the test
  looks for the reopened one, and the test took it for that. Brought
  about here by waking the program late: 0.06 s late the step failed, and
  0.5 s late it passed without having looked at the new dialog at all.
  The test now takes only a window that was not there before; both faces
  pass at both delays, and the step still fails with the Qt face's fix
  taken out.
- **Once, the keyboard stayed with the host's window after the dialog
  closed** (GTK face, Mutter 46, 200%): one run of the eight of that kind
  whose logs are kept, and none of the others. Not explained. Suspected,
  not shown: the compositor handed the keyboard to the host's window
  after the face had looked and taken it, which the tenth of a second it
  waits is there to avoid; at 200% with no graphics device the compositor
  is slow. A real desktop is the place to look for it.
- **The portal's dialog** and **the three notes from Orca**, above.

## Not checked, and what a cloud machine cannot show

- **Sound.** No host played anything that was listened to or rendered:
  only the log and the saved state say what loaded.
- **A real session.** GNOME Shell or Plasma with their settings services,
  a graphics device, a real monitor, fractional scaling set in the
  desktop's own settings (the journey imitates a scale through the
  toolkits' settings), two monitors at different scales, and a real
  keyboard and pointer, which is the only way the compositor's own
  handling of a click is exercised.
- **Hosts not run:** REAPER, Ardour 9, Bitwig Studio, and any host
  installed as a Flatpak or Snap, where the window program would start
  inside the host's sandbox.
- **Not tried in the hosts that were run:** a project saved, closed and
  reopened with the window open; two instances; a scaled desktop;
  Qtractor's resize with the Qt face; an input method; drag and drop.
- **The Qt face with KDE's own file dialog,** which Qt shows on Plasma.
- macOS and Windows builds are unaffected and were not run.

[`tests/window/desktop_try.sh`](../../../../tests/window/desktop_try.sh)
prepares an Ubuntu desktop for the first two groups and prints the steps
to do by hand there. [The trial on an Ubuntu desktop](../2026-12-26-linux-window-ubuntu-vm/README.md),
the same day, is what came of it.
