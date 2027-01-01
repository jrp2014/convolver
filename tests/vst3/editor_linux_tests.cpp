// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112, VST3-13: the VST3 view on Linux (plugins/vst3/
// editor_linux.cpp) with this test as the host: a frame that offers the
// run loop VST3 hosts give plug-ins on Linux, and in place of a real
// window program the scripted one (tests/window/scripted_program.cpp),
// which the build puts beside this test, where the view looks. The host's
// window is a real X11 window, as the view puts a window of its own in it
// (the holder, plugins/window/holder.hpp): this program starts an X server
// without a screen (Xvfb) for its cases, limited to 64 clients, and checks
// that every place for a client comes back. What a face shows in the
// holder is tests/window/faces_test.py's.
//
// What the cases check is the plan's "Who owns what": one opening's state
// and failures stay its own, a request made before a restore is discarded,
// and the summary always arrives. Several overlap what a session overlaps
// (two instances, a late answer, a restore, another scale, a failure).
//
// Whether a window can be shown is a fact of the whole process, so each
// case runs in a process of its own: with no argument this program runs
// itself once for each, a few at a time, and then the cases that need the
// X server to themselves.
//
// A wait that never ends, in a case, in the X server or in this program,
// would leave the test runner's time limit to stop the test with nothing
// said (TEST-28: seen once, on an Ubuntu 26.04 Arm desktop, after the
// cases run together). So the whole run has a limit of its own, just
// under the runner's: when it passes, the test says what it was doing and
// what each of its processes was waiting in, and ends. To see that
// notice, give a limit in seconds in CONVOLVER_TEST_TIME_LIMIT.
#include "editor.hpp"
#ifdef CONVOLVER_TEST_KEYBOARD_HOLDER
#include "embed_x11.hpp"
#include <xcb/xcb.h>
#endif
#include "host_log.hpp"
#include "host_report.hpp"
#include "host_report_codec.hpp"
#include "kernel_faults.hpp"
#include "linux_host.hpp"
#include "messages.hpp"
#include "pluginterfaces/gui/iplugview.h"
#include "presets.hpp"
#include "program.hpp"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "recent_files.hpp"
#include "scripted.hpp"
#include "summary.hpp"
#include "view_host.hpp"
#include "window_model.hpp"
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <csignal>
#include <cstdlib>
#include <deque>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <map>
#include <mutex>
#include <poll.h>
#include <set>
#include <spawn.h>
#include <sstream>
#include <string>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <utility>
#include <vector>

extern char**
    environ; // NOLINT(readability-redundant-declaration): POSIX leaves declaring it to the program.

namespace {
using namespace convolver::vst3;
using namespace convolver::vst3::test;
using convolver::window::test::Scripted;
namespace fs = std::filesystem;

// A host's plug-in window: an outer window with the window it gives the
// plug-in (the area) in it, on a connection of the test's own. The cases
// that run at once share a screen, so each has a place of its own on it
// (main() says which), and no case's window covers another's.
constexpr int place_width = 720, place_height = 620, places_across = 4, places_down = 2;
class HostWindow {
  public:
    // `shown`: false for a host that has not shown its window yet.
    explicit HostWindow(bool shown = true) : x_(XOpenDisplay(nullptr)) {
        require(x_ != nullptr, "the test has no X11 display");
        const int screen = DefaultScreen(x_);
        const unsigned long grey = 0x808080;
        const char* named = std::getenv("CONVOLVER_TEST_PLACE");
        const int place = named ? std::atoi(named) : 0;
        top_ =
            XCreateSimpleWindow(x_, RootWindow(x_, screen), (place % places_across) * place_width,
                                (place / places_across) * place_height, 560, 460, 0, 0, grey);
        area_ = XCreateSimpleWindow(x_, top_, 0, 40, 560, 620, 0, 0, grey);
        XMapWindow(x_, area_);
        if (shown)
            XMapWindow(x_, top_);
        XSync(x_, False);
    }
    ~HostWindow() {
        XCloseDisplay(x_);
    }
    HostWindow(const HostWindow&) = delete;
    HostWindow& operator=(const HostWindow&) = delete;
    // The host's outermost window, which a window manager takes.
    unsigned long outer() const {
        return top_;
    }
    // What the host gives the view.
    void* handle() const {
        return reinterpret_cast<void*>(std::uintptr_t{area_});
    }
    // The host hides and shows its plug-in window, telling the view
    // nothing: how Ardour closes one. `outer`: only the outer window.
    void hide(bool outer = true) {
        XUnmapWindow(x_, outer ? top_ : area_);
        XSync(x_, False);
    }
    void show(bool outer = true) {
        XMapWindow(x_, outer ? top_ : area_);
        XSync(x_, False);
    }
    void dock(const HostWindow& into) {
        XReparentWindow(x_, area_, into.top_, 0, 40);
        XSync(x_, False);
    }
    void resize(unsigned width, unsigned height) {
        XResizeWindow(x_, top_, width, height + 40);
        XResizeWindow(x_, area_, width, height);
        XSync(x_, False);
    }
    // The host destroys the window it gave the view, telling it nothing.
    void destroy() {
        XDestroyWindow(x_, area_);
        area_ = 0;
        XSync(x_, False);
    }
    // The windows in the area: the views' holders.
    std::vector<unsigned long> inside() const {
        std::vector<unsigned long> found;
        if (!area_)
            return found;
        Window root = 0, above = 0, *children = nullptr;
        unsigned int count = 0;
        if (XQueryTree(x_, area_, &root, &above, &children, &count) && children) {
            found.assign(children, children + count);
            XFree(children);
        }
        return found;
    }
    std::pair<unsigned, unsigned> size_of(unsigned long window) const {
        Window root = 0;
        int x = 0, y = 0;
        unsigned int width = 0, height = 0, border = 0, depth = 0;
        XGetGeometry(x_, window, &root, &x, &y, &width, &height, &border, &depth);
        return {width, height};
    }
    // Whether anything is drawn in the area: the holder's note. The area
    // and an empty holder are one colour.
    bool says() const {
        XRaiseWindow(x_, top_); // Above this case's other windows.
        XSync(x_, False);
        XImage* image = XGetImage(x_, area_, 0, 0, 520, 80, AllPlanes, ZPixmap);
        require(image != nullptr, "no picture of the host's window");
        std::set<unsigned long> colours;
        for (int y = 0; y < image->height; ++y)
            for (int x = 0; x < image->width; ++x)
                colours.insert(XGetPixel(image, x, y));
        XDestroyImage(image);
        return colours.size() > 1;
    }

  private:
    Display* x_;
    Window top_ = 0, area_ = 0;
};

// The window most cases attach to, made when first asked for.
HostWindow& host_window() {
    static HostWindow window;
    return window;
}
void* parent() {
    return host_window().handle();
}

// How many more clients the X server takes: connections are opened until
// it refuses one, and closed again. Xlib's own words about the refusal
// are kept off the test's output.
std::size_t free_clients() {
    const int kept = ::dup(2), quiet = ::open("/dev/null", O_WRONLY);
    if (quiet >= 0)
        ::dup2(quiet, 2);
    std::vector<Display*> opened;
    while (opened.size() < 4096) {
        Display* one = XOpenDisplay(nullptr);
        if (!one)
            break;
        opened.push_back(one);
    }
    for (Display* one : opened)
        XCloseDisplay(one);
    if (kept >= 0)
        ::dup2(kept, 2);
    ::close(kept);
    ::close(quiet);
    return opened.size();
}

// Waits for the X server to have `expected` places free again: it frees a
// client's some time after that client has gone.
void places_back(std::size_t expected, const std::string& after) {
    const auto limit = Clock::now() + std::chrono::seconds(10);
    std::size_t now = free_clients();
    while (now != expected && Clock::now() < limit) {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        now = free_clients();
    }
    require(now == expected, "the X server has " + std::to_string(now) + " places for clients " +
                                 "free " + after + ", and had " + std::to_string(expected));
}

// An X server without a screen for the cases, limited to 64 clients, so
// that a place that does not come back is missed soon.
class Server {
  public:
    Server() {
        int ends[2] = {-1, -1};
        require(::pipe(ends) == 0, "pipe");
        ::fcntl(ends[0], F_SETFD, FD_CLOEXEC);
        std::string program = "Xvfb", fd = std::to_string(ends[1]);
        const std::string screen = std::to_string(places_across * place_width) + "x" +
                                   std::to_string(places_down * place_height) + "x24";
        std::vector<std::string> words{program,     "-displayfd", fd,        "-maxclients",
                                       "64",        "-screen",    "0",       screen,
                                       "-nolisten", "tcp",        "-noreset"};
        std::vector<char*> arguments;
        for (auto& word : words)
            arguments.push_back(word.data());
        arguments.push_back(nullptr);
        // Started so that it ends with this process however this one ends
        // (a test that the runner stops at its time limit has no chance to
        // stop it), and without its keyboard compiler's warnings on the
        // test's output.
        const pid_t starter = ::getpid();
        pid_ = ::fork();
        require(pid_ >= 0, "fork");
        if (pid_ == 0) {
            ::prctl(PR_SET_PDEATHSIG, SIGTERM);
            if (::getppid() != starter)
                ::_exit(0);
            const int quiet = ::open("/dev/null", O_WRONLY);
            if (quiet >= 0)
                ::dup2(quiet, 2);
            ::execvp("Xvfb", arguments.data());
            ::_exit(127);
        }
        ::close(ends[1]);
        std::string number;
        char c = 0;
        while (::read(ends[0], &c, 1) == 1 && c != '\n')
            number += c;
        ::close(ends[0]);
        require(!number.empty(), "this test needs Xvfb, which did not start");
        ::setenv("DISPLAY", (":" + number).c_str(), 1);
    }
    ~Server() {
        stop(SIGTERM);
    }
    // The X server ends: by default as one that crashed does, at once and
    // leaving its socket's name behind.
    void stop(int how = SIGKILL) {
        if (pid_ > 0) {
            ::kill(pid_, how);
            ::waitpid(pid_, nullptr, 0);
            pid_ = -1;
        }
    }
    Server(const Server&) = delete;
    Server& operator=(const Server&) = delete;

  private:
    pid_t pid_ = -1;
};

IPlugView* open(PlugIn& plug, Host& host) {
    IPlugView* view = plug.view();
    require(view != nullptr, "the plug-in offered no view");
    require(view->isPlatformTypeSupported(kPlatformTypeX11EmbedWindowID) == kResultTrue &&
                view->isPlatformTypeSupported(kPlatformTypeHWND) == kResultFalse,
            "the view's window types");
    require(view->setFrame(&host) == kResultOk, "setFrame");
    return view;
}

// `others`: the views that stay open on the same host.
void shut(IPlugView* view, Host& host, std::size_t others = 0) {
    require(view->removed() == kResultOk, "removed");
    // Each open view has its program's socket and its X11 connection there.
    require(host.events.size() <= 2 * others && host.timers.size() == others,
            "the view stayed in the host's run loop");
    view->setFrame(nullptr);
    require(view->release() == 0, "the view was not released");
}

// The processes this one started and has not collected.
std::vector<std::string> children() {
    std::vector<std::string> found;
    for (const auto& entry : fs::directory_iterator("/proc")) {
        const std::string name = entry.path().filename();
        if (name.find_first_not_of("0123456789") != std::string::npos)
            continue;
        std::ifstream status(entry.path() / "status");
        for (std::string line; std::getline(status, line);)
            if (line.starts_with("PPid:") && std::stol(line.substr(5)) == ::getpid())
                found.push_back(name);
    }
    return found;
}

bool logged(PlugIn& plug, const std::string& text) {
    return plug.c.diagnostics().find(text) != std::string::npos;
}

// Whether Status tells the user to choose a filter in the window.
bool names_chooser(PlugIn& plug) {
    const auto report = plug.c.report();
    require(report.has_value(), "the plug-in has no report");
    return report->status.text.find("Choose a filter") != std::string::npos;
}

// The window cannot be shown in this host: the log says why, the view is
// not offered again, to this instance or another, and Status no longer
// names the window's chooser.
void given_up(PlugIn& plug, const std::string& why) {
    require(logged(plug, "Convolver's window cannot be shown: " + why) &&
                logged(plug, ". The host's own controls still work; the window is not offered "
                             "again until the host is restarted."),
            plug.c.diagnostics());
    require(!has_editor() && plug.view() == nullptr, "the view was offered again");
    PlugIn other;
    require(other.view() == nullptr, "the view was offered to another instance");
    require(!names_chooser(plug) && !names_chooser(other),
            "Status still tells the user to choose a filter in a window that cannot be shown");
    require(plug.c.report()->status.text ==
                "No filter: audio passes unchanged. Load a Convolver preset.",
            plug.c.report()->status.text);
    require(children().empty(), "a program was left");
}

struct Files {
    Files() {
        folder = fs::temp_directory_path() / ("convolver-view-test-" + std::to_string(::getpid()));
        fs::create_directories(folder);
        good = folder / "room one.wav";
        bad = folder / "notes.wav";
        write_impulse_wav(good, 48000, 2, 64);
        std::ofstream(bad) << "not a sound file";
    }
    ~Files() {
        std::error_code ignored;
        fs::remove_all(folder, ignored);
    }
    Files(const Files&) = delete;
    Files& operator=(const Files&) = delete;
    fs::path folder, good, bad;
};

// What a stopped opening leaves: no program, the view still in the host's
// run loop with its timer and its X11 connection (`others`: the programs
// of views on other frames), and its holder still in the host's window,
// saying that the window has stopped.
void stopped_says_so(Host& host, std::size_t others = 0, const HostWindow& window = host_window()) {
    require(children().size() == others && host.events.size() == 1 && host.timers.size() == 1,
            "a stopped opening left " + std::to_string(children().size()) + " programs, " +
                std::to_string(host.events.size()) + " descriptors and " +
                std::to_string(host.timers.size()) + " timers in the run loop");
    require(!window.inside().empty(), "the holder left the host's window with its program");
    const auto limit = Clock::now() + std::chrono::seconds(5);
    while (!window.says()) {
        require(Clock::now() < limit, "a stopped window does not say so in the host's window");
        host.turn();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

// Waits until the host's window is one colour again: the note has gone.
void says_nothing(Host& host, const HostWindow& window = host_window()) {
    const auto limit = Clock::now() + std::chrono::seconds(5);
    while (window.says()) {
        require(Clock::now() < limit, "the note stayed in the host's window");
        host.turn();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

// A failure that is this opening's own: the window is still offered, to
// this instance and to others, and Status still names its chooser.
void still_offered(PlugIn& plug, const std::string& after) {
    require(!logged(plug, "Convolver's window cannot be shown"), plug.c.diagnostics());
    PlugIn other;
    IPlugView* view = other.view();
    require(has_editor() && view != nullptr && names_chooser(plug) && names_chooser(other),
            "the window is no longer offered after " + after);
    require(view->release() == 0, "release");
}

std::string filter_of(PlugIn& plug) {
    const auto report = plug.c.report();
    return report ? report->filter_name : std::string();
}

// How the program is started: with the view's holder as the window to
// fill and its socket, and with nothing else of the host's open (not the
// view's X11 connection).
std::string start_line(unsigned long holder) {
    return "start --parent " + std::to_string(holder) + " --socket 3 open: 0 1 2 3";
}

// The common journey: the window opens with what plays, the user chooses a
// filter, sets Bypass, chooses a file that is refused; the host resizes the
// window, closes it and opens it again.
void use() {
    Files files;
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    {
        Scripted script("hello\nexpect hello\nexpect summary\nshown\nload " + files.good.string() +
                        "\nexpect summary\nbypass 1\nexpect summary\nload " + files.bad.string() +
                        "\nexpect summary\n");
        IPlugView* view = open(plug, host);
        ViewRect size;
        require(view->getSize(&size) == kResultOk && size.getWidth() == 560 &&
                    size.getHeight() == 620,
                "the opening size");
        require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
        require(host.events.size() == 2 && host.timers.size() == 1,
                "the view's socket, X11 connection and timer are in the host's run loop");
        script.wait_for("start ", 1, turn);
        // The view's one window in the host's, as large as it; the program
        // is given that window and the socket, and no size: it reads its
        // size from the window.
        HostWindow& window = host_window();
        const auto holders = window.inside();
        require(holders.size() == 1 && window.size_of(holders[0]) == std::pair{560U, 620U} &&
                    !window.says(),
                "the view's holder in the host's window");
        require(script.last("start ") == start_line(holders[0]), script.last("start "));
        // What the program is told first: no filter, Bypass off.
        script.wait_for("summary ", 1, turn);
        const auto first = script.lines();
        require(first.size() >= 3 &&
                    first[1] == "hello " + std::to_string(convolver::window::protocol_version) &&
                    first[2].starts_with("summary No filter|No filter loaded|") &&
                    first[2].ends_with(" bypass=0 request=1"),
                "what the program was sent first: " + (first.size() > 2 ? first[2] : ""));
        // The chosen filter loads, and the program is told at once.
        script.wait_for("summary Active|room one.wav|", 1, turn);
        const auto report = plug.c.report();
        require(report && report->filter_name == "room one.wav" &&
                    report->filter_path == files.good.string(),
                "the plug-in did not load the chosen file");
        // Bypass is one edit that the host records, as from the other windows.
        script.wait([&] { return script.last_has("summary ", " bypass=1 "); }, "Bypass on", turn);
        const auto& edits = plug.handler.edits;
        const auto begun = std::find_if(edits.begin(), edits.end(), [](const auto& e) {
            return e.kind == 'b' && e.id == bypass_id;
        });
        require(begun != edits.end() && edits.end() - begun >= 3 && begun[1].kind == 'p' &&
                    begun[1].id == bypass_id && begun[1].value == 1.0 && begun[2].kind == 'e' &&
                    begun[2].id == bypass_id,
                "Bypass was not one begin, perform and end");
        require(plug.c.getParamNormalized(bypass_id) == 1.0, "Bypass is not on");
        // A refused file: the program is told what was refused, what still
        // plays and what to do, and the filter that played still plays.
        script.wait_for("summary Bypassed|room one.wav|Problem: Could not load", 1, turn);
        const std::string refused = script.last("summary ");
        require(refused.find("notes.wav") != std::string::npos &&
                    refused.find("“room one.wav” is still selected") != std::string::npos,
                "the refusal does not name both files: " + refused);
        require(filter_of(plug) == "room one.wav", "the refused file replaced the filter");
        // The host resizes the window: the view keeps the host's size for
        // the host, corrects one under the least, and sends the program
        // nothing (it follows the host's window itself).
        ViewRect wanted(0, 0, 700, 620);
        require(view->canResize() == kResultTrue &&
                    view->checkSizeConstraint(&wanted) == kResultOk && wanted.getWidth() == 700 &&
                    wanted.getHeight() == 620,
                "a larger size was changed");
        require(view->onSize(&wanted) == kResultOk && view->getSize(&size) == kResultOk &&
                    size.getWidth() == 700 && size.getHeight() == 620,
                "the view does not keep the host's size");
        ViewRect small(0, 0, 100, 50);
        require(view->checkSizeConstraint(&small) == kResultOk && small.getWidth() == 560 &&
                    small.getHeight() == 620,
                "a size under the least was kept");
        // The holder follows the host's X11 window, whatever the host
        // tells the view.
        window.resize(700, 620);
        script.wait([&] { return window.size_of(holders[0]) == std::pair{700U, 620U}; },
                    "the holder to take the size of the host's window", turn);
        window.resize(560, 620);
        // Nothing changed: the timer sends nothing more.
        const auto summaries = script.count("summary ");
        const auto until = Clock::now() + std::chrono::milliseconds(1200);
        while (Clock::now() < until)
            host.turn();
        require(script.count("summary ") == summaries, "an unchanged summary was sent again");
        require(children().size() == 1, "the window program is not one process");
        shut(view, host);
        require(children().empty(), "the window program outlived the window");
        require(!logged(plug, "window program"), "an ordinary close was logged");
        // The holder goes with the opening.
        script.wait([&] { return window.inside().empty(); },
                    "the holder to leave the host's window", turn);
    }
    // Reopened: a new program, told what plays now.
    {
        Scripted script("hello\nshown\nexpect summary\n");
        IPlugView* view = open(plug, host);
        ViewRect size;
        require(view->getSize(&size) == kResultOk && size.getWidth() == 560,
                "the size on reopening");
        require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk,
                "attached again");
        script.wait_for("summary Bypassed|room one.wav|Problem: Could not load", 1, turn);
        require(script.last_has("summary ", " bypass=1 request=1"),
                "the reopened window was not told what plays: " + script.last("summary "));
        // A host that attaches again without removing first gets one program.
        require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk,
                "attached without removing");
        script.wait_for("start ", 2, turn);
        require(children().size() == 1 && host.events.size() == 2 && host.timers.size() == 1,
                "attaching twice left two programs or two handlers");
        script.wait([&] { return host_window().inside().size() == 1; },
                    "the first attaching's holder to go", turn);
        // A host that releases the view without removing it.
        view->setFrame(nullptr);
        require(view->release() == 0, "release without removed");
        require(children().empty(), "the window program outlived its view");
    }
    convolver::forget_recent_files();
}

// Two instances with their windows open together, each with its own
// program; closing one leaves the other working.
void two() {
    PlugIn first, second;
    Host host;
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nshown\nexpect summary\nbypass 1\nexpect summary\ngate off\nbypass 0\n");
    IPlugView* a = open(first, host);
    IPlugView* b = open(second, host);
    require(a->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk &&
                b->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk,
            "attach both");
    script.wait(
        [&] {
            return first.c.getParamNormalized(bypass_id) == 1.0 &&
                   second.c.getParamNormalized(bypass_id) == 1.0;
        },
        "Bypass on in both", turn);
    require(children().size() == 2, "each instance has its own program");
    shut(a, host, 1);
    require(children().size() == 1, "closing one window stopped the wrong number of programs");
    script.open("off");
    script.wait([&] { return second.c.getParamNormalized(bypass_id) == 0.0; },
                "the other window still to work", turn);
    require(first.c.getParamNormalized(bypass_id) == 1.0, "a closed window changed its instance");
    shut(b, host);
    require(children().empty(), "a program was left");
}

// A desktop at 200%: the program says the size its controls need in the
// screen's pixels, and the view asks the host for it, once.
void scaled() {
    PlugIn plug;
    for (const int kind : {0, 1, 2}) {
        Host host;
        host.tells = kind != 1;
        host.refuses = kind == 2;
        const auto turn = [&] { host.turn(); };
        Scripted script("hello\nshown 1120 640\ngate later\nshown 1200 700\n");
        IPlugView* view = open(plug, host);
        require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
        script.wait([&] { return host.asked.size() == 1; }, "the view's request for a size", turn);
        require(host.asked[0].getWidth() == 1120 && host.asked[0].getHeight() == 640,
                "the size the view asked the host for");
        ViewRect size;
        require(view->getSize(&size) == kResultOk, "getSize");
        // Told by the host or not, the view's size is the host's answer.
        if (host.refuses)
            require(size.getWidth() == 560 && size.getHeight() == 620,
                    "the view took a size the host refused");
        else
            require(size.getWidth() == 1120 && size.getHeight() == 640, "the view's size");
        // What the window needs later is its least size, and never
        // resizes the host's window.
        script.open("later");
        script.wait(
            [&] {
                ViewRect small(0, 0, 100, 50);
                return view->checkSizeConstraint(&small) == kResultOk && small.getWidth() == 1200 &&
                       small.getHeight() == 700;
            },
            "the least size to follow the program", turn);
        require(host.asked.size() == 1, "the view asked the host for a size a second time");
        shut(view, host);
    }
}

// A view the host keeps and opens again after the desktop's scale has
// changed (jrp's review of 570090b): each opening asks the host, once, for
// the room the controls need then, and the least size is that opening's.
void reopens_scaled() {
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    IPlugView* view = open(plug, host);
    ViewRect size;
    {
        Scripted script("hello\nshown\nexpect summary\nbypass 1\n");
        require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
        script.wait([&] { return plug.c.getParamNormalized(bypass_id) == 1.0; }, "Bypass", turn);
        require(host.asked.empty(), "the view asked for a size it already had");
        require(view->removed() == kResultOk, "removed");
    }
    {
        // At 200% now.
        Scripted script("hello\nshown 1120 840\n");
        require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk,
                "attached again");
        script.wait([&] { return host.asked.size() == 1; }, "a request for room", turn);
        require(host.asked[0].getWidth() == 1120 && host.asked[0].getHeight() == 840 &&
                    view->getSize(&size) == kResultOk && size.getWidth() == 1120 &&
                    size.getHeight() == 840,
                "the view did not get the room its controls need at the new scale");
        ViewRect small(0, 0, 100, 50);
        require(view->checkSizeConstraint(&small) == kResultOk && small.getWidth() == 1120 &&
                    small.getHeight() == 840,
                "the least size is not the new scale's");
        require(view->removed() == kResultOk, "removed");
    }
    {
        // Back at 100%: the host's size stands, and the least is smaller again.
        Scripted script("hello\nshown\nexpect summary\nbypass 0\n");
        require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk,
                "attached a third time");
        script.wait([&] { return plug.c.getParamNormalized(bypass_id) == 0.0; }, "Bypass", turn);
        ViewRect small(0, 0, 100, 50);
        require(host.asked.size() == 1 && view->checkSizeConstraint(&small) == kResultOk &&
                    small.getWidth() == 560 && small.getHeight() == 620 &&
                    view->getSize(&size) == kResultOk && size.getWidth() == 1120,
                "the least size is still the larger scale's, or the host's size was changed");
    }
    shut(view, host);
    require(children().empty(), "a program was left");
}

// A host that closes its window before it tells the view: the program
// says so and ends, and nothing is logged or held against the window.
void host_closes_first() {
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    {
        Scripted script("hello\nshown\nexpect summary\nclosed\nexit 0\n");
        IPlugView* view = open(plug, host);
        require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
        script.wait([&] { return host.events.size() == 1; }, "the program to be collected", turn);
        require(children().empty() && script.count("start ") == 1, "the program was started again");
        require(!logged(plug, "window program"), plug.c.diagnostics());
        shut(view, host);
    }
    Scripted script("hello\nshown\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached again");
    script.wait_for("start ", 1, turn);
    shut(view, host);
}

// A program that ends after showing its window, by itself or by a crash:
// the opening is stopped, the log and the host's window say so, no window
// is started in its place by itself, the view still answers the host, and
// the same view opens again.
void ends_later() {
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    IPlugView* view = open(plug, host);
    for (const bool crash : {false, true}) {
        Scripted script(crash ? "hello\nshown\nexpect summary\ndie\n" : "hello\nshown\nexit 3\n");
        require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
        const std::string how =
            crash ? "was ended by signal 15 (Terminated)" : "exited with status 3";
        script.wait([&] { return logged(plug, how); }, "the log line", turn);
        require(logged(plug, "Convolver's window closed: the window program ") &&
                    logged(plug, "/convolver-window-scripted " + how +
                                     ". Close and reopen the plug-in's window to start it again."),
                plug.c.diagnostics());
        stopped_says_so(host);
        const auto until = Clock::now() + std::chrono::milliseconds(700);
        while (Clock::now() < until)
            host.turn();
        require(script.count("start ") == 1, "a window was started in the ended one's place");
        // The view still answers the host.
        ViewRect wanted(0, 0, 600, 240), size;
        require(view->onSize(&wanted) == kResultOk && view->getSize(&size) == kResultOk &&
                    size.getWidth() == 600,
                "onSize without a program");
        require(view->removed() == kResultOk, "removed");
    }
    still_offered(plug, "a window program ended");
    Scripted script("hello\nshown\nexpect summary\n");
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk,
            "the view does not open again after a program ended");
    script.wait_for("summary ", 1, turn);
    shut(view, host);
    require(children().empty(), "a program was left");
}

// A host that only hides its plug-in window when the user closes it
// (Ardour) tells the view nothing when it shows the window again. The X
// server does: after a program has ended, the host showing its window
// starts the program again in the same holder, with what is true then.
// The user's reopening is the retry: nothing comes back by itself, and
// each showing after a hiding is one start, of a program that ends every
// time too. (The host's first showing is `first-showing`'s.)
void comes_back() {
    PlugIn plug;
    Host host;
    Files files;
    HostWindow& window = host_window();
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nshown\nexpect summary\ndie\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    const auto holders = window.inside();
    require(holders.size() == 1, "the holder");
    script.wait([&] { return logged(plug, "was ended by signal 15 (Terminated)"); }, "the log line",
                turn);
    stopped_says_so(host);
    require(window.inside() == holders, "the holder went with the program, or another was made");
    // Meanwhile the host loads a filter and the user sets Bypass there.
    plug.c.load_file(files.good.string());
    plug.c.setParamNormalized(bypass_id, 1.0);
    for (int i = 0; i < 20; ++i)
        host.turn();
    require(script.count("start ") == 1, "the window came back by itself");
    // The host hides its window, which starts nothing, and shows it again.
    script.rewrite("hello\nshown 700 300\nexpect summary\nnote back\ngate again\ndie\n");
    const auto asked = host.asked.size();
    window.hide();
    for (int i = 0; i < 20; ++i)
        host.turn();
    require(script.count("start ") == 1, "hiding the host's window started a program");
    window.show();
    script.wait_for("noted back", 1, turn);
    require(script.count("start ") == 2 && children().size() == 1 &&
                script.last("start ") == start_line(holders[0]) && window.inside() == holders,
            "the window did not come back in the same holder: " + script.last("start "));
    says_nothing(host);
    require(script.last_has("summary ", "|room one.wav|") &&
                script.last_has("summary ", "bypass=1"),
            "the window came back with an old summary: " + script.last("summary "));
    // Room is asked of the host once an opening, and this is the same one:
    // once the view has taken the returned window's needs (it corrects a
    // size under them), it has not asked again.
    script.wait(
        [&] {
            ViewRect small(0, 0, 100, 50);
            return view->checkSizeConstraint(&small) == kResultOk && small.getWidth() == 700 &&
                   small.getHeight() == 300;
        },
        "the view to take the returned window's needs", turn);
    require(host.asked.size() == asked, "the host was asked for room again in the same opening");
    require(!logged(plug, "could not be shown") && !logged(plug, "cannot"), plug.c.diagnostics());
    // It ends again and says so again, and is back when the host shows
    // only the window it gave the view (Ardour unmaps that one too).
    script.rewrite("hello\nshown\nexpect summary\nnote third\ngate stay\n");
    script.open("again");
    script.wait([&] { return children().empty(); }, "the second ending", turn);
    stopped_says_so(host);
    window.hide(false);
    window.show(false);
    script.wait_for("noted third", 1, turn);
    require(children().size() == 1 && script.count("start ") == 3, "the third window");
    says_nothing(host);
    // The view closed and opened by the host in the ordinary way meanwhile
    // is a new opening, with a holder of its own.
    require(view->removed() == kResultOk, "removed");
    require(children().empty() && host.events.empty() && host.timers.empty(),
            "removing the view left a program or the run loop");
    script.wait([&] { return window.inside().empty(); }, "the holder to go", turn);
    // A program that ends every time is started once for each showing,
    // and held against nothing else.
    script.rewrite("hello\nshown\nexpect summary\nexit 7\n");
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached again");
    for (std::size_t starts = 1; starts <= 3; ++starts) {
        script.wait([&] { return script.count("exit 7") == starts && children().empty(); },
                    "ending number " + std::to_string(starts), turn);
        stopped_says_so(host);
        const auto until = Clock::now() + std::chrono::milliseconds(300);
        while (Clock::now() < until)
            host.turn();
        require(script.count("start ") == 3 + starts, "a program that ended was started again");
        if (starts < 3) {
            window.hide();
            window.show();
        }
    }
    require(has_editor() && !logged(plug, "Convolver's window cannot be shown"),
            "a program that ends every time was held against the whole host");
    shut(view, host);
    require(children().empty(), "a program was left");
    convolver::forget_recent_files();
}

// The host destroys the window it gave the view without removing the view
// first. The program says so and ends, nothing is logged, nothing is
// started in a window that has gone however the host's outer window is
// shown, and the view is removed and opens in a new window as ever.
// `crashes`: the program is killed instead of saying so, which is logged
// as any ending and starts nothing either.
void host_destroys_window(bool crashes) {
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    IPlugView* view = open(plug, host);
    {
        HostWindow window;
        Scripted script(crashes ? "hello\nshown\nexpect summary\ngate destroyed\ndie\n"
                                : "hello\nshown\nexpect summary\ngate destroyed\nclosed\nexit 0\n");
        require(view->attached(window.handle(), kPlatformTypeX11EmbedWindowID) == kResultOk,
                "attached");
        script.wait_for("summary ", 1, turn);
        window.destroy();
        for (int i = 0; i < 20; ++i)
            host.turn();
        script.open("destroyed");
        script.wait([&] { return children().empty() && host.events.size() == 1; },
                    "the program to end", turn);
        require(logged(plug, "window program") == crashes, plug.c.diagnostics());
        window.hide();
        window.show();
        const auto until = Clock::now() + std::chrono::milliseconds(300);
        while (Clock::now() < until)
            host.turn();
        require(script.count("start ") == 1 && children().empty(),
                "a program was started in a window that has gone");
        require(view->removed() == kResultOk && host.events.empty() && host.timers.empty(),
                "removed after the host's window had gone");
    }
    still_offered(plug, "the host destroyed its window first");
    Scripted script("hello\nshown\nexpect summary\n");
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk,
            "attached to a new window");
    script.wait_for("summary ", 1, turn);
    shut(view, host);
    require(children().empty(), "a program was left");
}

// A program that says it cannot run here, or ends by itself before any
// window without a word (a missing desktop library): evidence about the
// whole host process. The log says why, in the program's words when it
// gave any, the host's window says that no window can be shown, the host
// showing it again starts nothing, and the view is not offered again.
// `gone_first`: the program has ended before the view sends it anything (a
// missing library ends it in the loader, and a busy host gets to its
// socket later). The verdict is the same as when the ending is seen a
// moment later on the socket.
void ends_early(bool says, bool gone_first = false) {
    PlugIn plug;
    Host host;
    Scripted script(says ? "hello\nfailed cannot open the display \":7\"\nexit 2\n" : "exit 127\n");
    if (gone_first)
        host.before_socket = [&] {
            if (host.events.empty()) // The X11 connection's: no program yet.
                return;
            script.wait_for("exit ", 1, [] {});
            // Noted just before it ends: until its socket has closed.
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        };
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    const std::string how =
        says ? "exited with status 2 (cannot open the display \":7\")" : "exited with status 127";
    script.wait([&] { return logged(plug, how); }, "the log line", [&] { host.turn(); });
    require(logged(plug, "Convolver's window cannot be shown: the window program ") &&
                logged(plug, how + ". The host's own controls still work; the window is not "
                                   "offered again until the host is restarted."),
            plug.c.diagnostics());
    stopped_says_so(host);
    host_window().hide();
    host_window().show();
    const auto until = Clock::now() + std::chrono::milliseconds(300);
    while (Clock::now() < until)
        host.turn();
    require(script.count("start ") == 1 && host_window().says(),
            "a program was started where no window can be shown");
    shut(view, host);
    given_up(plug, "the window program ");
}

// The first window program cannot run here (`says`: it says so and ends;
// otherwise it ends as a program does whose library is missing): the second
// is started in its place at once, in the same opening, and shows the
// window. The log says which was passed over and why; the window is still
// offered; and the next opening, of this instance or another, starts the
// second alone.
void falls_to_next(bool says) {
    PlugIn plug, other;
    Host host;
    const auto turn = [&] { host.turn(); };
    Scripted script(says ? "hello\nfailed its toolkit could not start\nexit 1\n" : "exit 127\n");
    script.second("hello\nshown\nexpect summary\nbypass 1\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait([&] { return plug.c.getParamNormalized(bypass_id) == 1.0; },
                "the second program's window to work", turn);
    const std::string how =
        says ? "exited with status 1 (its toolkit could not start)" : "exited with status 127";
    require(logged(plug, "Convolver's window: the window program ") &&
                logged(plug, "convolver-window-scripted " + how +
                                 ", so it is not started again until the host is restarted. The "
                                 "window program ") &&
                logged(plug, "convolver-window-second is started in its place."),
            plug.c.diagnostics());
    require(script.count("start ") == 1 && script.second_count("start ") == 1 &&
                children().size() == 1,
            "each program once, and the second alone left running");
    still_offered(plug, "the first window program could not run");
    require(!host_window().says(), "a window that is shown says it has stopped");
    // Another instance, and this one again: the second program alone.
    IPlugView* more = open(other, host);
    require(more->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attach another");
    script.wait([&] { return other.c.getParamNormalized(bypass_id) == 1.0; },
                "another instance's window to work", turn);
    shut(more, host, 1);
    require(view->removed() == kResultOk, "removed");
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached again");
    script.wait([&] { return script.second_count("start ") >= 3; }, "the window again", turn);
    require(script.count("start ") == 1 && script.second_count("start ") == 3,
            "a program that cannot run here was started again: " +
                std::to_string(script.count("start ")) + " and " +
                std::to_string(script.second_count("start ")));
    require(!logged(other, "Convolver's window"), other.c.diagnostics());
    shut(view, host);
    require(children().empty(), "a program was left");
}

// Neither window program can run here: each is tried once, the log names
// both with what each did, the window says in the host's that it cannot be
// shown, and it is not offered again.
void none_can_run() {
    PlugIn plug;
    Host host;
    Scripted script("exit 127\n");
    script.second("hello\nfailed its toolkit could not start\nexit 1\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    const std::string last = "exited with status 1 (its toolkit could not start). The host's";
    script.wait([&] { return logged(plug, last); }, "the log line", [&] { host.turn(); });
    require(logged(plug, "Convolver's window cannot be shown: none of its window programs can "
                         "run here: the window program ") &&
                logged(plug, "convolver-window-scripted exited with status 127; the window "
                             "program ") &&
                logged(plug, "convolver-window-second " + last),
            plug.c.diagnostics());
    stopped_says_so(host);
    host_window().hide();
    host_window().show();
    const auto until = Clock::now() + std::chrono::milliseconds(300);
    while (Clock::now() < until)
        host.turn();
    require(script.count("start ") == 1 && script.second_count("start ") == 1,
            "a program was started again where none can run");
    shut(view, host);
    given_up(plug, "none of its window programs can run here: ");
}

// A first program that crashes, or says the host's window had gone, is not
// passed over: that is one opening's fault, the second program is not
// started, and the next opening starts the first again.
void fault_does_not_fall(bool crashes) {
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    Scripted script(crashes ? "hello\ndie\n"
                            : "hello\nmissed the host's window is not there\nexit 1\n");
    script.second("hello\nshown\nexpect summary\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    const std::string expected = "Convolver's window could not be shown this time: the window "
                                 "program ";
    script.wait([&] { return logged(plug, expected); }, expected, turn);
    stopped_says_so(host);
    require(script.second_count("start ") == 0 && !logged(plug, "in its place"),
            "another window program was started after a fault of one opening");
    require(view->removed() == kResultOk, "removed");
    script.rewrite("hello\nshown\nexpect summary\nbypass 1\n");
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached again");
    script.wait([&] { return plug.c.getParamNormalized(bypass_id) == 1.0; },
                "the first program's window at the next opening", turn);
    require(script.count("start ") == 2 && script.second_count("start ") == 0,
            "the next opening did not start the first program");
    shut(view, host);
    still_offered(plug, "a window program failed for one opening");
}

// One instance's first program is slow to show its window, and meanwhile
// another instance's first program ends as one that cannot run: the second
// program is started for that instance. Then the slow one shows its window
// after all: it can run here, so the next opening starts it again.
void shown_can_run() {
    PlugIn slow, quick, later;
    Host host;
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nnote reading\ngate show\nshown\nexpect summary\nbypass 1\n");
    script.second("hello\nshown\nexpect summary\nbypass 1\n");
    IPlugView* a = open(slow, host);
    require(a->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk,
            "attach the slow one");
    // Until it is reading its script, not only started: a program records
    // its start before it opens the script, and one that opened it after
    // the next line here took the quick one's script for its own (seen
    // once, in CI's Ubuntu 22.04 job: the slow one's program ended with
    // 127 as well).
    script.wait_for("noted reading", 1, turn);
    script.rewrite("exit 127\n");
    IPlugView* b = open(quick, host);
    require(b->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk,
            "attach the quick one");
    script.wait([&] { return quick.c.getParamNormalized(bypass_id) == 1.0; },
                "the second program's window for the quick one", turn);
    require(logged(quick, "is started in its place") && !logged(slow, "Convolver's window"),
            quick.c.diagnostics() + slow.c.diagnostics());
    script.rewrite("hello\nshown\nexpect summary\nbypass 1\n");
    script.open("show");
    // Read in order: once its Bypass has arrived, its window has been seen.
    script.wait([&] { return slow.c.getParamNormalized(bypass_id) == 1.0; },
                "the slow one's window to work", turn);
    IPlugView* c = open(later, host);
    require(c->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk,
            "attach a later one");
    script.wait([&] { return later.c.getParamNormalized(bypass_id) == 1.0; },
                "the first program's window for a later one", turn);
    require(script.count("start ") == 3 && script.second_count("start ") == 1,
            "a program that showed a window was not started for the next opening: " +
                std::to_string(script.count("start ")) + " and " +
                std::to_string(script.second_count("start ")));
    shut(c, host, 2);
    shut(b, host, 1);
    shut(a, host);
    require(children().empty(), "a program was left");
}

// A program that crashes before any window: this opening's fault. The log
// says so and the window is still offered.
void crashes_early() {
    PlugIn plug;
    Host host;
    Scripted script("hello\ndie\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    const std::string how = "was ended by signal 15 (Terminated). Close and reopen the plug-in's "
                            "window to try again";
    script.wait([&] { return logged(plug, how); }, "the log line", [&] { host.turn(); });
    require(logged(plug, "Convolver's window could not be shown this time: the window program "),
            plug.c.diagnostics());
    stopped_says_so(host);
    shut(view, host);
    still_offered(plug, "a window program crashed");
}

// A host whose run loop does not take the view's timer, its X11 connection
// (`refused` 1) or the program's socket (2), on one frame (jrp's review of 570090b): a window that
// could not follow the plug-in or answer its controls is not shown, nothing is left running or
// registered, and the refusal stays with that opening. Another instance's window, open at the time,
// goes on working, closes and opens again.
void loop_refuses(int refused) {
    const bool timer = refused == 0;
    Files files;
    PlugIn working, plug;
    Host good, host;
    const auto turn = [&] { good.turn(); };
    Scripted script("hello\nshown\nexpect summary\ngate load\nload " + files.good.string() + "\n");
    IPlugView* open_view = open(working, good);
    require(open_view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("summary ", 1, turn);
    host.refuses_timer = timer;
    host.refuses_socket = refused == 1;
    if (refused == 2)
        host.most_events = 1;
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultFalse,
            "attached to a run loop that refused the view");
    require(logged(plug, std::string("Convolver's window could not be shown this time: this "
                                     "host's run loop did not take ") +
                             (timer          ? "the window's timer. Close and reopen"
                              : refused == 1 ? "the window's X11 connection. Close and reopen"
                                             : "the socket of the window program ")),
            plug.c.diagnostics());
    require(host_window().inside().size() == 1, "a refused view left its holder");
    require(host.events.empty() && host.timers.empty() && children().size() == 1,
            "a refused view left a handler or a program");
    view->setFrame(nullptr);
    require(view->release() == 0, "release");
    still_offered(plug, "one frame's run loop refused the view");
    // The other instance's window still loads a filter, and opens again.
    script.open("load");
    script.wait([&] { return filter_of(working) == "room one.wav"; }, "the other window to load",
                turn);
    shut(open_view, good);
    IPlugView* again = open(working, good);
    require(again->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk,
            "the other instance's window does not open again");
    script.wait_for("start ", 2, turn);
    shut(again, good);
    // And the refused instance opens on a frame that takes it.
    host.refuses_timer = host.refuses_socket = false;
    host.most_events = static_cast<std::size_t>(-1);
    IPlugView* retried = open(plug, host);
    require(retried->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk,
            "the refused instance does not open at the next try");
    shut(retried, host);
    require(children().empty(), "a program was left");
    convolver::forget_recent_files();
}

// A program that something else holds after it is killed, as a debugger
// attached to it does: closing the window gives the host's thread back
// within the limit, the log says what was left, and it is collected later
// with no window open and nothing more asked.
void held() {
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nheld\nshown\nignore\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("ignore", 1, turn);
    const std::string holder = script.last("held ");
    if (holder.empty()) {
        // A system that lets no process attach to another: not testable here.
        std::cerr << "held: not tested: " << script.last("not-held ") << '\n';
        shut(view, host);
        return;
    }
    const auto before = Clock::now();
    const tresult removed = view->removed();
    const auto took = Clock::now() - before;
    ::kill(static_cast<pid_t>(std::stol(holder.substr(5))), SIGKILL);
    require(removed == kResultOk && host.events.empty() && host.timers.empty(), "removed");
    require(took < convolver::window::most_stop + std::chrono::seconds(1),
            "closing the window took too long");
    require(logged(plug, "Convolver's window closed, but the window program ") &&
                logged(plug, " was stopped, but cannot be collected yet") &&
                logged(plug, ". It is collected when it ends."),
            plug.c.diagnostics());
    view->setFrame(nullptr);
    require(view->release() == 0, "release");
    const auto until = Clock::now() + std::chrono::seconds(10);
    while (!children().empty()) {
        require(Clock::now() < until, "the held program was never collected");
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

// A program whose wait the kernel refuses (Linux 5.3 does, by a handle):
// closing the window still stops it, and the log says what was refused and
// that it is left to the host, not that it is collected when it ends,
// which nothing here can do.
void refused_wait() {
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nshown\nignore\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("ignore", 1, turn);
    faults::wait_fails(EINVAL);
    const tresult removed = view->removed();
    faults::wait_fails(0, 0);
    require(removed == kResultOk && host.events.empty() && host.timers.empty(), "removed");
    require(logged(plug, "Convolver's window closed, but the window program ") &&
                logged(plug, " was stopped, and could not be collected (Invalid argument). "
                             "Convolver cannot collect it: it is left to the host.") &&
                !logged(plug, "It is collected when it ends."),
            plug.c.diagnostics());
    view->setFrame(nullptr);
    require(view->release() == 0, "release");
    // Nothing of the plug-in's collects it: this test does, as the host.
    const auto left = children();
    require(left.size() == 1, std::to_string(left.size()) + " programs left, not one");
    siginfo_t ended{};
    const auto until = Clock::now() + std::chrono::seconds(10);
    while (::waitid(P_PID, static_cast<id_t>(std::stol(left.front())), &ended, WEXITED | WNOHANG) ==
               0 &&
           ended.si_pid == 0) {
        require(Clock::now() < until, "the program was not stopped");
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    require(ended.si_code == CLD_KILLED && ended.si_status == SIGKILL,
            "the program was not stopped when its wait was refused");
}

#ifdef CONVOLVER_TEST_KEYBOARD_HOLDER
// Who has the keyboard, as a face asks once its file dialog has closed
// (keyboard_holder() in plugins/window/embed_x11.hpp), with the windows of
// three connections to the X server: the host's, the face's toolkit's, and
// a third's, which is another program's or a library's own in the face's
// process, as the desktop's file dialog is. No window manager runs here,
// so each window is given the keyboard outright.
void keyboard_holders() {
    using convolver::window::Keyboard;
    Display* host = XOpenDisplay(nullptr);
    Display* face = XOpenDisplay(nullptr);
    Display* third = XOpenDisplay(nullptr);
    require(host && face && third, "three connections to the X server");
    xcb_connection_t* asked = xcb_connect(nullptr, nullptr);
    require(asked && !xcb_connection_has_error(asked), "a connection to ask the server's setup of");
    const unsigned long mask = xcb_get_setup(asked)->resource_id_mask;
    xcb_disconnect(asked);
    const char* named = std::getenv("CONVOLVER_TEST_PLACE");
    const int place = named ? std::atoi(named) : 0;
    const int left = (place % places_across) * place_width,
              top = (place / places_across) * place_height;
    const auto shown = [&](Display* x, Window in, int at) {
        const Window made =
            XCreateSimpleWindow(x, in, in == DefaultRootWindow(x) ? left + at : 0,
                                in == DefaultRootWindow(x) ? top : 0, 60, 60, 0, 0, 0);
        XMapWindow(x, made);
        XSync(x, False);
        return made;
    };
    const auto made_by = [&](Display* x, Window window, long process) {
        XChangeProperty(x, window, XInternAtom(x, "_NET_WM_PID", False), XA_CARDINAL, 32,
                        PropModeReplace, reinterpret_cast<const unsigned char*>(&process), 1);
        XSync(x, False);
    };
    const Window hosts = shown(host, DefaultRootWindow(host), 0);
    const Window hosts_inner = shown(host, hosts, 0);
    const Window own = shown(face, DefaultRootWindow(face), 80);
    const Window dialog = shown(third, DefaultRootWindow(third), 160);
    const Window dialog_inner = shown(third, dialog, 0);
    const Window unsigned_one = shown(third, DefaultRootWindow(third), 240);
    made_by(third, dialog, static_cast<long>(::getpid()));
    // A toolkit names its process on its windows: the face's own is told
    // from the desktop's dialog by its connection, not by that.
    made_by(face, own, static_cast<long>(::getpid()));
    // `with`: None and PointerRoot are no window.
    const auto found = [&](Display* x, Window with) {
        XSetInputFocus(x, with, RevertToNone, CurrentTime);
        XSync(x, False);
        Window has = 0;
        int revert = 0;
        XGetInputFocus(host, &has, &revert);
        require(has == with, "the keyboard did not go where the test put it");
        return convolver::window::keyboard_holder(face, hosts, own, mask);
    };
    require(found(host, None) == Keyboard::free, "with no window, the keyboard is free");
    require(found(host, PointerRoot) == Keyboard::free, "following the pointer, it is free");
    require(found(host, hosts) == Keyboard::free && found(host, hosts_inner) == Keyboard::free,
            "with a window of the host's, it is free to take");
    require(found(face, own) == Keyboard::another, "with the face's own window, it stays");
    require(found(third, dialog) == Keyboard::leaving &&
                found(third, dialog_inner) == Keyboard::leaving,
            "with a window this process made on another connection, the face looks again");
    require(found(third, unsigned_one) == Keyboard::another,
            "with a window that names no process, it stays");
    made_by(third, dialog, static_cast<long>(::getpid()) + 1);
    require(found(third, dialog_inner) == Keyboard::another,
            "with another process's window, it stays");
    // A late focus change on activation goes to a tiny keyboard proxy.
    // Another FX window can have an identical proxy on the same connection.
    const auto proxy = [&](Window parent) {
        const Window child = XCreateSimpleWindow(host, parent, -1, -1, 1, 1, 0, 0, 0);
        XMapWindow(host, child);
        XSync(host, False);
        return child;
    };
    const auto after_click = [&](Window target, Window expected) {
        found(host, target);
        convolver::window::recover_click(face, hosts_inner, own, mask);
        Window has = 0;
        int revert = 0;
        XGetInputFocus(host, &has, &revert);
        require(has == expected, "recover only from the clicked host window's keyboard proxy");
    };
    const Window other = proxy(shown(host, DefaultRootWindow(host), 320));
    after_click(other, other);
    after_click(hosts_inner, hosts_inner);
    after_click(proxy(hosts), own);
    // Where the X server leaves the keyboard when the window that had it is
    // destroyed and the window manager has not had its turn. (A window
    // destroyed between the question and the look at its process cannot be
    // arranged from here.)
    XSetInputFocus(third, dialog_inner, RevertToNone, CurrentTime);
    XDestroyWindow(third, dialog);
    XSync(third, False);
    require(convolver::window::keyboard_holder(face, hosts, own, mask) == Keyboard::free,
            "after its window was destroyed, the keyboard is with no window");
    XCloseDisplay(third);
    XCloseDisplay(face);
    XCloseDisplay(host);
}

// Drive the faces' one-shot timer by hand. A restore closes a second
// dialog before the first wait's initial look, or between its two looks.
// In either case even a free keyboard must stay with the host.
void keyboard_restore() {
    using convolver::window::Keyboard;
    using convolver::window::KeyboardWait;
    using Then = KeyboardWait::Then;
    KeyboardWait wait;
    int due = 0;
    const auto cancel = [&] { due = 0; };
    const auto start = [&](int delay) { due = delay; };
    const auto fire = [&] {
        if (!due)
            return Then::leave;
        due = 0;
        const auto next = wait.found(Keyboard::free);
        if (next.then == Then::look)
            start(next.after);
        return next.then;
    };
    for (const bool between : {false, true}) {
        wait.dialog_closed(false, cancel, start);
        require(due == 100, "closing the dialog did not schedule the first keyboard check");
        if (between)
            require(fire() == Then::look && due == 20, "no second keyboard check pending");
        wait.dialog_closed(true, cancel, start);
        require(fire() == Then::leave, "a previous dialog's keyboard check survived a restore");
    }
    // The next ordinary close must start from scratch, even if the
    // cancelled wait had already seen the keyboard free once.
    wait.dialog_closed(false, cancel, start);
    require(fire() == Then::look && fire() == Then::take,
            "an ordinary close after a restore did not take the keyboard after two fresh looks");
}

// When a face looks for the keyboard after its dialog closed and what it
// does about what it finds (KeyboardWait in plugins/window/embed_x11.hpp),
// with no X server: the answers of keyboard_holder() are given here.
void keyboard_waits() {
    using convolver::window::Keyboard;
    using convolver::window::KeyboardWait;
    using Then = KeyboardWait::Then;
    // What a wait does after these answers, and how long it waited in all
    // between them.
    struct Went {
        Then then;
        int after;
        int asked;
    };
    const auto after = [](std::initializer_list<Keyboard> answers, int repeat_last = 0) {
        KeyboardWait wait;
        Went went{Then::look, 0, 0};
        const auto ask = [&](Keyboard answer) {
            require(went.then == Then::look, "a wait that had ended was asked again");
            const auto next = wait.found(answer);
            went.then = next.then;
            if (next.then == Then::look)
                went.after += next.after;
            ++went.asked;
        };
        for (const Keyboard answer : answers)
            ask(answer);
        for (int more = 0; more < repeat_last && went.then == Then::look; ++more)
            ask(*(answers.end() - 1));
        return went;
    };
    const auto free = Keyboard::free, another = Keyboard::another, leaving = Keyboard::leaving;
    // One answer decides nothing: a second is asked for 20 ms later.
    for (const Keyboard one : {free, another, leaving}) {
        const Went went = after({one});
        require(went.then == Then::look && went.after == 20,
                "one answer decided, or the second was not asked for 20 ms later");
    }
    require(after({free, free}).then == Then::take, "free twice: the keyboard is taken");
    require(after({another, another}).then == Then::leave,
            "another program's window twice: the keyboard stays");
    // Two that differ, in each order, and the desktop's dialog twice: looked
    // at again a tenth of a second later, never taken or left on that.
    for (const auto& pair :
         std::initializer_list<std::pair<Keyboard, Keyboard>>{{free, another},
                                                              {another, free},
                                                              {free, leaving},
                                                              {leaving, free},
                                                              {another, leaving},
                                                              {leaving, another},
                                                              {leaving, leaving}}) {
        const Went went = after({pair.first, pair.second});
        require(went.then == Then::look && went.after == 20 + 100,
                "two answers that settle nothing: looked at again 100 ms later");
    }
    // The first of the next look is not compared with the last of this one.
    require(after({leaving, free, free}).then == Then::look,
            "a look's first answer was compared with the look before");
    // The desktop's dialog going: seen, then gone between two, then free.
    require(after({leaving, leaving, leaving, free, free, free}).then == Then::take,
            "the dialog gone at the third look: the keyboard is taken");
    require(after({leaving, leaving, another, another}).then == Then::leave,
            "the user went to another program as the dialog went: the keyboard stays");
    // A dialog that never goes: 21 looks of two, and nothing more. The
    // numbers are written out here, so that a change to the class's is a
    // change to this case and to the plan, which gives them.
    const Went never = after({leaving}, 1000);
    require(never.then == Then::leave && never.asked == 42 && never.after == 2420,
            "a dialog that stays is looked at " + std::to_string(never.asked) + " times over " +
                std::to_string(never.after) + " ms, not 42 times over 2420 ms");

    // The keyboard gone from the window soon after a click in it
    // (ClickKeyboard): the face looks where it went, with the click's own
    // time, once for each click, and not when the click was a while ago.
    using convolver::window::ClickKeyboard;
    // A host that reaches its proxy at 195 ms escaped the last look at
    // 180 ms. Check the whole schedule without depending on timer jitter.
    const auto check_looks = [](ClickKeyboard& keyboard, long long start) {
        require(keyboard.next_look() == 60, "the first look after taking the keyboard");
        for (int elapsed = 90; elapsed <= 240; elapsed += 30)
            require(keyboard.next_look() == 30 && keyboard.recent(start + elapsed),
                    "missing look after " + std::to_string(elapsed) + " ms");
        require(!keyboard.next_look(), "a look after the last");
        // Late timers add up: the last look still acts when it runs late.
        require(keyboard.recent(start + 300) && !keyboard.recent(start + 301),
                "a look may act for 300 ms after taking the keyboard");
    };
    {
        ClickKeyboard click;
        require(!click.lost(1000), "the keyboard lost with no click before: nothing to look for");
        require(!click.next_look(), "a look with no click before");
        for (int again = 0; again < 2; ++again) {
            click.clicked(500, 76);
            check_looks(click, 500);
        }
        click.clicked(1000, 77);
        require(click.lost(1020) == 77UL,
                "lost 20 ms after a click: looked for at the click's time");
        require(!click.lost(1030), "lost again after the same click: once for each click");
        require(click.recent(1060), "the host can still move the keyboard to its proxy");
        require(!click.recent(1301), "a delayed timer must leave the keyboard alone");
        click.clicked(2000, 78);
        require(click.lost(2250) == 78UL, "lost 250 ms after a click: still the host's answer");
        click.clicked(3000, 79);
        require(!click.lost(3251), "lost 251 ms after a click: the user went elsewhere");
        require(!click.lost(3010), "a click that was too old once is not looked at again");
        click.clicked(4000, 80);
        click.clicked(4100, 81);
        require(click.lost(4200) == 81UL, "two clicks: the later one's time");
        click.clicked(5000, 82);
        require(!click.lost(4990), "a clock that went back: nothing");
    }
    {
        // The keyboard taken with no click, after the dialog closed: a
        // host may answer that as it answers a click, so the look that
        // follows is allowed as after a click, and there is no click's
        // time to take the keyboard at again.
        ClickKeyboard after_dialog;
        after_dialog.taken(1000);
        check_looks(after_dialog, 1000);
        require(after_dialog.recent(1060) && !after_dialog.recent(1301),
                "the look after the dialog's take is allowed for as long as a click's");
        require(!after_dialog.lost(1010), "a take with no click was taken for a click");
        // After a click, the take leaves the click's own time as it was.
        after_dialog.clicked(2000, 90);
        after_dialog.taken(2100);
        require(after_dialog.recent(2340) && after_dialog.lost(2200) == 90UL,
                "a take after a click changed the time the click is answered at");
    }
}
#endif

// A program that sends many messages at once: each call from the host's
// run loop handles only some and comes back, so the host's own work goes on
// between them, and every message is still handled.
void bursts() {
    PlugIn plug;
    Host host;
    // After the burst the program reads to the end, as a window does.
    Scripted script("hello\nshown\nexpect summary\nburst 100\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("burst", 1, [] {}); // All of them wait in the socket, unread.
    const auto handled = [&] {
        return static_cast<std::size_t>(std::count_if(
            plug.handler.edits.begin(), plug.handler.edits.end(),
            [](const auto& edit) { return edit.kind == 'p' && edit.id == bypass_id; }));
    };
    std::size_t before = 0, turns = 0;
    while (handled() < 100) {
        host.turn();
        const std::size_t now = handled();
        require(now - before <= 16,
                "one call handled " + std::to_string(now - before) + " of the program's messages");
        before = now;
        require(++turns < 1000, "the program's messages were not all handled");
    }
    require(turns >= 7, "the messages were handled in fewer calls than the limit allows");
    shut(view, host);
    require(children().empty(), "a program was left");
}

// A program that stops reading while the plug-in goes on changing (a
// program held by a debugger, a desktop that has stalled): the host is
// never held up, the program is never ended for it, the log says so after
// ten seconds, and when it reads again it is shown what is true then.
void slow_reader() {
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nshown 600 240\nexpect summary\nnote reading\ngate read\nleave\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("noted reading", 1, turn);
    script.wait([&] { return host.asked.size() == 1; }, "the window to be shown", turn);
    // The plug-in changes more often than the socket has room for.
    const auto before = Clock::now();
    for (int i = 0; i < 4000; ++i) {
        plug.c.setParamNormalized(bypass_id, i % 2 ? 0.0 : 1.0);
        host.timers[0].handler->onTimer();
        require(!host.timers.empty(), "a program that was not reading was ended");
    }
    require(Clock::now() - before < std::chrono::seconds(20), "a slow program held up the host");
    require(children().size() == 1 && !logged(plug, "Convolver's window closed"),
            "a program that was not reading was ended: " + plug.c.diagnostics());
    const std::string said = "Convolver's window may be out of date: the window program ";
    const auto limit = Clock::now() + std::chrono::seconds(20);
    for (int i = 0; !logged(plug, said); ++i) {
        require(Clock::now() < limit,
                "the log does not say that the window is out of date: " + plug.c.diagnostics());
        plug.c.setParamNormalized(bypass_id, i % 2 ? 0.0 : 1.0);
        host.timers[0].handler->onTimer();
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    require(children().size() == 1, "a program that was not reading was ended");
    // It reads again: after what was queued it is shown what is true now.
    plug.c.setParamNormalized(bypass_id, 1.0);
    script.open("read");
    script.wait_for("leave", 1, turn);
    const auto settled = Clock::now() + std::chrono::milliseconds(1500);
    while (Clock::now() < settled)
        host.turn();
    require(script.last_has("summary ", " bypass=1 "),
            "the program was not shown the plug-in's state once it read again: " +
                script.last("summary "));
    shut(view, host);
    require(children().empty(), "a program was left");
}

// One case each for a program that does what only a broken one does,
// before its window (`shows` false) or after: it is stopped, the log says
// what it did, and the fault stays with that opening, unless it shows that
// the program is not this plug-in's (`host_wide`).
void broken(const std::string& commands, const std::string& expected, bool shows = false,
            bool host_wide = false) {
    PlugIn plug;
    Host host;
    Scripted script(commands);
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait([&] { return logged(plug, expected); }, expected, [&] { host.turn(); });
    require(logged(plug, shows       ? "Convolver's window closed: the window program "
                         : host_wide ? "Convolver's window cannot be shown: the window program "
                                     : "Convolver's window could not be shown this time: the "
                                       "window program "),
            plug.c.diagnostics());
    stopped_says_so(host);
    shut(view, host);
    require(children().empty(), "a program was left");
    if (host_wide)
        given_up(plug, "the window program ");
    else
        still_offered(plug, "a broken window program");
}

// A program that never answers: the host is never held up, after ten
// seconds the program is stopped and the log says so, and that is held
// against neither the next opening nor the one after.
void hangs() {
    PlugIn plug;
    Host host;
    for (int time = 0; time < 2; ++time) {
        Scripted script("ignore\n");
        IPlugView* view = open(plug, host);
        const auto before = Clock::now();
        require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
        host.turn();
        require(Clock::now() - before < std::chrono::seconds(2),
                "a stuck program held up the host");
        const auto limit = Clock::now() + std::chrono::seconds(20);
        while (!children().empty()) {
            require(Clock::now() < limit,
                    "a stuck program was not stopped: " + plug.c.diagnostics());
            host.turn();
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        stopped_says_so(host);
        require(logged(plug, "Convolver's window could not be shown this time: the window "
                             "program ") &&
                    logged(plug, "did not show its window within 10 seconds and was stopped"),
                plug.c.diagnostics());
        shut(view, host);
    }
    still_offered(plug, "two slow starts");
}

// A host that was busy while the program started, and runs the view's
// timer before it calls for the program's socket: what the program has
// already sent is read before it is judged late.
void host_was_busy() {
    PlugIn plug;
    Host host;
    Scripted script("hello\nshown\nnote shown\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("noted shown", 1, [] {});
    std::this_thread::sleep_for(std::chrono::seconds(11));
    host.timers[0].handler->onTimer();
    require(!logged(plug, "did not show its window") && children().size() == 1 &&
                host.events.size() == 2,
            "a program that had shown its window was stopped as late: " + plug.c.diagnostics());
    shut(view, host);
    require(children().empty(), "a program was left");
}

// The host's window had gone by the time the program came to it (the user
// closed the plug-in's window while the program was starting): the log says
// so, and the window is still offered, to this instance and to others.
void host_window_gone() {
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    {
        Scripted script("hello\nmissed the host's window is not there\nexit 1\n");
        IPlugView* view = open(plug, host);
        require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
        script.wait([&] { return logged(plug, "exited with status 1"); }, "the log line", turn);
        require(
            logged(plug, "Convolver's window could not be shown this time: the window program ") &&
                logged(plug, "exited with status 1 (the host's window is not there). Close and "
                             "reopen the plug-in's window to try again; the host's own "
                             "controls work meanwhile."),
            plug.c.diagnostics());
        shut(view, host);
    }
    still_offered(plug, "the host's window had gone");
    Scripted script("hello\nshown\nexpect summary\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached again");
    script.wait_for("summary ", 1, turn);
    shut(view, host);
    require(children().empty(), "a program was left");
}

// A host that answers an edit from the window by closing the window and
// letting go of the view, inside the call: the view lasts until its own
// call is over (the sanitizer reports a use of freed memory otherwise).
void closes_in_callback() {
    PlugIn plug;
    Host host;
    Scripted script("hello\nshown\nexpect summary\nbypass 1\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    bool released = false;
    plug.handler.on_edit = [&] {
        if (released)
            return;
        released = true;
        require(view->removed() == kResultOk, "removed inside the edit");
        view->setFrame(nullptr);
        require(view->release() == 0, "the view was not released");
    };
    script.wait([&] { return released; }, "the edit from the window", [&] { host.turn(); });
    plug.handler.on_edit = nullptr;
    require(host.events.empty() && host.timers.empty(), "the view stayed in the host's run loop");
    require(children().empty(), "a program was left");
}

// What is no window to attach to.
void unsupported() {
    PlugIn plug;
    Host host;
    Scripted script("hello\nshown\n");
    IPlugView* view = open(plug, host);
    require(view->attached(nullptr, kPlatformTypeX11EmbedWindowID) == kResultFalse &&
                view->attached(parent(), kPlatformTypeHWND) == kResultFalse,
            "attached to no window, or to another system's");
    require(script.lines().empty() && children().empty(), "a program was started");
    view->setFrame(nullptr);
    require(view->release() == 0, "release");
    IPlugView* again = plug.view();
    require(has_editor() && again != nullptr, "a refused window was held against the view");
    require(again->release() == 0, "release");
}

// A build with no window program beside it: no view, and Status never
// names a chooser. (main() names a face that is not there before the
// program is first looked for.)
void no_program() {
    PlugIn plug;
    require(!has_editor() && plug.view() == nullptr, "a view was offered without a window program");
    require(!names_chooser(plug), "Status names a chooser that is not there");
}

// A host without the run loop: evidence about the host, so the window is
// not offered again. Unless a window has been shown in this run (`after`):
// then this host can show one, and the fault is that frame's.
void no_loop(bool after) {
    PlugIn first, plug;
    Host good, host;
    if (after) {
        Scripted shows("hello\nshown\nexpect summary\nbypass 1\n");
        IPlugView* view = open(first, good);
        require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
        shows.wait([&] { return first.c.getParamNormalized(bypass_id) == 1.0; }, "a shown window",
                   [&] { good.turn(); });
        shut(view, good);
    }
    host.offers_loop = false;
    Scripted script("hello\nshown\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultFalse,
            "attached without a run loop");
    require(script.lines().empty(), "a program was started");
    view->setFrame(nullptr);
    require(view->release() == 0, "release");
    const std::string why = "this host gives plug-ins no run loop (VST3's Linux::IRunLoop)";
    if (after) {
        require(logged(plug, "Convolver's window could not be shown this time: " + why),
                plug.c.diagnostics());
        still_offered(plug, "one frame had no run loop");
    } else {
        given_up(plug, why);
    }
}

// One instance's window is open and in use; a second instance's program
// then says it cannot run and ends. A window has been shown in this host,
// so the fault is that program's: the log of its instance says so, the
// first window goes on working, the window is still offered to every
// instance, and the second opens at the next try, in the same view.
void second_fails() {
    Files files;
    PlugIn first, second;
    Host host;
    const auto turn = [&] { host.turn(); };
    Scripted good("hello\nshown\nexpect summary\nload " + files.good.string() +
                  "\nexpect summary\ngate later\nbypass 1\n");
    IPlugView* a = open(first, host);
    require(a->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attach the first");
    good.wait_for("summary Active|room one.wav|", 1, turn);
    {
        Scripted bad("hello\nfailed its toolkit found no display\nexit 3\n");
        IPlugView* b = open(second, host);
        require(b->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk,
                "attach the second");
        const std::string expected =
            "Convolver's window could not be shown this time: the window program ";
        bad.wait([&] { return logged(second, expected); }, expected, turn);
        require(logged(second, "exited with status 3 (its toolkit found no display)"),
                second.c.diagnostics());
        require(!logged(first, "Convolver's window c"),
                "the first instance was told of the second's failure");
        // The first's program alone, and both views still in the run loop
        // (one frame for both here): the second's says that it has stopped.
        bad.wait([&] { return children().size() == 1; }, "the second's program to end", turn);
        require(host.events.size() == 3 && host.timers.size() == 2 && bad.count("start ") == 1,
                "the first instance lost its program to the second's failure, or the second "
                "was started again");
        require(host_window().inside().size() == 2, "the two views' holders");
        still_offered(second, "a second instance's program failed");
        // The first window still works.
        good.open("later");
        good.wait([&] { return first.c.getParamNormalized(bypass_id) == 1.0; },
                  "the first window still to work", turn);
        require(filter_of(first) == "room one.wav", "the first instance's filter");
        // The second opens at the next try, in the same view.
        require(b->removed() == kResultOk, "removed");
        Scripted again("hello\nshown\nexpect summary\nbypass 1\n");
        require(b->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk,
                "attach the second again");
        again.wait([&] { return second.c.getParamNormalized(bypass_id) == 1.0; },
                   "the second window to work", turn);
        require(children().size() == 2, "the two instances do not each have a program");
        shut(b, host, 1);
    }
    shut(a, host);
    require(children().empty(), "a program was left");
    convolver::forget_recent_files();
}

// One instance's program says it cannot run while another's is still
// starting, so the window is given up; the other's window then shows. A
// window on the screen settles it: the window is offered again and Status
// names its chooser again.
void fails_while_another_starts() {
    PlugIn first, second;
    Host host;
    const auto turn = [&] { host.turn(); };
    Scripted slow("hello\ngate show\nshown\n");
    IPlugView* a = open(first, host);
    require(a->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attach the first");
    IPlugView* b = open(second, host);
    {
        Scripted bad("hello\nexit 3\n");
        require(b->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk,
                "attach the second");
        const std::string expected = "Convolver's window cannot be shown: the window program ";
        bad.wait([&] { return logged(second, expected); }, expected, turn);
        require(!has_editor() && !names_chooser(second), "the window was not given up");
    }
    slow.open("show");
    const std::string after = "Convolver's window is shown after all, so it is offered again.";
    slow.wait([&] { return logged(first, after); }, after, turn);
    still_offered(first, "a window was shown after all");
    shut(b, host, 1);
    shut(a, host);
    require(children().empty(), "a program was left");
}

// A valid filter list whose report is just under one message's limit, then
// a refused file, which takes the report over it (jrp's review of
// 570090b: 65,088 bytes, then 65,843). The window is still told what
// plays, what was refused, why and what to do.
void large_filter() {
    Files files;
    const fs::path cfg = files.folder / "many.cfg";
    PlugIn plug;
    // The report names each file by its whole path: the list is made
    // longer, a file at a time, until its report is within a refusal of
    // the limit.
    std::size_t whole = 0;
    for (int paths = 100; whole + 400 < convolver::window::most_payload; ++paths) {
        require(paths < 2000, "the report never came near the limit");
        std::ofstream out(cfg);
        out << "48000 2 2 0\n0 0\n0 0\n";
        for (int i = 0; i < paths; ++i) {
            const std::string name =
                std::string(100, static_cast<char>('a' + i % 26)) + std::to_string(i) + ".wav";
            if (!fs::exists(files.folder / name))
                write_impulse_wav(files.folder / name, 48000, 1, 64);
            out << name << "\n0\n" << i % 2 << "\n" << i % 2 << "\n";
        }
        out.close();
        require(plug.c.load_file(cfg.string()), "the list was refused");
        whole = convolver::encode_report(*plug.c.report()).size();
    }
    require(whole < convolver::window::most_payload,
            "the list's report (" + std::to_string(whole) + " bytes) is already over the limit");
    Host host;
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nshown\nexpect summary\nload " + (files.folder / "oops.cfg").string() +
                    "\nexpect summary\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("summary Active|many.cfg|", 1, turn);
    script.wait_for("summary Active|many.cfg|Problem: Could not load “oops.cfg”.", 1, turn);
    const auto report = plug.c.report();
    const auto after = convolver::encode_report(*report).size();
    require(after > convolver::window::most_payload,
            "the refusal's whole report (" + std::to_string(after) + " bytes, " +
                std::to_string(whole) + " before) fits one message, so this tests nothing");
    const std::string told = script.last("summary ");
    require(told.find("|Still playing “many.cfg”.|") != std::string::npos &&
                told.find(report->refusal_advice) != std::string::npos &&
                !report->refusal_advice.empty(),
            "the window was not told what still plays and what to do: " + told);
    require(filter_of(plug) == "many.cfg" && children().size() == 1,
            "the refusal replaced the filter, or the program was ended");
    shut(view, host);
    require(children().empty(), "a program was left");
    convolver::forget_recent_files();
}

// A file choice that was made before the project was restored and arrives
// after (jrp's review of 570090b): it is discarded and the log names it.
// The processor's saved state is the restored project's, byte for byte.
// `refreshed`: whether the view's timer runs between the restore and the
// late choice, or the choice is read first.
void late_choice(bool refreshed) {
    Files files;
    const fs::path second = files.folder / "second.wav", third = files.folder / "third.wav";
    write_impulse_wav(second, 48000, 2, 32);
    write_impulse_wav(third, 48000, 2, 16);
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nshown\nexpect summary\nload " + files.good.string() +
                    "\nexpect summary\ngate b\nload " + second.string() +
                    "\nexpect summary\ngate c\nload " + third.string() +
                    "\nnote queued\nexpect summary\ngate after\nload " + third.string() + "\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("summary Active|room one.wav|", 1, turn);
    const Project project = project_of(plug);
    script.open("b");
    script.wait_for("summary Active|second.wav|", 1, turn);
    require(saved(plug) != project.processor,
            "loading another filter did not change the saved state");
    // The user chooses a third file; the choice waits in the socket while
    // the host restores the project.
    script.open("c");
    script.wait_for("noted queued", 1, [] {});
    restore(plug, project);
    require(filter_of(plug) == "room one.wav",
            "the restore did not bring the filter back: " + filter_of(plug));
    require(saved(plug) == project.processor,
            "the restored state differs from the saved one: " + std::to_string(saved(plug).size()) +
                " bytes and " + std::to_string(project.processor.size()));
    if (refreshed)
        host.timers[0].handler->onTimer();
    host.events.back().first->onFDIsSet(host.events.back().second); // The socket.
    require(filter_of(plug) == "room one.wav",
            "a choice made before the restore replaced the restored filter");
    require(saved(plug) == project.processor,
            "a choice made before the restore changed what the project saves");
    require(logged(plug, "A filter chosen in Convolver's window was not loaded, because the "
                         "window closed, the project was restored or another filter was chosen "
                         "after its file dialog opened: " +
                             third.string()),
            plug.c.diagnostics());
    // The window is told what the restored project plays, and a choice
    // made after that is loaded.
    script.wait_for("summary Active|room one.wav|", 2, turn);
    script.open("after");
    script.wait([&] { return filter_of(plug) == "third.wav"; }, "a choice made after the restore",
                turn);
    shut(view, host);
    require(children().empty(), "a program was left");
    convolver::forget_recent_files();
}

// The host closes its window without removing the view. The choice is
// already in the socket and the host services it before the X11 handler.
// Even a quick hide and show must retire the old dialog's request.
// `beside`: the choice is of a filter to compare with (EDGE-4).
void hidden_choice(bool reopen, bool beside = false) {
    Files files;
    PlugIn plug;
    const fs::path first = files.folder / "first.wav";
    fs::copy_file(files.good, first);
    if (beside)
        require(plug.c.load_file(first.string()), "the filter that plays");
    const std::string load = beside ? "beside " : "load ";
    Host host;
    HostWindow window;
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nshown\nexpect summary\n" + load + files.good.string() +
                    "\nnote queued\nexpect summary\ngate again\n" + load + files.good.string() +
                    "\nnote fresh\n");
    IPlugView* view = open(plug, host);
    const auto before = saved(plug);
    require(view->attached(window.handle(), kPlatformTypeX11EmbedWindowID) == kResultOk,
            "attached");
    script.wait_for("noted queued", 1, [] {});
    if (reopen) {
        window.hide();
        window.show();
    } else {
        window.hide(false); // Just the area given to the view.
    }
    host.events.back().first->onFDIsSet(host.events.back().second);
    require(saved(plug) == before, "a choice for the closed window changed the saved project");
    require(logged(plug, files.good.string()), "the discarded choice was not logged");
    script.wait_for("summary ", 2, turn);
    if (!reopen)
        window.show(false);
    script.open("again");
    script.wait_for("noted fresh", 1, [] {});
    // Moving the area between host windows unmaps and remaps it too.
    // That move must leave the new choice valid.
    HostWindow docked;
    window.dock(docked);
    host.events.back().first->onFDIsSet(host.events.back().second);
    if (beside)
        require(plug.c.report()->comparison.sides[1].title == "room one.wav",
                "docking discarded a fresh choice to compare with");
    else
        require(filter_of(plug) == "room one.wav",
                "docking discarded a fresh choice after reopening");
    shut(view, host);
    convolver::forget_recent_files();
}

// The same for Bypass: a change made before the restore is not applied to
// the restored project, and one made after it is.
void late_bypass() {
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nshown\nexpect summary\ngate early\nbypass 1\nnote queued\n"
                    "expect summary\ngate after\nbypass 1\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("summary ", 1, turn);
    const Project project = project_of(plug);
    script.open("early");
    script.wait_for("noted queued", 1, [] {});
    restore(plug, project);
    host.events.back().first->onFDIsSet(host.events.back().second); // The socket.
    require(plug.c.getParamNormalized(bypass_id) == 0.0 && saved(plug) == project.processor,
            "a Bypass change made before the restore changed the restored project");
    require(logged(plug, "A Bypass change made in Convolver's window before the project was "
                         "restored was not applied."),
            plug.c.diagnostics());
    script.open("after");
    script.wait([&] { return plug.c.getParamNormalized(bypass_id) == 1.0; },
                "a Bypass change made after the restore", turn);
    shut(view, host);
}

// Two answers under one request number (a second dialog's answer, or a
// file dropped while the first load was on its way): the first is loaded,
// the second is discarded, since the window had not yet shown what the
// first led to.
void second_answer() {
    Files files;
    const fs::path second = files.folder / "second.wav";
    write_impulse_wav(second, 48000, 2, 32);
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nshown\nexpect summary\nload " + files.good.string() + "\nload " +
                    second.string() + "\nnote sent\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("noted sent", 1, [] {});
    script.wait([&] { return logged(plug, "was not loaded, because"); }, "the second answer", turn);
    require(filter_of(plug) == "room one.wav" && logged(plug, second.string()),
            "the second of two answers to one summary was loaded: " + filter_of(plug));
    shut(view, host);
    convolver::forget_recent_files();
}

// Everything at once, as a session goes: two instances in use, one's
// program crashes and its window is opened again on a desktop at another
// scale, the other's project is restored with a choice on its way, a
// frame refuses a third instance, and all is closed. Each instance ends
// with its own filter, and nothing is left.
void together() {
    Files files;
    const fs::path second = files.folder / "second.wav", third = files.folder / "third.wav";
    write_impulse_wav(second, 48000, 2, 32);
    write_impulse_wav(third, 48000, 2, 16);
    PlugIn one, two, three;
    Host host_one, host_two, host_three;
    const auto turn = [&] {
        host_one.turn();
        host_two.turn();
    };
    Scripted first("hello\nshown\nexpect summary\nload " + files.good.string() +
                   "\nexpect summary\ngate late\nload " + third.string() + "\nnote queued\n");
    IPlugView* a = open(one, host_one);
    require(a->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attach one");
    first.wait_for("summary Active|room one.wav|", 1, turn);
    const Project project = project_of(one);
    IPlugView* b = open(two, host_two);
    {
        // Two's program loads a filter, then crashes.
        Scripted crashes("hello\nshown\nexpect summary\nload " + second.string() +
                         "\nexpect summary\ndie\n");
        require(b->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attach two");
        crashes.wait([&] { return logged(two, "was ended by signal 15 (Terminated)"); },
                     "two's program to crash", turn);
        require(filter_of(two) == "second.wav", "two's crash lost its filter");
        stopped_says_so(host_two, 1); // One's program is still there.
    }
    // One's choice is on its way while its project is restored.
    first.open("late");
    first.wait_for("noted queued", 1, [] {});
    restore(one, project);
    // A third instance's frame refuses the view meanwhile.
    host_three.refuses_timer = true;
    IPlugView* c = open(three, host_three);
    require(c->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultFalse, "attach three");
    c->setFrame(nullptr);
    require(c->release() == 0, "release");
    // Two's window is opened again, at 200% now.
    require(b->removed() == kResultOk, "removed");
    Scripted again("hello\nshown 1120 520\nexpect summary\nbypass 1\n");
    require(b->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attach two again");
    again.wait([&] { return two.c.getParamNormalized(bypass_id) == 1.0; }, "two's window to work",
               turn);
    require(host_two.asked.size() == 1 && host_two.asked[0].getWidth() == 1120,
            "two's reopened window did not ask for its room");
    require(again.last_has("summary ", "|second.wav|"), "two's window does not show its filter");
    // Each instance has its own state still.
    first.wait([&] { return logged(one, "was not loaded, because"); }, "one's late choice", turn);
    require(filter_of(one) == "room one.wav" && saved(one) == project.processor,
            "one's restored project was changed");
    require(filter_of(two) == "second.wav" && filter_of(three) == "No filter loaded",
            "an instance lost its filter");
    require(one.c.getParamNormalized(bypass_id) == 0.0 &&
                three.c.getParamNormalized(bypass_id) == 0.0,
            "one window's Bypass reached another instance");
    still_offered(three, "a session with a crash and a refused frame");
    shut(a, host_one);
    shut(b, host_two);
    require(children().empty() && host_one.events.empty() && host_two.timers.empty(),
            "the session left a program or a handler");
    convolver::forget_recent_files();
}

// No X11 display is named: no view is offered, since a host may make a
// window of its own for a view before it attaches it (REAPER does, and
// crashed in it when rendering with no display). The log says why the
// first time a host asks, nothing is started, and the plug-in plays on.
void no_display() {
    ::unsetenv("DISPLAY");
    PlugIn plug;
    Scripted script("hello\nshown\n");
    require(!has_editor() && !names_chooser(plug),
            "a view or its chooser was offered with no display named, before any was asked for");
    require(plug.view() == nullptr, "a view was offered with no display named");
    require(script.count("start ") == 0 && children().empty(),
            "asking for a view with no display named started a program");
    given_up(plug, "no X11 display: DISPLAY is not set");
    // Said once, however often a host asks.
    const std::string log = plug.c.diagnostics(), said = "Convolver's window cannot be shown";
    require(log.find(said) == log.rfind(said), "the log says twice that no window can be shown");
}

// The display's name goes after the view was made (a host that changes
// its own environment): the view refuses its window, with the same words.
void display_gone() {
    PlugIn plug;
    Host host;
    Scripted script("hello\nshown\n");
    IPlugView* view = open(plug, host);
    ::unsetenv("DISPLAY");
    require(view->attached(reinterpret_cast<void*>(std::uintptr_t{0x2a00007}),
                           kPlatformTypeX11EmbedWindowID) == kResultFalse,
            "attached without a display");
    require(host.events.empty() && host.timers.empty() && script.count("start ") == 0,
            "a view without a display left a handler or started a program");
    view->setFrame(nullptr);
    require(view->release() == 0, "release");
    given_up(plug, "no X11 display: DISPLAY is not set");
}

// The window the host names is not there: this opening's fault.
void no_such_window() {
    PlugIn plug;
    Host host;
    Scripted script("hello\nshown\n");
    IPlugView* view = open(plug, host);
    HostWindow gone;
    void* const handle = gone.handle();
    gone.destroy();
    require(view->attached(handle, kPlatformTypeX11EmbedWindowID) == kResultFalse,
            "attached to a window that is not there");
    require(logged(plug, "Convolver's window could not be shown this time: the host's window is "
                         "not there. Close and reopen"),
            plug.c.diagnostics());
    require(host.events.empty() && host.timers.empty() && script.count("start ") == 0,
            "a view without a window left a handler or started a program");
    still_offered(plug, "a window that was not there");
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk,
            "the view does not open in a window that is there");
    shut(view, host);
}

// A host that attaches the view and then shows its window for the first
// time (the usual order) has not reopened anything: a program that ended
// meanwhile is not started a second time by that. Hiding and showing the
// window afterwards is the user's retry, as anywhere.
void first_showing() {
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    HostWindow late(false);
    Scripted script("hello\nshown\nexpect summary\nexit 7\n");
    IPlugView* view = open(plug, host);
    require(view->attached(late.handle(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait([&] { return script.count("exit 7") == 1 && children().empty(); }, "the ending",
                turn);
    late.show();
    auto until = Clock::now() + std::chrono::milliseconds(400);
    while (Clock::now() < until)
        host.turn();
    require(script.count("start ") == 1,
            "the host's first showing of its window started an ended program again");
    stopped_says_so(host, 0, late);
    // Only the area hidden and shown, then the outer window: one start each.
    for (const bool outer : {false, true}) {
        late.hide(outer);
        late.show(outer);
        const std::size_t starts = outer ? 3 : 2;
        script.wait([&] { return script.count("exit 7") == starts && children().empty(); },
                    "ending number " + std::to_string(starts), turn);
        until = Clock::now() + std::chrono::milliseconds(200);
        while (Clock::now() < until)
            host.turn();
        require(script.count("start ") == starts, "one showing started more than one program");
    }
    // Hidden twice over, the window is shown when both are shown again.
    late.hide(true);
    late.hide(false);
    late.show(false);
    until = Clock::now() + std::chrono::milliseconds(300);
    while (Clock::now() < until)
        host.turn();
    require(script.count("start ") == 3, "a program was started in a window still hidden");
    late.show(true);
    script.wait([&] { return script.count("exit 7") == 4 && children().empty(); },
                "the ending after both were shown", turn);
    shut(view, host);
}

// A window manager takes the host's outer window into a frame of its own
// and shows both, at about the moment the holder learns that the window
// was put somewhere else and looks up what is above it now. The showing
// is seen every time: a window that stays above the host's stays watched
// while the others are looked up. (With the windows let go first and
// asked for again afterwards, about one showing in six was missed when
// the two fell within a tenth of a millisecond of each other, so this
// case fails most runs without that order, not every run.)
void window_manager_takes_window() {
    PlugIn plug;
    Host host;
    HostWindow window;
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nshown\nexpect summary\nexit 7\n");
    IPlugView* view = open(plug, host);
    require(view->attached(window.handle(), kPlatformTypeX11EmbedWindowID) == kResultOk,
            "attached");
    script.wait([&] { return script.count("exit 7") == 1 && children().empty(); }, "the ending",
                turn);
    Display* const manager = XOpenDisplay(nullptr);
    require(manager != nullptr, "the window manager's connection");
    const Window root = DefaultRootWindow(manager);
    const std::array<int, 6> waits{0, 20, 40, 60, 100, 200}; // Microseconds.
    window.hide();
    for (std::size_t round = 0; round < 60; ++round) {
        const Window frame = XCreateSimpleWindow(manager, root, 0, 0, 600, 320, 0, 0, 0);
        XSync(manager, False);
        std::atomic<bool> done{false};
        {
            const std::jthread takes([&] {
                XReparentWindow(manager, window.outer(), frame, 0, 0);
                XFlush(manager);
                std::this_thread::sleep_for(std::chrono::microseconds(waits[round % waits.size()]));
                XMapWindow(manager, window.outer());
                XMapWindow(manager, frame);
                XSync(manager, False);
                done = true;
            });
            // Without a pause: the holder is to hear of each step as it happens.
            while (!done)
                host.turn();
        }
        script.wait([&] { return script.count("exit 7") == round + 2 && children().empty(); },
                    "the window to come back as a window manager took the host's window (showing " +
                        std::to_string(round + 1) + ")",
                    turn);
        window.hide();
        XReparentWindow(manager, window.outer(), root, 0, 0);
        XDestroyWindow(manager, frame);
        XSync(manager, False);
    }
    require(script.count("start ") == 61, "a showing started more than one program");
    XCloseDisplay(manager);
    shut(view, host);
}

// What the X server said can already have been read when the run loop
// looks at the connection (an answer that was waited for brings it in),
// and the loop then says nothing: the opening's timer reads it. Here the
// loop never says anything of the X11 connection at all, and the window
// still comes back when the host shows its window again.
void timer_reads_display() {
    PlugIn plug;
    Host host;
    HostWindow& window = host_window();
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nshown\nexpect summary\ndie\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    require(host.events.size() == 2, "the X11 connection and the socket in the run loop");
    host.unheard = host.events.front().second;
    script.wait([&] { return logged(plug, "was ended by signal 15 (Terminated)"); }, "the log line",
                turn);
    stopped_says_so(host);
    script.rewrite("hello\nshown\nexpect summary\nnote back\n");
    window.hide();
    window.show();
    script.wait_for("noted back", 1, turn);
    says_nothing(host);
    window.resize(640, 300);
    const auto holders = window.inside();
    script.wait([&] { return window.size_of(holders.at(0)) == std::pair{640U, 300U}; },
                "the holder to take the host's size", turn);
    shut(view, host);
}

// The X server goes while a view is open (it crashed, or the desktop
// session ended under a host that outlives it): the opening leaves the
// connection alone and says so in the log once, the view still answers the
// host and is removed in the ordinary way, and nothing ends the host.
// `unheard`: the plug-in first finds out as it writes to the server (the
// note of a program that has just ended), not as it reads.
void display_goes(bool unheard) {
    Server own;
    Display* const x = XOpenDisplay(nullptr);
    require(x != nullptr, "the case's own X server");
    void* const root = reinterpret_cast<void*>(std::uintptr_t{DefaultRootWindow(x)});
    XCloseDisplay(x);
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nshown\nexpect summary\nnote up\ngate end\nexit 7\n");
    IPlugView* view = open(plug, host);
    require(view->attached(root, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("noted up", 1, turn);
    require(host.events.size() == 2, "the X11 connection and the socket in the run loop");
    const std::string lost = "Convolver's window lost its connection to the X11 display.";
    if (unheard)
        host.unheard = host.events.front().second;
    own.stop();
    if (unheard) {
        script.open("end");
        script.wait([&] { return logged(plug, "exited with status 7"); }, "the ending", turn);
        // Now the loop says so too.
        host.unheard = -1;
    }
    script.wait([&] { return logged(plug, lost); }, "the log to say the display went", turn);
    const auto until = Clock::now() + std::chrono::milliseconds(300);
    while (Clock::now() < until)
        host.turn();
    const std::string log = plug.c.diagnostics();
    require(log.find(lost) == log.rfind(lost), "the lost display was logged more than once");
    require(host.events.size() == (unheard ? 0U : 1U) && host.timers.size() == 1,
            "the lost connection stayed in the run loop");
    ViewRect wanted(0, 0, 600, 240), size;
    require(view->onSize(&wanted) == kResultOk && view->getSize(&size) == kResultOk &&
                size.getWidth() == 600,
            "onSize without a display");
    if (!unheard) {
        // The window program has no window any more, and ends as it will.
        require(children().size() == 1, "the program before it ends");
        script.open("end");
        script.wait([&] { return logged(plug, "exited with status 7"); }, "the ending", turn);
    }
    require(view->removed() == kResultOk && host.events.empty() && host.timers.empty() &&
                children().empty(),
            "removing a view whose display had gone");
    // No display to open now: this opening's fault, said in the log. Under
    // a name that no X server has, as the number of the one that went is
    // free for the next server that anything on this machine starts.
    ::setenv("DISPLAY", ":convolver-no-such-display", 1);
    require(view->attached(root, kPlatformTypeX11EmbedWindowID) == kResultFalse,
            "attached with no X server");
    require(logged(plug, "Convolver's window could not be shown this time: cannot open the X11 "
                         "display"),
            plug.c.diagnostics());
    require(host.events.empty() && host.timers.empty(), "a view without a display left a handler");
    view->setFrame(nullptr);
    require(view->release() == 0, "release");
}

// The cases below need the X server to themselves, as they count its free
// places for clients: main() runs them one at a time, after the others.

// More openings than the X server has places for clients (64 here), ending
// in each of the ways an opening ends: every one opens, and every place
// has come back.
void slots() {
    PlugIn plug, other;
    Host host;
    const auto turn = [&] { host.turn(); };
    const std::size_t free_before = free_clients();
    require(free_before > 8 && free_before < 80,
            "this case needs an X server limited to 64 clients, and this one has " +
                std::to_string(free_before) + " places free");
    for (int opening = 0; opening < 80; ++opening) {
        const std::string which = "opening " + std::to_string(opening + 1) + " of 80";
        HostWindow window;
        const int kind = opening % 5;
        Scripted script(kind == 1 ? "hello\nshown\nexpect summary\ndie\n"
                                  : "hello\nshown\nexpect summary\nnote ready\n");
        IPlugView* view = open(plug, host);
        require(view->attached(window.handle(), kPlatformTypeX11EmbedWindowID) == kResultOk,
                which + ": " + plug.c.diagnostics());
        switch (kind) {
        case 0: // Closed in the ordinary way.
            script.wait_for("noted ready", 1, turn);
            shut(view, host);
            break;
        case 1: // The program crashes; the host shows its window again; closed.
            script.wait([&] { return children().empty() && host.events.size() == 1; },
                        which + ": the crash", turn);
            stopped_says_so(host, 0, window);
            script.rewrite("hello\nshown\nexpect summary\nnote ready\n");
            window.hide();
            window.show();
            script.wait_for("noted ready", 1, turn);
            shut(view, host);
            break;
        case 2: // The host destroys its window first.
            script.wait_for("noted ready", 1, turn);
            window.destroy();
            for (int i = 0; i < 5; ++i)
                host.turn();
            shut(view, host);
            break;
        case 3: // The host lets go of the view without removing it.
            script.wait_for("noted ready", 1, turn);
            view->setFrame(nullptr);
            require(view->release() == 0, which + ": release without removed");
            require(host.events.empty() && host.timers.empty(), which + ": the run loop");
            break;
        default: { // Another instance's window open beside it.
            script.wait_for("noted ready", 1, turn);
            IPlugView* second = open(other, host);
            require(second->attached(window.handle(), kPlatformTypeX11EmbedWindowID) == kResultOk,
                    which + ", the second instance: " + other.c.diagnostics());
            script.wait_for("noted ready", 2, turn);
            require(window.inside().size() == 2 && children().size() == 2, which + ": two windows");
            shut(second, host, 1);
            shut(view, host);
            break;
        }
        }
        require(children().empty(), which + " left a program");
    }
    places_back(free_before, "after 80 openings");
    still_offered(plug, "80 openings");
}

// The X server takes no more clients: this opening fails with the reason,
// nothing is held against the next, which opens once a place is free.
void full_server() {
    PlugIn plug;
    Host host;
    HostWindow& window = host_window();
    Scripted script("hello\nshown\nexpect summary\n");
    IPlugView* view = open(plug, host);
    const std::size_t free_before = free_clients();
    {
        const int kept = ::dup(2), quiet = ::open("/dev/null", O_WRONLY);
        ::dup2(quiet, 2); // Xlib's words about the refusal that ends the filling.
        std::vector<Display*> filling;
        while (Display* one = XOpenDisplay(nullptr))
            filling.push_back(one);
        ::dup2(kept, 2);
        ::close(kept);
        ::close(quiet);
        const tresult result = view->attached(window.handle(), kPlatformTypeX11EmbedWindowID);
        for (Display* one : filling)
            XCloseDisplay(one);
        require(result == kResultFalse, "attached to an X server with no place free");
    }
    require(logged(plug, "Convolver's window could not be shown this time: cannot open the X11 "
                         "display \""),
            plug.c.diagnostics());
    require(host.events.empty() && host.timers.empty() && script.count("start ") == 0,
            "a refused opening left a handler or started a program");
    still_offered(plug, "an X server with no place free");
    places_back(free_before, "after a refused opening");
    require(view->attached(window.handle(), kPlatformTypeX11EmbedWindowID) == kResultOk,
            "the view does not open once the X server has a place");
    script.wait_for("summary ", 1, [&] { host.turn(); });
    shut(view, host);
}

// One place free on the X server: the plug-in's own window (the holder)
// takes it, and the window program finds none for itself. That is this
// opening's fault, and the program says so: the window is still offered,
// and the same view opens once places are free. (jrp's review of 24
// December 2026: the Qt 6 program reported it as "no window in this host",
// which took the window from every instance until the host was restarted.
// The scripted program says here what the Qt 6 one now says;
// tests/window/faces_test.py checks that the Qt 6 one says it.)
void last_place() {
    PlugIn plug;
    Host host;
    HostWindow window;
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nmissed cannot open the X11 display\nexit 1\n");
    IPlugView* view = open(plug, host);
    const std::size_t free_before = free_clients();
    std::vector<Display*> filling;
    {
        const int kept = ::dup(2), quiet = ::open("/dev/null", O_WRONLY);
        ::dup2(quiet, 2); // Xlib's words about the refusal that ends the filling.
        while (Display* one = XOpenDisplay(nullptr))
            filling.push_back(one);
        ::dup2(kept, 2);
        ::close(kept);
        ::close(quiet);
    }
    require(!filling.empty(), "the X server had no place to fill");
    XCloseDisplay(filling.back());
    filling.pop_back();
    const tresult result = view->attached(window.handle(), kPlatformTypeX11EmbedWindowID);
    if (result == kResultOk)
        script.wait([&] { return logged(plug, "exited with status 1"); }, "the log line", turn);
    for (Display* one : filling)
        XCloseDisplay(one);
    require(result == kResultOk,
            "attached with one place free on the X server: " + plug.c.diagnostics());
    require(logged(plug, "Convolver's window could not be shown this time: the window program ") &&
                logged(plug, "exited with status 1 (cannot open the X11 display). Close and "
                             "reopen the plug-in's window to try again"),
            plug.c.diagnostics());
    still_offered(plug, "an X server with one place free");
    // The user closes the plug-in's window and opens it again, in a host
    // that hides and shows its window: the same view, now with a program.
    script.rewrite("hello\nshown\nexpect summary\nnote ready\n");
    window.hide();
    window.show();
    script.wait_for("noted ready", 1, turn);
    shut(view, host);
    require(children().empty(), "a program was left");
    places_back(free_before, "after an opening with one place free");
}

// For main(), which kills this process as a host is killed: two instances'
// windows open, then the programs' process numbers in the file the
// environment names, then nothing.
void holds_open() {
    static PlugIn one, two; // Never taken down: the process is killed.
    static Host host;
    static Scripted script("hello\nshown\nexpect summary\nnote ready\nleave\n");
    IPlugView* a = open(one, host);
    IPlugView* b = open(two, host);
    require(a->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk &&
                b->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk,
            "attached");
    script.wait_for("noted ready", 2, [&] { host.turn(); });
    const char* ready = std::getenv("CONVOLVER_TEST_READY");
    require(ready != nullptr, "this case is run by the whole test only");
    {
        std::ofstream out(std::string(ready) + ".part");
        for (const auto& child : children())
            out << child << '\n';
    }
    fs::rename(std::string(ready) + ".part", ready);
    for (;;)
        ::pause();
}

// VST3-13, the plan's "The small window's settings". What the host
// recorded for one setting, a letter each: b for the edit's beginning, p
// for a value and e for its end.
std::string edits_of(PlugIn& plug, ParamID id) {
    std::string kinds;
    for (const auto& e : plug.handler.edits)
        if (e.id == id)
            kinds += e.kind;
    return kinds;
}
double plain(PlugIn& plug, ParamID id) {
    Parameter* p = plug.c.getParameterObject(id);
    require(p != nullptr, "the parameter");
    return p->toPlain(plug.c.getParamNormalized(id));
}
// A slider as the scripted program records it: " gain=-6@437500 ".
std::string slider_says(const char* name, double value, double low, double high, double position) {
    return std::string(" ") + name + "=" + convolver::setting_text(value, low, high) + "@" +
           std::to_string(std::lround(position * convolver::window::whole)) + " ";
}

// The window is sent each setting as it shows it, and what the user does
// to one reaches the host as the other windows' changes do: a drag is one
// begin, its values and one end; a menu's choice, a typed value and a
// reset are each a whole edit; text that is not a number changes nothing
// and is counted for the window's bell.
void settings() {
    using convolver::view::gain_at_position;
    using convolver::view::gain_position;
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    // Each edit is answered with a summary, which the program reads before
    // it goes on (it reads only when a command says so).
    const std::string answer = "expect summary\n";
    Scripted script("hello\nshown\nexpect summary\n"
                    "edit gain begin\nedit gain move 250000\nedit gain move 500000\n"
                    "edit gain end\n" +
                    answer + answer + answer + answer +
                    "note dragged\n"
                    "gate menus\nedit latency choose 1\nedit mix typed 25\n" +
                    answer + answer +
                    "note set\n"
                    "gate words\nedit mix typed loud\n" +
                    answer +
                    "note refused\n"
                    "gate back\nedit gain reset\nedit mix move 1000000\n" +
                    answer + answer + "note back\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("settings ", 1, turn);
    const double low = plug.c.getParameterObject(gain_id)->toPlain(0);
    const double high = plug.c.getParameterObject(gain_id)->toPlain(1);
    {
        const std::string first = script.lines()[3];
        require(first.starts_with("settings ") &&
                    first.find(slider_says("gain", 0, low, high, gain_position(0))) !=
                        std::string::npos &&
                    first.find(" mode=Manual ") != std::string::npos &&
                    first.find(slider_says("mix", 100, 0, 100, 1)) != std::string::npos &&
                    first.find(" refused=0 said=0 ") != std::string::npos,
                "the settings the program was sent first: " + first);
    }
    script.wait_for("noted dragged", 1, turn);
    script.wait([&] { return edits_of(plug, gain_id) == "bppe"; },
                "a drag as one begin, two values and one end, not " + edits_of(plug, gain_id),
                turn);
    const double halfway = gain_at_position(0.5);
    require(std::abs(plain(plug, gain_id) - halfway) < 1e-6,
            "Gain is " + std::to_string(plain(plug, gain_id)) + " dB after a drag to the middle");
    script.wait(
        [&] { return script.last_has("settings ", slider_says("gain", halfway, low, high, 0.5)); },
        "the window told Gain's new value", turn);

    script.open("menus");
    script.wait_for("noted set", 1, turn);
    script.wait([&] { return script.last_has("settings ", " mix=25@250000 "); },
                "the typed Mix shown", turn);
    require(edits_of(plug, latency_id) == "bpe" && plain(plug, latency_id) == 1.0,
            "a Latency chosen in the menu was not one edit to the second entry");
    require(edits_of(plug, mix_id) == "bpe" && plain(plug, mix_id) == 25.0,
            "a typed Mix was not one edit to 25");
    require(!script.last_has("settings ", " latency=none "), "the Latency menu has no entries");

    script.open("words");
    script.wait_for("noted refused", 1, turn);
    script.wait([&] { return script.last_has("settings ", " refused=1 "); },
                "text that is not a number counted as refused", turn);
    require(edits_of(plug, mix_id) == "bpe" && plain(plug, mix_id) == 25.0,
            "text that is not a number changed Mix");

    script.open("back");
    script.wait_for("noted back", 1, turn);
    script.wait([&] { return script.last_has("settings ", " mix=100@1000000 "); },
                "Mix moved without a hold", turn);
    require(edits_of(plug, gain_id) == "bppebpe" && plain(plug, gain_id) == 0.0,
            "a reset was not one edit back to 0 dB: " + edits_of(plug, gain_id));
    require(edits_of(plug, mix_id) == "bpebpe" && plain(plug, mix_id) == 100.0,
            "a move with no hold was not an edit of its own");
    shut(view, host);
}

// An edit the program opened never outlives it: the host gets its end
// when the program crashes, when the view is removed and when the host
// hides its window, each with the slider still held.
void edit_ends(int how) {
    PlugIn plug;
    Host host;
    HostWindow window;
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nshown\nexpect summary\nedit gain begin\nedit gain move 300000\n"
                    "note held\ngate go\ndie\n");
    IPlugView* view = open(plug, host);
    require(view->attached(window.handle(), kPlatformTypeX11EmbedWindowID) == kResultOk,
            "attached");
    script.wait_for("noted held", 1, [] {});
    script.wait([&] { return edits_of(plug, gain_id) == "bp"; }, "the held slider's edit", turn);
    if (how == 0) {
        script.open("go"); // The program ends by a signal.
        script.wait([&] { return edits_of(plug, gain_id) == "bpe"; },
                    "the edit's end when the program crashed", turn);
        shut(view, host);
    } else if (how == 1) {
        shut(view, host);
        require(edits_of(plug, gain_id) == "bpe", "the edit's end when the view was removed");
    } else {
        window.hide();
        script.wait([&] { return edits_of(plug, gain_id) == "bpe"; },
                    "the edit's end when the host hid its window", turn);
        shut(view, host);
    }
    require(children().empty(), "a program was left");
}

// A host that removes the view as it is told an edit has ended, which
// the view tells it when the program crashes with a slider held and
// when the project is restored with one held: the view does nothing
// more with the opening that is gone.
void edit_end_removes_view(int how) {
    PlugIn plug;
    Host host;
    HostWindow window;
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nshown\nexpect summary\nedit gain begin\nedit gain move 300000\n"
                    "note held\ngate go\ndie\n");
    IPlugView* view = open(plug, host);
    require(view->attached(window.handle(), kPlatformTypeX11EmbedWindowID) == kResultOk,
            "attached");
    script.wait_for("noted held", 1, [] {});
    script.wait([&] { return edits_of(plug, gain_id) == "bp"; }, "the held slider's edit", turn);
    bool removed = false;
    plug.handler.on_end = [&] {
        if (!removed) {
            removed = true;
            require(view->removed() == kResultOk, "removed, as the edit ended");
        }
    };
    if (how == 0)
        script.open("go"); // The program ends by a signal.
    else
        restore(plug, project_of(plug));
    script.wait([&] { return removed && edits_of(plug, gain_id) == "bpe"; },
                how == 0 ? "the edit's end when the program crashed"
                         : "the edit's end when the project was restored",
                turn);
    for (int more = 0; more < 20; ++more)
        turn();
    plug.handler.on_end = nullptr;
    require(host.events.empty() && host.timers.empty(), "the view stayed in the host's run loop");
    view->setFrame(nullptr);
    require(view->release() == 0, "the view was not released");
    script.wait([&] { return children().empty(); }, "the program to be collected", [] {});
}

// The same host as a chosen preset loads: the view tells it of each
// setting the preset changes, and is removed as it is told of Gain's.
// (What the view then keeps of the load goes into storage of its own,
// which no sanitizer watches: this case shows that nothing is sent,
// left in the run loop or left running afterwards.)
void load_removes_view() {
    PlugIn plug;
    Host host;
    HostWindow window;
    Files files;
    const auto turn = [&] { host.turn(); };
    const fs::path preset = files.folder / "quieter.vstpreset";
    {
        convolver::HostState state;
        state.configuration = convolver::Configuration{48000, 1, 1, 0, {}, {}, {}};
        state.configuration->paths.push_back({{.5f}, {{0, 1}}, {{0, 1}}});
        state.settings = convolver::HostSettings{};
        state.settings->gain_db = -6.0;
        const auto bytes = convolver::presets::vst3_preset(state);
        std::ofstream out(preset, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
    }
    Scripted script("hello\nshown\nexpect summary\ngate go\nload " + preset.string() + "\n");
    IPlugView* view = open(plug, host);
    require(view->attached(window.handle(), kPlatformTypeX11EmbedWindowID) == kResultOk,
            "attached");
    bool removed = false;
    plug.handler.on_end = [&] {
        if (!removed) {
            removed = true;
            require(view->removed() == kResultOk, "removed, as a loaded preset's edit ended");
        }
    };
    script.open("go");
    script.wait([&] { return removed; }, "the end of the edit a chosen preset makes", turn);
    for (int more = 0; more < 20; ++more)
        turn();
    plug.handler.on_end = nullptr;
    // The normalized round trip can miss -6 dB by one double ULP on Arm.
    require(edits_of(plug, gain_id) == "bpe" && std::abs(plain(plug, gain_id) + 6.0) < 1e-12,
            "the preset's Gain reached the host as one edit");
    require(host.events.empty() && host.timers.empty(), "the view stayed in the host's run loop");
    view->setFrame(nullptr);
    require(view->release() == 0, "the view was not released");
    script.wait([&] { return children().empty(); }, "the program to be collected", [] {});
}

// A project restored while a slider is held: the edit ends, and what the
// program then sends under the old request number (the rest of the drag,
// a menu's choice) changes nothing of the restored project.
void edit_before_restore() {
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nshown\nexpect summary\nedit gain begin\nnote begun\ngate late\n"
                    "edit gain move 900000\nedit gain end\nedit latency choose 1\nnote late\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("noted begun", 1, [] {});
    script.wait([&] { return edits_of(plug, gain_id) == "b"; }, "the held slider's edit", turn);
    const Project project = project_of(plug);
    restore(plug, project);
    script.wait([&] { return edits_of(plug, gain_id) == "be"; },
                "the edit's end when the project was restored", turn);
    script.open("late");
    script.wait_for("noted late", 1, [] {});
    script.wait(
        [&] {
            return logged(plug, "A change to Latency made in Convolver's window before the "
                                "project was restored was not applied.");
        },
        "the late choice refused", turn);
    require(edits_of(plug, gain_id) == "be" && edits_of(plug, latency_id).empty() &&
                plain(plug, gain_id) == 0.0 && plain(plug, latency_id) == 0.0 &&
                saved(plug) == project.processor,
            "a change made before the restore changed the restored project");
    require(!logged(plug, "A change to Gain made"), "a drag's later places were each logged");
    shut(view, host);
}

// Gain while a Gain mode sets it: an edit of Gain that was open ends when
// the mode is chosen, the window is told that Gain takes no changes, and
// what it sends for Gain after that changes nothing.
void gain_held_by_mode() {
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nshown\nexpect summary\nedit gain begin\nedit gain move 300000\n"
                    "edit gain_mode choose 1\nexpect summary\nexpect summary\nexpect summary\n"
                    "note chosen\ngate after\nedit gain move 800000\n"
                    "edit gain end\nedit gain typed 3\nedit gain reset\nnote after\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("noted chosen", 1, turn);
    script.wait([&] { return edits_of(plug, gain_mode_id) == "bpe"; }, "the mode chosen", turn);
    script.wait(
        [&] {
            const std::string last = script.last("settings ");
            return last.find("! mode=") != std::string::npos &&
                   last.find(" mode=Manual ") == std::string::npos;
        },
        "the window told that Gain takes no changes", turn);
    require(edits_of(plug, gain_id) == "bpe",
            "Gain's open edit did not end with the mode: " + edits_of(plug, gain_id));
    const double before = plain(plug, gain_id);
    script.open("after");
    script.wait_for("noted after", 1, [] {});
    for (int i = 0; i < 20; ++i)
        host.turn();
    require(edits_of(plug, gain_id) == "bpe" && plain(plug, gain_id) == before,
            "Gain was changed while a Gain mode sets it");
    shut(view, host);
}

// PLUG-119 in this window. A chosen file far too loud for 0 dB plays in
// the automatic mode, and the note beside Gain mode says so. Manual chosen
// in the menu is refused where Manual cannot go as low as the gain that
// plays, and otherwise takes that gain over as Gain, with a note either
// way; chosen by the host, Manual is a choice like any other.
void manual_from_window() {
    PlugIn plug;
    Host host;
    Files files;
    const auto turn = [&] { host.turn(); };
    const auto preset = [&](const char* name, float tap) {
        convolver::HostState state;
        state.configuration = convolver::Configuration{48000, 1, 1, 0, {}, {}, {}};
        state.configuration->paths.push_back({{tap}, {{0, 1}}, {{0, 1}}});
        const auto bytes = convolver::presets::vst3_preset(state);
        const fs::path path = files.folder / name;
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
        return path.string();
    };
    // 120 dB too loud at 0 dB, and 12 dB too quiet.
    const std::string loud = preset("loud.vstpreset", 1.0e6F);
    const std::string quiet = preset("quiet.vstpreset", 0.25F);
    Scripted script("hello\nshown\nexpect summary\nload " + loud +
                    "\nuntil too loud\nnote turned down\ngate manual\n"
                    "edit gain_mode choose 0\nuntil Manual cannot go as low\nnote refused\n"
                    "gate twice\nedit gain_mode choose 0\nuntil refused=2\n"
                    "note refused twice\ngate quiet\nload " +
                    quiet +
                    "\nuntil gain=12\nnote quiet\ngate again\n"
                    "edit gain_mode choose 0\nuntil Taken from\nnote taken\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    const auto settings = [&] { return script.last("settings "); };

    script.wait_for("noted turned down", 1, turn);
    require(plain(plug, gain_mode_id) == 1.0 && edits_of(plug, gain_mode_id) == "bpe" &&
                settings().find(" mode=Manual ") == std::string::npos,
            "a file far too loud did not change Gain mode: " + settings());
    require(settings().find("notes=Set to Auto: this filter would play about 120 dB too loud") !=
                std::string::npos,
            "the note beside Gain mode: " + settings());

    script.open("manual");
    script.wait_for("noted refused", 1, turn);
    require(plain(plug, gain_mode_id) == 1.0 && edits_of(plug, gain_mode_id) == "bpe" &&
                edits_of(plug, gain_id).empty() && plain(plug, gain_id) == 0.0,
            "Manual, which cannot go as low, was not refused: " + settings());
    require(settings().find(" mode=Manual ") == std::string::npos &&
                settings().find("notes=Still ") != std::string::npos &&
                settings().find(" refused=1 ") != std::string::npos,
            "the refusal's note: " + settings());
    // Refused again: the window is told again, since its menu shows the
    // user's choice until then.
    script.open("twice");
    script.wait_for("noted refused twice", 1, turn);
    require(plain(plug, gain_mode_id) == 1.0 && edits_of(plug, gain_id).empty() &&
                settings().find("notes=Still ") != std::string::npos,
            "Manual refused a second time: " + settings());

    script.open("quiet");
    script.wait_for("noted quiet", 1, turn);
    require(plain(plug, gain_mode_id) == 1.0 &&
                settings().find("Manual cannot go as low") == std::string::npos,
            "the refusal's note stayed with another filter: " + settings());

    script.open("again");
    script.wait_for("noted taken", 1, turn);
    script.wait([&] { return settings().find(" mode=Manual ") != std::string::npos; },
                "Manual in the window's menu", turn);
    const double taken = plain(plug, gain_id);
    require(plain(plug, gain_mode_id) == 0.0 && taken > 12.0 && taken < 12.1 &&
                edits_of(plug, gain_id) == "bpe" && edits_of(plug, gain_mode_id) == "bpebpe",
            "Manual did not take over the gain that played: Gain " + std::to_string(taken) +
                ", edits " + edits_of(plug, gain_id) + " and " + edits_of(plug, gain_mode_id));
    require(settings().find("settings gain=12") != std::string::npos &&
                settings().find("!") == std::string::npos,
            "the window after Manual took the gain over: " + settings());

    // The note goes when Gain changes.
    Parameter* gain = plug.c.getParameterObject(gain_id);
    require(gain && plug.c.setParamNormalized(gain_id, gain->toNormalized(3.0)) == kResultOk,
            "the host's change of Gain");
    script.wait([&] { return settings().find("Taken from") == std::string::npos; },
                "the note to go when Gain changed", turn);
    shut(view, host);
}

// PLUG-131: a host that keeps normalized values as float gives 0 dB back a
// rounding away (Ardour: 7.15e-07 dB, and the box read "0.000001"). The
// window is sent the Gain that plays, which counts that as 0 dB.
void gain_as_float() {
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nshown\nexpect summary\nuntil gain=-6@\nnote minus six\n"
                    "gate zero\nuntil gain=0@\nnote zero\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    Parameter* gain = plug.c.getParameterObject(gain_id);
    require(gain != nullptr, "the Gain parameter");
    const auto as_float = [&](double db) {
        return static_cast<ParamValue>(static_cast<float>(gain->toNormalized(db)));
    };
    require(as_float(0) != gain->toNormalized(0), "0 dB is the same as float and as double");
    require(plug.c.setParamNormalized(gain_id, as_float(-6)) == kResultOk, "the host's -6 dB");
    script.wait_for("noted minus six", 1, turn);
    script.open("zero");
    require(plug.c.setParamNormalized(gain_id, as_float(0)) == kResultOk, "the host's 0 dB");
    script.wait_for("noted zero", 1, turn);
    require(plain(plug, gain_id) == 0,
            "Gain as the window reads it: " + std::to_string(plain(plug, gain_id)));
    shut(view, host);
}

// The host itself chooses a Gain mode (its own control, automation) while
// the window's Gain slider is held: the edit ends, since Gain no longer
// takes changes, and the window is told so.
void gain_mode_from_host() {
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nshown\nexpect summary\nedit gain begin\nedit gain move 300000\n"
                    "expect summary\nexpect summary\nnote held\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("noted held", 1, turn);
    require(edits_of(plug, gain_id) == "bp", "the held slider's edit: " + edits_of(plug, gain_id));
    Parameter* mode = plug.c.getParameterObject(gain_mode_id);
    require(mode && plug.c.setParamNormalized(gain_mode_id, mode->toNormalized(1)) == kResultOk,
            "the host's change of Gain mode");
    script.wait([&] { return edits_of(plug, gain_id) == "bpe"; },
                "the edit's end when the host chose a Gain mode", turn);
    script.wait([&] { return script.last("settings ").find("! mode=") != std::string::npos; },
                "the window told that Gain takes no changes", turn);
    shut(view, host);
}

// EDGE-14, EDGE-26, EDGE-13: Match loudness, Width and Report filter's
// delay from this window. The box takes Gain with it, so that ticked the
// filter plays as loud as its input and cleared it plays on at the level
// heard, with a note; Width is a slider like Mix, and takes no changes
// where it does nothing to the filter; and why a filter's delay is not
// reported is said.
void reverb_settings() {
    PlugIn plug;
    Host host;
    Files files;
    const auto turn = [&] { host.turn(); };
    const auto preset = [&](const char* name, bool crossed, float tap = .25f) {
        convolver::HostState state;
        state.configuration = convolver::Configuration{48000, 2, 2, 0, {}, {}, {}};
        for (std::size_t i = 0; i < 2; ++i)
            state.configuration->paths.push_back({{tap}, {{i, 1}}, {{crossed ? 1 - i : i, 1}}});
        const auto bytes = convolver::presets::vst3_preset(state);
        const fs::path path = files.folder / name;
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
        return path.string();
    };
    const std::string pair = preset("pair.vstpreset", false),
                      crossed = preset("crossed.vstpreset", true);
    Scripted script("hello\nshown\nexpect summary\nload " + pair +
                    "\nuntil pair\nnote loaded\ngate match\n"
                    "edit match_loudness tick\nuntil adds 12.0 dB first\nnote matched\n"
                    "gate back\nedit gain typed -6\nuntil gain=-6@\n"
                    "edit match_loudness untick\nuntil keeps the level\nnote cleared\n"
                    "gate width\nedit width begin\nedit width move 750000\nedit width end\n"
                    "until width=150@750000 \nedit width reset\nuntil width=100@500000 \n"
                    "edit report_filter_delay tick\nuntil delay=1\nnote wide\n"
                    "gate crossed\nload " +
                    crossed +
                    "\nuntil Width is off\nedit width move 250000\nexpect summary\nnote off\n"
                    "gate limit\nedit gain reset\nuntil gain=0@\nload " +
                    preset("loud.vstpreset", false, 10.f) +
                    "\nuntil too loud\nedit match_loudness tick\nuntil takes off 20.0 dB first\n"
                    "edit gain typed -100\nuntil gain=-100@\nedit match_loudness untick\n"
                    "until Match loudness stays on\nnote kept\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("noted loaded", 1, turn);
    require(script.last("reverb ").find("width=100@500000 match=0 delay=0 notes=||") !=
                std::string::npos,
            "Width and the boxes as the window opened: " + script.last("reverb "));

    script.open("match");
    script.wait_for("noted matched", 1, turn);
    require(plain(plug, match_loudness_id) == 1.0 && edits_of(plug, match_loudness_id) == "bpe" &&
                plain(plug, gain_id) == 0.0 && plain(plug, gain_mode_id) == 0.0,
            "Match loudness ticked: Gain " + std::to_string(plain(plug, gain_id)));
    script.open("back");
    script.wait_for("noted cleared", 1, turn);
    const double kept = plain(plug, gain_id);
    require(plain(plug, match_loudness_id) == 0.0 && std::abs(kept - 6.04) < 0.01 &&
                edits_of(plug, match_loudness_id) == "bpebpe",
            "Match loudness cleared did not keep the level heard: Gain " + std::to_string(kept) +
                ", edits " + edits_of(plug, match_loudness_id));

    script.open("width");
    script.wait_for("noted wide", 1, turn);
    require(edits_of(plug, width_id) == "bpebpe" && plain(plug, width_id) == 100.0 &&
                edits_of(plug, report_filter_delay_id) == "bpe" &&
                plain(plug, report_filter_delay_id) == 1.0,
            "Width dragged and put back, and the delay's box: " + edits_of(plug, width_id) +
                " and " + edits_of(plug, report_filter_delay_id));
    script.wait(
        [&] {
            return script.last("reverb ").find("|This filter has no delay of its own") !=
                   std::string::npos;
        },
        "why no delay is reported", turn);

    script.open("crossed");
    script.wait_for("noted off", 1, turn);
    require(script.last("reverb ").find("width=100@500000! ") != std::string::npos &&
                edits_of(plug, width_id) == "bpebpe",
            "Width took a change where it does nothing: " + script.last("reverb "));
    script.open("limit");
    script.wait_for("noted kept", 1, turn);
    require(plain(plug, match_loudness_id) == 1.0 && plain(plug, gain_id) == -100 &&
                edits_of(plug, match_loudness_id) == "bpebpebpe",
            "clearing the match at minimum Gain sent an edit to the host");
    shut(view, host);
}

// Mix stops taking changes while the window's Mix slider is held (a load
// fails with no filter kept, so there is no dry signal): the edit ends
// then, since the window program lets go of the slider when it is told
// and sends no end of its own, and the window is told so.
void mix_held_without_dry() {
    const Files files;
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nshown\nexpect summary\nedit mix begin\nedit mix move 300000\n"
                    "expect summary\nexpect summary\nnote held\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("noted held", 1, turn);
    require(edits_of(plug, mix_id) == "bp", "the held slider's edit: " + edits_of(plug, mix_id));
    require(script.last("settings ").find("! latency=") == std::string::npos,
            "Mix took no changes before the load: " + script.last("settings "));
    require(!plug.c.load_file(files.bad.string()), "the bad file was accepted");
    script.wait([&] { return edits_of(plug, mix_id) == "bpe"; },
                "the edit's end when Mix stopped taking changes", turn);
    script.wait([&] { return script.last("settings ").find("! latency=") != std::string::npos; },
                "the window told that Mix takes no changes", turn);
    shut(view, host);
}

// EDGE-20: the speakers' rows and the questions asked for them
// (window::Asking), with the real plug-in's settings.
const convolver::HostOutputs& outputs_of(PlugIn& plug) {
    static std::optional<convolver::HostReport> report;
    report = plug.c.report();
    require(report.has_value(), "no report");
    return report->speaker_settings;
}
bool muted(PlugIn& plug, std::size_t output) {
    const auto& settings = outputs_of(plug).settings;
    return settings && output < settings->size() && (*settings)[output].muted;
}
void set_speaker(PlugIn& plug, convolver::OutputEdit::Kind kind, std::size_t output, double value) {
    convolver::OutputEdit edit;
    edit.kind = kind;
    edit.output = output;
    edit.on = value != 0;
    edit.value = value;
    require(plug.c.edit_outputs(edit).empty(), "a speaker's setting");
}
void speakers() {
    using Kind = convolver::OutputEdit::Kind;
    const Files files;
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    const auto step = [](const char* commands, const char* name) {
        return std::string("gate ") + name + "\n" + commands + "note " + name + "\n";
    };
    Scripted script("hello\nshown\nexpect summary\n" +
                    step("press tick\nexpect summary\n", "tick") +
                    step("press untick\nexpect summary\n", "untick") +
                    step("press no\nexpect summary\n", "no") +
                    step("press untick\nexpect summary\npress yes\nexpect summary\n"
                         // The same answer again: its question has gone.
                         "press yes 3\nexpect summary\n",
                         "yes") +
                    step("expect summary\npress reset\nexpect summary\n", "reset") +
                    // One more output was muted since.
                    step("press yes 5\nexpect summary\n", "again") +
                    step("press yes\nexpect summary\n", "done") +
                    step("press reset\nexpect summary\n", "nothing"));
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    const auto after = [&](const char* name, const std::string& headline, const std::string& says) {
        script.open(name);
        script.wait_for(std::string("noted ") + name, 1, turn);
        require(script.last("summary ").find("|" + headline + "|") != std::string::npos &&
                    script.last("speakers ") == "speakers " + says,
                std::string("after \"") + name + "\": " + script.last("summary ") + "\n" +
                    script.last("speakers "));
    };
    const std::string none = "No speaker is adjusted. resets=0";
    const std::string silent =
        "You chose never to play unfiltered sound, so Convolver plays silence.";
    const int dirty = static_cast<int>(plug.handler.dirty);
    after("tick", silent, none + " ticked=1 yes= no= asks=0");
    require(outputs_of(plug).never_unfiltered == true &&
                static_cast<int>(plug.handler.dirty) > dirty,
            "the box did not reach the plug-in and the host's project");
    after("untick", "Allow unfiltered sound?", none + " ticked=1 yes=Allow no=Cancel asks=1");
    require(outputs_of(plug).never_unfiltered == true,
            "unfiltered sound allowed before the answer");
    after("no", silent, none + " ticked=1 yes= no= asks=2");
    require(outputs_of(plug).never_unfiltered == true, "Cancel allowed unfiltered sound");
    after("yes", "Audio passes unchanged.", none + " ticked=0 yes= no= asks=4");
    require(outputs_of(plug).never_unfiltered == false, "Allow did not reach the plug-in");

    set_speaker(plug, Kind::mute, 1, 1);
    after("reset", "Reset the alignment of every speaker?",
          "Out 2: muted resets=1 ticked=0 yes=Reset no=Cancel asks=5");
    set_speaker(plug, Kind::mute, 0, 1);
    const std::string both = "Out 1: muted; Out 2: muted resets=1 ticked=0 yes=Reset no=Cancel ";
    after("again", "Reset the alignment of every speaker?", both + "asks=6");
    require(muted(plug, 1), "a reset did what its question did not say");
    after("done", "Audio passes unchanged.", none + " ticked=0 yes= no= asks=7");
    require(!muted(plug, 0) && !muted(plug, 1), "Reset did not reset");
    after("nothing", "Audio passes unchanged.", none + " ticked=0 yes= no= asks=7");
    shut(view, host);
}

// What a load did to the speakers is said, with OK, until it is read. A
// question goes unanswered when a filter loads or the project is restored,
// and a press made before a restore changes nothing of the restored project.
void speakers_and_loads() {
    using Kind = convolver::OutputEdit::Kind;
    const Files files;
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    set_speaker(plug, Kind::mute, 1, 1);
    Scripted script("hello\nshown\nexpect summary\npress reset\nexpect summary\nnote asked\n"
                    "gate load\nload " +
                    files.good.string() +
                    "\nexpect summary\nnote loaded\ngate read\npress yes\nexpect summary\n"
                    "note read\ngate ask\npress reset\nexpect summary\nnote again\n"
                    "gate late\npress yes\npress tick\nnote late\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("noted asked", 1, turn);
    require(script.last("speakers ").ends_with(" yes=Reset no=Cancel asks=1"),
            script.last("speakers "));
    script.open("load");
    script.wait_for("noted loaded", 1, turn);
    const std::string notice = "The speaker settings stay as they were (Out 2: muted). This filter "
                               "feeds its outputs differently, so check them.";
    require(script.last("summary ").find("|Warning: " + notice + "|") != std::string::npos &&
                script.last("speakers ").ends_with(" yes=OK no= asks=3"),
            "after the load: " + script.last("summary ") + "\n" + script.last("speakers "));
    require(script.last("settings ").ends_with(" says=Loaded room one.wav. Warning: " + notice),
            script.last("settings "));
    script.open("read");
    script.wait_for("noted read", 1, turn);
    require(script.last("speakers ") == "speakers Out 2: muted resets=1 ticked=0 yes= no= asks=4" &&
                script.last("summary ").find("Warning") == std::string::npos &&
                plug.c.report()->outputs_note.empty(),
            "OK did not read the notice: " + script.last("speakers "));

    script.open("ask");
    script.wait_for("noted again", 1, turn);
    require(script.last("speakers ").ends_with(" yes=Reset no=Cancel asks=5"),
            script.last("speakers "));
    const Project project = project_of(plug);
    restore(plug, project);
    // Both presses go out under the number from before the restore, whose
    // summary the program has not read.
    script.open("late");
    script.wait_for("noted late", 1, [] {});
    script.wait([&] { return script.last("speakers ").ends_with(" yes= no= asks=6"); },
                "the question to go with the project it was asked for", turn);
    script.wait(
        [&] {
            return logged(plug, "A change to the speakers made in Convolver's window before the "
                                "project was restored was not applied.");
        },
        "the late press refused", turn);
    require(saved(plug) == project.processor && muted(plug, 1),
            "a press made before the restore changed the restored project");
    shut(view, host);
}

// A host that removes the view as it is told that the project changed.
void press_removes_view() {
    PlugIn plug;
    Host host;
    HostWindow window;
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nshown\nexpect summary\ngate go\npress tick\n");
    IPlugView* view = open(plug, host);
    require(view->attached(window.handle(), kPlatformTypeX11EmbedWindowID) == kResultOk,
            "attached");
    bool removed = false;
    plug.handler.on_dirty = [&] {
        removed = true;
        require(view->removed() == kResultOk, "removed, as the project changed");
    };
    script.open("go");
    script.wait([&] { return removed; }, "the host told that the project changed", turn);
    for (int more = 0; more < 20; ++more)
        turn();
    require(outputs_of(plug).never_unfiltered == true, "the box did not reach the plug-in");
    require(host.events.empty() && host.timers.empty(), "the view stayed in the host's run loop");
    view->setFrame(nullptr);
    require(view->release() == 0, "the view was not released");
    script.wait([&] { return children().empty(); }, "the program to be collected", [] {});
}

// EDGE-4: two filters compared from the window. The plug-in tells the
// program what the rows and the menu show, and does what is sent back: a
// switch, the boxes, a name, a removal and Put Back. What was chosen for
// filters that have gone is refused, in words and with the bell.
void compared() {
    const Files files;
    const fs::path quiet = files.folder / "quiet.wav", third = files.folder / "third.wav";
    write_impulse_wav(third, 48000, 2, 32);
    fs::copy_file(files.good, quiet);
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    const auto step = [](const std::string& commands, const char* name) {
        return std::string("gate ") + name + "\n" + commands + "\nnote " + name + "\n";
    };
    require(plug.c.load_file(files.good.string()), "the first filter");
    Scripted script("hello\nshown\nexpect summary\nnote alone\n" +
                    step("beside " + quiet.string() + "\ncompared Play B", "pair") +
                    step("act play 1\ncompared Playing B", "switched") +
                    step("act levels off\ncompared levels=0", "levels") +
                    // Rename asks in the window: the act goes with what was typed. The
                    // name it has changes nothing.
                    step("act item 3   Night \ncompared B · Night", "named") +
                    step("act item 3 Night\nexpect summary", "same") +
                    step("act play 0\ncompared Playing A\nkeep", "back") +
                    step("compared third.wav\nact-kept play 1\nexpect summary\nact-kept item 5\n"
                         "expect summary",
                         "stale") +
                    step("act item 6\ncompared none", "removed") +
                    step("act item 3\ncompared Playing", "put-back"));
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    const auto reach = [&](const char* name) {
        script.open(name);
        script.wait_for(std::string("noted ") + name, 1, turn);
    };
    const auto line = [&](const char* kind, const std::string& words, const std::string& at) {
        require(script.last(kind) == kind + words, at + ": " + script.last(kind));
    };
    script.wait_for("noted alone", 1, turn);
    line("compared ", "none", "one filter");
    line("menu ", "Choose File…|Compare With Another Filter…|Compare With No Filter", "alone");

    reach("pair");
    line("compared ",
         "✓ Playing A · room one.wav (matched 0.0 dB)|Play B · quiet.wav (matched 0.0 dB) "
         "levels=1 timing=-",
         "a pair");
    line("description ", "Click A or B to hear it.", "a second filter's note");
    require(script.last("settings ").ends_with(" says=Loaded quiet.wav. Click A or B to hear it."),
            "what is said of a second filter: " + script.last("settings "));
    line("menu ",
         "Replace This Filter…|Add Filter to Compare…|Compare With No Filter|Rename A…|"
         "Mark A as Uncorrected Reference|Remove A · room one.wav|Remove B · quiet.wav",
         "the menu of a pair");
    const int dirty = static_cast<int>(plug.handler.dirty);

    reach("switched");
    require(plug.c.report()->comparison.sides[1].plays, "Play did not reach the plug-in");
    require(static_cast<int>(plug.handler.dirty) > dirty, "a switch did not reach the project");
    require(script.last("settings ").ends_with(" says=Playing B · quiet.wav, matched 0.0 dB."),
            "what is said of a switch: " + script.last("settings "));
    require(script.last("description ").find("Click") == std::string::npos,
            "the note stayed: " + script.last("description "));
    reach("levels");
    require(!plug.c.report()->comparison.match_levels, "Match levels");
    reach("named");
    require(plug.c.report()->comparison.sides[1].title == "Night",
            "a name: " + plug.c.report()->comparison.sides[1].title);
    const auto request = plug.c.report()->filter_request;
    reach("same");
    require(plug.c.report()->filter_request == request, "the name it had loaded something");
    reach("back");

    // The host's side brings another filter: what the window kept is about
    // filters that have gone.
    require(plug.c.load_file(third.string()), "the third filter");
    const auto now = plug.c.report()->comparison;
    reach("stale");
    require(plug.c.report()->comparison == now, "an act on filters that had gone was taken");
    line("description ", "The filters Convolver compares have changed. Look at the window again.",
         "a refusal");
    require(script.last("settings ").find(" refused=2 ") != std::string::npos &&
                script.last("settings ").ends_with("Look at the window again."),
            "a refusal without the bell or its words: " + script.last("settings "));

    reach("removed");
    require(plug.c.report()->filter_name == "third.wav", plug.c.report()->filter_name);
    line("menu ", "Choose File…|Compare With Another Filter…|Compare With No Filter|Put Back Night",
         "after a removal");
    reach("put-back");
    require(plug.c.report()->comparison.active, "Put Back");
    shut(view, host);
}

// With a third filter the menu says which is beside the one that plays.
void compared_among() {
    const Files files;
    const fs::path quiet = files.folder / "quiet.wav", third = files.folder / "third.wav";
    fs::copy_file(files.good, quiet);
    fs::copy_file(files.good, third);
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    require(plug.c.load_file(files.good.string()), "the first filter");
    for (const auto& path : {quiet, third})
        require(plug.c.load_file(path.string(), convolver::FileLoad::beside), "one more");
    Scripted script("hello\nshown\nexpect summary\ncompared Play C\nnote three\ngate chosen\n"
                    "act item 3\ncompared Play B\nnote chosen\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("noted three", 1, turn);
    require(script.last("menu ") ==
                "menu Replace This Filter…|Add Filter to Compare…|Compare With No Filter|"
                "Compare With B · quiet.wav|Rename A…|Mark A as Uncorrected Reference|"
                "Remove A · room one.wav|Remove C · third.wav",
            "the menu of three: " + script.last("menu "));
    script.open("chosen");
    script.wait_for("noted chosen", 1, turn);
    const auto c = plug.c.report()->comparison;
    require(c.sides[0].plays && c.sides[1].letter == 1 && c.others.size() == 1 &&
                c.others[0].title == "third.wav",
            "B did not come beside A");
    shut(view, host);
}

// The menu of as many filters as can be held has every command, and so has that
// of one fewer, with the one removed to put back.
void compared_eight() {
    const Files files;
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    require(plug.c.load_file(files.good.string()), "the first filter");
    for (int i = 1; i < 8; ++i)
        require(plug.c.load_file(files.good.string(), convolver::FileLoad::beside), "one more");
    Scripted script("hello\nshown\nexpect summary\ncompared Play H\nnote eight\ngate chosen\n"
                    "act item 12\ncompared Play B\nnote removed\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("noted eight", 1, turn);
    const auto has = [](const std::string& menu, const char* item) {
        return menu.find(item) != std::string::npos;
    };
    const auto menu = script.last("menu ");
    require(std::ranges::count(menu, '|') == 12 && has(menu, "|Compare With G · ") &&
                has(menu, "|Remove A · ") && has(menu, "|Remove H · "),
            "the menu of eight: " + menu);
    script.open("chosen");
    script.wait_for("noted removed", 1, turn);
    const auto seven = script.last("menu ");
    require(std::ranges::count(seven, '|') == 12 && has(seven, "|Remove B · ") &&
                has(seven, "|Put Back "),
            "the menu of seven: " + seven);
    require(plug.c.report()->comparison.others.size() == 5, "H is still held");
    shut(view, host);
}

// A filter removed leaves the other as loud as it was compared, which sets
// Gain: the note beside Gain mode says so, and what it was.
void compared_ends() {
    const Files files;
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    const fs::path half = files.folder / "half.cfg";
    std::ofstream(half) << "48000 2 2 0\n0 0\n0 0\n"
                        << files.good.string() << "\n0\n0.5\n0.0\n"
                        << files.good.string() << "\n1\n1.5\n1.0\n";
    require(plug.c.load_file(files.good.string()), "the first filter");
    require(plug.c.load_file(half.string(), convolver::FileLoad::beside), "one to compare with");
    Scripted script("hello\nshown\nexpect summary\ncompared Play\nact item 6\ncompared none\n"
                    "until the level you compared at\nnote removed\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("noted removed", 1, turn);
    require(script.last("settings ")
                    .find("Gain is −6.0 dB, the level you compared at. It was "
                          "0.0 dB.") != std::string::npos,
            "the note of a comparison that ended: " + script.last("settings "));
    shut(view, host);
}

// Manual chosen while two filters are compared leaves both as loud as they
// were, whichever plays: Gain takes the gain that does that, and not that of
// the filter that plays (VST3-56).
void compared_manual() {
    const Files files;
    const auto scaled = [&](const char* name, const char* gain) {
        const fs::path path = files.folder / name;
        std::ofstream(path) << "48000 2 2 0\n0 0\n0 0\n"
                            << files.good.string() << "\n0\n"
                            << gain << "\n0.0\n"
                            << files.good.string() << "\n1\n1." << gain + 2 << "\n1.0\n";
        return path.string();
    };
    const std::string half = scaled("half.cfg", "0.5"), quarter = scaled("quarter.cfg", "0.25");
    // Auto plays them 12 and 18 dB up, and No filter as it is.
    for (const bool none : {false, true}) {
        const std::string what = none ? "with No filter" : "with a quieter filter";
        PlugIn plug;
        Host host;
        const auto turn = [&] { host.turn(); };
        require(plug.c.load_file(none ? half : quarter), what + ": the first filter");
        Scripted script("hello\nshown\nexpect summary\nedit gain_mode choose 1\nuntil gain=" +
                        std::string(none ? "12" : "18") + "\nnote automatic\ngate second\n" +
                        (none ? "act item 2" : "beside " + half) +
                        "\ncompared Play B\nact play 1\ncompared Playing B\n"
                        "edit gain_mode choose 0\nuntil Taken from\nnote taken\n");
        IPlugView* view = open(plug, host);
        require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
        script.wait_for("noted automatic", 1, turn);
        script.open("second");
        script.wait_for("noted taken", 1, turn);
        const double expected = none ? 12.04 : 18.06, taken = plain(plug, gain_id);
        require(plain(plug, gain_mode_id) == 0.0 && std::abs(taken - expected) < 0.02,
                what + ": Manual took " + std::to_string(taken) + " dB, not " +
                    std::to_string(expected) + ": " + script.last("settings "));
        shut(view, host);
    }
}

// Clear Matching where Gain cannot take the offset asks in the window first,
// and does nothing for an answer to a question that has gone. An act sent
// before the project was restored is not applied to it.
void compared_asks() {
    const Files files;
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    const fs::path quiet = files.folder / "quiet.cfg";
    std::ofstream(quiet) << "48000 2 2 0\n0 0\n0 0\n"
                         << files.good.string() << "\n0\n0.1\n0.0\n"
                         << files.good.string() << "\n1\n1.1\n1.0\n";
    require(plug.c.load_file(files.good.string()), "the first filter");
    require(plug.c.load_file(quiet.string(), convolver::FileLoad::beside), "one to compare with");
    // Gain at its lowest, as a host's own control sets it.
    require(plug.c.setParamNormalized(gain_id, 0) == kResultOk, "Gain, to the controller");
    ParameterChanges changes;
    int32 index = 0;
    changes.addParameterData(gain_id, index)->addPoint(0, 0, index);
    ProcessData data{};
    data.inputParameterChanges = &changes;
    require(plug.p.process(data) == kResultOk, "Gain, to the processor");
    Scripted script("hello\nshown\nexpect summary\ncompared Play\nact item 6\ncompared none\n"
                    "note alone\ngate ask\nact item 3\nexpect summary\nnote asked\n"
                    "gate no\npress no\nexpect summary\npress yes 1\nexpect summary\nnote no\n"
                    "gate yes\nact item 3\nexpect summary\npress yes\nexpect summary\nnote yes\n"
                    "gate late\nact item 2\nnote late\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("noted alone", 1, turn);
    require(plug.c.report()->comparison.clearing_is_louder &&
                script.last("menu ").ends_with("|Clear Matching|Put Back quiet.cfg"),
            "a filter alone below the lowest Gain: " + script.last("menu "));
    const auto at = [&](const char* name) {
        script.open(name);
        script.wait_for(std::string("noted ") + name, 1, turn);
    };
    at("ask");
    require(script.last("summary ").find("|Clear matching?|The filter will play ") !=
                    std::string::npos &&
                script.last("speakers ").ends_with(" yes=Clear Matching no=Cancel asks=1") &&
                plug.c.report()->comparison.own_offset_db,
            "the question: " + script.last("summary ") + script.last("speakers "));
    at("no");
    require(script.last("speakers ").ends_with(" yes= no= asks=2") &&
                plug.c.report()->comparison.own_offset_db,
            "Cancel, and a late answer: " + script.last("speakers "));
    // What is done is only what the question said: it is asked again once its
    // figure is another, and goes once its filter has.
    auto report = plug.c.report();
    convolver::ComparisonEdit clear;
    clear.kind = convolver::ComparisonEdit::Kind::clear_matching;
    clear.filters = report->comparison.filters;
    convolver::window::Asking asking;
    const auto shows = [&] {
        convolver::window::Summary summary;
        asking.show(&*report, summary);
        return summary;
    };
    using Press = convolver::window::Press;
    require(asking.asks_first(clear, &*report), "a question of its own");
    const auto first = shows();
    *report->comparison.own_offset_db -= 1;
    require(!asking.pressed({Press::What::yes, first.speakers.asks}, &*report).filters,
            "an answer to another figure was taken");
    const auto second = shows();
    require(second.speakers.no == "Cancel" && second.speakers.asks != first.speakers.asks &&
                second.plays != first.plays,
            "the new figure was not asked about: " + second.plays);
    ++report->comparison.filters;
    require(shows().speakers.no.empty(), "a question outlived its filter");
    --report->comparison.filters;
    require(shows().speakers.no.empty(), "a question that had gone came back");
    at("yes");
    require(!plug.c.report()->comparison.own_offset_db, "Clear Matching did not clear it");

    const Project project = project_of(plug);
    restore(plug, project);
    script.open("late");
    script.wait_for("noted late", 1, [] {});
    script.wait(
        [&] {
            return logged(plug, "A change to the filters compared, made in Convolver's window "
                                "before the project was restored, was not applied.");
        },
        "the late act refused", turn);
    require(!plug.c.report()->comparison.active, "a late act changed the restored project");
    shut(view, host);
}

// What the window has a screen reader say (window::Said): the result of a
// load asked for in the window, each time; a problem that arrives while
// the window is open, once; and nothing for what the window opens with.
void says() {
    const Files files;
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    // The window opens on a problem: a file that the host's side refused.
    require(!plug.c.load_file(files.bad.string()), "the bad file was accepted");
    const std::string answer = "\nexpect summary\n";
    Scripted script("hello\nshown\nexpect summary\nnote open\ngate good\nload " +
                    files.good.string() + answer + "note good\ngate bad\nload " +
                    files.bad.string() + answer + "note bad\ngate again\nload " +
                    files.bad.string() + answer + "note again\ngate host" + answer +
                    "note without\ngate refusal\nexpect summary\nnote host\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent(), kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    // `words`, then each of `more` in its order, to the end of what is
    // said.
    const auto told = [&](const char* noted, const std::string& count, const std::string& words,
                          std::initializer_list<const char*> more = {}) {
        script.wait_for(std::string("noted ") + noted, 1, turn);
        const std::string last = script.last("settings ");
        std::size_t at = last.find(words);
        bool found =
            last.find(" said=" + count + " ") != std::string::npos && at != std::string::npos;
        if (found)
            at += words.size();
        for (const char* part : more) {
            const std::size_t next = found ? last.find(part, at) : std::string::npos;
            found = next != std::string::npos;
            if (found)
                at = next + std::string_view(part).size();
        }
        require(found && at == last.size(),
                std::string("what is said at \"") + noted + "\": " + last);
    };
    // A refusal is said as the window shows it: what was refused, what
    // still plays, why, the fix and the cause. (A reader that heard the
    // first alone had to go and look for the rest.)
    const std::string refusal =
        " says=Problem: Could not load “notes.wav”. Still playing “room one.wav”. ";
    const std::initializer_list<const char*> why = {
        "not a sound file: cannot read this file; included from notes.wav:1. Fix: Check the name ",
        ". Cause: There is no file at ", "not a sound file."};
    told("open", "0", " says=");
    script.open("good");
    told("good", "1", " says=Loaded room one.wav.");
    script.open("bad");
    told("bad", "2", refusal, why);
    // The same problem again is said again when the user asked again.
    script.open("again");
    told("again", "3", refusal, why);
    // A load that is not the window's: its problem is said once, as it is
    // new, and not again while it stays.
    // (The program reads each summary when its script says so; the
    // plug-in sends them as the host's loop turns.)
    require(plug.c.load_file(files.good.string()), "the host's load");
    // Longer than the window's timer (view::refresh_ms), by which it
    // follows what was not its own doing.
    const auto turns = [&] {
        const auto until =
            Clock::now() + std::chrono::milliseconds(convolver::view::refresh_ms + 200);
        while (Clock::now() < until) {
            turn();
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    };
    turns();
    require(!plug.c.load_file(files.bad.string()), "the host's refused load");
    script.open("host");
    script.wait_for("noted without", 1, turn);
    require(script.last("summary ").starts_with("summary Active|room one.wav||") &&
                script.last("settings ").find(" said=3 ") != std::string::npos,
            "a load that was not the window's was said: " + script.last("settings "));
    // The refusal may already be queued. Read it only after checking the
    // successful load above, or its settings can replace the ones we check.
    script.open("refusal");
    told("host", "4", refusal, why);
    require(!plug.c.load_file(files.bad.string()), "the host's refused load, again");
    turns();
    require(script.last("settings ").find(" said=4 ") != std::string::npos,
            "a problem that stayed was said again: " + script.last("settings "));
    shut(view, host);
    // EDGE-20: what a load did to the speakers is said once, also under
    // another message's headline.
    auto report = plug.c.report();
    require(report.has_value(), "no report");
    convolver::window::Said said;
    said.next(&*report, std::nullopt);
    report->outputs_note = "Out 2 is no longer muted.";
    for (int i = 0; i < 2; ++i)
        said.next(&*report, std::nullopt);
    require(said.count() == 1 && said.words() == "Warning: Out 2 is no longer muted.",
            "a notice under a problem: " + said.words());
    report->outputs_note = "Out 3 is no longer muted.";
    said.next(&*report, false);
    require(said.words().starts_with(
                "Problem: Could not load “notes.wav”. Still playing “room one.wav”. ") &&
                said.words().ends_with("not a sound file. Warning: Out 3 is no longer muted."),
            "a load's problem and what it did: " + said.words());
    // A text of several lines is said as sentences. A line that does not
    // fit the room that is left is left out, with all that follow it: no
    // text is cut off in its middle.
    report->cause = std::string(convolver::window::most_name, 'x');
    said.next(&*report, false);
    require(said.words().find(" Fix: ") != std::string::npos &&
                said.words().find(" Cause: ") == std::string::npos &&
                said.words().size() <= convolver::window::most_name,
            "a cause too long to say: " + said.words().substr(0, 600));
    // With nothing to close it, the text has all of `most_name`.
    report->cause = std::string(
        convolver::window::most_name - said.words().size() - std::string(" Cause: .").size(), 'x');
    said.next(&*report, false);
    require(said.words().size() == convolver::window::most_name &&
                said.words().find(" Cause: xxx") != std::string::npos,
            "a cause that fits to the byte: " + said.words().substr(0, 600));
    report->cause = "It is not sound\nor not a file";
    said.next(&*report, false);
    require(said.words().ends_with(" Cause: It is not sound. or not a file."),
            "a problem's lines as sentences: " + said.words());
    // What a load did to the speakers keeps its room at the end: a cause
    // is said when it fits before it, to the byte, and left out when it is
    // one byte longer.
    const auto ends_with_muted = [&](const std::string& cause, const std::string& out) {
        report->cause = cause;
        report->outputs_note = "Out " + out + " is no longer muted.";
        said.next(&*report, false);
        return said.words().ends_with(" Warning: " + report->outputs_note);
    };
    require(ends_with_muted({}, "4"), "a load's problem and what it did, with no cause");
    const std::size_t fits =
        convolver::window::most_name - said.words().size() - std::string(" Cause: .").size();
    require(ends_with_muted(std::string(fits, 'x'), "5") &&
                said.words().size() == convolver::window::most_name &&
                said.words().find(" Cause: xxx") != std::string::npos,
            "a cause that fits before what the load did: " + said.words().substr(0, 600));
    require(ends_with_muted(std::string(fits + 1, 'x'), "6") &&
                said.words().find(" Cause: ") == std::string::npos,
            "a cause one byte too long before what the load did: " + said.words().substr(0, 600));
    // A problem with a note of its own, to which the window adds what the
    // load did to the speakers: that is said once, in closing.
    report->refusal_advice.clear();
    report->problem = "the filter's speaker labels differ from the host's output bus";
    report->cause.clear();
    report->note = "The filter plays as loaded either way.";
    report->outputs_note = "Out 7 is no longer muted.";
    said.next(&*report, false);
    require(said.words().ends_with("The filter plays as loaded either way. Warning: Out 7 is no "
                                   "longer muted.") &&
                said.words().find("Out 7") == said.words().rfind("Out 7"),
            "a problem's own note and what a load did: " + said.words());
}

// Run one at a time, after the others.
const std::map<std::string, void (*)()> alone{
    {"slots", slots},
    {"full-server", full_server},
    {"last-place", last_place},
    {"holds-open", holds_open},
#ifdef CONVOLVER_TEST_KEYBOARD_HOLDER
    // The X server has one keyboard for all of its clients.
    {"keyboard-holder", keyboard_holders},
    {"keyboard-wait", keyboard_waits},
    {"keyboard-restore", keyboard_restore},
#endif
};

const std::map<std::string, void (*)()> cases{
    {"use", use},
    {"two", two},
    {"scaled", scaled},
    {"reopens-scaled", reopens_scaled},
    {"host-closes-first", host_closes_first},
    {"host-destroys-window", [] { host_destroys_window(false); }},
    {"host-destroys-window-and-crash", [] { host_destroys_window(true); }},
    {"ends-later", ends_later},
    {"comes-back", comes_back},
    {"first-showing", first_showing},
    {"window-manager-takes-window", window_manager_takes_window},
    {"timer-reads-display", timer_reads_display},
    {"display-goes", [] { display_goes(false); }},
    {"display-goes-unheard", [] { display_goes(true); }},
    {"ends-early", [] { ends_early(true); }},
    {"ends-silently", [] { ends_early(false); }},
    {"ends-before-hello", [] { ends_early(false, true); }},
    {"ends-early-before-hello", [] { ends_early(true, true); }},
    {"crashes-early", crashes_early},
    {"falls-to-next", [] { falls_to_next(false); }},
    {"falls-to-next-told", [] { falls_to_next(true); }},
    {"falls-none-can-run", none_can_run},
    {"falls-not-for-a-crash", [] { fault_does_not_fall(true); }},
    {"falls-not-for-a-missed-window", [] { fault_does_not_fall(false); }},
    {"falls-shown-can-run", shown_can_run},
    {"refuses-timer", [] { loop_refuses(0); }},
    {"refuses-display", [] { loop_refuses(1); }},
    {"refuses-socket", [] { loop_refuses(2); }},
    {"no-loop", [] { no_loop(false); }},
    {"no-loop-after-a-window", [] { no_loop(true); }},
    {"second-fails", second_fails},
    {"fails-while-another-starts", fails_while_another_starts},
    {"large-filter", large_filter},
    {"late-choice", [] { late_choice(false); }},
    {"late-choice-refreshed", [] { late_choice(true); }},
    {"hidden-choice", [] { hidden_choice(false); }},
    {"reopened-choice", [] { hidden_choice(true); }},
    {"hidden-choice-beside", [] { hidden_choice(false, true); }},
    {"reopened-choice-beside", [] { hidden_choice(true, true); }},
    {"late-bypass", late_bypass},
    {"settings", settings},
    {"says", says},
    {"speakers", speakers},
    {"speakers-and-loads", speakers_and_loads},
    {"press-removes-view", press_removes_view},
    {"compared", compared},
    {"compared-asks", compared_asks},
    {"compared-among", compared_among},
    {"compared-eight", compared_eight},
    {"compared-ends", compared_ends},
    {"compared-manual", compared_manual},
    {"edit-ends-with-program", [] { edit_ends(0); }},
    {"edit-ends-with-view", [] { edit_ends(1); }},
    {"edit-ends-when-hidden", [] { edit_ends(2); }},
    {"edit-end-removes-view-crash", [] { edit_end_removes_view(0); }},
    {"edit-end-removes-view-restore", [] { edit_end_removes_view(1); }},
    {"edit-end-removes-view-load", load_removes_view},
    {"edit-before-restore", edit_before_restore},
    {"gain-held-by-mode", gain_held_by_mode},
    {"manual-from-window", manual_from_window},
    {"gain-as-float", gain_as_float},
    {"gain-mode-from-host", gain_mode_from_host},
    {"mix-held-without-dry", mix_held_without_dry},
    {"reverb-settings", reverb_settings},
    {"bad-edit",
     [] {
         // An edit packet whose setting and action are neither's.
         broken("hello\nshown\nexpect summary\nraw 1600000001000000000000000909\n",
                "sent a change to a setting that cannot be read", true);
     }},
    {"bad-act",
     [] {
         // An act of three bytes, which no summary gave.
         broken("hello\nshown\nraw 1800000000000000000000000300000061626300000000\n",
                "sent a change to the filters compared that cannot be read and was stopped", true);
     }},
    {"bad-press",
     [] {
         broken("hello\nshown\nraw 170000000000000000000000090000000\n",
                "sent a press of a button that cannot be read and was stopped", true);
     }},
    {"bad-entry",
     [] {
         broken("hello\nshown\nexpect summary\nedit latency choose 99\n",
                "chose an entry that a setting's menu does not have", true);
     }},
    {"second-answer", second_answer},
    {"together", together},
    {"held", held},
    {"refused-wait", refused_wait},
    {"bursts", bursts},
    {"slow-reader", slow_reader},
    {"hangs", hangs},
    {"host-was-busy", host_was_busy},
    {"host-window-gone", host_window_gone},
    {"closes-in-callback", closes_in_callback},
    {"no-program", no_program},
    {"no-display", no_display},
    {"display-gone", display_gone},
    {"no-such-window", no_such_window},
    {"unsupported", unsupported},
    {"other-version",
     [] {
         broken("hello 99\n", "is from another version of Convolver and was stopped", false, true);
     }},
    {"no-hello", [] { broken("shown\n", "sent a message before its hello and was stopped"); }},
    {"unreadable",
     [] { broken("hello\nraw 6162\n", "sent a message that cannot be read and was stopped"); }},
    {"unreadable-later",
     [] {
         broken("hello\nshown\nexpect summary\nraw 6162\n",
                "sent a message that cannot be read and was stopped", true);
     }},
    {"plug-in-message",
     [] {
         broken("hello\nraw 02000000\n", "sent a message only the plug-in sends and was stopped");
     }},
    {"bad-size",
     [] {
         broken("hello\nshown 0 0\n", "sent a window size that cannot be read and was stopped");
     }},
    {"bad-bypass",
     [] {
         broken("hello\nraw 1200000007\n",
                "sent a Bypass value that cannot be read and was stopped");
     }},
    {"bad-choice",
     [] {
         broken("hello\nraw 110000000100000000000000\n",
                "sent a file choice that cannot be read and was stopped");
     }},
    {"closes-socket", [] { broken("hello\nclose\n", "closed its connection and was stopped"); }},
};
// `place`: where on the shared screen the case's windows go.
pid_t start_case(const char* program, const std::string& name, std::size_t place = 0) {
    ::setenv("CONVOLVER_TEST_PLACE", std::to_string(place).c_str(), 1);
    std::string path = program, argument = name;
    char* arguments[] = {path.data(), argument.data(), nullptr};
    pid_t pid = -1;
    return ::posix_spawn(&pid, program, nullptr, nullptr, arguments, environ) == 0 ? pid : -1;
}

bool passed(pid_t pid) {
    int status = -1;
    return pid > 0 && ::waitpid(pid, &status, 0) == pid && WIFEXITED(status) &&
           WEXITSTATUS(status) == 0;
}

// A host killed with two windows open: the X server ends its connections
// itself, so every place comes back, and the window programs end.
void host_killed(const char* program, std::size_t free_before) {
    const fs::path ready =
        fs::temp_directory_path() / ("convolver-view-ready-" + std::to_string(::getpid()));
    fs::remove(ready);
    ::setenv("CONVOLVER_TEST_READY", ready.c_str(), 1);
    const pid_t host = start_case(program, "holds-open");
    require(host > 0, "the host to kill could not be started");
    const auto limit = Clock::now() + std::chrono::seconds(30);
    while (!fs::exists(ready)) {
        int status = 0;
        require(::waitpid(host, &status, WNOHANG) == 0 && Clock::now() < limit,
                "the host to kill did not open its windows");
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    std::vector<std::string> programs;
    {
        std::ifstream in(ready);
        for (std::string line; std::getline(in, line);)
            programs.push_back(line);
    }
    fs::remove(ready);
    // The host's own connection and one for each window.
    const std::size_t held = free_clients();
    ::kill(host, SIGKILL);
    ::waitpid(host, nullptr, 0);
    require(programs.size() == 2 && held + 3 == free_before,
            "the host to kill had " + std::to_string(programs.size()) + " window programs and " +
                std::to_string(free_before - held) + " connections to the X server");
    places_back(free_before, "after a host was killed with two windows open");
    const auto until = Clock::now() + std::chrono::seconds(10);
    for (const auto& one : programs)
        while (fs::exists("/proc/" + one))
            require(Clock::now() < until, "a window program outlived its killed host");
}

// What the whole run is doing, for the notice of a run that did not end.
class Stage {
  public:
    void set(std::string now) {
        const std::lock_guard lock(mutex_);
        now_ = std::move(now);
    }
    std::string get() {
        const std::lock_guard lock(mutex_);
        return now_;
    }

  private:
    std::mutex mutex_;
    std::string now_ = "starting";
};

// The system calls a process can wait in for good, by name, and whether
// the first argument is a file. The numbers differ between processors,
// and some of these calls are not on all of them.
struct Call {
    const char* name;
    bool on_file;
};
Call call_numbered(long number) {
    switch (number) {
    case SYS_read:
        return {"read", true};
    case SYS_readv:
        return {"readv", true};
    case SYS_recvfrom:
        return {"recvfrom", true};
    case SYS_recvmsg:
        return {"recvmsg", true};
    case SYS_write:
        return {"write", true};
    case SYS_writev:
        return {"writev", true};
    case SYS_sendto:
        return {"sendto", true};
    case SYS_sendmsg:
        return {"sendmsg", true};
    case SYS_connect:
        return {"connect", true};
    case SYS_accept:
        return {"accept", true};
#ifdef SYS_poll
    case SYS_poll:
        return {"poll", false};
#endif
    case SYS_ppoll:
        return {"ppoll", false};
#ifdef SYS_select
    case SYS_select:
        return {"select", false};
#endif
    case SYS_pselect6:
        return {"pselect6", false};
#ifdef SYS_epoll_wait
    case SYS_epoll_wait:
        return {"epoll_wait", false};
#endif
    case SYS_epoll_pwait:
        return {"epoll_pwait", false};
    case SYS_wait4:
        return {"wait4", false};
    case SYS_waitid:
        return {"waitid", false};
    case SYS_futex:
        return {"futex", false};
    case SYS_nanosleep:
        return {"nanosleep", false};
    case SYS_clock_nanosleep:
        return {"clock_nanosleep", false};
#ifdef SYS_pause
    case SYS_pause:
        return {"pause", false};
#endif
    default:
        return {nullptr, false};
    }
}

// What one thread is waiting in, as the kernel tells this process of its
// own descendants: the system call, the file it is on, and the kernel's
// own name for the wait.
std::string waiting_in(const fs::path& process, const fs::path& thread) {
    std::string call, where;
    {
        std::ifstream in(thread / "syscall");
        std::getline(in, call);
    }
    {
        std::ifstream in(thread / "wchan");
        std::getline(in, where);
    }
    std::string said;
    if (call.empty()) {
        said = "what it waits in cannot be read";
    } else if (call == "running") {
        said = "running";
    } else {
        std::istringstream words(call);
        long number = -1;
        std::string first;
        words >> number >> first;
        const Call named = call_numbered(number);
        if (number < 0) {
            said = "stopped outside a system call";
        } else if (!named.name) {
            said = "in system call " + std::to_string(number);
        } else {
            said = std::string("in ") + named.name;
            if (named.on_file && !first.empty()) {
                const long file = std::strtol(first.c_str(), nullptr, 16);
                std::error_code unread;
                const fs::path target =
                    fs::read_symlink(process / "fd" / std::to_string(file), unread);
                said += " on file " + std::to_string(file) +
                        (unread ? std::string() : " (" + target.string() + ")");
            }
        }
    }
    if (!where.empty() && where != "0")
        said += ", which the kernel calls " + where;
    return said;
}

// This process and every process that descends from it, each with what
// its threads are waiting in.
struct Process {
    long pid = 0, parent = 0;
    char state = '?';
};
std::vector<Process> family() {
    std::vector<Process> all;
    for (const auto& entry : fs::directory_iterator("/proc")) {
        const std::string name = entry.path().filename();
        if (name.find_first_not_of("0123456789") != std::string::npos)
            continue;
        // "pid (name) state parent ...": the name may hold spaces and brackets.
        std::ifstream in(entry.path() / "stat");
        std::string line;
        std::getline(in, line);
        const std::size_t after = line.rfind(')');
        if (after == std::string::npos || after + 2 >= line.size())
            continue;
        Process one;
        one.pid = std::stol(name);
        one.state = line[after + 2];
        one.parent = std::strtol(line.c_str() + after + 3, nullptr, 10);
        all.push_back(one);
    }
    std::vector<Process> found;
    std::set<long> in{static_cast<long>(::getpid())};
    for (bool more = true; more;) {
        more = false;
        for (const auto& one : all)
            if ((one.pid == ::getpid() || in.contains(one.parent)) && in.insert(one.pid).second)
                more = true;
    }
    for (const auto& one : all)
        if (in.contains(one.pid))
            found.push_back(one);
    // This test first: process numbers start again from the bottom.
    std::stable_partition(found.begin(), found.end(),
                          [](const Process& one) { return one.pid == ::getpid(); });
    return found;
}

std::string state_named(char state) {
    switch (state) {
    case 'R':
        return "running";
    case 'S':
        return "asleep";
    case 'D':
        return "waiting in the kernel, deaf to signals";
    case 'T':
    case 't':
        return "stopped";
    default:
        return std::string("in state ") + state;
    }
}

void say_where_it_stopped(std::chrono::seconds limit, const std::string& doing) {
    std::ostringstream out;
    out << "vst3.editor did not finish within " << limit.count()
        << " seconds and ends itself here. It was " << doing << ".\n"
        << "Its processes, and what each thread was waiting in:\n";
    const auto all = family();
    for (const auto& one : all) {
        const fs::path process = fs::path("/proc") / std::to_string(one.pid);
        std::string command;
        {
            std::ifstream in(process / "cmdline");
            std::getline(in, command, '\n');
            std::replace(command.begin(), command.end(), '\0', ' ');
        }
        out << "  process " << one.pid;
        if (one.pid == ::getpid())
            out << " (this test)";
        else
            out << ", started by " << one.parent;
        if (one.state == 'Z') {
            out << ": has ended and was not yet collected\n";
            continue;
        }
        out << ", " << state_named(one.state) << ": " << command << '\n';
        std::error_code unread;
        for (const auto& thread : fs::directory_iterator(process / "task", unread)) {
            const std::string number = thread.path().filename();
            out << "    thread " << number << ": "
                << (number == std::to_string(::syscall(SYS_gettid))
                        ? "writing this notice"
                        : waiting_in(process, thread.path()))
                << '\n';
        }
    }
    std::cerr << out.str() << std::flush;
    // Nothing is left behind: the cases, their window programs and the X server.
    for (const auto& one : all)
        if (one.pid != ::getpid())
            ::kill(static_cast<pid_t>(one.pid), SIGKILL);
}

// The whole run's time limit: see the top of this file. The test
// runner's is 180 seconds (plugins/vst3/CMakeLists.txt).
class Watch {
  public:
    Watch(std::chrono::seconds limit, Stage& stage)
        : thread_([this, limit, &stage] {
              std::unique_lock lock(mutex_);
              if (ended_.wait_for(lock, limit, [this] { return done_; }))
                  return;
              say_where_it_stopped(limit, stage.get());
              std::_Exit(1);
          }) {}
    ~Watch() {
        {
            const std::lock_guard lock(mutex_);
            done_ = true;
        }
        ended_.notify_one();
        thread_.join();
    }
    Watch(const Watch&) = delete;
    Watch& operator=(const Watch&) = delete;

  private:
    std::mutex mutex_;
    std::condition_variable ended_;
    bool done_ = false;
    std::thread thread_;
};
} // namespace

int main(int argc, char** argv) {
    if (argc == 2) {
        const auto& group = cases.contains(argv[1]) ? cases : alone;
        const auto found = group.find(argv[1]);
        if (found == group.end()) {
            std::cerr << "no case named " << argv[1] << '\n';
            return 2;
        }
        // Its own log: diagnostics() shows the end of the log file, which
        // cases that share one push out of each other's view.
        std::string folder = std::filesystem::temp_directory_path() / "convolver-editor-XXXXXX";
        if (!::mkdtemp(folder.data())) {
            std::cerr << argv[1] << ": no scratch folder\n";
            return 1;
        }
        ::setenv("CONVOLVER_LOG", (folder + "/convolver.log").c_str(), 1);
        const struct Remove {
            std::string folder;
            ~Remove() {
                std::error_code ignored;
                std::filesystem::remove_all(folder, ignored);
            }
        } remove{folder};
        try {
            // Before the adapter first asks whether this build has a window
            // program: it looks once. One case is of a build without.
            const bool without = std::string(argv[1]) == "no-program";
            // The cases of one window program started in another's place
            // have two.
            const bool two = std::string(argv[1]).starts_with("falls-");
            ::setenv("CONVOLVER_WINDOW_FACE",
                     without ? "nosuchface"
                     : two   ? "scripted,second"
                             : "scripted",
                     1);
            require(has_editor() == !without,
                    "the build has no scripted window program beside this test");
            found->second();
        } catch (const std::exception& e) {
            std::cerr << argv[1] << ": " << e.what() << '\n';
            return 1;
        }
        return 0;
    }
    // The cases together: two of them wait out the view's time limits.
    // A few at a time: every wait in a case has a fixed limit, which forty
    // processes at once on a loaded machine can use up.
    constexpr std::size_t at_once = places_across * places_down;
    int failed = 0;
    const char* given = std::getenv("CONVOLVER_TEST_TIME_LIMIT");
    Stage stage;
    const Watch watch(std::chrono::seconds(given ? std::atol(given) : 170), stage);
    try {
        stage.set("starting its X server (Xvfb)");
        const Server server;
        stage.set("counting the X server's free places before the cases");
        const std::size_t free_before = free_clients();
        struct Running {
            std::string name;
            pid_t pid;
            std::size_t place;
        };
        std::deque<Running> running;
        std::size_t place = 0; // The next case's: the one just collected, once all are taken.
        const auto collect = [&] {
            const Running one = running.front();
            running.pop_front();
            place = one.place;
            stage.set("waiting for the case " + one.name + ", one of those run together");
            if (!passed(one.pid)) {
                std::cerr << "case " << one.name << " failed\n";
                ++failed;
            }
        };
        for (const auto& [name, run] : cases) {
            if (running.size() == at_once)
                collect();
            else
                place = running.size();
            running.push_back({name, start_case(argv[0], name, place), place});
        }
        while (!running.empty())
            collect();
        // Each case was a process of its own, and each has ended: what is
        // counted here is that none left a window program holding a place
        // (the cases crash programs, refuse them and destroy windows
        // first). A place kept inside a host that lives on is what
        // `slots` counts.
        stage.set("counting the X server's free places after the cases run together");
        places_back(free_before, "after the cases");
        for (const auto& [name, run] : alone) {
            if (name == "holds-open")
                continue;
            stage.set("waiting for the case " + name + ", run by itself");
            if (!passed(start_case(argv[0], name))) {
                std::cerr << "case " << name << " failed\n";
                ++failed;
            }
            stage.set("counting the X server's free places after the case " + name);
            places_back(free_before, "after the case " + name);
        }
        stage.set("killing a host with two windows open (the case holds-open)");
        host_killed(argv[0], free_before);
        stage.set("stopping its X server (Xvfb)");
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        ++failed;
    }
    if (!failed)
        std::cout << "VST3 Linux window checks passed (" << cases.size() + alone.size()
                  << " cases)\n";
    return failed ? 1 : 0;
}
