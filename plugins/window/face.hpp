// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112 and VST3-13: what every face of the Linux window program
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

// The window: the top line, the problems area under it and the playback
// settings.
struct Shown {
    std::string filter;      // The heading: the filter's name, or "No filter loaded".
    std::string description; // "2 in → 2 out · 48000 Hz · 1.37 s long"; empty without a filter.
    std::string status;      // The status word, "Active".
    std::string status_help; // Its tooltip: what it means and when it clears.
    Mark mark = Mark::none;  // The symbol beside it (mark.hpp).
    Tone tone = Tone::plain;
    // The problems area: "Problem: Could not load “a.wav”." (the kind as a
    // screen reader should hear it, then the headline), and under it what
    // plays, why, the fix and the cause, a line each. Both empty when
    // there is nothing to say.
    std::string headline, message;
    bool bypass = false;
    std::string bypass_help; // Bypass's tooltip: what bypass plays.
    // The playback settings as the plug-in gives them (messages.hpp); a
    // slider the user holds has the user's position, and a menu or a tick
    // box the user's choice until the plug-in says what it has.
    Slider gain, mix, width;
    Menu gain_mode, latency;
    TickBox match_loudness, report_filter_delay;
    // EDGE-20: the speakers' rows and the buttons beside the message as the
    // plug-in gives them; the box has the user's tick until the plug-in
    // says what it has.
    Speakers speakers;
    // EDGE-4: the two filters compared and the filter menu, as the plug-in
    // gives them; its boxes have the user's tick until it answers.
    Compared compared;
    FilterMenu filter_menu;
    // The window asks for a filter's name (Session::name()): the text box is
    // in the message's place, and the buttons beside it are filter_menu's.
    bool naming = false;
    // What a screen reader is to say when Update::say is set.
    std::string said;
    bool operator==(const Shown&) const = default;
};

class Session {
  public:
    // Says hello on `socket`, which stays the caller's to close.
    explicit Session(int socket);
    // Reads everything the plug-in has sent. Never blocks.
    struct Update {
        // shown() differs from what the window shows: from the last
        // summary, with the user's own Bypass change since then. Also set
        // by the plug-in's answer to text entered in a setting's box,
        // which the box is to show in place of the user's text.
        bool content = false;
        // The host hid the editor, restored a project or dealt with another
        // choice. The face closes the old dialog because its answer is stale.
        bool choice_over = false;
        // The plug-in has gone, or is another version: the program exits.
        bool ended = false;
        // A load finished: the face has the desktop's screen reader say
        // shown().said, once.
        bool say = false;
        // Text entered in a setting's box was not a number: the face
        // sounds the desktop's bell.
        bool refused = false;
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
    // `beside`: for a filter to compare with the one that plays.
    void choosing(bool beside = false);
    // The dialog's answer: the chosen path, or empty for none (cancelled).
    void choose(const std::string& path);
    // The user changed Bypass in the window: shown() has the new value
    // until the plug-in says what it has.
    void set_bypass(bool on);
    // What the user does to a playback setting (the plan's "The small
    // window's settings"): the plug-in works out the value and answers
    // with what it then has. A slider is held from the press to the
    // release, which a host records as one change; while it is held,
    // shown() keeps the position the user gave it.
    void slider_held(Setting setting);
    void slider_moved(Setting setting, std::uint32_t position); // 0 to `whole`.
    void slider_released(Setting setting);
    void slider_reset(Setting setting);                     // Its default again.
    void entered(Setting setting, const std::string& text); // In its box.
    void chosen(Setting setting, std::uint32_t entry);      // In its menu.
    void ticked(Setting setting, bool on);                  // Its box.
    // The user pressed a button of the speakers' rows or beside the
    // message, or changed the box. (Not beside a name asked for: named().)
    void pressed(Press::What what);
    // EDGE-4: the user pressed a side's button, changed a box of the
    // comparison or chose an item of the filter menu that sends its act.
    void play(std::size_t side);
    void match_levels(bool on);
    void match_timing(bool on);
    void act(const FilterItem& item);
    // The user chose the item that asks for a name: shown() asks for it
    // until named() has the text, or nothing where the user left it, or
    // until the plug-in has other filters or something of its own to ask.
    void name(const FilterItem& item);
    void named(const std::optional<std::string>& text);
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
    bool beside_ = false;
    std::string naming_;               // The act that waits for a name.
    std::uint64_t naming_request_ = 0; // And the summary's number then.
    // The buttons beside the message as the plug-in has them, and how often
    // a name was asked for.
    std::string yes_, no_;
    std::uint32_t asks_ = 0, named_ = 0;
    std::optional<std::uint32_t> answered_; // The question that name() answered.
    void buttons();
    void send_act(const Act& act);
    // The slider the user holds, with where the user has it.
    std::optional<Setting> held_;
    std::uint32_t held_at_ = 0;
    // The request number the held slider's drag began under. The rest of
    // the drag is sent under it, so that the plug-in drops a drag that a
    // restored project has overtaken, as it drops every change made
    // before the restore.
    std::uint64_t held_request_ = 0;
    // The newest summary's counts; none before the first, which says
    // and sounds nothing for what happened before the window opened.
    std::optional<std::uint32_t> said_count_, refused_;
    // Text was entered in a box since the newest summary: the next one is
    // its answer, to be shown whatever it says.
    bool entered_ = false;
    void send_edit(const Edit& edit, std::uint64_t number);
    Slider* slider(Setting setting) noexcept;
};
} // namespace convolver::window
