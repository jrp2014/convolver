// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// EDGE-20: what the Speakers workspace shows and what a user's action there
// means, apart from how a system draws it, so that every window says and does
// the same (docs/archive/plans/2026-12-26-outputs-panel.md). A window draws a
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

// Whether some output has a speaker's name, the filter's or the user's, so
// that the workspace is "Speakers" and not "Outputs" (workspace_name()).
bool speakers_named(const HostWindowFacts&);

struct OutputRow {
    std::size_t output = 0; // From 0, as OutputEdit has it.
    std::string name;       // speaker_name()
    std::string number;     // "Out 3"; empty when that is the name.
    std::string feed;       // "In 1 delayed 1 frame"; empty without a filter.
    std::string level;      // "−10.1 dBFS now, peak −3.2 dBFS"; empty before the meters.
    std::string adjusted;   // "−3.0 dB, 0.46 ms (22 samples), inverted"; Mute has its box.
    // The row's lines: its name with its number ("Left treble · Out 5"), then
    // under its level what feeds it, its adjustments and why it is silent.
    std::string title, details;
    bool active = false;          // Receiving audio now.
    double bar = 0, bar_peak = 0; // Its level bar (OutputMeterRow).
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
    // Under the summary, above the rows: OutputMeterContent's.
    std::string input, input_help;
    bool input_over = false;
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
// The row that is selected, for the output the user last chose here or in
// Response's legend: that one, or the first when the filter lacks it.
std::size_t selected_row(const OutputsContent&, std::size_t output);
// What a window changes to show `now` where it shows `shown` (nothing yet
// when it has just opened). Only a change of the outputs themselves lays the
// rows out again: a level, a setting or the summary changes in place.
struct OutputsUpdate {
    bool lay_out = false;
    bool announce = false; // Newly over full scale while the window is open.
};
OutputsUpdate outputs_update(const std::optional<OutputsContent>& shown, const OutputsContent& now);
// The view bar's Speakers button: its name ("Outputs" while no output has a
// speaker's), after a warning sign while samples are over full scale or a dot
// while an output is muted, and the tooltip that says which. `beside`: Speakers
// has no button, as it stands beside Response, whose button then has the sign,
// also while Details hides them both.
struct SpeakersTab {
    std::string title, help;
    bool operator==(const SpeakersTab&) const = default;
};
SpeakersTab speakers_tab(const HostWindowFacts&, const OutputsContent&, bool beside = false);

// The Adjust box.
enum class DelayUnit { ms, samples };
// The unit the user last chose, for the next window too, until the host's
// program ends (as chosen_workspace()).
DelayUnit& chosen_delay_unit();
struct AdjustContent {
    std::string heading;     // "Adjust Left treble"
    std::string trim;        // "−3.0"
    std::string delay;       // In the unit chosen: "0.458" or "22".
    std::string delay_other; // In the other: "22 samples" or "0.458 ms"; empty with no rate.
    bool inverted = false;
    bool adjusted = false; // Reset Alignment… has something to reset.
    std::string name;      // The user's; empty for none, which shows `name_hint`, greyed.
    std::string name_hint; // What it is called without: "Front left", "Out 5".
    // For screen readers.
    std::string trim_label, delay_label, polarity_label, name_label, reset_label;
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
// Name: spaces at either end are dropped, and an empty name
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
// What to do with the answer yes, given while a load or the host may have
// changed the settings: `asked` as it would be asked now. Its edit is sent
// only if that is the same; another is asked again, and nothing is done when
// nothing is left to ask.
std::optional<OutputQuestion> question_now(const OutputQuestion& asked, const HostWindowFacts&);

// What the problems area says in every view while there is no problem of the
// filter's own: what a load did to the settings, until it is read, or a solo,
// which nothing but its button ends.
struct OutputsNotice {
    std::string text, button;
    // Show Speakers opens the workspace as well as sending `edit`.
    bool shows_outputs = false;
    OutputEdit edit;
    bool operator==(const OutputsNotice&) const = default;
};
std::optional<OutputsNotice> outputs_notice(const HostWindowFacts&);
// The problems area's message with that notice: `message` (top_message()'s),
// with the notice's words after its own, or without one the notice alone. Both
// notices show where both apply.
// `outputs_shown`: Speakers is open. A solo is then said under its rows
// (outputs_line()), beside Clear Solo, so that soloing one output after
// another moves no box from under the pointer.
std::optional<TopMessage> outputs_message(std::optional<TopMessage> message, const HostWindowFacts&,
                                          bool outputs_shown);
// What every output does, in words, for a window without the rows (the one on
// Linux): "Out 5, Left treble: muted; Out 6: -3.0 dB", or that no speaker is
// adjusted. An output that the filter lacks is said to be unused. `text` is
// for adjusted_words_room()'s room: after as many outputs as fit it counts
// the rest ("; and 4 more"), and it shortens a long name.
// `whole` has every output and name, for a tooltip.
struct AdjustedWords {
    std::string text, whole;
    bool adjusted = false; // Reset All Alignment… has something to reset.
    bool operator==(const AdjustedWords&) const = default;
};
AdjustedWords adjusted_words(const HostWindowFacts&);
std::string adjusted_words_room();
// "Left treble is muted."; empty with nothing muted.
std::string muted_words(const HostWindowFacts&);
// Beside the rows while a filter just loaded is not heard yet: what the user
// makes louder is heard with it (HostMeters::waiting). Empty otherwise.
std::string waiting_note(const std::optional<HostMeters>&);
// At the end of the filter's description while Bypass is on, in place of the
// watch note; empty with nothing adjusted.
std::string bypass_note(const HostWindowFacts&, bool bypassed);
// The line under the Adjust box, the first that applies: why what was typed
// was refused, a solo, that a filter just loaded is not heard yet, what to do
// about samples over full scale, the settings this filter does not use, or
// what the levels measure. Its room is that of the longest
// (outputs_line_texts()), so nothing moves; a longer text (many names) is
// whole in its tooltip.
struct OutputsLine {
    std::string text, help;
    bool warning = false; // After a warning sign, in the warning colour.
    bool operator==(const OutputsLine&) const = default;
};
OutputsLine outputs_line(const HostWindowFacts&, const OutputsContent&,
                         const std::optional<HostMeters>&, const Advice& refused);
std::vector<std::string> outputs_line_texts();

// Save Aligned Copy…, in the Choose Filter menu with the other things done to
// the filter's file. `help`: what it does, or in a few words why it cannot.
struct AlignedCopyItem {
    bool enabled = false;
    std::string help;
    bool operator==(const AlignedCopyItem&) const = default;
};
AlignedCopyItem aligned_copy_item(const HostWindowFacts&);
// What the window says once it has tried: why no copy was written, with OK
// alone, or that one was, with `button` to use it and Not Now.
struct AlignedCopyMessage {
    std::string title, text;
    std::string button; // Empty for OK alone.
    bool operator==(const AlignedCopyMessage&) const = default;
};
AlignedCopyMessage aligned_copy_refused(const Advice&);
// EDGE-19: the same dialog for files that make no one filter
// (FilterChoice::refusal).
AlignedCopyMessage files_refused(const Advice&);
// `path`: the copy, as it was saved.
AlignedCopyMessage aligned_copy_saved(const HostWindowFacts&, const std::string& path);

namespace words {
inline constexpr const char* save_aligned_copy = "Save Aligned Copy…";
inline constexpr const char* save_aligned_title = "Save Aligned Copy";
inline constexpr const char* save_button = "Save";
inline constexpr const char* not_now = "Not Now";
inline constexpr const char* mute = "Mute";
inline constexpr const char* solo = "Solo";
inline constexpr const char* trim = "Trim";
inline constexpr const char* delay = "Delay";
inline constexpr const char* milliseconds = "ms";
inline constexpr const char* samples = "samples";
inline constexpr const char* polarity = "Polarity";
inline constexpr const char* normal = "Normal";
inline constexpr const char* inverted = "Inverted";
inline constexpr const char* name = "Name";
inline constexpr const char* reset_alignment = "Reset Alignment…";
inline constexpr const char* reset_all_alignment = "Reset All Alignment…";
inline constexpr const char* never_unfiltered = "Never play unfiltered sound";
inline constexpr const char* ok = "OK"; // A notice, read in Speakers itself.
inline constexpr const char* cancel = "Cancel";
} // namespace words

// Tooltips, the same in every window.
extern const char* const mute_help;
extern const char* const solo_help;
extern const char* const trim_help;
extern const char* const delay_help;
extern const char* const polarity_help;
extern const char* const name_help;
extern const char* const reset_alignment_help;
extern const char* const reset_all_help;
extern const char* const clear_solo_help;
extern const char* const never_unfiltered_help;
} // namespace convolver::view
