// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-4 with EDGE-2: see response_comparison.hpp.
#include "response_comparison.hpp"
#include "decimal_text.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace convolver::view {
namespace {
constexpr double nan = std::numeric_limits<double>::quiet_NaN();
constexpr double least_level_db = 40, least_weighed_db = 20;
// Below this, two levels or times read as equal.
constexpr double level_step_db = 0.05, delay_step_ms = 0.01;
// Within this of each other, or an eighth of the largest difference, two
// levels are close; a band is worth naming from an octave (48 cells).
constexpr double close_db = 0.5;
constexpr std::size_t octave = 48;

std::string decibels(double db) {
    return detail::fixed_text(std::abs(db), 1) + " dB";
}
// Rounded up, so "within 0.3 dB" is never less than it is.
std::string within(double db) {
    return "within " + detail::fixed_text(std::max(std::ceil(db * 10 - 1e-6) / 10, 0.1), 1) + " dB";
}
} // namespace

LevelDifference level_difference(const std::vector<double>& level,
                                 const std::vector<double>& against,
                                 const std::vector<std::size_t>& cells) {
    LevelDifference d;
    d.db.assign(level.size(), nan);
    double high = -std::numeric_limits<double>::infinity();
    for (const auto i : cells)
        high = std::max({high, level[i], against[i]});
    if (!std::isfinite(high))
        return d;
    double largest = 0;
    for (const auto i : cells) {
        const double a = level[i], b = against[i];
        if (std::max(a, b) < high - least_level_db)
            continue;
        const double apart = a - b;
        // One that is silent here is as far apart as the plot can show.
        d.db[i] = std::isfinite(apart) ? apart : std::copysign(120.0, apart);
        const double least = high - least_weighed_db;
        const double counted = std::abs(std::max(a, least) - std::max(b, least));
        const bool more = counted > d.weight + 1e-9;
        if (more || (d.largest && counted > d.weight - 1e-9 && std::abs(d.db[i]) > largest)) {
            d.weight = std::max(d.weight, counted);
            largest = std::abs(d.db[i]);
            d.largest = i;
        }
    }
    return d;
}

std::string level_words(const ComparedNames& n, const LevelDifference& d,
                        const std::vector<double>& centres_hz,
                        const std::vector<std::size_t>& cells) {
    const bool compared = std::ranges::any_of(d.db, [](double v) { return std::isfinite(v); });
    if (!compared)
        return n.name + " and " + n.against + " have no level to compare here.";
    double most = 0;
    for (const auto v : d.db)
        if (std::isfinite(v))
            most = std::max(most, std::abs(v));
    if (most < level_step_db)
        return n.name + " is as loud as " + n.against + " at every frequency.";
    if (most < close_db)
        return n.name + " is " + within(most) + " of " + n.against + " at every frequency.";
    if (!d.largest || d.weight < level_step_db)
        return n.name + " is as loud as " + n.against + ", except where both are more than " +
               detail::fixed_text(least_weighed_db, 0) + " dB below the loudest frequency.";
    const double at = d.db[*d.largest];
    std::string text = n.name + " is " + decibels(at) + (at > 0 ? " louder" : " quieter") +
                       " than " + n.against + " at " + hertz_text(centres_hz[*d.largest]);
    // The wider of the bands at either end where they are close.
    const double close = std::max(close_db, std::abs(at) / 8);
    const auto run = [&](auto first, auto last) {
        std::size_t count = 0;
        double worst = 0;
        for (; first != last; ++first, ++count) {
            const double v = d.db[*first];
            if (std::isfinite(v)) {
                if (std::abs(v) > close)
                    break;
                worst = std::max(worst, std::abs(v));
            }
        }
        return std::pair(count, worst);
    };
    const auto below = run(cells.begin(), cells.end());
    const auto above = run(cells.rbegin(), cells.rend());
    const bool high = above.first >= below.first;
    const auto& [count, worst] = high ? above : below;
    if (count >= octave && count < cells.size())
        text += ", and " + within(worst) + " of it " + (high ? "above " : "below ") +
                hertz_text(centres_hz[cells[high ? cells.size() - count : count - 1]]);
    return text + ".";
}

std::string arrival_words(const ComparedNames& n, const PairResponse& of,
                          const PairResponse& against, int sample_rate) {
    const double later = (static_cast<double>(of.first_arrival_frame) -
                          static_cast<double>(against.first_arrival_frame)) /
                         sample_rate;
    std::string text = later == 0
                           ? n.name + " and " + n.against + " arrive at the same moment."
                           : n.name + " arrives " + seconds_text(std::abs(later)) +
                                 (later > 0 ? " later" : " earlier") + " than " + n.against + ".";
    if ((of.first_arrival < 0) != (against.first_arrival < 0))
        text += " Their first arrivals have opposite polarity.";
    return text;
}

std::string group_delay_words(const ComparedNames& n, const PairResponse& of,
                              const PairResponse& against, const std::vector<double>& centres_hz,
                              const std::vector<std::size_t>& cells, int sample_rate) {
    if (of.phase_from_start || against.phase_from_start)
        return "A decay longer than 0.5 s has noise-like phase, so the phase of " + n.name +
               " and " + n.against + " is not compared.";
    const double arrivals = 1000 *
                            (static_cast<double>(of.first_arrival_frame) -
                             static_cast<double>(against.first_arrival_frame)) /
                            sample_rate;
    std::optional<std::size_t> at;
    double most = 0;
    bool any = false;
    // Only where both play: a deep notch's own delay is large and unheard.
    const auto least = [](const PairResponse& p) {
        return p.magnitude_db.empty() ? 0 : *std::ranges::max_element(p.magnitude_db) - 20;
    };
    const double least_of = least(of), least_against = least(against);
    for (const auto i : cells) {
        if (of.magnitude_db[i] < least_of || against.magnitude_db[i] < least_against)
            continue;
        const double apart = of.group_delay_ms[i] - against.group_delay_ms[i] - arrivals;
        if (!std::isfinite(apart))
            continue;
        any = true;
        if (std::abs(apart) > std::abs(most)) {
            most = apart;
            at = i;
        }
    }
    if (!any)
        return n.name + " and " + n.against + " have no phase to compare here.";
    if (!at || std::abs(most) < delay_step_ms)
        return "Apart from when they arrive, " + n.name + " delays every frequency as " +
               n.against + " does.";
    return "Apart from when they arrive, " + n.name + " delays " + hertz_text(centres_hz[*at]) +
           " by " + seconds_text(std::abs(most) / 1000) + (most > 0 ? " more" : " less") +
           " than " + n.against + ".";
}

bool routed_differently(const PairResponse& a, const PairResponse& b) {
    const auto routes = [](const PairResponse& p) {
        std::vector<double> gains;
        for (const auto& path : p.paths)
            gains.push_back(path.gain);
        return gains;
    };
    return a.silent != b.silent || a.delay_frames != b.delay_frames || a.frames != b.frames ||
           a.first_arrival_frame != b.first_arrival_frame || routes(a) != routes(b) ||
           a.magnitude_db != b.magnitude_db ||
           a.start != b.start || // `start` is around the arrival.
           a.envelope_db != b.envelope_db;
}
} // namespace convolver::view
