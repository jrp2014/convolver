// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112 (a prototype): what every face of the Linux window program
// shares, with no toolkit in it: the program's arguments, its side of the
// conversation with the plug-in (messages.hpp) and what the window shows,
// which the shared window model (portable/window_model.hpp) decides from
// the plug-in's report, as it does for the macOS and Windows windows. A
// face (qt6/, gtk4/, web/) is then only its controls: it shows `Shown`,
// calls choose() and set_bypass(), and puts its window in the host's.
#pragma once
#include "messages.hpp"
#include <optional>
#include <string>

namespace convolver::window {
// "--parent ID --socket FD --width W --height H", as the plug-in starts the
// program (program.cpp); nothing when they are not all there and sensible.
struct Arguments {
    unsigned long parent = 0; // The host's X11 window.
    int socket = -1;
    Size size;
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
        bool content = false;     // shown() changed.
        std::optional<Size> size; // The host gave the window this size.
        // The plug-in has gone, or is another version: the program exits.
        bool ended = false;
    };
    Update read();
    const Shown& shown() const noexcept {
        return shown_;
    }
    // The face's messages to the plug-in. Each waits while the plug-in is
    // busy; once the plug-in has gone they do nothing.
    // `needs`: the size the window needs for what it shows now, in the
    // screen's pixels.
    void shown_in_host(Size needs);
    // The host closed its window with this program's in it.
    void closed_by_host();
    void choose(const std::string& path);
    void set_bypass(bool on);
    // Why no window can be shown in this session of the host at all (no
    // display, a toolkit that will not start).
    void fail(const std::string& why);
    // Why the window could not be shown this time only: the host's window
    // had already gone.
    void missed(const std::string& why);

  private:
    void show(const std::string& report);
    int socket_;
    bool greeted_ = false;
    Shown shown_;
};
} // namespace convolver::window
