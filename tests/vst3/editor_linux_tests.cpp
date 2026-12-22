// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112 (a prototype): the VST3 view on Linux (plugins/vst3/
// editor_linux.cpp) with this test as the host: a frame that offers the
// run loop VST3 hosts give plug-ins on Linux, and in place of a real
// window program the scripted one (tests/window/scripted_program.cpp),
// which the build puts beside this test, where the view looks. So the test
// needs no display: the host's window is only a number here. What a face
// shows in a real X11 window is tests/window/faces_test.py's.
//
// A window program that ends before it shows its window stops the view
// being offered until the host is restarted, so each case runs in a
// process of its own: with no argument this program runs itself once for
// each.
#include "editor.hpp"
#include "linux_host.hpp"
#include "pluginterfaces/gui/iplugview.h"
#include "program.hpp"
#include "recent_files.hpp"
#include "scripted.hpp"
#include "view_host.hpp"
#include <algorithm>
#include <chrono>
#include <csignal>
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

// The common journey: the window opens with what plays, the user chooses a
// filter, sets Bypass, chooses a file that is refused; the host resizes the
// window, closes it and opens it again.
void use() {
    Files files;
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    {
        Scripted script("hello\nexpect hello\nexpect report\nexpect bypass\nshown\nload " +
                        files.good.string() + "\nexpect report\nbypass 1\nexpect bypass\nload " +
                        files.bad.string() + "\nexpect report\n");
        IPlugView* view = open(plug, host);
        ViewRect size;
        require(view->getSize(&size) == kResultOk && size.getWidth() == 560 &&
                    size.getHeight() == 220,
                "the opening size");
        require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
        require(host.events.size() == 1 && host.timers.size() == 1,
                "the view's socket and timer are in the host's run loop");
        script.wait_for("start ", 1, turn);
        require(script.last("start ").starts_with(
                    "start --parent 44040199 --socket 3 --width 560 --height 220 open: 0 1 2 3"),
                script.last("start "));
        // What the program is told first: no filter, Bypass off.
        script.wait_for("bypass 0", 1, turn);
        const auto first = script.lines();
        require(first.size() >= 4 && first[1] == "hello 1" &&
                    first[2] == "report No filter|No filter loaded|" && first[3] == "bypass 0",
                "what the program was sent first: " + (first.size() > 2 ? first[2] : ""));
        // The chosen filter loads, and the program is told at once.
        script.wait_for("report Active|room one.wav|", 1, turn);
        const auto report = plug.c.report();
        require(report && report->filter_name == "room one.wav" &&
                    report->filter_path == files.good.string(),
                "the plug-in did not load the chosen file");
        // Bypass is one edit that the host records, as from the other windows.
        script.wait_for("bypass 1", 1, turn);
        const auto& edits = plug.handler.edits;
        const auto begun = std::find_if(edits.begin(), edits.end(), [](const auto& e) {
            return e.kind == 'b' && e.id == bypass_id;
        });
        require(begun != edits.end() && edits.end() - begun >= 3 && begun[1].kind == 'p' &&
                    begun[1].id == bypass_id && begun[1].value == 1.0 && begun[2].kind == 'e' &&
                    begun[2].id == bypass_id,
                "Bypass was not one begin, perform and end");
        require(plug.c.getParamNormalized(bypass_id) == 1.0, "Bypass is not on");
        // A refused file: the program is told what was refused, and the
        // filter that played still plays.
        script.wait_for("report Load failed|room one.wav|Could not load", 1, turn);
        require(script.last("report ").find("notes.wav") != std::string::npos,
                "the refusal does not name the file: " + script.last("report "));
        require(plug.c.report()->filter_name == "room one.wav",
                "the refused file replaced the filter");
        // The host resizes the window; a smaller size than the window's
        // least is corrected first.
        ViewRect wanted(0, 0, 700, 300);
        require(view->canResize() == kResultTrue &&
                    view->checkSizeConstraint(&wanted) == kResultOk && wanted.getWidth() == 700 &&
                    wanted.getHeight() == 300,
                "a larger size was changed");
        require(view->onSize(&wanted) == kResultOk, "onSize");
        script.wait_for("size 700 300", 1, turn);
        ViewRect small(0, 0, 100, 50);
        require(view->checkSizeConstraint(&small) == kResultOk && small.getWidth() == 560 &&
                    small.getHeight() == 220,
                "a size under the least was kept");
        // Nothing changed: the timer sends nothing more.
        const auto reports = script.count("report ");
        const auto until = Clock::now() + std::chrono::milliseconds(1200);
        while (Clock::now() < until)
            host.turn();
        require(script.count("report ") == reports, "an unchanged report was sent again");
        require(children().size() == 1, "the window program is not one process");
        shut(view, host);
        require(children().empty(), "the window program outlived the window");
        require(!logged(plug, "window program"), "an ordinary close was logged");
    }
    // Reopened: a new program, told what plays now.
    {
        Scripted script("hello\nshown\n");
        IPlugView* view = open(plug, host);
        ViewRect size;
        require(view->getSize(&size) == kResultOk && size.getWidth() == 560,
                "the size on reopening");
        require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk,
                "attached again");
        script.wait_for("bypass 1", 1, turn);
        require(script.count("report Load failed|room one.wav|Could not load") == 1,
                "the reopened window was not told what plays: " + script.last("report "));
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
    Scripted script("hello\nshown\nexpect bypass\nbypass 1\n");
    IPlugView* a = open(first, host);
    IPlugView* b = open(second, host);
    require(a->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk &&
                b->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk,
            "attach both");
    script.wait_for("bypass 1", 2, turn);
    require(first.c.getParamNormalized(bypass_id) == 1.0 &&
                second.c.getParamNormalized(bypass_id) == 1.0 && children().size() == 2,
            "each instance has its own program");
    shut(a, host, 1);
    require(children().size() == 1, "closing one window stopped the wrong number of programs");
    ViewRect wanted(0, 0, 640, 240);
    require(b->onSize(&wanted) == kResultOk, "onSize on the other");
    script.wait_for("size 640 240", 1, turn);
    shut(b, host);
    require(children().empty(), "a program was left");
}

// One instance's window is open and in use; a second instance's program
// then fails without showing a window. The fault is that program's: the log
// of the instance it belongs to says so, the first window goes on working,
// Status still names the chooser, the window is still offered to every
// instance, and the second opens at the next try.
void second_fails() {
    Files files;
    PlugIn first, second;
    Host host;
    const auto turn = [&] { host.turn(); };
    Scripted good("hello\nshown 600 240\nexpect size\nload " + files.good.string() + "\n");
    IPlugView* a = open(first, host);
    require(a->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attach the first");
    good.wait_for("report Active|room one.wav|", 1, turn);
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
        require(!logged(second, "not offered again") && !logged(first, "window c"),
                "one instance's failed program was held against the window");
        require(has_editor() && names_chooser(second) && children().size() == 1,
                "the window is no longer offered, or the first instance's program was stopped");
        require(host.events.size() == 1 && host.timers.size() == 2,
                "the failed program's socket stayed in the host's run loop");
        // The first window still works.
        ViewRect wanted(0, 0, 700, 300);
        require(a->onSize(&wanted) == kResultOk, "onSize on the first");
        good.wait_for("size 700 300", 1, turn);
        require(first.c.report()->filter_name == "room one.wav", "the first instance's filter");
        // The second opens at the next try, in the same view.
        require(b->removed() == kResultOk, "removed");
        Scripted again("hello\nshown\nexpect bypass\nbypass 1\n");
        require(b->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk,
                "attach the second again");
        again.wait_for("bypass 1", 1, turn);
        require(second.c.getParamNormalized(bypass_id) == 1.0 &&
                    first.c.getParamNormalized(bypass_id) == 0.0 && children().size() == 2,
                "the second instance's window does not work after its first try failed");
        shut(b, host, 1);
    }
    shut(a, host);
    require(children().empty(), "a program was left");
}

// One instance's program fails while another's is still starting, so the
// window is given up; the other's window then shows. A window on the
// screen settles it: the window is offered again and Status names its
// chooser again.
void fails_while_another_starts() {
    PlugIn first, second;
    Host host;
    const auto turn = [&] { host.turn(); };
    Scripted slow("hello\nsleep 1500\nshown\n");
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
    const std::string after = "Convolver's window is shown after all, so it is offered again.";
    slow.wait([&] { return logged(first, after); }, after, turn);
    PlugIn third;
    IPlugView* c = third.view();
    require(has_editor() && c != nullptr && names_chooser(first),
            "a window is shown, and the window is still not offered");
    c->release();
    shut(b, host, 1);
    shut(a, host);
    require(children().empty(), "a program was left");
}

// A view the host keeps and opens again after the desktop's scale has
// changed: each opening asks the host, once, for the room the controls
// need then, and the least size is that opening's.
void reopens_scaled() {
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    IPlugView* view = open(plug, host);
    {
        Scripted script("hello\nshown\nexpect bypass\nbypass 1\n");
        require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
        script.wait_for("bypass 1", 1, turn);
        require(host.asked.empty(), "the view asked for a size it already had");
        require(view->removed() == kResultOk, "removed");
    }
    {
        // At 200% now.
        Scripted script("hello\nshown 1120 440\nexpect size\n");
        require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk,
                "attached again");
        script.wait_for("size 1120 440", 1, turn);
        require(host.asked.size() == 1 && host.asked[0].getWidth() == 1120 &&
                    host.asked[0].getHeight() == 440,
                "the view did not ask for the room its controls need at the new scale");
        ViewRect small(0, 0, 100, 50);
        require(view->checkSizeConstraint(&small) == kResultOk && small.getWidth() == 1120 &&
                    small.getHeight() == 440,
                "the least size is not the new scale's");
        require(view->removed() == kResultOk, "removed");
    }
    {
        // Back at 100%: the host's size stands, and the least is smaller again.
        Scripted script("hello\nshown\nexpect bypass\nbypass 0\n");
        require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk,
                "attached a third time");
        script.wait_for("bypass 0", 1, turn);
        require(script.last("start ").starts_with(
                    "start --parent 44040199 --socket 3 --width 1120 --height 440"),
                script.last("start "));
        ViewRect small(0, 0, 100, 50);
        require(host.asked.size() == 1 && view->checkSizeConstraint(&small) == kResultOk &&
                    small.getWidth() == 560 && small.getHeight() == 220,
                "the least size is still the larger scale's");
    }
    shut(view, host);
    require(children().empty(), "a program was left");
}

// A valid filter of several hundred files with long names: the whole
// report is more than one message holds, and the window still shows what
// plays.
void large_filter() {
    Files files;
    constexpr int paths = 400;
    const fs::path cfg = files.folder / "many.cfg";
    {
        std::ofstream out(cfg);
        out << "48000 2 2 0\n0 0\n0 0\n";
        for (int i = 0; i < paths; ++i) {
            const std::string name =
                std::string(200, static_cast<char>('a' + i % 26)) + std::to_string(i) + ".wav";
            write_impulse_wav(files.folder / name, 48000, 1, 64);
            out << name << "\n0\n" << i % 2 << "\n" << i % 2 << "\n";
        }
    }
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    Scripted script("hello\nshown\nload " + cfg.string() + "\nbypass 1\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait_for("report Active|many.cfg|", 1, turn);
    const auto report = plug.c.report();
    require(report && report->filter_files.size() >= paths,
            "the filter's files: " + std::to_string(report ? report->filter_files.size() : 0));
    const auto whole = convolver::encode_report(*report).size();
    require(whole > convolver::window::most_payload,
            "the filter's whole report (" + std::to_string(whole) +
                " bytes) fits one message, so this tests nothing");
    require(script.count("report none") == 0 && !logged(plug, "cannot show the plug-in's status"),
            "the window was told nothing about a filter that plays");
    // And the window goes on working with it.
    script.wait_for("bypass 1", 1, turn);
    require(plug.c.getParamNormalized(bypass_id) == 1.0, "Bypass is not on");
    shut(view, host);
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
        Scripted script("hello\nshown 1120 440\nexpect size\nshown 1200 500\n");
        IPlugView* view = open(plug, host);
        require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
        script.wait([&] { return host.asked.size() == 1; }, "the view's request for a size", turn);
        require(host.asked[0].getWidth() == 1120 && host.asked[0].getHeight() == 440,
                "the size the view asked the host for");
        ViewRect size;
        require(view->getSize(&size) == kResultOk, "getSize");
        if (host.refuses) {
            require(size.getWidth() == 560 && size.getHeight() == 220,
                    "the view took a size the host refused");
        } else {
            // Told by the host or not, the view has the size and passes it on.
            require(size.getWidth() == 1120 && size.getHeight() == 440, "the view's size");
            script.wait_for("size 1120 440", 1, turn);
            // What the window needs later never resizes the host's window.
            const auto until = Clock::now() + std::chrono::milliseconds(300);
            while (Clock::now() < until)
                host.turn();
            require(host.asked.size() == 1, "the view asked the host for a size a second time");
        }
        ViewRect small(0, 0, 100, 50);
        require(view->checkSizeConstraint(&small) == kResultOk && small.getWidth() >= 1120 &&
                    small.getHeight() >= 440,
                "the least size is not what the program needs");
        shut(view, host);
    }
}

// A host that closes its window before it tells the view: the program
// says so and ends, and nothing is logged, restarted or held against the
// window.
void host_closes_first() {
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    {
        Scripted script("hello\nshown\nexpect bypass\nclosed\nexit 0\n");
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

// A program that ends after showing its window: soon after its start, the
// log says how and the window stays closed until reopened; after it has run
// a while, it is started again.
void ends_later() {
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    {
        Scripted script("hello\nshown\nexit 3\n");
        IPlugView* view = open(plug, host);
        require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
        script.wait([&] { return logged(plug, "exited with status 3"); }, "the log line", turn);
        require(logged(plug, "Convolver's window closed: the window program ") &&
                    logged(plug, "/convolver-window-scripted exited with status 3. Close and "
                                 "reopen the plug-in's window to start it again."),
                plug.c.diagnostics());
        require(children().empty() && host.events.empty() && host.timers.size() == 1,
                "the ended program was not collected");
        // The view still answers the host.
        ViewRect wanted(0, 0, 600, 240);
        require(view->onSize(&wanted) == kResultOk, "onSize without a program");
        host.turn();
        shut(view, host);
    }
    {
        Scripted script("hello\nshown\nexpect bypass\nsleep 5300\ndie\n");
        IPlugView* view = open(plug, host);
        require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk,
                "the view is offered again after a program ended");
        script.wait_for("start ", 2, turn);
        require(logged(plug, "was ended by signal 15 (Terminated). Starting it again."),
                plug.c.diagnostics());
        script.wait_for("bypass 0", 1, turn); // The new program is told what plays.
        require(children().size() == 1, "the restarted program is not one process");
        shut(view, host);
        require(children().empty(), "a program was left");
    }
}

// A program that ends before it shows its window (a missing desktop
// library, no display): the log says why, in the program's words when it
// gave any, and the view is not offered again.
void ends_early() {
    PlugIn plug;
    Host host;
    Scripted script("hello\nfailed cannot open the display \":7\"\nexit 2\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait([&] { return logged(plug, "exited with status 2"); }, "the log line",
                [&] { host.turn(); });
    require(logged(plug, "Convolver's window cannot be shown: the window program ") &&
                logged(plug,
                       "exited with status 2 (cannot open the display \":7\"). The host's own "
                       "controls still work; the window is not offered again until the "
                       "host is restarted."),
            plug.c.diagnostics());
    shut(view, host);
    given_up(plug, "the window program ");
}

// A host whose run loop does not take the view's timer or the program's
// socket: a window that could not follow the plug-in or answer its controls
// is not shown, and nothing is left running or registered.
void loop_refuses(bool timer) {
    PlugIn plug;
    Host host;
    host.refuses_timer = timer;
    host.refuses_socket = !timer;
    Scripted script("hello\nshown\n");
    require(names_chooser(plug), "Status does not name the window's chooser to begin with");
    IPlugView* view = open(plug, host);
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultFalse,
            "attached to a run loop that refused the view");
    require(host.events.empty() && host.timers.empty(), "the view stayed in the host's run loop");
    // Refused its socket, the program is stopped at once, perhaps before
    // it has recorded its start; given_up() checks that none is left.
    require(!timer || script.lines().empty(), "a program was started without a timer");
    view->setFrame(nullptr);
    require(view->release() == 0, "release");
    given_up(plug, timer ? "this host's run loop did not take the window's timer"
                         : "this host's run loop did not take the socket of the window program ");
}

// The host gives the window another size straight after attaching, before
// the program has read anything: the program gets that size, and what its
// controls need does not take the host's window back to the opening size.
void resized_at_once() {
    PlugIn plug;
    Host host;
    const auto turn = [&] { host.turn(); };
    Scripted script("sleep 200\nhello\nexpect size\nshown\nexpect bypass\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    ViewRect larger(0, 0, 800, 300);
    require(view->onSize(&larger) == kResultOk, "onSize");
    script.wait_for("size 800 300", 1, turn);
    const auto until = Clock::now() + std::chrono::milliseconds(400);
    while (Clock::now() < until)
        host.turn();
    ViewRect size;
    require(host.asked.empty() && view->getSize(&size) == kResultOk && size.getWidth() == 800 &&
                size.getHeight() == 300,
            "the view asked the host to undo its resize");
    shut(view, host);
}

// A program that something else holds after it is killed, as a debugger
// attached to it does: closing the window gives the host's thread back
// within the limit, the log says what was left, and it is collected later.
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
    while (convolver::window::Program::collect() != 0) {
        require(Clock::now() < until, "the held program was never collected");
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    require(children().empty(), "a program was left");
}

// A program that sends many messages at once: each call from the host's
// run loop handles only some and comes back, so the host's own work goes on
// between them, and every message is still handled.
void bursts() {
    PlugIn plug;
    Host host;
    // After the burst the program reads to the end, as a window does.
    Scripted script("hello\nshown\nburst 100\n");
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

// One case each for a program that does what only a broken one does.
void broken(const std::string& commands, const std::string& expected) {
    PlugIn plug;
    Host host;
    Scripted script(commands);
    IPlugView* view = open(plug, host);
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
    script.wait([&] { return logged(plug, expected); }, expected, [&] { host.turn(); });
    require(children().empty() && host.events.empty(), "the broken program was not stopped");
    shut(view, host);
}

// A program that never answers: the host is never held up, and after ten
// seconds the program is stopped and the log says so.
void hangs() {
    PlugIn plug;
    Host host;
    // Once may be the machine's load: the log says so and the window is
    // still offered. Twice running is the program's fault: it is given up.
    for (const bool second : {false, true}) {
        Scripted script("ignore\n");
        IPlugView* view = open(plug, host);
        const auto before = Clock::now();
        require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached");
        ViewRect wanted(0, 0, 600, 240);
        require(view->onSize(&wanted) == kResultOk, "onSize");
        host.turn();
        require(Clock::now() - before < std::chrono::seconds(2),
                "a stuck program held up the host");
        const auto limit = Clock::now() + std::chrono::seconds(20);
        const std::string expected =
            second ? "Convolver's window cannot be shown: the window program "
                   : "Convolver's window could not be shown this time: the window program ";
        while (!logged(plug, expected)) {
            require(Clock::now() < limit,
                    "a stuck program was not stopped: " + plug.c.diagnostics());
            host.turn();
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        require(logged(plug, "did not show its window within 10 seconds and was stopped"),
                plug.c.diagnostics());
        require(children().empty(), "the stuck program was left");
        shut(view, host);
        if (!second)
            require(has_editor() && names_chooser(plug),
                    "one slow start was held against the window");
    }
    given_up(plug, "the window program ");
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
    require(has_editor() && names_chooser(plug),
            "a window that had gone was held against the view");
    Scripted script("hello\nshown\nexpect bypass\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultOk, "attached again");
    script.wait_for("bypass ", 1, turn);
    shut(view, host);
    require(children().empty(), "a program was left");
}

// A host that answers an edit from the window by closing the window and
// letting go of the view, inside the call: the view lasts until its own
// call is over (the sanitizer reports a use of freed memory otherwise).
void closes_in_callback() {
    PlugIn plug;
    Host host;
    Scripted script("hello\nshown\nexpect bypass\nbypass 1\n");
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

// A host without the run loop.
void no_loop() {
    PlugIn plug;
    Host host;
    host.offers_loop = false;
    Scripted script("hello\nshown\n");
    IPlugView* view = open(plug, host);
    require(view->attached(parent, kPlatformTypeX11EmbedWindowID) == kResultFalse,
            "attached without a run loop");
    require(script.lines().empty(), "a program was started");
    view->setFrame(nullptr);
    require(view->release() == 0, "release");
    given_up(plug, "this host gives plug-ins no run loop (VST3's Linux::IRunLoop)");
}

const std::map<std::string, void (*)()> cases{
    {"use", use},
    {"two", two},
    {"ends-later", ends_later},
    {"scaled", scaled},
    {"second-fails", second_fails},
    {"fails-while-another-starts", fails_while_another_starts},
    {"reopens-scaled", reopens_scaled},
    {"large-filter", large_filter},
    {"host-closes-first", host_closes_first},
    {"bad-size",
     [] {
         broken("hello\nraw 10000000\n", "sent a window size that cannot be read and was stopped");
     }},
    {"ends-early", ends_early},
    {"other-version",
     [] { broken("hello 99\n", "is from another version of Convolver and was stopped"); }},
    {"no-hello", [] { broken("shown\n", "sent a message before its hello and was stopped"); }},
    {"unreadable",
     [] { broken("hello\nraw 6162\n", "sent a message that cannot be read and was stopped"); }},
    {"plug-in-message",
     [] {
         broken("hello\nraw 0300000001\n", "sent a message only the plug-in sends and was stopped");
     }},
    {"bad-bypass",
     [] {
         broken("hello\nraw 1200000007\n",
                "sent a Bypass value that cannot be read and was stopped");
     }},
    {"closes-socket", [] { broken("hello\nclose\n", "closed its connection and was stopped"); }},
    {"hangs", hangs},
    {"host-window-gone", host_window_gone},
    {"closes-in-callback", closes_in_callback},
    {"no-program", no_program},
    {"held", held},
    {"bursts", bursts},
    {"resized-at-once", resized_at_once},
    {"refuses-timer", [] { loop_refuses(true); }},
    {"refuses-socket", [] { loop_refuses(false); }},
    {"no-loop", no_loop},
    {"unsupported", unsupported},
};
} // namespace

int main(int argc, char** argv) {
    if (argc == 2) {
        const auto found = cases.find(argv[1]);
        if (found == cases.end()) {
            std::cerr << "no case named " << argv[1] << '\n';
            return 2;
        }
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
    int failed = 0;
    std::vector<std::pair<std::string, pid_t>> running;
    for (const auto& [name, run] : cases) {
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
    for (const auto& [name, pid] : running) {
        int status = -1;
        if (::waitpid(pid, &status, 0) != pid || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
            std::cerr << "case " << name << " failed\n";
            ++failed;
        }
    }
    if (!failed)
        std::cout << "VST3 Linux window checks passed (" << cases.size() << " cases)\n";
    return failed ? 1 : 0;
}
