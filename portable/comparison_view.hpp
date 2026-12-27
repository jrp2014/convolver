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
struct ComparisonContent {
    bool shown = false;        // Two filters are held; nothing below applies otherwise.
    std::uint64_t filters = 0; // For what the user does here, ComparisonEdit::filters.
    std::string question;
    std::array<ComparisonSide, 2> sides;
    bool match_levels = false;
    // Shown only for filters 1 ms or more apart, or while it is on.
    bool timing_shown = false, timing_enabled = false, match_timing = false;
    std::string timing_help;
    bool operator==(const ComparisonContent&) const = default;
};
// `waiting`: HostMeters::waiting at `sample_rate`, while a filter asked for is
// still to be heard.
ComparisonContent comparison_content(const HostWindowFacts&,
                                     const std::optional<std::size_t>& waiting, int sample_rate);
std::string match_levels_help();

// What the line under it says in place of the filter's description: once a
// second filter has come, how to use the pair; and why something the user did
// there changed nothing. It goes when the user does something else there, the
// filters change or the window closes.
class ComparisonNote {
  public:
    // What the window has just read. The first reading never brings a note: a
    // project opened with two filters needs none.
    void read(const HostWindowFacts&);
    // The user did something in the comparison or its menu: `refused` as the
    // plug-in answered.
    void acted(const Advice& refused);
    const std::string& text() const noexcept {
        return note_;
    }

  private:
    std::optional<bool> active_;
    std::uint64_t filter_ = 0; // The request the note is about.
    std::string note_;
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
    bool operator==(const ComparisonItem&) const = default;
};
// None without a filter, but for Put Back.
std::vector<ComparisonItem> comparison_items(const HostWindowFacts&);
// What the file dialog for one to compare with is called, and says.
inline constexpr const char* compare_title = "Compare With Another Filter";
inline constexpr const char* compare_prompt = "Choose a filter to compare with the one that plays";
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
