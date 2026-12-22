<!-- SPDX-License-Identifier: GPL-2.0-or-later -->
# Linux plug-in window: embedding trial, 22 December 2026

A throwaway trial for the
[Linux plug-in window plan](../../../project/plans/2026-12-22-linux-plugin-window.md#trial-of-22-december-2026),
which holds its results. It is not Convolver code and nothing here ships:
the programs show that controls from a second process can sit in a plain
X11 window, take clicks and typing, and give a screen reader their list.

- `host.c`: a stand-in host, a bare Xlib window with no XEmbed support. It
  starts a window program with its window's id and one end of a socket pair,
  and prints what the program sends back.
- `window.c`: native GTK 3 controls. `SPIKE_MODE=reparent` is the variant
  the plan recommends (an ordinary GTK window moved into the host's);
  unset uses GtkPlug; `floating` is a window of its own.
  `SPIKE_TAKE_FOCUS=1` takes the keyboard focus on a click.
- `window4.c`: the same controls in GTK 4, whose X11 window is made
  unmanaged and moved into the host's. Run with `GDK_BACKEND=x11`, and
  `GSK_RENDERER=cairo` for its plain renderer.
- `qwindow.cpp`: the same controls in Qt 6 Widgets. `SPIKE_XLIB=1` moves the
  window in as the GTK programs do (the variant whose controls a screen
  reader can list); unset uses Qt's foreign parent; `SPIKE_FLOATING=1` is a
  window of its own. Read its list with `QT_LINUX_ACCESSIBILITY_ALWAYS_ON=1`.
- `webwindow.c`: the same controls as a web page in a WebKitGTK view.
- `run.sh TAG`: runs one variant under Xvfb (with Openbox when `SPIKE_WM=1`),
  clicks and types with xdotool, and writes `out-TAG.txt`, `mem-TAG.txt`
  and `shot-TAG.png`. `SPIKE_PROGRAM=webwindow` picks the web view.
- `a11y.sh` and `a11y.py`: list what a screen reader is offered (AT-SPI).
  Run as `dbus-run-session -- ./a11y.sh`.

Built on Ubuntu 24.04 with `libgtk-3-dev`, `libgtk-4-dev`, `qt6-base-dev`, `libwebkit2gtk-4.1-dev`, `xvfb`,
`xdotool`, `openbox`, `x11-utils`, `imagemagick`, `at-spi2-core`,
`gir1.2-atspi-2.0` and `python3-gi`:

```sh
cc -o host host.c -lX11
cc -o window window.c $(pkg-config --cflags --libs gtk+-3.0 x11)
cc -o window4 window4.c $(pkg-config --cflags --libs gtk4 x11)
g++ -std=c++17 -fPIC -o qwindow qwindow.cpp $(pkg-config --cflags --libs Qt6Widgets x11)
cc -Wno-deprecated-declarations -o webwindow webwindow.c $(pkg-config --cflags --libs gtk+-3.0 x11 webkit2gtk-4.1)
```

The pictures show each variant in the stand-in host's window:
[GTK 3](gtk-controls-in-plain-x11-host.png),
[GTK 4](gtk4-controls-in-plain-x11-host.png),
[Qt 6](qt6-controls-in-plain-x11-host.png) and the
[web page](web-page-in-plain-x11-host.png).
