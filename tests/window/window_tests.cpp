// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112: the messages between a plug-in and its Linux window program
// (plugins/window/messages.hpp) and the plug-in's side that starts, stops
// and collects the program (program.hpp), against the scripted program
// (scripted_program.cpp), which this build puts beside this test.
#include "face.hpp"
#include "messages.hpp"
#include "program.hpp"
#include "scripted.hpp"
#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <fcntl.h>
#include <iostream>
#include <string>
#include <sys/socket.h>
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
    require(!read_packet(number(0)) && !read_packet(number(5)) && !read_packet(number(23)),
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
    ::setenv("CONVOLVER_WINDOW_FACE", "scripted", 1);
    require(face_program(here) == here + "/convolver-window-scripted", "the named face");
    for (const char* name : {"../scripted", "Scripted", "scripted ", "nosuchface", "/bin/sh"}) {
        ::setenv("CONVOLVER_WINDOW_FACE", name, 1);
        require(face_program(here).empty(), std::string("a face was found for ") + name);
    }
    ::setenv("CONVOLVER_WINDOW_FACE", "scripted", 1);
    require(face_program("").empty() && face_program("/nonexistent").empty(),
            "a program was found in no folder");
}

std::string program_path() {
    return folder() + "/convolver-window-scripted";
}

// The process a record's start line belongs to is not named there, so the
// tests that need the number ask the program for it through a file.
void starts_and_stops() {
    std::string error;
    require(!Program::start("/nonexistent/convolver-window-qt6", 1, false, error) &&
                error.find("could not start /nonexistent/convolver-window-qt6: ") == 0 &&
                error.find("No such file") != std::string::npos,
            "a missing program: " + error);

    // An open file of the host's that is not close-on-exec must not reach
    // the program: it gets the three standard descriptors and its socket.
    const int leak = ::open("/dev/null", O_RDONLY);
    require(leak >= 0, "open a file to leak");
    {
        Scripted script("hello\nexpect hello\nshown\nexpect summary\n");
        auto program = Program::start(program_path(), 0x1234abcd, false, error);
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
        require(got == Message{Kind::shown, size({560, 220})}, "shown");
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
            auto program = Program::start(program_path(), 1, false, error);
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
        auto program = Program::start(program_path(), 1, false, error);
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
        auto program = Program::start(program_path(), 1, false, error);
        require(program != nullptr, error);
        Message got;
        script.wait([&] { return program->receive(got) == Received::ended; }, "the signal");
        require(program->stop() == "was ended by signal 15 (Terminated)", program->stop());
    }
    // A program that never reads and never exits: sending gives up, and
    // closing still ends it at once.
    {
        Scripted script("ignore\n");
        auto program = Program::start(program_path(), 1, false, error);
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

// This process's children, running or waiting to be collected.
std::vector<std::string> children() {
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
        if (!parent.empty() && std::stol(parent) == ::getpid())
            found.push_back(name);
    }
    return found;
}

// A program that something else holds after it is killed, as a debugger
// attached to it does: stop() gives the host's thread back within its limit
// and says what happened, and the program is collected once it can be,
// with no window open and nothing more asked.
void held_by_another() {
    Scripted script("hello\nheld\nignore\n");
    std::string error;
    auto program = Program::start(program_path(), 1, false, error);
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
    require(!program->collected() && how.starts_with("was stopped, but cannot be collected yet"),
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
    s.headline = "Problem: Could not load “a.wav”.";
    s.plays = "Still playing “b.wav”.";
    s.reason = "why";
    s.fix = "Fix it";
    s.cause = "because";
    s.note = "note";
    s.bypass_help = "bypass";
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
          &big.reason, &big.fix, &big.cause, &big.note, &big.bypass_help})
        *text = *text + huge;
    const std::string bytes = summary(big);
    require(bytes.size() <= most_payload, "a summary can be longer than one message holds");
    const auto back = read_summary(bytes);
    require(back && back->request == s.request && back->bypass, "a clipped summary cannot be read");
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
}

// The program's side: a file choice carries the request number its dialog
// opened under, and a dialog whose project has been replaced is over.
// A watcher that has woken says so and waits for the summary the plug-in
// sends in answer, for so long and no longer.
void watcher_wakes() {
    std::array<int, 2> ends{-1, -1};
    require(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK, 0, ends.data()) == 0, "pair");
    {
        Session session(ends[1]);
        Message got;
        require(receive(ends[0], got) == Received::message && got.kind == Kind::hello, "hello");
        // The plug-in's hello has waited in the socket since the start.
        require(send(ends[0], Kind::hello, number(protocol_version), Wait::never) == Sent::sent,
                "hello");
        const auto before = std::chrono::steady_clock::now();
        require(!session.woken(std::chrono::milliseconds(150)) &&
                    std::chrono::steady_clock::now() - before >= std::chrono::milliseconds(150) &&
                    std::chrono::steady_clock::now() - before < std::chrono::seconds(5),
                "a watcher did not wait its time for the summary, or waited longer");
        require(receive(ends[0], got) == Received::message && got.kind == Kind::woken, "woken");
        std::thread plug_in([&] {
            Message asked;
            while (receive(ends[0], asked) != Received::message)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            Summary s;
            s.request = 4;
            s.filter = "now.wav";
            std::this_thread::sleep_for(std::chrono::milliseconds(30));
            send(ends[0], Kind::summary, summary(s), Wait::never);
        });
        const bool told = session.woken(std::chrono::seconds(5));
        plug_in.join();
        require(told && session.shown().filter == "now.wav",
                "a woken watcher did not get the summary it asked for");
    }
    ::close(ends[0]);
    ::close(ends[1]);
    require(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK, 0, ends.data()) == 0, "pair");
    {
        Session session(ends[1]);
        // Told to leave: the program ends and takes the holder with it,
        // which a socket that only closes does not ask for.
        require(send(ends[0], Kind::hello, number(protocol_version), Wait::never) == Sent::sent &&
                    send(ends[0], Kind::leave, {}, Wait::never) == Sent::sent,
                "leave");
        const Session::Update told = session.read();
        require(told.ended && told.leave, "a program told to leave did not");
        ::close(ends[0]);
        const Session::Update closed = session.read();
        require(closed.ended && !closed.leave, "a closed socket was read as being told to leave");
        const auto before = std::chrono::steady_clock::now();
        require(!session.woken(std::chrono::seconds(5)) &&
                    std::chrono::steady_clock::now() - before < std::chrono::seconds(4),
                "a watcher waited for a plug-in that has gone");
    }
    ::close(ends[1]);
    // The plug-in closes with something of the program's unread: Linux
    // reports a reset before the leave that was sent ahead of the closing,
    // and the leave is still read.
    require(::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_NONBLOCK, 0, ends.data()) == 0, "pair");
    {
        Session session(ends[1]);
        session.shown_in_host({560, 220}); // Never read by the other side.
        require(send(ends[0], Kind::hello, number(protocol_version), Wait::never) == Sent::sent &&
                    send(ends[0], Kind::leave, {}, Wait::never) == Sent::sent,
                "leave");
        ::close(ends[0]);
        const Session::Update told = session.read();
        require(told.ended && told.leave && session.told_to_leave(),
                "a leave sent before a closing with messages unread was lost");
    }
    ::close(ends[1]);
}

// How the plug-in starts the program, and nothing else, is read.
void program_arguments() {
    const auto read = [](std::vector<const char*> words) {
        return arguments(static_cast<int>(words.size()), words.data());
    };
    const auto plain = read({"p", "--parent", "305441741", "--socket", "3"});
    require(plain && plain->parent == 305441741UL && plain->socket == 3 && !plain->wait,
            "the arguments of a start");
    const auto watcher = read({"p", "--parent", "7", "--socket", "3", "--wait"});
    require(watcher && watcher->parent == 7 && watcher->socket == 3 && watcher->wait,
            "the arguments of a watcher");
    require(!read({"p"}) && !read({"p", "--parent", "7"}) &&
                !read({"p", "--parent", "0", "--socket", "3"}) &&
                !read({"p", "--parent", "7", "--socket", "x"}) &&
                !read({"p", "--parent", "7", "--socket", "3", "--other"}) &&
                !read({"p", "--wait", "--parent", "7", "--socket", "3"}) &&
                !read({"p", "--parent", "7", "--socket", "3", "--wait", "--wait"}),
            "arguments the plug-in never gives were read");
}

void session_requests() {
    std::array<int, 2> ends{-1, -1};
    require(::socketpair(AF_UNIX, SOCK_SEQPACKET, 0, ends.data()) == 0, "socket pair");
    Session session(ends[1]);
    Message got;
    require(receive(ends[0], got) == Received::message && got.kind == Kind::hello, "hello");
    const auto tell = [&](std::uint64_t request_number, const std::string& filter) {
        Summary s;
        s.request = request_number;
        s.filter = filter;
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
    // A message only the program sends ends the conversation.
    require(send(ends[0], Kind::shown, size({1, 1}), Wait::never) == Sent::sent, "send");
    require(session.read().ended, "the program accepted a message only it sends");
    ::close(ends[0]);
    ::close(ends[1]);
}

// Nothing started above is left, running or waiting to be collected.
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
        held_by_another();
        session_socket();
        summaries();
        program_arguments();
        watcher_wakes();
        session_requests();
        none_left();
    } catch (const std::exception& error) {
        std::cerr << "window tests failed: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
