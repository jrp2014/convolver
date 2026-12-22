// SPDX-License-Identifier: GPL-2.0-or-later
#include "program.hpp"
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <mutex>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <vector>

extern char**
    environ; // NOLINT(readability-redundant-declaration): POSIX leaves declaring it to the program.

#ifndef P_PIDFD // The C library is older than the kernel's waitid() for a pidfd.
#define P_PIDFD static_cast<idtype_t>(3)
#endif

namespace convolver::window {
namespace {
// The socket's number in the program, which --socket tells it.
constexpr int program_socket = 3;

bool is_program(const std::string& path) {
    struct stat info{};
    return ::stat(path.c_str(), &info) == 0 && S_ISREG(info.st_mode) &&
           ::access(path.c_str(), X_OK) == 0;
}

std::string described(const siginfo_t& info) {
    if (info.si_code == CLD_EXITED)
        return "exited with status " + std::to_string(info.si_status);
    const char* name = ::strsignal(info.si_status);
    return "was ended by signal " + std::to_string(info.si_status) +
           (name ? " (" + std::string(name) + ")" : std::string());
}

// The programs stop() left running or uncollected (Program::collect()).
struct Left {
    int handle; // A pidfd, or -1.
    pid_t pid;
};
class LeftList {
  public:
    ~LeftList() {
        for (const Left& one : list_)
            if (one.handle >= 0)
                ::close(one.handle);
    }
    void add(Left one) {
        const std::lock_guard lock(mutex_);
        list_.push_back(one);
    }
    std::size_t collect() noexcept {
        const std::lock_guard lock(mutex_);
        std::erase_if(list_, [](const Left& one) {
            siginfo_t info{};
            const int waited =
                one.handle >= 0
                    ? ::waitid(P_PIDFD, static_cast<id_t>(one.handle), &info, WEXITED | WNOHANG)
                    : ::waitid(P_PID, static_cast<id_t>(one.pid), &info, WEXITED | WNOHANG);
            // Collected now, or no longer this process's to collect.
            const bool gone = waited != 0 || info.si_pid != 0;
            if (gone && one.handle >= 0)
                ::close(one.handle);
            return gone;
        });
        return list_.size();
    }

  private:
    std::mutex mutex_;
    std::vector<Left> list_;
};
LeftList& left() {
    static LeftList list;
    return list;
}
} // namespace

std::size_t Program::collect() noexcept {
    try {
        return left().collect();
    } catch (...) { // A lock that cannot be taken: nothing is collected now.
        return 0;
    }
}

std::string module_folder(const void* address) {
    Dl_info info{};
    if (!::dladdr(address, &info) || !info.dli_fname)
        return {};
    const std::string path = info.dli_fname;
    const auto slash = path.rfind('/');
    // A program started by a bare name is found through PATH, not here.
    return slash == std::string::npos ? std::string() : path.substr(0, slash);
}

std::string face_program(const std::string& folder) {
    if (folder.empty())
        return {};
    const std::string stem = folder + "/convolver-window-";
    if (const char* named = std::getenv("CONVOLVER_WINDOW_FACE"); named && *named) {
        const std::string face = named;
        const bool plain =
            face.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789") == std::string::npos;
        return plain && is_program(stem + face) ? stem + face : std::string();
    }
    for (const char* face : {"qt6", "gtk4", "web"})
        if (is_program(stem + face))
            return stem + face;
    return {};
}

std::unique_ptr<Program> Program::start(const std::string& path, unsigned long parent, Size size,
                                        std::string& error) {
    collect();
    std::array<int, 2> ends{-1, -1};
    if (::socketpair(AF_UNIX, SOCK_SEQPACKET | SOCK_CLOEXEC, 0, ends.data()) != 0) {
        error = std::string("no socket pair: ") + std::strerror(errno);
        return nullptr;
    }
    // The program gets its end as descriptor 3 and none of the host's other
    // open files; signals the host ignores or blocks are the program's own
    // again.
    posix_spawn_file_actions_t actions;
    posix_spawnattr_t attributes;
    sigset_t none, all;
    ::sigemptyset(&none);
    ::sigfillset(&all);
    // Each may fail for want of memory, and only what was made is destroyed.
    int failed = ::posix_spawn_file_actions_init(&actions);
    const bool have_actions = !failed;
    if (!failed)
        failed = ::posix_spawnattr_init(&attributes);
    const bool have_attributes = have_actions && !failed;
    if (!failed)
        failed = ::posix_spawn_file_actions_adddup2(&actions, ends[1], program_socket);
    if (!failed)
        failed = ::posix_spawn_file_actions_addclosefrom_np(&actions, program_socket + 1);
    if (!failed)
        failed = ::posix_spawnattr_setsigmask(&attributes, &none);
    if (!failed)
        failed = ::posix_spawnattr_setsigdefault(&attributes, &all);
    if (!failed)
        failed =
            ::posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETSIGMASK | POSIX_SPAWN_SETSIGDEF);
    std::array<std::string, 9> words{path,
                                     "--parent",
                                     std::to_string(parent),
                                     "--socket",
                                     std::to_string(program_socket),
                                     "--width",
                                     std::to_string(size.width),
                                     "--height",
                                     std::to_string(size.height)};
    std::array<char*, 10> arguments{};
    for (std::size_t i = 0; i < words.size(); ++i)
        arguments[i] = words[i].data();
    pid_t pid = -1;
    if (!failed)
        failed =
            ::posix_spawn(&pid, path.c_str(), &actions, &attributes, arguments.data(), environ);
    if (have_actions)
        ::posix_spawn_file_actions_destroy(&actions);
    if (have_attributes)
        ::posix_spawnattr_destroy(&attributes);
    ::close(ends[1]);
    if (failed) {
        ::close(ends[0]);
        error = "could not start " + path + ": " + std::strerror(failed);
        return nullptr;
    }
    std::unique_ptr<Program> program(new Program);
    program->pid_ = pid;
    program->socket_ = ends[0];
    // A handle on the process itself, so that stopping it can never reach
    // another process that has since been given its number (a host may
    // collect its children's exits itself). Without one, the number is used.
    // (The kernel opens it close-on-exec.)
    program->handle_ = static_cast<int>(::syscall(SYS_pidfd_open, pid, 0));
    return program;
}

Program::~Program() {
    stop();
}

bool Program::send(Kind kind, std::string_view payload) noexcept {
    return socket_ >= 0 && window::send(socket_, kind, payload, Wait::never);
}

Received Program::receive(Message& out) {
    return socket_ >= 0 ? window::receive(socket_, out) : Received::ended;
}

const std::string& Program::stop() {
    if (stopped_)
        return ending_;
    stopped_ = true;
    collect();
    if (socket_ >= 0)
        ::close(socket_);
    socket_ = -1;
    const idtype_t type = handle_ >= 0 ? P_PIDFD : P_PID;
    const auto id = static_cast<id_t>(handle_ >= 0 ? handle_ : pid_);
    siginfo_t info{};
    // Had it ended by itself? Then say how.
    int waited = ::waitid(type, id, &info, WEXITED | WNOHANG);
    int unsignalled = 0; // Why it could not be told to end, if it could not.
    bool ended = false;  // The kernel said it ended, though it cannot be collected yet.
    if (waited == 0 && info.si_pid == 0) {
        const long sent = handle_ >= 0
                              ? ::syscall(SYS_pidfd_send_signal, handle_, SIGKILL, nullptr, 0)
                              : ::kill(pid_, SIGKILL);
        // ESRCH: it ended, or the host collected it, a moment ago; the wait
        // below says which.
        if (sent != 0 && errno != ESRCH)
            unsignalled = errno;
        // The host's UI thread waits here, so never without a limit, and
        // not at all for a program that was not told to end.
        const auto until = std::chrono::steady_clock::now() + most_stop;
        for (;;) {
            waited = ::waitid(type, id, &info, WEXITED | WNOHANG);
            if (waited != 0 || info.si_pid != 0)
                break;
            const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                until - std::chrono::steady_clock::now());
            if (unsignalled || remaining.count() <= 0)
                break;
            if (handle_ >= 0 && !ended) {
                pollfd end{handle_, POLLIN, 0};
                ended = ::poll(&end, 1, static_cast<int>(remaining.count())) > 0;
            } else {
                const timespec nap{0, 2'000'000};
                ::nanosleep(&nap, nullptr);
            }
        }
    }
    if (waited != 0) {
        ending_ = "ended, and the host collected it"; // ECHILD: the host waits for every child.
        collected_ = true;
    } else if (info.si_pid != 0) {
        // A program that was already on its way out keeps its own ending:
        // its socket closes a moment before it can be collected.
        ending_ = info.si_code == CLD_KILLED && info.si_status == SIGKILL ? "was stopped"
                                                                          : described(info);
        collected_ = true;
    } else {
        if (unsignalled)
            ending_ = std::string("could not be stopped (") + std::strerror(unsignalled) +
                      ") and is still running";
        else if (ended)
            ending_ = "was stopped, but cannot be collected yet (a debugger attached to it holds "
                      "it, for one)";
        else
            ending_ = "was told to stop and had not ended after " +
                      std::to_string(most_stop.count()) + " ms";
        try {
            left().add({handle_, pid_});
            handle_ = -1; // The list's now.
        } catch (...) {   // No memory for the list: it stays uncollected.
        }
    }
    if (handle_ >= 0)
        ::close(handle_);
    handle_ = -1;
    return ending_;
}
} // namespace convolver::window
