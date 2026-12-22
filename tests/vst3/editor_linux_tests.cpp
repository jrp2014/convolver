// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112 (a prototype): the VST3 view on Linux (plugins/vst3/
// editor_linux.cpp) with this test as the host: a frame that offers the
// run loop VST3 hosts give plug-ins on Linux, and in place of a real
// window program the scripted one (tests/window/scripted_program.cpp),
// which the build puts beside this test, where the view looks. So the test
// needs no display: the host's window is only a number here. What a face
// shows in a real X11 window is tests/window/faces_test.py's.
//
// What the cases check is the plan's "Who owns what": one opening's state
// and failures stay its own, a request made before a restore is discarded,
// and the summary always arrives. Several overlap what a session overlaps
// (two instances, a late answer, a restore, another scale, a failure).
//
// Whether a window can be shown is a fact of the whole process, so each
// case runs in a process of its own: with no argument this program runs
// itself once for each.
#include "editor.hpp"
#include "host_report.hpp"
#include "linux_host.hpp"
#include "messages.hpp"
#include "pluginterfaces/gui/iplugview.h"
#include "program.hpp"
#include "recent_files.hpp"
#include "scripted.hpp"
#include "view_host.hpp"
#include <algorithm>
#include <chrono>
#include <csignal>
#include <deque>
#include <filesystem>
#include <iostream>
#include <map>
#include <poll.h>
#include <spawn.h>
#include <string>
#include <sys/wait.h>
#include <thread>
#include <vector>

extern char**
    environ; // NOLINT(readability-redundant-declaration): POSIX leaves declaring it to the program.

namespace {
using namespace convolver::vst3;
using namespace convolver::vst3::test;
using convolver::window::test::Scripted;
namespace fs = std::filesystem;

// The host's window: any number will do, as nothing here draws.
void* const parent = reinterpret_cast<void*>(std::uintptr_t{0x2a00007});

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
    require(host.events.size() <= others && host.timers.size() == others,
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

// What a stopped opening leaves: no window, the view still in the host's
// run loop, and one program more than `others`, a watcher, which waits for
// the host to show its window again.
void watcher_waits(const Scripted& script, Host& host, std::size_t others = 0,
                   std::size_t starts = 2) {
    script.wait([&] { return script.count("start ") >= starts; }, "the watcher to start",
                [&] { host.turn(); });
    require(script.last("start ").find(" --wait ") != std::string::npos &&
                script.count("start ") == starts,
            "the program started after a failure is not a watcher: " + script.last("start "));
    require(
        children().size() == others + 1 && host.events.size() == 1 && host.timers.size() == 1,
        "a stopped opening does not have just its watcher: " + std::to_string(children().size()) +
            " programs, " + std::to_string(host.events.size()) + " sockets and " +
            std::to_string(host.timers.size()) + " timers in the run loop");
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

const char* const start_line = "start --parent 44040199 --socket 3 open: 0 1 2 3";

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
                    size.getHeight() == 220,
                "the opening size");
        require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
        require(host.events.size() == 1 && host.timers.size() == 1,
                "the view's socket and timer are in the host's run loop");
        script.wait_for("start ", 1, turn);
        // The host's window and the socket, and no size: the program reads
        // its size from the host's window.
        require(script.last("start ") == start_line, script.last("start "));
        // What the program is told first: no filter, Bypass off.
        script.wait_for("summary ", 1, turn);
        const auto first = script.lines();
        require(first.size() >= 3 && first[1] == "hello 2" &&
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
        ViewRect wanted(0, 0, 700, 300);
        require(view->canResize() == kResultTrue &&
                    view->checkSizeConstraint(&wanted) == kResultOk && wanted.getWidth() == 700 &&
                    wanted.getHeight() == 300,
                "a larger size was changed");
        require(view->onSize(&wanted) == kResultOk && view->getSize(&size) == kResultOk &&
                    size.getWidth() == 700 && size.getHeight() == 300,
                "the view does not keep the host's size");
        ViewRect small(0, 0, 100, 50);
        require(view->checkSizeConstraint(&small) == kResultOk && small.getWidth() == 560 &&
                    small.getHeight() == 220,
                "a size under the least was kept");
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
        // Told to take what it put in the host's window out of it.
        require(script.count("leave-message") == 1, "the program was not told to leave");
    }
    // Reopened: a new program, told what plays now.
    {
        Scripted script("hello\nshown\nexpect summary\n");
        IPlugView* view = open(plug, host);
        ViewRect size;
        require(view->getSize(&size) == kResultOk && size.getWidth() == 560,
                "the size on reopening");
        require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk,
                "attached again");
        script.wait_for("summary Bypassed|room one.wav|Problem: Could not load", 1, turn);
        require(script.last_has("summary ", " bypass=1 request=1"),
                "the reopened window was not told what plays: " + script.last("summary "));
        // A host that attaches again without removing first gets one program.
        require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk,
                "attached without removing");
        script.wait_for("start ", 2, turn);
        require(children().size() == 1 && host.events.size() == 1 && host.timers.size() == 1,
                "attaching twice left two programs or two handlers");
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
    require(a->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk &&
                b->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk,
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
        Scripted script("hello\nshown 1120 440\ngate later\nshown 1200 500\n");
        IPlugView* view = open(plug, host);
        require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
        script.wait([&] { return host.asked.size() == 1; }, "the view's request for a size", turn);
        require(host.asked[0].getWidth() == 1120 && host.asked[0].getHeight() == 440,
                "the size the view asked the host for");
        ViewRect size;
        require(view->getSize(&size) == kResultOk, "getSize");
        // Told by the host or not, the view's size is the host's answer.
        if (host.refuses)
            require(size.getWidth() == 560 && size.getHeight() == 220,
                    "the view took a size the host refused");
        else
            require(size.getWidth() == 1120 && size.getHeight() == 440, "the view's size");
        // What the window needs later is its least size, and never
        // resizes the host's window.
        script.open("later");
        script.wait(
            [&] {
                ViewRect small(0, 0, 100, 50);
                return view->checkSizeConstraint(&small) == kResultOk && small.getWidth() == 1200 &&
                       small.getHeight() == 500;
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
        require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
        script.wait([&] { return plug.c.getParamNormalized(bypass_id) == 1.0; }, "Bypass", turn);
        require(host.asked.empty(), "the view asked for a size it already had");
        require(view->removed() == kResultOk, "removed");
    }
    {
        // At 200% now.
        Scripted script("hello\nshown 1120 440\n");
        require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk,
                "attached again");
        script.wait([&] { return host.asked.size() == 1; }, "a request for room", turn);
        require(host.asked[0].getWidth() == 1120 && host.asked[0].getHeight() == 440 &&
                    view->getSize(&size) == kResultOk && size.getWidth() == 1120 &&
                    size.getHeight() == 440,
                "the view did not get the room its controls need at the new scale");
        ViewRect small(0, 0, 100, 50);
        require(view->checkSizeConstraint(&small) == kResultOk && small.getWidth() == 1120 &&
                    small.getHeight() == 440,
                "the least size is not the new scale's");
        require(view->removed() == kResultOk, "removed");
    }
    {
        // Back at 100%: the host's size stands, and the least is smaller again.
        Scripted script("hello\nshown\nexpect summary\nbypass 0\n");
        require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk,
                "attached a third time");
        script.wait([&] { return plug.c.getParamNormalized(bypass_id) == 0.0; }, "Bypass", turn);
        ViewRect small(0, 0, 100, 50);
        require(host.asked.size() == 1 && view->checkSizeConstraint(&small) == kResultOk &&
                    small.getWidth() == 560 && small.getHeight() == 220 &&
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
        require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
        script.wait([&] { return host.events.empty(); }, "the program to be collected", turn);
        require(children().empty() && script.count("start ") == 1, "the program was started again");
        require(!logged(plug, "window program"), plug.c.diagnostics());
        shut(view, host);
    }
    Scripted script("hello\nshown\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached again");
    script.wait_for("start ", 1, turn);
    shut(view, host);
}

// A program that ends after showing its window, by itself or by a crash:
// the opening is stopped, the log says how and what to do, no window is
// started in its place (a watcher waits, and shows nothing), the view
// still answers the host, and the same view opens again.
void ends_later() {
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    IPlugView* view = open(plug, host);
    for (const bool crash : {false, true}) {
        Scripted script(crash ? "hello\nshown\nexpect summary\ndie\n" : "hello\nshown\nexit 3\n");
        require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
        const std::string how =
            crash ? "was ended by signal 15 (Terminated)" : "exited with status 3";
        script.wait([&] { return logged(plug, how); }, "the log line", turn);
        require(logged(plug, "Convolver's window closed: the window program ") &&
                    logged(plug, "/convolver-window-scripted " + how +
                                     ". Close and reopen the plug-in's window to start it again."),
                plug.c.diagnostics());
        watcher_waits(script, host);
        const auto until = Clock::now() + std::chrono::milliseconds(700);
        while (Clock::now() < until)
            host.turn();
        require(script.count("start ") == 2 && script.count("woke") == 0 &&
                    script.count("summary ") == (crash ? 1U : 0U),
                "a window was started in the ended one's place, or the watcher was sent a "
                "summary");
        // The view still answers the host.
        ViewRect wanted(0, 0, 600, 240), size;
        require(view->onSize(&wanted) == kResultOk && view->getSize(&size) == kResultOk &&
                    size.getWidth() == 600,
                "onSize without a program");
        require(view->removed() == kResultOk, "removed");
    }
    still_offered(plug, "a window program ended");
    Scripted script("hello\nshown\nexpect summary\n");
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk,
            "the view does not open again after a program ended");
    script.wait_for("summary ", 1, turn);
    shut(view, host);
    require(children().empty(), "a program was left");
}

// A host that only hides its plug-in window when the user closes it
// (Ardour) tells the view nothing when it shows the window again. After a
// program has ended, the watcher learns of it from X11 (here from the
// test), and the window comes back with what is true then: the user's
// reopening is the retry, and nothing comes back by itself. A second
// ending is watched for as the first was. A watcher that ends is not
// replaced, and the log says what brings the window back.
void comes_back() {
    PlugIn plug;
    Host host;
    Files files;
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nshown\nexpect summary\ndie\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait([&] { return logged(plug, "was ended by signal 15 (Terminated)"); }, "the log line",
                turn);
    watcher_waits(script, host);
    // Meanwhile the host loads a filter and the user sets Bypass there.
    plug.c.load_file(files.good.string());
    plug.c.setParamNormalized(bypass_id, 1.0);
    for (int i = 0; i < 20; ++i)
        host.turn();
    require(script.count("summary ") == 1 && script.count("woke") == 0,
            "the watcher was sent a summary, or woke by itself");
    // The host shows its window again.
    script.rewrite("hello\nshown 700 300\nexpect summary\nnote back\ngate again\ndie\n");
    const auto asked = host.asked.size();
    script.open("reopened");
    script.wait_for("noted back", 1, turn);
    require(script.count("start ") == 2 && children().size() == 1,
            "the window that came back is not the watcher itself");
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
    // It ends again: watched for again, and back again.
    script.rewrite("hello\nshown\nexpect summary\nnote third\ngate stay\n");
    script.open("again");
    watcher_waits(script, host, 0, 3);
    script.open("reopened");
    script.wait_for("noted third", 1, turn);
    require(children().size() == 1 && script.count("start ") == 3, "the third window");
    // The view closed and opened by the host in the ordinary way meanwhile
    // is a new opening, with no watcher left from the old one.
    require(view->removed() == kResultOk, "removed");
    require(children().empty() && host.events.empty() && host.timers.empty(),
            "removing the view left a program or the run loop");
    // A watcher that ends is not replaced.
    script.rewrite("hello\nshown\nexpect summary\ndie\n");
    script.waiting("hello\nnote waiting\ngate killed\nexit 7\n");
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached again");
    script.wait_for("noted waiting", 1, turn);
    script.open("killed");
    const std::string gone = "Convolver's window cannot come back when the host shows it again: "
                             "the window program ";
    script.wait([&] { return logged(plug, gone); }, gone, turn);
    require(logged(plug, "exited with status 7. It comes back when the host makes a new "
                         "plug-in window (in Ardour, when the session is opened again); the "
                         "host's own controls work meanwhile."),
            plug.c.diagnostics());
    const auto starts = script.count("start ");
    const auto until = Clock::now() + std::chrono::milliseconds(500);
    while (Clock::now() < until)
        host.turn();
    require(children().empty() && host.events.empty() && host.timers.empty() &&
                script.count("start ") == starts,
            "a watcher that ended was replaced, or the view stayed in the run loop");
    require(has_editor() && !logged(plug, "Convolver's window cannot be shown"),
            "a watcher that ended was held against the whole host");
    // A watcher that sees the host's window destroyed says so and goes:
    // nothing is wrong, and nothing is logged.
    require(view->removed() == kResultOk, "removed again");
    script.waiting("hello\nnote waiting\nclosed\n");
    const std::string log_before = plug.c.diagnostics();
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk,
            "attached once more");
    script.wait_for("noted waiting", 2, turn);
    script.wait([&] { return children().empty(); }, "the watcher to go", turn);
    for (int i = 0; i < 20; ++i)
        host.turn();
    require(host.events.empty() && host.timers.empty() && !logged(plug, "exited with status 0"),
            "a watcher that went with the host's window was treated as a fault");
    // A watcher that says anything else is stopped, and not replaced.
    require(view->removed() == kResultOk, "removed a third time");
    script.waiting("hello\nnote waiting\nshown\nsleep 5000\n");
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached last");
    script.wait([&] { return logged(plug, "sent a message that a waiting program does not send"); },
                "the log line for a watcher that speaks out of turn", turn);
    require(children().empty() && host.events.empty(), "the broken watcher was not stopped");
    shut(view, host);
    require(children().empty(), "a program was left");
}

// A program that says it cannot run here, or ends by itself before any
// window without a word (a missing desktop library): evidence about the
// whole host process. The log says why, in the program's words when it
// gave any, and the view is not offered again.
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
            script.wait_for("exit ", 1, [] {});
            // Noted just before it ends: until its socket has closed.
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        };
    IPlugView* view = open(plug, host);
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    const std::string how =
        says ? "exited with status 2 (cannot open the display \":7\")" : "exited with status 127";
    script.wait([&] { return logged(plug, how); }, "the log line", [&] { host.turn(); });
    require(logged(plug, "Convolver's window cannot be shown: the window program ") &&
                logged(plug, how + ". The host's own controls still work; the window is not "
                                   "offered again until the host is restarted."),
            plug.c.diagnostics());
    shut(view, host);
    given_up(plug, "the window program ");
}

// A program that crashes before any window: this opening's fault. The log
// says so and the window is still offered.
void crashes_early() {
    PlugIn plug;
    Host host;
    Scripted script("hello\ndie\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    const std::string how = "was ended by signal 15 (Terminated). Close and reopen the plug-in's "
                            "window to try again";
    script.wait([&] { return logged(plug, how); }, "the log line", [&] { host.turn(); });
    require(logged(plug, "Convolver's window could not be shown this time: the window program "),
            plug.c.diagnostics());
    shut(view, host);
    still_offered(plug, "a window program crashed");
}

// A host whose run loop does not take the view's timer or the program's
// socket, on one frame (jrp's review of 570090b): a window that could not
// follow the plug-in or answer its controls is not shown, nothing is left
// running or registered, and the refusal stays with that opening. Another
// instance's window, open at the time, goes on working, closes and opens
// again.
void loop_refuses(bool timer) {
    Files files;
    PlugIn working, plug;
    Host good, host;
    const auto turn = [&] { good.turn(); };
    Scripted script("hello\nshown\nexpect summary\ngate load\nload " + files.good.string() + "\n");
    IPlugView* open_view = open(working, good);
    require(open_view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("summary ", 1, turn);
    host.refuses_timer = timer;
    host.refuses_socket = !timer;
    IPlugView* view = open(plug, host);
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultFalse,
            "attached to a run loop that refused the view");
    require(logged(plug, timer ? "Convolver's window could not be shown this time: this host's "
                                 "run loop did not take the window's timer. Close and reopen"
                               : "Convolver's window could not be shown this time: this host's "
                                 "run loop did not take the socket of the window program "),
            plug.c.diagnostics());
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
    require(again->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk,
            "the other instance's window does not open again");
    script.wait_for("start ", 2, turn);
    shut(again, good);
    // And the refused instance opens on a frame that takes it.
    host.refuses_timer = host.refuses_socket = false;
    IPlugView* retried = open(plug, host);
    require(retried->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk,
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
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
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
                logged(plug, " was stopped, but cannot be collected yet"),
            plug.c.diagnostics());
    view->setFrame(nullptr);
    require(view->release() == 0, "release");
    const auto until = Clock::now() + std::chrono::seconds(10);
    while (!children().empty()) {
        require(Clock::now() < until, "the held program was never collected");
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

// A program that sends many messages at once: each call from the host's
// run loop handles only some and comes back, so the host's own work goes on
// between them, and every message is still handled.
void bursts() {
    PlugIn plug;
    Host host;
    // After the burst the program reads to the end, as a window does.
    Scripted script("hello\nshown\nexpect summary\nburst 100\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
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
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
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
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait([&] { return logged(plug, expected); }, expected, [&] { host.turn(); });
    require(logged(plug, shows       ? "Convolver's window closed: the window program "
                         : host_wide ? "Convolver's window cannot be shown: the window program "
                                     : "Convolver's window could not be shown this time: the "
                                       "window program "),
            plug.c.diagnostics());
    if (host_wide)
        require(children().empty() && host.events.empty() && host.timers.empty(),
                "the broken program was not stopped");
    else
        watcher_waits(script, host);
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
        require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
        host.turn();
        require(Clock::now() - before < std::chrono::seconds(2),
                "a stuck program held up the host");
        const auto limit = Clock::now() + std::chrono::seconds(20);
        while (script.count("start ") < 2) { // The watcher's, once the stuck one is stopped.
            require(Clock::now() < limit,
                    "a stuck program was not stopped: " + plug.c.diagnostics());
            host.turn();
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        watcher_waits(script, host);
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
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("noted shown", 1, [] {});
    std::this_thread::sleep_for(std::chrono::seconds(11));
    host.timers[0].handler->onTimer();
    require(!logged(plug, "did not show its window") && children().size() == 1 &&
                host.events.size() == 1,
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
        require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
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
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached again");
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
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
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
                view->attached(parent, kPlatformTypeHWND) == kResultFalse,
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
        require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
        shows.wait([&] { return first.c.getParamNormalized(bypass_id) == 1.0; }, "a shown window",
                   [&] { good.turn(); });
        shut(view, good);
    }
    host.offers_loop = false;
    Scripted script("hello\nshown\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultFalse,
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
    require(a->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attach the first");
    good.wait_for("summary Active|room one.wav|", 1, turn);
    {
        Scripted bad("hello\nfailed its toolkit found no display\nexit 3\n");
        IPlugView* b = open(second, host);
        require(b->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk,
                "attach the second");
        const std::string expected =
            "Convolver's window could not be shown this time: the window program ";
        bad.wait([&] { return logged(second, expected); }, expected, turn);
        require(logged(second, "exited with status 3 (its toolkit found no display)"),
                second.c.diagnostics());
        require(!logged(first, "Convolver's window c"),
                "the first instance was told of the second's failure");
        // The first's program, and the second's watcher. (One frame for
        // both views here.)
        bad.wait([&] { return bad.count("start ") == 2; }, "the second's watcher", turn);
        require(children().size() == 2 && host.events.size() == 2 && host.timers.size() == 2,
                "the first instance lost its program to the second's failure, or the second "
                "has no watcher");
        still_offered(second, "a second instance's program failed");
        // The first window still works.
        good.open("later");
        good.wait([&] { return first.c.getParamNormalized(bypass_id) == 1.0; },
                  "the first window still to work", turn);
        require(filter_of(first) == "room one.wav", "the first instance's filter");
        // The second opens at the next try, in the same view.
        require(b->removed() == kResultOk, "removed");
        Scripted again("hello\nshown\nexpect summary\nbypass 1\n");
        require(b->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk,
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
    require(a->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attach the first");
    IPlugView* b = open(second, host);
    {
        Scripted bad("hello\nexit 3\n");
        require(b->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk,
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
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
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
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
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
    host.events[0].first->onFDIsSet(host.events[0].second);
    require(filter_of(plug) == "room one.wav",
            "a choice made before the restore replaced the restored filter");
    require(saved(plug) == project.processor,
            "a choice made before the restore changed what the project saves");
    require(logged(plug, "A filter chosen in Convolver's window was not loaded, because the "
                         "project was restored or another filter chosen after its file dialog "
                         "opened: " +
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

// The same for Bypass: a change made before the restore is not applied to
// the restored project, and one made after it is.
void late_bypass() {
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nshown\nexpect summary\ngate early\nbypass 1\nnote queued\n"
                    "expect summary\ngate after\nbypass 1\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("summary ", 1, turn);
    const Project project = project_of(plug);
    script.open("early");
    script.wait_for("noted queued", 1, [] {});
    restore(plug, project);
    host.events[0].first->onFDIsSet(host.events[0].second);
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
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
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
    require(a->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attach one");
    first.wait_for("summary Active|room one.wav|", 1, turn);
    const Project project = project_of(one);
    IPlugView* b = open(two, host_two);
    {
        // Two's program loads a filter, then crashes.
        Scripted crashes("hello\nshown\nexpect summary\nload " + second.string() +
                         "\nexpect summary\ndie\n");
        require(b->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attach two");
        crashes.wait([&] { return logged(two, "was ended by signal 15 (Terminated)"); },
                     "two's program to crash", turn);
        require(filter_of(two) == "second.wav", "two's crash lost its filter");
        watcher_waits(crashes, host_two, 1); // One's program, and two's watcher.
    }
    // One's choice is on its way while its project is restored.
    first.open("late");
    first.wait_for("noted queued", 1, [] {});
    restore(one, project);
    // A third instance's frame refuses the view meanwhile.
    host_three.refuses_timer = true;
    IPlugView* c = open(three, host_three);
    require(c->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultFalse, "attach three");
    c->setFrame(nullptr);
    require(c->release() == 0, "release");
    // Two's window is opened again, at 200% now.
    require(b->removed() == kResultOk, "removed");
    Scripted again("hello\nshown 1120 440\nexpect summary\nbypass 1\n");
    require(b->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attach two again");
    again.wait([&] { return two.c.getParamNormalized(bypass_id) == 1.0; }, "two's window to work",
               turn);
    require(host_two.asked.size() == 1 && host_two.asked[0].getWidth() == 1120,
            "two's reopened window did not ask for its room");
    require(again.last_has("summary ", "|second.wav|"), "two's window does not show its filter");
    // Each instance has its own state still.
    first.wait([&] { return logged(one, "was not loaded, because"); }, "one's late choice", turn);
    require(filter_of(one) == "room one.wav" && saved(one) == project.processor,
            "one's restored project was changed");
    require(filter_of(two) == "second.wav" && filter_of(three).empty() == false,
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

const std::map<std::string, void (*)()> cases{
    {"use", use},
    {"two", two},
    {"scaled", scaled},
    {"reopens-scaled", reopens_scaled},
    {"host-closes-first", host_closes_first},
    {"ends-later", ends_later},
    {"comes-back", comes_back},
    {"ends-early", [] { ends_early(true); }},
    {"ends-silently", [] { ends_early(false); }},
    {"ends-before-hello", [] { ends_early(false, true); }},
    {"ends-early-before-hello", [] { ends_early(true, true); }},
    {"crashes-early", crashes_early},
    {"refuses-timer", [] { loop_refuses(true); }},
    {"refuses-socket", [] { loop_refuses(false); }},
    {"no-loop", [] { no_loop(false); }},
    {"no-loop-after-a-window", [] { no_loop(true); }},
    {"second-fails", second_fails},
    {"fails-while-another-starts", fails_while_another_starts},
    {"large-filter", large_filter},
    {"late-choice", [] { late_choice(false); }},
    {"late-choice-refreshed", [] { late_choice(true); }},
    {"late-bypass", late_bypass},
    {"second-answer", second_answer},
    {"together", together},
    {"held", held},
    {"bursts", bursts},
    {"slow-reader", slow_reader},
    {"hangs", hangs},
    {"host-was-busy", host_was_busy},
    {"host-window-gone", host_window_gone},
    {"closes-in-callback", closes_in_callback},
    {"no-program", no_program},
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
} // namespace

int main(int argc, char** argv) {
    if (argc == 2) {
        const auto found = cases.find(argv[1]);
        if (found == cases.end()) {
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
            ::setenv("CONVOLVER_WINDOW_FACE", without ? "nosuchface" : "scripted", 1);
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
    constexpr std::size_t at_once = 8;
    int failed = 0;
    std::deque<std::pair<std::string, pid_t>> running;
    const auto collect = [&] {
        const auto [name, pid] = running.front();
        running.pop_front();
        int status = -1;
        if (::waitpid(pid, &status, 0) != pid || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
            std::cerr << "case " << name << " failed\n";
            ++failed;
        }
    };
    for (const auto& [name, run] : cases) {
        if (running.size() == at_once)
            collect();
        std::string program = argv[0], argument = name;
        char* arguments[] = {program.data(), argument.data(), nullptr};
        pid_t pid = -1;
        if (::posix_spawn(&pid, argv[0], nullptr, nullptr, arguments, environ) != 0) {
            std::cerr << "case " << name << " could not be started\n";
            ++failed;
        } else {
            running.emplace_back(name, pid);
        }
    }
    while (!running.empty())
        collect();
    if (!failed)
        std::cout << "VST3 Linux window checks passed (" << cases.size() << " cases)\n";
    return failed ? 1 : 0;
}
