// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112 and VST3-13: a small host with a real X11 window, for trying
// a face of the Linux window program with the real VST3 view, controller
// and processor (tests/window/faces_test.py drives it under a virtual
// display, and a person can run it on a desktop). It knows nothing of
// XEmbed, the least a host can offer: a top-level window with a strip of
// its own at the top and the plug-in's area under it.
//
// The face is the one CONVOLVER_WINDOW_FACE names, from beside this
// program. It reads commands from standard input, a line each. A number
// in front names the instance the command is for (1 without one); an
// instance is made, with a window of its own, when it is first named:
//   open       nothing more than that
//   size W H   resize the plug-in's area and tell the view, as most hosts
//              do when a user drags the window
//   area W H   resize the plug-in's area and tell the view nothing
//   hide       unmap the host's window and the plug-in's area, telling the
//              view nothing: how Ardour closes a plug-in window
//   show       map them again, telling the view nothing
//   adopt      from now on, destroy the plug-in's area when a window put
//              straight into it is destroyed, telling the view nothing: what
//              a GTK socket does, and so Ardour's plug-in window
//   dock       move the plug-in's area into a new window of the host's
//              and destroy the old one, telling the view nothing: what a
//              host does that docks and undocks its plug-in windows
//   destroy    destroy the host's window without telling the view first
//   remove     tell the view its window is going, then destroy the window
//   release    tell the view its window is going, and keep the window
//   attach     make the window again and attach the view
//   save       keep the plug-in's state, as a host saves a project
//   restore    give the kept state back, as a host reopens the project
//   set NAME PLAIN
//              set gain, mode, mix, latency, width, match (Match loudness)
//              or delay (Report filter delay) to this value, as a host's
//              own control or its automation does
//   speaker OUT mute 0|1
//   speaker OUT trim DB
//   speaker OUT name TEXT
//              what the project does with an output, counted from 1, which
//              the window on macOS and Windows sets
//   load PATH  load a filter, as a host's preset or a drop would
//   beside PATH
//              load one to compare with the filter that plays
//   keys on|late|later|off
//              from now on, answer the window manager's offer of the
//              keyboard (WM_TAKE_FOCUS, which Openbox sends at every click
//              in the window) by giving it to a window of the host's own,
//              at the offer's time and a moment after it came: what a
//              host built with JUCE does, which takes the keyboard from a
//              plug-in's window that took it at the same click
//              late: move it first to the top level and then to the host's
//              keyboard window at newer times, as seen in REAPER; and
//              answer so too when the keyboard comes into the window from
//              a window outside it (the plug-in's window took it while
//              another window of the host's had it): REAPER under Openbox
//              made the same two moves then, after the plug-in's file
//              dialog closed
//              later: as late, with 50 ms between the moves and not 10, as
//              on a busy machine
//   tool on|off
//              ask the window manager to leave the host's window out of
//              the taskbar, as a host's window for a plug-in may be: a
//              window manager may then pass it over when it looks for a
//              window to give the keyboard (Openbox does)
//   setenv NAME VALUE
//              for the window programs started from here on (a desktop
//              whose scale has changed)
//   quit
// and writes a line to standard output for each thing a test waits for,
// with the instance's number in front for any but the first:
//   window TOP AREA        the X11 window IDs, after attaching and after
//                          "dock"
//   asked W H              the view asked for this size (and got it)
//   state bypass=0 status=Active filter=room.wav gain=0.0 mode=0 mix=100.0
//         latency=0 width=100.0 match=0 delay=0 changes=0/0 refused=...
//                          whenever the plug-in's own state changes: the
//                          settings' values, and how many changes the
//                          view began and ended
//   speakers protect=0 Out 2: muted
//                          whenever what the project does with its outputs
//                          changes: "Never play unfiltered sound", and each
//                          output in words
//   compared A=one.wav B=two.wav plays=A levels=1 timing=0
//                          whenever the filters compared change
//   keys-taken             after "keys on": the host answered an offer of
//                          the keyboard by taking it; after "keys late"
//                          also when it answered the keyboard coming in
//   keys-entered           after "keys late": the keyboard came into the
//                          window from another, with no offer
//   host-key CODE          a key press reached a window of the host's
#include "comparison_edit.hpp"
#include "linux_host.hpp"
#include "output_settings.hpp"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <unistd.h>
#include <utility>

namespace {
using namespace convolver::vst3;
using namespace convolver::vst3::test;

constexpr int strip = 40; // The host's own part of its window.

struct HostWindow {
    explicit HostWindow(Display* display) : x(display) {}
    void make(int width, int height) {
        adopting = false;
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
        keys = 0;
        due.reset();
    }
    // "keys": the host's own window for the keyboard, as JUCE keeps one in
    // each of its windows, and the offer of the keyboard asked for.
    void take_keys(bool on, bool late, std::chrono::milliseconds apart) {
        two_moves = late;
        between = apart;
        if (!top)
            return;
        Atom offered = XInternAtom(x, "WM_TAKE_FOCUS", False);
        XSetWMProtocols(x, top, &offered, on ? 1 : 0);
        XSelectInput(x, top, StructureNotifyMask | KeyPressMask | (late ? FocusChangeMask : 0));
        if (on && !keys) {
            XSetWindowAttributes with{};
            with.event_mask = KeyPressMask;
            keys =
                XCreateWindow(x, top, -1, -1, 1, 1, 0, 0, InputOnly, nullptr, CWEventMask, &with);
            XMapWindow(x, keys);
        } else if (!on && keys) {
            XDestroyWindow(x, keys);
            keys = 0;
            due.reset();
        }
        XSync(x, False);
    }
    void tool(bool on) {
        if (!top)
            return;
        XEvent ask{};
        ask.xclient.type = ClientMessage;
        ask.xclient.window = top;
        ask.xclient.message_type = XInternAtom(x, "_NET_WM_STATE", False);
        ask.xclient.format = 32;
        ask.xclient.data.l[0] = on ? 1 : 0; // _NET_WM_STATE_ADD or _NET_WM_STATE_REMOVE.
        ask.xclient.data.l[1] =
            static_cast<long>(XInternAtom(x, "_NET_WM_STATE_SKIP_TASKBAR", False));
        ask.xclient.data.l[3] = 1; // From an application.
        XSendEvent(x, DefaultRootWindow(x), False,
                   SubstructureRedirectMask | SubstructureNotifyMask, &ask);
        XSync(x, False);
    }
    // True when `event` is the window manager's offer of the keyboard to
    // this window: answered by answer(), a moment later.
    bool offered(const XEvent& event) {
        if (!keys || event.type != ClientMessage || event.xclient.window != top ||
            event.xclient.message_type != XInternAtom(x, "WM_PROTOCOLS", False) ||
            static_cast<Atom>(event.xclient.data.l[0]) != XInternAtom(x, "WM_TAKE_FOCUS", False))
            return false;
        due = {std::chrono::steady_clock::now() + std::chrono::milliseconds(15),
               static_cast<Time>(event.xclient.data.l[1]), true};
        return true;
    }
    // "keys late": true when `event` says that the keyboard came to a
    // window inside this one from a window outside it, which no offer
    // came before: answered as an offer is. (A move between two windows
    // inside this one, as the host's own to its keyboard window and the
    // plug-in's back from there, tells the top level nothing.)
    bool entered(const XEvent& event) {
        if (!keys || !two_moves || event.type != FocusIn || event.xfocus.window != top ||
            (event.xfocus.mode != NotifyNormal && event.xfocus.mode != NotifyWhileGrabbed) ||
            (event.xfocus.detail != NotifyVirtual && event.xfocus.detail != NotifyNonlinearVirtual))
            return false;
        if (!due)
            due = {std::chrono::steady_clock::now() + std::chrono::milliseconds(15), CurrentTime,
                   true};
        return true;
    }
    bool answer() {
        if (!due || !keys || std::chrono::steady_clock::now() < due->at)
            return false;
        if (two_moves && due->first) {
            XSetInputFocus(x, top, RevertToParent, CurrentTime);
            XSync(x, False);
            due = {std::chrono::steady_clock::now() + between, CurrentTime, false};
            return false;
        }
        XSetInputFocus(x, keys, RevertToParent, due->time);
        XSync(x, False);
        due.reset();
        return true;
    }
    void resize(int width, int height) {
        if (!top)
            return;
        XResizeWindow(x, top, static_cast<unsigned>(width), static_cast<unsigned>(height + strip));
        if (area)
            XResizeWindow(x, area, static_cast<unsigned>(width), static_cast<unsigned>(height));
        XSync(x, False);
    }
    void show(bool shown) {
        if (!top)
            return;
        if (shown) {
            if (area)
                XMapWindow(x, area);
            XMapWindow(x, top);
        } else {
            XUnmapWindow(x, top);
            if (area)
                XUnmapWindow(x, area);
        }
        XSync(x, False);
    }
    // The plug-in's area goes into a new top-level window, elsewhere on
    // the screen, and the old one is destroyed.
    void dock() {
        if (!top || !area)
            return;
        XWindowAttributes was{};
        XGetWindowAttributes(x, top, &was);
        const int screen = DefaultScreen(x);
        const Window old = top;
        top = XCreateSimpleWindow(
            x, RootWindow(x, screen), 420, 260, static_cast<unsigned>(was.width),
            static_cast<unsigned>(was.height), 0, BlackPixel(x, screen), 0x30363d);
        XStoreName(x, top, "Convolver test host, docked");
        XSelectInput(x, top, StructureNotifyMask | KeyPressMask);
        XReparentWindow(x, area, top, 0, strip);
        XMapWindow(x, top);
        XDestroyWindow(x, old); // And the host's window for the keyboard with it.
        keys = 0;
        due.reset();
        XSync(x, False);
    }
    // As a GTK socket does (Ardour's plug-in window): from now on the area
    // is destroyed when a window put straight into it is.
    void adopt() {
        adopting = true;
        if (area)
            XSelectInput(x, area, SubstructureNotifyMask);
        XSync(x, False);
    }
    // True when `event` made an adopting host destroy its area.
    bool lost(const XEvent& event) {
        if (!adopting || !area || event.type != DestroyNotify ||
            event.xdestroywindow.event != area || event.xdestroywindow.window == area)
            return false;
        XDestroyWindow(x, area);
        area = 0;
        XSync(x, False);
        return true;
    }
    void destroy() {
        if (top)
            XDestroyWindow(x, top);
        top = area = keys = 0;
        due.reset();
        XSync(x, False);
    }
    Display* x;
    Window top = 0, area = 0;
    bool two_moves = false;
    std::chrono::milliseconds between{}; // The two moves.
    Window keys = 0;                     // The host's own window for the keyboard ("keys on").
    struct Owed {
        std::chrono::steady_clock::time_point at;
        Time time;
        bool first; // "keys late": the move to the top level is still to come.
    };
    std::optional<Owed> due; // An answer owed.
    bool adopting = false;
};

std::string state(PlugIn& plug) {
    const auto report = plug.c.report();
    std::ostringstream line;
    const auto plain = [&](ParamID id) {
        Parameter* setting = plug.c.getParameterObject(id);
        return setting ? setting->toPlain(plug.c.getParamNormalized(id)) : 0.0;
    };
    std::size_t begun = 0, ended = 0;
    for (const auto& edit : plug.handler.edits) {
        begun += edit.kind == 'b';
        ended += edit.kind == 'e';
    }
    line << "state bypass=" << (plug.c.getParamNormalized(bypass_id) >= 0.5 ? 1 : 0)
         << " status=" << (report ? report->status_name : "none")
         << " filter=" << (report ? report->filter_name : "") << std::fixed << std::setprecision(1)
         << " gain=" << plain(gain_id) << " mode=" << std::lround(plain(gain_mode_id))
         << " mix=" << plain(mix_id) << " latency=" << std::lround(plain(latency_id))
         << " width=" << plain(width_id) << " match=" << std::lround(plain(match_loudness_id))
         << " delay=" << std::lround(plain(report_filter_delay_id)) << " changes=" << begun << '/'
         << ended << " refused=" << (report ? report->filter_refused : "");
    return line.str();
}
std::string speakers(PlugIn& plug) {
    const auto report = plug.c.report();
    if (!report)
        return "speakers none";
    const auto& own = report->speaker_settings;
    return std::string("speakers protect=") + (own.never_unfiltered.value_or(false) ? "1 " : "0 ") +
           convolver::detail::outputs_words(own, 0);
}
std::string compared(PlugIn& plug) {
    const auto report = plug.c.report();
    if (!report || !report->comparison.active)
        return "compared none";
    const auto& c = report->comparison;
    std::string line = "compared", plays;
    for (const auto& side : c.sides) {
        const std::string letter = convolver::slot_letter(static_cast<std::uint32_t>(side.letter));
        line += ' ' + letter + '=' + side.title;
        if (side.plays)
            plays = letter;
    }
    return line + " plays=" + plays + " levels=" + (c.match_levels ? '1' : '0') +
           " timing=" + (c.match_timing ? '1' : '0');
}
// One instance of the plug-in in a window of the host's.
struct Instance {
    Instance(Display* x, std::string name) : window(x), prefix(std::move(name)) {
        view = plug.view();
        require(view != nullptr, "the plug-in offered no view: is the face beside this program?");
        view->setFrame(&host);
        attach();
    }
    ~Instance() {
        if (attached)
            view->removed();
        view->setFrame(nullptr);
        view->release();
        window.destroy();
    }
    Instance(const Instance&) = delete;
    Instance& operator=(const Instance&) = delete;
    void attach() {
        ViewRect size;
        view->getSize(&size);
        window.make(size.getWidth(), size.getHeight());
        attached = view->attached(reinterpret_cast<void*>(window.area),
                                  kPlatformTypeX11EmbedWindowID) == kResultOk;
        std::cout << prefix << "window " << window.top << ' ' << window.area
                  << (attached ? "" : " refused") << std::endl;
    }
    // One turn of the host's loop.
    void turn() {
        host.turn();
        // The view's edits reach the processor as a host passes them on:
        // with its next process() call, here one with no audio.
        ParameterChanges changes;
        for (; passed < plug.handler.edits.size(); ++passed) {
            const auto& edit = plug.handler.edits[passed];
            int32 index = 0;
            if (edit.kind != 'p')
                continue;
            if (auto* queue = changes.addParameterData(edit.id, index))
                queue->addPoint(0, edit.value, index);
        }
        if (changes.getParameterCount() > 0) {
            ProcessData data{};
            data.inputParameterChanges = &changes;
            require(plug.p.process(data) == kResultOk, "passing the window's edits on");
        }
        // A host resizes its window when the view asks, as the frame has
        // already told the view.
        for (; asked < host.asked.size(); ++asked) {
            window.resize(host.asked[asked].getWidth(), host.asked[asked].getHeight());
            std::cout << prefix << "asked " << host.asked[asked].getWidth() << ' '
                      << host.asked[asked].getHeight() << std::endl;
        }
        if (const std::string now = speakers(plug); now != said) {
            said = now;
            std::cout << prefix << now << std::endl;
        }
        if (const std::string now = compared(plug); now != pair) {
            pair = now;
            std::cout << prefix << now << std::endl;
        }
        if (const std::string now = state(plug); now != shown) {
            shown = now;
            std::cout << prefix << shown << std::endl;
        }
    }
    void run(const std::string& command, std::istringstream& words) {
        if (command == "size" || command == "area") {
            int width = 0, height = 0;
            words >> width >> height;
            ViewRect wanted(0, 0, width, height);
            if (command == "size")
                view->checkSizeConstraint(&wanted);
            window.resize(wanted.getWidth(), wanted.getHeight());
            if (command == "size")
                view->onSize(&wanted);
            std::cout << prefix << "sized " << wanted.getWidth() << ' ' << wanted.getHeight()
                      << std::endl;
        } else if (command == "adopt") {
            window.adopt();
            std::cout << prefix << "adopting" << std::endl;
        } else if (command == "hide" || command == "show") {
            window.show(command == "show");
            std::cout << prefix << (command == "show" ? "unhidden" : "hidden") << std::endl;
        } else if (command == "dock") {
            window.dock();
            std::cout << prefix << "window " << window.top << ' ' << window.area << std::endl;
            std::cout << prefix << "docked" << std::endl;
        } else if (command == "destroy") {
            window.destroy();
            std::cout << prefix << "destroyed" << std::endl;
        } else if (command == "remove") {
            if (attached)
                view->removed();
            attached = false;
            window.destroy();
            std::cout << prefix << "removed" << std::endl;
        } else if (command == "release") {
            // A host that takes the view out of a window it keeps.
            if (attached)
                view->removed();
            attached = false;
            std::cout << prefix << "released" << std::endl;
        } else if (command == "attach") {
            if (attached)
                view->removed();
            window.destroy();
            attach();
        } else if (command == "hold" || command == "go") {
            // A host whose UI thread is busy for a while: its run loop
            // does not turn, so nothing the window program sends is read
            // until it goes on.
            held = command == "hold";
            std::cout << prefix << (held ? "held" : "going") << std::endl;
        } else if (command == "keys") {
            std::string on;
            words >> on;
            window.take_keys(on != "off", on == "late" || on == "later",
                             std::chrono::milliseconds(on == "later" ? 50 : 10));
            std::cout << prefix << "keys " << on << std::endl;
        } else if (command == "tool") {
            std::string on;
            words >> on;
            window.tool(on == "on");
            std::cout << prefix << "tool " << on << std::endl;
        } else if (command == "set") {
            // As a host's own control does: the controller is told, and
            // the processor with the next process() call.
            std::string name;
            double value = 0;
            words >> name >> value;
            const ParamID id = name == "gain"    ? gain_id
                               : name == "mode"  ? gain_mode_id
                               : name == "mix"   ? mix_id
                               : name == "width" ? width_id
                               : name == "match" ? match_loudness_id
                               : name == "delay" ? report_filter_delay_id
                                                 : latency_id;
            Parameter* setting = plug.c.getParameterObject(id);
            require(setting != nullptr, "the setting to set");
            const ParamValue normalized = setting->toNormalized(value);
            require(plug.c.setParamNormalized(id, normalized) == kResultOk, "set");
            ParameterChanges changes;
            int32 index = 0;
            if (auto* queue = changes.addParameterData(id, index))
                queue->addPoint(0, normalized, index);
            ProcessData data{};
            data.inputParameterChanges = &changes;
            require(plug.p.process(data) == kResultOk, "passing the host's change on");
            std::cout << prefix << "host-set " << name << std::endl;
        } else if (command == "speaker") {
            convolver::OutputEdit edit;
            std::string what;
            words >> edit.output >> what;
            --edit.output;
            using Kind = convolver::OutputEdit::Kind;
            edit.kind = what == "mute" ? Kind::mute : what == "trim" ? Kind::trim : Kind::name;
            if (edit.kind == Kind::name)
                std::getline(words >> std::ws, edit.name);
            else
                words >> edit.value;
            edit.on = edit.value != 0;
            require(plug.c.edit_outputs(edit).empty(), "the speaker's setting to be taken");
            std::cout << prefix << "speaker-set " << what << std::endl;
        } else if (command == "load" || command == "beside") {
            std::string path;
            std::getline(words >> std::ws, path);
            require(plug.c.load_file(path, command == "beside" ? convolver::FileLoad::beside
                                                               : convolver::FileLoad::chosen),
                    "the filter to load");
            std::cout << prefix << "loaded" << std::endl;
        } else if (command == "save") {
            project = project_of(plug);
            std::cout << prefix << "saved" << std::endl;
        } else if (command == "restore") {
            restore(plug, project);
            std::cout << prefix << "restored" << std::endl;
        }
    }
    PlugIn plug;
    Host host;
    HostWindow window;
    std::string prefix;
    IPlugView* view = nullptr;
    bool attached = false;
    bool held = false;
    std::size_t asked = 0, passed = 0;
    std::string shown, said, pair = "compared none";
    Project project;
};
} // namespace

int main() {
    Display* x = XOpenDisplay(nullptr);
    if (!x) {
        std::cerr << "x11_host: cannot open the X11 display\n";
        return 2;
    }
    int status = 0;
    try {
        std::map<int, std::unique_ptr<Instance>> instances;
        const auto instance = [&](int number) -> Instance& {
            auto& found = instances[number];
            if (!found)
                found = std::make_unique<Instance>(x, number == 1 ? std::string()
                                                                  : std::to_string(number) + ' ');
            return *found;
        };
        instance(1);
        std::string input;
        for (bool running = true; running;) {
            pollfd waiting[2] = {{STDIN_FILENO, POLLIN, 0}, {ConnectionNumber(x), POLLIN, 0}};
            const bool owing = std::any_of(instances.begin(), instances.end(), [](const auto& one) {
                return one.second->window.due.has_value();
            });
            ::poll(waiting, 2, owing ? 5 : 20);
            for (auto& [number, each] : instances)
                if (each->window.answer())
                    std::cout << each->prefix << "keys-taken" << std::endl;
            while (XPending(x)) {
                XEvent event;
                XNextEvent(x, &event);
                if (event.type == KeyPress)
                    std::cout << "host-key " << event.xkey.keycode << std::endl;
                for (auto& [number, each] : instances) {
                    if (each->window.lost(event))
                        std::cout << each->prefix << "area-destroyed" << std::endl;
                    each->window.offered(event);
                    if (each->window.entered(event))
                        std::cout << each->prefix << "keys-entered" << std::endl;
                }
            }
            for (auto& [number, each] : instances)
                if (!each->held)
                    each->turn();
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
                int number = 1;
                if (!(words >> number)) {
                    words.clear();
                    number = 1;
                }
                std::string command;
                words >> command;
                if (command == "quit") {
                    running = false;
                } else if (command == "setenv") {
                    std::string name, value;
                    words >> name >> value;
                    ::setenv(name.c_str(), value.c_str(), 1);
                    std::cout << "set " << name << std::endl;
                } else if (number >= 1 && number <= 8) {
                    instance(number).run(command, words);
                }
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "x11_host: " << e.what() << '\n';
        status = 1;
    }
    XCloseDisplay(x);
    return status;
}
