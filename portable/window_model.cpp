// SPDX-License-Identifier: GPL-2.0-or-later
#include "window_model.hpp"
#include "convolver/host.hpp"
#include "decimal_text.hpp"
#include "file_pair.hpp"
#include "file_stamp.hpp"
#include "gain_rules.hpp"
#include "host_log.hpp"
#include "host_report_text.hpp"
#include "reverb_notes.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <list>
#include <locale>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <utility>

namespace convolver::view {
namespace {
StatusTone tone_of(HostStatus status) {
    switch (status) {
    case HostStatus::active:
        return StatusTone::positive;
    case HostStatus::load_failed:
        return StatusTone::failure;
    case HostStatus::fault:
    case HostStatus::mismatch: // DIAG-28: it plays silence.
    case HostStatus::silent:   // DIAG-40: so does this.
        return StatusTone::warning;
    default:
        return StatusTone::plain;
    }
}

StatusSymbol symbol_of(HostStatus status) {
    switch (status) {
    case HostStatus::active:
        return StatusSymbol::active;
    case HostStatus::load_failed:
        return StatusSymbol::failed;
    case HostStatus::unchecked:
    case HostStatus::mismatch:
        return StatusSymbol::waiting;
    case HostStatus::fault:
    case HostStatus::silent: // DIAG-40: the warning symbol, as Active with a problem.
        return StatusSymbol::fault;
    case HostStatus::bypassed:
        return StatusSymbol::bypassed;
    default:
        return StatusSymbol::empty;
    }
}

// PLUG-52: what each status word means and when it clears, in the order of
// HostStatus. DIAG-17: what No filter and Bypassed play follows the report's
// bypass_silence, as Status does, rather than naming both cases.
std::string status_help_of(HostStatus status, const std::string& silence) {
    const bool passes = silence.empty();
    switch (status) {
    case HostStatus::active:
        return "Active: the filter processes audio on this track.";
    case HostStatus::no_filter:
        return (passes ? std::string(
                             "No filter: the input passes through at the current Gain and Mix.")
                       : std::string("No filter: the outputs are silent, as ") + silence + ".") +
               " Choose a filter or drop its file here.";
    case HostStatus::load_failed:
        return "Load failed: Convolver could not load or start the filter. Check the message "
               "to see what is playing and how to fix it.";
    case HostStatus::unchecked:
        return "Waiting for host: Convolver will check the filter when the host sends its "
               "sample rate and channels.";
    case HostStatus::mismatch:
        return "Mismatch: Convolver stays silent even at 0% Mix or with its bypass on. Match the "
               "host's sample rate and channels to the filter or choose another filter.";
    case HostStatus::fault:
        return "Audio fault: Convolver silenced output that grew too large, invalid input "
               "samples or an audio block that did not match the host's setup. "
               "Check the message and use Copy Diagnostics to report the problem. "
               "Reloading the filter or restarting the plug-in clears the warning.";
    case HostStatus::silent:
        return "Silent: the filter produces no sound and Mix passes no dry signal. "
               "Check the IR files and Gain mode.";
    case HostStatus::bypassed:
        return passes ? std::string("Bypassed: the input plays unfiltered until bypass is "
                                    "turned off.")
                      : std::string("Bypassed: the outputs are silent, as ") + silence +
                            ", until bypass is turned off.";
    default:
        return {};
    }
}

// DIAG-17: the Bypass button's tooltip, by the rule Status follows: where
// there is no dry signal bypass plays silence (a crossover must not send
// full-range audio to a driver), so the tooltip says so rather than that
// the audio passes.
std::string bypass_help_of(const std::string& silence) {
    if (silence.empty())
        return bypass_help;
    return "Turns the filter off; here the outputs are then silent, as " + silence +
           ". The host records the change like any other.";
}

void replace_all(std::string& text, std::string_view from, std::string_view to) {
    std::string out;
    std::size_t start = 0;
    for (auto at = text.find(from); at != std::string::npos; at = text.find(from, start)) {
        out.append(text, start, at - start);
        out += to;
        start = at + from.size();
    }
    out.append(text, start);
    text = std::move(out);
}
} // namespace

WindowContent window_content(const HostReport* report, bool can_load, Examples examples) {
    WindowContent c;
    if (!report) {
        c.title = "Convolver";
        c.status_name = words::status_unavailable; // DIAG-28
        c.problem = "Could not read the plug-in's current status.";
        // DIAG-17: nothing is known about what bypass plays.
        c.bypass_help = "Turns the filter off; the host records the change like any other.";
        c.fix = "Close this window and open it again. If it keeps happening, the Convolver log "
                "has the details.";
    } else {
        const auto& r = *report;
        c.available = true;
        const bool refused = !r.refusal_advice.empty();
        const auto status = refused ? r.playback_status : r.status.status;
        c.status = status;
        static_cast<HostWindowFacts&>(c) = r;
        // DIAG-28: a refusal that leaves nothing playing reads Load failed,
        // as the Status parameter does, not a word of the window's own.
        const bool silent = refused && status == HostStatus::load_failed;
        c.status_name = host_status_names.at(static_cast<std::size_t>(status));
        c.status_help = silent ? r.plays : status_help_of(status, r.bypass_silence);
        c.bypass_help = bypass_help_of(r.bypass_silence);
        c.tone = tone_of(status);
        c.symbol = symbol_of(status);
        c.problem = r.problem;
        // PLUG-52: a kept filter that does not suit the host is Mismatch
        // (DIAG-28), drawn in the warning colour by tone_of(); Waiting for
        // host and Active are too when their message reports a problem of
        // its own (a filter that plays as silence, speaker labels, a Gain
        // mode with no gain for the filter), but not for a refusal, which
        // has its own red box. DIAG-39: so a problem is never boxed in
        // green, and Active then shows the warning symbol.
        if (!refused && !c.problem.empty()) {
            if (c.status == HostStatus::active)
                c.symbol = StatusSymbol::fault;
            if (c.status == HostStatus::active || c.status == HostStatus::unchecked)
                c.tone = StatusTone::warning;
        }
        c.plays = r.plays;
        c.cause = r.cause;
        if (refused) {
            // DIAG-28: why the file was refused and the quickest fix, in the
            // box; the whole explanation stays under the details. DIAG-33,
            // DIAG-39: its cause too, also beside a fix for the host's rate
            // or channels, which says what to choose but not why; the report
            // leaves it out once the host's settings have changed since.
            c.fix = r.refusal_advice;
            c.reference.insert(c.reference.begin(), {"Failed load details", r.explanation});
        } else {
            c.fix = r.fix;
            c.note = r.note;
        }
        if (r.action == "choose filter" && can_load)
            c.action = WindowAction::choose_filter;
        else if (r.action == "step through" && can_load)
            c.action = WindowAction::step_through;
        else if (r.action == "copy diagnostics")
            c.action = WindowAction::copy_diagnostics;
        if (silent && r.filter_rate.empty())
            c.filter_name = "No filter loaded";
        // PLUG-119: with nothing loaded, whether or not a load has failed,
        // the box has both ways to start.
        c.start = c.action == WindowAction::choose_filter && r.filter_rate.empty() &&
                  examples != Examples::none;
        if (status == HostStatus::no_filter && can_load) {
            c.filter_name = "No filter loaded"; // DIAG-28: not the button's words again.
            c.fix.clear();
        }
        if (c.start && c.problem.empty()) {
            c.fix = words::choose_to_start; // Its headline (top_message()).
            if (c.plays.starts_with("Audio passes"))
                c.plays = "Until then a" + c.plays.substr(1);
            if (examples == Examples::listed)
                detail::append(c.plays, words::start_with_example);
            detail::append(c.plays, words::start_with_drop);
        }
        c.facts_shown = !c.filter_rate.empty();
    }
    // PLUG-44: no drop hint under the name. Choose Filter's tooltip names
    // dropping a file; so does the Fix in a window that cannot choose files.
    return c;
}

std::string latency_choice_note(std::ptrdiff_t index, int sample_rate, bool waits, bool next_start,
                                const std::optional<double>& filter_ms) {
    const auto at = static_cast<std::size_t>(index);
    const auto frames = at < host_latencies.size() ? host_latencies[at] : 0;
    return latency_note(static_cast<double>(frames), sample_rate, waits, next_start, filter_ms);
}

std::string latency_note(double frames, int sample_rate, bool waits, bool next_start,
                         const std::optional<double>& filter_ms) {
    std::string time;
    if (filter_ms && sample_rate > 0) {
        const double added = frames > 0 ? 1000 * frames / sample_rate : 0;
        time = "Reports " + detail::fixed_text(added + *filter_ms, 1) + " ms";
        // The rest of the line then says when instead.
        if (!waits && !next_start)
            time += added > 0 ? " with the filter's delay" : ": the filter's own delay";
    }
    // PLUG-52 (jrp, 26 November 2026): said even for none, so the host's
    // block size is not read as delay Convolver adds.
    else if (frames <= 0)
        time = "No added delay";
    else if (sample_rate > 0)
        time = "Adds " + detail::fixed_text(1000 * frames / sample_rate, 1) + " ms";
    // DIAG-28: what plays meanwhile, and when the choice applies, in the
    // host's terms.
    if (waits)
        return time.empty() ? "Pending: the previous latency still plays"
                            : time + "; pending: the previous latency still plays";
    if (next_start)
        return time.empty() ? "Applies when the host next starts the plug-in"
                            : time + "; applies when the host next starts the plug-in";
    return time;
}

namespace {
// PLUG-52: the Gain slider's taper, as (dB, position) corners joined by
// straight lines: most of its travel between -30 and +12 dB.
constexpr std::array<std::pair<double, double>, 4> gain_taper{
    {{min_gain_db, 0.0}, {-30.0, 0.15}, {12.0, 0.92}, {max_gain_db, 1.0}}};
} // namespace

double gain_position(double db) {
    if (!(db > gain_taper.front().first)) // NaN reads as the bottom.
        return 0;
    for (std::size_t i = 1; i < gain_taper.size(); ++i) {
        const auto [db0, at0] = gain_taper[i - 1];
        const auto [db1, at1] = gain_taper[i];
        if (db <= db1)
            return at0 + (db - db0) * (at1 - at0) / (db1 - db0);
    }
    return 1;
}

double gain_at_position(double position) {
    if (!(position > 0))
        return gain_taper.front().first;
    for (std::size_t i = 1; i < gain_taper.size(); ++i) {
        const auto [db0, at0] = gain_taper[i - 1];
        const auto [db1, at1] = gain_taper[i];
        if (position <= at1)
            return db0 + (position - at0) * (db1 - db0) / (at1 - at0);
    }
    return gain_taper.back().first;
}

std::string slider_help(std::string_view name, std::string_view reset_click) {
    const std::string reset(reset_click);
    if (name == "Gain")
        return "The level of the filtered sound, in decibels; the dry sound Mix lets through "
               "is not changed. Plays in Gain mode Manual. " +
               reset + " to put back 0 dB.";
    if (name == "Mix")
        return "The filtered (wet) sound against the input (dry): 100% is the filter alone, 0% "
               "the input alone. Keep 100% with a filter that protects a speaker driver, such as "
               "a tweeter. " +
               reset + " to put back 100%.";
    if (name == "Width")
        return "How wide the filtered sound is: 0% plays the same in both speakers, 100% leaves "
               "the filter as it was recorded, and more widens it by turning down what both "
               "speakers share. " +
               reset + " to put back 100%.";
    return {};
}

std::string choice_help(std::string_view name) {
    if (name == "Gain mode")
        // DIAG-25: in the host's terms; the command line's options are not
        // named in a plug-in.
        // DIAG-34: since PLUG-87 worked out from the filter's taps, not by
        // playing noise through it.
        // DIAG-39: what each mode is for, in the words a listener uses.
        return "Which gain plays. Manual: the Gain setting. Auto (Estimated): a gain "
               "Convolver works out for each filter so that music rarely clips, though a loud "
               "transient can; suits reverbs. Clip-safe (Static): the gain at which no input "
               "within full scale can clip; suits room correction and crossovers, but plays a "
               "long reverb far quieter than music needs. Neither is a limiter: input above "
               "full scale can still clip. Each filter gets its own gain when it loads; the "
               "Gain setting is kept for Manual.";
    if (name == "Latency")
        return "The delay Convolver adds, in frames. Smaller is less delay and more processor "
               "load. A new choice plays at once, after a gap in the sound; if it cannot be "
               "prepared, the previous one keeps playing and this row says the choice is not "
               "in use yet. The host is told the delay, so it can delay other tracks to keep "
               "them in time.";
    return {};
}

const char* const match_loudness_help =
    "Plays each reverb file as loud as the sound going in, so that trying one after another "
    "compares their sound and not their level. Convolver works the gain out from the file when it "
    "loads, and it stays the same however loud the music is. A configuration (.cfg) plays as it "
    "was designed, unless it only plays sound files as choosing them directly would and is not in "
    "a list of several.";
const char* const report_filter_delay_help =
    "Tells the host the filter's own delay as well as Latency, so it can keep other tracks in time "
    "with this one. It works for a filter that delays every frequency by the same time, such as a "
    "linear-phase correction. Leave it off to play live: the host delays everything else to match.";

const char* const value_box_help = "Type a value and press Return to set it exactly; a value "
                                   "beyond the range stops at its end.";
double message_height(double text, double most) {
    return std::min(std::max(text, 0.0), most);
}

double window_width(double given) {
    if (!(given > 0))
        return layout::width;
    return std::clamp(given, layout::width, layout::most_width);
}

double reading_width(double wide, double extra, double character) {
    const double least = wide - std::max(extra, 0.0);
    return std::min(wide, std::max(least, layout::line_characters * std::max(character, 0.0)));
}

FrameLayout frame_layout(const FrameNeeds& n) {
    FrameLayout f;
    const double whole_keep = std::clamp(n.keep, 0.0, std::max(0.0, n.explanation));
    const double room = n.height - n.top_line - n.top - n.playback;
    // What it keeps beats the workspace's least, down to the shortest
    // workspace; a reason longer than that leaves room keeps only its
    // least, and the rest scrolls in the explanation.
    const double keep = n.height > 0
                            ? std::clamp(room - shortest_workspace,
                                         std::clamp(n.least_keep, 0.0, whole_keep), whole_keep)
                            : whole_keep;
    const double wanted = std::max(message_height(n.explanation, layout::most_text), keep);
    // The plot's height for a visible workspace `shown` high, and the
    // workspace's whole height with it.
    const auto within = [&](double plot) { return n.list ? std::min(plot, n.plot) : plot; };
    const double plot_least = std::max(n.plot_least, n.plot_whole); // In larger text.
    const auto fill = [&](double shown) {
        if (n.plot > 0)
            f.plot = within(std::max(plot_least, n.plot + shown - n.workspace));
        // Above the cue at the workspace's lower edge, which would fade the
        // axis's labels.
        const double left = shown - n.above_plot - more_fade;
        if (n.plot_whole > 0 && shown > 0 && n.workspace - n.plot + f.plot > shown &&
            f.plot > left) {
            if (left >= n.plot_whole) {
                f.plot = left;
            } else {
                // Scrolled to, it stands between the cues at both edges.
                f.plot = std::clamp(shown - 2 * more_fade, n.plot_whole, plot_least);
                f.before_plot = std::max(shown - n.above_plot, 0.0);
            }
        }
        f.content = n.workspace - n.plot + f.before_plot + f.plot;
    };
    // A plot seen whole only by scrolling, with a cue at each edge then, gets
    // the room beside it even where that is less than two whole cues; where
    // it is taller than the workspace, they hide no more of it.
    const auto fade = [&] {
        const double under = f.before_plot + n.above_plot + f.plot;
        if (n.plot_whole > 0 && f.workspace_scrolls() && under > f.workspace - more_fade + 1)
            f.fade = std::clamp(std::floor((f.workspace - f.plot) / 2), 1.0, more_fade);
    };
    if (n.held && !n.held->forced && n.height > 0 && room - keep >= shortest_workspace) {
        // Only the workspace's content changed: what is in view stays.
        f.explanation = std::clamp(n.held->explanation, keep,
                                   std::max(keep, std::min(wanted, room - shortest_workspace)));
        f.workspace = room - f.explanation;
        // PLUG-134: what the plot shows (Show Difference) can need more height
        // than the plot held has, or bring back one held under the edge.
        const bool cut = n.held->plot + 1 < n.plot_whole || n.held->before_plot > 0;
        if (n.refill || cut) {
            fill(f.workspace);
        } else {
            // Raised to its least, but not into the cue at the edge.
            const double left = f.workspace - n.above_plot - more_fade;
            const double least =
                n.plot_whole > 0 ? std::clamp(left, n.plot_whole, plot_least) : plot_least;
            if (n.plot > 0)
                f.plot = within(std::max(least, n.held->plot > 0 ? n.held->plot : n.plot));
            f.content = n.workspace - n.plot + f.plot;
        }
        fade();
        f.body = n.height - n.top_line;
        return f;
    }
    if (!(n.height > 0) || room - keep >= shortest_workspace) {
        // The explanation gives up height first, down to what it keeps, so
        // the workspace shows whole with its plot at the plot's own height
        // while the explanation still holds more; then the plot gives up
        // height, then the workspace scrolls (the plan's overflow order).
        f.explanation = n.height > 0 ? std::clamp(room - n.workspace, keep, wanted) : wanted;
        f.workspace = n.height > 0 ? room - f.explanation : n.workspace;
        fill(f.workspace);
        fade();
        f.body =
            n.height > 0 ? n.height - n.top_line : n.top + f.explanation + f.workspace + n.playback;
        return f;
    }
    // Below the least: everything under the top line scrolls as one, with
    // the plot at its least and the workspace whole.
    f.forced = true;
    f.explanation = wanted;
    fill(0);
    f.workspace = f.content;
    f.body = n.top + f.explanation + f.content + n.playback;
    return f;
}

std::vector<std::string> gain_note_texts() {
    std::vector<std::string> texts;
    const auto add = [&](GainMode mode, const FilterGains& gains, bool has_filter) {
        HostSettings s;
        s.gain_mode = mode;
        if (auto note = gain_note(s, gains, has_filter); !note.empty())
            texts.push_back(std::move(note));
    };
    add(GainMode::estimate, {}, false);
    add(GainMode::estimate, {.estimate_db = std::nullopt, .estimate_failed = true}, true);
    // The longest figure a filter's gain shows.
    add(GainMode::no_clipping,
        {.estimate_db = -199.9, .no_clipping_db = -199.9, .bound_far_above_music = true}, true);
    add(GainMode::no_clipping,
        {.estimate_db = std::nullopt, .no_clipping_db = -199.9, .bound_far_above_music = true},
        true);
    // EDGE-14: Manual while Match loudness is on.
    HostSettings matched;
    matched.match_loudness = true;
    for (const double level : {99.9, -99.9}) {
        FilterGains gains;
        gains.level_db = level;
        texts.push_back(gain_note(matched, gains, true));
    }
    // PLUG-119: a file turned down, and Manual chosen in the window.
    for (auto& text : gain_rule_texts())
        texts.push_back(std::move(text));
    return texts;
}

std::vector<std::string> mix_note_texts() {
    std::vector<std::string> texts;
    for (const auto dry :
         {HostDrySignal::filter_counts, HostDrySignal::filter_routes, HostDrySignal::failed_load,
          HostDrySignal::host_counts, HostDrySignal::mismatch, HostDrySignal::chosen})
        texts.push_back(mix_note(dry));
    texts.push_back(no_filter_note());
    return texts;
}

std::vector<std::string> latency_note_texts() {
    std::vector<std::string> texts;
    // The most frames at the lowest rate a host runs at (the longest time),
    // at a rate not known, and none ("No added delay", longer still).
    const auto most = static_cast<double>(host_latencies.back());
    for (const auto& [frames, rate] :
         {std::pair{most, 8000}, std::pair{most, 0}, std::pair{0.0, 8000}})
        for (const auto& [waits, next_start] :
             {std::pair{false, false}, std::pair{true, false}, std::pair{false, true}}) {
            texts.push_back(latency_note(frames, rate, waits, next_start));
            if (rate > 0) // EDGE-13: with the longest delay of a filter's own.
                texts.push_back(latency_note(frames, rate, waits, next_start, max_slot_delay_ms));
        }
    return texts;
}

std::vector<std::string> filter_delay_note_texts() {
    return reverb_note_texts().delay;
}
std::vector<std::string> match_note_texts() {
    return reverb_note_texts().match;
}
std::vector<std::string> match_advice_texts() {
    return reverb_note_texts().advice;
}
std::vector<std::string> match_brief_texts() {
    return reverb_note_texts().brief;
}
std::vector<std::string> width_note_texts() {
    auto texts = reverb_note_texts().width;
    texts.emplace_back(words::dry_unchanged);
    return texts;
}

ExplanationHeights explanation_heights(double whole, double through_fix, double three_lines) {
    if (!(whole > 0))
        return {};
    const double keep = std::min(whole, std::max(through_fix, three_lines));
    return {whole, keep, std::min(keep, three_lines)};
}

double least_height(const LeastParts& p) {
    const double top = p.description + layout::under_description + p.bar + layout::under_bar +
                       p.box + 2 * p.headline + layout::under_problem + layout::problem_line +
                       layout::above_workspace;
    return p.top_line + top + p.three_lines + least_workspace + p.playback;
}

TopLineFit top_line_fit(double room, double choose, double steps, double status, double bypass) {
    const double end = bypass > 0 ? layout::before_bypass + bypass : 0;
    TopLineFit f;
    f.choose = choose > 0 && choose + end <= room;
    const double start = f.choose ? choose + layout::after_choose : 0;
    f.status = status > 0 && (f.choose || !(choose > 0)) && start + status + end <= room;
    f.steps = steps > 0 && f.choose && (f.status || !(status > 0)) &&
              start + steps + (f.status ? layout::least_name + status : 0) + end <= room;
    return f;
}

std::vector<std::string> status_slot_words() {
    std::vector<std::string> out(host_status_names.begin(), host_status_names.end());
    out.emplace_back(words::loaded);
    return out;
}

FrameChange frame_change(const std::optional<FrameKey>& laid, const FrameKey& now) {
    if (!laid || laid->width != now.width || laid->height != now.height || laid->scale != now.scale)
        return FrameChange::resize;
    if (laid->workspace != now.workspace || laid->beside != now.beside)
        return FrameChange::workspace;
    if (laid->top != now.top || laid->message != now.message || laid->filter != now.filter ||
        laid->drawn != now.drawn)
        return FrameChange::content;
    if (laid->view != now.view || laid->input != now.input || laid->caption != now.caption ||
        laid->outputs != now.outputs)
        return FrameChange::choice;
    return FrameChange::display;
}

bool host_keeps_window_size(std::string_view program) {
    return program.starts_with("AUHostingService");
}

FrameSize opening_size(FrameSize remembered, FrameSize screen, double least) {
    FrameSize s{window_width(remembered.width),
                remembered.height > 0 ? remembered.height : opening_height};
    if (screen.width > 0)
        s.width = std::max(layout::width, std::min(s.width, screen.width - host_frame.width));
    if (screen.height > 0)
        s.height = std::min(s.height, screen.height - host_frame.height);
    s.height = std::max(s.height, least);
    return s;
}

// PLUG-130: a filter that protects a driver cannot always be recognised.
const char* const bypass_help = "Lets the audio through without the filter, as the host's own "
                                "bypass does; the host records the change like any other. Don't "
                                "use it with a filter that protects a speaker driver, such as a "
                                "tweeter.";

std::string choose_help(bool split) {
    // The split button's main part chooses a file, as Windows split buttons
    // do the usual action, and only its arrow opens the menu.
    const std::string menu = split ? "; the arrow also reloads it or loads a recent one, and you "
                                     "can drop the file on this window."
                                   : ", reloads it, or loads a recent one; you can also drop the "
                                     "file on this window.";
    return "Loads an IR file, .cfg, configuration list or Convolver .vstpreset as the filter (a "
           "preset brings its Gain, Gain mode, Mix and Latency too)" +
           menu +
           " The project keeps the filter itself and its file's name, as a preset does, so "
           "moving the file later does not change it.";
}

const char* const diagnostics_help = "Copies this report and Convolver's recent log lines, ready "
                                     "to paste into a problem report.";

const char* const clear_peaks_help =
    "Clears the peaks, the count of samples over full scale and the processing time. "
    "Measuring starts again at once; the sound and the settings stay as they are.";

std::string log_help(std::string_view file_manager) {
    return "Shows the Convolver log file in " + std::string(file_manager) + ".";
}

const char* const reload_help = "Reads the filter file again, for example after changing it in "
                                "another program. Available for a file loaded in this window, "
                                "not for a filter from the saved project or a preset.";
const char* const watch_help = "While this window is open, reads the filter again when its file, "
                               "or a file a .cfg or list names, changes.";
const char* const folder_help =
    "Loads a folder that holds the same filter at several sample rates. The file for the host's "
    "rate plays, as from a configuration list.";
const char* const step_through_help =
    "Loads the first filter in the folder. Next and Previous beside Choose Filter then go through "
    "the others.";
const char* const choose_prompt = "Choose an IR file, .cfg, configuration list or Convolver "
                                  ".vstpreset to use as the filter";
const char* const choose_button = "Load";

std::string file_name(const std::string& path) {
    const auto name = detail::chosen_name(path);
    return name.empty() ? path : name;
}

bool pair_or_folder(const std::string& path) {
    const auto file = detail::utf8_path(path);
    std::error_code error;
    return std::filesystem::is_directory(file, error) ||
           (detail::split_pair(path) && !std::filesystem::exists(file, error));
}

std::string reload_title(const std::string& path) {
    return path.empty() ? "Reload" : "Reload " + file_name(path);
}

std::string watch_note(const std::string& path, const std::vector<std::string>& files,
                       bool watching) {
    if (!watching || path.empty())
        return {};
    // A pair or a folder is none of its files. By name, as a file's folder can
    // be spelled in two ways (a short name on Windows, a link).
    if (!files.empty() && std::ranges::none_of(files, [name = file_name(path)](const auto& file) {
            return file_name(file) == name;
        }))
        return "Reloads when its files change.";
    return "Reloads when " + file_name(path) + " changes.";
}

StepNote watched_note(const std::string& path, const std::vector<std::string>& files,
                      bool watching) {
    StepNote note;
    note.text = note.help = watch_note(path, files, watching);
    if (const std::string before = "Reloads when ", name = file_name(path);
        note.text == before + name + " changes.") {
        note.name = name;
        note.name_at = before.size();
        note.brief = "Reloads when changed.";
    }
    return note;
}

std::string fitted_note(const StepNote& note, const std::function<bool(const std::string&)>& fits) {
    if (note.name.empty() || fits(note.text))
        return note.text;
    // Where each letter starts, a combining accent (U+0300 to U+036F) or kana
    // voicing mark (U+3099, U+309A) with its own, as macOS file names have them.
    std::vector<std::size_t> letters;
    for (std::size_t i = 0; i < note.name.size(); ++i) {
        const auto byte = static_cast<unsigned char>(note.name[i]);
        const auto next =
            i + 1 < note.name.size() ? static_cast<unsigned char>(note.name[i + 1]) : 0U;
        const auto last =
            i + 2 < note.name.size() ? static_cast<unsigned char>(note.name[i + 2]) : 0U;
        const bool accent = byte == 0xCCU || (byte == 0xCDU && next < 0xB0U) ||
                            (byte == 0xE3U && next == 0x82U && (last == 0x99U || last == 0x9AU));
        if ((byte & 0xC0U) != 0x80U && !accent)
            letters.push_back(i);
    }
    const std::string before = note.text.substr(0, note.name_at),
                      after = note.text.substr(note.name_at + note.name.size());
    const auto cut = [&](std::size_t keep) { // Half at either end.
        return before + note.name.substr(0, letters[(keep + 1) / 2]) + "\u2026" +
               note.name.substr(letters[letters.size() - keep / 2]) + after;
    };
    // Less than four letters at either end say nothing of the name.
    constexpr std::size_t least = 8;
    if (letters.size() <= least + 1 || !fits(cut(least)))
        return note.brief;
    std::size_t kept = least, over = letters.size();
    while (over - kept > 1) {
        const auto half = (kept + over) / 2;
        (fits(cut(half)) ? kept : over) = half;
    }
    return cut(kept);
}

double note_width(double full, double description, double note) {
    const double kept = std::min(note, full / 2) + note_gap;
    return std::min(note, full - std::min(description, full - kept) - note_gap);
}

StepControls step_controls(const HostWindowFacts& facts) {
    const auto& why = facts.step_refused;
    if (!why.empty()) {
        // Its first sentence, as the menus write the others' reasons.
        auto reason = why.substr(0, why.find(". "));
        if (reason.ends_with('.'))
            reason.pop_back();
        reason[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(reason[0])));
        return {false, why, why, std::move(reason)};
    }
    const char* const rest = " filter in this folder and loads it. Files that do not suit the "
                             "track are skipped.";
    return {true,
            std::string("Goes to the previous") + rest,
            std::string("Goes to the next") + rest,
            {}};
}
StepNote step_note(const HostWindowFacts& facts) {
    const auto& step = facts.step;
    if (!step.position)
        return {};
    StepNote note;
    note.brief = note.text = std::to_string(step.position) + " of " + std::to_string(step.count);
    if (!step.folder.empty()) {
        note.text += " in ";
        note.name_at = note.text.size();
        note.text += note.name = step.folder;
    }
    if (step.skipped.empty()) {
        note.help = note.text;
        return note;
    }
    const std::string skipped = " · " + std::to_string(step.skipped.size()) + " skipped";
    note.text += skipped;
    note.brief += skipped;
    // A tooltip as long as the folder would not fit the screen.
    constexpr std::size_t most = 12;
    note.help = note.text + "\nSkipped, as they do not suit the track:"; // A narrow line cuts it.
    for (std::size_t i = 0; i < std::min(step.skipped.size(), most); ++i)
        note.help += "\n" + step.skipped[i].name + ": " + step.skipped[i].reason;
    if (step.skipped.size() > most)
        note.help += "\nand " + std::to_string(step.skipped.size() - most) + " more";
    return note;
}
std::string list_note(const HostWindowFacts& facts) {
    if (std::ranges::none_of(facts.list, &HostListRow::plays))
        return {};
    return facts.list_rates > 1 ? "✓ plays now. If the host changes to another of these rates, "
                                  "its file plays instead."
                                : "✓ plays now.";
}
std::optional<HostLayout> host_layout(const HostWindowFacts& facts) {
    if (!facts.host_inputs || !facts.host_outputs || facts.sample_rate <= 0)
        return std::nullopt;
    return HostLayout{.sample_rate = facts.sample_rate,
                      .inputs = static_cast<std::size_t>(facts.host_inputs),
                      .outputs = static_cast<std::size_t>(facts.host_outputs)};
}
std::string last_step(const HostWindowFacts& facts) {
    return facts.step.position && !facts.step.chosen ? facts.filter_path : std::string();
}

GainDisplay gain_display(double choice, GainMode reported) {
    if (!std::isfinite(choice) || std::lround(choice) == 0)
        return GainDisplay::manual;
    return std::lround(choice) == static_cast<long>(reported) ? GainDisplay::automatic
                                                              : GainDisplay::pending;
}

std::string spoken_setting(std::string_view number, std::string_view unit) {
    std::string spoken(number);
    if (spoken.empty() || unit.empty())
        return spoken;
    if (unit.front() != '%' && unit.front() != ' ')
        spoken += ' '; // "-6 dB", but "50% wet".
    spoken += unit;
    return spoken;
}

std::optional<double> typed_value(std::string_view text, double minimum, double maximum) {
    std::string typed(text);
    replace_all(typed, "−", "-"); // The minus sign.
    std::ranges::replace(typed, ',', '.');
    // Read in the classic locale, so a host's LC_NUMERIC cannot change it.
    const auto number = detail::decimal_value(typed);
    if (!number || !std::isfinite(*number))
        return std::nullopt;
    return std::clamp(*number, minimum, maximum);
}

void SettingEdits::begin(std::size_t i) {
    if (open_ == i)
        return;
    close();
    open_ = i;
    if (host_.begin)
        host_.begin(i);
}

void SettingEdits::close() {
    if (open_ == none)
        return;
    const std::size_t i = open_;
    open_ = none; // Before the host hears of it, which may call back.
    if (host_.end)
        host_.end(i);
}

void SettingEdits::set(std::size_t i, double value) {
    const bool own = open_ != i;
    if (own)
        begin(i);
    if (host_.write)
        host_.write(i, value);
    if (own)
        close();
}

void SettingEdits::reset(std::size_t i, double initial) {
    drop_typing(i);
    set(i, initial);
}

void SettingEdits::hold(std::size_t i) {
    if (open_ == i)
        close();
    drop_typing(i);
}

SettingEdits::Typed SettingEdits::commit(std::size_t i, std::string_view text, double minimum,
                                         double maximum) {
    if (typed_ != i)
        return {};
    typed_ = none;
    const auto value = typed_value(text, minimum, maximum);
    if (!value)
        return {Typed::Outcome::refused, 0};
    set(i, *value);
    return {Typed::Outcome::set, *value};
}

std::vector<RecentEntry> recent_entries(const std::vector<std::string>& files) {
    std::vector<std::string> shown;
    std::vector<std::filesystem::path> paths;
    for (const auto& file : files) {
        const auto exists = [](const std::string& path) {
            std::error_code error;
            return !path.empty() && std::filesystem::exists(detail::utf8_path(path), error);
        };
        // EDGE-19: a pair's path names two files.
        const auto pair = detail::split_pair(file);
        if (!exists(file) && !(pair && exists(pair->left) && exists(pair->right)))
            continue;
        shown.push_back(file);
        paths.push_back(detail::utf8_path(exists(file) ? file : detail::shown_path(file)));
    }
    // PLUG-100: the file's name and its folder's, and for files whose two
    // would match (copies of a filter.cfg in an installed and a downloaded
    // examples folder), the folders that tell them apart, outermost first.
    const auto names = detail::distinguishing_names(paths, 2);
    std::vector<RecentEntry> entries;
    entries.reserve(shown.size());
    for (std::size_t i = 0; i < shown.size(); ++i) {
        const auto& named = names[i];
        std::string folders;
        for (std::size_t k = named.size(); k-- > 1;)
            folders += named[k] + (k > 1 ? "/" : "");
        entries.push_back(
            {folders.empty() ? named[0] : named[0] + " — " + folders, std::move(shown[i])});
    }
    return entries;
}

std::vector<RecentEntry> try_entries(const std::filesystem::path& folder) {
    std::vector<RecentEntry> entries;
    if (folder.empty())
        return entries;
    for (const auto& example : try_examples) {
        const auto path = folder / detail::utf8_path(example.file);
        std::error_code error;
        if (!std::filesystem::is_regular_file(path, error))
            continue;
        entries.push_back(
            {std::string(example.name) + " — " + example.description, detail::utf8_string(path)});
    }
    return entries;
}

std::string no_examples(const std::filesystem::path& folder) {
    return folder.empty() ? "Folder unavailable"
                          : "No examples found in " + detail::utf8_string(folder);
}

bool is_try_example(const std::string& path, const std::filesystem::path& folder) {
    if (path.empty() || folder.empty())
        return false;
    const auto chosen = detail::utf8_path(path);
    for (const auto& example : try_examples)
        if (chosen == folder / detail::utf8_path(example.file))
            return true;
    return false;
}

// The worker owns its mailbox until its last filesystem call returns.
// It sees copied paths only, never a window or a host. A replacement
// baseline supersedes any scan in flight, even for the same file.
//
// PLUG-106: a new baseline takes over the worker while it is idle.
// ROBUST-22: it starts another rather than wait for one in a filesystem
// call, which may be stalled (an unresponsive network drive), and a
// cancelled worker ends once that call returns. At most
// max_abandoned_scans cancelled workers are left waiting so, process-wide;
// past that no new check starts (the filter that plays stays) until one
// ends, and the window's next check tries again.
namespace {
constexpr int max_abandoned_scans = 8;
std::atomic<int> abandoned_scans{0};
std::atomic<std::uint64_t> started_workers{0};
} // namespace

struct FileWatch::Sampler {
    std::mutex mutex;
    std::condition_variable wake;
    Paths next;
    std::optional<Stamps> result;
    bool busy = false;     // Asked for a scan whose result is not in yet.
    bool scanning = false; // In the filesystem calls of one, without the lock.
    std::atomic<bool> stopped{false};

    void run() {
        // run() returns only once cancel() has counted this worker.
        struct Ended {
            ~Ended() {
                abandoned_scans.fetch_sub(1);
            }
        } ended;
        std::unique_lock lock(mutex);
        for (;;) {
            wake.wait(lock, [this] { return stopped || !next.empty(); });
            if (stopped)
                return;
            Paths paths;
            paths.swap(next);
            scanning = true;
            lock.unlock();
            std::optional<Stamps> scan;
            try {
                scan.emplace();
                scan->reserve(paths.size());
                for (const auto& file : paths) {
                    if (stopped)
                        return;
                    scan->push_back(detail::file_stamp(file));
                }
            } catch (...) {
                scan.reset(); // No partial observation. Retry on the next timer tick.
            }
            lock.lock();
            scanning = false;
            result = std::move(scan);
            busy = false;
        }
    }

    void cancel() noexcept {
        std::lock_guard lock(mutex);
        if (!stopped) {
            abandoned_scans.fetch_add(1); // Counted before run() can see it and end.
            stopped = true;
        }
        wake.notify_one();
    }

    static std::shared_ptr<Sampler> start() {
        if (abandoned_scans.load() >= max_abandoned_scans)
            throw std::runtime_error("too many file checks still waiting for the system");
        auto state = std::make_shared<Sampler>();
#if defined(_WIN32) && defined(_MSC_VER)
        // As for the processor reclaimer, the Microsoft CRT holds the DLL
        // through thread exit. Never join from the Windows loader lock.
        std::thread([state] { state->run(); }).detach();
#else
        // Keep join handles outside the view. Collect finished threads
        // on the next start and wait for any last scan at module unload.
        struct Worker {
            std::weak_ptr<Sampler> owner;
            std::thread thread;
            explicit Worker(const std::shared_ptr<Sampler>& s)
                : owner(s), thread([s] { s->run(); }) {}
            ~Worker() {
                if (auto active = owner.lock())
                    active->cancel();
                thread.join();
            }
        };
        static std::mutex guard;
        static std::list<Worker> workers;
        std::lock_guard lock(guard);
        workers.remove_if([](const Worker& w) { return w.owner.expired(); });
        workers.emplace_back(state);
#endif
        ++started_workers;
        return state;
    }

    // Asks for a scan of `files` in place of any asked for before, unless
    // the worker is in a filesystem call, which may never return.
    bool request(const Paths& files) {
        Paths copy = files;
        std::lock_guard lock(mutex);
        if (scanning)
            return false;
        next.swap(copy);
        result.reset();
        busy = true;
        wake.notify_one();
        return true;
    }

    std::optional<Stamps> collect(const Paths& files) {
        {
            std::lock_guard lock(mutex);
            if (busy)
                return std::nullopt;
            if (result)
                return std::exchange(result, std::nullopt);
        }
        request(files);
        return std::nullopt;
    }
};

FileWatch::FileWatch() = default;
FileWatch::~FileWatch() {
    stop();
}

std::uint64_t FileWatch::workers_started() noexcept {
    return started_workers.load();
}

void FileWatch::stop() noexcept {
    if (sampler_)
        sampler_->cancel();
    sampler_.reset();
    changed_.reset();
    baseline_ = false;
}

void FileWatch::enable(bool enabled) noexcept {
    if (enabled_ != enabled) {
        enabled_ = enabled;
        settle();
    }
}

void FileWatch::follow(std::string path, const std::vector<std::string>& files,
                       std::uint64_t request, const Stamps& stamps,
                       const std::filesystem::path& examples) {
    if (is_try_example(path, examples)) {
        follow({}, {});
        return;
    }
    if (request == request_ && path == path_ && files == files_)
        return;
    Paths paths;
    Stamps initial;
    for (std::size_t i = 0; i < files.size(); ++i) {
        if (files[i].empty())
            continue;
        paths.push_back(detail::utf8_path(files[i]));
        if (stamps.size() == files.size())
            initial.push_back(stamps[i]);
    }
    files_ = files;
    path_ = std::move(path);
    watched_ = std::move(paths);
    request_ = request;
    settle();
    // The first background result is an observation, not a new baseline:
    // an edit since the loader opened an IR must survive even a slow scan.
    if (enabled_ && !initial.empty()) {
        loaded_ = std::move(initial);
        baseline_ = true;
    }
}

void FileWatch::settle() noexcept {
    changed_.reset();
    baseline_ = false;
    if (!enabled_ || path_.empty() || watched_.empty()) {
        stop();
        return;
    }
    try {
        if (sampler_ && sampler_->request(watched_))
            return;
        // A previous selection may be stalled in a filesystem call. Give
        // the replacement its own mailbox without waiting for that call.
        stop();
        sampler_ = Sampler::start();
        sampler_->request(watched_);
    } catch (...) {
        stop(); // A worker or a path copy could not be allocated. Retry later.
    }
}

bool FileWatch::settled() noexcept {
    if (!enabled_ || path_.empty() || watched_.empty())
        return false;
    try {
        if (!sampler_) {
            sampler_ = Sampler::start();
            sampler_->request(watched_);
        }
        if (baseline_)
            return true;
        if (auto first = sampler_->collect(watched_)) {
            loaded_ = std::move(*first);
            baseline_ = true;
        }
    } catch (...) {
        // Keep a load-time baseline through transient worker allocation failures.
        return false;
    }
    return baseline_;
}

std::optional<bool> FileWatch::due() noexcept {
    const auto ready = poll();
    if (ready && *ready)
        acknowledge();
    return ready;
}

std::optional<bool> FileWatch::poll() noexcept {
    if (!enabled_ || path_.empty() || watched_.empty())
        return false;
    if (!settled())
        return std::nullopt;
    try {
        if (auto now = sampler_->collect(watched_))
            return stable(std::move(*now));
    } catch (...) {
        // No observation. Leave the last successful baseline alone.
    }
    return std::nullopt;
}

bool FileWatch::stable(Stamps now) {
    if (now == loaded_) {
        changed_.reset();
        return false;
    }
    if (!changed_ || now != *changed_) {
        changed_ = std::move(now); // Changed: due once it has stayed so for one check.
        return false;
    }
    // ROBUST-22: due when a file that is there changed. The files watched
    // are those the loaded filter named, so a changed .cfg or list, or a
    // link pointed elsewhere (CFG-5), may no longer need one that has gone:
    // the loader resolves the new dependencies, and a failed load keeps
    // the filter that plays. A change that only removed files is taken as
    // seen, and the loaded filter keeps playing.
    for (std::size_t i = 0; i < now.size(); ++i)
        if (now[i].available && (i >= loaded_.size() || now[i] != loaded_[i]))
            return true;
    acknowledge();
    return false;
}

void FileWatch::acknowledge() noexcept {
    loaded_ = std::move(*changed_);
    changed_.reset();
}

std::optional<std::string> FileWatch::reload_due(const std::function<void()>& reread) noexcept {
    try {
        const auto changed = poll();
        if (!changed)
            return std::nullopt;
        if (!*changed) {
            if (sampler_)
                sampler_->request(watched_); // One scan per timer interval.
            return std::nullopt;
        }
        auto path = path_;
        // A new request (even for this path), disabling or clearing the
        // watch resets changed_. If reread throws, leave the change pending
        // so another scan can confirm it before we try again.
        if (reread)
            reread();
        if (changed_) {
            acknowledge();
            return path;
        }
    } catch (...) {
        // A timer must never propagate an allocation or report error to the host.
    }
    return std::nullopt;
}

namespace {
// Where a level lies on a level bar.
double bar_fraction(double level) {
    return level > 0 ? std::clamp(1 - 20 * std::log10(level) / meter_bar_db, 0.0, 1.0) : 0;
}
} // namespace

std::string meter_help() {
    return "What the plug-in's outputs actually played, measured on the samples the host "
           "receives, since the host last started the plug-in, a filter was loaded or " +
           std::string(words::clear_peaks) + " was pressed. The theoretical peak under " +
           words::host_and_signal +
           " is the most the filter could reach; these are what the audio reached.";
}

std::string clip_advice() {
    return "Samples over full scale clip where the audio becomes fixed point, as for a sound "
           "card or a 16- or 24-bit file. Choose Gain mode Clip-safe (Static), or set a lower "
           "Gain in Manual, then press " +
           std::string(words::clear_peaks) +
           ". Gain does not reach the unfiltered input that Bypass or a Mix below 100% plays: "
           "if that is over full scale, lower the level coming into the plug-in.";
}

std::string meter_note() {
    return "Measured since the host started the plug-in, a filter loaded or you pressed " +
           std::string(words::clear_peaks) + ".";
}

std::string clip_note() {
    return "Choose Gain mode Clip-safe (Static), or a lower Gain, then press " +
           std::string(words::clear_peaks) + ".";
}

std::string input_help() {
    return "The loudest sample the host sent into the plug-in, before the filter and Gain, since "
           "the same moment as the outputs' peaks. A recording that was clipped when it was made "
           "has samples at full scale here, whatever filter plays.";
}

std::string input_clip_note() {
    return "The input is over full scale too. Lower the level coming into the plug-in, then "
           "press " +
           std::string(words::clear_peaks) + ".";
}

OutputMeterContent OutputMeterReader::read(const std::optional<HostMeters>& meters,
                                           Clock::time_point now) {
    OutputMeterContent content;
    content.help = meter_help();
    content.input_help = input_help();
    if (!meters) {
        frames_.reset();
        time_lines_.clear();
        content.summary = "Measured once the host starts the plug-in.";
        return content;
    }
    const auto& m = *meters;
    // Unchanged for meter_stop_ms: the host is not calling the plug-in now.
    if (!frames_ || *frames_ != m.frames) {
        frames_ = m.frames;
        changed_ = now;
    }
    const bool stopped = now - changed_ >= std::chrono::milliseconds(meter_stop_ms);
    content.available = true;
    const auto overs = m.total_overs();
    const auto time = measured_time(m);
    const auto loudest = loudest_words(m);
    content.summary = loudest.empty() ? std::string("No audio") : "Peak " + loudest;
    content.summary += (time.empty() ? std::string() : " in " + time) + "; " +
                       (overs ? overs_words(overs) : std::string("no samples over full scale"));
    if (m.hidden)
        content.summary = "Levels are hidden during the blind comparison. Reveal brings them back.";
    content.over = overs != 0;
    content.input = input_words(m);
    content.input_over =
        std::ranges::any_of(m.inputs, [](const HostInputMeter& i) { return i.peak > 1; });
    const auto active = static_cast<float>(std::pow(10.0, meter_active_db / 20));
    for (std::size_t c = 0; c < m.outputs.size(); ++c) {
        const auto& o = m.outputs[c];
        OutputMeterRow row;
        // Just after Clear Peaks the level can still be high from before
        // it: an output is receiving audio only once it has played since.
        row.active = !stopped && o.peak > 0 && o.level >= active;
        row.name = "Out " + std::to_string(c + 1);
        if (o.peak == 0) {
            row.level = "no audio yet";
        } else {
            row.level = (row.active ? dbfs_text(o.level) + " now" : std::string("no audio now")) +
                        ", peak " + dbfs_text(o.peak);
            if (o.overs)
                row.level += ", " + overs_words(o.overs);
            row.bar = row.active ? bar_fraction(o.level) : 0;
            row.bar_peak = bar_fraction(o.peak);
        }
        content.rows.push_back(std::move(row));
    }
    // EDGE-23: at once when it starts or starts again (Clear Peaks, a new
    // filter or start), otherwise every processing_time_ms at most.
    const auto calls = m.processing.calls;
    if (time_lines_.empty() || calls < time_calls_ ||
        now - time_at_ >= std::chrono::milliseconds(processing_time_ms) ||
        (calls == 0) != (time_calls_ == 0)) {
        time_lines_ = processing_time_lines(m);
        time_calls_ = calls;
        time_at_ = now;
    }
    content.processing_time = time_lines_;
    return content;
}

std::vector<HostReference> technical_details(const std::vector<HostReference>& reference,
                                             const std::vector<HostReference>& time) {
    auto lines = reference;
    const auto software = std::ranges::find_if(
        lines, [](const HostReference& line) { return line.first == "Software"; });
    lines.insert(software, time.begin(), time.end());
    return lines;
}

ShownWorkspaces shown_workspaces(Workspace chosen, bool wanted, bool fits) {
    if (!wanted || !fits)
        return {.workspace = chosen, .beside = false, .speakers_offered = true};
    const bool alone = chosen != Workspace::response && chosen != Workspace::speakers;
    return {.workspace = alone ? chosen : Workspace::response,
            .beside = !alone,
            .speakers_offered = false};
}

bool speakers_fit_beside(double wide, double speakers) {
    return speakers > 0 && wide >= layout::inner + layout::column_gap + speakers;
}

double column_list_height(double room, double rest, double rows) {
    return std::max(std::min(room - rest, rows), std::min(least_plot, rows));
}

std::string beside_title(bool speakers_named) {
    return std::string(workspace_name(Workspace::speakers, speakers_named)) + " beside " +
           words::response;
}

const char* const beside_help =
    "Shows each output's level and settings next to the plot. In a narrower window they have a "
    "view of their own again.";

const char* workspace_name(Workspace workspace, bool speakers_named) {
    switch (workspace) {
    case Workspace::response:
        return words::response;
    case Workspace::speakers:
        return speakers_named ? words::speakers : words::outputs;
    case Workspace::reverb:
        return words::reverb;
    case Workspace::details:
        return words::details;
    }
    return "";
}

Workspace& chosen_workspace() {
    static Workspace chosen = workspaces.front();
    return chosen;
}

std::optional<TopMessage> top_message(const WindowContent& c) {
    TopMessage m;
    m.kind = TopKind::failure;
    m.plays = c.plays;
    m.cause = c.cause;
    m.fix = c.fix;
    m.note = c.note;
    m.action = c.action;
    m.start = c.start;
    if (!c.filter_refused.empty()) {
        // DIAG-44: what was refused, what still plays, then why.
        m.headline = c.filter_refused;
        if (!c.filter_playing.empty())
            m.plays = c.filter_playing;
        m.reason = c.problem;
        return m;
    }
    if (!c.problem.empty()) {
        // The box takes the Status's colour, as DIAG-2's message box did:
        // red for Load failed or no report, orange for Audio fault,
        // Mismatch and Silent and for a notice about a filter that plays
        // (DIAG-39), so the box and the Status beside it agree.
        if (c.available && c.message_tone() != StatusTone::failure)
            m.kind = TopKind::warning;
        m.headline = c.problem;
        return m;
    }
    if (!c.message_shown())
        return std::nullopt;
    // Not a problem: what to do comes first ("Choose a filter…"), then
    // what plays and why.
    m.kind = TopKind::notice;
    if (!c.fix.empty()) {
        m.headline = c.fix;
        m.fix.clear();
    } else {
        m.headline = c.plays;
        m.plays.clear();
    }
    return m;
}

void LateBlocks::read(const std::optional<HostMeters>& meters, double now) {
    if (!meters) {
        *this = {};
        return;
    }
    const auto count = meters->processing.overruns;
    const bool unknown = !count_ || now - read_at_ >= late_blocks_seconds;
    // The late count may have passed its last reading again by now; the calls
    // take longer to.
    const auto calls = meters->processing.calls;
    const bool restarted = count_ && (count < *count_ || calls < calls_);
    const auto more = unknown ? 0 : restarted ? count : count - *count_;
    if (unknown || restarted) {
        times_.clear();
        noticed_ = false;
    }
    count_ = count;
    calls_ = calls;
    read_at_ = now;
    std::erase_if(times_, [&](double t) { return now - t >= late_blocks_seconds; });
    times_.insert(times_.end(),
                  static_cast<std::size_t>(std::min<std::uint64_t>(more, late_blocks_noticed)),
                  now);
    if (times_.size() > late_blocks_noticed)
        times_.erase(times_.begin(), times_.end() - late_blocks_noticed);
    if (times_.empty())
        noticed_ = false;
    else if (times_.size() == late_blocks_noticed)
        noticed_ = true;
}

std::optional<TopMessage> late_message(const LateBlocks& late, bool larger) {
    if (!late.noticed())
        return std::nullopt;
    TopMessage m;
    m.headline = "Convolver has run late, so the sound may have clicked.";
    m.fix = larger ? "Choose a larger Latency, below: it uses less processor time."
                   : "Close other plug-ins or programs, or choose a shorter filter.";
    m.note = "Details has the figures.";
    return m;
}

TopMessage kept_message(TopMessage message) {
    message.cause.clear();
    message.note.clear();
    return message;
}

const char* kind_word(TopKind kind) {
    switch (kind) {
    case TopKind::failure:
        return "Problem";
    case TopKind::warning:
        return "Warning";
    case TopKind::notice:
        break;
    }
    return "Notice";
}

const char* fix_title(WindowAction action) {
    switch (action) {
    case WindowAction::choose_filter:
        return words::choose_file;
    case WindowAction::copy_diagnostics:
        return words::copy_diagnostics;
    case WindowAction::step_through:
        return words::step_through;
    case WindowAction::clear_solo:
        return words::clear_solo;
    case WindowAction::show_speakers:
        return words::show_speakers;
    case WindowAction::none:
        break;
    }
    return "";
}

bool message_announced(const std::optional<TopMessage>& before, const TopMessage& now,
                       bool opened) {
    const bool same = before && before->kind == now.kind && before->headline == now.headline;
    return !opened && now.kind != TopKind::notice && !same;
}

std::string filter_description(const WindowContent& c) {
    if (!c.facts_shown)
        return {};
    // EDGE-19: the entry of a list that plays, and how many rates it has.
    const auto of = c.list_rates > 1 && std::ranges::any_of(c.list, &HostListRow::plays)
                        ? ", 1 of " + std::to_string(c.list_rates) + " rates"
                        : std::string();
    auto text = c.filter_channels + " · " + c.filter_rate + of + " · " + c.filter_length + " long";
    if (c.status == HostStatus::mismatch)
        text = "Filter: " + text;
    if (!c.filter_speakers.empty())
        text += " · " + c.filter_speakers;
    return text;
}

} // namespace convolver::view
