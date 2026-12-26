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
| Toolkits | GTK 4.14.5 with its Cairo renderer; Qt 6.4.2. After CI's failures, GTK 4.22.4 as well: the same programs in a copy of Ubuntu 26.04 on this machine (`debootstrap`), which is what CI's machine has |
| Builds | Clang, Debug, with the address and undefined-behaviour sanitizers; GCC 13, Release, warnings as errors |

## Results

| Run | Qt 6 face | GTK 4 face |
| --- | --- | --- |
| The journey at 100%, 150% and 200% under Openbox, both builds | Passed | Passed |
| The journey at 100% under Mutter, both builds | Passed | Passed, after the fix below; before it the window showed its first picture for good |
| The journey at 100% under KWin, sanitizer build | Passed on 24 December | Passed |
| The journey at 100%, 150% and 200% under Openbox with GTK 4.22.4, GCC build | Not run | Passed, after the fix below; before it the window opened outside what the host shows |

All twelve `window` tests passed in each build at the end, one at a time.
The [independent review](https://github.com/jrp2014/convolver/pull/777#issuecomment-8053922803)
of that state (`f76228b`) then found three things that this record had
wrong or had missed, and CI's machine two more. They are
[below](#what-the-independent-review-and-ci-found), and the table of the
two faces compared has the figures measured after them.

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
| Its own source at `824ca8d` | 538 lines | 563 lines |
| From start to its window in the host's, GCC build, three rounds of 7 starts | 39 to 51 ms, medians 43 to 50 | 56 to 83 ms, medians 66 to 69 |
| Memory a second later | 31 MB | 28 to 29 MB |
| Threads | 3 | 6 |
| The program, stripped | 113 KB | 80 KB |
| Libraries it names, and has loaded when its window is up | 9, 71 | 12, 69 |
| Where a control is, for a screen reader or a magnifier | On the screen | Within the window only: every control is said to be at 0, 0 on the screen. GTK 4 offers no more on any desktop |
| Bypass set through the accessibility interface | Yes | No action is offered (GTK 4.14): the keyboard and the pointer set it |
| Tab from Bypass | Details, Choose Filter, Bypass | Details, Choose Filter, the filter's name, Bypass |
| At 150% | Everything is half as large again | Text is half as large again; boxes, margins and the check mark stay as at 100%. GTK scales windows by whole numbers |
| An odd size of the host's window at 200% | Filled exactly | Filled exactly |
| The file dialog | Qt's own; on a GNOME desktop GTK's, on a connection of its own, which the keyboard's return waits for | GTK's own, on the window's connection. `GtkFileChooserDialog`, deprecated since GTK 4.10: its replacement cannot be made to belong to another program's window |
| The toolkit's X11 calls | Supported | Deprecated since GTK 4.18; the face silences the warnings for its file |

The time and memory first written here for the GTK 4 face were 88 to 119
ms and 94 to 95 MB, three times the Qt face's memory. Most of that was
not GTK: see the first point below.

Pictures after a refused file, at 100% and 150%:
[GTK 4 at 100%](gtk4-at-100.png), [Qt 6 at 100%](qt6-at-100.png),
[GTK 4 at 150%](gtk4-at-150.png), [Qt 6 at 150%](qt6-at-150.png).

## What the independent review and CI found

- **The first figures measured a graphics driver.** GDK readies OpenGL
  when it opens an X11 display, whichever renderer then draws, and the
  face draws with GTK's plain renderer (Cairo). On this machine that
  loaded Mesa's driver for no graphics card: about 65 MB, nine threads
  and half the time to start, and two lines of the driver's in the host's
  output at each start. The face now tells GDK to leave OpenGL alone
  (`GDK_DISABLE=gl` since GTK 4.16, `GDK_DEBUG=gl-disable` before) when it
  draws with Cairo. A user's own choice of renderer stands, and then
  OpenGL is readied as before.
- **A file name that is not UTF-8 ended the GTK 4 program.** A name on
  Linux is any bytes. Told one in another encoding (`sal\xf3n.wav`), GTK
  4.14 ended the program as it offered the name to a screen reader, at
  once or when one read it; the Qt face showed the name with a mark in
  place of the byte and went on. The host and the sound were unharmed.
  The GTK face now makes every text valid first and shows the same mark.
  The journey gained a stand-in for the plug-in that tells each face such
  a name, in the heading, two tooltips and a refusal, and fails if the
  face ends.
- **Keys typed into GTK's file dialog race its completion of names.**
  Typed one by one on a busy machine, a path arrived with an ending that
  the dialog had worked out for fewer letters (`room.wavwav`). That is
  what failed one run here, and all four GTK tests when four ran at once,
  as CI runs them. It is GTK's dialog, not the face. The test now types
  the first letter, which says that the keyboard is the dialog's, and
  puts the path in in one piece, as a paste does.
- **GTK 4.22 moves its own window out of the host's.** GDK keeps a place
  for each of its windows, for a new one the middle of the screen, and
  since some GTK after 4.14 it sets that place again whenever it resizes
  the window itself, as it does when the window is first shown. The X
  server takes the place as one in the host's window, so on CI's machine
  the window opened at 1000, 717 in an area 560 wide: nothing of it
  showed, until the host next resized its window. Reproduced here with
  GTK 4.22.4. The face now puts its window back whenever it is moved in
  the host's, after which GDK leaves it there. The journey moves the
  window away and waits for it to come back, which fails without the
  fix on GTK 4.14 as well.
- **Mutter 50 manages Wayland alone.** On Ubuntu 26.04 (CI's machine)
  `mutter --x11` takes no window, so the two tests under Mutter run only
  where an older Mutter is installed, as here. To guard the stopped
  picture everywhere, every run of the journey now adds to Openbox's
  list of what it supports the one name that makes GDK wait
  (`_NET_WM_FRAME_DRAWN`). With the face's fix taken out, the journey
  under Openbox then fails as it does under Mutter.
- **GDK can end the program with an X error when the host destroys its
  window.** The reviewer saw it once in 30 destructions: GDK had a
  request of its own on the way for a window already gone, and wrote
  nine lines into the host's output. The plug-in logged nothing wrong
  and the window reopened each time. GDK owns the X error handler, so
  the face cannot take this over; the Qt face has no such path. Left as
  it is.
- **GTK wrote a line into the host's output at each opening of the file
  dialog** ("mapped without a transient parent": the dialog belongs to
  the host's window, which is not GTK's). The face leaves that one line
  out of what GTK writes.
- Four rules of the GTK face had no test that failed without them, and
  have one now: Bypass told by the plug-in is not sent back as the
  user's change; the keyboard is not taken after a dialog that a restore
  closed; a click behind the open dialog changes nothing; and a tooltip
  is shown letter for letter (the name used before was one that GTK's
  markup refuses whole, so it showed nothing).

## What the test itself got wrong

Three more faults of the test came out earlier, none of the faces':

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
- GTK 4.6 (Ubuntu 22.04), and the versions between 4.14 and 4.22. CI's
  job builds and runs both faces with the GTK of its own image, 4.22 on
  Ubuntu 26.04; the pull request says how its runs went. The run with
  GTK 4.22 here used programs built against GTK 4.14.
- Mutter 50 and a GNOME 50 desktop, where a host's X11 window is
  XWayland's.
- GTK's OpenGL and Vulkan renderers: the face asks for Cairo unless the
  user's environment names another.
- A machine with a graphics card: what readying OpenGL costs there was
  not measured, and the face no longer does it.
