// SPDX-License-Identifier: GPL-2.0-or-later
#include "embed_x11.hpp"
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <cstdlib>
#include <unistd.h>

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

namespace {
// Whether `window` is in a top-level window that says this process made it
// (`_NET_WM_PID`, which toolkits set on theirs).
bool made_by_this_process(Display* display, Window window) {
    const Atom pid = XInternAtom(display, "_NET_WM_PID", False);
    Window current = window;
    for (int depth = 0; depth < 64 && current; ++depth) {
        Window root = 0, above = 0, *children = nullptr;
        unsigned int count = 0;
        Atom type = 0;
        int format = 0;
        unsigned long items = 0, left = 0;
        unsigned char* data = nullptr;
        bool said = false;
        long process = 0;
        const bool there = accepted(display, [&] {
            if (XGetWindowProperty(display, current, pid, 0, 1, False, XA_CARDINAL, &type, &format,
                                   &items, &left, &data) == Success &&
                type == XA_CARDINAL && format == 32 && items == 1) {
                said = true;
                process =
                    *reinterpret_cast<const long*>(data); // NOLINT: Xlib's 32-bit items are longs.
            }
            if (data)
                XFree(data);
            if (!XQueryTree(display, current, &root, &above, &children, &count))
                above = 0;
            if (children)
                XFree(children);
        });
        if (!there)
            return false;
        if (said)
            return process == static_cast<long>(::getpid());
        if (above == root)
            return false;
        current = above;
    }
    return false;
}
} // namespace

Keyboard keyboard_holder(Display* display, Window host, Window own, unsigned long id_mask) {
    Window with = 0; // None.
    int revert = 0;
    if (!accepted(display, [&] { XGetInputFocus(display, &with, &revert); }))
        return Keyboard::free;
    // None and PointerRoot (1) are no window, and the root is no program's.
    if (with <= 1 || with == DefaultRootWindow(display) || (with & ~id_mask) == (host & ~id_mask))
        return Keyboard::free;
    if ((with & ~id_mask) == (own & ~id_mask))
        return Keyboard::another;
    return made_by_this_process(display, with) ? Keyboard::leaving : Keyboard::another;
}

void recover_click(Display* display, Window parent, Window own, unsigned long id_mask) {
    Window focus = 0;
    int revert = 0;
    if (!accepted(display, [&] { XGetInputFocus(display, &focus, &revert); }) || focus <= 1 ||
        focus == own)
        return;

    // REAPER's proxy is a 1x1 child of the FX window. Checking just the
    // connection would also match the main window and every other chain.
    const Window host = host_window(display, parent);
    if ((focus & ~id_mask) != (host & ~id_mask))
        return;
    Window root = 0, above = 0, *children = nullptr;
    unsigned int count = 0;
    XWindowAttributes attributes{};
    if (!accepted(display,
                  [&] {
                      XGetWindowAttributes(display, focus, &attributes);
                      XQueryTree(display, focus, &root, &above, &children, &count);
                      if (children)
                          XFree(children);
                  }) ||
        above != host || attributes.width != 1 || attributes.height != 1)
        return;

    // The original press predates the host's last move. X ignores that
    // time without reporting an error. Recheck before using CurrentTime.
    accepted(display, [&] {
        Window still = 0;
        XGetInputFocus(display, &still, &revert);
        if (still == focus)
            XSetInputFocus(display, own, RevertToParent, CurrentTime);
    });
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

std::vector<Window> windows_above(Display* display, Window parent) {
    std::vector<Window> found;
    Window current = parent;
    for (int depth = 0; depth < 64; ++depth) {
        Window root = 0, above = 0, *children = nullptr;
        unsigned int count = 0;
        const bool there = accepted(display, [&] {
            if (!XQueryTree(display, current, &root, &above, &children, &count))
                above = 0;
            if (children)
                XFree(children);
        });
        if (!there || above == 0 || above == root)
            break;
        found.push_back(above);
        current = above;
    }
    return found;
}

void watch_place(Display* display, Window above) {
    // This program's own interest in the window: the host's and the window
    // manager's own selections of events on it are untouched.
    accepted(display, [&] { XSelectInput(display, above, StructureNotifyMask); });
}

void forget_place(Display* display, Window above) {
    // It may be gone already: the server's refusal is not an error here.
    accepted(display, [&] { XSelectInput(display, above, NoEventMask); });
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

} // namespace convolver::window
