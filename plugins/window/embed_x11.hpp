// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112 (a prototype): the one place where a face's window goes into the
// host's X11 window, for the faces whose toolkits make X11 windows (Qt 6,
// GTK 4, and GTK 3 under the web face). The trial behind the plan found
// that each toolkit's own embedding (Qt's foreign parent, GTK's plug) hides
// the controls from screen readers, while an ordinary window of the
// toolkit's, taken out of the window manager's care and given the host's
// window as its parent, keeps them listed: so that is what this does, in
// plain Xlib on the toolkit's own connection.
#pragma once
#include <optional>
#include <string>

// Xlib's own names for its connection and for a window's number, declared
// here so that a face need not include Xlib's headers, whose macros (None,
// Bool, CursorShape) break the toolkits' own.
extern "C" {
struct _XDisplay; // NOLINT(bugprone-reserved-identifier): Xlib's name.
}

namespace convolver::window {
using XDisplay = ::_XDisplay;
using XWindow = unsigned long;
// Why no X11 display can be opened, for the plug-in's log, before a
// toolkit tries and ends the program in its own way; empty when one can.
std::string display_problem();
// Makes `own`, a realized top-level window of the toolkit's that is not yet
// shown, a child of the host's `parent` at its top left, outside the window
// manager's care. False when the host's window is not there (any more).
bool place_in_host(XDisplay* display, XWindow own, XWindow parent);
// The holder: a plain window that fills the host's `parent` and that the
// face's window goes into, instead of into `parent` itself. It outlives
// the program that makes it (the X server keeps it until `parent` is
// destroyed or let_go() destroys it), because some hosts take the first
// window put into theirs as the plug-in's window for good and destroy
// their own when it goes: Ardour's toolkit does. Without the holder a
// window program that ended would take the host's window with it, and no
// later start could show anything until the host made a new view.
// hold(): the holder in `parent`, made if it has none; 0 when `parent` is
// not there. let_go(): destroys it, on a connection of its own, when the
// host takes the view out of its window.
XWindow hold(XDisplay* display, XWindow parent);
void let_go(XWindow parent);
// Gives `own` the keyboard. The window manager does not, as the window is
// not its to manage, and without it typing follows the pointer: called on
// each click in the window, with the click's own time from the X server
// (`time`, in its milliseconds). The server's "now" will not do: a dialog
// that the same click opens is given the keyboard by the window manager at
// the click's time, which the server refuses as older than "now", and the
// dialog would open without the keyboard.
void take_keyboard(XDisplay* display, XWindow own, unsigned long time);
// Gives `own`, placed in the host's window, the size the host gave. The
// window manager has no say, so the size is set on the window itself.
void resize_in_host(XDisplay* display, XWindow own, unsigned width, unsigned height);
// Tells the toolkit where on the screen `own` now is, as a window manager
// tells the windows it manages: with a ConfigureNotify event of its own
// making. X11 reports only the place inside the host's window (0, 0), so
// without this a toolkit that works in screen positions (Qt) puts tooltips
// and pop-ups, and the positions it gives screen readers and magnifiers, at
// the screen's top left. Called when the pointer enters the window and when
// the window gets the keyboard, as nothing tells it that the host's window
// has moved (see watch_place() for a toolkit that can read the X server's
// events itself).
void tell_place(XDisplay* display, XWindow own);
// Asks the X server to tell this program when `host` (host_window()) is
// moved or resized: the program then calls tell_place(), so that the
// toolkit knows where its window is without waiting for the pointer.
void watch_place(XDisplay* display, XWindow host);
// The host's window is the one source of this window's size and lifetime
// (the plan's "Who owns what"). area_of(): the size of `parent` now, in the
// screen's pixels; nothing when it is not there (any more). follow():
// asks the X server to tell this program when `parent` is resized
// (ConfigureNotify) or destroyed (DestroyNotify), so the program fills it
// whatever the host tells the plug-in, and ends with it.
struct Area {
    unsigned width = 0, height = 0;
};
std::optional<Area> area_of(XDisplay* display, XWindow parent);
void follow(XDisplay* display, XWindow parent);
// For a watcher (the plan's "One opening"): waits, on an X11 connection of
// its own and without a toolkit, until the X server says that the host has
// shown its window again: that `parent`, or the host's top-level window
// above it, has been mapped. A host that only hides its plug-in window on
// closing it (Ardour) tells the plug-in nothing when it shows the window
// again, and this is how the plug-in learns of it. While it waits it
// says in the holder, in the X server's own font, that the window has
// stopped and that closing and reopening it brings it back.
enum class Waited {
    shown,      // The host has shown its window again.
    told,       // The plug-in has sent something: read it, then wait again.
    gone,       // `parent` was destroyed, or is not there.
    left,       // The other end of `socket` closed: the plug-in has gone.
    no_display, // No X11 display can be opened.
};
Waited wait_until_shown(XWindow parent, int socket);
// Says that the dialog window `dialog` belongs to `host` (host_window()).
void make_transient(XDisplay* display, XWindow dialog, XWindow host);
// The host's own top-level window above `parent`: what a dialog is
// transient for, so that the window manager keeps it in front of the host.
XWindow host_window(XDisplay* display, XWindow parent);
} // namespace convolver::window
