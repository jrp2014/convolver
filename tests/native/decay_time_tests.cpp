// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-27: the decay times' fixed acceptance suite. A time is measured (a
// least-squares line through the curve between two levels) and then given
// only when the curve supports it; every refusal names the check that failed.
// The suite holds jrp's study of 20 December 2026 (66 synthetic responses),
// every counterexample the reviews of #735 found, and the families the
// research added (cut-off, faded and noisy tails, staircases, two slopes,
// responses with nothing to time). Each case says, for the whole band's EDT,
// T20 and T30, the time that must be given, the check that must refuse it,
// or, where either is defensible, the time a given value must be near. An
// independent oracle recomputes each fitted line and its evidence from the
// samples. Research and thresholds:
// docs/archive/test-results/2026-12-20-edge-27-decay-times/README.md.
#include "require.hpp"
#include "response.hpp"
#include "response_fixtures.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <exception>
#include <functional>
#include <initializer_list>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using convolver::DecayCurve;
using convolver::DecayIssue;
using convolver::PairResponse;
using convolver::test::decaying_noise;
using convolver::test::mono;
using convolver::test::Noise;
using convolver::test::require;

namespace {
constexpr std::size_t t20 = 1, t30 = 2; // In decay_intervals.
double worst_time_error = 0;            // Relative, the analysis against the oracle.
double worst_evidence_error = 0;        // dB or per mille.
std::size_t responses = 0, given_times = 0, refused_times = 0, either_given = 0, either_refused = 0;

// --- The oracle -----------------------------------------------------------------

// The whole band's fit, recomputed from the samples: the energy summed
// backwards from the analysis's integration limit, the onset at the first
// sample within 20 dB of the peak, levels relative to the energy from the
// onset, and an ordinary regression of level on time in seconds by its
// textbook sums. Only the integration limit is borrowed.
struct OracleFit {
    std::size_t samples = 0;
    double seconds = 0, step_db = 0, nonlinearity = 0;
};
std::optional<OracleFit> oracle_fit(const std::vector<float>& taps, int rate, std::size_t limit,
                                    const convolver::DecayInterval& interval) {
    std::vector<long double> rest(limit + 1, 0);
    long double top = 0;
    for (auto n = limit; n-- > 0;) {
        rest[n] = rest[n + 1] + static_cast<long double>(taps[n]) * taps[n];
        top = std::max(top, std::abs(static_cast<long double>(taps[n])));
    }
    std::size_t onset = 0;
    while (onset + 1 < limit && std::abs(static_cast<long double>(taps[onset])) < 0.1L * top)
        ++onset;
    std::vector<long double> t, y;
    bool reached = false; // The curve falls below the lower level before the limit.
    for (auto n = onset; n < limit && !reached; ++n) {
        const long double level = 10 * std::log10(rest[n] / rest[onset]);
        if (level < interval.lower_db) {
            reached = true;
        } else if (level <= interval.upper_db) {
            t.push_back(static_cast<long double>(n) / rate);
            y.push_back(level);
        }
    }
    if (!reached || y.size() < 2)
        return std::nullopt;
    long double st = 0, sy = 0;
    for (std::size_t i = 0; i < y.size(); ++i) {
        st += t[i];
        sy += y[i];
    }
    const long double count = static_cast<long double>(y.size());
    const long double mt = st / count, my = sy / count;
    long double stt = 0, sty = 0, syy = 0, step = interval.upper_db - y.front();
    for (std::size_t i = 0; i < y.size(); ++i) {
        stt += (t[i] - mt) * (t[i] - mt);
        sty += (t[i] - mt) * (y[i] - my);
        syy += (y[i] - my) * (y[i] - my);
        if (i + 1 < y.size())
            step = std::max(step, y[i] - y[i + 1]);
    }
    step = std::max(step, y.back() - static_cast<long double>(interval.lower_db));
    OracleFit fit;
    fit.samples = y.size();
    fit.seconds = static_cast<double>(-60 * stt / sty);
    fit.step_db = static_cast<double>(step);
    fit.nonlinearity = syy > 0 ? static_cast<double>(1000 * (1 - sty * sty / (stt * syy))) : 1000;
    return fit;
}

// --- Expectations ---------------------------------------------------------------

struct Want {
    enum class Kind { given, refused, either } kind = Kind::either;
    double seconds = 0, tolerance = 0;
    DecayIssue issue = DecayIssue::none;
};
// The time must be given, within `tolerance` (relative) of `seconds`.
Want is(double seconds, double tolerance = 0.05) {
    return {Want::Kind::given, seconds, tolerance, DecayIssue::none};
}
// The time must not be given, and this check must be the one that refuses it.
Want no(DecayIssue issue) {
    return {Want::Kind::refused, 0, 0, issue};
}
// The time must not be given, whichever check refuses it.
Want none() {
    return {Want::Kind::either, 0, -1, DecayIssue::none};
}
// Either is defensible, but a given time must be near `seconds`.
Want near(double seconds, double tolerance = 0.10) {
    return {Want::Kind::either, seconds, tolerance, DecayIssue::none};
}
using Wants = std::array<Want, convolver::decay_times>;

std::string shown(const DecayCurve& curve) {
    std::string text;
    for (std::size_t m = 0; m < convolver::decay_times; ++m) {
        const auto& time = curve.times[m];
        text += std::string(m ? ", " : "") + convolver::decay_intervals[m].name + " ";
        text += time.seconds
                    ? std::to_string(*time.seconds)
                    : std::string("not given (") + convolver::decay_issue_name(time.issue) + ")";
    }
    return text;
}

// Analyses one mono response and checks the whole band's three times.
PairResponse accept(const std::string& name, int rate, const std::vector<float>& taps,
                    const Wants& wants) {
    const auto r = convolver::analyse_response(mono(rate, taps));
    const auto& p = r.pairs.at(0);
    const auto& curve = p.decay[0];
    const std::string what = "acceptance: " + name + ": " + shown(curve);
    ++responses;
    for (std::size_t m = 0; m < convolver::decay_times; ++m) {
        const auto& time = curve.times[m];
        const auto& want = wants[m];
        // A given time is the fitted line's, its issue is none, and the
        // evidence is within every limit; a refused time says why in words.
        require(time.seconds.has_value() == (time.issue == DecayIssue::none), what);
        if (time.seconds) {
            const auto& interval = convolver::decay_intervals[m];
            require(time.fit && *time.seconds == time.fit->seconds &&
                        time.fit->step_db <= convolver::decay_largest_step *
                                                 (interval.upper_db - interval.lower_db) &&
                        time.fit->nonlinearity <= convolver::decay_most_nonlinearity &&
                        time.fit->end_margin_db >= convolver::decay_end_margin_db &&
                        (!curve.range_db || *curve.range_db >= interval.range_db),
                    what + ": a given time passes every check");
            require(convolver::decay_time_reason(curve, m, 0).empty(), what);
        } else {
            require(!convolver::decay_time_reason(curve, m, 0).empty(),
                    what + ": a refusal says why");
        }
        switch (want.kind) {
        case Want::Kind::given:
            require(time.seconds &&
                        std::abs(*time.seconds - want.seconds) <= want.tolerance * want.seconds,
                    what);
            ++given_times;
            break;
        case Want::Kind::refused:
            require(!time.seconds && time.issue == want.issue, what);
            ++refused_times;
            break;
        case Want::Kind::either:
            require(!time.seconds ||
                        std::abs(*time.seconds - want.seconds) <= want.tolerance * want.seconds,
                    what);
            // none() allows no time, whatever the reason given.
            ++(want.tolerance < 0 ? refused_times : time.seconds ? either_given : either_refused);
            break;
        }
        // The oracle, wherever a line was fitted.
        const auto oracle =
            oracle_fit(taps, rate, curve.limit_frames, convolver::decay_intervals[m]);
        require(time.fit.has_value() == oracle.has_value(), what + ": the oracle fits a line too");
        if (!oracle)
            continue;
        require(time.fit->samples == oracle->samples, what + ": the oracle's samples");
        if (std::isfinite(time.fit->seconds) && oracle->seconds > 0) {
            const double error = std::abs(time.fit->seconds - oracle->seconds) / oracle->seconds;
            worst_time_error = std::max(worst_time_error, error);
            require(error <= 1e-6, what + ": the fitted time against the oracle");
        }
        const double evidence = std::max(std::abs(time.fit->step_db - oracle->step_db),
                                         std::abs(time.fit->nonlinearity - oracle->nonlinearity));
        worst_evidence_error = std::max(worst_evidence_error, evidence);
        require(evidence <= 1e-6, what + ": the step and the non-linearity against the oracle");
    }
    return p;
}

// --- Signals --------------------------------------------------------------------

std::vector<float> impulses(std::size_t frames,
                            std::initializer_list<std::pair<std::size_t, double>> at) {
    std::vector<float> taps(frames, 0);
    for (const auto& [n, v] : at)
        taps[n] = static_cast<float>(v);
    return taps;
}
std::vector<float> exponential(int rate, double seconds, double rt60) {
    std::vector<float> taps(static_cast<std::size_t>(seconds * rate));
    for (std::size_t n = 0; n < taps.size(); ++n)
        taps[n] = static_cast<float>(std::pow(10.0, -3 * static_cast<double>(n) / rate / rt60));
    return taps;
}
double energy(const std::vector<float>& taps, std::size_t from = 0) {
    double sum = 0;
    for (auto n = from; n < taps.size(); ++n)
        sum += static_cast<double>(taps[n]) * taps[n];
    return sum;
}
// A first sample `drop_db` above the energy of the tail that follows `gap`
// frames of silence: the curve falls `drop_db` at once.
std::vector<float> direct_then(std::vector<float> tail, double drop_db, std::size_t gap = 0) {
    std::vector<float> taps(gap + 1, 0);
    taps[0] = static_cast<float>(std::sqrt(energy(tail) * (std::pow(10.0, drop_db / 10) - 1)));
    taps.insert(taps.end(), tail.begin(), tail.end());
    return taps;
}
// The curve falls `depth_db` in `steps` equal steps over `seconds`.
std::vector<float> staircase(int rate, double seconds, double depth_db, std::size_t steps) {
    std::vector<float> taps(static_cast<std::size_t>(seconds * rate) + 1, 0);
    for (std::size_t k = 0; k <= steps; ++k) {
        const double here =
            std::pow(10.0, -depth_db * static_cast<double>(k) / static_cast<double>(steps) / 10);
        const double next = k < steps ? std::pow(10.0, -depth_db * static_cast<double>(k + 1) /
                                                           static_cast<double>(steps) / 10)
                                      : 0;
        taps[k * (taps.size() - 1) / steps] = static_cast<float>(std::sqrt(here - next));
    }
    return taps;
}

// --- jrp's study ------------------------------------------------------------------

// The 66 responses of decay_probe.py, built the same way (its noise is
// Python's; here it is this suite's own). Each needs at least the range
// its row of the study's table shows.
void study() {
    const Wants none_cover{no(DecayIssue::coverage), no(DecayIssue::coverage),
                           no(DecayIssue::coverage)};
    // Sparse taps in 125 ms: one step, a nearly flat curve with a small
    // step, a small early change, and a near-flat run (T30 was 1,658 s with
    // r^2 of 0.999999997).
    const std::size_t frames = 6000;
    accept("study: one step", 48000,
           impulses(frames, {{0, 32000}, {1200, 16000}, {2400, 2400}, {3360, 10}}), none_cover);
    accept("study: flat", 48000,
           impulses(frames, {{0, 32000}, {1200, 32}, {2400, 2400}, {3360, 10}}), none_cover);
    accept("study: early", 48000,
           impulses(frames, {{0, 32000}, {48, 320}, {2400, 2400}, {3360, 10}}), none_cover);
    {
        auto tiny = impulses(frames, {{0, 32000}, {2400, 2400}, {3360, 10}});
        for (std::size_t n = 1; n < 2400; ++n)
            tiny[n] = n % 2 == 0 ? 1.0f : -1.0f;
        accept("study: tiny", 48000, tiny, none_cover);
    }
    // One isolated step at 19 positions (the rule of 2d6476e gave T20 and
    // T30 at 17 of them).
    for (std::size_t k = 1; k < 20; ++k)
        accept("study: step " + std::to_string(k), 48000,
               impulses(frames, {{0, 32000}, {120 * k, 16000}, {2400, 2400}, {3360, 10}}),
               none_cover);
    // Echoes under a 1.0 s exponential envelope: 0.06 dB a millisecond of
    // spacing. A time is given while the steps stay within a tenth of its
    // range (EDT to 16 ms, T20 to 33 ms, T30 to 50 ms), and never beyond.
    // The study's question, whether a well-supported envelope of repeated
    // echoes gets a time, is answered yes: the time describes the envelope.
    for (const std::size_t spacing_ms : {5u, 10u, 20u, 40u, 50u, 80u, 100u, 125u, 200u}) {
        const int rate = 16000;
        std::vector<float> taps(2 * static_cast<std::size_t>(rate), 0);
        for (std::size_t n = 0; n < taps.size(); n += spacing_ms * 16)
            taps[n] = static_cast<float>(std::pow(10.0, -3 * static_cast<double>(n) / rate));
        const double step = 0.06 * static_cast<double>(spacing_ms);
        const auto want = [&](double width) {
            if (std::abs(step - 0.1 * width) < 0.01)
                return near(1.0, 0.05); // On the limit: rounding decides.
            return step < 0.1 * width ? is(1.0, 0.05) : no(DecayIssue::coverage);
        };
        accept("study: echoes every " + std::to_string(spacing_ms) + " ms", rate, taps,
               {want(10), want(20), want(30)});
    }
    for (const int rate : {8000, 16000}) {
        const std::string at = " at " + std::to_string(rate) + " Hz";
        accept("study: exponential" + at, rate, exponential(rate, 2.0, 1.0),
               {is(1.0, 0.01), is(1.0, 0.01), is(1.0, 0.01)});
        for (unsigned seed = 0; seed < 10; ++seed)
            accept("study: noise tail " + std::to_string(seed) + at, rate,
                   decaying_noise(rate, 2.0, 1.0, -400, 100 + seed),
                   {near(1.0, 0.25), is(1.0, 0.08), is(1.0, 0.05)});
        for (unsigned seed = 0; seed < 3; ++seed) {
            const auto tail = decaying_noise(rate, 2.0, 1.0, -400, 200 + seed);
            // A first arrival 7 dB above the tail: EDT's range is mostly the
            // jump. T20's first sample is 2 dB into its range, exactly the
            // tenth it allows, so rounding decides; T30 keeps the tail's time.
            accept("study: direct 7 dB " + std::to_string(seed) + at, rate, direct_then(tail, 7),
                   {no(DecayIssue::coverage), near(1.0), is(1.0, 0.10)});
            // 21 dB: 4 dB of T20's range and 14 dB of T30's have samples.
            accept("study: direct 21 dB " + std::to_string(seed) + at, rate, direct_then(tail, 21),
                   none_cover);
        }
    }
}

// --- The reviews of #735 ----------------------------------------------------------

void reviews() {
    const Wants none_cover{no(DecayIssue::coverage), no(DecayIssue::coverage),
                           no(DecayIssue::coverage)};
    // Review 1: a 1.0 s noise decay after 200 ms of silence (EDT was 2.32 s).
    {
        const int rate = 8000;
        std::vector<float> taps(1600, 0);
        const auto decay = decaying_noise(rate, 2.5, 1.0, -400);
        taps.insert(taps.end(), decay.begin(), decay.end());
        accept("1.0 s decay after 200 ms of silence", rate, taps,
               {near(1.0, 0.25), is(1.0, 0.08), is(1.0, 0.05)});
    }
    // Review 3: a 1 kHz tone decaying with RT60 0.2 s over light noise, and a
    // spike louder than the tone at 0.8 s (band EDTs of 168 s and 316 s).
    {
        const int rate = 48000;
        Noise noise(17);
        std::vector<float> taps(2 * static_cast<std::size_t>(rate));
        for (std::size_t n = 0; n < taps.size(); ++n) {
            const double t = static_cast<double>(n) / rate;
            taps[n] = static_cast<float>(0.05 * std::sin(2 * std::numbers::pi * 1000 * t) *
                                             std::pow(10.0, -3 * t / 0.2) +
                                         5.7e-5 * noise.gaussian());
        }
        taps[static_cast<std::size_t>(0.8 * rate)] = 0.6f;
        const auto p = accept("late spike", rate, taps,
                              {is(0.2, 0.05), no(DecayIssue::range), no(DecayIssue::range)});
        for (const std::size_t band : {std::size_t{1}, std::size_t{2}})
            for (const auto& time : p.decay[band].times)
                require(!time.seconds || *time.seconds < 1,
                        "acceptance: late spike: no long time at 125 Hz and 250 Hz");
    }
    // jrp, 1329765: a decay cut off 0.1 s in (RT60 0.15 s, 40 dB down) after
    // a 5 ms delay. EDT's range is far above the end; T20's is not.
    {
        const int rate = 48000;
        std::vector<float> taps(240, 0);
        const auto decay = exponential(rate, 0.1, 0.15);
        taps.insert(taps.end(), decay.begin(), decay.end());
        accept("0.15 s decay cut off at 0.1 s, after 5 ms", rate, taps,
               {is(0.15, 0.02), no(DecayIssue::end), no(DecayIssue::end)});
    }
    // jrp, 1329765 and 4a742bf: sparse taps (333 s and 2,591 s).
    accept("two taps 60 dB apart", 48000, impulses(9600, {{0, 1}, {4800, 0.001}}), none_cover);
    accept("four taps, 20 dB steps", 48000,
           impulses(6000, {{0, 1}, {2000, 0.1}, {4000, 0.01}, {5999, 0.001}}), none_cover);
    accept("four taps, uneven", 48000,
           impulses(6000, {{0, 1}, {500, 0.3}, {3000, 0.03}, {5900, 0.002}}), none_cover);
    // Review 5: a tap and one 6 dB down 100 ms later (band EDTs to 77 s).
    // The response ends at the second tap, where the curve is 7 dB down.
    accept("two taps 100 ms apart", 48000, impulses(9600, {{0, 1}, {4800, 0.5}}),
           {no(DecayIssue::incomplete), no(DecayIssue::incomplete), no(DecayIssue::incomplete)});
    // Review 5: a direct sound 9 dB above a 1.0 s tail that starts 30 ms
    // later (EDT 2.70 s), and a first sample 10 dB above the tail (EDT
    // 0.001 s from two samples). 4 dB and 5 dB of T20's and T30's ranges
    // have no sample.
    accept("direct 9 dB above a tail 30 ms later", 8000,
           direct_then(decaying_noise(8000, 2.5, 1.0, -400), 9, 240), none_cover);
    accept("first sample 10 dB above the tail", 8000,
           direct_then(decaying_noise(8000, 2.5, 1.0, -400), 10), none_cover);
    // jrp, on 4a742bf: a plateau. A tap, 104 ms of noise 120 dB down, then a
    // tap 20 dB down with a quiet tail (T30 1,658 s from a 0.002 dB fall).
    {
        Noise noise(23);
        std::vector<float> taps(6000, 0);
        taps[0] = 1;
        for (std::size_t n = 1; n < 5000; ++n)
            taps[n] = static_cast<float>(1e-6 * noise.gaussian());
        taps[5000] = 0.1f;
        for (std::size_t n = 5001; n < taps.size(); ++n)
            taps[n] =
                static_cast<float>(1e-3 * std::pow(10.0, -3 * static_cast<double>(n - 5000) / 480));
        accept("plateau at -20 dB", 48000, taps, none_cover);
    }
}

// --- Reliability ------------------------------------------------------------------

// A 1.0 s tail cut off, faded out or over steady noise: a time is given
// only where the end cannot have shaped the curve, and then it is the
// tail's. (A fade makes the last 10 ms quiet, so the decay range alone
// passed cut-off tails whose T20 was a third short.)
void ends() {
    const int rate = 8000;
    const double rt = 1.0;
    for (const unsigned seed : {600u, 601u}) {
        const auto whole = decaying_noise(rate, 2.0, rt, -400, seed);
        for (const int cut_db : {15, 20, 25, 30, 35, 40, 45, 50, 55, 65}) {
            for (const bool fade : {false, true}) {
                auto taps = whole;
                taps.resize(static_cast<std::size_t>(cut_db / 60.0 * rt * rate));
                const auto tenth = taps.size() / 10;
                if (fade)
                    for (std::size_t k = 0; k < tenth; ++k)
                        taps[taps.size() - tenth + k] *= static_cast<float>(
                            1 - static_cast<double>(k + 1) / static_cast<double>(tenth));
                // The end margin needs a cut 18 to 20 dB below a range's
                // lower level (margins of 10.3 to 12.4 dB at 20 dB, so the
                // noise decides there): no time from a cut within 10 dB of
                // it, and every time from one 25 dB or more below, where
                // the margin is 14 dB or more. A fade-out
                // lowers the last tenth, so a faded tail passes a little
                // sooner; a time it gets must still be the decay's.
                const auto want = [&](double lower_db, double tolerance) {
                    if (cut_db <= lower_db + 10)
                        return fade ? near(rt, 0.10) : none();
                    return cut_db >= lower_db + 25 ? is(rt, tolerance) : near(rt, 0.10);
                };
                const auto name = std::string(fade ? "faded" : "cut") + " " +
                                  std::to_string(cut_db) + " dB down, seed " + std::to_string(seed);
                accept(name, rate, taps, {want(10, 0.25), want(25, 0.08), want(35, 0.05)});
            }
        }
        for (const int depth_db : {25, 30, 40, 50, 60, 80}) {
            const auto taps = decaying_noise(rate, 3.0, rt, -depth_db, seed);
            const auto want = [&](double needed, double tolerance) {
                if (depth_db < needed)
                    return no(DecayIssue::range);
                return depth_db >= needed + 15 ? is(rt, tolerance) : near(rt, 0.10);
            };
            accept("over noise " + std::to_string(depth_db) + " dB down, seed " +
                       std::to_string(seed),
                   rate, taps, {want(20, 0.25), want(35, 0.08), want(45, 0.05)});
        }
    }
}

// --- Coverage and linearity ---------------------------------------------------------

void shapes() {
    const int rate = 16000;
    // Staircases across 60 dB in 0.6 s (a line of 0.6 s): 12 steps of 5 dB
    // are plateaux, 24 steps of 2.5 dB fit only T30's tenth (3 dB), and 96
    // steps of 0.625 dB are a decay for every time.
    accept("staircase of 12", rate, staircase(rate, 0.6, 60, 12), {none(), none(), none()});
    accept("staircase of 24", rate, staircase(rate, 0.6, 60, 24),
           {no(DecayIssue::coverage), no(DecayIssue::coverage), is(0.6, 0.05)});
    accept("staircase of 96", rate, staircase(rate, 0.6, 60, 96),
           {is(0.6, 0.10), is(0.6, 0.05), is(0.6, 0.05)});
    // A first arrival 6 dB above the tail leaves T20 and T30 their ranges;
    // 8.5 dB takes 3.5 dB from each, more than a tenth of either range.
    {
        const auto tail = decaying_noise(rate, 2.0, 1.0, -400, 300);
        accept("direct 6 dB", rate, direct_then(tail, 6),
               {no(DecayIssue::coverage), is(1.0, 0.08), is(1.0, 0.05)});
        accept("direct 8.5 dB", rate, direct_then(tail, 8.5),
               {no(DecayIssue::coverage), no(DecayIssue::coverage), no(DecayIssue::coverage)});
    }
    // Two slopes: 0.3 s, then 1.5 s from 15 dB down. T20's range holds the
    // knee, so no line describes it; EDT's lies above it and most of T30's
    // below it, and a time given for either is that slope's.
    {
        const auto fast = decaying_noise(rate, 3.0, 0.3, -400, 400);
        const auto slow = decaying_noise(rate, 3.0, 1.5, -400, 401);
        std::vector<float> taps(fast.size());
        for (std::size_t n = 0; n < taps.size(); ++n)
            taps[n] = fast[n] + static_cast<float>(std::pow(10.0, -15.0 / 20)) * slow[n];
        accept("two slopes", rate, taps,
               {near(0.4, 0.25), no(DecayIssue::linearity), near(1.4, 0.15)});
        // The same cut off where its curve is 30 dB down: T20 and T30 fail
        // both the end margin and linearity, and the end margin is named,
        // since a cut-off bends the curve and is the cause to report.
        double rest = energy(taps), all = rest;
        std::size_t cut = 0;
        while (rest > all * 1e-3) {
            rest -= static_cast<double>(taps[cut]) * taps[cut];
            ++cut;
        }
        taps.resize(cut);
        const auto p = accept("two slopes, cut 30 dB down", rate, taps,
                              {near(0.4, 0.25), no(DecayIssue::end), no(DecayIssue::end)});
        for (const auto m : {t20, t30})
            require(p.decay[0].times[m].fit->nonlinearity > convolver::decay_most_nonlinearity,
                    "two slopes, cut: the curve fails linearity too");
    }
    // Nothing to time: steady noise and a steady tone that stop, a reverse
    // decay, and a burst that is flat and then falls fast (a gated reverb).
    // The tone is 443 Hz, not 440: whole cycles in the last tenth put the
    // curve exactly on -10 dB at a sample, where rounding picks the sample.
    {
        Noise noise(800);
        std::vector<float> steady(static_cast<std::size_t>(rate)), tone(steady.size());
        for (std::size_t n = 0; n < steady.size(); ++n) {
            steady[n] = static_cast<float>(0.2 * noise.gaussian());
            tone[n] = static_cast<float>(
                std::sin(2 * std::numbers::pi * 443 * static_cast<double>(n) / rate));
        }
        accept("steady noise", rate, steady, {none(), none(), none()});
        accept("steady tone", rate, tone, {none(), none(), none()});
        auto rising = decaying_noise(rate, 1.0, 0.5, -400, 801);
        std::ranges::reverse(rising);
        accept("reverse decay", rate, rising, {none(), none(), none()});
        auto gated = steady;
        gated.resize(static_cast<std::size_t>(rate) / 4);
        const auto fall = decaying_noise(rate, 0.3, 0.05, -400, 802);
        for (const float v : fall)
            gated.push_back(0.2f * v);
        accept("gated burst", rate, gated, {none(), none(), none()});
    }
}

// --- What must not change a time ------------------------------------------------------

void invariance() {
    // Silence before the response, and its level, change nothing.
    const int rate = 16000;
    const auto tail = decaying_noise(rate, 2.0, 0.7, -400, 500);
    const auto times = [&](const std::vector<float>& taps, std::size_t delay) {
        auto c = mono(rate, taps);
        c.input_delays = {delay};
        return convolver::analyse_response(c).pairs.at(0).decay;
    };
    const auto alone = times(tail, 0);
    require(alone[0].times[t30].seconds && std::abs(*alone[0].times[t30].seconds - 0.7) < 0.035,
            "invariance: T30 0.7 s");
    auto quiet = tail;
    for (auto& v : quiet)
        v *= 0.001f;
    const auto same = [&](const auto& other, double tolerance, const char* what) {
        for (std::size_t b = 0; b < convolver::decay_bands; ++b)
            for (std::size_t m = 0; m < convolver::decay_times; ++m) {
                const auto& x = alone[b].times[m];
                const auto& y = other[b].times[m];
                require(
                    x.issue == y.issue && x.seconds.has_value() == y.seconds.has_value() &&
                        (!x.seconds || std::abs(*x.seconds - *y.seconds) <= tolerance * *x.seconds),
                    what);
            }
    };
    for (const std::size_t delay : {std::size_t{1}, std::size_t{240}, std::size_t{15984}})
        same(times(tail, delay), 1e-9, "a delay leaves every band's decay times the same");
    same(times(quiet, 0), 1e-4, "60 dB less gain leaves every band's decay times the same");
    // The same decay at four rates (the longest at the lowest only: the
    // sanitizer build analyses about 60,000 samples a second).
    for (const int r : {8000, 44100, 48000, 96000})
        for (const double rt : {0.1, 0.4, 1.5, 4.0})
            if (rt < 4 || r == 8000)
                accept("exponential " + std::to_string(rt) + " s at " + std::to_string(r) + " Hz",
                       r, exponential(r, std::min(2.0 * rt, 6.0), rt),
                       {is(rt, 0.01), is(rt, 0.01), is(rt, 0.01)});
}

// --- Octave bands ---------------------------------------------------------------------

// The response sums a decaying cosine at every band's centre: every third
// band decays slowly (1.0 s), the others fast (0.25 s), over noise about
// 90 dB down. A slow band's times are within 2% of 1.0 s, with and without
// 1,777 frames of silence first (the review of 10c1f9b found EDT 2.32 s
// after silence). A fast band's neighbours leak into it about 20 dB down,
// so its T20 and T30 are not straight falls.
void bands() {
    const int rate = 48000;
    double worst = 0;
    for (std::size_t phase = 0; phase < 3; ++phase) {
        const auto is_slow = [&](std::size_t b) { return (b - 1) % 3 == phase; };
        for (const std::size_t lead : {std::size_t{0}, std::size_t{1777}}) {
            if (lead > 0 && phase > 0)
                break;
            Noise noise(static_cast<unsigned>(13 + lead + phase));
            std::vector<float> taps(lead + 2 * static_cast<std::size_t>(rate));
            for (std::size_t n = 0; n < taps.size(); ++n) {
                double v = 1e-4 * noise.gaussian();
                if (n >= lead) {
                    const double t = static_cast<double>(n - lead) / rate;
                    for (std::size_t b = 1; b < convolver::decay_bands; ++b)
                        v += std::cos(2 * std::numbers::pi * convolver::decay_band_centres_hz[b] *
                                      t) *
                             std::pow(10.0, -3 * t / (is_slow(b) ? 1.0 : 0.25));
                }
                taps[n] = static_cast<float>(v);
            }
            const auto r = convolver::analyse_response(mono(rate, taps));
            const auto& p = r.pairs.at(0);
            for (std::size_t b = 1; b < convolver::decay_bands; ++b) {
                if (!is_slow(b))
                    continue;
                for (std::size_t m = 0; m < convolver::decay_times; ++m) {
                    const auto& time = p.decay[b].times[m];
                    require(time.seconds.has_value(),
                            "bands: a slow band's " +
                                std::string(convolver::decay_intervals[m].name) + " is given: " +
                                convolver::decay_time_reason(p.decay[b], m,
                                                             convolver::decay_band_centres_hz[b]));
                    worst = std::max(worst, std::abs(*time.seconds - 1.0));
                    require(std::abs(*time.seconds - 1.0) <= 0.02,
                            "bands: a slow band's times within 2% of 1.0 s");
                }
            }
        }
    }
    std::printf("Octave bands, decaying cosines: worst error of a 1.0 s time %.4f s\n", worst);
    // Jacobsen's limit for the 125 Hz band, 88.4 Hz wide: its times need
    // 16 / 88.4 = 181 ms. A 125 Hz cosine decaying in 150 ms is a straight
    // fall that every other check passes, so the band is the reason; one
    // decaying in 200 ms gets its times.
    const auto cosine = [](double rt) {
        const int low_rate = 16000;
        std::vector<float> taps(static_cast<std::size_t>(low_rate) / 2);
        for (std::size_t n = 0; n < taps.size(); ++n) {
            const double t = static_cast<double>(n) / low_rate;
            taps[n] = static_cast<float>(std::cos(2 * std::numbers::pi * 125 * t) *
                                         std::pow(10.0, -3 * t / rt));
        }
        return convolver::analyse_response(mono(low_rate, taps)).pairs.at(0).decay[1];
    };
    {
        const auto fast = cosine(0.15), slow = cosine(0.2);
        for (const auto m : {t20, t30}) {
            const auto& time = fast.times[m];
            require(!time.seconds && time.issue == DecayIssue::band && time.fit &&
                        std::abs(time.fit->seconds - 0.15) < 0.0075,
                    "band limit: a 150 ms decay in the 125 Hz band is refused for the band");
            const auto reason = convolver::decay_time_reason(fast, m, 125);
            require(reason.find(" is too short a decay for the 125 Hz band filter to measure "
                                "(bandwidth times decay time under 16)") != std::string::npos,
                    "band limit: the reason: " + reason);
            require(slow.times[m].seconds && std::abs(*slow.times[m].seconds - 0.2) < 0.01,
                    "band limit: a 200 ms decay in the 125 Hz band is given");
        }
    }
    // A 50 ms noise decay: the whole band gives T30, the 125 Hz band no time.
    {
        const auto r =
            convolver::analyse_response(mono(16000, decaying_noise(16000, 0.3, 0.05, -400)));
        const auto& p = r.pairs.at(0);
        require(p.decay[0].times[t30].seconds.has_value(), "short decay: whole-band T30 given");
        for (const auto& time : p.decay[1].times)
            require(!time.seconds, "short decay: no time in the 125 Hz band");
    }
}

// --- Words ----------------------------------------------------------------------------

void words() {
    const auto line = [](int rate, const std::vector<float>& taps) {
        return convolver::response_summaries(convolver::analyse_response(mono(rate, taps)))
            .at(0)
            .decay;
    };
    const auto has = [](const std::string& text, const char* part) {
        require(text.find(part) != std::string::npos, std::string("words: ") + text);
    };
    has(line(16000, exponential(16000, 2.0, 1.0)), " T30 1.00 s; EDT 1.00 s.");
    has(line(16000, exponential(16000, 0.1, 0.05)), " T30 50.00 ms; EDT 50.00 ms.");
    has(line(16000, impulses(6000, {{0, 32000}, {1200, 16000}, {2400, 2400}, {3360, 10}})),
        " No T20 or T30: the curve falls 16.6 dB from one sample to the next, and T20 allows "
        "2.0 dB; no EDT: the curve falls 6.9 dB from one sample to the next, and EDT allows "
        "1.0 dB.");
    has(line(16000, impulses(9600, {{0, 1}, {4800, 0.001}})),
        "no EDT: the curve steps across EDT's whole range from one sample to the next.");
    has(line(16000, impulses(5, {{0, -0.5}, {4, 1}})),
        " No decay times: the decay range is 0 dB and EDT needs 20 dB, T20 35 dB and T30 45 dB.");
    has(line(16000, impulses(9600, {{0, 1}, {4800, 0.5}})),
        " No T20 or T30: the curve ends before it falls to -25 dB; no EDT: the curve ends before "
        "it falls to -10 dB.");
    {
        auto cut = decaying_noise(16000, 2.0, 1.0, -400, 600);
        cut.resize(8000); // 30 dB down.
        has(line(16000, cut),
            " No T20 or T30: the response's end is too close to T20's range, so noise or a "
            "cut-off there may shape the curve (margin ");
        has(line(16000, cut), " dB, 10 dB needed); EDT ");
    }
    has(line(16000, decaying_noise(16000, 3.0, 1.0, -50, 600)),
        " (no T30: the noise floor is too close to T30's range to keep it from shaping the "
        "curve there (margin ");
    {
        const auto fast = decaying_noise(16000, 3.0, 0.3, -400, 400);
        const auto slow = decaying_noise(16000, 3.0, 1.5, -400, 401);
        std::vector<float> taps(fast.size());
        for (std::size_t n = 0; n < taps.size(); ++n)
            taps[n] = fast[n] + static_cast<float>(std::pow(10.0, -15.0 / 20)) * slow[n];
        // T30 is given here, so the line does not show T20's reason.
        const auto r = convolver::analyse_response(mono(16000, taps));
        has(convolver::decay_time_reason(r.pairs.at(0).decay[0], 1, 0),
            "the curve is not a straight fall across T20's range (non-linearity ");
    }
    // A value just past its limit is shown with the decimals that tell them
    // apart (an outside review found "non-linearity 10 per mille, at most
    // 10" for 10.4993).
    {
        DecayCurve curve;
        curve.range_db = 34.6;
        convolver::DecayFit fit;
        fit.seconds = 1;
        fit.nonlinearity = 10.4993;
        fit.step_db = 2.04;
        fit.end_margin_db = 9.96;
        const auto reason = [&](DecayIssue issue) {
            curve.times[1].issue = issue;
            curve.times[1].fit = fit;
            return convolver::decay_time_reason(curve, 1, 0);
        };
        has(reason(DecayIssue::linearity), "(non-linearity 10.5 per mille, at most 10)");
        has(reason(DecayIssue::coverage), "falls 2.04 dB from one sample to the next, and T20 "
                                          "allows 2.0 dB");
        has(reason(DecayIssue::end), "(margin 9.96 dB, 10 dB needed)");
        has(reason(DecayIssue::range), "the decay range is 34.6 dB and T20 needs 35 dB");
        // Well past the limit, the usual precision.
        fit.nonlinearity = 42.4;
        curve.range_db = 6.2;
        has(reason(DecayIssue::linearity), "(non-linearity 42 per mille, at most 10)");
        has(reason(DecayIssue::range), "the decay range is 6 dB and T20 needs 35 dB");
    }
    // Every issue has a name; a given time has none.
    for (const auto issue :
         {DecayIssue::silent, DecayIssue::range, DecayIssue::incomplete, DecayIssue::coverage,
          DecayIssue::end, DecayIssue::linearity, DecayIssue::band})
        require(*convolver::decay_issue_name(issue) != 0, "words: an issue has a name");
    require(*convolver::decay_issue_name(DecayIssue::none) == 0, "words: none has no name");
}
} // namespace

int main() {
    try {
        study();
        reviews();
        ends();
        shapes();
        invariance();
        bands();
        words();
        std::printf("Acceptance suite: %zu responses; %zu times given as required, %zu refused as "
                    "required; where either is allowed, %zu given near the true time and %zu "
                    "refused\n",
                    responses, given_times, refused_times, either_given, either_refused);
        std::printf("Against the oracle: worst fitted-time error %.3g (relative), worst step or "
                    "non-linearity error %.3g (dB, per mille)\n",
                    worst_time_error, worst_evidence_error);
        std::puts("decay time tests passed");
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "decay time tests failed: %s\n", e.what());
        return 1;
    }
}
