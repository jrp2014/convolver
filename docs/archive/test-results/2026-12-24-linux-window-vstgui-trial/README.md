<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Linux window: the Qt window program beside a VSTGUI view, 24 December 2026

jrp asked on 24 December 2026 for the separate Qt window program of
PLUG-112 (pull request 777) to be compared with a small VSTGUI view before
going further with it. This is what was built and run, and what was only
read. With it in hand he chose the same day to keep the Qt window program
([the plan's decisions](../../../project/plans/2026-12-22-linux-plugin-window.md#decisions)).
It ships nothing: this is evidence for the plan, not a host report for a
release, so [host compatibility](../../../project/host-compatibility.md)
is unchanged.

## What was compared

Two builds of the VST3 plug-in from commit `9b1880f`, with the same five
controls and the same texts: **Choose Filter…**, the filter's name, the
status word, **Bypass** and the explanation.

| | |
| --- | --- |
| Qt window program | Pull request 777 as it stood. The plug-in puts one plain window in the host's and starts `convolver-window-qt6`, which draws the controls with the system's Qt 6 (6.4.2). |
| VSTGUI view | A throwaway view of 318 lines drawn by VSTGUI inside the host's process, as VSTGUI plug-ins do: [the patch](vstgui-trial-on-9b1880f.patch), which applies on `9b1880f` and was never on a pushed branch. VSTGUI 4.15.1 at the commit that VST3 SDK 3.8.1 pins (`5db2722`, July 2026). |
| Machine | A cloud container, Ubuntu 24.04, x86-64, no sound card |
| Display | Xvfb, Openbox, a session D-Bus and the accessibility bus. No compositor, no Wayland. |
| Hosts | The repository's small X11 host (`convolver_vst3_x11_host`), Ardour 8.4.0 (Ubuntu's package) and the unreleased snapshot of Ardour's source that calls itself 9.12 (commit `886b88f`; Ardour has made no 9.12 release). Both Ardours on the Dummy backend. |
| How | The pointer and keyboard through `xdotool`, the controls read through AT-SPI as a screen reader reads them, windows read with `xwininfo` and `xprop`, a debugger for where a thread waited, and the Convolver log. Nothing was listened to. |

To build the view: apply the patch, check out the SDK's `vstgui4`
submodule, install the development files of xcb-util, xcb-cursor,
xcb-keysyms, xcb-xkb, xkbcommon-x11, X11-xcb and Wayland (VSTGUI's build
asks for Wayland's and for a C compiler even for X11), and configure with
`-DCONVOLVER_BUILD_VST3=ON -DCONVOLVER_LINUX_VSTGUI_TRIAL=ON` in place of
`-DCONVOLVER_BUILD_LINUX_WINDOW=ON`. Setting `CONVOLVER_TRIAL_FAULT` to
the path of a file that exists makes the view's timer abort, which stood
in for a crash in the window.

## Results

Every cell was seen in a run unless it says "read".

| | Qt window program | VSTGUI view |
| --- | --- | --- |
| Our code | 3,186 lines in the plug-in and the program, 5,196 lines of tests | 318 lines, no tests. VSTGUI's library, about 54,000 lines, is compiled into the plug-in |
| Parts | The view, a holder window on its own X11 connection, a second process, a socket protocol, and the code that starts, stops and collects the program | One window in the host's process. One X11 connection for every Convolver window in the process, kept in VSTGUI's static state. Zenity or KDialog for the file dialog |
| Opening | Shown in all three hosts | Shown at once in both Ardours. In the plain X11 host it stayed unmapped and blank until something else woke its X11 connection (2 of 2 openings) |
| Closing, hiding and showing, reopening | Worked. No window program was left after either Ardour quit | Worked |
| Resizing | Follows the host's window | Follows the host's window |
| A long filter name | Bypass stays in view. The name is shortened in its middle and given whole in the tooltip and to a screen reader | Bypass stays in view. The name is cut at its end |
| Host shutdown | Both Ardours quit cleanly with the window open | The same |
| Keyboard | Tab moves, Space presses the button and ticks Bypass | Tab moves and Return presses. Space does nothing: VSTGUI's buttons and check boxes take Return only |
| Keyboard after the dialog closes | Back with the window, in all three hosts | With the window in both Ardours, where Space then did not reach the transport. With the host's own window in the plain host after a cancelled dialog |
| File dialog | Qt's dialog, transient for the host's window. The host keeps running while it is open | VSTGUI starts `/usr/bin/zenity` or `/usr/bin/kdialog` (with neither, no dialog). The dialog is not transient for the host's window. The host's window thread waits until it closes |
| Screen reader | The button, name, status, check box, details and the file dialog are listed | Nothing is listed, not even an application |
| Look | The desktop's theme, fonts and scale | Drawn by VSTGUI in colours the view chooses. Nothing of the desktop's theme or scale is read |
| A crash in the window | The host and the audio go on. The plug-in's own window says the window has stopped, the log names the signal, and showing the host's window again brings it back | The host ends. Seen twice: the deliberate fault, and VSTGUI's own on a full X server |
| What the plug-in's library needs to load | libsndfile, FFTW and the C and C++ runtime (15 libraries in all). libxcb is loaded only when a window opens | Those and 20 more that it names itself: X11, SM, ICE, Xext, xcb and four xcb helpers, xkbcommon and xkbcommon-x11, GLib, GObject, cairo, three of Pango's, HarfBuzz, fontconfig and FreeType (63 in all) |
| Loading without a desktop | Unchanged from today | Ardour 8.4's scanner found the plug-in with no display. With `libxcb-cursor` absent it could not load the plug-in at all |
| Size, stripped | 1.79 MB, and 86 KB for the program | 2.64 MB |
| A program it starts | `convolver-window-qt6`, without the host's `LD_LIBRARY_PATH` and `LD_PRELOAD` | Zenity or KDialog, without `LD_LIBRARY_PATH` (VSTGUI removes it) |
| Wayland | An X11 window, so XWayland with an X11 host such as Ardour | The same. VST 3.8.0 adds interfaces for a host to offer a Wayland window (read); Ardour's source has neither |
| Other formats | The same program can serve LV2 and CLAP (read) | The view is VST3's; each other format needs its own glue (read) |

"Both" means the check was run with each window in that host.

| Check | Plain X11 host | Ardour 8.4 | Ardour snapshot |
| --- | --- | --- | --- |
| Opening | Both | Both | Both |
| File dialog opened and cancelled, the transport rolling in Ardour | Both | Both | Both |
| Choosing a file, a refused file, a long name | Both | | |
| Bypass by pointer, Tab, Space and Return | Both | | |
| Resizing | Both | Both | |
| Hiding and showing the host's window | Both | Both | |
| Closing and reopening the view | Both | | |
| What a screen reader is given | Both | Both | |
| A crash in the window | Both | Qt program only | |
| First opening on a full X server | Both | | |
| Quitting the host with the window open | | Both | Both |
| Scanning with no display, and with a library absent | | VSTGUI only | |

Four results in detail:

- **A full X server.** The server (`-maxclients 64`) was filled until it
  refused clients, then a view was opened for the first time in the
  process. With VSTGUI the host ended with status 139, and the kernel log
  had the fault at address 0 in `libxcb-cursor.so.0`: VSTGUI does not check
  that its X11 connection opened. With the Qt program the view refused,
  the log said "Convolver's window could not be shown this time: cannot
  open the X11 display", the host ran on, and the next opening showed the
  window.
- **The file dialog.** With VSTGUI's dialog open, a debugger showed
  Ardour's main thread in `read()` under `VSTGUI::X11::FileSelector::run`.
  Two pictures of Ardour's clock taken 1.5 s apart with the transport
  rolling were identical; with the Qt program's dialog open they differed.
  The same in the snapshot.
- **A blank window in the plain host.** VSTGUI maps its window when the
  host sends an XEmbed message or when it sees a property event on its own
  window, and it reads events only when its connection's descriptor
  becomes readable. The window appeared as soon as another program changed
  a property on it. A reading of why, not proved: in a host with no XEmbed
  the event had already been read into the X11 library's queue, so nothing
  woke the connection. Ardour sends XEmbed messages.
- **A library absent.** This machine had no `libxcb-cursor.so.0` until
  VSTGUI's build needed it. With the file hidden from Ardour 8.4's
  scanner, the scanner said "Could not load VST3 plugin" and "Cannot load
  VST3 module".

## Pictures

Each sheet has the Qt window program's window and the VSTGUI view's.

| Picture | Shows |
| --- | --- |
| [1-in-ardour-8.4.png](1-in-ardour-8.4.png) | Both in Ardour 8.4 |
| [2-refused-file-at-least-size.png](2-refused-file-at-least-size.png) | Both with a refused file, at the least size |
| [3-long-filter-name.png](3-long-filter-name.png) | Both with a long filter name |
| [4-file-dialogs.png](4-file-dialogs.png) | Qt's dialog and VSTGUI's Zenity dialog |
| [5-window-program-crashed.png](5-window-program-crashed.png) | What the plug-in shows after the Qt window program was killed |
| [6-in-ardour-9-build.png](6-in-ardour-9-build.png) | Both in the Ardour snapshot |

## Read, not tried

- **Wayland.** The SDK's `pluginterfaces/gui/iwaylandframe.h` marks
  `IWaylandHost` and `IWaylandFrame` as host interfaces released in VST
  3.8.0. Ardour's source at `886b88f` has neither. Neither window was run
  under XWayland for this comparison.
- **Accessibility.** VSTGUI's Linux sources hold no accessibility code
  (searched at `5db2722`).
- **Ardour's own packages.** They start Ardour with `LD_LIBRARY_PATH`
  naming their own libraries (`tools/linux_packaging/ardour.sh.in`). A
  VSTGUI view in that process would use Ardour's copies of any library
  both bring. Only Ubuntu's package and a build from source were run, and
  both use the system's libraries.
- **Not tried at all:** GNOME, KDE, a real screen reader such as Orca,
  the VSTGUI view at a desktop scale other than 100%, REAPER, Bitwig,
  Qtractor and Carla.

## What VSTGUI would have needed

None of it was built: a second library holding VSTGUI, loaded only when a
window opens, so that scanning and rendering keep working without desktop
libraries; a file dialog that does not hold the host's window thread,
which means starting and following a helper program after all; a check on
the X11 connection before VSTGUI uses it, as a change to VSTGUI's source;
an accessibility layer written from nothing, or an accepted gap against
the macOS and Windows windows; Space on buttons and check boxes, the
desktop's scale and dark mode, each by hand; and tests of the kind the
window program has.

Sources read: VSTGUI's `vstgui/lib/platform/linux/x11fileselector.cpp`,
`x11frame.cpp`, `x11platform.cpp` and `README.md` in
[steinbergmedia/vstgui](https://github.com/steinbergmedia/vstgui) at
`5db2722`; the SDK's `iwaylandframe.h`; Ardour's source at `886b88f`.
