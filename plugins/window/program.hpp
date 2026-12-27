// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112 (a prototype): the plug-in's side of its window program on Linux.
// The plug-in starts the program directly (posix_spawn, no shell) from the
// folder its own library is in, gives it the X11 window to fill (the
// plug-in's holder in the host's window, holder.hpp) and one end of a
// socket pair (messages.hpp), and stops and collects it when the window
// closes. No toolkit enters the host's process: this file needs only the
// C library. Every call is made on the host's UI thread
// and none waits for the program, except stop(), which waits at most
// `most_stop` for the kernel to end a process it has killed.
#pragma once
#include "messages.hpp"
#include <chrono>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <sys/types.h>
#include <vector>

namespace convolver::window {
// The folder of the library or program that holds `address` (a function or
// an object of it), as the dynamic linker names it; empty when it cannot say.
std::string module_folder(const void* address);
// The window programs in `folder`, in the order to try them: each is
// "convolver-window-" and a face's name. Qt 6's first, then GTK 4's: the
// plug-in starts the next when one shows that it cannot run here (its
// toolkit is not installed, say). The environment's CONVOLVER_WINDOW_FACE
// names the faces to use in their place, in its order and with commas
// between (lower-case letters and digits only, so it can name no other
// folder's program): one name means that face or none. Only programs that
// are there are listed; empty when the folder has none.
std::vector<std::string> face_programs(const std::string& folder);

// The longest stop() keeps the host's UI thread: a killed process ends in
// well under a millisecond, unless something holds it (a debugger attached
// to it, a file system that does not answer).
constexpr auto most_stop = std::chrono::milliseconds(1000);
// Of that, how long a program has to end by itself once its socket is
// closed, before it is killed: a window program ends within a few
// milliseconds of that, leaving its display and accessibility connections
// and any dialog of the desktop's in order.
constexpr auto stop_grace = std::chrono::milliseconds(100);

class Program {
  public:
    // Starts the program at `path` for the window `parent` (an X11 window
    // ID: the holder), which the program fills and follows. Nothing, with
    // `error` saying why, when it could not be started. A program that
    // starts and then fails (a missing desktop library, no display) is
    // seen later, as its socket ending.
    static std::unique_ptr<Program> start(const std::string& path, unsigned long parent,
                                          std::string& error);
    ~Program(); // stop().
    Program(const Program&) = delete;
    Program& operator=(const Program&) = delete;

    // The plug-in's end of the socket pair, readable when a message waits or
    // the program has gone; -1 once stopped.
    int socket() const noexcept {
        return socket_;
    }
    // Never waits: Sent::no_room when the program is not reading just now,
    // Sent::gone when it has gone.
    Sent send(Kind kind, std::string_view payload) noexcept;
    Received receive(Message& out);
    // Closes the socket, gives the program `stop_grace` to end by itself,
    // ends it if it still runs, collects it and says how it ended: "exited
    // with status 0", "was ended by signal 11 (Segmentation fault)",
    // "was stopped" when this call had to end it, or "ended, and the host
    // collected it" when the host did (then, or before a handle on the
    // program could be opened: a program is never waited for or signalled
    // by a number that may have passed to another process).
    // Never waits longer than `most_stop`: a program that has not ended by
    // then, or that could not be signalled, is left (collected() is false,
    // awaited() is true and the answer says which) and collected once it
    // has ended, without another call: a thread looks for as long as any is
    // left. One whose wait the kernel refuses can be collected by nothing
    // here, so it is not left for the thread either (both are false, and
    // the answer names the refusal).
    // The first call's answer is kept for later ones.
    const std::string& stop();
    // After stop(): whether the program has ended and been collected, by
    // this object or by the host.
    bool collected() const noexcept {
        return collected_;
    }
    // After stop(): whether the program was left for the thread, which
    // collects it once it has ended.
    bool awaited() const noexcept {
        return awaited_;
    }
    // Collects the programs that stop() left and that have ended since, so
    // that none stays in the process table for the rest of the host's run.
    // Every start() and stop() does this, and so does a thread that runs
    // only while any is left, since the last window may already have
    // closed; the answer is how many are still left.
    static std::size_t collect() noexcept;

  private:
    Program() = default;
    pid_t pid_ = -1;
    int handle_ = -1; // A pidfd for pid_, where the kernel gives one.
    // The host had collected the program before a handle could be opened:
    // pid_ may be another process's, and is not used.
    bool hosts_ = false;
    int socket_ = -1;
    bool stopped_ = false;
    bool collected_ = false;
    bool awaited_ = false;
    std::string ending_;
};
} // namespace convolver::window
