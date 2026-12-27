// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// EDGE-20: what the Speakers workspace shows and what a user's action there
// means, apart from how a system draws it, so that every window says and does
// the same (docs/project/plans/2026-12-26-outputs-panel.md). A window draws a
// row for each output and one Adjust box for the selected row, and sends each
// OutputEdit given here to its plug-in. Control thread only (a window's main
// thread).
#include "output_settings.hpp"
#include "window_model.hpp"
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace convolver::view {

// What output `c` is called: the user's name, else the filter's or the host's
// label ("Front left"), else "Out 3".
std::string speaker_name(const std::vector<HostOutput>& outputs, const HostOutputs& own,
                         std::size_t c);

struct OutputRow {
    std::size_t output = 0; // From 0, as OutputEdit has it.
    std::string name;       // speaker_name()
    std::string number;     // "Out 3"; empty when that is the name.
    std::string feed;       // "In 1 delayed 1 frame"; empty without a filter.
    std::string level;      // "−10.1 dBFS now, peak −3.2 dBFS"; empty before the meters.
    std::string adjusted;   // "−3.0 dB, 0.46 ms (22 samples), inverted"; Mute has its box.
    bool active = false;    // Receiving audio now.
    bool muted = false;
    bool soloed = false;
    bool silenced = false; // Another output is soloed and this one is not.
    // What a screen reader calls the row's boxes: "Mute, Left treble".
    std::string mute_label, solo_label;
    bool operator==(const OutputRow&) const = default;
};
struct OutputsContent {
    std::string summary; // The meters', or what to expect while nothing is measured.
    bool over = false;   // Samples went over full scale: clip_advice() applies.
    std::vector<OutputRow> rows;
    // "Not used by this filter: Out 7: muted."; empty for none.
    std::string unused;
    bool named = false;            // Some row has a speaker's name (workspace_name()).
    bool adjusted = false;         // Reset All Alignment… has something to reset.
    bool soloed = false;           // Clear Solo shows.
    bool never_unfiltered = false; // The box above the rows.
    bool operator==(const OutputsContent&) const = default;
};
// A row for every output of the filter, or without one for every output the
// meters list. `meters` lists as many as its reader was made for.
OutputsContent outputs_content(const HostWindowFacts&, const OutputMeterContent& meters);

// The Adjust box.
enum class DelayUnit { ms, samples };
struct AdjustContent {
    std::string heading;     // "Adjust Left treble"
    std::string trim;        // "−3.0"
    std::string delay;       // In the unit chosen: "0.458" or "22".
    std::string delay_other; // In the other: "22 samples" or "0.458 ms"; empty with no rate.
    bool inverted = false;
    bool adjusted = false; // Reset Alignment… has something to reset.
    std::string trim_label, delay_label, polarity_label, reset_label; // For screen readers.
    bool operator==(const AdjustContent&) const = default;
};
AdjustContent adjust_content(const HostWindowFacts&, std::size_t output, DelayUnit);

// What typing in one of its boxes means once Return is pressed or the box is
// left. A window that took no typing since it last wrote the box asks nothing
// (SettingEdits::typed()).
struct TypedOutput {
    std::optional<OutputEdit> edit; // What to send.
    // Why nothing is sent, to say beside the box. Without either, the text
    // is not a number: the window beeps and writes the value back.
    Advice refused;
};
TypedOutput typed_trim(std::size_t output, std::string_view text);
// `sample_rate`: the report's; 0 before the host starts, when samples say nothing.
TypedOutput typed_delay(std::size_t output, std::string_view text, DelayUnit, int sample_rate);
// Rename Speaker…: spaces at either end are dropped, and an empty name
// returns to the filter's.
TypedOutput typed_name(std::size_t output, std::string_view text);

// What the window asks before it does something that can make a speaker play
// louder than it does now.
struct OutputQuestion {
    std::string title, text;
    std::string button; // Does it; Cancel is the default button.
    OutputEdit edit;
    bool operator==(const OutputQuestion&) const = default;
};
// Reset Alignment… for one output, or for all of them; nothing when there is
// nothing to reset.
std::optional<OutputQuestion> reset_question(const HostWindowFacts&,
                                             std::optional<std::size_t> output);
// Unticking "Never play unfiltered sound". Ticking it never asks.
OutputQuestion unprotect_question();

// What the problems area says in every view while there is no problem of the
// filter's own: a solo, which nothing but its button ends, or what a load did
// to the settings.
struct OutputsNotice {
    std::string text, button;
    // Show Speakers opens the workspace as well as sending `edit`.
    bool shows_outputs = false;
    OutputEdit edit;
    bool operator==(const OutputsNotice&) const = default;
};
std::optional<OutputsNotice> outputs_notice(const HostWindowFacts&);
// The mark on the view bar's Speakers button, and its tooltip: "Left treble is
// muted."; empty with nothing muted.
std::string muted_words(const HostWindowFacts&);
// Beside the rows while a filter just loaded is not heard yet: what the user
// makes louder is heard with it (HostMeters::waiting). Empty otherwise.
std::string waiting_note(const std::optional<HostMeters>&);
// Under the heading while Bypass is on; empty with nothing adjusted.
std::string bypass_note(const HostWindowFacts&, bool bypassed);

namespace words {
inline constexpr const char* mute = "Mute";
inline constexpr const char* solo = "Solo";
inline constexpr const char* clear_solo = "Clear Solo";
inline constexpr const char* trim = "Trim";
inline constexpr const char* delay = "Delay";
inline constexpr const char* milliseconds = "ms";
inline constexpr const char* samples = "samples";
inline constexpr const char* polarity = "Polarity";
inline constexpr const char* normal = "Normal";
inline constexpr const char* inverted = "Inverted";
inline constexpr const char* rename_speaker = "Rename Speaker…";
inline constexpr const char* reset_alignment = "Reset Alignment…";
inline constexpr const char* reset_all_alignment = "Reset All Alignment…";
inline constexpr const char* never_unfiltered = "Never play unfiltered sound";
} // namespace words

// Tooltips, the same in every window.
extern const char* const mute_help;
extern const char* const solo_help;
extern const char* const trim_help;
extern const char* const delay_help;
extern const char* const polarity_help;
extern const char* const never_unfiltered_help;
} // namespace convolver::view
