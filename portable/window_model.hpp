// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// PLUG-34: what Convolver's window does, apart from how a system draws it
// (docs/project/plans/2026-11-10-windows-linux-plugin-windows.md#what-comes-first).
// Each system's window (AppKit on macOS, Win32 on Windows) reads the
// report (HostReport, decode_report() in host_report.hpp), asks this file what
// to show and what a user's action means, and keeps only its controls and
// layout, so every window behaves the same. Control thread only (a window's
// main thread): never from audio processing.
#include "host_report.hpp"
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace convolver::view {

// PLUG-73: the layout both windows share, in macOS points and in Windows
// units of 1/96 inch (each window scales them to its screen): a fixed width
// and a height that fits the content, one column top to bottom, the form's
// labels right-aligned with a colon.
namespace layout {
inline constexpr double width = 560;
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
} // namespace layout

// PLUG-73: how often each window reads the report while it is on screen,
// checks the filter's files while Auto-Reload While Window Is Open is on, and
// how long Copy Diagnostics says "Copied".
inline constexpr int refresh_ms = 500;
inline constexpr int files_ms = 1000;
inline constexpr int copied_ms = 2000;

// How the status is drawn beside its word, which is always written too, so
// the colour and symbol are never the only signal.
enum class StatusTone {
    plain,    // No filter, Waiting for host, Bypassed, or no report.
    positive, // Active.
    failure,  // Load failed.
    warning,  // Audio fault, Mismatch (PLUG-52: it plays silence), or Waiting for
              // host with a problem of its own.
};
enum class StatusSymbol { none, active, failed, waiting, fault, bypassed, empty };

// The button that carries out the fix, highlighted; never the default button,
// so Return still goes to the host.
enum class WindowAction { none, choose_filter, copy_diagnostics };

// One Audio fact: "Host sample rate", "44100 Hz", a note after the value
// (in red after a warning sign when it states a problem) and its help.
struct AudioFact {
    std::string label, value, note, help;
    bool problem = false;
    bool operator==(const AudioFact&) const = default;
};
// One "Label: value" line of the folded file, software and log section.
struct ReferenceLine {
    std::string label, value;
    bool operator==(const ReferenceLine&) const = default;
};

// Everything the window shows, from one report. Equal contents need no
// redraw, so a refresh keeps a selection in the text.
struct WindowContent {
    bool available = false; // False: the plug-in gave no report.
    int status = -1;        // HostStatus as a number; -1 without a report.
    std::string title, status_name;
    // PLUG-52: the status word's tooltip: what it means and when it clears.
    std::string status_help;
    StatusTone tone = StatusTone::plain;
    StatusSymbol symbol = StatusSymbol::none;
    // DIAG-2's message: the problem (in a box tinted with the status colour
    // when there is one), what plays, its cause and fix; then a note.
    std::string problem, plays, cause, fix, note;
    WindowAction action = WindowAction::none;
    // The heading: the filter's file name, and under it a refused file or the
    // drop hint.
    std::string filter_name, filter_note;
    // The filter's own facts under the name; shown only with a filter.
    bool facts_shown = false;
    std::string filter_rate, filter_channels, filter_length, filter_taps, filter_speakers;
    std::vector<AudioFact> audio;
    std::vector<ReferenceLine> reference;
    // PLUG-23: why Mix has no effect; empty while it applies.
    std::string mix_note;
    // DIAG-17: the Bypass button's tooltip: what bypass plays, by the rule
    // Status follows (silence where there is no dry signal), so it never says
    // audio passes while Status says the outputs are silent.
    std::string bypass_help;
    // PLUG-50: in Estimated and Clip-safe, the gain the mode plays, for the
    // Gain row's box ("-7.3"), and what the box cannot say, under the row;
    // both empty in Manual mode.
    std::string gain_note, gain_played;
    std::optional<double> gain_played_db; // PLUG-55: the same gain, for the slider.
    int sample_rate = 0;                  // The host's, for the Latency row; 0 before it starts.
    bool latency_waits = false, latency_next_start = false;
    std::string log_path;
    // The playing filter's file and the files it was read from, one per
    // line, for Reload and reloading when they change.
    std::string filter_path, filter_files;

    bool message_shown() const {
        return !problem.empty() || !plays.empty() || !cause.empty() || !fix.empty() ||
               !note.empty();
    }
    StatusTone message_tone() const {
        return filter_note.empty() ? tone : StatusTone::failure;
    }
    bool boxed() const {
        return !problem.empty();
    }
    bool operator==(const WindowContent&) const = default;
};

// What to show for `report` (nullptr: the plug-in could not give one).
// `can_load` says whether this window can load a file (Choose File…, a drop): it
// keeps the Choose action.
WindowContent window_content(const HostReport* report, bool can_load);

// The time a Latency choice of `frames` adds at the host's rate ("Adds 5.3
// ms"), and "pending: the previous latency still plays" while `waits`, or
// "applies when the host next starts the plug-in" while `next_start` (the host has the plug-in
// stopped, AU-19); "No added delay" for none (PLUG-52); empty when there is nothing to say (no rate
// yet and neither).
std::string latency_note(double frames, int sample_rate, bool waits, bool next_start);
// The note for a window menu item, in the host's published latency order.
std::string latency_choice_note(std::ptrdiff_t index, int sample_rate, bool waits, bool next_start);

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

// PLUG-52: tooltips both windows give. slider_help() is for the Gain or Mix
// slider (`name`), with the click that puts its default back
// ("Option-click", "Ctrl-click"); empty for another name.
std::string slider_help(std::string_view name, std::string_view reset_click);
// PLUG-65: the tooltip of the Gain mode or Latency menu (`name`), the same in
// every window; empty for another name.
std::string choice_help(std::string_view name);
// A setting's typed value box, and the headings of the filter's own facts.
extern const char* const value_box_help;
extern const char* const facts_help;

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
std::string log_help(std::string_view file_manager);
extern const char* const reload_help;
extern const char* const watch_help;
// The file dialog's message on macOS, without a full stop, and the button
// that loads the chosen file.
extern const char* const choose_prompt;
extern const char* const choose_button;

// PLUG-73: the Choose Filter menu's Reload, named for the file it reads
// again ("Reload room.cfg"), or "Reload" with none.
std::string reload_title(const std::string& path);

// PLUG-52, PLUG-76: beside Choose Filter while Auto-Reload While Window Is Open
// is on for a file: "Reloads when room.cfg changes."; empty otherwise.
std::string watch_note(const std::string& path, bool watching);

// PLUG-50: whether the Gain row shows what the Gain mode plays: the mode
// (its index; NaN when the plug-in cannot say) is anything but Manual (0),
// and the report already says what it plays (`played` or `note`, the
// report's gain_played and gain_note). Until the plug-in has applied a new
// mode, Gain stays as it was. The Gain setting itself is kept for Manual.
bool gain_moded(double mode, std::string_view played, std::string_view note);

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

// One recent file in the Choose Filter menu: "room.cfg — Filters" (the file's name and
// its folder's, since several folders often hold a filter.cfg), and the
// path it loads, also its tooltip.
struct RecentEntry {
    std::string title, path;
    bool operator==(const RecentEntry&) const = default;
};
// The menu's entries for `files` (recent_files(), UTF-8 paths, newest
// first), leaving out files that are no longer there.
std::vector<RecentEntry> recent_entries(const std::vector<std::string>& files);

// Auto-Reload While Window Is Open: follows the filter that plays, as the report
// names it, with its files' modification times and sizes when it was
// loaded. Once a second the window asks due(): the files changed and the
// change has stayed the same for one check. That debounce makes reading a
// file still being written less likely; it cannot rule it out, since a
// writer may pause for longer than a check or write a filter's files one
// after another. The user guide recommends writing each file under another
// name and renaming it into place. The window keeps the timer, the checkbox
// and the loading.
class FileWatch {
  public:
    // The playing filter as the report gives it now (empty strings when
    // there is none). A new list of files (one UTF-8 path per line) starts
    // watching them as they are now; the same list keeps what was recorded.
    void follow(std::string path, std::string files);
    const std::string& path() const {
        return path_;
    }
    const std::string& files() const {
        return text_;
    }
    // Takes the times and sizes as they are now as what plays: after a load
    // (what was read is what plays) or when watching is turned on (changes
    // made while it was off are not reloaded).
    void settle();
    // One check: whether the filter's files changed since it was loaded and
    // the change has stayed the same since the last check, with every file
    // still there. A moved or deleted file is not reloaded (the filter that
    // plays stays), and its change is then taken as seen.
    bool due();
    // PLUG-73: the window's whole check: due(), then `reread` (the window
    // reads the report again, which calls follow()). The file to reload, or
    // nullopt when nothing is due or the report now names another filter:
    // the host may have replaced it (a preset, an undo) while the window was
    // not reading the report, and only the file that still plays reloads.
    std::optional<std::string> reload_due(const std::function<void()>& reread);

  private:
    struct Stamp {
        std::filesystem::file_time_type modified{};
        std::uintmax_t size = 0;
        bool operator==(const Stamp&) const = default;
    };
    // Each watched file's stamp, or nullopt when it is not there.
    using Stamps = std::vector<std::optional<Stamp>>;
    Stamps stamps() const;
    std::string path_, text_;
    std::vector<std::filesystem::path> watched_;
    Stamps loaded_;                 // When it was loaded.
    std::optional<Stamps> changed_; // A change waiting to settle.
};
} // namespace convolver::view
