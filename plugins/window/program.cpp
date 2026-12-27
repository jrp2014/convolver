// SPDX-License-Identifier: GPL-2.0-or-later
#include "program.hpp"
#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <mutex>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <spawn.h>
#include <string_view>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <system_error>
#include <thread>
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

// What the kernel says of a started program when asked without waiting.
enum class State {
    running,   // Or ended and not to be collected yet; or the kernel was interrupted: ask again.
    collected, // It has ended and this call collected it: `info` says how.
    hosts,     // No longer this process's to collect: the host collected it.
    unknown,   // The kernel would not say, and `error` is why.
};
// By the handle when there is one, else by the number. Only "no such child"
// means that the host collected it (a host may wait for all of its children,
// or ignore their ending). Linux does not interrupt a wait that does not
// wait, and collects by a handle wherever it gives one (but for Linux 5.3,
// which gives the handle only): an interrupted call is asked again by the
// caller, and any other refusal is reported as it is and never taken for an
// ending.
State look(int handle, pid_t pid, siginfo_t& info, int& error) noexcept {
    info = {};
    const int waited = handle >= 0
                           ? ::waitid(P_PIDFD, static_cast<id_t>(handle), &info, WEXITED | WNOHANG)
                           : ::waitid(P_PID, static_cast<id_t>(pid), &info, WEXITED | WNOHANG);
    if (waited == 0)
        return info.si_pid != 0 ? State::collected : State::running;
    if (errno == EINTR)
        return State::running;
    if (errno == ECHILD)
        return State::hosts;
    error = errno;
    return State::unknown;
}

// The programs stop() left running or uncollected. No view may be open
// again in this host's run to collect them (the last window has closed), and
// the host's run loop is only there while a view is, so while any is left a
// thread looks again, at first after `first_look` and then less and less
// often, and ends once none is. It only waits and collects: it touches
// nothing of the host's and nothing of a view's.
constexpr auto first_look = std::chrono::milliseconds(50);
constexpr auto slowest_look = std::chrono::milliseconds(2000);
struct Left {
    int handle; // A pidfd, or -1.
    pid_t pid;
};
class LeftList {
  public:
    // When the plug-in's library is unloaded or the host exits: the thread
    // is told to end and has ended before this returns, at once, since it
    // waits on the condition this signals.
    ~LeftList() {
        {
            const std::lock_guard lock(mutex_);
            leaving_ = true;
        }
        wake_.notify_all();
        if (collector_.joinable())
            collector_.join();
        for (const Left& one : list_)
            if (one.handle >= 0)
                ::close(one.handle);
    }
    LeftList() = default;
    LeftList(const LeftList&) = delete;
    LeftList& operator=(const LeftList&) = delete;

    void add(Left one) {
        const std::lock_guard lock(mutex_);
        list_.push_back(one);
        if (watching_)
            return;
        // An earlier thread that found nothing left has said so under this
        // lock and takes it no more: it ends without waiting for anything.
        if (collector_.joinable())
            collector_.join();
        // The thread takes none of the host's signals: it starts with all
        // of them blocked, and this thread's own are put back at once.
        sigset_t all, before;
        ::sigfillset(&all);
        const bool blocked = ::pthread_sigmask(SIG_BLOCK, &all, &before) == 0;
        try {
            collector_ = std::thread([this] { watch(); });
            watching_ = true;
        } catch (const std::system_error&) {
            // No thread to be had: the next start() or stop() collects it.
        }
        if (blocked)
            ::pthread_sigmask(SIG_SETMASK, &before, nullptr);
    }
    std::size_t collect() noexcept {
        const std::lock_guard lock(mutex_);
        return collect_locked();
    }

  private:
    std::size_t collect_locked() noexcept {
        std::erase_if(list_, [](const Left& one) {
            siginfo_t info{};
            int error = 0;
            // Collected now, or never this process's to collect (the host
            // has, or the kernel refuses for good). One that still runs, or
            // a call that was interrupted, is looked at again.
            const bool gone = look(one.handle, one.pid, info, error) != State::running;
            if (gone && one.handle >= 0)
                ::close(one.handle);
            return gone;
        });
        return list_.size();
    }
    void watch() {
        ::pthread_setname_np(::pthread_self(), "convolver-left"); // For a debugger's thread list.
        auto look = first_look;
        std::unique_lock lock(mutex_);
        for (;;) {
            if (leaving_ || collect_locked() == 0) {
                watching_ = false;
                return;
            }
            wake_.wait_for(lock, look, [this] { return leaving_; });
            look = std::min(look * 2, slowest_look);
        }
    }

    std::mutex mutex_;
    std::condition_variable wake_;
    std::vector<Left> list_;
    std::thread collector_;
    bool watching_ = false; // watch() runs and will look again.
    bool leaving_ = false;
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

std::vector<std::string> face_programs(const std::string& folder) {
    std::vector<std::string> found;
    if (folder.empty())
        return found;
    const std::string stem = folder + "/convolver-window-";
    std::string faces = "qt6,gtk4";
    if (const char* named = std::getenv("CONVOLVER_WINDOW_FACE"); named && *named)
        faces = named;
    for (std::size_t from = 0; from <= faces.size();) {
        const std::size_t comma = std::min(faces.find(',', from), faces.size());
        const std::string face = faces.substr(from, comma - from);
        from = comma + 1;
        const bool plain =
            !face.empty() &&
            face.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789") == std::string::npos;
        if (plain && is_program(stem + face) &&
            std::find(found.begin(), found.end(), stem + face) == found.end())
            found.push_back(stem + face);
    }
    return found;
}

std::unique_ptr<Program> Program::start(const std::string& path, unsigned long parent,
                                        std::string& error) {
    collect();
    std::unique_ptr<Program> program(new Program);
    std::array<std::string, 5> words{path, "--parent", std::to_string(parent), "--socket",
                                     std::to_string(program_socket)};
    std::array<char*, 6> arguments{};
    for (std::size_t i = 0; i < words.size(); ++i)
        arguments[i] = words[i].data();
    // The host's environment without what tells the dynamic linker which
    // libraries to load: a host that brings its own copies of libraries
    // (Ardour's bundle does, through LD_LIBRARY_PATH) means them for
    // itself, and the window program is built for the system's. Whatever
    // was preloaded into the host is the host's too.
    std::vector<char*> environment;
    for (char** entry = environ; entry && *entry; ++entry) {
        const std::string_view text(*entry);
        if (!text.starts_with("LD_LIBRARY_PATH=") && !text.starts_with("LD_PRELOAD="))
            environment.push_back(*entry);
    }
    environment.push_back(nullptr);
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
    pid_t pid = -1;
    if (!failed)
        failed = ::posix_spawn(&pid, path.c_str(), &actions, &attributes, arguments.data(),
                               environment.data());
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
    program->pid_ = pid;
    program->socket_ = ends[0];
    // A handle on the process itself, so that stopping it can never reach
    // another process that has since been given its number (a host may
    // collect its children's exits itself). (The kernel opens it
    // close-on-exec.)
    program->handle_ = static_cast<int>(::syscall(SYS_pidfd_open, pid, 0));
    // "No such process" already: the program ended and the host collected
    // it between the two calls (a host that ignores its children's ending
    // has the kernel do that at once). Its number may be another process's
    // from now on, one of the host's own included, so it is never waited
    // for or signalled. Where the kernel gives no handle at all (before
    // Linux 5.3, in some sandboxes, or with no descriptor to spare) the
    // number is all there is, and is used.
    program->hosts_ = program->handle_ < 0 && errno == ESRCH;
    return program;
}

Program::~Program() {
    stop();
}

Sent Program::send(Kind kind, std::string_view payload) noexcept {
    return socket_ >= 0 ? window::send(socket_, kind, payload, Wait::never) : Sent::gone;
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
    if (hosts_) {
        ending_ = "ended, and the host collected it";
        collected_ = true;
        return ending_;
    }
    siginfo_t info{};
    State state = State::running;
    int refused = 0; // Why the kernel would not say (State::unknown).
    const auto began = std::chrono::steady_clock::now();
    // Waits until `until` for the program to end; true once it has ended
    // and been collected, the host has collected it, or there is nothing
    // more to learn by waiting.
    bool ended = false; // The kernel said it ended, though it is not collected.
    const auto wait_until = [&](std::chrono::steady_clock::time_point until) {
        for (;;) {
            state = look(handle_, pid_, info, refused);
            if (state == State::collected || state == State::hosts)
                return true;
            if (state == State::unknown && (handle_ < 0 || ended))
                return true;
            const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                until - std::chrono::steady_clock::now());
            if (remaining.count() <= 0)
                return false;
            if (handle_ >= 0 && !ended) {
                pollfd end{handle_, POLLIN, 0};
                ended = ::poll(&end, 1, static_cast<int>(remaining.count())) > 0;
            } else {
                const timespec nap{0, 2'000'000};
                ::nanosleep(&nap, nullptr);
            }
        }
    };
    // With its socket closed a window program ends by itself, in order;
    // one that has not within the grace is killed. The host's UI thread
    // waits here, so never past `most_stop` in all, and not at all for a
    // program that could not be told to end.
    int unsignalled = 0; // Why it could not be told to end, if it could not.
    bool killed = false;
    if (!wait_until(began + stop_grace)) {
        killed = true;
        const long sent = handle_ >= 0
                              ? ::syscall(SYS_pidfd_send_signal, handle_, SIGKILL, nullptr, 0)
                              : ::kill(pid_, SIGKILL);
        // ESRCH: it ended, or the host collected it, a moment ago; the wait
        // below says which.
        if (sent != 0 && errno != ESRCH)
            unsignalled = errno;
        wait_until(unsignalled ? began : began + most_stop);
    }
    if (state == State::hosts) {
        ending_ = "ended, and the host collected it";
        collected_ = true;
    } else if (state == State::collected) {
        // A program that was already on its way out keeps its own ending
        // (its socket closes a moment before it can be collected), also
        // when something else killed it: the system, short of memory.
        ending_ = killed && info.si_code == CLD_KILLED && info.si_status == SIGKILL
                      ? "was stopped"
                      : described(info);
        collected_ = true;
    } else if (state == State::unknown) {
        // Nothing can collect it by this handle or number, so it is not
        // left for the thread either. Without a handle it was not
        // signalled: the number could not be checked.
        ending_ = std::string(ended ? (killed ? "was stopped" : "ended")
                                    : "was not stopped and may still be running") +
                  ", and could not be collected (" + std::strerror(refused) + ")";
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
            awaited_ = true;
        } catch (...) { // No memory for the list: it stays uncollected.
        }
    }
    if (handle_ >= 0)
        ::close(handle_);
    handle_ = -1;
    return ending_;
}
} // namespace convolver::window
