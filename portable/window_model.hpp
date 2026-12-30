// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// PLUG-34: what Convolver's window does, apart from how a system draws it
// (docs/project/plans/2026-11-10-windows-linux-plugin-windows.md#what-comes-first).
// Each system's window (AppKit on macOS, Win32 on Windows) reads the
// report (HostReport, decode_report() in host_report_codec.hpp), asks this file what
// to show and what a user's action means, and keeps only its controls and
// layout, so every window behaves the same. Control thread only (a window's
// main thread): never from audio processing.
#include "gain_rules.hpp"
#include "host_report.hpp"
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace convolver::view {

// PLUG-73: the layout both windows share, in macOS points and in Windows
// units of 1/96 inch (each window scales them to its screen): one column
// top to bottom, the form's labels right-aligned with a colon. `width` is
// the smallest width and the one the window opens at until it is given
// another (EDGE-2: as wide as the user makes it where the host lets them
// resize it); the height is the one it is given (frame_layout()). `inner`
// and the widths made from it are at the smallest width: a wider window
// adds its extra width to the plot, the tables and the file names, while
// prose and the settings keep to a readable width (reading_width()).
namespace layout {
inline constexpr double width = 560;
// No limit of design (jrp, 21 December 2026, removing the 1,600 of the
// plan's test range): only beyond any screen (an 8K display is 7,680 pixels
// wide), so that a size in pixels at 400% scaling still fits the 16-bit
// sizes Windows messages carry.
inline constexpr double most_width = 8000;
// EDGE-2 (jrp, 21 December 2026): "readability the constraint on the
// contents": a line of prose holds about this many characters at most.
inline constexpr double line_characters = 75;
inline constexpr double margin = 20;
inline constexpr double inner = width - 2 * margin;
inline constexpr double form_label = 64; // "Latency:" and the other form labels.
inline constexpr double form_gap = 10;   // Between a form label and its row.
inline constexpr double form_content = inner - form_label - form_gap; // The rest of a row.
inline constexpr double fact_label = 140; // "Host audio settings", the widest fact label (DIAG-28).
inline constexpr double padding = 10;     // Inside the box round a problem.
inline constexpr double most_text = 200;  // A longer message scrolls.
inline constexpr double value_box = 56;   // A setting's typed value.
inline constexpr double unit_width = 40;  // Its unit after it.
// PLUG-110: the top line's gaps, after Choose Filter and before Bypass.
inline constexpr double after_choose = 10;
// EDGE-19: Previous and Next, joined, between Choose Filter and the name.
inline constexpr double before_steps = 8;
inline constexpr double step_button = 26; // Each one's width.
inline constexpr double least_name = 40;  // Beside them.
inline constexpr double before_bypass = 14;
// The body's, top to bottom: under the filter's description (one line,
// its room kept while there is no filter, so the bar never moves), under
// the workspace bar when a problem follows, under the problem to the line
// that sets it apart from the workspace, that line's own, and above the
// workspace (after the bar, or after that line).
inline constexpr double under_description = 8;
inline constexpr double under_bar = 10;
inline constexpr double under_problem = 10;
inline constexpr double problem_line = 1;
inline constexpr double above_workspace = 12;
// EDGE-2: between Response and Speakers beside it.
inline constexpr double column_gap = 20;
} // namespace layout

// PLUG-73: how often each window reads the report while it is on screen,
// checks the filter's files while Auto-Reload While Window Is Open is on, and
// how long the "Copied" confirmation shows beside a copy button.
inline constexpr int refresh_ms = 500;
inline constexpr int files_ms = 1000;
inline constexpr int copied_ms = 2000;

// How the status is drawn beside its word, which is always written too, so
// the colour and symbol are never the only signal.
enum class StatusTone {
    plain,    // No filter, Waiting for host, Bypassed, or no report.
    positive, // Active with no problem of its own.
    failure,  // Load failed.
    warning,  // Audio fault, Mismatch (PLUG-52: it plays silence), or Waiting for
              // host or Active with a problem of its own (DIAG-39; Active
              // then shows StatusSymbol::fault).
};
enum class StatusSymbol { none, active, failed, waiting, fault, bypassed, empty };

// The button that carries out the fix, highlighted; never the default button,
// so Return still goes to the host.
// EDGE-20: the last two are what the user did in Speakers, and what a load did
// to that (outputs_message(), outputs_view.hpp).
// EDGE-19: step_through is for a folder of several filters, and stands beside
// Choose File… (WindowContent::several_filters is the folder).
enum class WindowAction {
    none,
    choose_filter,
    copy_diagnostics,
    clear_solo,
    show_speakers,
    step_through
};

// PLUG-45: what a window's Try an Example has: no such menu (the Linux
// window, which takes no dropped file either), a menu whose examples are
// not where the bundle or package puts them, or the examples.
enum class Examples { none, missing, listed };

// Everything the window shows, from one report. Equal contents need no
// redraw, so a refresh keeps a selection in the text.
struct WindowContent : HostWindowFacts {
    bool available = false;           // False: the plug-in gave no report.
    std::optional<HostStatus> status; // Empty without a report.
    std::string status_name;
    // PLUG-52: the status word's tooltip: what it means and when it clears.
    std::string status_help;
    StatusTone tone = StatusTone::plain;
    StatusSymbol symbol = StatusSymbol::none;
    // DIAG-2's message: the problem (in a box tinted with the status colour
    // when there is one), what plays, its cause and fix; then a note.
    std::string problem, plays, cause, fix, note;
    WindowAction action = WindowAction::none;
    // PLUG-119: nothing is loaded and this window can load a file and has
    // Try an Example, so the message offers both, side by side.
    bool start = false;
    bool facts_shown = false;
    // DIAG-17: the Bypass button's tooltip: what bypass plays, by the rule
    // Status follows (silence where there is no dry signal), so it never says
    // audio passes while Status says the outputs are silent.
    std::string bypass_help;
    bool message_shown() const {
        return !problem.empty() || !plays.empty() || !cause.empty() || !fix.empty() ||
               !note.empty();
    }
    StatusTone message_tone() const {
        return filter_refused.empty() ? tone : StatusTone::failure;
    }
    bool boxed() const {
        return !problem.empty();
    }
    bool operator==(const WindowContent&) const = default;
};

// What to show for `report` (nullptr: the plug-in could not give one).
// `can_load` says whether this window can load a file (Choose File…, a drop): it
// keeps the Choose action. With no filter loaded the window leads with
// what to do, and names the examples only where it lists them (PLUG-94,
// PLUG-119).
WindowContent window_content(const HostReport* report, bool can_load, Examples examples);

// The time a Latency choice of `frames` adds at the host's rate ("Adds 5.3
// ms"), and "pending: the previous latency still plays" while `waits`, or
// "applies when the host next starts the plug-in" while `next_start` (the host has the plug-in
// stopped, AU-19); "No added delay" for none (PLUG-52); empty when there is nothing to say (no rate
// yet and neither). EDGE-13: with `filter_ms`, the filter's own delay the host
// is told too (HostReverb::delay_ms), the sum it is told instead: "Reports
// 682.7 ms: the filter's own delay".
std::string latency_note(double frames, int sample_rate, bool waits, bool next_start,
                         const std::optional<double>& filter_ms = {});
// The note for a window menu item, in the host's published latency order.
std::string latency_choice_note(std::ptrdiff_t index, int sample_rate, bool waits, bool next_start,
                                const std::optional<double>& filter_ms = {});

// PLUG-52: the window's Gain slider has a taper, so most of its travel is
// between -30 and +12 dB where Gain is set, and the rest of min_gain_db to
// max_gain_db is at its ends. gain_position() is the slider's position (0 to
// 1) for a gain in dB, clamped to that range; gain_at_position() the gain
// for a position. Only the window's slider: the Gain parameter, automation
// and saved state keep decibels, and hosts' own sliders stay linear.
double gain_position(double db);
double gain_at_position(double position);

// PLUG-76: the height of a shown message: its own height, up to `most`,
// beyond which it scrolls; 0 when empty (reverses PLUG-52's fixed slot).
double message_height(double text, double most);

// EDGE-2: the width the window takes when it is given `given` (0 or less:
// none given), no less than layout::width (and within layout::most_width).
double window_width(double given);

// EDGE-2: the readable width: of the window's content (`wide`), the part
// that prose (messages, notes, Technical details) and the settings' rows,
// which keep their controls together, take: at most a line of
// layout::line_characters characters of `character` average width, but
// never narrower than at the least width (`wide` less the window's `extra`
// width over it), so in practice the width they have in the smallest
// window. Each part inside keeps its fixed amount less than it.
double reading_width(double wide, double extra, double character);

// PLUG-110: the stable frame (the plan's layout policy, jrp's decisions of
// 21 December 2026). The window's size is given by the user or the host and
// never follows what it shows: the top line (with Bypass) keeps the top
// edge, playback the bottom edge, and the workspace takes the height
// between them and scrolls as one. Each system measures its own controls,
// in these units (each window scales them to its screen), and lays them out
// as frame_layout() says.
inline constexpr double opening_height =
    640;                                  // The first window's, with opening width layout::width.
inline constexpr double least_plot = 110; // The plot gives up height down to this.
// EDGE-4: more with the difference between two filters under it.
inline constexpr double least_difference_plot = 160;
// The workspace's visible height that the least window height leaves, and
// the least below which everything under the top line scrolls instead.
inline constexpr double least_workspace = 120;
inline constexpr double shortest_workspace = 48;

// PLUG-119: the cue over the workspace's edge that has more beyond it: a
// fade to the window's colour this high, or in high contrast a line.
inline constexpr double more_fade = 20;

struct FrameLayout;
struct FrameNeeds {
    double height = 0;   // The window's height, as the user or the host gave it.
    double top_line = 0; // From the top edge to under the line with Bypass.
    // The rest of the top, the explanation left out (the workspace bar,
    // the problems area's headline and box, the description), with the
    // gaps after each.
    double top = 0;
    // The problems area's explanation: its whole text's height (0: none),
    // what of it stays in view however short the window (through the
    // fix, and at least three lines; no more than the whole), and the
    // least of that it keeps when a reason is too long for the window
    // (three lines: the rest scrolls in the explanation, so a window at
    // its least height or taller is never forced).
    double explanation = 0;
    double keep = 0;
    double least_keep = 0;
    double workspace = 0;           // The shown workspace's whole height, its plot at `plot`.
    double plot = 0;                // The plot's own height in it (0: no plot).
    double plot_least = least_plot; // The height it gives up down to.
    // PLUG-134, PLUG-136: what stands over the plot in the workspace, and the
    // least height the plot can be drawn at (0: cut like the rest where the
    // workspace scrolls). A plot that the workspace's edge would cut, or its
    // cue fade (more_fade), gives up height down to this; with less room
    // still, it starts under the edge, low enough to stand whole between the
    // cues at both edges once scrolled to.
    double above_plot = 0;
    double plot_whole = 0; // Also while held, where the plot held is shorter.
    // EDGE-20: in Speakers, the list of outputs stands in the plot's place:
    // no taller than its rows, as it scrolls them itself. False for a plot,
    // which takes all the room there is.
    bool list = false;
    double playback = 0; // Playback's fixed height, its gaps and the bottom margin included.
    // The layout the window has, while only the workspace's own content
    // has changed since (a disclosure, Speakers' rows, an analysis
    // arriving): the explanation and the plot keep their heights and the
    // workspace scrolls, or leaves room at its foot, so nothing in view
    // moves, the disclosure clicked included. Null when the window's size,
    // the message, the workspace shown or the rest of the top has changed,
    // or an analysis has drawn its first answer: the height is then shared
    // out again.
    const FrameLayout* held = nullptr;
    // With `held`, after a choice made above the plot (Response's View or
    // Input): the plot takes the room left again, as nothing above it moves.
    bool refill = false;
};
struct FrameLayout {
    double explanation = 0; // Shorter than its text: the explanation scrolls.
    double plot = 0;
    // PLUG-136: the room left over the plot, for words::plot_below, which puts
    // all of the plot under the workspace's edge; 0 while it has room.
    double before_plot = 0;
    // The cues' height at the workspace's edges: lower where the plot, scrolled
    // to, would leave no room for the whole of both beside it.
    double fade = more_fade;
    double workspace = 0; // The workspace's visible height.
    double content = 0;   // Its whole height: taller than `workspace`, it scrolls.
    // Everything under the top line: taller than the window leaves it (a
    // host forced the window below its least), all of it scrolls as one,
    // the workspace whole inside it.
    double body = 0;
    bool forced = false;
    bool workspace_scrolls() const {
        return content > workspace + 0.5;
    }
    bool operator==(const FrameLayout&) const = default;
};
FrameLayout frame_layout(const FrameNeeds& needs);

// The explanation's heights FrameNeeds takes, from the window's measures
// of its text: `whole` all of it, `through_fix` kept_message()'s, and
// `three_lines` three lines of it, each with the insets the window gives
// its text. It keeps what kept_message() holds and at least three lines,
// never more than the whole; a reason too long for the window keeps the
// three lines.
struct ExplanationHeights {
    double whole = 0;
    double keep = 0;
    double least_keep = 0;
    bool operator==(const ExplanationHeights&) const = default;
};
ExplanationHeights explanation_heights(double whole, double through_fix, double three_lines);

// The least height a window gives its host, from its controls' measured
// heights at the system's text size, never from what shows: the top line
// with its gaps; the workspace bar; a problem whose headline takes two
// lines (`headline` is one) in its box (`box`: its border, padding and the
// gap between headline and explanation), with three lines of explanation;
// a description of one line; a workspace of least_workspace; and
// playback, its gaps included.
struct LeastParts {
    double top_line = 0;
    double bar = 0;
    double headline = 0;
    double box = 0;
    double three_lines = 0;
    double description = 0;
    double playback = 0;
};
double least_height(const LeastParts& parts);

// What of the top line a window has room for, from the parts' measured
// widths (0: not shown) and the room inside its margins: Bypass always,
// at the end; Previous and Next (`steps`, their gap included, EDGE-19) give
// way first, to leave the filter's name layout::least_name, then the status
// (with the name before it), then Choose Filter, each back as the window
// widens. A host that
// keeps the window narrower than layout::width never has it widened.
struct TopLineFit {
    bool choose = false;
    bool steps = false;
    bool status = false;
    bool operator==(const TopLineFit&) const = default;
};
TopLineFit top_line_fit(double room, double choose, double steps, double status, double bypass);

// PLUG-116 (jrp's review of 1.4.70, 23 December 2026): every word the top
// line's status shows in ordinary use: the Status parameter's names and the
// Audio Unit's "Loaded" (words::loaded). Each window gives the status a slot
// as wide as the widest of these in its own font, its symbol before the
// slot and the word from the slot's start, so a change of status moves
// neither the filter's name nor the status, and top_line_fit() gets the
// same width whatever the word. A rarer, wider word (words::status_unavailable)
// widens the slot while it shows.
std::vector<std::string> status_slot_words();

// PLUG-117: the four kinds of change a window sees, and what each may
// touch. A host or user resize, or a new scale, recalculates the space;
// a workspace chosen shares the height out again, and that workspace gets
// its own scroll position and focus back; the content (a new problem, a
// change in the rest of the top's height, Response's first filter or first
// answer, or its going; another filter or a status counts only through
// these) shares the height out again within the same frame; and a display
// update
// (meters, an analysis redrawn, a disclosure or rows inside the workspace)
// keeps the layout as it is (FrameNeeds::held), the workspace scrolling or
// leaving room at its foot. A choice above the plot (Response's View or
// Input), or the words under it coming or going (PLUG-119), is a display
// update in which the plot takes the room left again (FrameNeeds::refill).
// No kind ever changes the window's size.
enum class FrameChange { display, choice, content, workspace, resize };
// What a window lays out for: its size, its scale, the rest of the top's
// height, which problem it shows (a number the window changes with each
// new message), the workspace shown, whether Response has a filter to show
// and has drawn its answer, the View and Input chosen, and how many outputs
// Speakers lists.
struct FrameKey {
    double width = 0;
    double height = 0;
    double scale = 1;
    double top = 0;
    std::uint64_t message = 0;
    std::size_t workspace = 0;
    bool beside = false; // EDGE-2: Speakers stands beside Response.
    bool filter = false; // PLUG-119: with none, Response has no View or Plot options.
    bool drawn = false;
    int view = 0;
    std::size_t input = 0;
    double caption = 0; // PLUG-119: the height of the words under the plot.
    std::size_t outputs = 0;
    bool operator==(const FrameKey&) const = default;
};
// The kind of change from the layout made for `laid` (none yet: a resize)
// to `now`: the largest kind whose part changed.
FrameChange frame_change(const std::optional<FrameKey>& laid, const FrameKey& now);
// Whether the layout is kept (FrameNeeds::held) for a change of this kind.
constexpr bool keeps_layout(FrameChange change) {
    return change == FrameChange::display || change == FrameChange::choice;
}

// The size a window opens at: the size the user last gave one (0 or less:
// none) or layout::width by opening_height, within the visible area of the
// screen the host's window is on (0 or less: not known) less host_frame,
// and no smaller than `least`.
struct FrameSize {
    double width = 0;
    double height = 0;
    bool operator==(const FrameSize&) const = default;
};
// PLUG-120: room left on the screen for the host's own frame around the
// view (its title bar, borders and plug-in header), so that a remembered
// size never puts the host's window off the screen, whichever host it is.
// An allowance, not a measurement: the view opens before the host's window
// exists. Logic's header and title bar, and REAPER's caption and FX bar on
// Windows, fit in it.
inline constexpr FrameSize host_frame{16, 96};
FrameSize opening_size(FrameSize remembered, FrameSize screen, double least);

// AU-28 (1.4.71 in GarageBand): whether the program the window runs in
// keeps the window at the size it opens at. AUHostingService, where
// Apple's view hosting runs GarageBand's plug-ins out of process, does:
// the user cannot resize the window there, so a size they gave a window in
// another host is not theirs for this one, and could run off the screen.
// Such a window opens at the first size, whatever is remembered.
bool host_keeps_window_size(std::string_view program);

// PLUG-110: every text the note under Gain (gain_note()), under Mix
// (mix_note()) or beside Latency (latency_note()) can show, with the
// longest figures, so each window gives each note a slot of fixed height,
// the tallest of these at its width, and a change of Gain mode, of the dry
// signal or of Latency moves no control.
std::vector<std::string> gain_note_texts();
std::vector<std::string> mix_note_texts();
std::vector<std::string> latency_note_texts();
// The same for the line over Latency (HostReverb::delay_note), and in Reverb
// for the notes under Match loudness and Width. A filter's own name can be
// longer than the one these have.
std::vector<std::string> filter_delay_note_texts();
std::vector<std::string> match_note_texts();
std::vector<std::string> match_advice_texts();
std::vector<std::string> match_brief_texts();
std::vector<std::string> width_note_texts();

// PLUG-52: tooltips both windows give. slider_help() is for the Gain, Mix or
// Width slider (`name`), with the click that puts its default back
// ("Option-click", "Ctrl-click"); empty for another name.
std::string slider_help(std::string_view name, std::string_view reset_click);
// PLUG-65: the tooltip of the Gain mode or Latency menu (`name`), the same in
// every window; empty for another name.
std::string choice_help(std::string_view name);
// EDGE-14, EDGE-13: the two tick boxes.
extern const char* const match_loudness_help;
extern const char* const report_filter_delay_help;
// A setting's typed value box.
extern const char* const value_box_help;

// PLUG-73: the buttons' tooltips. choose_help() is Choose Filter's: with
// `split`, the button itself chooses a file and its arrow opens the menu
// (Windows' split button); otherwise the whole button opens the menu
// (macOS's pull-down). log_help() names where Show Log shows the file
// ("the Finder", "File Explorer"). reload_help and watch_help are the menu
// items', where a system's menus take tooltips.
// DIAG-17: bypass_help is the Bypass button's tooltip where bypass lets the
// input through; WindowContent::bypass_help follows the report's dry signal.
extern const char* const bypass_help;
std::string choose_help(bool split);
extern const char* const diagnostics_help;
// PLUG-107: Clear Peaks' tooltip, the same in both windows.
extern const char* const clear_peaks_help;
std::string log_help(std::string_view file_manager);
extern const char* const reload_help;
extern const char* const watch_help;
extern const char* const folder_help; // EDGE-19: Choose Folder of Rates….
extern const char* const step_through_help;
// The file dialog's message on macOS, without a full stop, and the button
// that loads the chosen file.
extern const char* const choose_prompt;
extern const char* const choose_button;

// PLUG-73: the Choose Filter menu's Reload, named for the file it reads
// again ("Reload room.cfg"), or "Reload" with none.
std::string reload_title(const std::string& path);
// A path's file name ("room.cfg"), or the path itself when it has none.
std::string file_name(const std::string& path);
// EDGE-19: whether a path chosen as a filter is a left and a right file
// together, or a folder, so that no one file has it.
bool pair_or_folder(const std::string& path);

// PLUG-52, PLUG-76: beside Choose Filter while Auto-Reload While Window Is Open
// is on for a file: "Reloads when room.cfg changes."; empty otherwise. `files`:
// the ones watched (FileWatch::files()), without the path itself for a pair or
// a folder of rates (EDGE-19), whose own files' changes count.
std::string watch_note(const std::string& path, const std::vector<std::string>& files,
                       bool watching);

// EDGE-19: Previous and Next beside Choose Filter, and their menu items:
// always there, and dimmed with the reason (HostWindowFacts::step_refused).
struct StepControls {
    bool enabled = false;
    std::string previous_help, next_help;
    std::string reason; // Why not, in few words, for a menu that shows no tooltips.
    bool operator==(const StepControls&) const = default;
};
StepControls step_controls(const HostWindowFacts&);
// In place of the watch note once a step has reached the filter that plays:
// "5 of 24 in Reverbs · 2 skipped", with which were skipped and why as its
// tooltip; empty otherwise.
struct StepNote {
    std::string text, help;
    // PLUG-137: the file's or folder's name in `text`, from `name_at`, the only
    // part a short line cuts; and the words where not even that fits.
    std::string name;
    std::size_t name_at = 0;
    std::string brief;
    bool operator==(const StepNote&) const = default;
};
StepNote step_note(const HostWindowFacts&);
// The watch note as such a note.
StepNote watched_note(const std::string& path, const std::vector<std::string>& files,
                      bool watching);
// PLUG-137: the note as its line shows it: whole where it `fits`, else with its
// name cut in the middle, else its brief words. `help` still has all of it.
std::string fitted_note(const StepNote&, const std::function<bool(const std::string&)>& fits);
// The width the note is given at the end of the description's line, `full`
// wide: all it needs, but over half the line only where the description leaves
// it. The description has the rest, less note_gap.
inline constexpr double note_gap = 10;
double note_width(double full, double description, double note);
// Under Details' table: what its tick means; empty while no entry plays.
std::string list_note(const HostWindowFacts&);
// The host's settings, for choose_filter_files(); none before it starts.
std::optional<HostLayout> host_layout(const HostWindowFacts&);
// The path to give remember_recent_step() for a step from `facts`.
std::string last_step(const HostWindowFacts& facts);

// A host parameter can reach the menu before the corresponding report.
// Never pair one mode's figure or advice with another mode.
enum class GainDisplay { manual, automatic, pending };
GainDisplay gain_display(double choice, GainMode reported);
inline constexpr const char* automatic_gain_help =
    "This mode sets the gain. Choose Manual to edit it.";
inline constexpr const char* pending_gain_help = "Waiting for the gain for this mode.";

// VST3-33: the value a screen reader reads for the Gain or Mix slider: the
// number its box shows (setting_text(), or the gain a Gain mode plays) with
// its unit, "-6 dB" and "50% wet", rather than the slider's position. Empty
// for no number.
std::string spoken_setting(std::string_view number, std::string_view unit);

// A value typed in a setting's box: a decimal comma reads as a point and a
// minus sign as a hyphen, whatever the host's locale; a unit after the
// number ("-6 dB") is ignored. Clamped to [minimum, maximum]; nullopt when
// the text does not start with a finite number.
std::optional<double> typed_value(std::string_view text, double minimum, double maximum);

// Choose File… in two steps: start() records a request (forgetting any earlier
// one) for the file dialog; finish() says whether its answer is still
// wanted. Closing the window, or the view leaving it, calls stop(): the host
// may then dispose of the plug-in while the dialog is still open.
class ChooseRequests {
  public:
    std::uint64_t start() {
        pending_ = ++last_;
        return pending_;
    }
    // Whether `request` is the pending one; it is then no longer pending.
    bool finish(std::uint64_t request) {
        if (request == 0 || request != pending_)
            return false;
        pending_ = 0;
        return true;
    }
    void stop() {
        pending_ = 0;
    }
    bool pending() const {
        return pending_ != 0;
    }

  private:
    std::uint64_t pending_ = 0, last_ = 0;
};

// PLUG-93: what the user does with the Gain, Gain mode, Mix and Latency rows,
// the same in every window (the AppKit rows on macOS, the Win32 rows on
// Windows), which keep their controls and say what happened. At most one
// edit is open with the host at a time, from its begin to its end (VST3's
// beginEdit and endEdit, which a host records as one gesture, such as a
// drag); and at most one setting's box holds text the user has changed but
// not yet set. Settings are numbered as the window lists them. The window
// ends an open edit itself when it goes (close(), from its teardown), since
// `Host` calls back into it.
class SettingEdits {
  public:
    struct Host {
        std::function<void(std::size_t)> begin, end;    // Open and close setting i's edit.
        std::function<void(std::size_t, double)> write; // Pass setting i's new value.
    };
    explicit SettingEdits(Host host) : host_(std::move(host)) {}

    // Opens setting i's edit, ending any other first; nothing if it is open.
    void begin(std::size_t i);
    // Ends the open edit, if any.
    void close();
    bool open(std::size_t i) const {
        return open_ == i;
    }
    bool any_open() const {
        return open_ != none;
    }
    // Passes `value` for setting i: inside its open edit (a drag), or as an
    // edit of its own.
    void set(std::size_t i, double value);
    // The setting's default, as Option-click or Ctrl-click on its slider
    // puts back: what was typed in its box is dropped, and the default is
    // one edit of its own.
    void reset(std::size_t i, double initial);

    // The user changed the text in setting i's box (not the window writing it).
    void typing(std::size_t i) {
        typed_ = i;
    }
    bool typed(std::size_t i) const {
        return typed_ == i;
    }
    // What was typed in setting i's box is not to be set: the slider moved,
    // was reset, or the box was disabled or shows the host's value again.
    // Typing in another box stays.
    void drop_typing(std::size_t i) {
        if (typed_ == i)
            typed_ = none;
    }
    // PLUG-50: setting i no longer takes the user's changes (Gain, while a
    // Gain mode plays its own gain): its open edit ends, its typing is dropped.
    void hold(std::size_t i);

    // Return or leaving setting i's box. Text the user changed sets the
    // setting (typed_value(), clamped to [minimum, maximum]); text that is
    // not a number is refused, and the window beeps. A box left unchanged
    // sets nothing, since its text may be rounded or older than a change
    // the host made meanwhile. Either way the box is no longer typed in.
    struct Typed {
        enum class Outcome { unchanged, set, refused } outcome = Outcome::unchanged;
        double value = 0; // The value set, for Outcome::set.
    };
    Typed commit(std::size_t i, std::string_view text, double minimum, double maximum);

  private:
    static constexpr std::size_t none = static_cast<std::size_t>(-1);
    Host host_;
    std::size_t open_ = none;  // The setting whose edit is open.
    std::size_t typed_ = none; // The setting whose box the user has typed in.
};

// PLUG-93: words both windows write, so a change of wording is made once.
// The macOS unit for Gain keeps the space it is drawn with (" dB"); Windows
// trims it for its own label.
namespace words {
inline constexpr const char* gain = "Gain";
inline constexpr const char* gain_mode = "Gain mode";
inline constexpr const char* mix = "Mix";
inline constexpr const char* latency = "Latency";
inline constexpr const char* bypass = "Bypass";
inline constexpr const char* gain_unit = " dB";
inline constexpr const char* mix_unit = "% wet";
inline constexpr const char* dry = "Dry"; // Under Mix's ends, as reverbs label them.
inline constexpr const char* wet = "Wet";
// EDGE-14, EDGE-26 and EDGE-13: the Reverb workspace, and the box beside
// Latency.
inline constexpr const char* reverb = "Reverb";
inline constexpr const char* match_loudness = "Match loudness";
inline constexpr const char* width = "Width";
inline constexpr const char* width_unit = "%";
inline constexpr const char* mono = "Mono"; // Under Width's slider: 0, 100 and 200%.
inline constexpr const char* as_recorded = "As recorded";
inline constexpr const char* wide = "Wide";
inline constexpr const char* dry_unchanged = "The dry sound does not change."; // Where Width acts.
inline constexpr const char* report_filter_delay = "Report filter's delay";
inline constexpr const char* speakers = "Speakers";
inline constexpr const char* outputs = "Outputs";
inline constexpr const char* choose_filter = "Choose Filter";
inline constexpr const char* choose_file = "Choose File…";
// EDGE-19.
inline constexpr const char* choose_folder = "Choose Folder of Rates…";
inline constexpr const char* choose_folder_title = "Choose Folder of Rates"; // Its dialog's.
inline constexpr const char* choose_folder_prompt =
    "Choose a folder that holds the same filter at several sample rates.";
inline constexpr const char* previous_filter = "Previous Filter File";
inline constexpr const char* next_filter = "Next Filter File";
inline constexpr const char* step_through = "Step Through Them";
inline constexpr const char* rates_in_list = "Rates in this list"; // Details' table.
inline constexpr std::array<const char*, 4> list_columns{"File", "Sample rate", "Channels",
                                                         "Length"};
inline constexpr const char* auto_reload = "Auto-Reload While Window Is Open";
inline constexpr const char* recent_filters = "Recent Filters";
inline constexpr const char* no_recent_filters = "No Recent Filters";
inline constexpr const char* clear_recent_filters = "Clear Recent Filters";
inline constexpr const char* try_an_example = "Try an Example"; // PLUG-45: the submenu.
// PLUG-119: with nothing loaded: what to do, then after what plays until
// then, the ways to do it.
inline constexpr const char* choose_to_start = "Choose a filter to start.";
inline constexpr const char* start_with_example =
    "Try an Example plays one at once, such as a concert hall reverb.";
inline constexpr const char* start_with_drop = "You can also drop a filter's file on this window.";
inline constexpr const char* copy_diagnostics = "Copy Diagnostics";
inline constexpr const char* copied = "Copied"; // Beside a copy button for copied_ms (PLUG-118).
// DIAG-32, PLUG-118: beside a copy button for copied_ms when the clipboard refused the text.
inline constexpr const char* copy_failed = "Copy failed";
// PLUG-118: Copy Diagnostics' answer as screen readers are told it.
inline constexpr const char* diagnostics_copied = "Diagnostics copied";
inline constexpr const char* diagnostics_not_copied = "Could not copy diagnostics. Try again.";
// PLUG-111: Copy Data's answer as screen readers are told it.
inline constexpr const char* data_copied = "Data copied";
inline constexpr const char* data_not_copied = "Could not copy the data. Try again.";
inline constexpr const char* host_and_signal = "Host and signal";
inline constexpr const char* technical_details = "Technical details";
inline constexpr const char* status_details = "Filter status details"; // The message, spoken.
// The Audio Unit's status for Active: its host can bypass it unseen (show:).
inline constexpr const char* loaded = "Loaded";
// DIAG-28: the status when the plug-in gave no report.
inline constexpr const char* status_unavailable = "Status unavailable";
} // namespace words

// One recent file in the Choose Filter menu: "room.cfg — Filters" (the file's name and
// its folder's, since several folders often hold a filter.cfg), and the
// path it loads, also its tooltip. PLUG-100: entries that would read the
// same show as many more folders as tell them apart, outermost first, as a
// saved list entry's label does ("filter.cfg — Convolver/examples/echo"
// and "filter.cfg — Downloads/examples/echo").
struct RecentEntry {
    std::string title, path;
    bool operator==(const RecentEntry&) const = default;
};
// The menu's entries for `files` (recent_files(), UTF-8 paths, newest
// first), leaving out files that are no longer there.
std::vector<RecentEntry> recent_entries(const std::vector<std::string>& files);

// PLUG-119: the tooltip of the Try an Example button that shows with
// nothing loaded.
inline constexpr const char* example_help =
    "Plays one of the filters that come with Convolver. They are also in the Choose Filter menu.";
// PLUG-45 (jrp, 11 December 2026): Choose Filter's Try an Example submenu.
// Each example is a configuration list of generated FIR files
// (examples/try/generate.py, whose examples.json holds the
// same names and descriptions, in this order), so the plug-in plays the
// entry for the host's rate and channels. A standalone bundle or the
// Windows VST3 carries its own resources. Packaged Mac plug-ins share
// examples/try with the command-line tools.
struct TryExample {
    const char* file;        // The list, in that folder.
    const char* name;        // What it is.
    const char* description; // What it does to the sound.
};
inline constexpr TryExample try_examples[] = {
    {"echo.txt", "Echo", "three fading repeats"},
    {"ping-pong.txt", "Ping-pong", "repeats that bounce between left and right"},
    {"small-room.txt", "Small room", "a short, close room"},
    {"concert-hall.txt", "Concert hall", "a large hall with a 2.2-second decay"},
    {"cathedral.txt", "Cathedral", "a vast stone space with a 5.5-second decay"},
    {"reservoir.txt", "Reservoir", "30-second wash, stereo only, about 63 MiB per saved instance"},
    {"reverse-swell.txt", "Reverse swell", "a reverb that rises after each sound, then stops"},
    {"telephone.txt", "Telephone", "the narrow sound of an old phone line"},
    {"identity.txt", "Identity", "unchanged sound, to check that audio passes"},
};
inline constexpr const char* try_examples_folder = "Examples";
// The submenu's entries for the examples in `folder` (UTF-8 paths), as
// "Echo — three fading repeats" with the list it loads, in menu order,
// leaving out any that is not there; empty without the folder.
std::vector<RecentEntry> try_entries(const std::filesystem::path& folder);
// REL-46, PLUG-119: what Try an Example says, greyed, with no entries: the
// folder that was checked.
std::string no_examples(const std::filesystem::path& folder);
// Whether `path` (UTF-8) is one of the examples in `folder`. The window
// keeps them out of Recent Filters: they are always in the submenu.
bool is_try_example(const std::string& path, const std::filesystem::path& folder);

// Auto-Reload While Window Is Open: follows the filter that plays, as the report
// names it, with its files' modification times and sizes when it was
// loaded. Once a second the window asks reload_due(): the files changed and the
// change has stayed the same for one check. That debounce makes reading a
// file still being written less likely; it cannot rule it out, since a
// writer may pause for longer than a check or write a filter's files one
// after another. The user guide recommends writing each file under another
// name and renaming it into place. The window keeps the timer, the checkbox
// and the loading.
class FileWatch {
  public:
    FileWatch();
    ~FileWatch();
    // A fresh accepted request supplies the pre-read stamps even when
    // reloading the same paths. Repeated reports keep the current watch.
    // Bundled examples are read-only and have no Reload or watch note.
    void follow(std::string path, const std::vector<std::string>& files, std::uint64_t request = 0,
                const std::vector<HostFileStamp>& stamps = {},
                const std::filesystem::path& examples = {});
    const std::string& path() const {
        return path_;
    }
    const std::vector<std::string>& files() const {
        return files_;
    }
    // Start a fresh baseline when watching resumes, ignoring edits made while off.
    void settle() noexcept;
    // Disabling or detaching cancels outstanding checks without waiting for I/O.
    void enable(bool enabled) noexcept;
    // Whether a baseline is available from the loader or the worker.
    bool settled() noexcept;
    // One check: whether the filter's files changed since it was loaded and
    // the change has stayed the same since the last check, with at least one
    // changed file still there (ROBUST-22: an edited .cfg may no longer name
    // a file that has gone). A change that only moved or deleted files is
    // not reloaded (the filter that plays stays), and is then taken as seen.
    // No value while the worker is still checking. A completed check
    // starts the next scan only when the next check is requested.
    std::optional<bool> due() noexcept;
    // PLUG-96: the window collects a completed background check and
    // requests the next without waiting. If due, call reread (the window
    // reads the report again, which calls follow()). The file to reload, or
    // nullopt when nothing is due or the report now names another filter:
    // the host may have replaced it (a preset, an undo) while the window was
    // not reading the report, and only the file that still plays reloads.
    std::optional<std::string> reload_due(const std::function<void()>& reread) noexcept;
    // PLUG-106: the worker threads started in this process, for the tests.
    static std::uint64_t workers_started() noexcept;

  private:
    using Stamps = std::vector<HostFileStamp>;
    std::uint64_t request_ = 0;
    using Paths = std::vector<std::filesystem::path>;
    std::optional<bool> poll() noexcept;
    bool stable(Stamps now);
    void acknowledge() noexcept;
    struct Sampler;
    void stop() noexcept;
    std::shared_ptr<Sampler> sampler_;
    bool enabled_ = true;
    bool baseline_ = false;
    std::string path_;
    std::vector<std::string> files_;
    Paths watched_;
    Stamps loaded_;                 // When it was loaded.
    std::optional<Stamps> changed_; // A change waiting to settle.
};

// PLUG-10: the window's Output section, under the Audio facts: what the
// outputs actually played, from the playing processor's meters (HostMeters,
// read on the window's timer). Words for its heading and its button.
namespace words {
inline constexpr const char* output = "Output";
inline constexpr const char* clear_peaks = "Clear Peaks";
inline constexpr const char* details = "Details";   // PLUG-102: the bar's other workspace.
inline constexpr const char* response = "Response"; // EDGE-2: the bar's first.
inline constexpr const char* show = "Show:";        // Before the bar.
inline constexpr const char* clear_solo = "Clear Solo";
inline constexpr const char* show_speakers = "Show Speakers";
} // namespace words
// An output whose level now is at least this is receiving audio.
inline constexpr double meter_active_db = -80;
// The level at a level bar's empty end; full scale is its other end.
inline constexpr double meter_bar_db = -60;
// Meters that have measured no more audio for this long mean the host has
// stopped calling the plug-in: longer than the window's refresh_ms and than
// any host's block, so a refresh between two blocks, or one made at once
// after Clear Peaks or a load, does not show a playing output as stopped.
inline constexpr int meter_stop_ms = 1000;
struct OutputMeterRow {
    // "Out 2" and "−10.1 dBFS now, peak −3.2 dBFS, 14 samples over full
    // scale"; "Out 3" and "no audio now, peak −40.0 dBFS"; "Out 6" and "no
    // audio yet".
    std::string name, level;
    bool active = false; // Receiving audio now (meter_active_db).
    // EDGE-20: the level now and the peak on a level bar, 0 (empty) to 1.
    double bar = 0, bar_peak = 0;
    bool operator==(const OutputMeterRow&) const = default;
};
struct OutputMeterContent {
    // False while no processor plays (the host has not started the
    // plug-in): the section then shows only `summary`, which says so.
    bool available = false;
    // "Peak −3.2 dBFS on Out 2 in 12 s; no samples over full scale".
    std::string summary;
    // EDGE-20: input_words(), with its tooltip and whether a sample was over
    // full scale, against which Clip-safe cannot guard.
    std::string input, input_help;
    bool input_over = false;
    // Samples went over full scale: the summary is shown as a problem (in
    // words too: it says how many) and clip_advice() says what to do.
    bool over = false;
    std::vector<OutputMeterRow> rows; // One for every output.
    // The section's tooltip: what the meters measure and since when.
    std::string help;
    // EDGE-23: the Processing time lines (processing_time_lines()), which
    // Technical details show (technical_details()); none while no processor
    // plays. Changed at most every processing_time_ms while audio plays, so
    // the figures do not flicker as they are read.
    std::vector<HostReference> processing_time;
    bool operator==(const OutputMeterContent&) const = default;
};
inline constexpr int processing_time_ms = 2000;
// OutputMeterContent's help and its advice, whole, which the window gives
// as tooltips; and the short forms the line under Speakers' rows shows
// (jrp's review of #675: the long ones took more room than the levels).
// The window can measure both before any meter is read.
std::string meter_help();
std::string clip_advice();
std::string input_help();
std::string meter_note();
std::string clip_note();
// In its place when the input was over full scale too.
std::string input_clip_note();
// EDGE-23: what Technical details list: the report's reference lines, with
// the Processing time lines from the meters before the Software line (at
// the end without one).
std::vector<HostReference> technical_details(const std::vector<HostReference>& reference,
                                             const std::vector<HostReference>& processing_time);
// Reads the meters each time the window refreshes, and remembers how many
// frames they had measured and when that count last changed, so a host that
// has stopped calling the plug-in (the count stays the same for
// meter_stop_ms) shows no audio now rather than the last level.
class OutputMeterReader {
  public:
    using Clock = std::chrono::steady_clock;
    // `meters`: the playing processor's, or nullopt when none plays. `now`
    // is for tests.
    OutputMeterContent read(const std::optional<HostMeters>& meters,
                            Clock::time_point now = Clock::now());

  private:
    std::optional<std::uint64_t> frames_;
    Clock::time_point changed_;
    // EDGE-23: the Processing time lines given, the calls they counted and
    // when they were made.
    std::vector<HostReference> time_lines_;
    std::uint64_t time_calls_ = 0;
    Clock::time_point time_at_;
};

// PLUG-102: today's window in the Option E layout (step 1 of the filter
// banks plan): the top line; the problems area; the filter described; the
// bar, "Show: Response · Speakers · Reverb · Details"; the workspace it shows;
// playback.
//
// The bar's workspaces, in order. EDGE-2 step 7 (decision 24): Response,
// the plot and what it shows (response_view.hpp), joined them first, and
// the window opens on it: listening is the default activity, and the
// response is what the filter does to what is heard.
//
// EDGE-14, EDGE-26: Reverb, for what suits a reverb rather than a speaker's
// filter, stands before Details.
enum class Workspace { response, speakers, reverb, details };
inline constexpr std::array<Workspace, 4> workspaces{Workspace::response, Workspace::speakers,
                                                     Workspace::reverb, Workspace::details};
// The Speakers workspace is named "Outputs" while no output has a
// speaker's name, from the filter or the host (jrp's review of #675).
const char* workspace_name(Workspace workspace, bool speakers_named);
// The workspace the user last chose, for this library's session (the UI
// thread only), so every window it opens shows it (decision 21).
Workspace& chosen_workspace();

// EDGE-2 (decision 21): Speakers in a column of its own beside Response, where
// the user asks for it (ResponsePreferences::beside) and both fit. The bar
// then offers Response, Reverb and Details. In a window too narrow for both, Speakers
// is a workspace again, and the user stays in the one they chose.
struct ShownWorkspaces {
    Workspace workspace = Workspace::response; // The bar's button that is on.
    bool beside = false;                       // Speakers stands beside it.
    // Speakers has no button while it would only repeat Response's.
    bool speakers_offered = true;
    bool shows(Workspace w) const {
        return w == workspace || (beside && w == Workspace::speakers);
    }
    bool operator==(const ShownWorkspaces&) const = default;
};
ShownWorkspaces shown_workspaces(Workspace chosen, bool wanted, bool fits);
// Whether a workspace `wide` holds Response at its least width and a column of
// `speakers`, its least width as the window's own controls measure it.
bool speakers_fit_beside(double wide, double speakers);
// The column's list of outputs: `rows` with every row in view, less where the
// workspace's visible height, `room`, leaves less beside the column's other
// parts (`rest`), down to the plot's least.
double column_list_height(double room, double rest, double rows);
// The box that asks for it, at the end of the bar where both fit.
std::string beside_title(bool speakers_named);
extern const char* const beside_help;

// The problems area, under the top line: the report's one problem whole,
// or with none, what the window has to say instead (no filter yet, a
// bypass that plays silence) as a notice in the same place. Each of DIAG-2's
// parts stays apart, so the window labels Cause and Fix, and the button
// carries out `action`.
// A problem's kind follows the Status's tone (message_tone()), so the box
// and the Status beside it agree.
enum class TopKind {
    failure, // A refused file, Load failed, no report.
    warning, // Audio fault, Mismatch, Silent, or a notice about a filter that plays (DIAG-39).
    notice   // Not a problem: what to do, or what plays.
};
struct TopMessage {
    TopKind kind = TopKind::notice;
    // What went wrong ("Could not load “a.wav”." or the report's problem);
    // for a notice, what to do ("Choose a filter…") or what plays.
    std::string headline;
    // What plays instead: DIAG-44's "Still playing “b.wav”." after a
    // refusal, otherwise the report's own words.
    std::string plays;
    // After a refusal, why the file was refused; empty otherwise, as the
    // headline is the problem.
    std::string reason;
    std::string cause, fix, note;
    WindowAction action = WindowAction::none;
    bool start = false;   // PLUG-119: Try an Example stands beside Choose File….
    std::string button{}; // The action's button, when not fix_title(action).
    bool operator==(const TopMessage&) const = default;
};
// Nothing when the window has nothing to say there.
std::optional<TopMessage> top_message(const WindowContent& c);
// PLUG-119: whether blocks are running late now. A stray one can be the
// system's own doing and needs nothing done, so it takes three within ten
// seconds, and ten seconds without one end it. Processing time in Details
// keeps the whole count.
inline constexpr std::size_t late_blocks_noticed = 3;
inline constexpr double late_blocks_seconds = 10;
class LateBlocks {
  public:
    // The meters as the window reads them, at `now` seconds of a steady
    // clock. What ran late before the first reading, or while the window
    // read none for the ten seconds, is not known to be recent and does not
    // count. Clear Peaks, a new filter and a start of the host begin the
    // meters' count, and this one, again.
    void read(const std::optional<HostMeters>& meters, double now);
    bool noticed() const {
        return noticed_;
    }

  private:
    std::optional<std::uint64_t> count_; // Of the last reading.
    std::uint64_t calls_ = 0;            // And its blocks.
    double read_at_ = 0;
    std::vector<double> times_; // When the newest late blocks were read, at most three.
    bool noticed_ = false;
};
// With nothing else to say, that blocks are running late, which is when
// Latency matters: a notice that offers a larger one (`larger`: the menu has
// one), as Processing time's Suggestion does. The same words while it shows,
// so a new late block lays nothing out again.
std::optional<TopMessage> late_message(const LateBlocks& late, bool larger);
// PLUG-110: what of a message stays in view however short the window
// (ExplanationHeights' `through_fix`): what was refused, what still plays,
// why and the fix, without the cause and the note, which scroll.
TopMessage kept_message(TopMessage message);
// PLUG-105: what both windows do as the problems area changes. Its kind as
// a screen reader says it before the headline ("Problem"), as the symbol's
// shape and colour do on screen; the fix's button, in the menu item's
// words (empty for none); and whether to announce `now`, shown in place of
// `before`: a new problem (not a notice, nor the same kind and headline
// again) once the window is open, as what a window opens with is not said.
const char* kind_word(TopKind kind);
const char* fix_title(WindowAction action);
bool message_announced(const std::optional<TopMessage>& before, const TopMessage& now, bool opened);
// The filter in words: "2 in → 2 out · 48000 Hz · 1.37 s long", then the
// speakers its outputs are labelled for; empty without a filter.
std::string filter_description(const WindowContent& c);

// Speakers' summary while nothing is measured.
inline constexpr const char* no_levels_yet = "Output levels appear here once audio plays.";
} // namespace convolver::view
