// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// EDGE-4: what a window shows of two filters compared and what a user's action
// there means, apart from how a system draws it, so that every window says and
// does the same. Control thread only (a window's main thread).
#include "comparison_edit.hpp"
#include "window_model.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace convolver::view {

// One side of the comparison. A filter keeps its side, whichever plays: the
// one that does shows as a status, the other as the button that plays it.
struct ComparisonSide {
    std::uint32_t letter = 0;
    bool plays = false;
    bool enabled = false; // The button can be pressed.
    std::string title;    // "✓ Playing B · two.wav", "Play A · one.wav"
    std::string detail;   // "matched −1.6 dB · arrives 25.1 ms later"
    std::string help;     // The tooltip: the name whole, and what the detail means.
    std::string spoken;   // For screen readers.
    bool operator==(const ComparisonSide&) const = default;
};
// Under each of two versions of a file: the button that ends the comparison
// with that one playing, by removing the other side.
struct KeepButton {
    std::string title; // "Keep Before"
    std::string help, spoken;
    bool enabled = false;
    bool operator==(const KeepButton&) const = default;
};
// A button of the blind comparison, and the edit it sends.
struct BlindButton {
    ComparisonEdit::Kind kind = ComparisonEdit::Kind::play;
    const char* title = "";
    std::string help;
    bool enabled = false;
    bool operator==(const BlindButton&) const = default;
};
// Compare with…, under the side that does not play, while three filters or more
// are held: chooses which of the others is there. It plays nothing.
struct CompareWith {
    struct Choice {
        std::string title; // "C · three.wav"
        std::string help;
        bool checked = false; // The one there now.
        ComparisonEdit edit{};
        bool operator==(const Choice&) const = default;
    };
    bool shown = false;
    std::string help, spoken;
    std::vector<Choice> choices; // In letter order; not the one that plays.
    bool operator==(const CompareWith&) const = default;
};
inline constexpr const char* compare_with_title = "Compare with…";
struct ComparisonContent {
    bool shown = false;                   // Two filters are held; nothing below applies otherwise.
    std::uint64_t filters = 0;            // For what the user does here, ComparisonEdit::filters.
    std::string question, short_question; // Where the first finds no room.
    std::array<ComparisonSide, 2> sides;
    bool match_levels = false;
    // Shown only for filters 1 ms or more apart, or while it is on.
    bool timing_shown = false, timing_enabled = false, match_timing = false;
    std::string timing_help;
    // The sides are the version before of a file and the one now, whichever
    // plays, and `keep` shows under them.
    bool versions = false;
    std::array<KeepButton, 2> keep;
    CompareWith compare_with; // Never with `versions` or `blind`.
    // Start Blind Test, beside the question; while `blind`, the row of buttons
    // under the sides is there instead, with Match levels and Match timing
    // gone: what they do is settled until Reveal.
    BlindButton start;
    bool blind = false;
    std::array<BlindButton, 4> rounds;
    // What the keep button of side `i` sends.
    ComparisonEdit keeping(std::size_t i) const {
        return {.kind = ComparisonEdit::Kind::remove,
                .letter = sides[1 - i].letter,
                .filters = filters};
    }
    bool operator==(const ComparisonContent&) const = default;
};
// What Start Blind Test asks first, unless Match levels is on: `match` is the
// default button and sends the edit with `on`, `leave` without it.
struct BlindQuestion {
    std::string title, text;
    const char *match = "Match", *leave = "Don't Match";
};
std::optional<BlindQuestion> blind_question(const HostWindowFacts&);
// `waiting`: HostMeters::waiting at `sample_rate`, while a filter asked for is
// still to be heard.
ComparisonContent comparison_content(const HostWindowFacts&,
                                     const std::optional<std::size_t>& waiting, int sample_rate);
std::string match_levels_help();
// What a screen reader hears after an edit: `line` is the comparison's line as
// it then is. Empty when the change of side already says it.
std::string said_after(const ComparisonEdit&, const Advice& refused, bool versions,
                       const std::string& line);

// What the line under it says in place of the filter's description: once a
// second filter has come, how to use the pair, and once a third has, how to
// choose among them; and why something the user did
// there changed nothing. It goes when the user does something else there, the
// filters change or the window closes. Two versions of a file say all the while
// why they are there and, once one is kept, what became of the other. A blind
// comparison says how to go on and how many rounds are done, and what it hid
// once Reveal ends it.
class ComparisonNote {
  public:
    // What the window has just read. The first reading never brings a note: a
    // project opened with two filters needs none.
    // `watching`: Auto-Reload is on. `choices`: the menu has them, as for
    // comparison_items().
    void read(const HostWindowFacts&, bool watching = false, bool choices = false);
    // The user did something in the comparison or its menu: `refused` as the
    // plug-in answered.
    void acted(const Advice& refused);
    const std::string& text() const noexcept {
        return note_.empty() ? standing_ : note_;
    }
    // For its tooltip and a screen reader: more than fits its line.
    const std::string& whole() const noexcept {
        return note_.empty()            ? whole_.empty() ? standing_ : whole_
               : note_in_whole_.empty() ? note_
                                        : note_in_whole_;
    }

  private:
    std::optional<bool> active_;
    bool compares_versions_ = false;
    std::size_t others_ = 0;           // Those not compared.
    std::string standing_, whole_;     // What it says all the while.
    std::uint64_t filter_ = 0;         // The request the note is about.
    std::string note_, note_in_whole_; // The second only with more to say.
};

// An item of the Choose Filter menu, after the one that chooses a file.
struct ComparisonItem {
    std::string title, help;
    bool enabled = true, checked = false;
    bool separated = false; // A line before it.
    // What choosing it does: opens the file dialog for a filter to compare
    // with; asks for a name, `edit.name` being the present one; asks
    // clear_question(); or, with none of those, sends `edit`.
    enum class Does : std::uint8_t { edit, choose_file, ask_name, ask_first } does = Does::edit;
    ComparisonEdit edit{};
    std::string question{}; // name_question(), for ask_name.
    bool operator==(const ComparisonItem&) const = default;
};
// None without a filter, but for Put Back. `choices`: CompareWith's too, for a
// window without that button.
std::vector<ComparisonItem> comparison_items(const HostWindowFacts&, bool choices = false);
// What the file dialog for one to compare with is called, and says.
inline constexpr const char* compare_title = "Compare With Another Filter";
inline constexpr const char* compare_prompt = "Choose a filter to compare with the one that plays";
// The file of the filter that plays holds a newer version, which the user set
// aside, and how to compare it again: "The 19:47 version is on disk. Reload
// compares it.", in place of watch_note(); empty otherwise.
std::string newer_note(const HostWindowFacts&);
// What Reload does now: reload_help, or what it does to two versions.
std::string reload_tip(const HostWindowFacts&);
// "Choose File…", or with two filters "Replace This Filter…".
const char* choose_file_title(const HostWindowFacts&);

// Before Clear Matching where Gain cannot take the offset.
struct ClearQuestion {
    std::string title, text, button;
};
ClearQuestion clear_question(const HostWindowFacts&);
// What the window calls the dialog that asks for a slot's name.
std::string name_question(const ComparisonItem&);
inline constexpr const char* slot_name_help = "Leave it empty for the file's name.";
inline constexpr const char* slot_name_button = "Rename";
// A name typed there: without spaces at either end; empty for the file's.
std::string typed_slot_name(std::string_view text);
} // namespace convolver::view
