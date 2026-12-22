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
    require(!read_packet(number(0)) && !read_packet(number(5)) && !read_packet(number(22)),
            "an unknown kind was read");
    const std::string most(most_payload, 'x');
    require(read_packet(packet(Kind::report, most)).has_value(), "the longest payload");
    require(!read_packet(number(2) + most + "x"), "a packet over the limit was read");
    bool threw = false;
    try {
        static_cast<void>(packet(Kind::report, most + "x"));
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
    require(send(ends[0], Kind::set_bypass, flag(true), Wait::never), "send");
    require(send(ends[0], Kind::report, std::string(most_payload, 'r'), Wait::never),
            "send the longest payload");
    require(receive(ends[1], got) == Received::message &&
                got == Message{Kind::set_bypass, flag(true)},
            "the first message arrives whole and alone");
    require(receive(ends[1], got) == Received::message && got.kind == Kind::report &&
                got.payload.size() == most_payload,
            "the longest payload arrives whole");
    require(!send(ends[0], Kind::report, std::string(most_payload + 1, 'r'), Wait::never),
            "a payload over the limit was sent");
    // A peer that does not read: sending stops without waiting.
    std::size_t queued = 0;
    while (send(ends[0], Kind::report, std::string(most_payload, 'r'), Wait::never))
        require(++queued < 10000, "sending to a peer that does not read never stopped");
    require(queued > 0, "nothing could be queued");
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
    require(!send(bad[1], Kind::shown, {}, Wait::never), "sending to a closed peer");
    require(!send(bad[1], Kind::shown, {}, Wait::for_room), "sending to a closed peer, waiting");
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
    bool lasting = false;
    require(!Program::start("/nonexistent/convolver-window-qt6", 1, {560, 220}, error, lasting) &&
                error.find("could not start /nonexistent/convolver-window-qt6: ") == 0 &&
                error.find("No such file") != std::string::npos,
            "a missing program: " + error);
    require(lasting, "a missing program was taken as a passing fault");

    // An open file of the host's that is not close-on-exec must not reach
    // the program: it gets the three standard descriptors and its socket.
    const int leak = ::open("/dev/null", O_RDONLY);
    require(leak >= 0, "open a file to leak");
    {
        Scripted script("hello\nexpect hello\nshown\n");
        auto program = Program::start(program_path(), 0x1234abcd, {600, 300}, error, lasting);
        require(program != nullptr, "start: " + error);
        script.wait_for("start ");
        require(script.last("start ") ==
                    "start --parent 305441741 --socket 3 --width 600 --height 300 open: 0 1 2 3",
                "the program's arguments and open files: " + script.last("start "));
        Message got;
        script.wait([&] { return program->receive(got) == Received::message; }, "hello");
        require(got == Message{Kind::hello, number(protocol_version)}, "hello from the program");
        require(program->send(Kind::hello, number(protocol_version)), "hello to the program");
        script.wait([&] { return program->receive(got) == Received::message; }, "shown");
        require(got == Message{Kind::shown, size({560, 220})}, "shown");
        require(program->send(Kind::size, size({640, 480})) &&
                    program->send(Kind::bypass, flag(true)),
                "send size and bypass");
        script.wait_for("bypass 1");
        require(script.count("size 640 480") == 1, "the size arrived");
        // Reading to its script's end, it ends by itself when the socket
        // closes, or is ended if a busy machine keeps it past the grace.
        const std::string how = program->stop();
        require(how == "exited with status 0" || how == "was stopped", how);
        require(program->socket() == -1 && !program->send(Kind::shown, {}) &&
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
            auto program = Program::start(program_path(), 1, {560, 220}, error, lasting);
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
        auto program = Program::start(program_path(), 1, {560, 220}, error, lasting);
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
        auto program = Program::start(program_path(), 1, {560, 220}, error, lasting);
        require(program != nullptr, error);
        Message got;
        script.wait([&] { return program->receive(got) == Received::ended; }, "the signal");
        require(program->stop() == "was ended by signal 15 (Terminated)", program->stop());
    }
    // A program that never reads and never exits: sending gives up, and
    // closing still ends it at once.
    {
        Scripted script("ignore\n");
        auto program = Program::start(program_path(), 1, {560, 220}, error, lasting);
        require(program != nullptr, error);
        script.wait_for("ignore");
        std::size_t queued = 0;
        while (program->send(Kind::report, std::string(most_payload, 'r')))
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
    bool lasting = false;
    auto program = Program::start(program_path(), 1, {560, 220}, error, lasting);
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
        none_left();
    } catch (const std::exception& error) {
        std::cerr << "window tests failed: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
