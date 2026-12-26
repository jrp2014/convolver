<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Linux window prototype in Ardour, 22 December 2026

The prototype of the Linux plug-in window (PLUG-112, step 1 of the
[Linux window plan](../../../project/plans/2026-12-22-linux-plugin-window.md))
used by hand in Ardour's own plug-in window, in a released version and in an unreleased snapshot. It ships nothing: this is
evidence for the plan, not a host report for a release, so
[host compatibility](../../../project/host-compatibility.md) is unchanged.

## What was run

| | |
| --- | --- |
| Machine | A cloud container, Ubuntu 24.04.5, x86-64, no sound card |
| Display | Xvfb 21.1.12 at 1600 × 1000, Openbox 3.6.1, a session D-Bus and the accessibility bus. No compositor. Ardour was not run under Wayland; [under XWayland](#under-xwayland) has what was. |
| Hosts | Ardour 8.4.0 (Ubuntu's package `1:8.4.0+ds1-2ubuntu8`), and an unreleased snapshot of Ardour's source that calls itself 9.12 (commit `886b88f`, built with `tests/plugins/ardour_build.py` of pull request 778). Ardour has made no 9.12 release: the `9.12` tag that pointed at this commit was removed, as its developers said on [their tracker](https://tracker.ardour.org/view.php?id=10605#c30998) on 22 December 2026. Both on the Dummy backend at 48 kHz with 1024-frame blocks. |
| Plug-in | The VST3 bundle built from this branch without sanitizers (`RelWithDebInfo`, FFTW, `CONVOLVER_BUILD_LINUX_WINDOW=ON`), with `convolver-window-qt6` beside its library. Qt 6.4.2. Commits `cbe6dd4` and `ab62d90` for the first part in Ardour 8.4, `065a2e0` for the rows marked with it and for all of the snapshot. |
| Session | Two audio tracks, "Convolver" and "Second", each with one Convolver. Filters: short synthetic stereo WAV files, and a 16-byte file that is not audio for the refusal. |
| How | The pointer and keyboard through `xdotool`, the controls read through AT-SPI as a screen reader reads them, windows read with `xwininfo` and `xprop`, and the Convolver log. Nothing was listened to. |

## Results

| Step | Ardour 8.4 | Ardour snapshot `886b88f` |
| --- | --- | --- |
| Open the plug-in window | Convolver's window fills Ardour's area under its toolbar | The same |
| Click Bypass, and press Space on it with the pointer elsewhere | Bypass changes, Status follows, the transport does not start | Click: the same. Space: not tried |
| Choose Filter | The dialog is transient for Ardour's plug-in window, modal, and has the keyboard. The chosen file loads and is named. | The same |
| After the dialog closes | At `cbe6dd4` the window manager gave the keyboard to Ardour's editor, and Space started the transport. Since `ab62d90` the keyboard returns to the control that had it. | The keyboard returns: Space opened the dialog again |
| A file that is not audio, in the second instance | "Problem: Could not load “notes.wav”." with the fix and the cause; the first instance's window is unchanged | Not tried |
| Drag the plug-in window larger and smaller | The window follows to the pixel. Ardour holds it at 560 × 260 or more with its toolbar. | The same |
| Two instances open ([picture](ardour-8.4-two-instances.png)) | Each window shows its own instance | Not tried |
| Desktop scale 200% (`QT_SCALE_FACTOR=2`) ([picture](ardour-8.4-scale-200.png)) | The plug-in asks for 1120 × 440 and Ardour gives it | Not tried |
| Close the plug-in window and open it again | Ardour only hides its window: the view is told nothing either time, and the same program shows the same window | The same |
| Save, quit and reopen the session with the window open | The window, the filter and Bypass come back, at the saved size | The window, filter and Bypass came back on opening the 8.4 session |
| Quit Ardour, and `kill -9` it | No window program is left either time | Quit: none left. Kill: not tried |
| `kill -9` the window program, before `065a2e0` | Ardour destroys the window it gave the plug-in. Closing and reopening the plug-in window shows an empty one until the session is reopened. | Read in the source (`libs/tk/ytk/gtksocket-x11.c`: an unhandled `plug-removed` destroys the socket, and `gtk2_ardour/vst3_x11_plugin_ui.cc` does not handle it) |
| `kill -9` the window program, at `065a2e0` | Ardour's window stays, empty, and the log says why. Nothing starts by itself. Closing and reopening the plug-in window brings Convolver's window back with the filter and Bypass, and Bypass and resizing work in it. | The same ([picture](ardour-snapshot-back-after-kill.png)) |
| `kill -9` the window program, with the note a stopped window shows (the commit after `c9c8629`) | Not tried | The stopped window says that it has stopped, that audio is not affected and that closing and reopening it brings it back; reopening it does |
| The same with the holder owned by the plug-in (the commit after `394d72c`, [below](#the-holder-owned-by-the-plug-in)) | Ardour's window stays and says that Convolver's has stopped. Closing it with its close button and double-clicking the processor brings Convolver's window back in the same holder, with the filter and Bypass. | The same ([stopped](ardour-snapshot-stopped.png), [back](ardour-snapshot-back-after-kill.png)); Bypass and resizing work in the window that came back |
| Quit Ardour, and `kill -9` it, with the holder owned by the plug-in | Quit after the above: no window program and no window of the plug-in's left | `kill -9` with the window open: the same |

The findings that changed the prototype are in the plan's
[one opening](../../../project/plans/2026-12-22-linux-plugin-window.md#one-opening):
the keyboard after a dialog, a host that only hides its window, and the
holder for a host that destroys its own window with the program's.

### The holder owned by the plug-in

Up to `c018b11` the window program made the holder and the X server kept
it, and a second start of the program (a watcher) waited for the host to
show its window. The independent review found that this used up one of the
X server's places for clients whenever a host was killed, so the plug-in
now owns the holder through an X11 connection of its own
([the holder](../../../project/plans/2026-12-22-linux-plugin-window.md#the-holder)).
The last two rows of the table were run with that build, late on 22
December 2026, in both Ardours with the saved session: the window tree was
Ardour's socket window, the plug-in's holder in it and the Qt window in
the holder; after `kill -9` of the window program the holder stayed with
its three lines; the window came back in the same holder from a new
program. The two pictures of the snapshot are from this run. The rows
above it were not run again with this build.

## Under XWayland

The same build of the plug-in in the tests' own host
(`convolver_vst3_x11_host`), on the X server of a headless Weston 13.0.0
(Xwayland 23.2.6) instead of Xvfb and Openbox, at the commit after
`c9c8629`, so with the holder as the window program then made it; not run
again with the holder owned by the plug-in:

| Step | Result |
| --- | --- |
| Open the window | The window program's window fills the holder, and the holder the host's area. The controls are listed for a screen reader, and Bypass set through that interface reaches the plug-in. |
| `kill -9` the window program in a host that destroys its window as Ardour does | The host's window stays, and the holder says that the window has stopped. A watcher waited, as the design then had it. |
| Hide the host's window and show it again | Convolver's window comes back |
| Resize the host's area | The holder and the window follow to the pixel |
| Remove the view | No program is left |

The pointer and the keyboard could not be tried: a headless Weston has no
input devices, and Xwayland ended with a segmentation fault at the first
synthetic pointer move (`xdotool mousemove`), which is the tool's and the
set-up's limit, not the prototype's. So clicks, focus, the file dialog and
the keyboard under XWayland are in the list below.

## Not checked here

These need a person at a Linux desktop:

- a desktop with a compositing window manager (GNOME, KDE Plasma), and a
  Wayland session, where Ardour and the window program both run through
  XWayland: clicks, focus and typing, the file dialog's place and
  stacking, tooltips, scale factors set by the desktop instead of
  `QT_SCALE_FACTOR`;
- the desktop's own file dialog (through the portal) instead of Qt's;
- Orca speaking the controls, not only the list it is given;
- sound: that Bypass and a loaded filter are heard;
- a host that ships its own libraries and sets `LD_LIBRARY_PATH` for
  itself, as Ardour's own packages do (`tools/linux_packaging/ardour.sh.in`
  in Ardour's source). Both Ardours here used the system's libraries. In
  these trials the window program inherited the host's environment whole;
  since 23 December 2026 it is started without `LD_LIBRARY_PATH` and
  `LD_PRELOAD`
  ([what the window program is given](../../../project/plans/2026-12-22-linux-plugin-window.md#what-the-window-program-is-given)),
  which the tests check with broken copies of Qt's libraries in such a
  folder. A real package's other settings for its own toolkit still reach
  the program and are not tried;
- REAPER, Qtractor, Carla and Bitwig, none of which was tried.
