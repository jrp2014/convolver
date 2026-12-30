// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112: the messages between a plug-in and its Linux window program
// (plugins/window/messages.hpp) and the plug-in's side that starts, stops
// and collects the program (program.hpp), against the scripted program
// (scripted_program.cpp), which this build puts beside this test.
#include "face.hpp"
#include "holder.hpp"
#include "kernel_faults.hpp"
#include "mark.hpp"
#include "messages.hpp"
#include "program.hpp"
#include "scripted.hpp"
#include "summary.hpp"
#include <array>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <climits>
#include <csignal>
#include <cstdarg>
#include <dlfcn.h>
#include <fcntl.h>
#include <iostream>
#include <string>
#include <sys/socket.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace {
using namespace convolver::window;
using namespace convolver::window::test;

void anchor() {}

std::string folder() {
    return module_folder(reinterpret_cast<const void*>(&anchor));
}

void payloads() {
    require(read_number(number(0x01020304u)) == 0x01020304u && number(0x01020304u)[0] == '\4',
            "a number travels low byte first");
    require(!read_number("abc") && !read_number("abcde"), "a number of another length was read");
    require(read_flag(flag(true)) == true && read_flag(flag(false)) == false, "flag");
    require(!read_flag("") && !read_flag("\2") && !read_flag(std::string(2, '\0')),
            "a flag of another value or length was read");
    require(read_size(size({560, 220})) == Size{560, 220}, "size");
    require(!read_size(std::string(7, '\0')), "a size of another length was read");
}

void packets() {
    const std::string text = "/music/a \xc3\xa9.wav";
    require(read_packet(packet(Kind::load, text)) == Message{Kind::load, text},
            "packet round trip");
    require(read_packet(packet(Kind::shown, {})) == Message{Kind::shown, {}}, "empty payload");
    require(!read_packet("") && !read_packet("abc"), "a packet shorter than a kind was read");
    require(!read_packet(number(0)) && !read_packet(number(5)) && !read_packet(number(26)),
            "an unknown kind was read");
    const std::string most(most_payload, 'x');
    require(read_packet(packet(Kind::summary, most)).has_value(), "the longest payload");
    require(!read_packet(number(2) + most + "x"), "a packet over the limit was read");
    bool threw = false;
    try {
        static_cast<void>(packet(Kind::summary, most + "x"));
    } catch (const std::length_error&) {
        threw = true;
    }
    require(threw, "packet() made a packet over the limit");
}

void sockets() {
    std::array<int, 2> ends{};
    require(::socketpair(AF_UNIX, SOCK_SEQPACKET, 0, ends.data()) == 0, "socket pair");
    Message got;
    require(receive(ends[1], got) == Received::nothing, "nothing to read yet");
    require(send(ends[0], Kind::set_bypass, flag(true), Wait::never) == Sent::sent, "send");
    require(send(ends[0], Kind::summary, std::string(most_payload, 'r'), Wait::never) == Sent::sent,
            "send the longest payload");
    require(receive(ends[1], got) == Received::message &&
                got == Message{Kind::set_bypass, flag(true)},
            "the first message arrives whole and alone");
    require(receive(ends[1], got) == Received::message && got.kind == Kind::summary &&
                got.payload.size() == most_payload,
            "the longest payload arrives whole");
    require(send(ends[0], Kind::summary, std::string(most_payload + 1, 'r'), Wait::never) ==
                Sent::gone,
            "a payload over the limit was sent");
    // A peer that does not read: sending stops without waiting, and says
    // that there is no room, not that the peer has gone.
    std::size_t queued = 0;
    Sent sent = Sent::sent;
    while ((sent = send(ends[0], Kind::summary, std::string(most_payload, 'r'), Wait::never)) ==
           Sent::sent)
        require(++queued < 10000, "sending to a peer that does not read never stopped");
    require(queued > 0 && sent == Sent::no_room,
            "a full socket was not told apart from a gone peer");
    // What read_packet() refuses ends the conversation.
    std::array<int, 2> bad{};
    require(::socketpair(AF_UNIX, SOCK_SEQPACKET, 0, bad.data()) == 0, "socket pair");
    require(::write(bad[0], "ab", 2) == 2, "write a short packet");
    require(receive(bad[1], got) == Received::unreadable, "a short packet was accepted");
    const std::string long_packet = number(2) + std::string(most_payload + 1, 'x');
    require(::write(bad[0], long_packet.data(), long_packet.size()) ==
                static_cast<ssize_t>(long_packet.size()),
            "write a long packet");
    require(receive(bad[1], got) == Received::unreadable, "a packet over the limit was accepted");
    // The other side gone: reading ends, sending fails, and no signal.
    ::close(bad[0]);
    require(receive(bad[1], got) == Received::ended, "reading from a closed peer");
    require(send(bad[1], Kind::shown, {}, Wait::never) == Sent::gone, "sending to a closed peer");
    require(send(bad[1], Kind::shown, {}, Wait::for_room) == Sent::gone,
            "sending to a closed peer, waiting");
    ::close(bad[1]);
    ::close(ends[0]);
    ::close(ends[1]);
}

void faces() {
    const std::string here = folder();
    require(!here.empty(), "the test's own folder");
    const std::string scripted = here + "/convolver-window-scripted";
    const std::string second = here + "/convolver-window-second";
    using Found = std::vector<std::string>;
    ::setenv("CONVOLVER_WINDOW_FACE", "scripted", 1);
    require(face_programs(here) == Found{scripted}, "the named face");
    for (const char* name :
         {"../scripted", "Scripted", "scripted ", "nosuchface", "/bin/sh", ","}) {
        ::setenv("CONVOLVER_WINDOW_FACE", name, 1);
        require(face_programs(here).empty(), std::string("a face was found for ") + name);
    }
    // Several, in the order named; one that is not there, not plain or
    // named twice is left out.
    ::setenv("CONVOLVER_WINDOW_FACE", "second,scripted", 1);
    require(face_programs(here) == Found({second, scripted}), "the named faces, in their order");
    ::setenv("CONVOLVER_WINDOW_FACE", "scripted,nosuchface,../second,,second,scripted", 1);
    require(face_programs(here) == Found({scripted, second}), "only the faces that are there");
    ::setenv("CONVOLVER_WINDOW_FACE", "scripted", 1);
    require(face_programs("").empty() && face_programs("/nonexistent").empty(),
            "a program was found in no folder");
}

std::string program_path() {
    return folder() + "/convolver-window-scripted";
}

// The process a record's start line belongs to is not named there, so the
// tests that need the number ask the program for it through a file.
void starts_and_stops() {
    std::string error;
    require(!Program::start("/nonexistent/convolver-window-qt6", 1, error) &&
                error.find("could not start /nonexistent/convolver-window-qt6: ") == 0 &&
                error.find("No such file") != std::string::npos,
            "a missing program: " + error);

    // An open file of the host's that is not close-on-exec must not reach
    // the program: it gets the three standard descriptors and its socket.
    const int leak = ::open("/dev/null", O_RDONLY);
    require(leak >= 0, "open a file to leak");
    {
        Scripted script("hello\nexpect hello\nshown\nexpect summary\n");
        auto program = Program::start(program_path(), 0x1234abcd, error);
        require(program != nullptr, "start: " + error);
        script.wait_for("start ");
        require(script.last("start ") == "start --parent 305441741 --socket 3 open: 0 1 2 3",
                "the program's arguments and open files: " + script.last("start "));
        Message got;
        script.wait([&] { return program->receive(got) == Received::message; }, "hello");
        require(got == Message{Kind::hello, number(protocol_version)}, "hello from the program");
        require(program->send(Kind::hello, number(protocol_version)) == Sent::sent,
                "hello to the program");
        script.wait([&] { return program->receive(got) == Received::message; }, "shown");
        require(got == Message{Kind::shown, size({560, 620})}, "shown");
        Summary shown;
        shown.request = 7;
        shown.bypass = true;
        shown.status = "Active";
        shown.filter = "room.wav";
        require(program->send(Kind::summary, summary(shown)) == Sent::sent, "send a summary");
        script.wait_for("summary Active|room.wav||| bypass=1 request=7");
        // Reading to its script's end, it ends by itself when the socket
        // closes, or is ended if a busy machine keeps it past the grace.
        const std::string how = program->stop();
        require(how == "exited with status 0" || how == "was stopped", how);
        require(program->socket() == -1 && program->send(Kind::shown, {}) == Sent::gone &&
                    program->receive(got) == Received::ended,
                "a stopped program still has a socket");
        require(program->stop() == how && program->collected(), "a second stop");
    }
    ::close(leak);

    // A program that ends when its socket closes is given the time to, and
    // is not killed. (Three tries: a busy machine may keep one past the
    // grace.)
    {
        std::string how;
        for (int tries = 0; tries < 3 && how != "exited with status 0"; ++tries) {
            Scripted script("hello\nleave\n");
            auto program = Program::start(program_path(), 1, error);
            require(program != nullptr, error);
            script.wait_for("leave");
            const auto before = std::chrono::steady_clock::now();
            how = program->stop();
            require(std::chrono::steady_clock::now() - before < most_stop,
                    "the stop took too long");
        }
        require(how == "exited with status 0", "a program that ends by itself " + how);
    }

    // How a program that ends by itself is described.
    {
        Scripted script("exit 3\n");
        auto program = Program::start(program_path(), 1, error);
        require(program != nullptr, error);
        Message got;
        script.wait([&] { return program->receive(got) == Received::ended; }, "the exit");
        script.wait_for("exit 3");
        // The socket closes as the process ends, a moment before it can be
        // collected: stop() still says how it ended.
        require(program->stop() == "exited with status 3", program->stop());
    }
    {
        Scripted script("die\n");
        auto program = Program::start(program_path(), 1, error);
        require(program != nullptr, error);
        Message got;
        script.wait([&] { return program->receive(got) == Received::ended; }, "the signal");
        require(program->stop() == "was ended by signal 15 (Terminated)", program->stop());
    }
    // A program that never reads and never exits: sending gives up, and
    // closing still ends it at once.
    {
        Scripted script("ignore\n");
        auto program = Program::start(program_path(), 1, error);
        require(program != nullptr, error);
        script.wait_for("ignore");
        std::size_t queued = 0;
        while (program->send(Kind::summary, std::string(most_payload, 'r')) == Sent::sent)
            require(++queued < 10000, "sending to a stuck program never stopped");
        const auto before = std::chrono::steady_clock::now();
        require(program->stop() == "was stopped", program->stop());
        require(std::chrono::steady_clock::now() - before < std::chrono::seconds(2),
                "stopping a stuck program took too long");
    }
}

// Children of a process, running or waiting to be collected.
std::vector<std::string> children(pid_t of = ::getpid()) {
    std::vector<std::string> found;
    for (const auto& entry : std::filesystem::directory_iterator("/proc")) {
        const std::string name = entry.path().filename();
        if (name.find_first_not_of("0123456789") != std::string::npos)
            continue;
        std::ifstream status(entry.path() / "status");
        std::string line, parent;
        while (std::getline(status, line))
            if (line.starts_with("PPid:"))
                parent = line.substr(5);
        if (!parent.empty() && std::stol(parent) == of)
            found.push_back(name);
    }
    return found;
}

// A refused attachment gives the test no PID to release. The scripted
// program must collect its helper before it reports the refusal.
void refused_attachment() {
    Scripted script("held refused\nignore\n");
    std::string error;
    auto program = Program::start(program_path(), 1, error);
    require(program != nullptr, error);
    script.wait_for("ignore");
    require(!script.last("not-held ").empty(), "the scripted attachment was not refused");
    const auto running = children();
    require(running.size() == 1, "expected only the scripted window program");
    require(children(static_cast<pid_t>(std::stol(running.front()))).empty(),
            "a refused attachment left a helper running or uncollected");
}

// A program that something else holds after it is killed, as a debugger
// attached to it does: stop() gives the host's thread back within its limit
// and says what happened, and the program is collected once it can be,
// with no window open and nothing more asked.
void held_by_another() {
    Scripted script("hello\nheld\nignore\n");
    std::string error;
    auto program = Program::start(program_path(), 1, error);
    require(program != nullptr, error);
    script.wait_for("ignore");
    const std::string held = script.last("held ");
    if (held.empty()) {
        // A system that lets no process attach to another (a container's
        // rules, or Yama's): the case cannot be made here.
        std::cerr << "window tests: the held program was not tested: " << script.last("not-held ")
                  << '\n';
        return;
    }
    const auto holder = static_cast<pid_t>(std::stol(held.substr(5)));
    const auto before = std::chrono::steady_clock::now();
    const std::string how = program->stop();
    const auto took = std::chrono::steady_clock::now() - before;
    ::kill(holder, SIGKILL); // Before any check can fail: it is not this test's child to collect.
    require(!program->collected() && program->awaited() &&
                how.starts_with("was stopped, but cannot be collected yet"),
            how);
    require(took < most_stop + std::chrono::seconds(1), "stopping a held program took too long");
    program.reset();
    // Nothing more is asked of the plug-in's side (the last window has
    // closed): it collects the program by itself once the holder lets go.
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    for (auto left = children(); !left.empty(); left = children()) {
        require(std::chrono::steady_clock::now() < until,
                "the held program was never collected: process " + left.front());
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    require(Program::collect() == 0, "a collected program is still listed");
}

// What the kernel says of a program is taken for an ending only when it is
// one. (jrp's review of 24 December 2026: an interrupted wait was taken for
// "the host collected it", and the program was left running; a program the
// host had already collected was later waited for and signalled by its
// number, which may be another process's by then.)
void kernel_answers() {
    std::string error;
    const auto stay = [&](const char* commands) {
        auto script = std::make_unique<Scripted>(commands);
        auto program = Program::start(program_path(), 1, error);
        require(program != nullptr, error);
        script->wait_for(std::string(commands).find("ignore") != std::string::npos ? "ignore"
                                                                                   : "leave");
        return std::pair(std::move(script), std::move(program));
    };
    // This process's one child now, collected here: how it ended.
    const auto collect_one = [] {
        const auto left = children();
        require(left.size() == 1, std::to_string(left.size()) + " children, not one");
        siginfo_t info{};
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (::waitid(P_PID, static_cast<id_t>(std::stol(left.front())), &info,
                        WEXITED | WNOHANG) == 0 &&
               info.si_pid == 0) {
            require(std::chrono::steady_clock::now() < until, "the child never ended");
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return info;
    };

    // Interrupted waits are asked again: a program that ends by itself is
    // collected, and one that does not is still stopped.
    {
        auto [script, program] = stay("hello\nleave\n");
        faults::wait_fails(EINTR, 3);
        const std::string how = program->stop();
        require((how == "exited with status 0" || how == "was stopped") && program->collected(),
                "a program that ends by itself, with waits interrupted: " + how);
        require(children().empty(), "it was left uncollected after interrupted waits");
    }
    {
        auto [script, program] = stay("ignore\n");
        faults::wait_fails(EINTR, 5);
        const std::string how = program->stop();
        require(how == "was stopped" && program->collected(),
                "a stuck program, with waits interrupted: " + how);
        require(children().empty(), "it was left running after interrupted waits");
    }
    // Waits interrupted for longer than a stop may take: the program is
    // stopped and left to be collected, and looking again while the waits
    // are still interrupted keeps it listed until it has been.
    {
        auto [script, program] = stay("ignore\n");
        faults::wait_fails(EINTR);
        const std::string how = program->stop();
        require(!program->collected() && program->awaited() &&
                    how.starts_with("was stopped, but cannot be collected"),
                "a stuck program, with every wait interrupted: " + how);
        require(Program::collect() == 1 && children().size() == 1,
                "an uncollected program was dropped at an interrupted wait");
        faults::wait_fails(0, 0);
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!children().empty()) {
            require(std::chrono::steady_clock::now() < until, "it was never collected");
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        require(Program::collect() == 0, "a collected program is still listed");
    }
    // A wait the kernel refuses for another reason is no ending either: the
    // program is stopped by its handle, and the answer says what was
    // refused. Nothing could collect it by that handle, so it is not kept.
    {
        auto [script, program] = stay("ignore\n");
        faults::wait_fails(EINVAL);
        const std::string how = program->stop();
        faults::wait_fails(0, 0);
        require(!program->collected() && !program->awaited() &&
                    how == "was stopped, and could not be collected (Invalid argument)",
                "a stuck program, with every wait refused: " + how);
        require(Program::collect() == 0, "a program that cannot be collected was listed");
        const siginfo_t ended = collect_one();
        require(ended.si_code == CLD_KILLED && ended.si_status == SIGKILL,
                "it was not stopped when its waits were refused");
    }
    // The host collected the program (here the test does, as a host that
    // waits for all of its children would).
    {
        auto [script, program] = stay("hello\nleave\n");
        ::shutdown(program->socket(), SHUT_RDWR); // It ends as when its socket closes.
        require(collect_one().si_code == CLD_EXITED, "the program did not end by itself");
        const std::string how = program->stop();
        require(how == "ended, and the host collected it" && program->collected(), how);
    }
    // The host had collected it before a handle on it could be opened: its
    // number is not used again. The program stands in for whatever has the
    // number by then, another child of the host's included: it is neither
    // waited for nor stopped.
    {
        faults::handle_error = ESRCH;
        auto [script, program] = stay("ignore\n");
        const int waits = faults::waits;
        const std::string how = program->stop();
        require(how == "ended, and the host collected it" && program->collected(), how);
        require(faults::waits == waits, "a stop with nothing to wait for waited");
        std::this_thread::sleep_for(stop_grace * 2);
        const auto left = children();
        siginfo_t info{};
        require(left.size() == 1 &&
                    ::waitid(P_PID, static_cast<id_t>(std::stol(left.front())), &info,
                             WEXITED | WNOHANG | WNOWAIT) == 0 &&
                    info.si_pid == 0,
                "a process that only has the program's old number was stopped or collected");
        ::kill(static_cast<pid_t>(std::stol(left.front())), SIGKILL);
        collect_one();
    }
    // Where the kernel gives no handle at all, the number is used.
    {
        faults::handle_error = ENOSYS;
        auto [script, program] = stay("ignore\n");
        const std::string how = program->stop();
        require(how == "was stopped" && program->collected(), "stopped by its number: " + how);
        require(children().empty(), "stopped by its number, it was left");
    }
    {
        faults::handle_error = EMFILE;
        auto [script, program] = stay("hello\nleave\n");
        const std::string how = program->stop();
        require((how == "exited with status 0" || how == "was stopped") && program->collected(),
                "collected by its number: " + how);
        require(children().empty(), "collected by its number, it was left");
    }
}

// A face's end of the socket does not pass to the processes its toolkit
// starts: one of those would otherwise keep the plug-in from seeing the
// program end.
void session_socket() {
    std::array<int, 2> ends{-1, -1};
    require(::socketpair(AF_UNIX, SOCK_SEQPACKET, 0, ends.data()) == 0, "socket pair");
    require((::fcntl(ends[1], F_GETFD) & FD_CLOEXEC) == 0, "the test's socket is close-on-exec");
    {
        const Session session(ends[1]);
        require((::fcntl(ends[1], F_GETFD) & FD_CLOEXEC) != 0,
                "the program's socket would pass to its own child processes");
        Message got;
        require(receive(ends[0], got) == Received::message &&
                    got == Message{Kind::hello, number(protocol_version)},
                "the session's hello");
    }
    ::close(ends[0]);
    ::close(ends[1]);
}

// A summary always fits one message, whatever its texts, and keeps the
// start of each: what plays, what was refused, why and the fix arrive.
void summaries() {
    Summary s;
    s.request = 0x0102030405060708u;
    s.bypass = true;
    s.filter = "room “one”.wav";
    s.description = "2 in → 2 out";
    s.status = "Active";
    s.status_help = "help";
    s.mark = Mark::empty;
    s.tone = Tone::warning;
    s.headline = "Problem: Could not load “a.wav”.";
    s.plays = "Still playing “b.wav”.";
    s.reason = "why";
    s.fix = "Fix it";
    s.cause = "because";
    s.note = "note";
    s.bypass_help = "bypass";
    s.gain = {"Gain", " dB",   "",      "",     "",    437'500,          false,
              "-6",   "-6 dB", "slide", "type", "why", "room for a note"};
    s.mix = {"Mix", "% wet",    "Dry",   "Wet",  "", whole, true,
             "100", "100% wet", "slide", "type", "", "room"};
    s.width = {"Width", "%",    "Mono",  "Wide", "As recorded",      700'000, true,
               "140",   "140%", "slide", "type", "off for this one", "room"};
    s.match_loudness = {"Match loudness", "matches", true, "takes off 3.0 dB first", "room"};
    s.report_filter_delay = {"Report filter's delay", "reports", false, "why not", "room"};
    s.gain_mode = {"Gain mode", "modes", {"Manual", "Estimated", "Clip-safe"}, 2, "a note", "room"};
    s.latency = {"Latency", "latencies", {"Lowest", "Balanced"}, 1, "Adds 5.3 ms", "room"};
    s.speakers = {"Speakers", "Out 2: muted", "Out 2: muted, whole", "room", "Reset", "resets",
                  true,       "Never",        "never helps",         true,   "Yes",   "Cancel",
                  0x01020304u};
    s.compared = {true,
                  "Which?",
                  {{{true, false, "✓ Playing A", "matched", "helps", "Playing A", "actA"},
                    {false, true, "Play B", "0.0 dB", "helps B", "B", "actB"}}},
                  {"Match levels", "levels help", true, true, true, "tick", "untick"},
                  {"Match timing", "timing help", true, false, false, "on", "off"}};
    using Does = FilterItem::Does;
    s.filter_menu = {"menu",
                     "menu help",
                     {{Does::choose, "Choose File…", "", true, false, false, ""},
                      {Does::beside, "Compare…", "adds", true, false, true, "a"},
                      {Does::name, "Rename A…", "names", true, false, false, std::string("\0b", 2)},
                      {Does::act, "Mark", "marks", false, true, false, "c"}},
                     "Compare",
                     "Name for A:",
                     "one.wav",
                     "Leave it",
                     "Rename",
                     "Cancel"};
    s.said = "Loaded room “one”.wav";
    s.said_count = 7;
    s.refused = 3;
    s.since = 0x0807060504030201u;
    require(read_summary(summary(s)) == s, "a summary does not come back as it went");
    require(!read_summary(summary(s).substr(0, 20)) && !read_summary(summary(s) + "x") &&
                !read_summary(""),
            "bytes that are not a summary were read as one");
    // Every text far over its limit, in three-byte characters.
    std::string huge;
    for (int i = 0; i < 100000; ++i)
        huge += "“";
    Summary big = s;
    for (std::string* text :
         {&big.filter, &big.description, &big.status, &big.status_help, &big.headline, &big.plays,
          &big.reason, &big.fix, &big.cause, &big.note, &big.bypass_help, &big.said})
        *text = *text + huge;
    for (TickBox* box : {&big.match_loudness, &big.report_filter_delay})
        for (std::string* text : {&box->name, &box->help, &box->note, &box->note_room})
            *text = *text + huge;
    for (Slider* slider : {&big.gain, &big.mix, &big.width})
        for (std::string* text :
             {&slider->name, &slider->unit, &slider->low, &slider->high, &slider->middle,
              &slider->text, &slider->spoken, &slider->slider_help, &slider->box_help,
              &slider->note, &slider->note_room})
            *text = *text + huge;
    for (Menu* menu : {&big.gain_mode, &big.latency}) {
        for (std::string* text : {&menu->name, &menu->help, &menu->note, &menu->note_room})
            *text = *text + huge;
        // More entries than a menu may have, each too long, with the last chosen.
        menu->entries.assign(most_entries + 5, "entry " + huge);
        menu->chosen = most_entries + 4;
    }
    for (std::string* text :
         {&big.speakers.name, &big.speakers.text, &big.speakers.whole, &big.speakers.text_room,
          &big.speakers.reset, &big.speakers.reset_help, &big.speakers.box, &big.speakers.box_help,
          &big.speakers.yes, &big.speakers.no})
        *text = *text + huge;
    for (ComparedSide& side : big.compared.sides)
        for (std::string* text : {&side.title, &side.detail, &side.help, &side.spoken, &side.act})
            *text = *text + huge;
    for (ComparedBox* box : {&big.compared.levels, &big.compared.timing})
        for (std::string* text : {&box->name, &box->help, &box->tick, &box->untick})
            *text = *text + huge;
    FilterMenu& menu = big.filter_menu;
    for (std::string* text : {&big.compared.question, &menu.name, &menu.help, &menu.beside_title,
                              &menu.asks, &menu.now, &menu.asks_help, &menu.yes, &menu.no})
        *text = *text + huge;
    menu.items.assign(most_items + 3,
                      {Does::act, "item " + huge, huge, true, true, true, "act" + huge});
    big.gain.position = whole + 1;
    const std::string bytes = summary(big);
    require(bytes.size() <= most_payload, "a summary can be longer than one message holds");
    const auto back = read_summary(bytes);
    require(back && back->request == s.request && back->bypass, "a clipped summary cannot be read");
    require(back->gain.position == whole && back->gain.text.starts_with("-6") &&
                back->gain.text.size() <= most_short && back->gain.note.starts_with("why") &&
                back->gain.note.size() <= most_name && back->mix.high.starts_with("Wet"),
            "a slider's clipped texts or its position");
    require(back->width.position == 700'000 && back->width.middle.starts_with("As recorded") &&
                back->width.middle.size() <= most_short && back->match_loudness.ticked &&
                back->match_loudness.note.starts_with("takes off") &&
                back->match_loudness.note.size() <= most_name &&
                !back->report_filter_delay.ticked &&
                back->report_filter_delay.name.size() <= most_short,
            "Width's and the tick boxes' clipped texts");
    require(back->latency.entries.size() == most_entries &&
                back->latency.chosen == most_entries - 1 &&
                back->latency.entries[0].starts_with("entry ") &&
                back->latency.entries[0].size() <= most_short &&
                back->gain_mode.note.starts_with("a note") && back->said.starts_with("Loaded") &&
                back->said.size() <= most_name && back->said_count == 7 && back->refused == 3,
            "a menu's entries, or what is said and counted");
    require(back->speakers.text.starts_with("Out 2: muted") &&
                back->speakers.text.size() <= most_name && back->speakers.yes.starts_with("Yes") &&
                back->speakers.yes.size() <= most_short &&
                back->speakers.no.starts_with("Cancel") && back->speakers.resets &&
                back->speakers.ticked && back->speakers.asks == 0x01020304u,
            "the speakers' clipped texts");
    require(back->compared.sides[1].title.starts_with("Play B") &&
                back->compared.sides[1].spoken.size() <= most_name &&
                back->compared.sides[1].act.size() <= most_act && back->compared.timing.shown &&
                !back->compared.timing.enabled && back->filter_menu.items.size() == most_items &&
                back->filter_menu.items.back().title.starts_with("item ") &&
                back->filter_menu.items.back().title.size() <= most_name &&
                back->filter_menu.no.starts_with("Cancel"),
            "the comparison's and the filter menu's clipped texts");
    // An item that does what there is not.
    {
        Summary odd = s;
        odd.filter_menu.items[0].does = static_cast<Does>(4);
        require(!read_summary(summary(odd)), "an item of an unknown kind was read");
    }
    for (const Act& a : {Act{std::string("a\0b", 3), ""}, Act{"a", "Night “1”"}})
        require(read_act(act(a)) == a, "an act does not come back as it went");
    require(!read_act("") && !read_act(act({"", "name"})) && !read_act(act({"a", "n"}) + "x") &&
                !read_act(act({"a", "n"}).substr(0, 9)),
            "bytes that are not an act were read as one");
    // A symbol and a colour there are not.
    for (const std::size_t at : {std::size_t{9}, std::size_t{10}}) {
        std::string odd = summary(s);
        ++odd[at];
        require(!read_summary(odd), "an unknown symbol or colour of the status was read");
    }
    // A chosen entry the menu does not have, and a position past the end.
    {
        Summary odd = s;
        odd.latency.chosen = 2;
        const auto sent = read_summary(summary(odd));
        require(sent && sent->latency.chosen == 1, "a chosen entry past the menu's last was sent");
        std::string beyond = summary(s);
        const std::string sound = summary(s);
        // The first slider's position follows the eleven texts of the top line.
        std::size_t at = 11;
        for (int text = 0; text < 11; ++text)
            at += 4 + (static_cast<std::size_t>(static_cast<unsigned char>(sound[at])) |
                       (static_cast<std::size_t>(static_cast<unsigned char>(sound[at + 1])) << 8));
        beyond[at + 3] = '\x7f';
        require(!read_summary(beyond), "a slider's position past its end was read");
    }
    require(back->plays.starts_with("Still playing “b.wav”.") && back->fix.starts_with("Fix it") &&
                back->headline.starts_with(s.headline) && back->filter.starts_with(s.filter),
            "a clipped text lost its start");
    require(back->plays.size() <= most_text && back->plays.ends_with("…") &&
                back->filter.size() <= most_name && back->filter.ends_with("…"),
            "a clipped text is over its limit or does not say it was cut");
    // Cut between characters, never inside one.
    require(clipped("a“b", 4) == "a…" && clipped("abcdef", 6) == "abcdef" &&
                clipped("abcdefg", 6) == "abc…" && clipped("“", 2).empty(),
            "clipped()");
    const auto asked = read_request(request(9, "/a/b.wav"));
    require(asked && asked->number == 9 && asked->what == "/a/b.wav" && !read_request("short"),
            "a request's number and what it asks");
    // What the user did to a setting: each action comes back, and a
    // slider's action on a menu, a menu's on a slider, a position past the
    // end, a setting or action there is not, and a text too long do not.
    using Action = Edit::Action;
    for (const Edit& e :
         {Edit{Setting::gain, Action::begin, 0, 0, ""},
          Edit{Setting::gain, Action::move, whole, 0, ""},
          Edit{Setting::mix, Action::move, 1, 0, ""}, Edit{Setting::mix, Action::end, 0, 0, ""},
          Edit{Setting::gain, Action::reset, 0, 0, ""},
          Edit{Setting::latency, Action::choose, 0, 3, ""},
          Edit{Setting::gain_mode, Action::choose, 0, 0, ""},
          Edit{Setting::mix, Action::typed, 0, 0, "-6,5 dB"},
          Edit{Setting::gain, Action::typed, 0, 0, ""},
          Edit{Setting::width, Action::move, 1, 0, ""},
          Edit{Setting::match_loudness, Action::tick, 0, 0, ""},
          Edit{Setting::report_filter_delay, Action::untick, 0, 0, ""}})
        require(read_edit(edit(e)) == e, "an edit does not come back as it went");
    for (const Edit& e : {Edit{Setting::latency, Action::begin, 0, 0, ""},
                          Edit{Setting::gain_mode, Action::move, 5, 0, ""},
                          Edit{Setting::latency, Action::typed, 0, 0, "1"},
                          Edit{Setting::gain, Action::choose, 0, 1, ""},
                          Edit{Setting::gain, Action::move, whole + 1, 0, ""},
                          Edit{Setting::mix, Action::typed, 0, 0, std::string(most_short + 1, '1')},
                          Edit{Setting::width, Action::tick, 0, 0, ""},
                          Edit{Setting::latency, Action::untick, 0, 0, ""},
                          Edit{Setting::match_loudness, Action::begin, 0, 0, ""},
                          Edit{Setting::match_loudness, Action::choose, 0, 1, ""},
                          Edit{Setting::report_filter_delay, Action::typed, 0, 0, "1"},
                          Edit{static_cast<Setting>(setting_count), Action::begin, 0, 0, ""},
                          Edit{Setting::gain, static_cast<Action>(0), 0, 0, ""},
                          Edit{Setting::gain, static_cast<Action>(9), 0, 0, ""}})
        require(!read_edit(edit(e)), "bytes that are not an edit were read as one");
    require(!read_edit("") && !read_edit("\1") &&
                !read_edit(edit({Setting::gain, Action::begin, 0, 0, ""}) + "x") &&
                !read_edit(edit({Setting::gain, Action::move, 1, 0, ""}) + "x") &&
                !read_edit(edit({Setting::latency, Action::choose, 0, 1, ""}).substr(0, 4)),
            "an edit of the wrong length was read");
    using What = Press::What;
    for (const Press& p : {Press{What::reset, 0}, Press{What::tick, 1}, Press{What::untick, 2},
                           Press{What::yes, 0x01020304u}, Press{What::no, 5}})
        require(read_press(press(p)) == p, "a press does not come back as it went");
    for (const auto what : {0, 6, 255})
        require(!read_press(press({static_cast<What>(what), 0})), "a press there is not was read");
    require(!read_press("") && !read_press(press({What::yes, 1}) + "x") &&
                !read_press(press({What::yes, 1}).substr(0, 4)),
            "a press of the wrong length was read");
}

// The plug-in's report reaches the window with the symbol and the colour the
// window model has for its status, beside the word.
void statuses() {
    using convolver::HostStatus;
    const struct {
        const char* word;
        HostStatus status;
        Mark mark;
        Tone tone;
    } all[] = {
        {"Active", HostStatus::active, Mark::active, Tone::positive},
        {"Load failed", HostStatus::load_failed, Mark::failed, Tone::failure},
        {"Waiting for host", HostStatus::unchecked, Mark::waiting, Tone::plain},
        {"Mismatch", HostStatus::mismatch, Mark::waiting, Tone::warning},
        {"Audio fault", HostStatus::fault, Mark::fault, Tone::warning},
        {"Silent", HostStatus::silent, Mark::fault, Tone::warning},
        {"Bypassed", HostStatus::bypassed, Mark::bypassed, Tone::plain},
        {"No filter", HostStatus::no_filter, Mark::empty, Tone::plain},
    };
    convolver::HostReport report;
    for (const auto& one : all) {
        report.status.status = one.status;
        const Summary s = summary_of(&report, {}, false);
        require(s.status == one.word && s.mark == one.mark && s.tone == one.tone,
                std::string("the symbol or colour of ") + one.word + ", shown as " + s.status);
    }
    report.status.status = HostStatus::active;
    report.problem = "The filter plays as silence.";
    const Summary warned = summary_of(&report, {}, false);
    require(warned.status == "Active" && warned.mark == Mark::fault && warned.tone == Tone::warning,
            "Active with a problem of its own is not shown as a warning");
    const Summary none = summary_of(nullptr, {}, false);
    require(none.mark == Mark::none && none.tone == Tone::plain, "a symbol without a report");
}

// The status's symbols: one for each status, inside their square, and
// coloured so that each can be told from the window's background on any
// theme's.
void marks() {
    require(mark_shape(Mark::none).empty(), "a symbol where the status has none");
    for (const Mark mark :
         {Mark::active, Mark::failed, Mark::waiting, Mark::fault, Mark::bypassed, Mark::empty}) {
        const MarkShape shape = mark_shape(mark);
        require(!shape.empty() && shape.circle + (shape.filled ? 0 : mark_line / 2) <= 0.5,
                "a status without a symbol, or one larger than its square");
        auto lines = shape.strokes;
        lines.push_back(shape.corners);
        for (const auto& line : lines)
            for (const Point& point : line)
                require(point.x >= 0 && point.x <= 1 && point.y >= 0 && point.y <= 1,
                        "a symbol goes outside its square");
    }
    const auto grey = [](double part) { return Colour{part, part, part}; };
    const Colour black = grey(0), white = grey(1);
    require(std::abs(contrast(black, white) - 21) < 1e-9 && contrast(white, white) == 1,
            "contrast()");
    const Tone tones[] = {Tone::plain, Tone::positive, Tone::failure, Tone::warning};
    for (int step = 0; step <= 100; ++step) {
        const Colour background = grey(step / 100.0);
        for (const Colour& text : {black, white, grey(0.2), grey(0.9)})
            for (const Tone tone : tones) {
                const Colour colour = mark_colour(tone, text, background);
                require(contrast(colour, background) >=
                            std::min(least_contrast, contrast(text, background)) - 1e-9,
                        "a symbol's colour stands out less than the text on a background of " +
                            std::to_string(step) + "%");
            }
    }
    // Light and dark as GTK's and Qt's own themes have them: the colours
    // are still green, red and orange.
    for (const auto& [text, background] :
         {std::pair{grey(0.18), Colour{0.965, 0.961, 0.957}}, std::pair{black, grey(0.937)},
          std::pair{Colour{0.93, 0.93, 0.93}, grey(0.208)}, std::pair{white, grey(0.118)}}) {
        const Colour good = mark_colour(Tone::positive, text, background);
        const Colour bad = mark_colour(Tone::failure, text, background);
        const Colour warns = mark_colour(Tone::warning, text, background);
        const Colour plain = mark_colour(Tone::plain, text, background);
        require(good.green > good.red + 0.2 && good.green > good.blue + 0.2, "Active is not green");
        require(bad.red > bad.green + 0.3 && bad.red > bad.blue + 0.3, "Load failed is not red");
        require(warns.red > warns.green + 0.2 && warns.green > warns.blue + 0.1,
                "a warning is not orange");
        require(std::abs(plain.red - plain.blue) < 0.05, "a plain status has a colour");
    }
}

// The program's side: a file choice carries the request number its dialog
// opened under, and a dialog whose project has been replaced is over.
// What a program said before it ended is read, also when it ended with
// something of the plug-in's unread: Linux then reports a reset first, and
// the messages sent ahead of the closing (why no window can be shown) come
// after it.
void reads_past_a_reset() {
    std::array<int, 2> ends{-1, -1};
    require(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK, 0, ends.data()) == 0, "pair");
    Summary unread;
    unread.filter = "unread.wav";
    require(send(ends[0], Kind::summary, summary(unread), Wait::never) == Sent::sent &&
                send(ends[1], Kind::failed, "no X11 display", Wait::never) == Sent::sent,
            "the two messages");
    ::close(ends[1]);
    Message got;
    require(receive(ends[0], got) == Received::message && got.kind == Kind::failed &&
                got.payload == "no X11 display",
            "what a program said before it ended with a message unread was lost");
    require(receive(ends[0], got) == Received::ended, "the end after it");
    ::close(ends[0]);
}

// The holder without an X server and without the X11 client library: each
// says why, and which of them is about the whole host. (With an X server:
// the tests of the view.)
void holder_without_x11() {
    const std::string missing = xcb_problem("libconvolver-no-such-library.so.1");
    require(missing.find("libconvolver-no-such-library.so.1 cannot be loaded") != std::string::npos,
            "a missing X11 client library was not named: " + missing);
    // A library that loads and is not libxcb.
    const std::string other = xcb_problem("libc.so.6");
    require(other.find("libc.so.6 has no xcb_connect") != std::string::npos,
            "a library without libxcb's functions was taken: " + other);
    require(xcb_problem("libxcb.so.1").empty(),
            "libxcb.so.1, which this test needs installed: " + xcb_problem("libxcb.so.1"));
    const char* had = std::getenv("DISPLAY");
    const std::string display = had ? had : "";
    ::unsetenv("DISPLAY");
    Holder::Problem problem;
    require(!Holder::make(1, problem) && problem.whole_host &&
                problem.why == "no X11 display: DISPLAY is not set",
            "a holder without DISPLAY: " + problem.why);
    ::setenv("DISPLAY", ":convolver-no-such-display", 1);
    problem = {};
    require(!Holder::make(1, problem) && !problem.whole_host &&
                problem.why == "cannot open the X11 display \":convolver-no-such-display\"",
            "a holder with a display that is not there: " + problem.why);
    if (had)
        ::setenv("DISPLAY", display.c_str(), 1);
    else
        ::unsetenv("DISPLAY");
}

// How the plug-in starts the program, and nothing else, is read.
// The program gets the host's environment without the two settings that
// tell the dynamic linker which libraries to load: they are for the host's
// own libraries, and would have the program load those in place of the
// system's.
void program_environment() {
    ::setenv("LD_LIBRARY_PATH", "/nonexistent/a-host's-own-libraries", 1);
    ::setenv("LD_PRELOAD", "/nonexistent/a-host's-preload.so", 1);
    ::setenv("CONVOLVER_TEST_KEPT", "kept", 1);
    std::string error;
    {
        Scripted script("environment LD_LIBRARY_PATH\nenvironment LD_PRELOAD\n"
                        "environment CONVOLVER_TEST_KEPT\nexit 0\n");
        auto program = Program::start(program_path(), 1, error);
        ::unsetenv("LD_LIBRARY_PATH");
        ::unsetenv("LD_PRELOAD");
        ::unsetenv("CONVOLVER_TEST_KEPT");
        require(program != nullptr, "start: " + error);
        script.wait_for("exit 0");
        require(script.count("environment LD_LIBRARY_PATH is not set") == 1 &&
                    script.count("environment LD_PRELOAD is not set") == 1,
                "the program was given the host's library settings: " +
                    script.last("environment LD_"));
        require(script.count("environment CONVOLVER_TEST_KEPT=kept") == 1,
                "the program was not given the rest of the host's environment");
        program->stop();
    }
}

void program_arguments() {
    const auto read = [](std::vector<const char*> words) {
        return arguments(static_cast<int>(words.size()), words.data());
    };
    const auto plain = read({"p", "--parent", "305441741", "--socket", "3"});
    require(plain && plain->parent == 305441741UL && plain->socket == 3,
            "the arguments of a start");
    require(!read({"p"}) && !read({"p", "--parent", "7"}) &&
                !read({"p", "--parent", "0", "--socket", "3"}) &&
                !read({"p", "--parent", "7", "--socket", "x"}) &&
                !read({"p", "--parent", "7", "--socket", "3", "--other"}) &&
                !read({"p", "--parent", "7", "--socket", "3", "--wait"}),
            "arguments the plug-in never gives were read");
}

void session_requests() {
    std::array<int, 2> ends{-1, -1};
    require(::socketpair(AF_UNIX, SOCK_SEQPACKET, 0, ends.data()) == 0, "socket pair");
    Session session(ends[1]);
    Message got;
    require(receive(ends[0], got) == Received::message && got.kind == Kind::hello, "hello");
    const auto tell = [&](std::uint64_t request_number, const std::string& filter,
                          bool bypass = false) {
        Summary s;
        s.request = request_number;
        s.filter = filter;
        s.bypass = bypass;
        s.fix = "Do this";
        s.cause = "That";
        require(send(ends[0], Kind::summary, summary(s), Wait::never) == Sent::sent, "summary");
    };
    require(send(ends[0], Kind::hello, number(protocol_version), Wait::never) == Sent::sent,
            "hello");
    tell(1, "a.wav");
    auto update = session.read();
    require(update.content && !update.choice_over && !update.ended &&
                session.shown().filter == "a.wav" &&
                session.shown().message == "Fix: Do this\nCause: That",
            "what the window shows of a summary: " + session.shown().message);
    // A dialog opened and answered under one summary.
    session.choosing();
    session.choose("/x/one.wav");
    require(receive(ends[0], got) == Received::message &&
                got == Message{Kind::load, request(1, "/x/one.wav")},
            "a choice does not carry its dialog's number");
    // A dialog open while the project is restored: it is over, and its
    // answer is not sent.
    session.choosing();
    tell(2, "restored.wav");
    update = session.read();
    require(update.choice_over && session.shown().filter == "restored.wav",
            "a dialog outlived the project it was opened for");
    session.choose("/x/late.wav");
    require(receive(ends[0], got) == Received::nothing, "a late choice was sent");
    // A cancelled dialog sends nothing, and the next dialog is a new one.
    session.choosing();
    session.choose({});
    require(receive(ends[0], got) == Received::nothing, "a cancelled dialog sent something");
    tell(3, "restored.wav");
    update = session.read();
    require(!update.choice_over, "a closed dialog was ended again");
    session.set_bypass(true);
    require(receive(ends[0], got) == Received::message &&
                got == Message{Kind::set_bypass, request(3, flag(true))},
            "Bypass does not carry the newest number");
    // The plug-in did not take that change (the project was restored after
    // it was made) and says what it has: the same as before the user's
    // change. The window shows the user's change, so what it shows has
    // changed, and the face is told to show the plug-in's value again.
    tell(4, "restored.wav");
    update = session.read();
    require(update.content && !session.shown().bypass,
            "a Bypass change the plug-in did not take stayed in the window (on)");
    // The other way round, from Bypass on.
    tell(5, "restored.wav", true);
    require(session.read().content && session.shown().bypass, "Bypass on from the plug-in");
    session.set_bypass(false);
    require(receive(ends[0], got) == Received::message &&
                got == Message{Kind::set_bypass, request(5, flag(false))},
            "Bypass off from the window");
    tell(6, "restored.wav", true);
    update = session.read();
    require(update.content && session.shown().bypass,
            "a Bypass change the plug-in did not take stayed in the window (off)");
    // A change the plug-in took leaves what the window shows as it is, and
    // a summary that changes nothing is not a change.
    session.set_bypass(false);
    require(receive(ends[0], got) == Received::message, "Bypass off again");
    tell(6, "restored.wav", false);
    update = session.read();
    require(!update.content && !session.shown().bypass,
            "a Bypass change the plug-in took was shown as a change");
    tell(6, "restored.wav", false);
    require(!session.read().content, "a summary that changes nothing was shown as a change");
    // A message only the program sends ends the conversation.
    require(send(ends[0], Kind::shown, size({1, 1}), Wait::never) == Sent::sent, "send");
    require(session.read().ended, "the program accepted a message only it sends");
    ::close(ends[0]);
    ::close(ends[1]);
}

// Nothing started above is left, running or waiting to be collected.
// VST3-13, the program's side of the playback settings: each thing the
// user does is one message under the newest request number; a slider the
// user holds keeps the user's position whatever the plug-in says of it,
// until it is let go or takes no more changes; a menu shows the user's
// choice until the plug-in answers; and a load's outcome and a refused
// text are passed to the face once each, not for what happened before
// the window opened.
void session_settings() {
    std::array<int, 2> ends{-1, -1};
    require(::socketpair(AF_UNIX, SOCK_SEQPACKET, 0, ends.data()) == 0, "socket pair");
    Session session(ends[1]);
    Message got;
    require(receive(ends[0], got) == Received::message && got.kind == Kind::hello, "hello");
    require(send(ends[0], Kind::hello, number(protocol_version), Wait::never) == Sent::sent,
            "hello");
    Summary s;
    s.request = 5;
    s.gain.position = 400'000;
    s.mix.position = whole;
    s.gain_mode.entries = {"Manual", "Estimated"};
    s.latency.entries = {"Lowest", "Balanced", "Highest"};
    s.said = "Loaded a.wav";
    s.said_count = 2;
    s.refused = 1;
    const auto tell = [&] {
        require(send(ends[0], Kind::summary, summary(s), Wait::never) == Sent::sent, "summary");
        return session.read();
    };
    const auto sent = [&](const Edit& e) {
        return receive(ends[0], got) == Received::message &&
               got == Message{Kind::edit, request(s.request, edit(e))};
    };
    using Action = Edit::Action;
    auto update = tell();
    require(update.content && !update.say && !update.refused &&
                session.shown().gain.position == 400'000,
            "the first summary was said, or sounded the bell");
    // A drag: held, moved, and the plug-in's own figure for it does not
    // move the slider under the user's hand.
    session.slider_held(Setting::gain);
    session.slider_moved(Setting::gain, 600'000);
    require(sent({Setting::gain, Action::begin, 0, 0, {}}) &&
                sent({Setting::gain, Action::move, 600'000, 0, {}}),
            "a held slider's begin and move");
    s.gain.position = 599'000;
    s.gain.text = "-1";
    update = tell();
    require(session.shown().gain.position == 600'000 && session.shown().gain.text == "-1",
            "a held slider left the user's position, or its box did not follow the plug-in");
    // Holding another slider lets go of the first: one edit at a time.
    session.slider_held(Setting::mix);
    require(sent({Setting::gain, Action::end, 0, 0, {}}) &&
                sent({Setting::mix, Action::begin, 0, 0, {}}),
            "a second hold did not end the first");
    update = tell();
    require(session.shown().gain.position == 599'000, "a slider let go kept the user's position");
    session.slider_released(Setting::mix);
    session.slider_released(Setting::mix);
    require(sent({Setting::mix, Action::end, 0, 0, {}}) &&
                receive(ends[0], got) == Received::nothing,
            "a release, once");
    // A menu shows the user's choice until the plug-in answers; an entry
    // it does not have is not sent.
    session.chosen(Setting::latency, 2);
    session.chosen(Setting::latency, 3);
    session.chosen(Setting::gain, 0);
    require(sent({Setting::latency, Action::choose, 0, 2, {}}) &&
                receive(ends[0], got) == Received::nothing && session.shown().latency.chosen == 2,
            "a menu's choice");
    update = tell();
    require(update.content && session.shown().latency.chosen == 0,
            "the plug-in's answer did not replace the user's choice");
    // So does a tick box; and a setting that is none has none.
    session.ticked(Setting::match_loudness, true);
    session.ticked(Setting::report_filter_delay, true);
    session.ticked(Setting::report_filter_delay, false);
    session.ticked(Setting::latency, true);
    require(sent({Setting::match_loudness, Action::tick, 0, 0, {}}) &&
                sent({Setting::report_filter_delay, Action::tick, 0, 0, {}}) &&
                sent({Setting::report_filter_delay, Action::untick, 0, 0, {}}) &&
                receive(ends[0], got) == Received::nothing &&
                session.shown().match_loudness.ticked &&
                !session.shown().report_filter_delay.ticked,
            "a box ticked and cleared");
    update = tell();
    require(update.content && !session.shown().match_loudness.ticked,
            "the plug-in's answer did not put the tick box back");
    session.slider_moved(Setting::width, 250'000);
    require(sent({Setting::width, Action::move, 250'000, 0, {}}) &&
                session.shown().width.position == 250'000,
            "Width's slider");
    // Part of a text could be another number, so one too long to send is none.
    session.entered(Setting::mix, std::string(127, ' ') + "50");
    require(sent({Setting::mix, Action::typed, 0, 0, {}}), "part of a long text was sent");
    tell();
    session.entered(Setting::mix, "25");
    session.slider_reset(Setting::gain);
    require(sent({Setting::mix, Action::typed, 0, 0, "25"}) &&
                sent({Setting::gain, Action::reset, 0, 0, {}}),
            "a typed value and a reset");
    // The answer to entered text is to be shown even when it says what
    // the window showed before (the box holds the user's text), once.
    update = tell();
    require(update.content, "the answer to entered text was not to be shown");
    update = tell();
    require(!update.content, "an unchanged summary was to be shown again");
    // A new request number with a slider held, for a reason other than a
    // restore (the plug-in has dealt with a file choice): the plug-in
    // still takes the drag, so the slider stays under the user's hand.
    // The drag keeps the number it began under.
    session.slider_held(Setting::mix);
    session.slider_moved(Setting::mix, 300'000);
    require(sent({Setting::mix, Action::begin, 0, 0, {}}) &&
                sent({Setting::mix, Action::move, 300'000, 0, {}}),
            "a held slider's begin and move, before a restore");
    const std::uint64_t began = s.request;
    const auto sent_under = [&](std::uint64_t number, const Edit& e) {
        return receive(ends[0], got) == Received::message &&
               got == Message{Kind::edit, request(number, edit(e))};
    };
    ++s.request;
    s.mix.position = 310'000;
    update = tell();
    require(session.shown().mix.position == 300'000,
            "a held slider left the user's hand at a new request number that was no restore");
    // A project restored with the slider held, which the plug-in says by
    // the number it takes changes from: the slider shows what the
    // restored project has, and what is left of the drag goes under the
    // number it began with, which the plug-in drops.
    ++s.request;
    s.since = s.request;
    s.mix.position = 700'000;
    update = tell();
    require(update.content && session.shown().mix.position == 700'000,
            "a slider held across a restore did not show the restored project's position");
    session.slider_moved(Setting::mix, 350'000);
    session.slider_released(Setting::mix);
    require(sent_under(began, {Setting::mix, Action::move, 350'000, 0, {}}) &&
                sent_under(began, {Setting::mix, Action::end, 0, 0, {}}),
            "the rest of a drag begun before a restore went under the restored project's "
            "request number");
    // A move made after that drag is a change to the restored project.
    session.slider_moved(Setting::mix, 360'000);
    require(sent({Setting::mix, Action::move, 360'000, 0, {}}),
            "a move after the drag did not go under the newest request number");
    update = tell();
    // A hold whose release never came (the host took the window away
    // under the pointer) is over at the next press under a newer number,
    // which begins a change of its own; a second press under the same
    // number is the same hold.
    session.slider_held(Setting::mix);
    session.slider_held(Setting::mix);
    require(sent({Setting::mix, Action::begin, 0, 0, {}}), "held, for a release that never comes");
    const std::uint64_t lost = s.request;
    ++s.request;
    update = tell();
    session.slider_held(Setting::mix);
    require(sent_under(lost, {Setting::mix, Action::end, 0, 0, {}}) &&
                sent({Setting::mix, Action::begin, 0, 0, {}}),
            "a press after a lost release did not begin a change under the newest number");
    session.slider_released(Setting::mix);
    require(sent({Setting::mix, Action::end, 0, 0, {}}) &&
                receive(ends[0], got) == Received::nothing,
            "the release of the hold that followed a lost one");
    update = tell();
    // A setting that takes no changes sends none, and a hold of it ends.
    session.slider_held(Setting::gain);
    require(sent({Setting::gain, Action::begin, 0, 0, {}}), "held again");
    s.gain.takes = false;
    s.gain.position = 100'000;
    update = tell();
    require(session.shown().gain.position == 100'000, "a slider that takes no changes was held");
    session.slider_moved(Setting::gain, 900'000);
    session.slider_released(Setting::gain);
    session.entered(Setting::gain, "3");
    session.slider_reset(Setting::gain);
    session.slider_held(Setting::gain);
    require(receive(ends[0], got) == Received::nothing, "a setting that takes no changes sent one");
    // What is said and the bell: once, when each count goes up.
    update = tell();
    require(!update.say && !update.refused, "an unchanged summary was said again");
    ++s.said_count;
    ++s.refused;
    update = tell();
    require(update.say && update.refused && session.shown().said == "Loaded a.wav",
            "a finished load or a refused text was not passed on");
    // EDGE-20: a press answers the question that is shown, and the box
    // shows the user's tick until the plug-in says what it has.
    s.speakers.ticked = true;
    s.speakers.asks = 3;
    update = tell();
    session.pressed(Press::What::untick);
    require(!session.shown().speakers.ticked, "the box did not show what the user did");
    session.pressed(Press::What::yes);
    for (const Press& p : {Press{Press::What::untick, 3}, Press{Press::What::yes, 3}})
        require(receive(ends[0], got) == Received::message &&
                    got == Message{Kind::press, request(s.request, press(p))},
                "a press under the newest request and question numbers");
    update = tell();
    require(update.content && session.shown().speakers.ticked,
            "the plug-in's answer did not put the box back");
    ::close(ends[0]);
    ::close(ends[1]);
}

// EDGE-4, the program's side: a side's button, a box and an item of the
// filter menu each send the act that the plug-in gave for it; a file to
// compare with is a message of its own; and a name is asked for until it is
// given, left, or no longer about these filters.
void session_comparison() {
    std::array<int, 2> ends{-1, -1};
    require(::socketpair(AF_UNIX, SOCK_SEQPACKET, 0, ends.data()) == 0, "socket pair");
    Session session(ends[1]);
    Message got;
    require(receive(ends[0], got) == Received::message && got.kind == Kind::hello, "hello");
    require(send(ends[0], Kind::hello, number(protocol_version), Wait::never) == Sent::sent,
            "hello");
    using Does = FilterItem::Does;
    Summary s;
    s.request = 4;
    s.speakers.asks = 2;
    s.compared.shown = true;
    s.compared.sides[0] = {true, false, "✓ Playing A", {}, {}, {}, "playA"};
    s.compared.sides[1] = {false, true, "Play B", {}, {}, {}, "playB"};
    s.compared.levels = {"Match levels", {}, true, true, true, "levels1", "levels0"};
    s.compared.timing = {"Match timing", {}, true, true, false, "timing1", "timing0"};
    s.filter_menu.items = {{Does::choose, "Replace", {}, true, false, false, {}},
                           {Does::name, "Rename A…", {}, true, false, true, "nameA"},
                           {Does::act, "Remove A", {}, true, false, false, "removeA"},
                           {Does::act, "Remove B", {}, false, false, false, "removeB"}};
    s.filter_menu.yes = "Rename";
    s.filter_menu.no = "Cancel";
    const auto tell = [&] {
        require(send(ends[0], Kind::summary, summary(s), Wait::never) == Sent::sent, "summary");
        return session.read();
    };
    const auto sent = [&](const Act& a) {
        return receive(ends[0], got) == Received::message &&
               got == Message{Kind::act, request(s.request, act(a))};
    };
    const auto nothing = [&] { return receive(ends[0], got) == Received::nothing; };
    tell();
    session.play(1);
    require(sent({"playB", {}}), "the other side's button");
    session.play(0);
    session.play(2);
    require(nothing(), "the side that plays was played, or one there is not");
    session.match_levels(false);
    require(sent({"levels0", {}}) && !session.shown().compared.levels.ticked, "a box unticked");
    session.match_timing(true);
    require(sent({"timing1", {}}) && session.shown().compared.timing.ticked, "a box ticked");
    require(tell().content && session.shown().compared.levels.ticked &&
                !session.shown().compared.timing.ticked,
            "the plug-in's answer did not put the boxes back");
    const auto& items = session.shown().filter_menu.items;
    session.act(items[2]);
    require(sent({"removeA", {}}), "an item of the menu");
    session.act(items[3]);
    session.act(items[0]);
    require(nothing(), "an item that cannot be chosen, or sends nothing, was sent");
    session.choosing(true);
    session.choose("/x/two.wav");
    require(receive(ends[0], got) == Received::message &&
                got == Message{Kind::load_beside, request(4, "/x/two.wav")},
            "a file to compare with");
    session.choosing();
    session.choose("/x/one.wav");
    require(receive(ends[0], got) == Received::message && got.kind == Kind::load,
            "a file to replace the one that plays, after one to compare with");

    const auto asks = [&] { return session.shown().speakers.asks; };
    const auto rename = [&] {
        const auto item = session.shown().filter_menu.items[1];
        session.name(item);
        require(session.shown().naming && session.shown().speakers.yes == "Rename" &&
                    session.shown().speakers.no == "Cancel" && asks() != 2,
                "a name asked for");
    };
    rename();
    const auto first = asks();
    s.filter = "another word";
    require(tell().content && session.shown().naming && asks() == first && nothing(),
            "a summary of the same filters ended the name asked for");
    session.named("Night");
    require(sent({"nameA", "Night"}) && !session.shown().naming &&
                session.shown().speakers.no.empty() && asks() == 2,
            "a name given");
    rename();
    require(asks() != first, "a second name is asked for as the first was");
    session.named(std::nullopt);
    require(!session.shown().naming && nothing(), "a name left as it was");
    rename();
    ++s.request; // The project was restored, or the host hid the window.
    tell();
    require(!session.shown().naming, "a name asked for outlived a new request number");
    rename();
    s.filter_menu.items[1].act = "nameB"; // Another filter plays, or others came.
    tell();
    require(!session.shown().naming, "a name asked for outlived its filter");
    rename();
    s.speakers.yes = "Reset";
    s.speakers.no = "Cancel";
    s.speakers.asks = 3;
    tell();
    require(!session.shown().naming && session.shown().speakers.yes == "Reset" && asks() == 3,
            "a name asked for hid the plug-in's question");
    session.name(session.shown().filter_menu.items[1]);
    require(receive(ends[0], got) == Received::message &&
                got == Message{Kind::press, request(s.request, press({Press::What::no, 3}))} &&
                session.shown().naming,
            "asking for a name did not leave the plug-in's question");
    const auto named = asks();
    s.filter = "a word more";
    require(tell().content && session.shown().naming && asks() == named,
            "a summary sent before the question was left ended the name asked for");
    // Chosen again, the box is asked for again, and nothing is sent.
    rename();
    require(asks() != named && nothing(), "a name asked for twice");
    s.speakers.asks = 4;
    tell();
    require(!session.shown().naming && asks() == 4, "a name asked for hid a newer question");
    s.speakers.yes = s.speakers.no = {};
    s.speakers.asks = 5;
    tell();
    // From a menu opened before the filters changed.
    const auto old = session.shown().filter_menu.items[1];
    s.filter_menu.items[1].act = "nameC";
    tell();
    session.name(old);
    require(!session.shown().naming && nothing(), "a name was asked for of a filter that had gone");
    ::close(ends[0]);
    ::close(ends[1]);
}

void none_left() {
    const auto left = children();
    require(left.empty(),
            "process " + (left.empty() ? std::string() : left.front()) + " was left behind");
}
} // namespace

int main() {
    try {
        payloads();
        packets();
        sockets();
        faces();
        starts_and_stops();
        refused_attachment();
        held_by_another();
        kernel_answers();
        session_socket();
        summaries();
        marks();
        statuses();
        program_arguments();
        program_environment();
        reads_past_a_reset();
        holder_without_x11();
        session_requests();
        session_settings();
        session_comparison();
        none_left();
    } catch (const std::exception& error) {
        std::cerr << "window tests failed: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
