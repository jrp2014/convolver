// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-2 step 7: see response_view.hpp.
#include "response_view.hpp"
#include "comparison_edit.hpp"
#include "decimal_text.hpp"
#include "host_log.hpp"
#include "output_settings.hpp"
#include "outputs_view.hpp"
#include "recent_files.hpp"
#include "replace_file.hpp"
#include "response_comparison.hpp"
#include "window_model.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <charconv>
#include <cmath>
#include <fstream>
#include <functional>
#include <limits>
#include <map>
#include <ranges>
#include <string_view>
#include <system_error>
#include <utility>

namespace convolver::view {
namespace {
constexpr double nan = std::numeric_limits<double>::quiet_NaN();
constexpr double lowest_shown_hz = 20, highest_shown_hz = 20000;
constexpr std::size_t most_curves = 8; // Up to eight curves (the plan's "What it shows").
constexpr double long_decay_s = 0.5;
// EDGE-4: the strip under Frequency's plot (about 50 points of its 180), and
// the least difference worth a mark.
constexpr double difference_share = 0.3, least_marked_db = 0.5;
// Of the points a wide plot adds, and of its lines on the speakers' settings.
constexpr std::size_t most_wide_marks = 4;
constexpr const char* minus = "\u2212";

std::string number(double v, int places) {
    return detail::signed_text(detail::fixed_text(v, places));
}
std::string level(double db) {
    return detail::signed_text(level_text(db));
}
std::string seconds(double s) {
    return detail::signed_text(seconds_text(s));
}
// The summaries' minus signs, which are ASCII, as the window writes them.
std::string window_text(std::string text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        const bool negative = text[i] == '-' && i + 1 < text.size() &&
                              (std::isdigit(static_cast<unsigned char>(text[i + 1])) != 0) &&
                              (i == 0 || text[i - 1] == ' ' || text[i - 1] == '(');
        out += negative ? std::string(minus) : std::string(1, text[i]);
    }
    return out;
}
// "4.2 dB" without a sign, for a figure whose direction the words give.
std::string level_text_plain(double db) {
    return detail::fixed_text(std::abs(db), 1) + " dB";
}

// --- Effective response ------------------------------------------------------

// What an instance does after a filter: its outputs' settings, and the level
// and delay the filter plays at.
struct Playing {
    const HostOutputs& speakers;
    double db = 0;
    double delay_ms = 0;
    // The frames by which output `c` is delayed.
    std::size_t delay(std::size_t c, int rate) const {
        return speakers.play(c, rate).delay +
               static_cast<std::size_t>(std::llround(delay_ms * rate / 1000));
    }
};
// The response as it plays: the gain, what matches it to the filter it is
// compared with, and each output's trim, polarity and
// delay applied (a scale and a shift, so a change redraws without analysing
// again). The envelope and the decay curves are relative to their own peaks
// and stay as they are: what draws them starts them after Playing::delay().
FilterResponse as_played(const FilterResponse& r, const Playing& playing) {
    const auto& speakers = playing.speakers;
    FilterResponse e = r;
    for (auto& p : e.pairs) {
        const auto setting = speakers.settings && p.output < speakers.settings->size()
                                 ? (*speakers.settings)[p.output]
                                 : HostOutputSettings{};
        const double db = playing.db + setting.trim_db;
        const double g = std::pow(10.0, db / 20) * (setting.inverted ? -1 : 1);
        const auto shift = [&](std::vector<float>& levels) {
            for (auto& v : levels)
                v = static_cast<float>(v + db);
        };
        shift(p.magnitude_db);
        for (auto& v : p.start)
            v = static_cast<float>(v * g);
        p.peak *= g;
        p.first_arrival *= g;
        for (auto& path : p.paths) {
            shift(path.magnitude_db);
            path.gain *= g;
        }
        if (setting.inverted)
            for (auto& v : p.phase_deg)
                v += v > 0 ? -180 : 180;
        if (const auto delay = playing.delay(p.output, r.sample_rate)) {
            for (auto* frame : {&p.delay_frames, &p.frames, &p.start_frame, &p.first_arrival_frame,
                                &p.peak_frame, &p.end_60_db_frame})
                *frame += delay;
            for (auto& v : p.group_delay_ms)
                v += 1000. * static_cast<double>(delay) / r.sample_rate;
            for (auto& band : p.decay) {
                band.limit_frames += delay;
                if (band.floor_frames)
                    *band.floor_frames += delay;
            }
        }
    }
    return e;
}

// --- Axes --------------------------------------------------------------------

// A step of 1, 2 or 5 times a power of ten giving about `wanted` intervals.
double nice_step(double span, double wanted) {
    if (!(span > 0))
        return 1;
    const double raw = span / wanted;
    const double power = std::pow(10.0, std::floor(std::log10(raw)));
    for (const double m : {1.0, 2.0, 5.0, 10.0})
        if (raw <= m * power)
            return m * power;
    return 10 * power;
}
std::vector<PlotTick> linear_ticks(double from, double to, double step,
                                   const std::function<std::string(double)>& label) {
    std::vector<PlotTick> ticks;
    const auto first = static_cast<long long>(std::ceil(std::min(from, to) / step - 1e-9));
    const auto last = static_cast<long long>(std::floor(std::max(from, to) / step + 1e-9));
    for (auto k = first; k <= last; ++k) {
        const double value = k == 0 ? 0 : static_cast<double>(k) * step;
        ticks.push_back({value, label(value), false});
    }
    return ticks;
}
// A level axis from the curves' values in [lowest, highest] (dB): steps of 3,
// 6 or 10 dB chosen from the data and whole steps at both ends, so a small
// change of gain or smoothing keeps the axis; at most `most` dB shown.
PlotAxis level_axis(double lowest, double highest, double most, std::string title) {
    PlotAxis a;
    a.title = std::move(title);
    if (!std::isfinite(highest)) {
        highest = 0;
        lowest = -60;
    }
    if (!std::isfinite(lowest) || lowest < highest - most)
        lowest = highest - most;
    const double span = std::max(highest - lowest, 6.0);
    const double step = span <= 18 ? 3 : span <= 42 ? 6 : 10;
    a.to = std::ceil(highest / step - 1e-9) * step;
    a.from = std::floor(lowest / step + 1e-9) * step;
    if (a.to - a.from < 2 * step)
        a.from = a.to - 2 * step;
    a.ticks = linear_ticks(a.from, a.to, step, [](double v) { return number(v, 0); });
    for (auto& t : a.ticks) {
        t.heavy = t.value == 0;
        // Past 60 dB, every other line is labelled, counting from 0 dB.
        if (a.to - a.from > 60 && std::fmod(std::abs(t.value), 2 * step) != 0)
            t.label.clear();
    }
    return a;
}
PlotAxis frequency_axis(double top_hz) {
    PlotAxis a;
    a.from = lowest_shown_hz;
    a.to = top_hz;
    a.logarithmic = true;
    a.title = "Frequency";
    for (const double f :
         {20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0, 20000.0})
        if (f <= top_hz * 1.0001)
            a.ticks.push_back({f, f >= 1000 ? number(f / 1000, 0) + " kHz" : number(f, 0) + " Hz"});
    return a;
}
// Time from `from` to `to` seconds, in ms below a second's span, else in s.
PlotAxis time_axis(double from, double to) {
    PlotAxis a;
    a.from = from;
    a.to = to > from ? to : from + 0.001;
    const bool ms = a.to - a.from < 1;
    const double scale = ms ? 1000 : 1;
    const double step = nice_step((a.to - a.from) * scale, 6) / scale;
    const int places = std::max(0, -static_cast<int>(std::floor(std::log10(step * scale) + 1e-9)));
    a.ticks = linear_ticks(a.from, a.to, step, [&](double v) {
        return number(v * scale, places) + (ms ? " ms" : " s");
    });
    a.title = "Time";
    return a;
}

// --- Curves --------------------------------------------------------------------

// A smoothing as the summaries take it: the cells' power average over
// `half` cells each side (1/48 octave each), and its name in the words.
SummarySmoothing summary_smoothing(Smoothing s) {
    switch (s) {
    case Smoothing::none:
        return {0, "no smoothing"};
    case Smoothing::twenty_fourth:
        return {1, "1/24-octave smoothing"};
    case Smoothing::sixth:
        return {};
    case Smoothing::third:
        return {8, "1/3-octave smoothing"};
    }
    return {};
}
std::vector<double> smoothed(const std::vector<float>& db, Smoothing s) {
    return power_smoothed(db, summary_smoothing(s).half);
}

struct Shown {
    std::vector<double> centre;     // Cell centres.
    std::vector<std::size_t> cells; // Those between 20 Hz and the top.
    double top_hz = highest_shown_hz;
};
Shown shown_cells(const FilterResponse& r) {
    Shown s;
    s.centre = cell_centres(r.cell_edges_hz);
    s.top_hz = r.cell_edges_hz.empty() ? highest_shown_hz
                                       : std::min(highest_shown_hz, r.cell_edges_hz.back());
    for (std::size_t i = 0; i < s.centre.size(); ++i)
        if (s.centre[i] >= lowest_shown_hz && s.centre[i] <= s.top_hz)
            s.cells.push_back(i);
    return s;
}

// The largest boost and cut beyond 1 dB within the speaker's own pass band
// (from the first to the last cell within 6 dB of its highest), so a
// crossover leg's stop band is not called a cut.
struct Extremes {
    std::optional<std::size_t> boost, cut;
};
Extremes extremes(const std::vector<double>& level, const Shown& s) {
    Extremes e;
    double high = -std::numeric_limits<double>::infinity();
    for (const auto i : s.cells)
        high = std::max(high, level[i]);
    if (!std::isfinite(high))
        return e;
    std::size_t first = s.cells.size(), last = 0;
    for (std::size_t k = 0; k < s.cells.size(); ++k)
        if (level[s.cells[k]] >= high - 6) {
            first = std::min(first, k);
            last = k;
        }
    for (std::size_t k = first; k <= last && k < s.cells.size(); ++k) {
        const auto i = s.cells[k];
        if (level[i] > 1 && (!e.boost || level[i] > level[*e.boost]))
            e.boost = i;
        if (level[i] < -1 && std::isfinite(level[i]) && (!e.cut || level[i] < level[*e.cut]))
            e.cut = i;
    }
    return e;
}

const PairResponse* find_pair(const FilterResponse& r, std::size_t in, std::size_t out) {
    for (const auto& p : r.pairs)
        if (p.input == in && p.output == out)
            return &p;
    return nullptr;
}

// The summary's sentence after "In 1 to Out 2: ", headed by the speaker.
std::string headed(const std::string& summary, const PairResponse& p, const std::string& label) {
    const auto prefix = pair_name(p) + ": ";
    const auto rest = summary.starts_with(prefix) ? summary.substr(prefix.size()) : summary;
    return window_text(label + ": " + rest);
}

std::string view_summary(const ResponseSummary& s, ResponseView v) {
    switch (v) {
    case ResponseView::impulse:
        return s.impulse;
    case ResponseView::frequency:
        return s.frequency;
    case ResponseView::phase:
        return s.phase;
    case ResponseView::decay:
    case ResponseView::routing:
        return s.decay;
    }
    return s.frequency;
}

// --- Findings ------------------------------------------------------------------

// One rule for each view's Try and Might mean lines (decision 13: listening
// actions, hedged readings that name what the filter alone cannot show).
void interpret(Finding& f, ResponseView v, const PairResponse& p, const std::vector<double>& level,
               const Shown& s, double rate) {
    switch (v) {
    case ResponseView::frequency: {
        const auto e = extremes(level, s);
        const bool louder = e.boost && (!e.cut || level[*e.boost] >= -level[*e.cut]);
        if (const auto cell = louder ? e.boost : e.cut) {
            const auto at = hertz_text(s.centre[*cell]);
            f.try_line =
                "Switch Bypass on and off during music with plenty of sound near " + at + ".";
            f.might_mean = "Sound near " + at + " is " + (louder ? "louder" : "quieter") +
                           " than the input by up to " + level_text_plain(level[*cell]) +
                           ". How much you hear it depends on your speakers and room, which "
                           "the filter alone cannot show.";
        } else {
            f.try_line = "Switch Bypass on and off during music you know well.";
            f.might_mean = "Within its pass band the filter changes the level by 1 dB or less, "
                           "so any difference you hear is more likely in timing or space.";
        }
        break;
    }
    case ResponseView::impulse:
        f.try_line = "Listen to a short, sharp sound, such as a snare drum or a hand clap.";
        f.might_mean = "The first arrival is when the input is first heard at this speaker; "
                       "sound before the peak can blur the start of sharp sounds.";
        break;
    case ResponseView::phase:
        f.try_line = "Switch Bypass on and off during percussive music.";
        f.might_mean = "Group delay that differs between low and high frequencies changes the "
                       "timing of a sound's parts; whether you hear it depends on how much "
                       "and where.";
        break;
    case ResponseView::decay: {
        const double tail = static_cast<double>(p.decay[0].limit_frames) / rate;
        f.try_line = tail > long_decay_s
                         ? "Listen to a short sound followed by silence, such as the end of a "
                           "phrase."
                         : "Listen to a short, sharp sound, such as a hand clap.";
        f.might_mean = tail > long_decay_s
                           ? "A longer decay sounds more spacious; a band that decays more "
                             "slowly than the others colours the space."
                           : "The response ends quickly, so it adds little sense of space.";
        break;
    }
    case ResponseView::routing:
        break;
    }
}

// The same for two filters compared: a switch between them, and what the
// difference in this view might mean. `difference` is null where the two do
// not both play, and `reverb` when either rings on.
void interpret_difference(Finding& f, ResponseView v, const ComparedNames& names,
                          const LevelDifference* difference, const Shown& s, bool reverb) {
    const auto listen = "Switch between " + names.name + " and " + names.against + " during ";
    f.might_mean.clear();
    f.try_line = listen + "music you know well.";
    switch (v) {
    case ResponseView::frequency: {
        if (!difference || !difference->largest)
            break;
        const double apart = difference->db[*difference->largest];
        if (std::abs(apart) <= 1) {
            // Further apart only where both are quiet, which counts less.
            const bool elsewhere =
                std::ranges::any_of(difference->db, [](double db) { return std::abs(db) > 1; });
            f.might_mean = std::string(elsewhere ? "Where they are loudest the two" : "The two") +
                           " are within about 1 dB of each other, so any difference you "
                           "hear is more likely in timing or space.";
            break;
        }
        const auto at = hertz_text(s.centre[*difference->largest]);
        f.try_line = listen + "music with plenty of sound near " + at + ".";
        f.might_mean = "Sound near " + at + " is " + (apart > 0 ? "louder" : "quieter") + " with " +
                       names.name + " than with " + names.against + " by up to " +
                       level_text_plain(apart) +
                       ". How much you hear it depends on your speakers and room, which the "
                       "filters alone cannot show.";
        break;
    }
    case ResponseView::impulse:
        f.try_line = listen + "a short, sharp sound, such as a snare drum or a hand clap.";
        f.might_mean = "A delay at one speaker alone moves sounds towards the others; the same "
                       "delay at every speaker only makes everything later.";
        break;
    case ResponseView::phase:
        f.try_line = listen + "percussive music.";
        f.might_mean = "Group delay that differs between low and high frequencies changes the "
                       "timing of a sound's parts; whether you hear it depends on how much and "
                       "where.";
        break;
    case ResponseView::decay:
        f.try_line = listen + (reverb ? "a short sound followed by silence, such as the end of a "
                                        "phrase."
                                      : "a short, sharp sound, such as a hand clap.");
        f.might_mean = reverb ? "The one with the longer decay sounds more spacious."
                              : "Both end quickly, so neither adds much sense of space.";
        break;
    case ResponseView::routing:
        break;
    }
}

// The Routing view: `designed`'s routes and, of two filters compared, which
// of them differ from `other`'s, each said in full under the table.
void routing_content(ResponseContent& c, const FilterResponse& designed,
                     const FilterResponse* other, const ResponseSource& source,
                     const std::function<std::string(std::size_t)>& name_of) {
    std::vector<std::size_t> ins, outs;
    for (const auto* r : {&designed, other})
        for (std::size_t n = 0; r && n < r->pairs.size(); ++n) {
            ins.push_back(r->pairs[n].input);
            outs.push_back(r->pairs[n].output);
        }
    for (auto* list : {&ins, &outs}) {
        std::ranges::sort(*list);
        const auto same = std::ranges::unique(*list);
        list->erase(same.begin(), same.end());
    }
    for (const auto i : ins)
        c.routing.rows.push_back("In " + std::to_string(i + 1));
    for (const auto o : outs)
        c.routing.columns.push_back(name_of(o));
    c.routing.cells.assign(ins.size(), std::vector<std::string>(outs.size()));
    // A pair's routes, as its line under the table gives them.
    const auto routes = [](const FilterResponse& r, const std::vector<std::string>& lines,
                           const PairResponse& p) {
        const auto& line = lines.at(static_cast<std::size_t>(&p - r.pairs.data()) + 1);
        const auto prefix = pair_name(p) + ": ";
        return window_text(line.starts_with(prefix) ? line.substr(prefix.size()) : line);
    };
    const auto lines = routing_summary(designed);
    const auto other_lines = other ? routing_summary(*other) : std::vector<std::string>{};
    // Pairs come in the order of their input, then output, so an analysis that
    // left some out says nothing of a pair after its last one.
    const auto analysed = [](const FilterResponse& r, std::size_t in, std::size_t out) {
        return !r.pairs_left_out || r.pairs.empty() ||
               std::pair(in, out) <= std::pair(r.pairs.back().input, r.pairs.back().output);
    };
    std::string apart;
    for (std::size_t row = 0; row < ins.size(); ++row)
        for (std::size_t col = 0; col < outs.size(); ++col) {
            const auto capital = [](std::string text) {
                text[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(text[0])));
                return text;
            };
            const auto* ours = find_pair(designed, ins[row], outs[col]);
            const auto* theirs = other ? find_pair(*other, ins[row], outs[col]) : nullptr;
            auto cell = ours ? routes(designed, lines, *ours) : std::string();
            if (other && (ours || theirs) && analysed(designed, ins[row], outs[col]) &&
                analysed(*other, ins[row], outs[col]) &&
                (!ours || !theirs || routed_differently(*ours, *theirs))) {
                const auto here = cell.empty() ? "not routed" : cell;
                const auto there = theirs ? routes(*other, other_lines, *theirs) : "not routed";
                apart += "\n" + pair_name(ours ? *ours : *theirs) + ": " +
                         (here == there ? "another impulse response, " + here
                                        : source.playing.name + " " + here + "; " +
                                              source.other.name + " " + there);
                cell = "\u2260 " + capital(here);
            } else if (!cell.empty()) {
                cell = capital(cell);
            }
            c.routing.cells[row][col] = std::move(cell);
        }
    for (const auto& l : lines)
        c.summary += (c.summary.empty() ? "" : "\n") + window_text(l);
    if (!other)
        return;
    const auto names = source.playing.name + " and " + source.other.name;
    const auto marks = (apart.empty() ? names + " have the same routes and impulse responses"
                                      : "\u2260 marks the routes where " + names + " differ") +
                       (designed.pairs_left_out || other->pairs_left_out
                            ? " in the pairs analysed; the others are not compared."
                            : ".");
    for (auto* words : {&c.heard, &c.heard_room})
        *words += (words->empty() ? "" : " ") + marks;
    if (!apart.empty())
        c.summary =
            "Where " + names + " differ:" + apart + "\n" + source.playing.name + ", " + c.summary;
}
} // namespace

// --- Names and preferences ------------------------------------------------------

const char* response_view_name(ResponseView v) {
    switch (v) {
    case ResponseView::impulse:
        return "Impulse";
    case ResponseView::frequency:
        return "Frequency";
    case ResponseView::phase:
        return "Phase";
    case ResponseView::decay:
        return "Decay";
    case ResponseView::routing:
        return "Routing";
    }
    return "Frequency";
}
const char* response_view_help(ResponseView v) {
    switch (v) {
    case ResponseView::impulse:
        return "The response to a single click: when each speaker first sounds, its polarity, "
               "and what follows.";
    case ResponseView::frequency:
        return "How much the filter boosts or cuts each frequency, in dB relative to the input.";
    case ResponseView::phase:
        return "Phase and group delay: the filter's timing at each frequency.";
    case ResponseView::decay:
        return "How the response dies away: the energy left after each moment, in dB.";
    case ResponseView::routing:
        return "Which inputs feed which outputs, with each route's gain and delay.";
    }
    return "";
}
const char* smoothing_name(Smoothing s) {
    switch (s) {
    case Smoothing::none:
        return "None";
    case Smoothing::twenty_fourth:
        return "1/24 octave";
    case Smoothing::sixth:
        return "1/6 octave";
    case Smoothing::third:
        return "1/3 octave";
    }
    return "1/6 octave";
}

std::string smoothing_title(Smoothing s) {
    return std::string(words::smoothing) + " " + smoothing_name(s);
}

std::string plot_shows_title(bool only) {
    return std::string(words::plot_shows) + " " + (only ? filter_only : effective_response);
}

std::vector<double> dash_pattern(LineDash d) {
    switch (d) {
    case LineDash::solid:
        return {};
    case LineDash::dashed:
        return {6, 3};
    case LineDash::dotted:
        return {1.5, 2.5};
    case LineDash::dash_dot:
        return {6, 2.5, 1.5, 2.5};
    case LineDash::long_dash:
        return {12, 4};
    case LineDash::dash_dot_dot:
        return {6, 2.5, 1.5, 2.5, 1.5, 2.5};
    case LineDash::short_dash:
        return {3, 3};
    case LineDash::sparse:
        return {1.5, 5};
    }
    return {};
}

std::filesystem::path response_preferences_path() {
    const auto recent = recent_files_path();
    return recent.empty() ? recent : recent.parent_path() / "response-view.txt";
}

ResponsePreferences read_response_preferences(const std::filesystem::path& file) {
    ResponsePreferences p;
    std::ifstream in(file);
    std::string line;
    const auto flag = [](const std::string& v) { return v == "1"; };
    while (std::getline(in, line)) {
        const auto eq = line.find('=');
        if (eq == std::string::npos)
            continue;
        const auto key = line.substr(0, eq), value = line.substr(eq + 1);
        if (key == "view") {
            for (const auto v : response_views)
                if (value == response_view_name(v))
                    p.view = v;
        } else if (key == "smoothing") {
            for (const auto s : smoothings)
                if (value == smoothing_name(s))
                    p.smoothing = s;
        } else if (key == "impulse") {
            if (value == words::start || value == words::whole)
                p.impulse = value == words::whole ? ImpulseScale::whole : ImpulseScale::start;
        } else if (key == "filter only") {
            p.filter_only = flag(value);
        } else if (key == "cursor") {
            p.cursor = flag(value);
        } else if (key == "difference") {
            p.difference = flag(value);
        } else if (key == "paths") {
            p.paths = flag(value);
        } else if (key == "bands") {
            p.bands = flag(value);
        } else if (key == "decay times") {
            p.decay_times = flag(value);
        } else if (key == "speakers beside") {
            p.beside = flag(value);
        } else if (key == "width" || key == "height") {
            int number = 0;
            const auto [end, error] =
                std::from_chars(value.data(), value.data() + value.size(), number);
            if (error == std::errc() && end == value.data() + value.size() && number >= 0 &&
                number <= 100000)
                (key == "width" ? p.window_width : p.window_height) = number;
        }
    }
    return p;
}

namespace {
// Once: every choice in Response saves them again.
void unsaved_preferences(const std::exception& error) noexcept {
    static std::atomic<bool> logged{false};
    if (logged.exchange(true))
        return;
    try {
        host_log("Editor", std::string("Response settings not saved. ") + error.what());
    } catch (...) { // Out of memory for the line too.
    }
}
} // namespace

bool write_response_preferences(const std::filesystem::path& file,
                                const ResponsePreferences& p) noexcept {
    try {
        if (file.empty())
            return false;
        const auto line = [](std::string_view key, std::string_view value) {
            return std::string(key) + '=' + std::string(value) + '\n';
        };
        const auto flag = [](bool b) { return b ? "1" : "0"; };
        std::string text;
        if (p.view)
            text += line("view", response_view_name(*p.view));
        text += line("smoothing", smoothing_name(p.smoothing)) +
                line("impulse", p.impulse == ImpulseScale::whole ? words::whole : words::start) +
                line("filter only", flag(p.filter_only)) + line("cursor", flag(p.cursor)) +
                line("difference", flag(p.difference)) + line("paths", flag(p.paths)) +
                line("bands", flag(p.bands)) + line("decay times", flag(p.decay_times)) +
                line("speakers beside", flag(p.beside));
        if (p.window_width > 0)
            text += line("width", std::to_string(p.window_width));
        if (p.window_height > 0)
            text += line("height", std::to_string(p.window_height));
        detail::replace_text_file(file, text, "Response settings");
        return true;
    } catch (const std::exception& error) {
        unsaved_preferences(error);
    } catch (...) {
    }
    return false;
}

ResponsePreferences with_remembered_size(const std::filesystem::path& file, ResponsePreferences p) {
    const auto now = read_response_preferences(file);
    p.window_width = now.window_width;
    p.window_height = now.window_height;
    return p;
}

ResponseView default_view(const FilterResponse& r) {
    return std::ranges::any_of(r.pairs, [](const PairResponse& p) { return p.phase_from_start; })
               ? ResponseView::decay
               : ResponseView::frequency;
}

double PlotAxis::fraction(double value) const {
    if (logarithmic)
        return std::log(value / from) / std::log(to / from);
    return (value - from) / (to - from);
}
double PlotAxis::value_at(double f) const {
    if (logarithmic)
        return from * std::pow(to / from, f);
    return from + f * (to - from);
}

// --- The workspace's content -----------------------------------------------------

ResponseSource response_source(const ResponseAnalysis::Answer& answer, const HostReport* report,
                               double gain_db, double gain_mode, double mix_percent) {
    ResponseSource s;
    s.state = answer.state;
    s.response = answer.response.get();
    s.failure = answer.failure;
    if (!report)
        return s;
    s.filter_name = report->filter_name;
    s.outputs = report->outputs;
    s.speakers = report->speaker_settings;
    switch (gain_display(gain_mode, report->reported_gain_mode)) {
    case GainDisplay::manual:
        s.gain_db = std::isfinite(gain_db) ? gain_db : 0;
        s.gain_known = std::isfinite(gain_db);
        break;
    case GainDisplay::automatic:
        s.gain_known = report->gain_played_db.has_value();
        s.gain_db = report->gain_played_db.value_or(0);
        break;
    case GainDisplay::pending:
        s.gain_known = false;
        break;
    }
    // EDGE-4: a filter alone may keep an offset from the comparison it was in.
    const auto& compared = report->comparison;
    s.hidden = compared.blind;
    if (s.hidden)
        return s;
    const bool in_manual =
        gain_display(gain_mode, report->reported_gain_mode) == GainDisplay::manual;
    if (!compared.active)
        s.matched_db = compared.own_offset_db.value_or(0) +
                       (in_manual ? report->reverb.adds_db.value_or(0) : 0);
    s.compared = compared.active;
    s.other_response = answer.other.response.get();
    s.other_failure = answer.other.failure;
    for (std::size_t i = 0; compared.active && i < 2; ++i) {
        const auto& side = compared.sides[i];
        auto& to = side.plays ? s.playing : s.other;
        to.name = compared.versions ? (i ? "Now" : "Before")
                                    : slot_letter(static_cast<std::uint32_t>(side.slot));
        to.title = compared.versions ? side.title : to.name + ", " + side.title;
        // Manual's setting as the window's control holds it, as above.
        const bool manual = !side.none && in_manual;
        const auto total = manual && std::isfinite(gain_db)
                               ? std::optional(gain_db + side.reduction_db.value_or(0) +
                                               side.loudness_match_db.value_or(0))
                               : side.total_db;
        to.level_known = total.has_value();
        to.level_db = total.value_or(0);
        to.delay_ms = side.delay_ms.value_or(0);
        const auto& against = compared.sides[1 - i];
        const bool about = compared.versions                     ? i == 1
                           : side.none || against.none           ? against.none
                           : side.reference || against.reference ? against.reference
                                                                 : i == 0;
        if (side.plays)
            s.about_playing = about;
        if (side.plays) {
            s.matched_db =
                side.reduction_db.value_or(0) + (manual ? side.loudness_match_db.value_or(0) : 0);
            s.matched_ms = side.delay_ms.value_or(0);
            if (side.none) { // Gain, its mode and Mix leave it alone.
                s.gain_known = true;
                s.gain_db = 0;
            }
        }
    }
    s.width = report->reverb.width.value_or(1);
    s.mix = std::isfinite(mix_percent) ? std::clamp(mix_percent / 100, 0.0, 1.0) : 1;
    s.mix_applies = report->mix_note.empty();
    s.bypass = report->status.status == HostStatus::bypassed;
    return s;
}

DecayFinding decay_finding(const PairResponse& p, int sample_rate) {
    const auto& curve = p.decay[0];
    const std::size_t t20 = 1, t30 = 2;
    // A decay in words: "1.9 s", "0.38 s", "45.0 ms".
    const auto words = [](double s) {
        return s < 0.0995 ? seconds(s) : number(s, s < 0.995 ? 2 : 1) + " s";
    };
    const auto given = curve.times[t30].seconds ? t30 : t20;
    if (const auto& time = curve.times[given].seconds) {
        // The curve's points as the Decay view plots them. It always falls
        // away at its own end, so it counts only where the filter itself
        // falls by 60 dB before that end or its noise floor (range_db).
        const auto& db = p.decay_db[0];
        const auto below = std::ranges::find_if(db, [](float v) { return !(v > -60); });
        if (curve.range_db.value_or(0) >= 60 && below != db.begin() && below != db.end()) {
            const auto n = static_cast<std::size_t>(below - db.begin());
            const auto frame_of = [&](std::size_t k) {
                return static_cast<double>(decay_curve_frame(k, curve.limit_frames, db.size()));
            };
            const double before = *(below - 1);
            // To -inf from one point to the next, it crosses at the last.
            const double part = std::isfinite(*below) ? (before + 60) / (before - *below) : 0;
            const double frame = frame_of(n - 1) + part * (frame_of(n) - frame_of(n - 1));
            const double fall = frame - static_cast<double>(p.first_arrival_frame);
            if (fall > 0)
                return {"Fades by 60 dB in " + words(fall / sample_rate) + ".", ""};
        }
        const auto& fit = decay_intervals[given];
        return {"Estimated decay time " + words(*time) + ".",
                std::string("The estimate is ") + fit.name +
                    ": a straight line fitted to the fade from " + number(fit.upper_db, 0) +
                    " to " + number(fit.lower_db, 0) + " dB and extended to a fall of 60 dB."};
    }
    const std::string none = "No reliable decay time: ";
    switch (curve.times[t20].issue) {
    case DecayIssue::coverage:
        return {none + "the level falls in steps, as separate echoes do.", ""};
    case DecayIssue::linearity:
        return {none + "the fade is not steady.", ""};
    case DecayIssue::end:
        return {none + "noise or a cut-off near the end may shape the fade.", ""};
    case DecayIssue::none:
    case DecayIssue::silent:
    case DecayIssue::range:
    case DecayIssue::incomplete:
    case DecayIssue::band:
        break;
    }
    // Too short a fade. The end of the filter stopped it, unless noise did.
    if (curve.noise_floor == NoiseFloor::found)
        return {none + "the fade meets the filter's noise before it has faded far enough.", ""};
    return {none + "the filter ends before it has faded far enough.", ""};
}

std::size_t input_reaching(const ResponseSource& source, std::size_t input, std::size_t output) {
    if (!source.response)
        return input;
    const auto& pairs = source.response->pairs;
    if (std::ranges::any_of(
            pairs, [&](const PairResponse& p) { return p.input == input && p.output == output; }))
        return input;
    const auto first = std::ranges::find(pairs, output, &PairResponse::output);
    return first == pairs.end() ? input : first->input;
}

std::size_t output_reached(const ResponseSource& source, std::size_t input, std::size_t output) {
    if (input_reaching(source, input, output) == input) // It reaches it, or none does.
        return output;
    const auto& pairs = source.response->pairs;
    const auto first = std::ranges::find(pairs, input, &PairResponse::input);
    return first == pairs.end() ? output : first->output;
}

ResponseContent response_content(const ResponseSource& source, const ResponseChoices& choices) {
    ResponseContent c;
    c.view = choices.view;
    c.finding.more_title =
        source.compared ? words::more_about_difference : words::more_about_filter;
    if (source.hidden) {
        c.message = "The response is hidden during the blind comparison. Reveal brings it back.";
        return c;
    }
    const auto& prefs = choices.preferences;
    using State = ResponseAnalysis::State;
    switch (source.state) {
    case State::none:
        c.message = "The filter's response appears here once one is loaded.";
        c.nothing = true;
        return c;
    case State::analysing:
        c.message = "Analysing " +
                    (source.filter_name.empty() ? "the filter" : source.filter_name) + "\u2026";
        return c;
    case State::failed:
        c.message = source.failure.empty() ? "Out of memory" : source.failure;
        return c;
    case State::ready:
        break;
    }
    if (!source.response || source.response->pairs.empty()) {
        c.message = "No input reaches any output: this filter's routes connect nothing, so "
                    "it plays silence.";
        return c;
    }
    // The mode shown and what the caption says of it.
    const bool effective =
        !prefs.filter_only && source.gain_known && (!source.compared || source.other.level_known);
    const Playing playing{source.speakers, source.gain_db + source.matched_db, source.matched_ms};
    const FilterResponse shown =
        effective ? as_played(*source.response, playing) : *source.response;
    // EDGE-4: the filter compared with it, as it would play. At another rate
    // (one of them cannot play here) the two have no frequencies in common.
    c.compared = source.compared;
    const Playing other_playing{source.speakers, source.other.level_db, source.other.delay_ms};
    const FilterResponse* const other_designed =
        c.compared && source.other_response &&
                source.other_response->sample_rate == shown.sample_rate &&
                source.other_response->cell_edges_hz.size() == shown.cell_edges_hz.size()
            ? source.other_response
            : nullptr;
    const FilterResponse other = !other_designed ? FilterResponse{}
                                 : effective     ? as_played(*other_designed, other_playing)
                                                 : *other_designed;
    std::string undrawn = c.compared ? source.other_failure : std::string();
    if (undrawn.empty() && c.compared && source.other_response && !other_designed)
        undrawn = "it was made for " + std::to_string(source.other_response->sample_rate) + " Hz.";
    const ComparedNames about{source.about_playing ? source.playing.name : source.other.name,
                              source.about_playing ? source.other.name : source.playing.name};
    // Why a speaker that would play is not heard; empty when it is.
    const auto silenced = [&](std::size_t o) -> std::string {
        const auto& own = source.speakers;
        if (!effective)
            return {};
        if (own.settings && o < own.settings->size() && (*own.settings)[o].muted)
            return "muted";
        return own.soloed.empty() || std::ranges::binary_search(own.soloed, o) ? "" : "not soloed";
    };
    const auto name_of = [&](std::size_t o) {
        return speaker_name(source.outputs, source.speakers, o);
    };
    if (prefs.filter_only)
        c.caption = "The filter as designed, with its routing gains and delays and nothing "
                    "after it.";
    else if (!effective)
        c.caption = "The filter as designed: waiting for the gain this Gain mode plays at.";
    else
        c.caption =
            std::string("As each speaker receives it, ") +
            (detail::outputs_words(source.speakers, 0).empty() ? "" : "with its alignment, ") +
            "at the gain it plays at (" + level(source.gain_db + source.matched_db) +
            // EDGE-4: Gain and the Gain mode do not say this part of it.
            (source.matched_db != 0 ? ", with what matches the levels" : "") + ")" +
            (source.matched_ms != 0 ? " and the delay that matches the timing" : "") + ".";
    if (c.compared && c.view != ResponseView::routing)
        c.caption += " Solid: " + source.playing.title + ", which plays." +
                     (undrawn.empty() ? " Dashed: " + source.other.title + "." : "");
    // What is heard, where it is not what the plot shows. A Gain mode's
    // figure is pending for a moment only and the Gain row says so, so it
    // brings no words into the first view.
    std::string differs;
    if (source.bypass)
        differs = "Bypass is on: this is what plays when Bypass is off.";
    else if (source.mix_applies && source.mix < 1) {
        const auto percent = number(source.mix * 100, 0) + "%";
        differs = source.mix <= 0
                      ? "At Mix 0%, you hear only the dry signal."
                      : "At Mix " + percent + ", you hear this at " +
                            level(20 * std::log10(source.mix)) + " plus the dry signal at " +
                            level(20 * std::log10(1 - source.mix)) + ".";
    }
    // EDGE-26: what Width does depends on both inputs, and the plot has one.
    const auto width_left_out = [](double width) {
        return "The plot leaves out Width, now " + number(width * 100, 0) + "%.";
    };
    const bool wider = source.width != 1 && !source.bypass;
    if (wider)
        differs += (differs.empty() ? "" : " ") + width_left_out(source.width);
    // Routing is the routes as designed whichever Plot shows.
    if (prefs.filter_only && c.view != ResponseView::routing)
        c.heard = c.caption;
    if (!differs.empty()) {
        c.caption += " " + differs;
        // With figures wider than any it shows, so that moving Mix moves
        // nothing.
        c.heard_room = c.heard + (c.heard.empty() ? "" : " ") +
                       "At Mix 100%, you hear this at \u221240.0 dB plus the dry signal at "
                       "\u221240.0 dB." +
                       (wider ? " " + width_left_out(2) : "");
        c.heard += (c.heard.empty() ? "" : " ") + differs;
    } else {
        c.heard_room = c.heard;
    }
    if (shown.pairs_left_out)
        c.left_out = std::to_string(shown.pairs_left_out) +
                     " more input and output pairs are not analysed: the window shows the "
                     "first " +
                     std::to_string(shown.pairs.size()) + ".";
    if (!undrawn.empty())
        c.left_out +=
            (c.left_out.empty() ? "" : " ") + source.other.name + " is not drawn: " + undrawn;
    // What is missing from the plot is said beside it.
    if (!c.left_out.empty())
        for (auto* words : {&c.heard, &c.heard_room})
            *words += (words->empty() ? "" : "\n") + c.left_out;

    // The inputs that reach an output, and the chosen one.
    std::vector<std::size_t> inputs;
    for (const auto& p : shown.pairs)
        if (std::ranges::find(inputs, p.input) == inputs.end())
            inputs.push_back(p.input);
    for (const auto i : inputs)
        c.inputs.push_back("In " + std::to_string(i + 1));
    c.input_numbers = inputs;
    c.input =
        std::ranges::find(inputs, choices.input) != inputs.end() ? choices.input : inputs.front();
    std::vector<const PairResponse*> pairs;
    for (const auto& p : shown.pairs)
        if (p.input == c.input)
            pairs.push_back(&p);
    // The selected speaker: the one chosen if this input reaches it, else
    // the first it reaches.
    const auto reaches = [&](std::size_t o) {
        return std::ranges::any_of(pairs, [&](const PairResponse* p) { return p->output == o; });
    };
    c.output = reaches(choices.output) ? choices.output : pairs.front()->output;
    const PairResponse& selected = *find_pair(shown, c.input, c.output);
    const auto other_pair = [&](std::size_t output) {
        return other_designed ? find_pair(other, c.input, output) : nullptr;
    };

    // The legend, each output with its colour and pattern; at most eight
    // drawn, the selected one always among them.
    std::vector<const PairResponse*> drawn;
    for (std::size_t k = 0; k < pairs.size(); ++k) {
        const auto& p = *pairs[k];
        LegendEntry e;
        e.output = p.output;
        e.label = name_of(p.output);
        e.colour = static_cast<CurveColour>(k % curve_colours);
        // Between two filters the pattern says which: the one that plays is
        // solid, and each curve's name says its speaker.
        e.dash = c.compared ? LineDash::solid : static_cast<LineDash>(k % curve_colours);
        e.selected = p.output == c.output;
        if (p.silent)
            e.note = "silent";
        else {
            drawn.push_back(&p);
            e.note = silenced(p.output);
        }
        c.legend.push_back(std::move(e));
    }
    // More than eight: the first seven and the selected one.
    if (drawn.size() > most_curves) {
        std::vector<const PairResponse*> kept(drawn.begin(), drawn.begin() + most_curves - 1);
        if (!selected.silent && std::ranges::find(kept, &selected) == kept.end())
            kept.push_back(&selected);
        else
            kept.push_back(drawn[most_curves - 1]);
        for (auto& e : c.legend)
            if (e.note != "silent" &&
                !std::ranges::any_of(kept, [&](auto* d) { return d->output == e.output; }))
                e.note = "not drawn: select it to draw it";
        drawn = std::move(kept);
    }
    const auto entry = [&](std::size_t output) -> const LegendEntry& {
        return *std::ranges::find(c.legend, output, &LegendEntry::output);
    };
    // "Left treble", or "Left treble (muted)" while it is not heard.
    const auto label = [&](std::size_t output) {
        const auto why = silenced(output);
        return entry(output).label + (why.empty() ? "" : " (" + why + ")");
    };
    std::string names;
    for (std::size_t k = 0; k < drawn.size(); ++k)
        names += (k == 0 ? "" : k + 1 == drawn.size() ? " and " : ", ") + label(drawn[k]->output);
    c.accessible_name = std::string(response_view_name(c.view)) + " response, In " +
                        std::to_string(c.input + 1) + " to " + names;
    if (c.compared)
        c.accessible_name += ", " + about.name + " compared with " + about.against;
    c.paths_available =
        std::ranges::any_of(shown.pairs, [](auto& p) { return p.paths.size() > 1; });
    c.bands_available = true;

    // PLUG-122: the words read at the smoothing the plot shows, so that a
    // level in the finding is the one on the curve and its marks.
    const auto summaries = response_summaries(shown, summary_smoothing(prefs.smoothing));
    const auto summary_of = [&](const PairResponse& p) -> const ResponseSummary& {
        const auto index = static_cast<std::size_t>(&p - shown.pairs.data());
        return summaries.at(index);
    };
    // "Left", or of two filters compared "Left, Now".
    const auto curve_name = [&](std::size_t output, bool of_other = false) {
        return !c.compared
                   ? label(output)
                   : label(output) + ", " + (of_other ? source.other.name : source.playing.name);
    };
    const auto curve = [&](const PairResponse& p) {
        PlotCurve k;
        const auto& e = entry(p.output);
        k.label = curve_name(p.output);
        k.colour = e.colour;
        k.dash = e.dash;
        k.output = p.output;
        k.width = e.selected ? 2.5 : 1.5;
        k.faint = (!e.selected && drawn.size() > 1) || !silenced(p.output).empty();
        return k;
    };
    // The selected speaker last, so it is drawn on top.
    std::ranges::stable_partition(drawn, [&](auto* p) { return p->output != c.output; });
    // The curves in the order they are drawn, each speaker's from the other
    // filter under its own: those of the other speakers, then the selected.
    struct Drawn {
        const PairResponse* pair;
        PlotCurve style;
        std::size_t added = 0; // Frames of delay the instance adds.
    };
    std::vector<Drawn> order;
    const auto added = [&](const Playing& by, std::size_t output) {
        return effective ? by.delay(output, shown.sample_rate) : 0;
    };
    const auto put_other = [&](const PairResponse& p) {
        const auto* compared = other_pair(p.output);
        if (!compared || compared->silent)
            return;
        auto k = curve(p);
        k.label = curve_name(p.output, true);
        k.dash = LineDash::dashed;
        k.width = 1.5;
        k.named = p.output == c.output;
        order.push_back({compared, std::move(k), added(other_playing, p.output)});
    };
    const auto put = [&](const PairResponse& p) {
        order.push_back({&p, curve(p), added(playing, p.output)});
    };
    for (const auto* p : drawn)
        if (p != &selected)
            put_other(*p);
    for (const auto* p : drawn)
        if (p != &selected)
            put(*p);
    put_other(selected);
    if (!selected.silent)
        put(selected);
    const Shown cells = shown_cells(shown);
    const double rate = shown.sample_rate;

    std::map<std::size_t, std::vector<double>> levels; // Smoothed, by output.
    std::map<std::size_t, std::vector<double>> other_levels;
    std::map<std::size_t, LevelDifference> differences; // Where both filters play.
    for (const auto* p : pairs) {
        levels[p->output] = smoothed(p->magnitude_db, prefs.smoothing);
        const auto* compared = other_pair(p->output);
        if (!compared)
            continue;
        const auto& theirs = other_levels[p->output] =
            smoothed(compared->magnitude_db, prefs.smoothing);
        const auto& ours = levels[p->output];
        if (!p->silent && !compared->silent)
            differences[p->output] = source.about_playing
                                         ? level_difference(ours, theirs, cells.cells)
                                         : level_difference(theirs, ours, cells.cells);
    }
    const auto selected_difference = differences.find(c.output);
    const auto* const difference =
        selected_difference == differences.end() ? nullptr : &selected_difference->second;

    switch (c.view) {
    case ResponseView::frequency: {
        PlotPanel panel;
        panel.x = frequency_axis(cells.top_hz);
        c.note = smoothing_title(prefs.smoothing) + "."; // PLUG-111.
        double high = -std::numeric_limits<double>::infinity(), low = -high;
        for (auto& [p, k, delay] : order) {
            const auto& v =
                p == other_pair(p->output) ? other_levels[p->output] : levels[p->output];
            for (const auto i : cells.cells) {
                k.x.push_back(cells.centre[i]);
                k.y.push_back(std::isfinite(v[i]) ? v[i] : nan);
                if (std::isfinite(v[i])) {
                    high = std::max(high, v[i]);
                    low = std::min(low, v[i]);
                }
            }
            panel.curves.push_back(std::move(k));
        }
        // Each path's curve, thinly under its pair's.
        if (prefs.paths)
            for (const auto* p : drawn)
                if (p->paths.size() > 1)
                    for (std::size_t n = 0; n < p->paths.size(); ++n) {
                        const auto& path = p->paths[n];
                        PlotCurve k = curve(*p);
                        k.width = 0.75;
                        k.faint = true;
                        k.named = false;
                        k.output.reset();
                        k.label = "Path " + std::to_string(path.index + 1);
                        const auto v = smoothed(path.magnitude_db, prefs.smoothing);
                        for (const auto i : cells.cells) {
                            k.x.push_back(cells.centre[i]);
                            k.y.push_back(std::isfinite(v[i]) ? v[i] : nan);
                        }
                        panel.curves.insert(panel.curves.begin(), std::move(k));
                    }
        panel.y = level_axis(low, high, 60, "Level (dB, relative to the input)");
        // Landmarks: where two outputs of this input cross (a crossover),
        // within 20 dB of the higher's top, and the selected speaker's
        // largest boost and cut.
        if (cells.cells.size() >= 2)
            for (std::size_t a = 0; a < drawn.size(); ++a)
                for (std::size_t b = a + 1; b < drawn.size(); ++b) {
                    if (!silenced(drawn[a]->output).empty() || !silenced(drawn[b]->output).empty())
                        continue; // Only one of the two is heard.
                    const auto& va = levels[drawn[a]->output];
                    const auto& vb = levels[drawn[b]->output];
                    if (va.empty() || vb.empty())
                        continue;
                    const double top_a = *std::ranges::max_element(va),
                                 top_b = *std::ranges::max_element(vb);
                    for (std::size_t k = 1; k < cells.cells.size(); ++k) {
                        const auto i = cells.cells[k - 1], j = cells.cells[k];
                        if (!std::isfinite(va[i] + vb[i] + va[j] + vb[j]))
                            continue;
                        if ((va[i] - vb[i]) * (va[j] - vb[j]) < 0 && va[j] > top_a - 20 &&
                            vb[j] > top_b - 20) {
                            panel.marks.push_back({cells.centre[j], std::nullopt,
                                                   "Crossover " + hertz_text(cells.centre[j])});
                            break;
                        }
                    }
                }
        const auto& sel = levels[c.output];
        // Between two filters, where they differ most, first of all.
        if (difference && difference->largest &&
            std::abs(difference->db[*difference->largest]) >= least_marked_db) {
            const auto i = *difference->largest;
            const double apart = difference->db[i];
            panel.marks.insert(
                panel.marks.begin(),
                {cells.centre[i], std::isfinite(sel[i]) ? sel[i] : other_levels[c.output][i],
                 about.name + " is " + level_text_plain(apart) +
                     (apart > 0 ? " louder at " : " quieter at ") + hertz_text(cells.centre[i])});
        }
        const auto e = difference ? Extremes{} : extremes(sel, cells);
        if (e.boost)
            panel.marks.push_back({cells.centre[*e.boost], sel[*e.boost],
                                   "Largest boost " + level(sel[*e.boost]) + " at " +
                                       hertz_text(cells.centre[*e.boost])});
        if (e.cut)
            panel.marks.push_back(
                {cells.centre[*e.cut], sel[*e.cut],
                 "Largest cut " + level(sel[*e.cut]) + " at " + hertz_text(cells.centre[*e.cut])});
        if (panel.marks.size() > 4)
            panel.marks.resize(4);
        // EDGE-2: a wider plot adds the other speakers' and what each speaker's
        // settings do. A speaker heard as another is adds nothing.
        std::vector<std::pair<double, PlotMark>> others; // With its size.
        const auto add = [&](std::size_t output, std::size_t i, double size, double y,
                             const std::string& words) {
            const auto same = [&](const PlotMark& m) {
                return m.y && m.x == cells.centre[i] && std::abs(*m.y - y) < 0.05;
            };
            if (std::isfinite(y) && std::ranges::none_of(panel.marks, same) &&
                std::ranges::none_of(others, [&](auto& o) { return same(o.second); }))
                others.push_back(
                    {std::abs(size),
                     {cells.centre[i], y,
                      entry(output).label + ": " + words + " at " + hertz_text(cells.centre[i])}});
        };
        for (const auto* p : pairs) {
            if (p->output == c.output || !silenced(p->output).empty())
                continue;
            const auto& v = levels[p->output];
            if (const auto d = differences.find(p->output); d != differences.end()) {
                const auto i = d->second.largest;
                if (i && std::abs(d->second.db[*i]) >= least_marked_db)
                    add(p->output, *i, d->second.db[*i],
                        std::isfinite(v[*i]) ? v[*i] : other_levels[p->output][*i],
                        about.name + " is " + level_text_plain(d->second.db[*i]) +
                            (d->second.db[*i] > 0 ? " louder" : " quieter"));
                continue;
            }
            if (c.compared || p->silent)
                continue;
            if (cells.cells.empty())
                continue;
            // A flat curve has no place of its own to mark.
            const auto span = std::ranges::minmax(
                cells.cells | std::views::transform([&](std::size_t i) { return v[i]; }));
            if (span.max - span.min < 1)
                continue;
            const auto theirs = extremes(v, cells);
            if (theirs.boost)
                add(p->output, *theirs.boost, v[*theirs.boost], v[*theirs.boost],
                    "largest boost " + level(v[*theirs.boost]));
            if (theirs.cut)
                add(p->output, *theirs.cut, v[*theirs.cut], v[*theirs.cut],
                    "largest cut " + level(v[*theirs.cut]));
        }
        std::ranges::stable_sort(others, std::ranges::greater{},
                                 [](const auto& o) { return o.first; });
        for (std::size_t k = 0; k < std::min(others.size(), most_wide_marks); ++k)
            panel.wide_marks.push_back(std::move(others[k].second));
        if (effective && source.speakers.settings) {
            std::vector<std::string> lines;
            for (const auto* p : pairs) {
                const auto words = convolver::detail::output_words(p->output, source.speakers, 0);
                if (words.empty() || !silenced(p->output).empty())
                    continue;
                const auto& s = (*source.speakers.settings)[p->output];
                lines.push_back(entry(p->output).label + ": " +
                                (s.trim_db != 0   ? "trim "
                                 : s.delay_ms > 0 ? "delay "
                                                  : "") +
                                words);
            }
            if (lines.size() > most_wide_marks) {
                const auto more = lines.size() - most_wide_marks + 1;
                lines.resize(most_wide_marks - 1);
                lines.push_back("and " + std::to_string(more) + " more");
            }
            for (auto& words : lines)
                panel.wide_marks.push_back({0, std::nullopt, std::move(words)});
        }
        PlotPanel strip;
        strip.x = panel.x;
        c.panels.push_back(std::move(panel));
        // The strip has its place as soon as two filters are compared, so
        // that nothing moves when the other's analysis arrives.
        if (!c.compared || !prefs.difference)
            break;
        c.panels.front().share = 1 - difference_share;
        strip.share = difference_share;
        const double most = difference ? difference->weight : 0;
        const double limit = most <= 6 ? 6 : most <= 12 ? 12 : 24;
        strip.y.from = -limit;
        strip.y.to = limit;
        strip.y.title = "Difference (dB, " + about.name + " \u2212 " + about.against + ")";
        for (const double v : {-limit, 0., limit})
            strip.y.ticks.push_back({v, number(v, 0), v == 0});
        if (difference) {
            PlotCurve k;
            k.label = "Difference";
            k.colour = CurveColour::text;
            k.output = c.output;
            for (const auto i : cells.cells) {
                k.x.push_back(cells.centre[i]);
                k.y.push_back(difference->db[i]);
            }
            strip.curves.push_back(std::move(k));
        }
        c.panels.push_back(std::move(strip));
        break;
    }
    case ResponseView::phase: {
        PlotPanel phase, delay;
        phase.x = delay.x = frequency_axis(cells.top_hz);
        phase.share = 0.55;
        delay.share = 0.45;
        double low = std::numeric_limits<double>::infinity(), high = -low;
        for (const auto& [p, style, delayed] : order) {
            auto kp = style;
            auto kd = style;
            for (const auto i : cells.cells) {
                kp.x.push_back(cells.centre[i]);
                kd.x.push_back(cells.centre[i]);
                const double d = p->group_delay_ms[i];
                kp.y.push_back(std::isfinite(d) ? static_cast<double>(p->phase_deg[i]) : nan);
                kd.y.push_back(std::isfinite(d) ? d : nan);
                if (std::isfinite(d)) {
                    low = std::min(low, d);
                    high = std::max(high, d);
                }
            }
            phase.curves.push_back(std::move(kp));
            delay.curves.push_back(std::move(kd));
        }
        phase.y.from = -180;
        phase.y.to = 180;
        phase.y.title = "Phase (degrees)";
        for (const double v : {-180.0, -90.0, 0.0, 90.0, 180.0})
            phase.y.ticks.push_back({v, number(v, 0) + "\u00b0", v == 0});
        if (!std::isfinite(low)) {
            low = 0;
            high = 1;
        }
        const double step = nice_step(std::max(high - low, 0.01), 4);
        delay.y.from = std::floor(low / step) * step;
        delay.y.to = std::max(std::ceil(high / step) * step, delay.y.from + step);
        const int places = std::max(0, -static_cast<int>(std::floor(std::log10(step) + 1e-9)));
        delay.y.ticks = linear_ticks(delay.y.from, delay.y.to, step,
                                     [&](double v) { return number(v, places) + " ms"; });
        delay.y.title = "Group delay (ms)";
        if (std::ranges::any_of(order, [&](const Drawn& d) {
                return d.pair->output == c.output && d.pair->phase_from_start;
            }))
            c.note = "Phase and group delay of the first 55 ms only, from 5 ms before the first "
                     "arrival: a decay longer than 0.5 s has noise-like phase after that.";
        else
            c.note = "Phase after removing the first arrival's delay; blank where the level is "
                     "more than 40 dB below its highest.";
        c.panels.push_back(std::move(phase));
        c.panels.push_back(std::move(delay));
        break;
    }
    case ResponseView::impulse: {
        PlotPanel panel;
        if (prefs.impulse == ImpulseScale::start) {
            double from = std::numeric_limits<double>::infinity(), to = 0, peak = 0;
            for (auto& [p, k, delay] : order) {
                for (std::size_t n = 0; n < p->start.size(); ++n) {
                    k.x.push_back(static_cast<double>(p->start_frame + n) / rate);
                    k.y.push_back(p->start[n]);
                    peak = std::max(peak, std::abs(static_cast<double>(p->start[n])));
                }
                if (!k.x.empty()) {
                    from = std::min(from, k.x.front());
                    to = std::max(to, k.x.back());
                }
                panel.curves.push_back(std::move(k));
            }
            if (!std::isfinite(from))
                from = 0;
            panel.x = time_axis(from, to);
            const double step = nice_step(peak > 0 ? peak : 1, 2);
            const double top = std::max(step, std::ceil(peak / step) * step);
            panel.y.from = -top;
            panel.y.to = top;
            panel.y.title = "Amplitude (1 is the input's full scale)";
            const int places = std::max(0, -static_cast<int>(std::floor(std::log10(step) + 1e-9)));
            panel.y.ticks =
                linear_ticks(-top, top, step, [&](double v) { return number(v, places); });
            for (auto& t : panel.y.ticks)
                t.heavy = t.value == 0;
            if (!selected.silent)
                panel.marks.push_back(
                    {static_cast<double>(selected.first_arrival_frame) / rate,
                     static_cast<double>(selected.first_arrival),
                     "First arrival " +
                         seconds(static_cast<double>(selected.first_arrival_frame) / rate)});
            c.note = "From 5 ms before the first arrival to 50 ms after it.";
        } else {
            double to = 0, low = 0;
            for (auto& [p, k, delay] : order) {
                const auto from = static_cast<double>(delay);
                for (std::size_t n = 0; n < p->envelope_db.size(); ++n) {
                    k.x.push_back((from + static_cast<double>(n) * p->envelope_frames_per_column) /
                                  rate);
                    const double v = p->envelope_db[n];
                    k.y.push_back(std::isfinite(v) ? v : nan);
                    if (std::isfinite(v))
                        low = std::min(low, v);
                }
                if (!k.x.empty())
                    to = std::max(to, static_cast<double>(p->frames) / rate);
                panel.curves.push_back(std::move(k));
            }
            panel.x = time_axis(0, to);
            panel.y = level_axis(low, 0, 120, "Level (dB below the peak)");
            c.note = "The whole response's envelope.";
        }
        c.panels.push_back(std::move(panel));
        break;
    }
    case ResponseView::decay: {
        PlotPanel panel;
        double to = 0, low = 0, high = 0;
        const auto add = [&](const PairResponse& p, std::size_t band, PlotCurve k,
                             std::size_t from) {
            const auto& curve_db = p.decay_db[band];
            const auto limit = p.decay[band].limit_frames - from;
            if (curve_db.empty() || !p.decay[band].analysed)
                return;
            if (from) { // Everything is still to come.
                k.x.push_back(0);
                k.y.push_back(curve_db.front());
            }
            for (std::size_t n = 0; n < curve_db.size(); ++n) {
                const auto frame =
                    static_cast<double>(from + decay_curve_frame(n, limit, curve_db.size()));
                k.x.push_back(frame / rate);
                const double v = curve_db[n];
                k.y.push_back(std::isfinite(v) ? v : nan);
                if (std::isfinite(v)) {
                    low = std::min(low, v);
                    high = std::max(high, v);
                }
            }
            to = std::max(to, k.x.back());
            panel.curves.push_back(std::move(k));
        };
        if (prefs.bands) {
            // The other filter's whole decay only: its bands would bury these.
            for (const auto& d : order)
                if (d.pair->output == c.output && d.pair != &selected)
                    add(*d.pair, 0, d.style, d.added);
            // The selected speaker's bands, each labelled with its decay time.
            const auto from = added(playing, c.output);
            for (std::size_t b = 1; b < decay_bands; ++b) {
                PlotCurve k;
                k.colour = CurveColour::band;
                k.shade = b - 1;
                k.width = 1.5;
                const auto& t = selected.decay[b].times;
                const auto time = t[2].seconds ? t[2].seconds : t[1].seconds;
                k.label = hertz_text(decay_band_centres_hz[b]) +
                          (time ? " " + seconds_text(*time) : std::string());
                add(selected, b, std::move(k), from);
            }
            auto whole = curve(selected);
            whole.label = curve_name(c.output) + ", all frequencies";
            add(selected, 0, std::move(whole), from);
        } else {
            for (const auto& d : order)
                add(*d.pair, 0, d.style, d.added);
        }
        if (panel.curves.empty())
            to = 1;
        panel.x = time_axis(0, to);
        panel.y = level_axis(low, std::max(0.0, high), 100, "Energy left (dB)");
        c.panels.push_back(std::move(panel));
        // ▸ Decay times by band, for the selected speaker, of both filters
        // compared one under the other.
        const auto* const compared = other_pair(c.output);
        for (std::size_t b = 0; b < decay_bands; ++b) {
            const std::string band =
                b == 0 ? "All frequencies" : hertz_text(decay_band_centres_hz[b]);
            const auto times = [&](const PairResponse& p, const std::string& whose) {
                const auto& curve_b = p.decay[b];
                if (!curve_b.analysed) {
                    c.decay_times.push_back(p.silent ? window_text(band + whose + ": silent.")
                                                     : band + ": above the Nyquist frequency.");
                    return;
                }
                std::string line = band + whose + ":";
                for (std::size_t m = decay_times; m-- > 0;) {
                    const auto& t = curve_b.times[m];
                    line += std::string(m + 1 == decay_times ? " " : "; ") +
                            decay_intervals[m].name + " " +
                            (t.seconds ? seconds_text(*t.seconds)
                                       : "not given: " + decay_time_reason(
                                                             curve_b, m, decay_band_centres_hz[b]));
                }
                c.decay_times.push_back(window_text(line + "."));
            };
            times(selected, compared ? ", " + source.playing.name : "");
            if (compared && (selected.silent || selected.decay[b].analysed))
                times(*compared, ", " + source.other.name);
        }
        break;
    }
    case ResponseView::routing: {
        // The routes as the .cfg sets them: the Gain is no route's gain.
        routing_content(c, *source.response, other_designed, source, name_of);
        break;
    }
    }

    // The words: each drawn pair's Measured line, and one finding about
    // the selected speaker.
    if (c.view != ResponseView::routing) {
        for (const auto* p : pairs) {
            if (p->silent)
                continue;
            c.summary += (c.summary.empty() ? "" : "\n") +
                         headed(view_summary(summary_of(*p), c.view), *p, curve_name(p->output));
        }
        if (selected.silent) {
            c.finding.headline = label(c.output) + ": silent from this input.";
        } else {
            c.finding.headline =
                headed(view_summary(summary_of(selected), c.view), selected, curve_name(c.output));
            // How long the filter rings, and how its decay reads, are its own.
            const auto& own = *find_pair(*source.response, c.input, c.output);
            interpret(c.finding, c.view, own, levels[c.output], cells, rate);
            if (c.view == ResponseView::decay) {
                // PLUG-119: the figures move behind More, whole. Headed by
                // the speaker only where there is another to tell it from.
                c.finding.more.push_back(std::move(c.finding.headline));
                auto [words, fitted] = decay_finding(own, shown.sample_rate);
                if (!fitted.empty())
                    c.finding.more.push_back(std::move(fitted));
                if (c.legend.size() > 1 || c.compared) {
                    words[0] =
                        static_cast<char>(std::tolower(static_cast<unsigned char>(words[0])));
                    words.insert(0, curve_name(c.output) + ": ");
                }
                c.finding.headline = std::move(words);
            }
        }
        // EDGE-4: how the two filters differ is the finding, and each one's
        // own figures move behind More.
        const auto apart = [&](ResponseView view, std::size_t output) {
            const auto* ours = find_pair(shown, c.input, output);
            const auto* theirs = other_pair(output);
            const bool ours_gone = !ours || ours->silent, theirs_gone = !theirs || theirs->silent;
            if (ours_gone && theirs_gone)
                return about.name + " and " + about.against + " play nothing here.";
            if (ours_gone || theirs_gone)
                return (ours_gone ? source.playing : source.other).name +
                       " plays nothing here from this input.";
            const auto& of = source.about_playing ? *ours : *theirs;
            const auto& against = source.about_playing ? *theirs : *ours;
            switch (view) {
            case ResponseView::impulse:
                return arrival_words(about, of, against, shown.sample_rate);
            case ResponseView::phase:
                return group_delay_words(about, of, against, cells.centre, cells.cells,
                                         shown.sample_rate);
            case ResponseView::decay: {
                const auto fade = [&](const PairResponse& p, const std::string& name) {
                    auto words = decay_finding(p, shown.sample_rate).sentence;
                    constexpr std::string_view estimated = "Estimated decay time ";
                    if (words.starts_with(estimated))
                        return name + " has an estimated decay time of " +
                               words.substr(estimated.size());
                    words[0] =
                        static_cast<char>(std::tolower(static_cast<unsigned char>(words[0])));
                    return name + (words.starts_with("no ") ? " has " : " ") + words;
                };
                const auto& own = *find_pair(*source.response, c.input, output);
                const auto& compared = *find_pair(*other_designed, c.input, output);
                return fade(source.about_playing ? own : compared, about.name) + " " +
                       fade(source.about_playing ? compared : own, about.against);
            }
            case ResponseView::frequency:
            case ResponseView::routing:
                break;
            }
            return level_words(about, differences.at(output), cells.centre, cells.cells);
        };
        const auto apart_at = [&](ResponseView view, std::size_t output) {
            return label(output) + ": " + window_text(apart(view, output));
        };
        if (other_designed) {
            auto& f = c.finding;
            if (selected.silent)
                f.more.clear();
            else if (c.view != ResponseView::decay)
                f.more.push_back(std::move(f.headline));
            const auto* compared = other_pair(c.output);
            if (compared && !compared->silent) {
                const auto index = static_cast<std::size_t>(compared - other.pairs.data());
                f.more.push_back(
                    headed(view_summary(
                               response_summaries(other, summary_smoothing(prefs.smoothing))[index],
                               c.view),
                           *compared, curve_name(c.output, true)));
            }
            f.headline = apart_at(c.view, c.output);
            const bool both = compared && !compared->silent && !selected.silent;
            interpret_difference(
                f, c.view, about, both ? difference : nullptr, cells,
                both && static_cast<double>(std::max(selected.decay[0].limit_frames,
                                                     compared->decay[0].limit_frames)) >
                            long_decay_s * rate);
            for (const auto view : {ResponseView::frequency, ResponseView::impulse,
                                    ResponseView::phase, ResponseView::decay})
                if (both && view != c.view)
                    f.more.push_back(apart_at(view, c.output));
            std::string lines;
            for (const auto* p : pairs) {
                const auto line = apart_at(c.view, p->output);
                lines += line + "\n";
                if (p != &selected)
                    f.more.push_back(line);
            }
            c.summary = lines + c.summary;
            // Speakers that only the other filter reaches have no curve.
            std::string only;
            for (const auto& p : other.pairs)
                if (p.input == c.input && !p.silent && !find_pair(shown, p.input, p.output))
                    only += (only.empty() ? "" : ", ") + name_of(p.output);
            if (!only.empty())
                f.more.push_back("From this input " + source.other.name + " also plays at " + only +
                                 ", where " + source.playing.name + " plays nothing.");
        }
        // At another smoothing than the standard 1/6 octave, the standard
        // reading first, behind More, as the command line gives it.
        if (c.view == ResponseView::frequency && prefs.smoothing != Smoothing::sixth &&
            !selected.silent) {
            const auto index = static_cast<std::size_t>(&selected - shown.pairs.data());
            c.finding.more.push_back(headed(frequency_summary(shown, index), selected,
                                            curve_name(c.output) + " at the standard smoothing"));
        }
        for (const auto* p : pairs)
            if (!other_designed && p->output != c.output && !p->silent)
                c.finding.more.push_back(
                    headed(view_summary(summary_of(*p), c.view), *p, curve_name(p->output)));
        // The large bass boost, with the Frequency view's finding: the
        // filter's own, whatever gain it plays at, read at 1/6 octave
        // whatever the plot's smoothing, so the warning does not come and go
        // with a display setting, and relative to its own
        // middle (the median of 200 Hz to 2 kHz), so a filter that is louder
        // everywhere is not called a bass boost.
        const auto* own = find_pair(*source.response, c.input, c.output);
        if (c.view == ResponseView::frequency && own && !own->silent) {
            const auto v = smoothed(own->magnitude_db, Smoothing::sixth);
            std::vector<double> middle;
            for (const auto i : cells.cells)
                if (cells.centre[i] >= 200 && cells.centre[i] <= 2000 && std::isfinite(v[i]))
                    middle.push_back(v[i]);
            std::optional<std::size_t> at;
            if (!middle.empty()) {
                std::ranges::nth_element(
                    middle, middle.begin() + static_cast<std::ptrdiff_t>(middle.size() / 2));
                const double reference = middle[middle.size() / 2];
                for (const auto i : cells.cells)
                    if (cells.centre[i] < bass_advisory_hz && v[i] - reference > bass_advisory_db &&
                        (!at || v[i] > v[*at]))
                        at = i;
                if (at)
                    c.finding.advisory =
                        curve_name(c.output) + " boosts " + level_text_plain(v[*at] - reference) +
                        " at " + hertz_text(cells.centre[*at]) +
                        " above its level between 200 Hz and 2 kHz, which asks much more of the "
                        "woofers and amplifier there.";
            }
        }
    }
    // What the view leaves out, last behind More. Frequency's is its
    // smoothing, which the finding names.
    if (!c.note.empty() && c.view != ResponseView::frequency)
        c.finding.more.push_back(c.note);
    return c;
}

// --- The cursor and Copy Data ------------------------------------------------------

namespace {
// The value of `k` at `x`: its nearest point at or before it.
// A curve's value at `x`: its point at or before it; none outside the
// curve's own span (a later arrival, a shorter decay).
double value_at(const PlotCurve& k, double x) {
    if (k.x.empty() || x < k.x.front() || x > k.x.back())
        return nan;
    const auto at = std::ranges::upper_bound(k.x, x);
    const auto i = at == k.x.begin() ? 0 : static_cast<std::size_t>(at - k.x.begin()) - 1;
    return k.y[i];
}
std::string x_text(const PlotAxis& a, double x) {
    if (a.logarithmic)
        return hertz_text(x);
    return seconds(x);
}
std::string y_text(const PlotAxis& a, double y) {
    if (!std::isfinite(y))
        return "none";
    if (a.title.starts_with("Phase"))
        return number(y, 0) + "\u00b0";
    if (a.title.starts_with("Group"))
        return seconds(y / 1000);
    if (a.title.starts_with("Amplitude"))
        return number(y, 3);
    return level(y);
}
} // namespace

std::string caption_text(const ResponseContent& c) {
    std::string text = c.caption;
    for (const auto* part : {&c.note, &c.left_out})
        if (!part->empty())
            text += (text.empty() ? "" : "\n") + *part;
    return text;
}

std::string cursor_text(const ResponseContent& c, double x) {
    if (c.panels.empty())
        return "";
    std::vector<std::string> values;
    for (const auto& panel : c.panels)
        for (auto k = panel.curves.rbegin(); k != panel.curves.rend(); ++k) {
            if (!k->named)
                continue; // Paths: their pair's value is the one heard.
            // The difference right after the two it is between.
            const bool difference = k->colour == CurveColour::text;
            values.insert(difference
                              ? values.begin() + std::min<std::ptrdiff_t>(2, std::ssize(values))
                              : values.end(),
                          k->label + " " + y_text(panel.y, value_at(*k, x)));
        }
    return "Cursor at " + x_text(c.panels.front().x, x) + ": " + detail::joined(values, " \u00b7 ");
}

double cursor_step(const ResponseContent& c, double x, int steps) {
    if (c.panels.empty() || c.panels.front().curves.empty())
        return x;
    const auto& xs = c.panels.front().curves.back().x; // The selected speaker's.
    if (xs.empty())
        return x;
    // A short decay has several points at one frame: right leaves the last.
    auto at = std::ranges::lower_bound(xs, x);
    if (steps > 0 && at != xs.end() && *at == x)
        at = std::prev(std::ranges::upper_bound(xs, x));
    auto i = static_cast<std::ptrdiff_t>(at - xs.begin());
    if (at == xs.end())
        i = static_cast<std::ptrdiff_t>(xs.size()) - 1;
    i = std::clamp<std::ptrdiff_t>(i + steps, 0, static_cast<std::ptrdiff_t>(xs.size()) - 1);
    return xs[static_cast<std::size_t>(i)];
}

double cursor_key(const ResponseContent& c, double x, CursorKey key, bool shift) {
    const int steps = shift ? 10 : 1;
    switch (key) {
    case CursorKey::left:
        return cursor_step(c, x, -steps);
    case CursorKey::right:
        return cursor_step(c, x, steps);
    case CursorKey::home:
        return cursor_step(c, x, std::numeric_limits<int>::min() / 2);
    case CursorKey::end:
        break;
    }
    return cursor_step(c, x, std::numeric_limits<int>::max() / 2);
}

std::vector<double> spread_labels(const std::vector<double>& wanted, double gap, double low,
                                  double high) {
    std::vector<std::size_t> order(wanted.size());
    for (std::size_t i = 0; i < order.size(); ++i)
        order[i] = i;
    std::ranges::stable_sort(order, {}, [&](std::size_t i) { return wanted[i]; });
    std::vector<double> at(wanted.size());
    // Down from the top, each at least `gap` below the one before; then up
    // from the bottom, each at least `gap` above the one after; then the
    // top again, so a crowd taller than the room starts at the top.
    double previous = -std::numeric_limits<double>::infinity();
    for (const auto i : order) {
        at[i] = std::max({wanted[i], low, previous + gap});
        previous = at[i];
    }
    double next = std::numeric_limits<double>::infinity();
    for (auto i = order.rbegin(); i != order.rend(); ++i) {
        at[*i] = std::min({at[*i], high, next - gap});
        next = at[*i];
    }
    for (const auto i : order)
        at[i] = std::max(at[i], low);
    return at;
}

std::vector<std::optional<double>> axis_label_places(const std::vector<double>& centres,
                                                     const std::vector<double>& widths, double gap,
                                                     double low, double high) {
    std::vector<std::optional<double>> at(centres.size());
    double next = std::numeric_limits<double>::infinity();
    for (std::size_t i = centres.size(); i-- > 0;) {
        const double left = std::max(low, std::min(centres[i] - widths[i] / 2, high - widths[i]));
        if (left + widths[i] + gap > next)
            continue;
        at[i] = left;
        next = left;
    }
    return at;
}

std::vector<bool> level_labels(const PlotAxis& axis, double height, double line) {
    std::vector<bool> shown(axis.ticks.size());
    std::vector<std::size_t> labelled;
    std::size_t from = 0;
    double apart = std::numeric_limits<double>::infinity();
    height = std::max(height, 0.0);
    for (std::size_t i = 0; i < axis.ticks.size(); ++i) {
        const auto& tick = axis.ticks[i];
        if (tick.label.empty())
            continue;
        if (!labelled.empty())
            apart = std::min(apart, std::abs(axis.fraction(tick.value) -
                                             axis.fraction(axis.ticks[labelled.back()].value)) *
                                        height);
        if (tick.heavy)
            from = labelled.size();
        labelled.push_back(i);
    }
    const auto all = static_cast<double>(std::max<std::size_t>(labelled.size(), 1));
    const auto step = static_cast<std::size_t>(
        apart > 0 ? std::clamp(std::ceil(line / apart - 1e-9), 1.0, all) : all);
    for (std::size_t k = from % step; k < labelled.size(); k += step)
        shown[labelled[k]] = true;
    return shown;
}

std::vector<std::optional<PlotBox>> wide_mark_places(const PlotPanel& panel, const PlotBox& plot,
                                                     std::vector<PlotBox> taken,
                                                     const std::vector<double>& widths, double line,
                                                     double gap) {
    const double right = plot.left + plot.width, bottom = plot.top + plot.height;
    const auto across = [&](double x) { return plot.left + panel.x.fraction(x) * plot.width; };
    const auto down = [&](double y) {
        return std::clamp(bottom - panel.y.fraction(y) * plot.height, plot.top, bottom);
    };
    struct Point {
        double x, y;
        int weight; // The selected speaker's curve is the last to cover.
    };
    std::vector<Point> points;
    for (const auto& k : panel.curves)
        for (std::size_t i = 0; i < k.x.size(); ++i)
            if (std::isfinite(k.y[i]))
                points.push_back({across(k.x[i]), down(k.y[i]), k.faint ? 1 : 4});
    const auto free = [&](const PlotBox& box) {
        return std::ranges::none_of(taken, [&](const PlotBox& t) {
            return t.left < box.left + box.width && box.left < t.left + t.width &&
                   t.top < box.top + box.height && box.top < t.top + t.height;
        });
    };
    // How much of the curves `box` covers; nothing where it may not go.
    const auto covers = [&](const PlotBox& box) -> std::optional<int> {
        if (box.left < plot.left || box.left + box.width > right || box.top < plot.top ||
            box.top + box.height > bottom || !free(box))
            return std::nullopt;
        int covered = 0;
        for (const auto& p : points)
            if (p.x >= box.left && p.x <= box.left + box.width && p.y >= box.top &&
                p.y <= box.top + box.height)
                covered += p.weight;
        return covered;
    };
    const auto best = [&](const std::array<PlotBox, 4>& places) {
        std::optional<PlotBox> chosen;
        int least = 0;
        for (const auto& box : places)
            if (const auto n = covers(box); n && (!chosen || *n < least)) {
                chosen = box;
                least = *n;
            }
        return chosen;
    };
    const auto& marks = panel.wide_marks;
    std::vector<std::optional<PlotBox>> at(marks.size());
    double widest = 0;
    std::size_t lines = 0;
    for (std::size_t i = 0; i < marks.size(); ++i) {
        if (!marks[i].y) {
            widest = std::max(widest, widths[i]);
            ++lines;
            continue;
        }
        const double x = across(marks[i].x), y = down(*marks[i].y), w = widths[i];
        const PlotBox ring{x - gap / 2, y - gap / 2, gap, gap};
        if (!free(ring))
            continue;
        at[i] = best({{{x + gap, y - line - 2, w, line},
                       {x - gap - w, y - line - 2, w, line},
                       {x + gap, y + 2, w, line},
                       {x - gap - w, y + 2, w, line}}});
        if (at[i]) {
            taken.push_back(*at[i]);
            taken.push_back(ring);
        }
    }
    if (lines == 0)
        return at;
    const double high = static_cast<double>(lines) * line, low = bottom - gap - high,
                 end = right - gap - widest;
    const auto corner = best({{{plot.left + gap, low, widest, high},
                               {end, low, widest, high},
                               {plot.left + gap, plot.top + gap, widest, high},
                               {end, plot.top + gap, widest, high}}});
    double top = corner ? corner->top : 0;
    for (std::size_t i = 0; i < marks.size(); ++i)
        if (corner && !marks[i].y) {
            at[i] = PlotBox{corner->left, top, widths[i], line};
            top += line;
        }
    return at;
}

double end_label_room(double widest, double width) {
    return std::min(widest, std::max(110.0, width / 4));
}

std::optional<std::size_t> curve_at(const PlotPanel& panel, double x, double y_fraction,
                                    double tolerance) {
    std::optional<std::size_t> nearest;
    double distance = tolerance;
    for (const auto& k : panel.curves) {
        if (!k.output)
            continue;
        const double y = value_at(k, x);
        if (!std::isfinite(y))
            continue;
        const double d = std::abs(panel.y.fraction(y) - y_fraction);
        if (d <= distance) {
            distance = d;
            nearest = k.output;
        }
    }
    return nearest;
}

std::string copy_data(const ResponseContent& c) {
    std::string out = c.caption + "\n";
    if (c.view == ResponseView::routing) {
        out += "\t";
        for (const auto& col : c.routing.columns)
            out += col + "\t";
        out.back() = '\n';
        for (std::size_t r = 0; r < c.routing.rows.size(); ++r) {
            out += c.routing.rows[r];
            for (const auto& cell : c.routing.cells[r])
                out += "\t" + cell;
            out += "\n";
        }
        return out;
    }
    for (const auto& panel : c.panels) {
        if (panel.curves.empty())
            continue;
        const bool hz = panel.x.logarithmic;
        out += std::string(hz ? "Frequency (Hz)" : "Time (s)");
        for (const auto& k : panel.curves) {
            out += '\t'; // On its own: GCC 12 warns falsely of "\t" + a string that moves.
            out +=
                (panel.y.title.starts_with(k.label) ? "" : k.label + " ") +
                panel.y.title.substr(0, panel.y.title.find(' ')) + " (" +
                (panel.y.title.find('(') != std::string::npos
                     ? panel.y.title.substr(panel.y.title.find('(') + 1,
                                            panel.y.title.find(')') - panel.y.title.find('(') - 1)
                     : std::string("value")) +
                ")";
        }
        out += "\n";
        // Rows at the selected speaker's points (its curve is drawn last);
        // others by their point at or before each, blank outside their span.
        const auto& base = panel.curves.back();
        for (const double x : base.x) {
            out += detail::general_text(x, 6);
            for (const auto& k : panel.curves) {
                const double y = value_at(k, x);
                out += '\t';
                if (std::isfinite(y))
                    out += detail::general_text(y, 6);
            }
            out += "\n";
        }
    }
    if (c.view == ResponseView::decay && !c.decay_times.empty()) {
        if (!c.summary.empty()) // PLUG-119: each speaker's figures, whole.
            out += "\nDecay\n" + c.summary + "\n";
        out += "\nDecay times by band\n";
        for (const auto& line : c.decay_times)
            out += line + "\n";
    }
    return out;
}

double least_plot_height(const ResponseContent& c) {
    return c.compared && c.view == ResponseView::frequency && c.panels.size() > 1
               ? least_difference_plot
               : least_plot;
}

namespace {
constexpr double over_panels = 4, between_panels = 10, over_axis_labels = 6;
// The part of the panels' height that `p` has.
double panel_weight(const ResponseContent& c, const PlotPanel& p) {
    double shares = 0;
    for (const auto& each : c.panels)
        shares += each.share;
    return shares > 0 ? p.share / shares : 1.0 / static_cast<double>(c.panels.size());
}
// What of a plot's height is none of its panels'.
double round_panels(const ResponseContent& c, double line) {
    return over_panels + between_panels * static_cast<double>(c.panels.size() - 1) + line +
           over_axis_labels;
}
} // namespace

std::vector<PanelSpan> panel_spans(const ResponseContent& c, double height, double line) {
    std::vector<PanelSpan> spans;
    if (c.panels.empty())
        return spans;
    const double room = height - round_panels(c, line);
    double y = over_panels;
    for (const auto& p : c.panels) {
        const double high = room * panel_weight(c, p);
        spans.push_back({y + line, high - line});
        y += high + between_panels;
    }
    return spans;
}

double shortest_plot_height(const ResponseContent& c, double line) {
    if (!c.message.empty() || c.panels.empty()) {
        if (c.message.empty() && c.view == ResponseView::routing)
            return 0;
        // Some 70 letters fit a line at the least width in ordinary text.
        const double across = 70 * 15 / line;
        return 8 + line * (1 + std::floor(static_cast<double>(c.message.size()) / across));
    }
    const bool compared = least_plot_height(c) == least_difference_plot;
    double room = 0;
    for (const auto& p : c.panels) {
        const bool strip = compared && &p != &c.panels.front();
        room = std::max(room, (strip ? 2 : 3) * line / panel_weight(c, p));
    }
    return std::ceil(room + round_panels(c, line));
}

std::string plot_below(const ResponseContent& c, double room, double line, double fade) {
    if (room < line + fade)
        return {};
    return c.message.empty() ? words::plot_below : words::more_below;
}

bool plot_options_shown(const ResponseContent& c) {
    return c.message.empty();
}

std::vector<PlotMenuItem> plot_menu(const ResponseContent& c, const ResponsePreferences& p) {
    const bool plot = c.message.empty();
    const bool frequency = plot && c.view == ResponseView::frequency;
    return {
        {PlotOption::shows, plot_shows_title(p.filter_only), false,
         plot && c.view != ResponseView::routing},
        {PlotOption::smoothing, smoothing_title(p.smoothing), false, frequency},
        {PlotOption::cursor, words::show_cursor, p.cursor, plot && c.view != ResponseView::routing},
        {PlotOption::difference, words::show_difference, p.difference, frequency && c.compared},
        {PlotOption::paths, words::show_paths, p.paths, frequency && c.paths_available},
        {PlotOption::copy, words::copy_data, false, plot},
    };
}
} // namespace convolver::view
