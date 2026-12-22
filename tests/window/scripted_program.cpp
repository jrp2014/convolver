// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112: a window program without a window, for the tests of the
// plug-in's side (window_tests.cpp, tests/vst3/editor_linux_tests.cpp). It
// takes a real window program's arguments, then carries out the commands
// in the file CONVOLVER_WINDOW_SCRIPT names, one a line, and appends what
// it was started with and each message it receives to the file
// CONVOLVER_WINDOW_RECORD names, a line each, so a test can wait for a
// line. Commands:
//   hello [version]   say hello (this build's version, or another)
//   shown [W H]       say the window is shown and the size it needs (560 220)
//   closed            say the host closed its window
//   load PATH         ask for a filter file, under the request number of the
//                     last summary this program has read (0 before any)
//   bypass 0|1        set Bypass, under that number
//   gate NAME         wait until the test opens the gate (Scripted::open())
//   note TEXT         record "noted TEXT"
//   failed TEXT       say why no window can be shown
//   missed TEXT       say why the window could not be shown this time
//   raw HEX           send these bytes as one packet
//   expect KIND       read until a message of this kind has arrived
//   sleep MS
//   exit STATUS       exit at once
//   die               end by a signal (SIGTERM), as a crash would
//   burst N           send N Bypass changes at once (on, off, on, ...)
//   leave             read until the plug-in closes the socket, then end
//                     at once with status 0
//   held              have another process attach to this one as a debugger
//                     does, and record "held PID" (that process's), or
//                     "not-held REASON" where the system does not allow it
//   ignore            stop reading and never exit
//   close             close the socket and never exit
// After the last command it reads until the plug-in closes the socket.
#include "messages.hpp"
#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <poll.h>
#include <sstream>
#include <string>
#include <sys/prctl.h>
#include <sys/ptrace.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace {
using namespace convolver::window;

std::ofstream record;
int fd = -1;

void note(const std::string& line) {
    record << line << '\n' << std::flush;
}

const char* name(Kind kind) {
    switch (kind) {
    case Kind::hello:
        return "hello";
    case Kind::summary:
        return "summary";
    case Kind::leave:
        return "leave-message";
    case Kind::shown:
        return "shown";
    case Kind::load:
        return "load";
    case Kind::set_bypass:
        return "set_bypass";
    case Kind::failed:
        return "failed";
    case Kind::closed:
        return "closed";
    case Kind::missed:
        return "missed";
    case Kind::woken:
        return "woken";
    }
    return "unknown";
}

// The request number of the last summary read.
std::uint64_t latest = 0;

// "summary Active|room.wav|Problem: ...|Still playing ...|FIX bypass=0 request=2".
void describe(const Message& message) {
    std::ostringstream line;
    line << name(message.kind);
    if (message.kind == Kind::hello) {
        const auto version = read_number(message.payload);
        line << ' ' << (version ? std::to_string(*version) : "unreadable");
    } else if (message.kind == Kind::summary) {
        if (const auto s = read_summary(message.payload)) {
            latest = s->request;
            line << ' ' << s->status << '|' << s->filter << '|' << s->headline << '|' << s->plays
                 << '|' << s->fix << " bypass=" << (s->bypass ? 1 : 0) << " request=" << s->request;
        } else {
            line << " unreadable";
        }
    }
    note(line.str());
}

// Reads one message, waiting for it; false when the plug-in has gone.
bool read_one(Message& message) {
    for (;;) {
        pollfd waiting{fd, POLLIN, 0};
        if (::poll(&waiting, 1, -1) < 0)
            continue;
        const Received got = receive(fd, message);
        if (got == Received::ended || got == Received::unreadable) {
            note("end");
            return false;
        }
        if (got == Received::message) {
            describe(message);
            return true;
        }
    }
}

std::string bytes_of(const std::string& hex) {
    std::string out;
    for (std::size_t i = 0; i + 1 < hex.size(); i += 2)
        out.push_back(static_cast<char>(std::stoi(hex.substr(i, 2), nullptr, 16)));
    return out;
}
} // namespace

int main(int argc, char** argv) {
    const char* script_path = std::getenv("CONVOLVER_WINDOW_SCRIPT");
    const char* record_path = std::getenv("CONVOLVER_WINDOW_RECORD");
    if (!script_path || !record_path)
        return 64;
    // The descriptors this process was given, before it opens any, to show
    // that none of the host's reached it. The listing's own descriptor has
    // closed by the time each is checked.
    std::vector<int> listed, open;
    for (const auto& entry : std::filesystem::directory_iterator("/proc/self/fd"))
        listed.push_back(std::atoi(entry.path().filename().c_str()));
    for (const int number : listed)
        if (::fcntl(number, F_GETFD) != -1)
            open.push_back(number);
    std::sort(open.begin(), open.end());
    record.open(record_path, std::ios::app);
    std::string started = "start";
    for (int i = 1; i < argc; ++i) {
        started += ' ';
        started += argv[i];
        if (std::string(argv[i]) == "--socket" && i + 1 < argc)
            fd = std::atoi(argv[i + 1]);
    }
    started += " open:";
    for (const int number : open)
        started += ' ' + std::to_string(number);
    note(started);
    if (fd < 0)
        return 64;

    // Started as a watcher ("--wait" last), it first does what
    // "<script>.wait" says, or without that file what a watcher does: says
    // hello, waits for the test to "show the host's window again" (the
    // gate "reopened", which it then closes behind it) and says it has
    // woken. Then the script as it is at that moment, as any start.
    const bool watcher = argc > 1 && std::string(argv[argc - 1]) == "--wait";
    const auto all_of = [](const std::string& path) {
        std::ifstream file(path);
        return std::string(std::istreambuf_iterator<char>(file), {});
    };
    std::string before = "hello\ngate reopened\nungate reopened\nwoken\n";
    if (std::filesystem::exists(std::string(script_path) + ".wait"))
        before = all_of(std::string(script_path) + ".wait");
    std::istringstream script(watcher ? before : all_of(script_path));
    bool at_script = !watcher;
    std::string line;
    Message message;
    for (;;) {
        if (!std::getline(script, line)) {
            if (at_script)
                break;
            at_script = true;
            script.clear();
            script.str(all_of(script_path));
            continue;
        }
        std::istringstream words(line);
        std::string command, rest;
        words >> command;
        std::getline(words >> std::ws, rest);
        if (command == "hello") {
            const auto version =
                rest.empty() ? protocol_version : static_cast<std::uint32_t>(std::stoul(rest));
            send(fd, Kind::hello, number(version), Wait::for_room);
        } else if (command == "shown") {
            Size needs{560, 220};
            if (!rest.empty())
                std::istringstream(rest) >> needs.width >> needs.height;
            send(fd, Kind::shown, size(needs), Wait::for_room);
        } else if (command == "closed") {
            send(fd, Kind::closed, {}, Wait::for_room);
        } else if (command == "load") {
            send(fd, Kind::load, request(latest, rest), Wait::for_room);
        } else if (command == "bypass") {
            send(fd, Kind::set_bypass, request(latest, flag(rest == "1")), Wait::for_room);
        } else if (command == "gate") {
            // Until the test opens it, or the plug-in has gone.
            const auto gate = std::filesystem::path(record_path).parent_path() / rest;
            while (!std::filesystem::exists(gate)) {
                pollfd other{fd, 0, 0};
                if (::poll(&other, 1, 2) > 0 && (other.revents & (POLLHUP | POLLERR)))
                    return 0;
            }
        } else if (command == "ungate") {
            std::filesystem::remove(std::filesystem::path(record_path).parent_path() / rest);
        } else if (command == "woken") {
            note("woke");
            send(fd, Kind::woken, {}, Wait::for_room);
        } else if (command == "note") {
            note("noted " + rest);
        } else if (command == "failed") {
            send(fd, Kind::failed, rest, Wait::for_room);
        } else if (command == "missed") {
            send(fd, Kind::missed, rest, Wait::for_room);
        } else if (command == "raw") {
            const std::string bytes = bytes_of(rest);
            // NOLINTNEXTLINE(bugprone-unused-return-value): a test's deliberate bad packet.
            static_cast<void>(::write(fd, bytes.data(), bytes.size()));
        } else if (command == "expect") {
            do {
                if (!read_one(message))
                    return 0;
            } while (rest != name(message.kind));
        } else if (command == "sleep") {
            std::this_thread::sleep_for(std::chrono::milliseconds(std::stol(rest)));
        } else if (command == "exit") {
            note("exit " + rest);
            return std::atoi(rest.c_str());
        } else if (command == "die") {
            note("die");
            std::raise(SIGTERM);
        } else if (command == "burst") {
            const long count = std::stol(rest);
            for (long i = 0; i < count; ++i)
                send(fd, Kind::set_bypass, request(latest, flag(i % 2 == 0)), Wait::for_room);
            note("burst");
        } else if (command == "leave") {
            // As a window program does: read until the plug-in closes the
            // socket, then end at once (no leak check to wait for).
            note("leave");
            while (read_one(message)) {
            }
            std::_Exit(0);
        } else if (command == "held") {
            // Another process attaches to this one as a debugger does and
            // never lets go: once this program is killed, the plug-in cannot
            // collect it until that process has gone.
            ::prctl(PR_SET_PTRACER, PR_SET_PTRACER_ANY);
            std::array<int, 2> said{-1, -1};
            const pid_t self = ::getpid();
            pid_t holder = -1;
            int error = EPIPE;
            if (::pipe2(said.data(), O_CLOEXEC) == 0 && (holder = ::fork()) == 0) {
                ::close(fd);
                ::close(said[0]);
                error = ::ptrace(PTRACE_SEIZE, self, nullptr, nullptr) == 0 ? 0 : errno;
                static_cast<void>(::write(said[1], &error, sizeof error));
                for (;;)
                    ::pause();
            }
            ::close(said[1]);
            if (holder < 0 || ::read(said[0], &error, sizeof error) != sizeof error)
                error = holder < 0 ? errno : EPIPE;
            ::close(said[0]);
            note(error == 0 ? "held " + std::to_string(holder)
                            : std::string("not-held ") + std::strerror(error));
        } else if (command == "close") {
            note("close");
            ::close(fd);
            for (;;)
                ::pause();
        } else if (command == "ignore") {
            note("ignore");
            for (;;)
                ::pause();
        }
    }
    while (read_one(message)) {
    }
    return 0;
}
