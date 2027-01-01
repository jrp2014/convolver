// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112 and VST3-13 (docs/project/plans/
// 2026-12-22-linux-plugin-window.md): the messages between a Convolver
// plug-in on Linux and its window program, the process of its own that shows
// the window's controls inside the host's plug-in window. The plug-in makes
// a socket pair and starts the program with one end (program.hpp); each
// message is one packet on it (SOCK_SEQPACKET), so a message arrives whole
// or not at all and neither side keeps half of one. A packet is the kind,
// four bytes with the low byte first, then the kind's payload.
//
// Who owns which state, how long it is valid and what a request's number
// means is in the plan's "Who owns what"; this file follows it.
//
// Internal between a plug-in and the program that ships beside it, as the
// Audio Unit's window properties are (plugins/au/view_properties.hpp): not a
// stable interface. Each side says hello with protocol_version first and
// stops when the other's differs.
#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace convolver::window {
inline constexpr std::uint32_t protocol_version = 12;
// The longest payload: well under what a socket's default buffer holds, so
// a packet this long can always be queued for a peer that is reading.
inline constexpr std::size_t most_payload = 136 * 1024;

enum class Kind : std::uint32_t {
    // Both ways, first. Payload: protocol_version (number()).
    hello = 1,
    // From the plug-in: everything the window shows (summary()), whole each
    // time, so a later one replaces an earlier one and none depends on
    // another having arrived.
    summary = 2,
    // From the program: its controls are in the host's window. Payload:
    // size(), the size its window needs for its opening content, in the
    // screen's pixels: only the program knows the desktop's scale and its
    // controls' sizes, so the plug-in asks the host for this size once.
    shown = 16,
    // From the program: the filter file the user chose. Payload:
    // request(), the request number the file dialog was opened under and
    // the path (UTF-8).
    load = 17,
    // From the program: the user set Bypass. Payload: request(), the
    // newest request number the program has and flag().
    set_bypass = 18,
    // From the program: why no window can be shown in this host's run at
    // all (no display is named, or the toolkit gave no X11 connection), as
    // text for the log. A toolkit that ends the program itself says
    // nothing: the plug-in sees a program that ended.
    failed = 19,
    // From the program: the host closed its window with the program's
    // window in it, so the program is ending. No payload.
    closed = 20,
    // From the program: it could not put its window in the host's this
    // time. The host's window was no longer there (closed while the program
    // was starting), or the display that is named did not answer, which it
    // may the next time (an X server with every place for a client taken
    // has one free again later). Payload: text for the log. Unlike
    // `failed`, nothing is held against the next opening.
    missed = 21,
    // From the program: what the user did to a playback setting. Payload:
    // request(), the newest request number the program has and edit().
    edit = 22,
    // From the program: a button or the box of the speakers' rows, or a
    // button beside the message (EDGE-20). Payload: request(), the newest
    // request number the program has and press().
    press = 23,
    // From the program: what the user did to the filters compared, or chose
    // in the filter menu (EDGE-4). Payload: request(), the newest request
    // number the program has and act().
    act = 24,
    // From the program: as `load`, for a file to compare with the filter
    // that plays.
    load_beside = 25,
};

struct Message {
    Kind kind = Kind::hello;
    std::string payload;
    bool operator==(const Message&) const = default;
};

// The small payloads, and back; the readers give nothing for a payload of
// another length (or, for a flag, another value).
std::string number(std::uint32_t value);
std::optional<std::uint32_t> read_number(std::string_view payload);
std::string flag(bool on);
std::optional<bool> read_flag(std::string_view payload);
struct Size {
    std::uint32_t width = 0, height = 0;
    bool operator==(const Size&) const = default;
};
std::string size(Size);
std::optional<Size> read_size(std::string_view payload);

// What the window shows, which the plug-in works out from its report with
// the shared window model (summary.hpp) and sends whole. Each text has a
// limit, and the limits together are less than one packet holds, so what
// plays, what was refused, why and how to recover always arrive, however
// long the filter list behind them.
// The limits, in bytes of UTF-8: `most_name` for the filter, the
// description, the status word and a setting's note and tooltips,
// `most_text` for each other text of the top line, `most_short` for a
// setting's name, unit, box and menu entries.
inline constexpr std::size_t most_name = 1024;
inline constexpr std::size_t most_text = 4096;
inline constexpr std::size_t most_short = 128;
inline constexpr std::size_t most_entries = 32;
// And for an `act`, and for the filter menu.
inline constexpr std::size_t most_act = 32;
// The menu's commands: Replace, Add, Compare With No Filter and each filter
// held but the two compared, then what the two can be told (four), Clear
// Matching and Put Back. The test in vst3.editor holds as many as there can be.
inline constexpr std::size_t most_items = 16;
// What stands before a problem's fix and its cause, as the window shows
// them and as a screen reader is given them.
inline constexpr const char* fix_label = "Fix: ";
inline constexpr const char* cause_label = "Cause: ";

// The playback settings. The last two are tick boxes: Match loudness beside
// the Gain mode menu and Report filter's delay beside Latency's.
enum class Setting : std::uint8_t {
    gain = 0,
    gain_mode = 1,
    mix = 2,
    latency = 3,
    width = 4,
    match_loudness = 5,
    report_filter_delay = 6,
};
inline constexpr std::size_t setting_count = 7;
constexpr bool is_menu(Setting s) noexcept {
    return s == Setting::gain_mode || s == Setting::latency;
}
constexpr bool is_box(Setting s) noexcept {
    return s == Setting::match_loudness || s == Setting::report_filter_delay;
}
// A slider's position: millionths along it, 0 to `whole`, so that what is
// sent is what arrives.
inline constexpr std::uint32_t whole = 1'000'000;
// Gain, Mix or Width as the window shows it.
struct Slider {
    std::string name;      // "Gain"
    std::string unit;      // " dB", "% wet"
    std::string low, high; // Under the slider's ends ("Dry", "Wet"); empty for none.
    std::string middle;    // And under its middle ("As recorded").
    std::uint32_t position = 0;
    // False while the setting takes no changes (Gain, while a Gain mode
    // sets it): the slider and box show a value the user cannot change.
    bool takes = true;
    std::string text;        // The box's text; "…" while a mode's gain is awaited.
    std::string spoken;      // What a screen reader reads for the value: "-6 dB".
    std::string slider_help; // The slider's tooltip.
    std::string box_help;    // The box's tooltip.
    std::string note;        // Under the row; empty for none.
    // The longest text the note can show: the window gives the note that
    // much room, so that a change of note moves no control.
    std::string note_room;
    bool operator==(const Slider&) const = default;
};
// Gain mode or Latency as the window shows it.
struct Menu {
    std::string name; // "Latency"
    std::string help; // The menu's tooltip.
    std::vector<std::string> entries;
    std::uint32_t chosen = 0; // An index into `entries`.
    std::string note;         // Beside or under the menu; empty for none.
    std::string note_room;    // As a slider's.
    bool operator==(const Menu&) const = default;
};

// EDGE-14, EDGE-13: Match loudness or Report filter's delay as the window
// shows it.
struct TickBox {
    std::string name; // "Match loudness"
    std::string help; // Its tooltip.
    bool ticked = false;
    std::string note;      // "takes off 27.9 dB first"; empty for none.
    std::string note_room; // As a slider's.
    bool operator==(const TickBox&) const = default;
};

// EDGE-20: what the project does with each speaker, as the window shows it:
// a row that says it in words, the box and the reset button; and the
// buttons beside the message above the settings.
struct Speakers {
    std::string name;              // "Speakers"
    std::string text;              // "Out 5, Left treble: muted; Out 6: -3.0 dB"
    std::string whole;             // The same with every output, for the row's tooltip.
    std::string text_room;         // As a note's `note_room`.
    std::string reset, reset_help; // "Reset All Alignment…"
    bool resets = false;           // There is something to reset.
    std::string box, box_help;     // "Never play unfiltered sound"
    bool ticked = false;
    // The message is a question or a notice to be read, with these buttons
    // beside it: "Reset" and "Cancel", "OK" alone, or none (empty).
    std::string yes, no;
    // Goes up with each new question and notice: an answer says which it
    // is for (Press), so that none is taken for a later one.
    std::uint32_t asks = 0;
    bool operator==(const Speakers&) const = default;
};

// EDGE-4: the two filters compared, as the window shows them, and the menu
// beside Choose Filter…. An `act` says what a control does: bytes that only
// the plug-in reads, which the program sends back as they came (Kind::act).
// They name the filters they were made for, so that one from an older
// summary is never taken for another filter's.
struct ComparedSide {
    bool plays = false;        // Shown as a status, not as a button.
    bool enabled = false;      // The button can be pressed.
    std::string title, detail; // "Play A · one.wav"; "matched −1.6 dB" under it.
    std::string help, spoken;  // The tooltip, and what a screen reader calls it.
    std::string act;           // Plays it.
    bool operator==(const ComparedSide&) const = default;
};
struct ComparedBox {
    std::string name, help; // "Match levels"
    bool shown = false, enabled = false, ticked = false;
    std::string tick, untick; // An act each.
    bool operator==(const ComparedBox&) const = default;
};
struct Compared {
    bool shown = false;   // Two filters are held; nothing else here applies otherwise.
    std::string question; // "Which do you prefer?"
    std::array<ComparedSide, 2> sides;
    ComparedBox levels, timing;
    bool operator==(const Compared&) const = default;
};
struct FilterItem {
    enum class Does : std::uint8_t {
        act = 0,    // Sends `act`.
        choose = 1, // Opens the file dialog, as Choose Filter… does,
        beside = 2, // or for a filter to compare with (Kind::load_beside).
        name = 3,   // Asks for a name, and sends `act` with it.
    };
    Does does = Does::act;
    std::string title, help; // The title says why, for one that is not enabled.
    bool enabled = true, checked = false;
    bool separated = false; // A line before it.
    std::string act;
    bool operator==(const FilterItem&) const = default;
};
struct FilterMenu {
    std::string name, help; // What a screen reader calls it, and its tooltip.
    std::vector<FilterItem> items;
    std::string beside_title; // The title of the file dialog for one to compare with.
    // What asks for a name: "Name for A:", the name to start from, what the
    // text box's tooltip says, and the buttons.
    std::string asks, now, asks_help, yes, no;
    bool operator==(const FilterMenu&) const = default;
};

// How the status is drawn beside its word, in the window model's terms
// (view::StatusSymbol and view::StatusTone, which say what each is for): the
// program holds no Convolver code to share them with.
enum class Mark : std::uint8_t {
    none = 0,
    active = 1,
    failed = 2,
    waiting = 3,
    fault = 4,
    bypassed = 5,
    empty = 6,
};
enum class Tone : std::uint8_t { plain = 0, positive = 1, failure = 2, warning = 3 };

struct Summary {
    // Changes on opening, hiding the editor, restoring the project or
    // handling a file choice. Each request carries the number it saw.
    std::uint64_t request = 0;
    // The oldest request number whose changes the plug-in still takes:
    // the project was restored at that number, and a change made under
    // an older one is dropped. The window lets go of a drag begun under
    // an older number, and of no other.
    std::uint64_t since = 0;
    bool bypass = false;
    std::string filter;      // The heading: the filter's name, or "No filter loaded".
    std::string description; // "2 in → 2 out · 48000 Hz · 1.37 s long"; empty without a filter.
    std::string status;      // The status word, "Active".
    std::string status_help; // Its tooltip: what it means and when it clears.
    Mark mark = Mark::none;  // The symbol beside it, and the symbol's colour.
    Tone tone = Tone::plain;
    // The problems area: "Problem: Could not load “a.wav”." (the kind as a
    // screen reader should hear it, then the headline), and under it what
    // still plays, the reason, the fix, the cause and a note. All empty
    // when there is nothing to say.
    std::string headline, plays, reason, fix, cause, note;
    std::string bypass_help; // Bypass's tooltip: what bypass plays.
    // The playback settings (the plan's "The small window's settings"),
    // each as the window shows it: the plug-in works out every text.
    Slider gain, mix, width;
    Menu gain_mode, latency;
    TickBox match_loudness, report_filter_delay;
    Speakers speakers;
    Compared compared;
    FilterMenu filter_menu;
    // What a screen reader is to say once (a finished load's outcome, or
    // a problem with all that the window shows under it), and how many
    // there have been: the program says it when the count goes up.
    std::string said;
    std::uint32_t said_count = 0;
    // How many of the user's changes were refused (a text typed in a
    // setting's box that is not a number, Manual chosen where it cannot go
    // as low as the gain that plays): the program sounds the desktop's
    // bell when it goes up.
    std::uint32_t refused = 0;
    bool operator==(const Summary&) const = default;
};
static_assert(3 * most_name + 8 * most_text + 11 * 4 + 11                 // The top line.
                      + 3 * (7 * most_short + 4 * most_name + 11 * 4 + 5) // The sliders.
                      + 2 * ((1 + most_entries) * most_short + 3 * most_name +
                             (4 + most_entries) * 4 + 8)                        // The menus.
                      + 2 * (most_short + 3 * most_name + 4 * 4 + 1)            // The tick boxes.
                      + 5 * most_short + 4 * most_name + most_text + 10 * 4 + 6 // The speakers.
                      + 1 + most_short + 4                                      // The comparison:
                      + 2 * (2 + 4 * most_name + most_act + 5 * 4)              // its sides
                      + 2 * (3 + most_short + most_name + 2 * most_act + 4 * 4) // and boxes.
                      + most_items * (4 + 2 * most_name + most_act + 3 * 4) + 4 // The filter menu.
                      + 4 * most_short + 4 * most_name + 8 * 4                  //
                      + most_name + 4 + 16                                      // What is said.
                  <= most_payload,
              "a summary must fit one packet whatever its texts");
// `text` if it is within `most` bytes, else its start, cut between
// characters, with an ellipsis: `most` bytes or fewer.
std::string clipped(std::string_view text, std::size_t most);
// The payload, with each text clipped to its limit, and back: nothing for
// bytes that are not a summary.
std::string summary(const Summary&);
std::optional<Summary> read_summary(std::string_view payload);

// A request from the window: the request number it was made under, then
// what is asked (a path, or a flag()).
struct Request {
    std::uint64_t number = 0;
    std::string what;
    bool operator==(const Request&) const = default;
};
std::string request(std::uint64_t number, std::string_view what);
std::optional<Request> read_request(std::string_view payload);

// What the user did to a playback setting, as a request's `what`. The
// program sends no value of its own making: a slider's position, a menu's
// entry or the text of a box, which the plug-in reads.
struct Edit {
    enum class Action : std::uint8_t {
        begin = 1,  // A slider is held: the start of one change, as a host records it.
        move = 2,   // The slider is at `position`.
        end = 3,    // The slider was let go.
        reset = 4,  // The slider is to have its default again.
        choose = 5, // The menu's entry `entry` was chosen.
        typed = 6,  // `text` was entered in the slider's box.
        tick = 7,   // The tick box was ticked,
        untick = 8, // and cleared.
    };
    Setting setting = Setting::gain;
    Action action = Action::begin;
    std::uint32_t position = 0; // For move: 0 to `whole`.
    std::uint32_t entry = 0;    // For choose.
    std::string text;           // For typed: `most_short` bytes or fewer.
    bool operator==(const Edit&) const = default;
};
// Nothing for bytes that are not an edit: an action a slider, a menu or a
// tick box does not have, a position past the slider's end, or a text too long.
std::string edit(const Edit&);
std::optional<Edit> read_edit(std::string_view what);

// What the user pressed in the speakers' rows or beside the message, as a
// request's `what`. The program asks nothing itself: the plug-in answers
// `reset` and `untick` with the question that the window then shows.
struct Press {
    enum class What : std::uint8_t {
        reset = 1,  // Reset All Alignment…
        tick = 2,   // The box, to be ticked,
        untick = 3, // and to be cleared.
        yes = 4,    // The message's button that does it (Speakers::yes),
        no = 5,     // and the one that does not.
    };
    What what = What::no;
    std::uint32_t asks = 0; // For yes and no: the Speakers::asks answered.
    bool operator==(const Press&) const = default;
};
std::string press(const Press&);
std::optional<Press> read_press(std::string_view what);
// Kind::act: an act of the newest summary, with the name the user typed for
// one that asks for a name.
struct Act {
    std::string act, name;
    bool operator==(const Act&) const = default;
};
std::string act(const Act&);
std::optional<Act> read_act(std::string_view what);

// A message as its packet, and back: nothing for a packet shorter than a
// kind, with a kind this version does not know, or longer than most_payload
// allows. packet() throws std::length_error for a payload over most_payload.
std::string packet(Kind kind, std::string_view payload);
std::optional<Message> read_packet(std::string_view bytes);

// Sending and receiving on the socket `fd`.
enum class Wait {
    never,    // The plug-in's side, on the host's UI thread: never block it.
    for_room, // The program's side: wait while the plug-in is busy.
};
enum class Sent {
    sent,
    // With Wait::never: the other side is not reading just now. Nothing
    // was sent; the same or a newer message can be tried later.
    no_room,
    gone, // The other side has gone, or the payload is too long.
};
// Never raises SIGPIPE.
Sent send(int fd, Kind kind, std::string_view payload, Wait wait) noexcept;
enum class Received {
    message,    // `out` holds it.
    nothing,    // Nothing waits to be read.
    ended,      // The other side closed its end.
    unreadable, // The other side sent what read_packet() refuses: stop listening to it.
};
// Never blocks. May throw std::bad_alloc.
Received receive(int fd, Message& out);
} // namespace convolver::window
