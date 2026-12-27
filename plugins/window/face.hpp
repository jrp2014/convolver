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
#include <optional>
#include <string>

namespace convolver::window {
// "--parent ID --socket FD", as the plug-in starts the program
// (program.cpp); nothing when the two are not both there and sensible, or
// anything else is.
struct Arguments {
    // The X11 window to fill: the holder that the plug-in keeps in the
    // host's window (holder.hpp).
    unsigned long parent = 0;
    int socket = -1;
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
        // shown() differs from what the window shows: from the last
        // summary, with the user's own Bypass change since then.
        bool content = false;
        // The host hid the editor, restored a project or dealt with another
        // choice. The face closes the old dialog because its answer is stale.
        bool choice_over = false;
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
    // A file dialog opens: its answer is for what the window shows now.
    void choosing();
    // The dialog's answer: the chosen path, or empty for none (cancelled).
    void choose(const std::string& path);
    // The user changed Bypass in the window: shown() has the new value
    // until the plug-in says what it has.
    void set_bypass(bool on);
    // Why no window can be shown in this session of the host at all (no
    // display is named, or the toolkit gave no connection to it).
    void fail(const std::string& why);
    // Why the window could not be shown this time only: the host's window
    // had already gone, or the display that is named did not answer.
    void missed(const std::string& why);

  private:
    int socket_;
    bool greeted_ = false;
    bool closed_ = false;
    Shown shown_;
    std::uint64_t request_ = 0;          // The newest summary's.
    std::optional<std::uint64_t> asked_; // The open dialog's.
};
} // namespace convolver::window
