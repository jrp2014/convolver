// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112 (a prototype): a small host with a real X11 window, for trying
// a face of the Linux window program with the real VST3 view, controller
// and processor (tests/window/faces_test.py drives it under a virtual
// display, and a person can run it on a desktop). It knows nothing of
// XEmbed, the least a host can offer: a top-level window with a strip of
// its own at the top and the plug-in's area under it.
//
// The face is the one CONVOLVER_WINDOW_FACE names, from beside this
// program. It reads commands from standard input, a line each:
//   size W H   resize the plug-in's area, as a user dragging the window
//   destroy    destroy the host's window without telling the view first
//   remove     tell the view its window is going, then destroy the window
//   attach     make the window again and attach the view
//   quit
// and writes a line to standard output for each thing a test waits for:
//   window TOP AREA        the X11 window IDs, after attaching
//   asked W H              the view asked for this size (and got it)
//   state bypass=0 status=Active filter=room.wav refused=...
//                          whenever the plug-in's own state changes
#include "linux_host.hpp"
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <iostream>
#include <sstream>
#include <string>
#include <unistd.h>

namespace {
using namespace convolver::vst3;
using namespace convolver::vst3::test;

constexpr int strip = 40; // The host's own part of its window.

struct HostWindow {
    explicit HostWindow(Display* display) : x(display) {}
    void make(int width, int height) {
        const int screen = DefaultScreen(x);
        top = XCreateSimpleWindow(x, RootWindow(x, screen), 80, 60, static_cast<unsigned>(width),
                                  static_cast<unsigned>(height + strip), 0, BlackPixel(x, screen),
                                  0x30363d);
        XStoreName(x, top, "Convolver test host");
        area = XCreateSimpleWindow(x, top, 0, strip, static_cast<unsigned>(width),
                                   static_cast<unsigned>(height), 0, BlackPixel(x, screen),
                                   WhitePixel(x, screen));
        XSelectInput(x, top, StructureNotifyMask | KeyPressMask);
        XMapWindow(x, area);
        XMapWindow(x, top);
        XSync(x, False);
    }
    void resize(int width, int height) {
        if (!top)
            return;
        XResizeWindow(x, top, static_cast<unsigned>(width), static_cast<unsigned>(height + strip));
        XResizeWindow(x, area, static_cast<unsigned>(width), static_cast<unsigned>(height));
        XSync(x, False);
    }
    void destroy() {
        if (top)
            XDestroyWindow(x, top);
        top = area = 0;
        XSync(x, False);
    }
    Display* x;
    Window top = 0, area = 0;
};

std::string state(PlugIn& plug) {
    const auto report = plug.c.report();
    std::ostringstream line;
    line << "state bypass=" << (plug.c.getParamNormalized(bypass_id) >= 0.5 ? 1 : 0)
         << " status=" << (report ? report->status_name : "none")
         << " filter=" << (report ? report->filter_name : "")
         << " refused=" << (report ? report->filter_refused : "");
    return line.str();
}
} // namespace

int main() {
    Display* x = XOpenDisplay(nullptr);
    if (!x) {
        std::cerr << "x11_host: cannot open the X11 display\n";
        return 2;
    }
    int status = 0;
    try {
        PlugIn plug;
        Host host;
        HostWindow window(x);
        IPlugView* view = plug.view();
        require(view != nullptr, "the plug-in offered no view: is the face beside this program?");
        view->setFrame(&host);
        bool attached = false;
        const auto attach = [&] {
            ViewRect size;
            view->getSize(&size);
            window.make(size.getWidth(), size.getHeight());
            attached = view->attached(reinterpret_cast<void*>(window.area),
                                      kPlatformTypeX11EmbedWindowID) == kResultOk;
            std::cout << "window " << window.top << ' ' << window.area
                      << (attached ? "" : " refused") << std::endl;
        };
        attach();
        std::string shown, input;
        std::size_t asked = 0;
        for (bool running = true; running;) {
            pollfd waiting[2] = {{STDIN_FILENO, POLLIN, 0}, {ConnectionNumber(x), POLLIN, 0}};
            ::poll(waiting, 2, 20);
            while (XPending(x)) {
                XEvent event;
                XNextEvent(x, &event);
                if (event.type == KeyPress)
                    std::cout << "host-key " << event.xkey.keycode << std::endl;
            }
            host.turn();
            // A host resizes its window when the view asks, as the frame
            // has already told the view.
            for (; asked < host.asked.size(); ++asked) {
                window.resize(host.asked[asked].getWidth(), host.asked[asked].getHeight());
                std::cout << "asked " << host.asked[asked].getWidth() << ' '
                          << host.asked[asked].getHeight() << std::endl;
            }
            if (const std::string now = state(plug); now != shown) {
                shown = now;
                std::cout << shown << std::endl;
            }
            if (waiting[0].revents & (POLLIN | POLLHUP)) {
                char bytes[256];
                const ssize_t got = ::read(STDIN_FILENO, bytes, sizeof bytes);
                if (got <= 0)
                    break;
                input.append(bytes, static_cast<std::size_t>(got));
            }
            for (std::size_t end; (end = input.find('\n')) != std::string::npos;) {
                std::istringstream words(input.substr(0, end));
                input.erase(0, end + 1);
                std::string command;
                words >> command;
                if (command == "size") {
                    int width = 0, height = 0;
                    words >> width >> height;
                    ViewRect wanted(0, 0, width, height);
                    view->checkSizeConstraint(&wanted);
                    window.resize(wanted.getWidth(), wanted.getHeight());
                    view->onSize(&wanted);
                    std::cout << "sized " << wanted.getWidth() << ' ' << wanted.getHeight()
                              << std::endl;
                } else if (command == "destroy") {
                    window.destroy();
                    std::cout << "destroyed" << std::endl;
                } else if (command == "remove") {
                    if (attached)
                        view->removed();
                    attached = false;
                    window.destroy();
                    std::cout << "removed" << std::endl;
                } else if (command == "attach") {
                    if (attached)
                        view->removed();
                    window.destroy();
                    attach();
                } else if (command == "quit") {
                    running = false;
                }
            }
        }
        if (attached)
            view->removed();
        view->setFrame(nullptr);
        view->release();
        window.destroy();
    } catch (const std::exception& e) {
        std::cerr << "x11_host: " << e.what() << '\n';
        status = 1;
    }
    XCloseDisplay(x);
    return status;
}
