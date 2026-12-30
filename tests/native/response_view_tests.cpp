// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-2 step 7: what the windows' Response workspace shows
// (portable/response_view.hpp), from analyses of small synthetic filters:
// the messages before a plot, each view's panels, axes and curves, the
// legend and the selected speaker, the effective response and its caption,
// what is set for each speaker, the finding, a decay's plain sentence, the decay times, routing,
// the cursor, Copy Data, Plot options and the remembered preferences.
#include "cases.hpp"
#include "require.hpp"
#include "response_comparison.hpp"
#include "response_fixtures.hpp"
#include "response_view.hpp"
#include "temp_path.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <memory>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

using namespace convolver;
using namespace convolver::view;
using convolver::test::Case;
using convolver::test::decaying_noise;
using convolver::test::mono;
using convolver::test::require;
using State = ResponseAnalysis::State;

namespace {
constexpr int rate = 48000;

// A two-way crossover on one input: a windowed-sinc low-pass at 1 kHz to
// Out 1 and its complement (a delayed impulse less the low-pass) to Out 2.
Configuration crossover() {
    constexpr std::size_t taps = 255, middle = taps / 2;
    std::vector<float> low(taps), high(taps);
    const double fc = 1000.0 / rate;
    for (std::size_t n = 0; n < taps; ++n) {
        const double m = static_cast<double>(n) - middle;
        const double sinc =
            m == 0 ? 2 * fc : std::sin(2 * std::numbers::pi * fc * m) / (std::numbers::pi * m);
        const double window =
            0.54 - 0.46 * std::cos(2 * std::numbers::pi * static_cast<double>(n) / (taps - 1));
        low[n] = static_cast<float>(sinc * window);
        high[n] = static_cast<float>((n == middle ? 1.0 : 0.0) - sinc * window);
    }
    Configuration c;
    c.sample_rate = rate;
    c.input_channels = 1;
    c.output_channels = 2;
    c.paths.push_back({low, {{0, 1}}, {{0, 1}}});
    c.paths.push_back({high, {{0, 1}}, {{1, 1}}});
    return c;
}

ResponseSource ready(const FilterResponse& r) {
    ResponseSource s;
    s.state = State::ready;
    s.response = &r;
    s.filter_name = "crossover.cfg";
    s.outputs = {{"Out 1", "Woofer", ""}, {"Out 2", "", ""}};
    return s;
}

// PLUG-134, PLUG-136: at the least height the plot gives up to, in ordinary and
// larger text, no words are over others: every panel has room for a title, a
// line of text or more of curves and its level labels apart, and nothing
// passes the plot's edges.
void stands_whole(const ResponseContent& c, const std::string& what) {
    for (const double line : {13., 15., 22., 26., 33.}) {
        const double high = shortest_plot_height(c, line);
        const auto spans = panel_spans(c, high, line);
        const auto when =
            what + ", lines of " + std::to_string(line) + " in " + std::to_string(high) + ": ";
        require(spans.size() == c.panels.size() && !spans.empty(), when + "panels");
        double above = 0;
        for (std::size_t n = 0; n < spans.size(); ++n) {
            const auto& [top, room] = spans[n];
            require(top - line >= above && room >= line - 1e-6,
                    when + "a panel " + std::to_string(room) + " high from " + std::to_string(top));
            above = top + room;
            const auto& axis = c.panels[n].y;
            const auto shown = level_labels(axis, room, line);
            std::optional<double> last;
            for (std::size_t i = 0; i < shown.size(); ++i) {
                if (!shown[i])
                    continue;
                const double at = axis.fraction(axis.ticks[i].value) * room;
                require(!last || std::abs(at - *last) >= line - 1e-6, when + "labels touch");
                last = at;
            }
            require(last.has_value(), when + "a panel without a level");
        }
        require(above + line <= high, when + "the axis's labels");
    }
}

void messages() {
    ResponseSource s;
    ResponseChoices ch;
    require(response_content(s, ch).message ==
                "The filter's response appears here once one is loaded.",
            "no filter");
    s.state = State::analysing;
    s.filter_name = "room.cfg";
    require(response_content(s, ch).message == "Analysing room.cfg\u2026", "analysing");
    s.state = State::failed;
    const auto failed = response_content(s, ch);
    require(failed.message == "Out of memory" && !plot_options_shown(failed),
            "an analysis failure without details still hides the plot");
    s.failure = "Convolver ran out of memory analysing this filter. It still plays.";
    require(response_content(s, ch).message == s.failure, "the failure, whole");
    FilterResponse empty;
    empty.sample_rate = rate;
    s = ready(empty);
    require(response_content(s, ch).message.starts_with("No input reaches any output"),
            "routes that connect nothing");
}

void frequency_view() {
    const auto r = analyse_response(crossover());
    auto s = ready(r);
    ResponseChoices ch;
    ch.view = ResponseView::frequency;
    ch.output = 1;
    const auto c = response_content(s, ch);
    require(c.message.empty(), "a plot");
    require(c.inputs == std::vector<std::string>{"In 1"}, "one input");
    require(c.legend.size() == 2 && c.legend[0].label == "Woofer" && c.legend[1].label == "Out 2",
            "the legend names speakers, else outputs");
    require(c.legend[1].selected && !c.legend[0].selected && c.output == 1, "the selection");
    // PLUG-125: another selection or note keeps a window's buttons; other
    // speakers do not.
    auto other = c.legend;
    other[0].selected = !other[0].selected;
    other[0].note = "silent";
    require(same_speakers(c.legend, other), "the same speakers, another selected");
    other[0].label = "Tweeter";
    require(!same_speakers(c.legend, other), "a renamed speaker");
    other.pop_back();
    require(!same_speakers(c.legend, other), "a speaker fewer");
    require(c.legend[0].dash != c.legend[1].dash && c.legend[0].colour != c.legend[1].colour,
            "curves differ by more than colour");
    require(c.panels.size() == 1, "one panel");
    const auto& p = c.panels[0];
    require(p.x.logarithmic && p.x.from == 20 && p.x.to == 20000, "20 Hz to 20 kHz");
    require(p.x.ticks.front().label == "20 Hz" && p.x.ticks.back().label == "20 kHz",
            "frequency labels");
    require(p.curves.size() == 2 && p.curves.back().output == 1u,
            "the selected curve is drawn last");
    require(p.curves.back().width > p.curves.front().width && p.curves.front().faint,
            "the selected curve heavier, the other fainter");
    require(p.y.title == "Level (dB, relative to the input)", "the level axis is titled");
    const auto zero = std::ranges::find(p.y.ticks, 0.0, &PlotTick::value);
    require(zero != p.y.ticks.end() && zero->heavy, "0 dB is the heavy line");
    require(p.y.to - p.y.from <= 60 + 10, "at most 60 dB shown: " + std::to_string(p.y.from));
    bool crossover_mark = false;
    for (const auto& m : p.marks)
        if (m.text.starts_with("Crossover ") && !m.y) {
            crossover_mark = true;
            require(m.x > 800 && m.x < 1250, "the crossover near 1 kHz: " + m.text);
        }
    require(crossover_mark, "the crossover is labelled");
    require(p.marks.size() <= 4, "at most four labels");
    require(c.finding.headline.starts_with("Out 2: "),
            "the finding is about the selected speaker: " + c.finding.headline);
    require(c.finding.more.size() == 1 && c.finding.more[0].starts_with("Woofer: "),
            "the others behind More");
    require(c.summary.find("Woofer: ") != std::string::npos &&
                c.summary.find("Out 2: ") != std::string::npos,
            "every drawn pair's line in the summary");
    require(c.summary.find('-') == std::string::npos || c.summary.find(" -") == std::string::npos,
            "minus signs, not hyphens: " + c.summary);
    // Named as the legend names them, so a screen reader hears the speakers.
    require(c.accessible_name == "Frequency response, In 1 to Woofer and Out 2", c.accessible_name);
    require(!c.paths_available, "one path a pair: no Show Paths");
    // Selecting the woofer changes the finding, nothing else moves.
    ch.output = 0;
    const auto w = response_content(s, ch);
    require(w.finding.headline.starts_with("Woofer: ") && w.panels[0].y == p.y,
            "another speaker: another finding, the same axis");
    // A selection this input does not reach falls back to its first output.
    ch.output = 7;
    require(response_content(s, ch).output == 0, "an unreached selection");
}

void effective_and_caption() {
    const auto r = analyse_response(mono(rate, {1}));
    auto s = ready(r);
    s.gain_db = -6;
    ResponseChoices ch;
    ch.view = ResponseView::frequency;
    auto c = response_content(s, ch);
    const auto& k = c.panels[0].curves[0];
    require(std::abs(k.y[k.y.size() / 2] + 6) < 1e-4, "the effective response includes the gain");
    require(c.caption == "As each speaker receives it, at the gain it plays at (\u22126.0 dB).",
            c.caption);
    require(c.finding.headline.find("\u22126.0 dB") != std::string::npos,
            "the words follow the mode: " + c.finding.headline);
    // PLUG-119: the first view says nothing of a plot that is what plays.
    require(c.heard.empty() && c.heard_room.empty(), "no caption: " + c.heard);
    ch.preferences.filter_only = true;
    c = response_content(s, ch);
    require(std::abs(c.panels[0].curves[0].y[10]) < 1e-4, "Filter only leaves the gain out");
    require(c.caption.starts_with("The filter as designed") && c.heard == c.caption,
            c.caption + " / " + c.heard);
    ch.view = ResponseView::routing;
    require(response_content(s, ch).heard.empty(), "Routing is as designed either way");
    ch.view = ResponseView::frequency;
    ch.preferences.filter_only = false;
    s.gain_known = false;
    require(response_content(s, ch).caption.find("waiting for the gain") != std::string::npos,
            "a pending Gain mode shows the filter as designed");
    require(response_content(s, ch).heard.empty(), "a moment's wait moves nothing");
    s.gain_known = true;
    s.mix = 0.7;
    c = response_content(s, ch);
    require(c.caption.ends_with(" At Mix 70%, you hear this at \u22123.1 dB plus the dry signal at "
                                "\u221210.5 dB."),
            c.caption);
    require(c.heard.starts_with("At Mix 70%, you hear this at "), c.heard);
    s.width = 1.4;
    require(response_content(s, ch).heard == c.heard + " The plot leaves out Width, now 140%.",
            "Width in the first view: " + response_content(s, ch).heard);
    s.width = 1;
    s.mix_applies = false;
    require(response_content(s, ch).caption.find("Mix") == std::string::npos,
            "no dry signal, no Mix words");
    s.bypass = true;
    require(response_content(s, ch).caption.ends_with(
                " Bypass is on: this is what plays when Bypass is off."),
            "bypass");
    require(response_content(s, ch).heard == "Bypass is on: this is what plays when Bypass is off.",
            "bypass in the first view");
    // While it shows, its room is the same whatever Mix and Bypass say and
    // longer than either (PLUG-76: moving Mix moves nothing).
    s.mix_applies = true;
    for (const bool only : {false, true}) {
        ch.preferences.filter_only = only;
        const auto room = response_content(s, ch).heard_room;
        for (const double mix : {1.0, 0.5, 0.01, 0.0})
            for (const bool bypass : {false, true}) {
                if (mix == 1.0 && !bypass)
                    continue;
                s.mix = mix;
                s.bypass = bypass;
                const auto v = response_content(s, ch);
                require(v.heard_room == room && !v.heard.empty() && v.heard.size() <= room.size(),
                        "its room at Mix " + std::to_string(mix) + ": " + v.heard);
            }
    }
    // What the view leaves out: in the description and behind More.
    ch.view = ResponseView::impulse;
    const auto impulse = response_content(s, ch);
    require(!impulse.note.empty() && caption_text(impulse).ends_with("\n" + impulse.note) &&
                impulse.finding.more.back() == impulse.note &&
                impulse.heard.find(impulse.note) == std::string::npos,
            "the view's note: " + impulse.heard);
}

// Pairs beyond the analysis's limit are said beside the plot, always.
void pairs_left_out() {
    auto r = analyse_response(mono(rate, {1}));
    r.pairs_left_out = 3;
    ResponseChoices ch;
    ch.view = ResponseView::frequency;
    const auto c = response_content(ready(r), ch);
    require(c.heard.starts_with("3 more input and output pairs are not analysed") &&
                c.heard == c.heard_room,
            c.heard);
}

// PLUG-119: a decay's plain sentence, each row of the plan's table.
void decay_sentence() {
    constexpr int slow = 16000;
    const auto sentence = [](const std::vector<float>& taps) {
        const auto r = analyse_response(mono(slow, taps));
        return decay_finding(r.pairs.at(0), slow).sentence;
    };
    const auto says = [](const std::string& found, const std::string& wanted) {
        require(found == wanted, "\"" + found + "\", not \"" + wanted + "\"");
    };
    // It falls by 60 dB before it ends: where the plotted curve does.
    const auto long_one = decaying_noise(slow, 3.0, 1.2, -400);
    const auto r = analyse_response(mono(slow, long_one));
    ResponseChoices ch;
    ch.view = ResponseView::decay;
    const auto c = response_content(ready(r), ch);
    const auto& curve = c.panels.at(0).curves.back();
    std::size_t n = 0;
    while (curve.y.at(n) > -60)
        ++n;
    const double part = (curve.y[n - 1] + 60) / (curve.y[n - 1] - curve.y[n]);
    const double crossing = curve.x[n - 1] + part * (curve.x[n] - curve.x[n - 1]);
    require(std::abs(crossing - 1.2) < 0.05, "crosses near 1.2 s: " + std::to_string(crossing));
    says(c.finding.headline, "Fades by 60 dB in 1.2 s.");
    // Sound that starts late fades no more slowly.
    std::vector<float> late(slow);
    late.insert(late.end(), long_one.begin(), long_one.end());
    says(sentence(late), "Fades by 60 dB in 1.2 s.");
    // The figures are whole behind More, in the summary and in Copy Data.
    const auto figures = std::string("Woofer: the energy decays ");
    require(c.finding.more.at(0).starts_with(figures) &&
                c.finding.more[0].find("T30 ") != std::string::npos,
            "the figures behind More: " + c.finding.more[0]);
    require(c.summary == c.finding.more[0], "the plot's description keeps them: " + c.summary);
    require(copy_data(c).find("\nDecay\n" + c.finding.more[0] + "\n") != std::string::npos,
            "Copy Data keeps them");
    // It ends, or meets its noise, before 60 dB: the time is an estimate.
    says(sentence(decaying_noise(slow, 1.12, 1.2, -400)), "Estimated decay time 1.2 s.");
    says(sentence(decaying_noise(slow, 0.92, 1.2, -400)), "Estimated decay time 1.2 s.");
    says(sentence(decaying_noise(slow, 3.0, 1.2, -52)), "Estimated decay time 1.2 s.");
    // Which part of the fade gave it is behind More, after the figures.
    const auto fitted = [&](double length, const char* time, const char* to) {
        const auto cut = analyse_response(mono(slow, decaying_noise(slow, length, 1.2, -400)));
        const auto more = response_content(ready(cut), ch).finding.more;
        require(more.size() >= 2 && more[0].find(std::string(time) + " ") != std::string::npos,
                "an estimate keeps its figures: " + (more.empty() ? "" : more[0]));
        says(more[1], std::string("The estimate is ") + time +
                          ": a straight line fitted to the fade from \u22125 to \u2212" + to +
                          " dB and extended to a fall of 60 dB.");
    };
    fitted(1.12, "T30", "35");
    fitted(0.92, "T20", "25");
    require(std::ranges::none_of(c.finding.more,
                                 [](const auto& l) { return l.starts_with("The estimate"); }),
            "a fade read from the curve is no estimate");
    // No reliable time, and why.
    says(sentence({1, 0.5F}),
         "No reliable decay time: the filter ends before it has faded far enough.");
    says(sentence(decaying_noise(slow, 3.0, 1.2, -25)),
         "No reliable decay time: the fade meets the filter's noise before it has faded far "
         "enough.");
    std::vector<float> echoes(3 * slow);
    for (std::size_t k = 0; k < 8; ++k)
        echoes[k * 6000] = static_cast<float>(std::pow(0.4, static_cast<double>(k)));
    says(sentence(echoes),
         "No reliable decay time: the level falls in steps, as separate echoes do.");
    // A fast fade, then a slow one 15 dB down.
    auto two = decaying_noise(slow, 4.0, 0.3, -400);
    const auto slow_part = decaying_noise(slow, 4.0, 3.0, -400);
    for (std::size_t i = 0; i < two.size(); ++i)
        two[i] += 0.05F * slow_part[i];
    says(sentence(two), "No reliable decay time: the fade is not steady.");
    // Each reason by itself, where a filter for it would be contrived.
    auto pair = r.pairs[0];
    pair.decay[0].times = {};
    for (auto& t : pair.decay[0].times)
        t.issue = DecayIssue::end;
    says(decay_finding(pair, slow).sentence,
         "No reliable decay time: noise or a cut-off near the end may shape the fade.");
    for (auto& t : pair.decay[0].times)
        t.issue = DecayIssue::incomplete;
    says(decay_finding(pair, slow).sentence,
         "No reliable decay time: the filter ends before it has faded far enough.");
    // With another speaker beside it, the sentence names its own.
    Configuration both;
    both.sample_rate = slow;
    both.input_channels = 1;
    both.output_channels = 2;
    both.paths.push_back({long_one, {{0, 1}}, {{0, 1}, {1, 0.5F}}});
    const auto two_outputs = analyse_response(both);
    says(response_content(ready(two_outputs), ch).finding.headline,
         "Woofer: fades by 60 dB in 1.2 s.");
}

// A plot would tell a listener which of the two plays.
void hidden_in_a_blind_comparison() {
    ResponseAnalysis::Answer a;
    a.state = State::ready;
    a.response = std::make_shared<const FilterResponse>(analyse_response(mono(rate, {1})));
    a.other = a;
    HostReport report;
    report.comparison.active = report.comparison.blind = true;
    for (const auto view : response_views) {
        ResponseChoices ch;
        ch.view = view;
        const auto c = response_content(response_source(a, &report, 0, 0, 100), ch);
        require(c.message == "The response is hidden during the blind comparison. Reveal brings it "
                             "back." &&
                    c.panels.empty() && c.finding.headline.empty(),
                c.message);
        // Two lines in the plot's place, and no plot to scroll to.
        require(shortest_plot_height(c, 15) == 38 && plot_below(c, 40, 15, 20) == words::more_below,
                "a message in the plot's place");
    }
}

void source_from_report() {
    const auto r = std::make_shared<const FilterResponse>(analyse_response(mono(rate, {1})));
    ResponseAnalysis::Answer a;
    a.state = State::ready;
    a.response = r;
    HostReport report;
    report.filter_name = "room.cfg";
    report.outputs = {{"Out 1", "Front left", ""}};
    report.reported_gain_mode = GainMode::set;
    auto s = response_source(a, &report, -4.5, 0, 50);
    require(s.gain_known && s.gain_db == -4.5 && s.mix == 0.5 && s.mix_applies && !s.bypass,
            "Manual: the Gain setting");
    report.reported_gain_mode = GainMode::no_clipping;
    report.gain_played_db = -9.25;
    s = response_source(a, &report, -4.5, 2, 100);
    require(s.gain_known && s.gain_db == -9.25, "Clip-safe: the mode's figure");
    s = response_source(a, &report, -4.5, 1, 100);
    require(!s.gain_known, "a mode whose figure has not come yet");
    report.mix_note = "No dry signal.";
    report.status.status = HostStatus::bypassed;
    // EDGE-14, EDGE-26: Match loudness adds to Gain in Manual, and the words
    // say what the plot cannot show of Width.
    report.reverb.adds_db = -27.9;
    report.reverb.width = 1.4;
    s = response_source(a, &report, -4.5, 0, 100);
    require(s.gain_db == -4.5 && s.matched_db == -27.9 && s.width == 1.4,
            "Match loudness and Width as they play");
    require(response_source(a, &report, -4.5, 1, 100).matched_db == 0,
            "Match loudness while a Gain mode sets the gain");
    report.reverb = {};
    s = response_source(a, &report, 0, 0, 30);
    require(!s.mix_applies && s.bypass && s.filter_name == "room.cfg" &&
                s.outputs.at(0).speaker == "Front left" && s.response == r.get(),
            "the rest from the report");

    // EDGE-4: what a comparison takes off the filter that plays, and delays
    // it by, is drawn as a speaker's own trim and delay are.
    report = {};
    report.reported_gain_mode = GainMode::set;
    report.comparison.active = true;
    report.comparison.sides[0].letter = 0;
    report.comparison.sides[0].title = "room.cfg";
    report.comparison.sides[0].reduction_db = -1;
    report.comparison.sides[1].letter = report.comparison.sides[1].slot = 1;
    report.comparison.sides[1].title = "hall.wav";
    report.comparison.sides[1].plays = true;
    report.comparison.sides[1].reduction_db = -10;
    report.comparison.sides[1].delay_ms = 5;
    s = response_source(a, &report, -2, 0, 100);
    require(s.gain_db == -2 && s.matched_db == -10 && s.matched_ms == 5, "the comparison's part");
    require(s.playing.level_db == -12 && s.other.level_db == -3, "each filter's level");
    {
        // EDGE-14: in Manual each filter has its own from Match loudness.
        auto matching = report;
        matching.reverb.adds_db = -7;
        matching.comparison.sides[0].loudness_match_db = -20;
        matching.comparison.sides[1].loudness_match_db = -7;
        const auto each = response_source(a, &matching, -2, 0, 100);
        require(each.matched_db == -17 && each.playing.level_db == -19 &&
                    each.other.level_db == -23,
                "each filter's level with Match loudness");
        matching.reported_gain_mode = GainMode::no_clipping;
        matching.comparison.sides[0].total_db = -8;
        const auto automatic =
            response_source(a, &matching, -2, static_cast<double>(GainMode::no_clipping), 100);
        require(automatic.matched_db == -10 && automatic.other.level_db == -8,
                "Match loudness while a Gain mode sets the gain of two filters");
    }
    auto aligned = s;
    aligned.matched_db = aligned.matched_ms = 0;
    aligned.speakers.settings = std::vector<HostOutputSettings>{{.trim_db = -10, .delay_ms = 5}};
    for (const auto view : response_views) {
        if (view == ResponseView::decay) // Of a single sample: none.
            continue;
        ResponseChoices ch;
        ch.view = view;
        const auto matched = response_content(s, ch);
        auto wanted = response_content(aligned, ch);
        for (auto& panel : wanted.panels)
            panel.wide_marks.clear(); // Only a speaker's settings are said on the plot.
        require(matched.panels == wanted.panels && matched.summary == wanted.summary,
                std::string("matched levels and timing: ") + response_view_name(view));
        require(matched.caption == "As each speaker receives it, at the gain it plays at "
                                   "(\u221212.0 dB, with what matches the levels) and the delay "
                                   "that matches the timing." +
                                       std::string(view == ResponseView::routing
                                                       ? ""
                                                       : " Solid: B, hall.wav, which plays. "
                                                         "Dashed: A, room.cfg."),
                matched.caption);
    }
    // The other as it plays: Manual's Gain as the window's control holds it,
    // and its own figure in the other modes.
    require(s.compared && s.playing.name == "B" && s.other.name == "A" && !s.about_playing,
            "the two, and which the words are about");
    require(s.other.level_db == -3 && s.other.delay_ms == 0 && s.playing.level_db == -12,
            "both levels in Manual");
    report.reported_gain_mode = GainMode::no_clipping;
    report.gain_played_db = -7;
    report.comparison.sides[0].total_db = -5.5;
    s = response_source(a, &report, -2, 2, 100);
    require(s.other.level_known && s.other.level_db == -5.5, "the other's own Clip-safe figure");
    report.comparison.sides[0].total_db.reset();
    require(!response_source(a, &report, -2, 2, 100).other.level_known, "one it does not have");
    // What the words are about: the filter beside No filter or the reference,
    // and the version now.
    auto& sides = report.comparison.sides;
    sides[0].none = true;
    require(response_source(a, &report, -2, 0, 100).about_playing, "the filter, not No filter");
    require(response_source(a, &report, -2, 0, 100).other.level_db == 0 ||
                !response_source(a, &report, -2, 0, 100).other.level_known,
            "No filter takes no Gain");
    sides[0].none = false;
    sides[1].reference = true;
    require(!response_source(a, &report, -2, 0, 100).about_playing, "not the reference");
    sides[1].reference = false;
    report.comparison.versions = report.comparison.holds_versions = true;
    sides[0].title = "Before (19:42)";
    sides[1].title = "Now (19:47)";
    s = response_source(a, &report, -2, 0, 100);
    require(s.about_playing && s.playing.name == "Now" && s.other.title == "Before (19:42)",
            "the version now");
    report.comparison = {};
    report.comparison.own_offset_db = -3;
    s = response_source(a, &report, -2, 0, 100);
    require(s.matched_db == -3 && s.matched_ms == 0, "an offset kept from a comparison");
}

// EDGE-20: a speaker's trim, polarity and delay drawn on the analysis read
// as an analysis of the same filter with those in its routes and delays.
void speaker_settings() {
    Configuration plain;
    plain.sample_rate = rate;
    plain.input_channels = 1;
    plain.output_channels = 2;
    // Arrives late enough that the Impulse view's start is not cut short,
    // and echoes, so the phase and the decay are not flat.
    auto noise = decaying_noise(rate, 0.2, 0.1, -400);
    noise.insert(noise.begin(), 480, 0.f);
    plain.paths.push_back({noise, {{0, 1}}, {{0, 1}, {1, 1}}});
    auto routed = plain;
    routed.paths[0].outputs[1].gain =
        static_cast<float>(-std::pow(10.0, -4.5 / 20)); // Trim -4.5 dB, inverted.
    routed.output_delays = {0, 240};                    // 5 ms
    const auto r = analyse_response(plain), wanted = analyse_response(routed);
    auto s = ready(r), as_routed = ready(wanted);
    s.gain_db = as_routed.gain_db = -3;
    s.speakers.settings.emplace(2);
    (*s.speakers.settings)[1] = {"", -4.5, 5, true, false};
    ResponseChoices ch;
    ch.output = 1;
    for (const auto view : {ResponseView::frequency, ResponseView::impulse, ResponseView::phase,
                            ResponseView::decay}) {
        ch.view = view;
        const std::string name = response_view_name(view);
        const auto a = response_content(s, ch), b = response_content(as_routed, ch);
        require(a.summary == b.summary && a.finding == b.finding,
                name + " words: " + a.summary + " / " + b.summary);
        require(a.panels.size() == b.panels.size(), name + " panels");
        for (std::size_t n = 0; n < a.panels.size(); ++n) {
            const auto &pa = a.panels[n], &pb = b.panels[n];
            require(pa.marks.size() == pb.marks.size(), name + " marks");
            for (std::size_t m = 0; m < pa.marks.size(); ++m)
                require(pa.marks[m].text == pb.marks[m].text, pa.marks[m].text);
            for (std::size_t k = 0; k < pa.curves.size(); ++k) {
                const auto &ca = pa.curves[k], &cb = pb.curves[k];
                if (view == ResponseView::decay) { // The points are not at the same frames.
                    require(ca.x.front() == 0 && std::abs(ca.x.back() - cb.x.back()) < 1e-9,
                            "the decay's span");
                    continue;
                }
                require(ca.x == cb.x, name + " points");
                for (std::size_t i = 0; i < ca.y.size(); ++i) {
                    const double apart = ca.y[i] - cb.y[i];
                    // Phase is an angle: 180 and -180 degrees are the same.
                    const double off =
                        view == ResponseView::phase && n == 0 ? std::remainder(apart, 360) : apart;
                    require((std::isnan(ca.y[i]) && std::isnan(cb.y[i])) || std::abs(off) < 2e-3,
                            name + " value " + std::to_string(ca.y[i]) + " for " +
                                std::to_string(cb.y[i]));
                    require(view != ResponseView::phase || n != 0 || !(std::abs(ca.y[i]) > 180),
                            "a phase within its axis");
                }
            }
        }
    }
    // The envelope starts as much later as the delay.
    ch.view = ResponseView::impulse;
    ch.preferences.impulse = ImpulseScale::whole;
    const auto whole = response_content(s, ch).panels.at(0);
    require(whole.curves.back().x.front() == 0.005 && whole.curves.front().x.front() == 0 &&
                whole.x.to >= 0.215,
            "the envelope's delay");
    require(response_content(s, ch).caption ==
                "As each speaker receives it, with its alignment, at the gain it plays at "
                "(\u22123.0 dB).",
            response_content(s, ch).caption);
    // Filter only leaves all of it out, but the names.
    (*s.speakers.settings)[1].name = "Left treble";
    (*s.speakers.settings)[1].muted = true;
    s.speakers.soloed = {1};
    ch.preferences.filter_only = true;
    const auto only = response_content(s, ch);
    auto unset = ready(r);
    unset.outputs[1].speaker = "Left treble";
    const auto as_designed = response_content(unset, ch);
    require(only.legend == as_designed.legend && only.summary == as_designed.summary &&
                only.caption == as_designed.caption && copy_data(only) == copy_data(as_designed),
            "Filter only");
}

// EDGE-2: what a wide plot adds: the other speakers' largest boost and cut, not
// repeating one at the same place, and a line for each speaker with settings.
void wide_marks() {
    Configuration two;
    two.sample_rate = rate;
    two.input_channels = 1;
    two.output_channels = 3;
    two.paths.push_back({{1.f, .5f}, {{0, 1}}, {{0, 1}, {2, 1}}});
    two.paths.push_back({{1.f, -.6f}, {{0, 1}}, {{1, 1}}});
    const auto r = analyse_response(two);
    auto s = ready(r);
    s.outputs = {{"Out 1", "Left", ""}, {"Out 2", "Right", ""}, {"Out 3", "Third", ""}};
    const auto words = [&](std::size_t output, bool only = false) {
        ResponseChoices ch;
        ch.output = output;
        ch.preferences.filter_only = only;
        std::string all;
        const auto content = response_content(s, ch);
        for (const auto& m : content.panels.at(0).wide_marks)
            all += (m.y ? "* " : "- ") + m.text + "\n";
        return all;
    };
    const auto left = words(0), right = words(1);
    require(left == "* Right: largest boost +3.8 dB at 20 kHz\n"
                    "* Right: largest cut \u22122.2 dB at 6.8 kHz\n",
            left);
    require(right.find("* Left: largest ") != std::string::npos &&
                right.find("Third") == std::string::npos,
            "a speaker heard as another, twice: " + right);
    // Settings, in the effective response; one that is not heard has none.
    s.speakers.settings.emplace(3);
    (*s.speakers.settings)[0] = {"", -3, 0, true, false};
    (*s.speakers.settings)[2] = {"", 0, .46, false, false};
    require(words(0).ends_with("- Left: trim \u22123.0 dB, inverted\n- Third: delay 0.46 ms\n"),
            words(0));
    require(words(0, true) == left, "Filter only: " + words(0, true));
    (*s.speakers.settings)[2].muted = true;
    (*s.speakers.settings)[1].muted = true;
    require(words(0) == "- Left: trim \u22123.0 dB, inverted\n", "muted: " + words(0));
    // More than there is room for are counted, and a flat curve has no mark.
    Configuration eight;
    eight.sample_rate = rate;
    eight.input_channels = 1;
    eight.output_channels = 8;
    s = {};
    const auto many = [&] {
        for (std::size_t o = 0; o < 8; ++o)
            eight.paths.push_back({{1.f}, {{0, 1}}, {{o, 1}}});
        return analyse_response(eight);
    }();
    s = ready(many);
    s.speakers.settings.emplace(8);
    for (auto& setting : *s.speakers.settings)
        setting.trim_db = -1;
    const auto lines = words(0);
    require(std::ranges::count(lines, '\n') == 4 && lines.ends_with("- and 5 more\n"), lines);
}

// Where they go: beside their points and in a corner, clear of what is there,
// of each other and of the plot's edge; or nowhere.
void wide_mark_boxes() {
    PlotPanel p;
    p.x.from = p.y.from = 0;
    p.x.to = p.y.to = 100;
    PlotCurve k;
    for (int i = 0; i <= 100; ++i) { // Along the bottom, up at the right.
        k.x.push_back(i);
        k.y.push_back(i < 80 ? 5 : 95);
    }
    p.curves.push_back(k);
    p.wide_marks = {{50, 5., "a"},
                    {50, 20., "b"},
                    {97, 50., "c"},
                    {0, std::nullopt, "d"},
                    {0, std::nullopt, "e"}};
    const PlotBox plot{10, 20, 800, 400}, drawn{420, 360, 200, 20};
    const std::vector<double> widths{100, 100, 100, 60, 90};
    const auto at = wide_mark_places(p, plot, {drawn}, widths, 14, 6);
    require(at.size() == 5 && std::ranges::all_of(at, [](auto& b) { return b.has_value(); }),
            "a place for each");
    for (std::size_t i = 0; i < at.size(); ++i) {
        const auto& a = *at[i];
        const auto apart = [&](const PlotBox& b) {
            return a.left + a.width <= b.left || b.left + b.width <= a.left ||
                   a.top + a.height <= b.top || b.top + b.height <= a.top;
        };
        require(a.left >= 10 && a.left + a.width <= 810 && a.top >= 20 && a.top + a.height <= 420 &&
                    a.width == widths[i] && apart(drawn),
                "place " + std::to_string(i));
        for (std::size_t j = 0; j < i; ++j)
            require(apart(*at[j]), "places " + std::to_string(i) + " and " + std::to_string(j));
    }
    require(at[2]->left + 100 < 10 + 97 * 8, "left of a point near the right edge");
    // The lines one under the other at the bottom right, clear of the curve.
    require(at[3]->left == 714 && at[3]->top == 386 && at[4]->left == 714 && at[4]->top == 400,
            "the corner: " + std::to_string(at[3]->left) + ", " + std::to_string(at[3]->top));
    // A ring over words already there would hide them: that mark is left out.
    p.wide_marks = {{50, 50., "a"}, {52, 52., "b"}};
    const auto close = wide_mark_places(p, plot, {}, {100, 100}, 14, 6);
    require(close[0] && !close[1], "a ring over another's words");
    p.wide_marks = {{50, 5., "a"}, {50, 6., "b"}, {97, 50., "c"}, {0, std::nullopt, "d"}};
    require(!wide_mark_places(p, plot, {plot}, widths, 14, 6)[3] &&
                !wide_mark_places(p, plot, {plot}, widths, 14, 6)[0],
            "nowhere to go");
}

// EDGE-2: a row chosen in Speakers shows with the Input chosen where that
// reaches it, else with the first that does.
void input_that_reaches() {
    Configuration x;
    x.sample_rate = rate;
    x.input_channels = 2;
    x.output_channels = 4;
    x.paths.push_back({{1.f}, {{0, 1}}, {{0, 1}, {2, 1}}});
    x.paths.push_back({{1.f}, {{1, 1}}, {{1, 1}, {2, 1}}});
    const auto r = analyse_response(x);
    const auto s = ready(r);
    require(input_reaching(s, 0, 0) == 0 && input_reaching(s, 1, 0) == 0 &&
                input_reaching(s, 0, 1) == 1 && input_reaching(s, 1, 2) == 1 &&
                input_reaching(s, 0, 2) == 0 && input_reaching(s, 1, 3) == 1 &&
                input_reaching({}, 1, 0) == 1,
            "the input that reaches a speaker");
    // The other way: the speaker an Input chosen shows, for Speakers to take.
    require(output_reached(s, 0, 0) == 0 && output_reached(s, 0, 2) == 2 &&
                output_reached(s, 0, 1) == 0 && output_reached(s, 1, 0) == 1 &&
                output_reached(s, 0, 3) == 3 && output_reached(s, 5, 1) == 1 &&
                output_reached({}, 1, 3) == 3,
            "the speaker an input shows");
}

// EDGE-20: a speaker that is not heard stays drawn, faint and named so.
void silenced_speakers() {
    const auto r = analyse_response(crossover());
    auto s = ready(r);
    s.speakers.settings.emplace(2);
    (*s.speakers.settings)[1] = {"Tweeter", 0, 0, false, true};
    ResponseChoices ch;
    ch.view = ResponseView::frequency;
    ch.output = 1;
    auto c = response_content(s, ch);
    require(c.legend[0].note.empty() && c.legend[1].note == "muted" &&
                c.legend[1].label == "Tweeter",
            "the legend says muted: " + c.legend[1].note);
    const auto& curves = c.panels.at(0).curves;
    require(curves.size() == 2 && curves[1].faint && curves[1].label == "Tweeter (muted)",
            "drawn faint, though selected: " + curves[1].label);
    require(c.finding.headline.starts_with("Tweeter (muted): ") &&
                c.accessible_name.ends_with("Woofer and Tweeter (muted)"),
            c.finding.headline + " / " + c.accessible_name);
    require(std::ranges::none_of(c.panels[0].marks,
                                 [](auto& m) { return m.text.starts_with("Crossover"); }),
            "no crossover with a speaker that is silent");
    // Soloed elsewhere; and a mute outlives a solo of the same speaker.
    s.speakers.soloed = {1};
    c = response_content(s, ch);
    require(c.legend[0].note == "not soloed" && c.legend[1].note == "muted" &&
                c.panels[0].curves[0].label == "Woofer (not soloed)",
            "not soloed: " + c.legend[0].note);
    (*s.speakers.settings)[1].muted = false;
    c = response_content(s, ch);
    require(c.legend[1].note.empty() && !c.panels[0].curves[1].faint, "the one soloed");
    // Ten outputs: a silenced one beyond the eight drawn still says why it
    // is not there.
    Configuration wide{rate, 1, 10, 0, {}, {}, {}};
    wide.paths.push_back({{1.f}, {{0, 1}}, {}});
    for (std::size_t o = 0; o < 10; ++o)
        wide.paths[0].outputs.push_back({o, 1});
    const auto many = analyse_response(wide);
    s = ready(many);
    s.speakers.settings.emplace(10);
    (*s.speakers.settings)[8].muted = (*s.speakers.settings)[2].muted = true;
    ch.output = 0;
    c = response_content(s, ch);
    require(c.panels.at(0).curves.size() == 8 && c.legend[2].note == "muted" &&
                c.legend[8].note == "not drawn: select it to draw it",
            "among ten: " + c.legend[8].note);
}

void impulse_view() {
    Configuration c = mono(rate, std::vector<float>(200, 0));
    c.paths[0].impulse[100] = -0.5f;
    const auto r = analyse_response(c);
    auto s = ready(r);
    ResponseChoices ch;
    ch.view = ResponseView::impulse;
    auto v = response_content(s, ch);
    const auto& p = v.panels.at(0);
    require(p.y.from == -p.y.to && p.y.to >= 0.5, "a symmetric amplitude axis");
    require(p.x.ticks.front().label.ends_with(" ms"), "time in ms");
    require(!p.marks.empty() && p.marks[0].text == "First arrival 2.083 ms", p.marks[0].text);
    require(v.finding.headline.find("negative") != std::string::npos, "the polarity in words");
    ch.preferences.impulse = ImpulseScale::whole;
    v = response_content(s, ch);
    require(v.panels.at(0).y.title == "Level (dB below the peak)", "the envelope in dB");
    // An output that stays silent has no first arrival to mark.
    Configuration half{rate, 1, 2, 0, {}, {}, {}};
    half.paths.push_back({{0.f, 1.f}, {{0, 1}}, {{0, 1}}});
    half.paths.push_back({{0.f, 0.f}, {{0, 1}}, {{1, 1}}});
    const auto silent = analyse_response(half);
    ch.preferences.impulse = ImpulseScale::start;
    ch.output = 1;
    v = response_content(ready(silent), ch);
    require(v.output == 1 && v.finding.headline == "Out 2: silent from this input." &&
                v.panels.at(0).marks.empty(),
            "a silent output has no First arrival: " + v.finding.headline);
}

void phase_view() {
    const auto r = analyse_response(crossover());
    ResponseChoices ch;
    ch.view = ResponseView::phase;
    const auto c = response_content(ready(r), ch);
    require(c.panels.size() == 2 && c.panels[0].y.title == "Phase (degrees)" &&
                c.panels[1].y.title == "Group delay (ms)",
            "phase over group delay");
    require(c.panels[0].y.ticks.front().label == "\u2212180\u00b0", "degrees with minus signs");
    require(!c.note.empty(), "says what phase is relative to");
    stands_whole(c, "phase");
    require(plot_below(c, 35, 15, 20) == words::plot_below && plot_below(c, 34, 15, 20).empty() &&
                plot_below(c, 16, 15, 1) == words::plot_below,
            "where to find the plot, clear of the cue at the edge");
}

void decay_view() {
    const auto r = analyse_response(mono(16000, decaying_noise(16000, 3.0, 1.2, -400)));
    require(default_view(r) == ResponseView::decay, "a long decay opens on Decay");
    require(default_view(analyse_response(mono(rate, {1}))) == ResponseView::frequency,
            "a short filter opens on Frequency");
    auto s = ready(r);
    ResponseChoices ch;
    ch.view = ResponseView::decay;
    auto c = response_content(s, ch);
    require(c.panels.at(0).curves.size() == 1, "the broadband curve alone by default");
    require(c.panels[0].x.ticks.back().label.ends_with(" s"), "seconds for a long decay");
    // Each point is drawn at the frame the analysis took it at.
    const auto& broadband = c.panels[0].curves[0];
    const auto limit = r.pairs.at(0).decay[0].limit_frames;
    require(broadband.x.size() == decay_curve_points, "every point of the curve is drawn");
    for (std::size_t k = 0; k < broadband.x.size(); ++k)
        require(broadband.x[k] == static_cast<double>(decay_curve_frame(k, limit)) / r.sample_rate,
                "decay point " + std::to_string(k) + " is at its own frame");
    require(decay_curve_frame(decay_curve_points - 1, limit) == limit - 1 &&
                decay_curve_frame(1, 1) == 0 && decay_curve_frame(3, 0) == 0 &&
                decay_curve_frame(0, 5, 1) == 0,
            "the last point is the frame before the limit, and no frame is past it");
    require(c.decay_times.size() == decay_bands &&
                c.decay_times[0].starts_with("All frequencies: T30 "),
            "decay times by band: " + c.decay_times[0]);
    require(c.decay_times.back().starts_with("8.0 kHz: above the Nyquist frequency"),
            "a band above Nyquist says so: " + c.decay_times.back());
    ch.preferences.bands = true;
    c = response_content(s, ch);
    require(c.panels[0].curves.size() >= 6, "Show Bands adds the octave bands");
    require(c.panels[0].curves.front().colour == CurveColour::band &&
                c.panels[0].curves.front().label.starts_with("125 Hz"),
            "bands in shades of one colour, labelled");
    require(!c.finding.try_line.empty() && !c.finding.might_mean.empty(), "a Try and a Might mean");
    const auto data = copy_data(c);
    require(data.find("Decay times by band\n") != std::string::npos,
            "Copy Data adds the decay times");
}

void routing_view() {
    Configuration c;
    c.sample_rate = rate;
    c.input_channels = 2;
    c.output_channels = 2;
    c.output_delays = {0, 48};
    c.paths.push_back({{1}, {{0, 1}}, {{0, 1}, {1, -0.5f}}});
    c.paths.push_back({{1}, {{1, 1}}, {{1, 1}}});
    const auto r = analyse_response(c);
    auto s = ready(r);
    ResponseChoices ch;
    ch.view = ResponseView::routing;
    const auto v = response_content(s, ch);
    require(v.routing.rows == std::vector<std::string>{"In 1", "In 2"} &&
                v.routing.columns == std::vector<std::string>{"Woofer", "Out 2"},
            "inputs by outputs");
    require(v.routing.cells[0][0] == "Path 1", "a plain route: " + v.routing.cells[0][0]);
    require(v.routing.cells[0][1] ==
                "Path 1, \u22126.0 dB, inverted; delayed 1.000 ms (48 samples)",
            "gain, sign and delay: " + v.routing.cells[0][1]);
    require(v.routing.cells[1][0].empty(), "an empty cell where nothing routes");
    // The Gain is no route's gain: the table shows the routes as set.
    s.gain_db = -6;
    const auto gained = response_content(s, ch);
    require(gained.routing.cells == v.routing.cells && gained.summary == v.summary,
            "the Gain in the routing: " + gained.routing.cells[0][0]);
    s.gain_db = 0;
    require(v.panels.empty() && v.summary.starts_with("3 pairs from 3 routes:"), "the summary");
    require(copy_data(v).find("\tWoofer\tOut 2\n") != std::string::npos, "Copy Data's header");
    // Two inputs: the input menu, and each input its own outputs.
    ch.view = ResponseView::frequency;
    ch.input = 1;
    const auto f = response_content(s, ch);
    require(f.inputs.size() == 2 && f.input == 1 && f.legend.size() == 1 && f.legend[0].output == 1,
            "In 2 reaches Out 2 only");
    require(f.input_numbers == std::vector<std::size_t>{0, 1}, "the menu's inputs");
}

// A bell of `db` at `hz` (a peaking biquad's response), which starts after
// `delay` frames.
std::vector<float> bell(double hz, double db, std::size_t delay = 0) {
    const double w = 2 * std::numbers::pi * hz / rate, q = 1.5;
    const double g = std::pow(10, db / 40), alpha = std::sin(w) / (2 * q);
    const double b0 = 1 + alpha * g, b1 = -2 * std::cos(w), b2 = 1 - alpha * g;
    const double a0 = 1 + alpha / g, a1 = b1, a2 = 1 - alpha / g;
    std::vector<float> taps(16384);
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    for (std::size_t n = delay; n < taps.size(); ++n) {
        const double x = n == delay ? 1 : 0;
        const double y = (b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2) / a0;
        x2 = std::exchange(x1, x);
        y2 = std::exchange(y1, y);
        taps[n] = static_cast<float>(y);
    }
    return taps;
}

// Two filters on two speakers, and the version before: the left's bass is
// 4 dB louder there, and it plays 24 frames later.
struct Versions {
    FilterResponse now, before;
    Versions() {
        const auto stereo = [](std::vector<float> left, std::vector<float> right) {
            Configuration c;
            c.sample_rate = rate;
            c.input_channels = 1;
            c.output_channels = 2;
            c.paths.push_back({std::move(left), {{0, 1}}, {{0, 1}}});
            c.paths.push_back({std::move(right), {{0, 1}}, {{1, 1}}});
            return c;
        };
        now = analyse_response(stereo({1}, {1}));
        before = analyse_response(stereo(bell(63, 4, 24), {1}));
    }
    // With Now playing, or Before.
    ResponseSource source(bool now_plays = true) const {
        auto s = ready(now_plays ? now : before);
        s.outputs = {{"Out 1", "Left", ""}, {"Out 2", "Right", ""}};
        s.compared = true;
        s.about_playing = now_plays;
        s.other_response = now_plays ? &before : &now;
        s.playing = {.name = "Now", .title = "Now (19:47)"};
        s.other = {.name = "Before", .title = "Before (19:42)"};
        if (!now_plays)
            std::swap(s.playing, s.other);
        return s;
    }
};

// EDGE-4 with EDGE-2: every view draws both filters, and says how they differ
// in the same words whichever plays.
void compared_frequency() {
    const Versions v;
    ResponseChoices ch;
    const auto c = response_content(v.source(), ch);
    require(c.compared && c.panels.size() == 2, "the plot and the difference under it");
    const auto& curves = c.panels[0].curves;
    std::string drawn;
    for (const auto& k : curves)
        drawn += k.label + (k.dash == LineDash::solid ? " solid" : " dashed") +
                 (k.named ? "" : " unnamed") + (k.faint ? " faint" : "") + "; ";
    require(drawn == "Right, Before dashed unnamed faint; Right, Now solid faint; "
                     "Left, Before dashed; Left, Now solid; ",
            drawn);
    require(curves[2].colour == curves[3].colour && curves[2].width < curves[3].width &&
                curves[2].output == curves[3].output,
            "one colour a speaker, the one that plays heavier");
    require(std::ranges::all_of(c.legend, [](auto& e) { return e.dash == LineDash::solid; }),
            "the legend's lines are the playing filter's");
    const auto& strip = c.panels[1];
    require(strip.y.from == -6 && strip.y.to == 6 && strip.curves.size() == 1 &&
                strip.curves[0].colour == CurveColour::text && strip.x == c.panels[0].x,
            "a strip of 6 dB either way under the same frequencies");
    require(strip.y.title == "Difference (dB, Now \u2212 Before)", strip.y.title);
    const auto& d = strip.curves[0];
    const auto lowest = std::ranges::min_element(d.y) - d.y.begin();
    const auto at = d.x[static_cast<std::size_t>(lowest)];
    require(std::abs(d.y[static_cast<std::size_t>(lowest)] + 4) < 0.1 && at > 58 && at < 68,
            "the difference at the bell: " + std::to_string(at));
    const auto& headline = c.finding.headline;
    require(headline.starts_with("Left: Now is 3.9 dB quieter than Before at 6") &&
                headline.find(" Hz, and within ") != std::string::npos &&
                headline.find(" dB of it above ") != std::string::npos,
            headline);
    require(c.panels[0].marks.size() == 1 &&
                c.panels[0].marks[0].text.starts_with("Now is 3.9 dB quieter at 6"),
            "the mark: " + c.panels[0].marks.at(0).text);
    require(c.finding.try_line.starts_with("Switch between Now and Before during music with "
                                           "plenty of sound near 6"),
            c.finding.try_line);
    require(c.finding.more_title == "More about this difference" &&
                c.finding.more.at(0).starts_with("Left, Now: ") &&
                c.finding.more.at(1).starts_with("Left, Before: "),
            "each one's own figures behind More: " + c.finding.more.at(0));
    const auto has = [](const ResponseContent& in, const std::string& line) {
        return std::ranges::find(in.finding.more, line) != in.finding.more.end();
    };
    require(has(c, "Left: Now arrives 0.500 ms earlier than Before.") &&
                has(c, "Right: Now is as loud as Before at every frequency."),
            "the other views and speakers: " + c.summary);
    require(c.accessible_name == "Frequency response, In 1 to Left and Right, Now compared with "
                                 "Before",
            c.accessible_name);
    require(c.caption.ends_with(" Solid: Now (19:47), which plays. Dashed: Before (19:42)."),
            c.caption);
    require(c.heard.empty(), "no more words in the first view: " + c.heard);

    // A switch: the words, the sign and the axes stay; solid changes hands.
    const auto swapped = response_content(v.source(false), ch);
    require(swapped.finding.headline == headline && swapped.panels[1] == strip &&
                swapped.panels[0].y == c.panels[0].y,
            "after a switch: " + swapped.finding.headline);
    require(swapped.panels[0].curves.back().label == "Left, Before" &&
                swapped.panels[0].curves.back().dash == LineDash::solid,
            "Before now solid and on top");

    // Two low-passes apart only at the top, where both are quiet.
    const auto low_pass = [](float top) {
        return analyse_response(mono(48000, {(1 + top) / 16, (1 - top) / 4, (1 + top) * 3 / 8,
                                             (1 - top) / 4, (1 + top) / 16}));
    };
    const auto steep = low_pass(0), held = low_pass(.01f);
    auto quiet = ready(steep);
    quiet.compared = true;
    quiet.other_response = &held;
    const auto meaning = response_content(quiet, ch).finding.might_mean;
    require(meaning.starts_with("Where they are loudest the two are within about 1 dB"), meaning);
    quiet.other_response = &steep;
    const auto same = response_content(quiet, ch).finding;
    require(same.headline.ends_with(" at every frequency.") &&
                same.might_mean.find("oudest") == std::string::npos,
            same.headline + same.might_mean);

    // The cursor names both and the difference, and Copy Data has them.
    const auto cursor = cursor_text(c, 63);
    require(cursor.starts_with("Cursor at 63.0 Hz: Left, Now ") &&
                cursor.find(" \u00b7 Left, Before +3.9 dB \u00b7 Difference "
                            "\u22123.9 dB \u00b7 Right, Now ") != std::string::npos &&
                cursor.find("Right, Before") == std::string::npos,
            cursor);
    const auto data = copy_data(c);
    require(data.find("\tRight, Before Level (dB, relative to the input)") != std::string::npos &&
                data.find("\tDifference (dB, Now \u2212 Before)\n") != std::string::npos,
            data.substr(0, 600));

    require(least_plot_height(c) == least_difference_plot, "room for the strip in a short window");
    // Without the strip the plot has the room.
    ch.preferences.difference = false;
    const auto plain = response_content(v.source(), ch);
    require(plain.panels.size() == 1 && plain.panels[0].share == 1 &&
                plain.finding.headline == headline,
            "Show Difference off");
    require(least_plot_height(plain) == least_plot, "and gives up height as it does alone");
    stands_whole(c, "a difference");
    stands_whole(plain, "one panel");
    ch.preferences.difference = true;
    const auto menu = plot_menu(c, ch.preferences);
    const auto item = std::ranges::find(menu, PlotOption::difference, &PlotMenuItem::option);
    require(item != menu.end() && item->ticked && item->enabled, "Show Difference applies");

    // Each at the level it plays at, unless the plot shows the filters only.
    auto s = v.source();
    s.gain_db = -3;
    s.other.level_db = -9;
    const auto levels = response_content(s, ch);
    require(levels.finding.headline.starts_with("Left: Now is 6.0 dB louder than Before at") &&
                levels.panels[1].y.to == 6,
            levels.finding.headline);
    ch.preferences.filter_only = true;
    require(response_content(s, ch).finding.headline == headline, "Filter only");
    ch.preferences.filter_only = false;
    s.other.level_known = false;
    require(response_content(s, ch).finding.headline == headline &&
                response_content(s, ch).caption.starts_with("The filter as designed: waiting"),
            "neither level counts until both are known");
}

// The other filter still being analysed, or not analysed for a reason: the
// strip keeps its place and the words are the playing filter's own.
void compared_with_one_to_come() {
    const Versions v;
    ResponseChoices ch;
    auto s = v.source();
    s.other_response = nullptr;
    const auto c = response_content(s, ch);
    require(c.panels.size() == 2 && c.panels[1].curves.empty() &&
                c.panels[0].share == response_content(v.source(), ch).panels[0].share,
            "the strip has its place before the difference is known");
    require(c.panels[0].curves.back().dash == LineDash::solid &&
                c.panels[0].curves.back().label == "Left, Now",
            "the curves already as they will be");
    require(c.finding.headline.starts_with("Left, Now: ") &&
                c.finding.more_title == "More about this difference",
            c.finding.headline);
    s.other_failure = "Convolver ran out of memory analysing this filter. It still plays.";
    const auto failed = response_content(s, ch);
    require(failed.heard.starts_with("Before is not drawn: Convolver ran out of memory"),
            failed.heard);
    // At another rate the two have no frequencies in common.
    s = v.source();
    const auto slower = analyse_response(mono(16000, {1}));
    s.other_response = &slower;
    const auto at_another = response_content(s, ch);
    require(at_another.panels[0].curves.size() == 2 &&
                at_another.heard == "Before is not drawn: it was made for 16000 Hz." &&
                at_another.caption.find("Dashed") == std::string::npos &&
                c.caption.find(" Dashed: ") != std::string::npos,
            "another rate is not drawn: " + at_another.heard + " / " + at_another.caption);
}

void compared_views() {
    const Versions v;
    ResponseChoices ch;
    ch.view = ResponseView::impulse;
    auto c = response_content(v.source(), ch);
    require(c.panels.at(0).curves.size() == 4 &&
                c.finding.headline == "Left: Now arrives 0.500 ms earlier than Before.",
            c.finding.headline);
    // Match timing delays the earlier one: they arrive together, and the
    // whole view's envelopes start there.
    auto s = v.source();
    s.matched_ms = s.playing.delay_ms = 0.5;
    require(response_content(s, ch).finding.headline ==
                "Left: Now and Before arrive at the same moment.",
            response_content(s, ch).finding.headline);
    s.other.delay_ms = 2;
    ch.preferences.impulse = ImpulseScale::whole;
    c = response_content(s, ch);
    require(c.panels[0].curves.at(3).x.front() == 0.0005 &&
                c.panels[0].curves.at(2).x.front() == 0.002,
            "each from its own delay");
    ch.view = ResponseView::phase;
    c = response_content(v.source(), ch);
    require(c.panels.size() == 2 && c.panels[0].curves.size() == 4 &&
                c.panels[1].curves.size() == 4 &&
                c.finding.headline.starts_with("Left: Apart from when they arrive, Now delays "),
            c.finding.headline);
    ch.output = 1;
    require(response_content(v.source(), ch).finding.headline ==
                "Right: Apart from when they arrive, Now delays every frequency as Before does.",
            response_content(v.source(), ch).finding.headline);

    // Two reverbs.
    const auto now = analyse_response(mono(16000, decaying_noise(16000, 3.0, 1.2, -400)));
    const auto before = analyse_response(mono(16000, decaying_noise(16000, 3.0, 0.8, -400)));
    s = v.source();
    s.response = &now;
    s.other_response = &before;
    s.outputs = {{"Out 1", "", ""}};
    ch = {};
    ch.view = ResponseView::decay;
    c = response_content(s, ch);
    require(c.panels.at(0).curves.size() == 2 &&
                c.finding.headline ==
                    "Out 1: Now fades by 60 dB in 1.2 s. Before fades by 60 dB in 0.80 s.",
            c.finding.headline);
    require(c.decay_times.at(0).starts_with("All frequencies, Now: T30 ") &&
                c.decay_times.at(1).starts_with("All frequencies, Before: T30 ") &&
                c.decay_times.back() == "8.0 kHz: above the Nyquist frequency.",
            "the decay times of both: " + c.decay_times.at(1));
    ch.preferences.bands = true;
    c = response_content(s, ch);
    require(c.panels[0].curves.front().label == "Out 1, Before" &&
                c.panels[0].curves.back().label == "Out 1, Now, all frequencies" &&
                std::ranges::count(c.panels[0].curves, LineDash::dashed, &PlotCurve::dash) == 1,
            "the bands of the one that plays, and the other's whole decay");
    ch.view = ResponseView::phase;
    require(response_content(s, ch).finding.headline.starts_with("Out 1: A decay longer than"),
            "phase of two reverbs");

    // A speaker that only one of them reaches.
    const auto one = analyse_response(mono(rate, {1}));
    s = v.source();
    s.other_response = &one;
    ch = {};
    ch.output = 1;
    c = response_content(s, ch);
    require(c.finding.headline == "Right: Before plays nothing here from this input." &&
                c.panels.at(1).curves.empty(),
            c.finding.headline);
    std::swap(s.response, s.other_response);
    std::swap(s.playing, s.other);
    c = response_content(s, ch);
    require(c.output == 0 && c.finding.more.back() ==
                                 "From this input Now also plays at Right, where Before plays "
                                 "nothing.",
            c.finding.more.back());
}

void compared_routing() {
    const auto two = [](float gain, std::vector<float> taps, bool crossed) {
        Configuration c;
        c.sample_rate = rate;
        c.input_channels = c.output_channels = 2;
        c.paths.push_back({{1}, {{0, 1}}, {{0, gain}}});
        c.paths.push_back({std::move(taps), {{1, 1}}, {{1, 1}}});
        if (crossed)
            c.paths.push_back({{1}, {{1, 1}}, {{0, 1}}});
        return analyse_response(c);
    };
    const auto now = two(0.5f, {1}, false), before = two(1, {1, 0.5f}, true);
    const Versions v;
    auto s = v.source();
    s.response = &now;
    s.other_response = &before;
    ResponseChoices ch;
    ch.view = ResponseView::routing;
    auto c = response_content(s, ch);
    require(c.routing.cells ==
                std::vector<std::vector<std::string>>{{"\u2260 Path 1, \u22126.0 dB", ""},
                                                      {"\u2260 Not routed", "\u2260 Path 2"}},
            "a gain, a route and an impulse response that differ: " + c.routing.cells[1][0]);
    require(c.heard == "\u2260 marks the routes where Now and Before differ.", c.heard);
    require(c.summary.starts_with("Where Now and Before differ:\n"
                                  "In 1 to Out 1: Now path 1, \u22126.0 dB; Before path 1\n"
                                  "In 2 to Out 1: Now not routed; Before path 3\n"
                                  "In 2 to Out 2: another impulse response, path 2\n"
                                  "Now, 2 pairs from 2 routes:"),
            c.summary);
    s.other_response = &now;
    c = response_content(s, ch);
    require(c.heard == "Now and Before have the same routes and impulse responses." &&
                c.routing.cells[1][1] == "Path 2",
            c.heard);

    // The same sound 10 ms later, in a file as long.
    const auto after = [&](int milliseconds) {
        std::vector<float> taps(8192);
        taps[static_cast<std::size_t>(rate / 1000 * milliseconds)] = 0.5f;
        return two(1, std::move(taps), false);
    };
    const auto early = after(10), late = after(20);
    s.response = &late;
    s.other_response = &early;
    c = response_content(s, ch);
    require(c.routing.cells[0][0] == "Path 1" && c.routing.cells[1][1] == "\u2260 Path 2" &&
                c.summary.starts_with("Where Now and Before differ:\n"
                                      "In 2 to Out 2: another impulse response, path 2\n"),
            "an impulse response that starts later: " + c.heard);

    // A quieter sound between two equal ones, moved: the same length, level,
    // start and magnitude, since each is the other backwards.
    const auto between = [&](int milliseconds) {
        std::vector<float> taps(static_cast<std::size_t>(rate / 1000 * 300 + 1));
        taps.front() = taps.back() = 0.5f;
        taps[static_cast<std::size_t>(rate / 1000 * milliseconds)] = 0.25f;
        return two(1, std::move(taps), false);
    };
    const auto sooner = between(100), later = between(200);
    s.response = &later;
    s.other_response = &sooner;
    c = response_content(s, ch);
    require(c.routing.cells[1][1] == "\u2260 Path 2", "a sound moved long after the first");

    // More pairs than are analysed: nothing is said of the rest.
    const auto matrix = [](std::size_t first_input, float last_tap) {
        Configuration m;
        m.sample_rate = rate;
        m.input_channels = m.output_channels = 9;
        for (std::size_t in = first_input; in < 9; ++in) {
            m.paths.push_back({{in == 8 ? last_tap : 1}, {{in, 1}}, {}});
            for (std::size_t out = 0; out < 9; ++out)
                m.paths.back().outputs.push_back({out, 1});
        }
        return analyse_response(m);
    };
    const auto whole = matrix(0, 1), last_differs = matrix(0, 0.5f), no_first = matrix(1, 1);
    s.response = &whole;
    s.other_response = &last_differs;
    c = response_content(s, ch);
    require(
        c.heard.ends_with("Now and Before have the same routes and impulse responses in the pairs "
                          "analysed; the others are not compared."),
        c.heard);
    s.other_response = &no_first;
    c = response_content(s, ch);
    require(c.heard.ends_with("\u2260 marks the routes where Now and Before differ in the pairs "
                              "analysed; the others are not compared.") &&
                c.routing.cells[0][8] == "\u2260 Path 1" && c.routing.cells[7][0] == "Path 8" &&
                c.routing.cells[7][1].empty() && c.routing.cells[8][0].empty(),
            "pairs only one analysis reached: " + c.heard + c.routing.cells[7][1]);
}

// The words and the figures behind them, on levels written out by hand.
void level_differences() {
    std::vector<double> centres;
    std::vector<std::size_t> cells;
    for (std::size_t i = 0; i < 480; ++i) { // Ten octaves from 20 Hz.
        centres.push_back(20 * std::pow(2, static_cast<double>(i) / 48));
        cells.push_back(i);
    }
    const ComparedNames names{"A", "B"};
    std::vector<double> a(480, 0), b(480, 0);
    const auto words = [&] {
        return level_words(names, level_difference(a, b, cells), centres, cells);
    };
    require(words() == "A is as loud as B at every frequency.", words());
    a[100] = 0.21;
    require(words() == "A is within 0.3 dB of B at every frequency.", words());
    for (std::size_t i = 0; i < 96; ++i) // Below 80 Hz.
        a[i] = 3;
    require(words() == "A is 3.0 dB louder than B at 20.0 Hz, and within 0.3 dB of it above 80.0 "
                       "Hz.",
            words());
    std::ranges::reverse(a);
    require(words().find("within 0.3 dB of it below ") != std::string::npos, words());
    // The foot of a slope, 30 dB down: apart by 9 dB, and little of it heard.
    a.assign(480, 0);
    b.assign(480, 0);
    for (std::size_t i = 300; i < 480; ++i) {
        a[i] = -30;
        b[i] = -39;
    }
    // The same where they are loud, or as near as two real filters come.
    for (const double hair : {0., -0.001, 0.04}) {
        a[100] = hair;
        require(words() == "A is as loud as B, except where both are more than 20 dB below the "
                           "loudest frequency.",
                words());
    }
    a[100] = 2;
    auto d = level_difference(a, b, cells);
    require(d.largest == 100u && d.weight == 2 && d.db[400] == 9, "a slope's foot counts less");
    // One of them silent there, and both more than 40 dB down.
    constexpr double silent = -std::numeric_limits<double>::infinity();
    a.assign(480, silent);
    b.assign(480, silent);
    require(words() == "A and B have no level to compare here.", words());
    a[10] = 0;
    b[11] = -50;
    d = level_difference(a, b, cells);
    require(d.largest == 10u && d.weight == 20 && std::isnan(d.db[11]), "a silent one");
}

void cursor_and_data() {
    const auto r = analyse_response(crossover());
    ResponseChoices ch;
    ch.view = ResponseView::frequency;
    const auto c = response_content(ready(r), ch);
    const double x = cursor_step(c, 1000, 0);
    const auto text = cursor_text(c, x);
    require(text.starts_with("Cursor at ") && text.find("Woofer ") != std::string::npos &&
                text.find("Out 2 ") != std::string::npos,
            text);
    require(cursor_step(c, x, 1) > x && cursor_step(c, x, -1) < x, "one cell each way");
    // A decay shorter than its curve has points draws several at one frame.
    const auto brief = analyse_response(mono(48000, {1, .5f, .25f}));
    ch.view = ResponseView::decay;
    const auto fade = response_content(ready(brief), ch);
    const auto& points = fade.panels.at(0).curves.back().x;
    require(points.back() == 2. / 48000, "three frames");
    for (const auto& [from, key, to] :
         {std::tuple(0, CursorKey::right, 1), std::tuple(1, CursorKey::right, 2),
          std::tuple(2, CursorKey::left, 1), std::tuple(1, CursorKey::left, 0)})
        require(cursor_key(fade, from / 48000., key, false) == to / 48000.,
                "an arrow key from frame " + std::to_string(from));
    // A pair that is silent has no bands at all.
    const auto none = response_content(ready(analyse_response(mono(48000, {0, 0}))), ch);
    require(std::ranges::all_of(none.decay_times,
                                [](const auto& line) { return line.ends_with(": silent."); }),
            "a silent pair's decay times: " + none.decay_times.front());
    // Two compared, one of them silent: each line says whose it is.
    const auto nothing = analyse_response(mono(48000, {0, 0}));
    for (const bool now_silent : {false, true}) {
        auto s = ready(now_silent ? nothing : brief);
        s.other_response = now_silent ? &brief : &nothing;
        s.compared = true;
        s.playing.name = "Now";
        s.other.name = "Before";
        const auto lines = response_content(s, ch).decay_times;
        const std::string now = lines.at(0), before = lines.at(1);
        const auto& [quiet, heard] = now_silent ? std::tie(now, before) : std::tie(before, now);
        require(now.starts_with("All frequencies, Now:") &&
                    before.starts_with("All frequencies, Before:") &&
                    quiet.ends_with(": silent.") && heard.find("silent") == std::string::npos,
                now + " / " + before);
    }
    ch.view = ResponseView::frequency;
    require(cursor_step(c, 0, -5) == c.panels[0].curves.back().x.front(), "held to the ends");
    const auto data = copy_data(c);
    require(data.starts_with(c.caption + "\nFrequency (Hz)\t"), "Copy Data names the mode first");
    require(std::ranges::count(data, '\n') > 300, "a row a cell");

    // A curve has no value outside its own span: Out 2 arrives 20 ms
    // after Out 1, so at 0 ms its readout and its Copy Data cell are blank.
    Configuration late;
    late.sample_rate = rate;
    late.input_channels = 1;
    late.output_channels = 2;
    late.paths.push_back({{1}, {{0, 1}}, {{0, 1}}});
    std::vector<float> delayed(rate / 50 + 1);
    delayed.back() = 1;
    late.paths.push_back({delayed, {{0, 1}}, {{1, 1}}});
    const auto lr = analyse_response(late);
    ch.view = ResponseView::impulse;
    const auto li = response_content(ready(lr), ch);
    const auto& first = li.panels[0].curves;
    const auto out2 =
        std::ranges::find_if(first, [](const PlotCurve& k) { return k.output == 1u; });
    require(out2 != first.end() && out2->x.front() > 0.01, "Out 2's curve starts late");
    const auto at_start = cursor_text(li, first.back().x.front());
    require(out2->x.front() <= first.back().x.front() ||
                at_start.find("Out 2 none") != std::string::npos,
            "before its curve: " + at_start);
}

// The windows smooth as the summaries do: 1/6 octave is the summaries' own
// smoothing (power_smoothed with 4 cells each side).
void shared_smoothing() {
    const auto r = analyse_response(crossover());
    ResponseChoices ch;
    ch.view = ResponseView::frequency;
    ch.preferences.smoothing = Smoothing::sixth;
    const auto c = response_content(ready(r), ch);
    const auto& pair = r.pairs.front();
    const auto expected = power_smoothed(pair.magnitude_db, 4);
    const auto centres = cell_centres(r.cell_edges_hz);
    const auto& k = *std::ranges::find_if(
        c.panels[0].curves, [&](const PlotCurve& p) { return p.output == pair.output; });
    for (std::size_t i = 0; i < k.x.size(); i += 37) {
        const auto cell = static_cast<std::size_t>(
            std::ranges::min_element(centres, {}, [&](double f) { return std::abs(f - k.x[i]); }) -
            centres.begin());
        require(std::abs(k.y[i] - expected[cell]) < 1e-9,
                "the window's 1/6 octave at " + std::to_string(k.x[i]) + " Hz");
    }
}

// PLUG-122 (jrp's review of 24 December 2026): the finding reads the levels
// at the smoothing the plot shows, so its figures are the curve's and its
// marks'; the standard 1/6-octave reading stays behind More.
void finding_follows_smoothing() {
    const auto r = analyse_response(crossover());
    ResponseChoices ch;
    ch.view = ResponseView::frequency;
    ch.output = 1;
    const auto standard = response_content(ready(r), ch);
    require(standard.finding.headline.ends_with("(1/6-octave smoothing)."),
            "1/6 octave by default: " + standard.finding.headline);
    require(std::ranges::none_of(standard.finding.more,
                                 [](const std::string& m) {
                                     return m.find("standard smoothing") != std::string::npos;
                                 }),
            "at 1/6 octave, no second reading");
    ch.preferences.smoothing = Smoothing::none;
    const auto raw = response_content(ready(r), ch);
    const auto& pair = *std::ranges::find_if(
        r.pairs, [](const PairResponse& p) { return p.input == 0 && p.output == 1; });
    const auto words = response_summaries(r, {0, "no smoothing"})
                           .at(static_cast<std::size_t>(&pair - r.pairs.data()))
                           .frequency;
    // The window writes minus signs where the command line writes hyphens.
    auto rest = words.substr(words.find(": ") + 2);
    for (std::size_t at = 0; (at = rest.find('-', at)) != std::string::npos;)
        rest.replace(at, 1, "\u2212");
    require(raw.finding.headline != standard.finding.headline,
            "the crossover reads differently with no smoothing, so this case tests something");
    require(raw.finding.headline == "Out 2: " + rest &&
                raw.finding.headline.ends_with("(no smoothing)."),
            "the finding at the plot's smoothing: " + raw.finding.headline);
    require(!raw.finding.more.empty() &&
                raw.finding.more.front().starts_with("Out 2 at the standard smoothing: ") &&
                raw.finding.more.front().ends_with("(1/6-octave smoothing)."),
            "the standard reading first behind More: " +
                (raw.finding.more.empty() ? std::string() : raw.finding.more.front()));
    // The Measured lines follow the plot too.
    require(raw.summary.find("(no smoothing).") != std::string::npos &&
                raw.summary.find("1/6-octave") == std::string::npos,
            "the summary at the plot's smoothing: " + raw.summary);
}

// What both windows lay out alike: the end labels, a click on a curve and
// the keyboard cursor.
void window_layout() {
    // Apart and in order, as near their curves as the room allows.
    auto at = spread_labels({50, 52, 10, 200}, 14, 0, 100);
    require(at[2] == 10 && at[0] == 50 && at[1] == 64 && at[3] == 100, "spread");
    at = spread_labels({95, 96, 97}, 14, 0, 100);
    require(at[2] == 100 && at[1] == 86 && at[0] == 72, "pushed up from the bottom");
    at = spread_labels({0, 0, 0}, 60, 0, 100);
    require(at[0] == 0 && at[1] >= 0 && at[2] >= at[1], "a crowd starts at the top");
    // PLUG-110: the labels under an axis, at 560 wide on macOS (10 kHz and
    // 20 kHz 46 apart, each about 33 wide), then with less room at the end.
    using Places = std::vector<std::optional<double>>;
    require(axis_label_places({0, 409, 455}, {28, 33, 33}, 4, -4, 480) == Places{-4, 392.5, 438.5},
            "every axis label has room");
    require(axis_label_places({0, 409, 455}, {28, 33, 33}, 4, -4, 459) == Places{-4, {}, 426},
            "an axis label that would touch the last is left out");
    require(axis_label_places({}, {}, 4, 0, 100).empty(), "no axis labels");
    // PLUG-134: the labels beside a panel, thinned evenly where they would touch.
    PlotAxis level;
    level.from = -9;
    level.to = 3;
    for (const double v : {-9., -6., -3., 0., 3.})
        level.ticks.push_back({v, std::to_string(v), v == 0});
    using Shown = std::vector<bool>;
    require(level_labels(level, 52, 13) == Shown{true, true, true, true, true}, "all fit");
    require(level_labels(level, 51, 13) == Shown{false, true, false, true, false},
            "every second, 0 dB among them");
    require(level_labels(level, 20, 13) == Shown{true, false, false, true, false}, "every third");
    require(level_labels(level, 1, 13) == Shown{false, false, false, true, false}, "0 dB alone");
    level.ticks[3].heavy = false;
    level.ticks[1].label.clear(); // As level_axis() leaves some.
    require(level_labels(level, 40, 13) == Shown{true, false, false, true, false},
            "from the lowest, a line without a label left out");
    require(level_labels({}, 40, 13).empty(), "no lines");
    require(level_labels(level, 0, 13) == Shown{true, false, false, false, false} &&
                level_labels(level, -6, 13) == Shown{true, false, false, false, false},
            "one where there is no height");
    // PLUG-132: a name keeps its own width where a quarter of the plot, or
    // 110 points, has room for it.
    require(end_label_room(48, 520) == 48, "a short name takes more than its width");
    require(end_label_room(150, 400) == 110, "a small plot gives a long name too much");
    require(end_label_room(150, 520) == 130, "a long name at the least window");
    require(end_label_room(150, 1200) == 150, "a wide plot cuts a long name");
    // A click near a speaker's curve selects it; far from any, nothing.
    const auto r = analyse_response(crossover());
    ResponseChoices ch;
    ch.view = ResponseView::frequency;
    const auto c = response_content(ready(r), ch);
    const auto& panel = c.panels[0];
    const auto& woofer =
        *std::ranges::find(panel.curves, std::optional<std::size_t>(0), &PlotCurve::output);
    const double y100 = panel.y.fraction(woofer.y[static_cast<std::size_t>(
        std::ranges::lower_bound(woofer.x, 100.0) - woofer.x.begin())]);
    require(curve_at(panel, 100, y100, 0.03) == std::optional<std::size_t>(0), "the woofer");
    require(!curve_at(panel, 100, y100 - 0.5, 0.03), "nothing there");
    // Home and End, and Shift for ten.
    const double x = cursor_step(c, 1000, 0);
    require(cursor_key(c, x, CursorKey::home, false) == panel.curves.back().x.front() &&
                cursor_key(c, x, CursorKey::end, false) == panel.curves.back().x.back(),
            "the ends");
    require(cursor_key(c, x, CursorKey::right, true) == cursor_step(c, x, 10), "ten steps");
}

void bass_advisory() {
    // A peak of about +10 dB at 30 Hz: a resonator with a 30 Hz pole pair.
    std::vector<float> taps(48000);
    const double w = 2 * std::numbers::pi * 30 / rate, radius = 0.9995;
    double y1 = 0, y2 = 0;
    for (std::size_t n = 0; n < taps.size(); ++n) {
        const double x = n == 0 ? 1 : 0;
        const double y = x + 2 * radius * std::cos(w) * y1 - radius * radius * y2;
        y2 = y1;
        y1 = y;
        taps[n] = static_cast<float>(y * 0.002);
    }
    const auto r = analyse_response(mono(rate, taps));
    auto s = ready(r);
    s.gain_db = -20; // Played well down: the advisory is about the filter's own boost.
    ResponseChoices ch;
    ch.view = ResponseView::frequency;
    const auto c = response_content(s, ch);
    require(c.finding.advisory.starts_with("Woofer boosts ") &&
                c.finding.advisory.ends_with(" above its level between 200 Hz and 2 kHz, which "
                                             "asks much more of the woofers and amplifier there."),
            "the advisory: " + c.finding.advisory);
    require(response_content(ready(analyse_response(mono(rate, {1}))), ch).finding.advisory.empty(),
            "none for a flat filter");
    require(response_content(ready(analyse_response(mono(rate, {4}))), ch).finding.advisory.empty(),
            "none for a filter 12 dB louder everywhere");
}

// PLUG-111: Plot options' menu holds the same items in every view,
// greyed where they do not apply, Smoothing named with its choice, which
// the Frequency view's note also gives.
void plot_options_menu() {
    const auto r = analyse_response(crossover());
    const auto s = ready(r);
    ResponseChoices ch;
    const auto items = [&](ResponseView view) {
        ch.view = view;
        return plot_menu(response_content(s, ch), ch.preferences);
    };
    const auto enabled = [](const std::vector<PlotMenuItem>& m) {
        std::string e;
        for (const auto& i : m)
            e += i.enabled ? '1' : '0';
        return e;
    };
    auto f = items(ResponseView::frequency);
    require(f.size() == 6 && f[0].option == PlotOption::shows &&
                f[1].option == PlotOption::smoothing && f[2].option == PlotOption::cursor &&
                f[3].option == PlotOption::difference && f[4].option == PlotOption::paths &&
                f[5].option == PlotOption::copy,
            "the six items, in order");
    require(f[0].title == "Plot shows: Effective response" &&
                f[1].title == "Smoothing: 1/6 octave" && f[2].title == "Show Cursor" &&
                f[3].title == "Show Difference" && f[4].title == "Show Paths" &&
                f[5].title == "Copy Data",
            "their titles: " + f[0].title + ", " + f[1].title);
    require(enabled(f) == "111001", "Frequency, one path a pair: " + enabled(f));
    require(!f[2].ticked && f[3].ticked && !f[4].ticked, "Show Difference alone ticked");
    require(response_content(s, ch).note == "Smoothing: 1/6 octave.",
            "the plot says its smoothing: " + response_content(s, ch).note);
    ch.preferences.smoothing = Smoothing::none;
    ch.preferences.cursor = true;
    ch.preferences.filter_only = true;
    f = items(ResponseView::frequency);
    require(f[0].title == "Plot shows: Filter only" && f[1].title == "Smoothing: None" &&
                f[2].ticked,
            "the choices in the titles, and ticks");
    ch.preferences.filter_only = false;
    require(response_content(s, ch).note == "Smoothing: None.", response_content(s, ch).note);
    for (const auto& [view, wanted] :
         {std::pair{ResponseView::impulse, "101001"}, std::pair{ResponseView::phase, "101001"},
          std::pair{ResponseView::decay, "101001"}, std::pair{ResponseView::routing, "000001"}}) {
        const auto m = items(view);
        require(m.size() == 6 && enabled(m) == wanted,
                std::string(response_view_name(view)) + ": " + enabled(m));
        require(response_content(s, ch).note.find("Smoothing") == std::string::npos,
                "only Frequency names its smoothing");
    }
    require(plot_options_shown(response_content(s, ch)), "shown beside the Routing table");
    // Several paths to a speaker: Show Paths applies.
    Configuration two = mono(rate, {1});
    two.paths.push_back({{0, 0.5f}, {{0, 1}}, {{0, 1}}});
    const auto r2 = analyse_response(two);
    ch.view = ResponseView::frequency;
    const auto c2 = response_content(ready(r2), ch);
    require(c2.paths_available && enabled(plot_menu(c2, ch.preferences)) == "111011",
            "Show Paths with several paths to a speaker");
    // A message instead of a plot: no menu.
    const auto none = response_content(ResponseSource{}, ch);
    require(!plot_options_shown(none) && enabled(plot_menu(none, ch.preferences)) == "000000",
            "no menu without a plot");
}

void preferences() {
    const auto folder = convolver::test::create_temp_folder("response-prefs");
    const auto file = folder / "response-view.txt";
    require(read_response_preferences(file) == ResponsePreferences{}, "defaults without a file");
    ResponsePreferences p;
    p.view = ResponseView::phase;
    p.smoothing = Smoothing::third;
    p.impulse = ImpulseScale::whole;
    p.filter_only = p.cursor = p.paths = p.bands = p.decay_times = p.beside = true;
    p.difference = false;
    p.window_width = 760;
    p.window_height = 680;
    require(write_response_preferences(file, p), "saved");
    require(read_response_preferences(file) == p, "read back");
    std::ofstream(file, std::ios::app)
        << "colour=purple\nview=Spectrogram\nnonsense\nwidth=-3\nheight=12.5\nwidth=\n";
    require(read_response_preferences(file) == p, "unknown lines and values change nothing");
    // PLUG-111: Plot options keeps no open row, and an older window's line
    // for it is read as an unknown one.
    {
        std::ifstream saved(file);
        const std::string text((std::istreambuf_iterator<char>(saved)), {});
        require(text.find("options=") == std::string::npos, "no options line saved: " + text);
    }
    std::ofstream(file, std::ios::app) << "options=1\n";
    require(read_response_preferences(file) == p, "an older window's options line");
    // EDGE-2: a width without a height (a drag that changed only the width).
    ResponsePreferences unsized = p;
    unsized.window_height = 0;
    require(write_response_preferences(file, unsized), "saved without a height");
    const auto read = read_response_preferences(file);
    require(read.window_width == 760 && read.window_height == 0, "a width alone");
    // Another window's choices keep the size saved since it opened.
    ResponsePreferences other;
    other.smoothing = Smoothing::none;
    const auto kept = with_remembered_size(file, other);
    require(kept.window_width == 760 && kept.window_height == 0 &&
                kept.smoothing == Smoothing::none,
            "the size kept with another window's choices");
    // PLUG-126: a save that fails says so, and leaves nothing behind.
    const auto blocked = folder / "blocked.txt";
    std::filesystem::create_directories(blocked / "inside");
    require(!write_response_preferences(blocked, p), "a failed save was reported as saved");
    for (const auto& entry : std::filesystem::directory_iterator(folder))
        require(entry.path().filename() == "response-view.txt" ||
                    entry.path().filename() == "blocked.txt",
                "left behind: " + entry.path().string());
    std::filesystem::remove_all(folder);
}

void low_sample_rate_crossover() {
    // Sample rate <= 20 Hz yields zero frequency cells; crossover finding must
    // not dereference max_element() on empty magnitude_db vectors.
    Configuration c;
    c.sample_rate = 10;
    c.input_channels = 1;
    c.output_channels = 2;
    c.paths.push_back({{1, 0.5f}, {{0, 1}}, {{0, 1}}});
    c.paths.push_back({{0.5f, 1}, {{0, 1}}, {{1, 1}}});
    const auto r = analyse_response(c);
    require(r.cell_edges_hz.empty(), "expected no frequency cells at 10 Hz");
    ResponseChoices ch;
    ch.view = ResponseView::frequency;
    const auto content = response_content(ready(r), ch);
    require(content.message.empty(), "plot content at 10 Hz");
}
} // namespace

int main(int argc, char** argv) {
    try {
        const std::vector<Case> cases{
            {"messages", messages},
            {"frequency_view", frequency_view},
            {"effective_and_caption", effective_and_caption},
            {"pairs_left_out", pairs_left_out},
            {"decay_sentence", decay_sentence},
            {"hidden_in_a_blind_comparison", hidden_in_a_blind_comparison},
            {"source_from_report", source_from_report},
            {"speaker_settings", speaker_settings},
            {"wide_marks", wide_marks},
            {"wide_mark_boxes", wide_mark_boxes},
            {"input_that_reaches", input_that_reaches},
            {"silenced_speakers", silenced_speakers},
            {"impulse_view", impulse_view},
            {"phase_view", phase_view},
            {"decay_view", decay_view},
            {"routing_view", routing_view},
            {"compared_frequency", compared_frequency},
            {"compared_with_one_to_come", compared_with_one_to_come},
            {"compared_views", compared_views},
            {"compared_routing", compared_routing},
            {"level_differences", level_differences},
            {"cursor_and_data", cursor_and_data},
            {"window_layout", window_layout},
            {"shared_smoothing", shared_smoothing},
            {"finding_follows_smoothing", finding_follows_smoothing},
            {"bass_advisory", bass_advisory},
            {"plot_options_menu", plot_options_menu},
            {"preferences", preferences},
            {"low_sample_rate_crossover", low_sample_rate_crossover},
        };
        const auto failed =
            convolver::test::run_cases(convolver::test::select_cases(cases, argc, argv));
        if (failed == 0)
            std::puts("response view tests passed");
        return failed == 0 ? 0 : 1;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "response view tests: %s\n", e.what());
        return 2;
    }
}
