// SPDX-License-Identifier: GPL-2.0-or-later
#include "program.hpp"
#include <array>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <signal.h>
#include <spawn.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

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
} // namespace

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
    ::posix_spawn_file_actions_init(&actions);
    ::posix_spawnattr_init(&attributes);
    sigset_t none, all;
    ::sigemptyset(&none);
    ::sigfillset(&all);
    int failed = ::posix_spawn_file_actions_adddup2(&actions, ends[1], program_socket);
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
    ::posix_spawn_file_actions_destroy(&actions);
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
    if (socket_ >= 0)
        ::close(socket_);
    socket_ = -1;
    const idtype_t type = handle_ >= 0 ? P_PIDFD : P_PID;
    const auto id = static_cast<id_t>(handle_ >= 0 ? handle_ : pid_);
    siginfo_t info{};
    // Had it ended by itself? Then say how.
    int waited = ::waitid(type, id, &info, WEXITED | WNOHANG);
    if (waited == 0 && info.si_pid == 0) {
        if (handle_ >= 0)
            ::syscall(SYS_pidfd_send_signal, handle_, SIGKILL, nullptr, 0);
        else
            ::kill(pid_, SIGKILL);
        do
            waited = ::waitid(type, id, &info, WEXITED);
        while (waited != 0 && errno == EINTR);
    }
    // A program that was already on its way out keeps its own ending: its
    // socket closes a moment before it can be collected.
    if (waited == 0)
        ending_ = info.si_code == CLD_KILLED && info.si_status == SIGKILL ? "was stopped"
                                                                          : described(info);
    if (waited != 0)
        ending_ = "ended, and the host collected it"; // ECHILD: the host waits for every child.
    if (handle_ >= 0)
        ::close(handle_);
    handle_ = -1;
    return ending_;
}
} // namespace convolver::window
