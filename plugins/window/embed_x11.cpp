// SPDX-License-Identifier: GPL-2.0-or-later
#include "embed_x11.hpp"
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <array>
#include <cerrno>
#include <cstdlib>
#include <poll.h>
#include <string_view>

namespace convolver::window {
namespace {
// Xlib reports a request's failure to one handler for the whole process:
// the calls below set this one for their own requests and put the
// toolkit's back.
bool request_failed = false;
int note_failure(Display*, XErrorEvent*) {
    request_failed = true;
    return 0;
}

// Runs `requests` and says whether the server accepted them all.
template <class Requests> bool accepted(Display* display, Requests&& requests) {
    XSync(display, False);
    request_failed = false;
    const auto previous = XSetErrorHandler(note_failure);
    requests();
    XSync(display, False);
    XSetErrorHandler(previous);
    return !request_failed;
}
} // namespace

std::string display_problem() {
    const char* name = std::getenv("DISPLAY");
    Display* display = XOpenDisplay(nullptr);
    if (display) {
        XCloseDisplay(display);
        return {};
    }
    return name && *name ? std::string("cannot open the X11 display \"") + name + "\""
                         : std::string("no X11 display: DISPLAY is not set");
}

namespace {
// What marks a window as the holder, for a later program to find.
constexpr const char* holder_mark = "_CONVOLVER_WINDOW_HOLDER";

Window holder_of(Display* display, Window parent) {
    const Atom mark = XInternAtom(display, holder_mark, False);
    Window found = 0;
    accepted(display, [&] {
        Window root = 0, above = 0, *children = nullptr;
        unsigned int count = 0;
        if (!XQueryTree(display, parent, &root, &above, &children, &count))
            return;
        for (unsigned int i = 0; i < count && !found; ++i) {
            Atom type = 0;
            int format = 0;
            unsigned long items = 0, left = 0;
            unsigned char* data = nullptr;
            if (XGetWindowProperty(display, children[i], mark, 0, 0, False, AnyPropertyType, &type,
                                   &format, &items, &left, &data) == Success &&
                type != 0)
                found = children[i];
            if (data)
                XFree(data);
        }
        if (children)
            XFree(children);
    });
    return found;
}
} // namespace

Window hold(Display* display, Window parent) {
    const auto size = area_of(display, parent);
    if (!size)
        return 0;
    if (const Window holder = holder_of(display, parent)) {
        resize_in_host(display, holder, size->width, size->height);
        accepted(display, [&] { XMapWindow(display, holder); });
        return holder;
    }
    // Made on a connection of its own that is closed at once: what a
    // connection in this mode made stays when it closes, so the holder
    // does not go when this program does.
    Display* maker = XOpenDisplay(XDisplayString(display));
    if (!maker)
        return 0;
    XSetCloseDownMode(maker, RetainPermanent);
    const bool made = accepted(maker, [&] {
        XSetWindowAttributes attributes{};
        // As the host's window looks, while nothing is in it; and outside
        // the care of a host that manages its window's children (a GTK
        // socket), as the face's own window is.
        attributes.background_pixmap = ParentRelative;
        attributes.override_redirect = True;
        const Window holder = XCreateWindow(maker, parent, 0, 0, size->width, size->height, 0,
                                            CopyFromParent, InputOutput, CopyFromParent,
                                            CWBackPixmap | CWOverrideRedirect, &attributes);
        const unsigned char set = 1;
        XChangeProperty(maker, holder, XInternAtom(maker, holder_mark, False), XA_CARDINAL, 8,
                        PropModeReplace, &set, 1);
        XMapWindow(maker, holder);
    });
    XCloseDisplay(maker);
    return made ? holder_of(display, parent) : 0;
}

void let_go(Window parent) {
    Display* display = XOpenDisplay(nullptr);
    if (!display)
        return;
    // Not XDestroyWindow(): the connection that made the holder is kept by
    // the X server, in one of its limited places for clients, until it is
    // ended by one of its resources.
    if (const Window holder = holder_of(display, parent))
        accepted(display, [&] { XKillClient(display, holder); });
    XCloseDisplay(display);
}

bool place_in_host(Display* display, Window own, Window parent) {
    return accepted(display, [&] {
        XSetWindowAttributes attributes{};
        attributes.override_redirect = True;
        XChangeWindowAttributes(display, own, CWOverrideRedirect, &attributes);
        XReparentWindow(display, own, parent, 0, 0);
    });
}

void take_keyboard(Display* display, Window own, unsigned long time) {
    // A window that is not viewable (the host has just hidden its own)
    // cannot take it: the server's refusal is not an error here.
    accepted(display,
             [&] { XSetInputFocus(display, own, RevertToParent, static_cast<Time>(time)); });
}

void resize_in_host(Display* display, Window own, unsigned width, unsigned height) {
    if (width && height)
        accepted(display, [&] { XMoveResizeWindow(display, own, 0, 0, width, height); });
}

void tell_place(Display* display, Window own) {
    accepted(display, [&] {
        XWindowAttributes attributes{};
        Window child = 0;
        int x = 0, y = 0;
        if (!XGetWindowAttributes(display, own, &attributes) ||
            !XTranslateCoordinates(display, own, attributes.root, 0, 0, &x, &y, &child))
            return;
        XEvent event{};
        event.xconfigure.type = ConfigureNotify;
        event.xconfigure.display = display;
        event.xconfigure.event = own;
        event.xconfigure.window = own;
        event.xconfigure.x = x;
        event.xconfigure.y = y;
        event.xconfigure.width = attributes.width;
        event.xconfigure.height = attributes.height;
        event.xconfigure.border_width = 0;
        event.xconfigure.above = 0;
        event.xconfigure.override_redirect = attributes.override_redirect;
        XSendEvent(display, own, False, StructureNotifyMask, &event);
    });
}

void watch_place(Display* display, Window host) {
    // This program's own interest in the host's window: the host's own
    // selection of events on it is untouched.
    accepted(display, [&] { XSelectInput(display, host, StructureNotifyMask); });
}

void make_transient(Display* display, Window dialog, Window host) {
    accepted(display, [&] { XSetTransientForHint(display, dialog, host); });
}

std::optional<Area> area_of(Display* display, Window parent) {
    Window root = 0;
    int x = 0, y = 0;
    unsigned int width = 0, height = 0, border = 0, depth = 0;
    bool got = false;
    const bool there = accepted(display, [&] {
        got = XGetGeometry(display, parent, &root, &x, &y, &width, &height, &border, &depth) != 0;
    });
    if (!there || !got || width == 0 || height == 0)
        return std::nullopt;
    return Area{width, height};
}

void follow(Display* display, Window parent) {
    accepted(display, [&] { XSelectInput(display, parent, StructureNotifyMask); });
}

Window host_window(Display* display, Window parent) {
    const Atom state = XInternAtom(display, "WM_STATE", False);
    Window found = parent;
    Window current = parent;
    // Upwards to the root: the window the window manager manages carries
    // WM_STATE; without a window manager, the outermost is the host's.
    for (int depth = 0; depth < 64; ++depth) {
        Window root = 0, above = 0, *children = nullptr;
        unsigned int count = 0;
        Atom type = 0;
        int format = 0;
        unsigned long items = 0, left = 0;
        unsigned char* data = nullptr;
        bool managed = false;
        const bool there = accepted(display, [&] {
            if (XGetWindowProperty(display, current, state, 0, 0, False, AnyPropertyType, &type,
                                   &format, &items, &left, &data) == Success)
                managed = type != 0;
            if (data)
                XFree(data);
            if (!XQueryTree(display, current, &root, &above, &children, &count))
                above = 0;
            if (children)
                XFree(children);
        });
        if (!there)
            break;
        found = current;
        if (managed || above == 0 || above == root)
            break;
        current = above;
    }
    return found;
}

namespace {
// What a stopped opening shows in the holder while a watcher waits: the
// plug-in's window is otherwise empty, with the reason only in the log.
// Drawn with the X server's own font, as the watcher starts no toolkit:
// small, not scaled with the desktop, and not read by a screen reader.
constexpr std::array<std::string_view, 3> stopped_note{
    "Convolver's window has stopped. Audio is not affected.",
    "Close this window and open it again to bring it back.",
    "The Convolver log says why it stopped.",
};

class Note {
  public:
    Note(Display* display, Window holder) : display_(display), holder_(holder) {
        if (!holder_)
            return;
        // The larger of the server's fixed fonts where it has both.
        for (const char* name : {"9x15", "fixed"})
            if (!font_)
                font_ = XLoadQueryFont(display_, name);
        XWindowAttributes attributes{};
        const bool there = accepted(display_, [&] {
            if (!XGetWindowAttributes(display_, holder_, &attributes))
                attributes.depth = 0;
            XSelectInput(display_, holder_, ExposureMask);
        });
        if (!there || !font_ || attributes.depth == 0)
            return;
        // Black on white whatever the host's window looks like; opaque
        // where the window has an alpha channel.
        const int screen = DefaultScreen(display_);
        const unsigned long opaque = attributes.depth == 32 ? 0xff000000UL : 0;
        XGCValues values{};
        values.foreground = BlackPixel(display_, screen) | opaque;
        values.background = WhitePixel(display_, screen) | opaque;
        values.font = font_->fid;
        accepted(display_, [&] {
            gc_ = XCreateGC(display_, holder_, GCForeground | GCBackground | GCFont, &values);
        });
        draw();
    }
    Note(const Note&) = delete;
    Note& operator=(const Note&) = delete;
    // Taken away again: a window that starts fills the holder, and one
    // that does not must not leave the note under a state it no longer
    // describes.
    ~Note() {
        accepted(display_, [&] {
            if (gc_) {
                XFreeGC(display_, gc_);
                XClearWindow(display_, holder_);
            }
            if (font_)
                XFreeFont(display_, font_);
        });
    }
    void handle(const XEvent& event) {
        if (event.type == Expose && event.xexpose.window == holder_ && event.xexpose.count == 0)
            draw();
    }
    void resize(unsigned width, unsigned height) {
        if (holder_)
            resize_in_host(display_, holder_, width, height);
    }

  private:
    void draw() {
        if (!gc_)
            return;
        accepted(display_, [&] {
            const int margin = 12;
            const int line = font_->ascent + font_->descent + 4;
            int y = margin + font_->ascent;
            for (const std::string_view text : stopped_note) {
                XDrawImageString(display_, holder_, gc_, margin, y, text.data(),
                                 static_cast<int>(text.size()));
                y += line;
            }
        });
    }
    Display* display_;
    Window holder_;
    XFontStruct* font_ = nullptr;
    GC gc_ = nullptr;
};

// The watcher's wait, with the note shown: see wait_until_shown().
Waited wait_with(Display* display, Window parent, Window host, int socket, Note& note,
                 Waited result) {
    for (bool waiting = result == Waited::shown; waiting;) {
        while (waiting && XPending(display) > 0) {
            XEvent event;
            XNextEvent(display, &event);
            note.handle(event);
            if (event.type == MapNotify &&
                (event.xmap.window == parent || event.xmap.window == host)) {
                waiting = false;
            } else if (event.type == DestroyNotify && event.xdestroywindow.window == parent) {
                result = Waited::gone;
                waiting = false;
            } else if (event.type == ConfigureNotify && event.xconfigure.window == parent &&
                       event.xconfigure.width > 0 && event.xconfigure.height > 0) {
                // No window program is there to keep the holder the size
                // of the host's window.
                note.resize(static_cast<unsigned>(event.xconfigure.width),
                            static_cast<unsigned>(event.xconfigure.height));
            }
        }
        if (!waiting)
            break;
        std::array<pollfd, 2> ready{{{ConnectionNumber(display), POLLIN, 0}, {socket, POLLIN, 0}}};
        if (::poll(ready.data(), ready.size(), -1) < 0 && errno != EINTR)
            return Waited::left;
        // Before the closing of its other end: what was sent before that
        // (leave) is read first.
        if (ready[1].revents & POLLIN)
            return Waited::told;
        if (ready[1].revents & (POLLHUP | POLLERR | POLLNVAL))
            return Waited::left;
        // The X server has gone, and every window with it.
        if (ready[0].revents & (POLLHUP | POLLERR | POLLNVAL))
            return Waited::gone;
    }
    return result;
}
} // namespace

Waited wait_until_shown(Window parent, int socket) {
    Display* display = XOpenDisplay(nullptr);
    if (!display)
        return Waited::no_display;
    const Window host = host_window(display, parent);
    const bool there = accepted(display, [&] {
        XSelectInput(display, parent, StructureNotifyMask);
        if (host != parent)
            XSelectInput(display, host, StructureNotifyMask);
    });
    Waited result = there ? Waited::shown : Waited::gone;
    {
        // The holder is made here if the program that ended had made none.
        Note note(display, there ? hold(display, parent) : 0);
        result = wait_with(display, parent, host, socket, note, result);
    }
    XCloseDisplay(display);
    return result;
}
} // namespace convolver::window
