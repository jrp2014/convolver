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
    positive, // Active with no problem of its own.
    failure,  // Load failed.
    warning,  // Audio fault, Mismatch (PLUG-52: it plays silence), or Waiting for
              // host or Active with a problem of its own (DIAG-39; Active
              // then shows StatusSymbol::fault).
};
enum class StatusSymbol { none, active, failed, waiting, fault, bypassed, empty };

// The button that carries out the fix, highlighted; never the default button,
// so Return still goes to the host.
enum class WindowAction { none, choose_filter, copy_diagnostics };

// Everything the window shows, from one report. Equal contents need no
// redraw, so a refresh keeps a selection in the text.
struct WindowContent : HostWindowFacts {
    bool available = false; // False: the plug-in gave no report.
    int status = -1;        // HostStatus as a number; -1 without a report.
    std::string status_name;
    // PLUG-52: the status word's tooltip: what it means and when it clears.
    std::string status_help;
    StatusTone tone = StatusTone::plain;
    StatusSymbol symbol = StatusSymbol::none;
    // DIAG-2's message: the problem (in a box tinted with the status colour
    // when there is one), what plays, its cause and fix; then a note.
    std::string problem, plays, cause, fix, note;
    WindowAction action = WindowAction::none;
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
        return filter_note.empty() ? tone : StatusTone::failure;
    }
    bool boxed() const {
        return !problem.empty();
    }
    bool operator==(const WindowContent&) const = default;
};

// What to show for `report` (nullptr: the plug-in could not give one).
// `can_load` says whether this window can load a file (Choose File…, a drop): it
// keeps the Choose action. `examples` says whether its Choose Filter menu
// lists Try an Example (try_entries() found some): only then does the
// window point to it with no filter loaded (PLUG-94).
WindowContent window_content(const HostReport* report, bool can_load, bool examples);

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
// The filter's own facts, left to right.
inline constexpr const char* sample_rate = "Sample rate";
inline constexpr const char* channels = "Channels";
inline constexpr const char* length = "Length";
inline constexpr const char* speakers = "Speakers";
inline constexpr const char* choose_filter = "Choose Filter";
inline constexpr const char* choose_file = "Choose File…";
inline constexpr const char* auto_reload = "Auto-Reload While Window Is Open";
inline constexpr const char* recent_filters = "Recent Filters";
inline constexpr const char* no_recent_filters = "No Recent Filters";
inline constexpr const char* clear_recent_filters = "Clear Recent Filters";
inline constexpr const char* try_an_example = "Try an Example"; // PLUG-45: the submenu.
inline constexpr const char* copy_diagnostics = "Copy Diagnostics";
inline constexpr const char* copied = "Copied"; // On Copy Diagnostics for copied_ms.
// DIAG-32: on Copy Diagnostics for copied_ms when the clipboard refused the text.
inline constexpr const char* copy_failed = "Copy failed";
inline constexpr const char* host_and_signal = "Host and signal";
inline constexpr const char* technical_details = "Technical details";
inline constexpr const char* status_details = "Filter status details"; // The message, spoken.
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
// leaving out any that is not there; empty without the folder, and the
// window then shows no submenu.
std::vector<RecentEntry> try_entries(const std::filesystem::path& folder);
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
inline constexpr const char* reset_peaks = "Reset Peaks";
} // namespace words
// An output whose level now is at least this is receiving audio.
inline constexpr double meter_active_db = -80;
// Meters that have measured no more audio for this long mean the host has
// stopped calling the plug-in: longer than the window's refresh_ms and than
// any host's block, so a refresh between two blocks, or one made at once
// after Reset Peaks or a load, does not show a playing output as stopped.
inline constexpr int meter_stop_ms = 1000;
// At most this many outputs get a line of their own; the rest are counted
// in one more line, and Copy Diagnostics lists them all.
inline constexpr std::size_t meter_rows = 16;
struct OutputMeterRow {
    // "Out 2: −10.1 dBFS now, peak −3.2 dBFS, 14 samples over full scale";
    // "Out 3: no audio now, peak −40.0 dBFS"; "Out 6: no audio yet".
    std::string text;
    bool active = false; // Receiving audio now (meter_active_db).
    bool operator==(const OutputMeterRow&) const = default;
};
struct OutputMeterContent {
    // False while no processor plays (the host has not started the
    // plug-in): the section then shows only `summary`, which says so.
    bool available = false;
    // "Peak −3.2 dBFS on Out 2 in 12 s; no samples over full scale".
    std::string summary;
    // Samples went over full scale: the summary is shown as a problem (in
    // words too: it says how many) and `advice` says what to do.
    bool over = false;
    std::string advice;
    std::vector<OutputMeterRow> rows;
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

// PLUG-102: the Option E window's layout policy (decision 19 of the filter
// banks plan,
// docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#layout-policy).
// Each system measures its own controls and draws; these decide, from the
// measured needs and the room offered, which workspaces the bar offers,
// what the problems area shows and how the window makes room. Sizes are
// in macOS points and Windows units of 1/96 inch, as `layout`'s.
namespace policy {

enum class Workspace { response, speakers, details };

// Widths. Each window measures what its own controls need at the system's
// fonts, scaling and text size, so these are only the defaults its
// measurements replace.
inline constexpr double least_width = 560;
struct WidthNeeds {
    double response = least_width; // The narrowest usable Response column.
    double speakers = 360;         // The Speakers column beside it.
    double gap = 32;               // A divider with 16 either side.
};
// Speakers beside Response is the user's choice, remembered with their
// display preferences, and needs room for both columns. Where the window
// is too narrow, Speakers is a workspace again and the choice is kept for
// when it widens. Response takes all the width Speakers leaves, so the plot
// narrows only when the user puts Speakers beside it (the outside review of
// 19 December 2026: a fixed column made a wider window narrow the plot).
struct Columns {
    bool speakers_beside = false;
    double response = 0; // Including its margins.
    double speakers = 0;
    bool operator==(const Columns&) const = default;
};
// Whether Response is a workspace yet. It arrives with the plot (step 7
// of the filter banks plan); until then the bar offers Speakers and
// Details and opens on Speakers (jrp, 19 December 2026, decision 24). The
// bar, the workspace's place and the remembered choice are laid out for
// all three, so adding Response then changes this flag, not the layout.
inline constexpr bool response_available = false;
// Whether the window can offer Speakers beside Response at `width`: only
// where there is a Response for it to go beside.
bool speakers_can_go_beside(double width, const WidthNeeds& needs, bool response);
Columns columns(double width, bool beside_preferred, const WidthNeeds& needs, bool response);
// The bar's workspaces, in order: Response (when there is one) and
// Details where Speakers shows beside Response, all there are otherwise.
std::vector<Workspace> offered_workspaces(const Columns& columns, bool response);
// The workspace the window opens on: Response, or Speakers until there is one.
Workspace first_workspace(bool response);
// The workspace shown for the one the user last chose. Speakers beside
// Response leaves Response in the column; when Speakers returns to being a
// workspace the choice is unchanged, so the user stays where they were. A
// choice of Response remembered where there is none shows the first.
Workspace shown_workspace(Workspace chosen, const Columns& columns, bool response);

// A problem's kind, most serious first: a failure (a refusal or a fault,
// saying what plays instead), what has happened (clipping, late blocks:
// kept until Reset Peaks or its fix), what could happen (a candidate that
// could clip, naming the slot before any switch), then notes. Advisories
// stay with their finding and information takes the quiet line's place,
// so neither is a Problem.
enum class Severity { failure, happened, could, note };
// What a problem concerns.
struct Subject {
    enum class Kind { plugin, slot, speaker } kind = Kind::plugin;
    int index = 0; // The slot or speaker; 0 for the plug-in.
    bool operator==(const Subject&) const = default;
};
// A problem's fix: what the window does when it is pressed, by a stable
// identifier the window acts on, never by its words.
struct Fix {
    std::string id; // "use-clip-safe", "choose-file"; empty: no fix.
    std::string label;
    bool operator==(const Fix&) const = default;
};
struct Problem {
    // Stable while the problem lasts and the same if it recurs: its kind
    // and what it concerns ("refused:slot 3"). An update with the same
    // identity replaces the problem where it stands.
    std::string id;
    Severity severity = Severity::note;
    Subject subject;
    std::string headline, detail;
    Fix fix;
    bool operator==(const Problem&) const = default;
};

// The problems the window shows, most serious first and, among equals, in
// the order they first appeared, so the order holds steady as problems
// arrive, change and clear in any order.
class Problems {
  public:
    // Replaces the list with `current` (any order; an identity given more
    // than once counts once, as its first entry).
    // Returns the identities that are new since the last update, which the
    // window announces once.
    std::vector<std::string> update(const std::vector<Problem>& current);
    const std::vector<Problem>& ordered() const {
        return ordered_;
    }

  private:
    using Seen = std::pair<std::string, unsigned long long>; // An identity, when first seen.
    std::vector<Problem> ordered_;
    std::vector<Seen> first_seen_;
    unsigned long long next_ = 0;
};

// The problems area's bounds: a headline of two lines at most and a
// detail of three, then an ellipsis.
inline constexpr int headline_lines = 2;
inline constexpr int detail_lines = 3;
struct ProblemsArea {
    // There is a problem: the area shows the most serious one with its fix
    // (every one is whole in Details).
    bool shown = false;
    bool summary = false; // The summary line and Review All…
    // "2 problems · the most serious first", "1 problem · shortened here".
    std::string summary_text;
    bool operator==(const ProblemsArea&) const = default;
};
// `ordered` most serious first; `headline_needs` and `detail_needs` the
// lines the first one's headline and detail need at the area's width.
ProblemsArea problems_area(const std::vector<Problem>& ordered, int headline_needs,
                           int detail_needs);

// How the window makes room, in the policy's order: the workspace's
// flexible part gives up height down to its least (the content's heights
// below are measured with it there); the window asks the host to grow, up
// to the screen; the workspace scrolls with the top and playback in view;
// and where even the workspace's least does not fit, the whole window
// below its first line (Choose Filter, the Status and Bypass) scrolls as
// one, from the top.
struct Heights {
    double first_line = 0;      // Stays in view whatever happens.
    double top = 0;             // Bounded: the rest, to the workspace bar.
    double workspace_least = 0; // The workspace's least usable height.
    double workspace = 0;       // All it holds now, its flexible part at its least.
    double playback = 0;
};
// Why the layout is being worked out again. Only what the user did may
// ask the host for more room; a problem or a level never resizes the
// window while audio plays.
enum class Cause { user, content };
// The height to ask the host for, or 0 to ask nothing: only for a user's
// action, only where the host lets the plug-in resize, only more than the
// window has (it never shrinks by itself), and never past the screen.
double wanted_height(const Heights& needs, double current, bool can_resize, double screen,
                     Cause cause);
enum class Scrolls { nothing, workspace, window };
struct Vertical {
    double workspace = 0; // The workspace's place, between the top and playback.
    Scrolls scrolls = Scrolls::nothing;
    bool operator==(const Vertical&) const = default;
};
// The layout for the height the host actually gave, which may be what was
// asked, less, or nothing more.
Vertical fit_height(const Heights& needs, double granted);

} // namespace policy

// PLUG-102: the top of today's window in the Option E layout (step 1 of the
// filter banks plan): what the report and the meters say, as the problems
// the problems area and Details show, the information that takes the quiet
// line's place, the filter described, and the quiet line.
struct TopContent {
    // A refused file (failure); the report's own problem: a failure where
    // the filter does not play as it should (Load failed, Audio fault,
    // Mismatch, Silent, no report), otherwise a note; and samples over full
    // scale since the peaks were last reset (happened). Each identity is
    // stable while it lasts ("refused", "status", "over-full-scale"), so
    // policy::Problems keeps their order.
    std::vector<policy::Problem> problems;
    // With no problem, what the window has to say instead (no filter yet,
    // waiting for the host, a bypass that plays silence): a box in the
    // problems area's place, in the information colour, never counted as a
    // problem. Its fix is the one the problems use ("choose-file").
    std::optional<policy::Problem> notice;
    // The filter in words: "2 in → 2 out · 48000 Hz · 1.37 s long", then the
    // speakers its outputs are labelled for; empty without a filter.
    std::string description;
    // With neither a problem nor a notice: what the meters say ("Peak −3.2
    // dBFS on Out 2 in 12 s; no samples over full scale") and the watch note.
    std::string quiet;
    bool operator==(const TopContent&) const = default;
};
// `watch`: the watch note while Auto-Reload While Window Is Open is on
// (watch_note()), or empty.
TopContent top_content(const WindowContent& c, const OutputMeterContent& meters,
                       const std::string& watch);
// The problems area's fixes, by identifier: the window acts on these.
namespace fixes {
inline constexpr const char* choose_file = "choose-file";
inline constexpr const char* copy_diagnostics = "copy-diagnostics";
inline constexpr const char* reset_peaks = "reset-peaks";
} // namespace fixes
// The workspace bar's words (decision 22): "Show:" before the workspaces.
namespace words {
inline constexpr const char* show = "Show:";
inline constexpr const char* response = "Response";
inline constexpr const char* details = "Details";
inline constexpr const char* review_all = "Review All…";
inline constexpr const char* problems = "Problems, the most serious first";
inline constexpr const char* filter_and_signal = "Filter and signal";
} // namespace words
} // namespace convolver::view
