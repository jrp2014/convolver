// SPDX-License-Identifier: GPL-2.0-or-later
#include "embed_x11.hpp"
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <array>
#include <cerrno>
#include <cstdlib>
#include <poll.h>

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
    for (bool waiting = there; waiting;) {
        while (waiting && XPending(display) > 0) {
            XEvent event;
            XNextEvent(display, &event);
            if (event.type == MapNotify &&
                (event.xmap.window == parent || event.xmap.window == host)) {
                waiting = false;
            } else if (event.type == DestroyNotify && event.xdestroywindow.window == parent) {
                result = Waited::gone;
                waiting = false;
            }
        }
        if (!waiting)
            break;
        // The socket is not read here (the plug-in's hello waits in it):
        // only its other end closing is looked for, which poll() reports
        // whatever is asked.
        std::array<pollfd, 2> ready{{{ConnectionNumber(display), POLLIN, 0}, {socket, 0, 0}}};
        if (::poll(ready.data(), ready.size(), -1) < 0 && errno != EINTR) {
            result = Waited::left;
            break;
        }
        if (ready[1].revents & (POLLHUP | POLLERR | POLLNVAL)) {
            result = Waited::left;
            break;
        }
        if (ready[0].revents & (POLLHUP | POLLERR | POLLNVAL)) {
            result = Waited::gone; // The X server has gone, and every window with it.
            break;
        }
    }
    XCloseDisplay(display);
    return result;
}
} // namespace convolver::window
