<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Linux window prototype: the GTK 4 face beside the Qt 6 face, 25 December 2026

jrp chose on 24 December 2026 to add the GTK 4 face to the prototype of
PLUG-112 (pull request 777) before it goes further. The face was written
to the same messages and behaviour as the Qt 6 face, control for control,
and both were put through the same automated journey
([`tests/window/faces_test.py`](../../../../tests/window/faces_test.py)).
It ships nothing: this is evidence for the choice of face in the
[Linux window plan](../../../project/plans/2026-12-22-linux-plugin-window.md#the-two-faces-side-by-side),
not a host report, so
[host compatibility](../../../project/host-compatibility.md) is unchanged.

## What was run

| | |
| --- | --- |
| Machine | A cloud container, Ubuntu 24.04, x86-64, four cores |
| Display | Xvfb at 2560 × 1600, a session D-Bus and the accessibility bus, as the test starts them. No Wayland. |
| Window managers | Openbox 3.6.1; Mutter 46.2 as an X11 window and compositing manager (`mutter --x11 --sm-disable`); KWin 5.27.11 (`kwin_x11`). None is a GNOME or Plasma session: no shell, panel, settings service or portal ran. |
| Host | The repository's small X11 host (`convolver_vst3_x11_host`) |
| Toolkits | GTK 4.14.5 with its Cairo renderer; Qt 6.4.2 |
| Builds | Clang, Debug, with the address and undefined-behaviour sanitizers; GCC 13, Release, warnings as errors |

## Results

| Run | Qt 6 face | GTK 4 face |
| --- | --- | --- |
| The journey at 100%, 150% and 200% under Openbox, both builds | Passed | Passed |
| The journey at 100% under Mutter, both builds | Passed | Passed, after the fix below; before it the window showed its first picture for good |
| The journey at 100% under KWin, sanitizer build | Passed on 24 December | Passed |

All twelve `window` tests passed in each build at the end. One run of the
GTK 4 journey at 150% in the GCC build failed before that, waiting for a
path typed into GTK's file dialog to appear in its box; it passed the next
three times unchanged. What the box showed was not kept, so the cause is
not known. The test now types the path again when the box shows something
else, and notes it in the record it keeps.

## What the GTK 4 face needed that the Qt 6 face did not

- **Its picture stopped under Mutter.** GDK draws a window's next picture
  only after the window manager has said that it showed the last one,
  where the window manager says such things. Mutter does. This window is
  put into the host's and is not the window manager's, so nothing was ever
  said: the window showed its first picture for good while its controls
  went on working, and every step of the journey passed but the one that
  measures what is drawn. The face now tells GDK not to wait
  (`gdk_x11_surface_set_frame_sync_enabled`, which GTK documents for an
  embedded window). Openbox says no such thing, so the journey under
  Openbox cannot show this: each face now has a test under Mutter, and the
  journey compares the check box's picture on the screen before and after
  Bypass is set, which fails with the fix taken out.
- **Tab stopped at Choose Filter.** The filter's name can be selected with
  the pointer. Told not to take the keyboard as well, as the Qt face's
  name is, the label stopped Tab at the control before it. The name is now
  one of Tab's stops, as selectable text is in GTK. The journey's new Tab
  step found this.

## What the GTK 4 face did not need

GTK asks the X server where its window is when it shows a tooltip, so the
face is told nothing when the host's window moves. The Qt face is told
each time (about 110 lines: the windows above the host's are watched and
Qt is sent the window's place). With that code taken out of the GTK face
its journey passed, so it is not there.

## The two faces compared

| Measure | Qt 6 face | GTK 4 face |
| --- | --- | --- |
| Its own source | 538 lines | 481 lines |
| From start to its window in the host's, GCC build, 7 starts | 35 to 50 ms, median 39 | 88 to 119 ms, median 101. The first start of a session took 697 ms, with the accessibility bus starting |
| Memory a second later | 31 MB | 94 to 95 MB |
| The program, stripped | 113 KB | 72 KB |
| Libraries it names, and loads in all | 9, 47 | 12, 68 |
| Where a control is, for a screen reader or a magnifier | On the screen | Within the window only: every control is said to be at 0, 0 on the screen. GTK 4 offers no more on any desktop |
| Bypass set through the accessibility interface | Yes | No action is offered (GTK 4.14): the keyboard and the pointer set it |
| Tab from Bypass | Details, Choose Filter, Bypass | Details, Choose Filter, the filter's name, Bypass |
| At 150% | Everything is half as large again | Text is half as large again; boxes, margins and the check mark stay as at 100%. GTK scales windows by whole numbers |
| An odd size of the host's window at 200% | Filled exactly | Filled exactly |
| The file dialog | Qt's own; on a GNOME desktop GTK's, on a connection of its own, which the keyboard's return waits for | GTK's own, on the window's connection. `GtkFileChooserDialog`, deprecated since GTK 4.10: its replacement cannot be made to belong to another program's window |
| The toolkit's X11 calls | Supported | Deprecated since GTK 4.18; the face silences the warnings for its file |

Pictures after a refused file, at 100% and 150%:
[GTK 4 at 100%](gtk4-at-100.png), [Qt 6 at 100%](qt6-at-100.png),
[GTK 4 at 150%](gtk4-at-150.png), [Qt 6 at 150%](qt6-at-150.png).

## What the test itself got wrong

Three faults of the test came out on the way, none of the faces':

- The folder of stand-in libraries that the host is given (so that the
  window program is seen to start without it) was given to the window
  manager too. Mutter draws its frames with GTK 4, could not load it, and
  left the host's window unshown. The host alone is given it now.
- A drawn name was measured as soon as a screen reader was told the new
  name, which under Mutter is a frame or two before the screen shows it.
  The test waits for two measurements that agree.
- GTK keeps its tooltip's window when it hides it, and the test looked for
  a new window without asking whether it was shown.

## Not checked here

- A whole GNOME or KDE Plasma session, a file dialog that comes through
  the desktop portal, XWayland, the Orca screen reader, and any real host:
  REAPER, Ardour, Qtractor and Carla were not run with the GTK 4 face.
- GTK 4.18 or later, where the X11 calls are deprecated, and GTK 4.6
  (Ubuntu 22.04). CI's job builds with the GTK of its own image.
- GTK's OpenGL and Vulkan renderers: the face asks for Cairo unless the
  user's environment names another.
