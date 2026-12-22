// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112 (a prototype): what every face of the Linux window program
// shares, with no toolkit and no Convolver code but the messages in it: the
// program's arguments and its side of the conversation with the plug-in
// (messages.hpp). The plug-in sends what the window shows, whole; the
// program keeps no state of the plug-in's that it acts on, and each of its
// requests says which summary it was made under (the plan's "Who owns
// what"). A face (qt6/) is then only its controls: it shows `Shown`, calls
// choosing(), choose() and set_bypass(), and keeps its window in the
// host's.
#pragma once
#include "messages.hpp"
#include <chrono>
#include <optional>
#include <string>

namespace convolver::window {
// "--parent ID --socket FD", and "--wait" after them for a watcher, as the
// plug-in starts the program (program.cpp); nothing when the first two are
// not both there and sensible, or anything else is.
struct Arguments {
    unsigned long parent = 0; // The host's X11 window.
    int socket = -1;
    // A watcher: show nothing until the host has shown its window again
    // (the plan's "One opening").
    bool wait = false;
};
std::optional<Arguments> arguments(int argc, const char* const* argv);
// For a program started by hand or with other arguments.
inline constexpr const char* usage =
    "Convolver's plug-in window. The Convolver plug-in starts this program when a host opens "
    "its window; it is not run by hand.";

// The prototype's window: the top line and the problems area under it.
struct Shown {
    std::string filter;      // The heading: the filter's name, or "No filter loaded".
    std::string description; // "2 in → 2 out · 48000 Hz · 1.37 s long"; empty without a filter.
    std::string status;      // The status word, "Active".
    std::string status_help; // Its tooltip: what it means and when it clears.
    // The problems area: "Problem: Could not load “a.wav”." (the kind as a
    // screen reader should hear it, then the headline), and under it what
    // plays, why, the fix and the cause, a line each. Both empty when
    // there is nothing to say.
    std::string headline, message;
    bool bypass = false;
    std::string bypass_help; // Bypass's tooltip: what bypass plays.
    bool operator==(const Shown&) const = default;
};

class Session {
  public:
    // Says hello on `socket`, which stays the caller's to close.
    explicit Session(int socket);
    // Reads everything the plug-in has sent. Never blocks.
    struct Update {
        bool content = false; // shown() changed.
        // The project was restored, or another choice dealt with, while a
        // file dialog was open: its answer would be discarded, so the face
        // closes it.
        bool choice_over = false;
        // The plug-in has gone, or is another version: the program exits.
        bool ended = false;
        // With `ended`: the host is taking the view out of its window, so
        // the program first takes the holder out of it.
        bool leave = false;
    };
    Update read();
    const Shown& shown() const noexcept {
        return shown_;
    }
    // A watcher, once the host has shown its window again: tells the
    // plug-in, and waits for the summary it sends in answer, for at most
    // `limit`. False when none came or the plug-in has gone.
    bool woken(std::chrono::milliseconds limit);
    // The plug-in has said to leave (Update::leave), in whichever call
    // read it.
    bool told_to_leave() const noexcept {
        return left_;
    }
    // The face's messages to the plug-in. Each waits while the plug-in is
    // busy; once the plug-in has gone they do nothing.
    // `needs`: the size the window needs for what it shows now, in the
    // screen's pixels.
    void shown_in_host(Size needs);
    // The host closed its window with this program's in it.
    void closed_by_host();
    // A file dialog opens: its answer is for what the window shows now.
    void choosing();
    // The dialog's answer: the chosen path, or empty for none (cancelled).
    void choose(const std::string& path);
    void set_bypass(bool on);
    // Why no window can be shown in this session of the host at all (no
    // display, a toolkit that will not start).
    void fail(const std::string& why);
    // Why the window could not be shown this time only: the host's window
    // had already gone.
    void missed(const std::string& why);

  private:
    int socket_;
    bool greeted_ = false;
    bool told_ = false; // A summary has been read.
    bool left_ = false; // Told to leave.
    Shown shown_;
    std::uint64_t request_ = 0;          // The newest summary's.
    std::optional<std::uint64_t> asked_; // The open dialog's.
};
} // namespace convolver::window
