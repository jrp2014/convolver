// SPDX-License-Identifier: GPL-2.0-or-later
#include "gain_rules.hpp"

#include "decimal_text.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace convolver {
namespace {
// Two Gains the window's box shows alike. A host may keep Gain as a float,
// or as a share of its range, and hand back 0 dB a little off.
bool same_gain(double a, double b) noexcept {
    return std::abs(a - b) < 0.005;
}

// "−6.0 dB", with enough decimals not to read as `end` of Gain's range when
// it is not.
std::string decibels(double db, double end) {
    int places = 1;
    const auto text = [&] { return detail::fixed_text(std::abs(db), places); };
    while (places < 6 && db != end && text() == detail::fixed_text(std::abs(end), places))
        ++places;
    return (db < 0 ? "\u2212" : "") + text() + " dB";
}

// As the window's other short notes call the modes.
const char* short_name(GainMode mode) noexcept {
    return mode == GainMode::no_clipping ? "Clip-safe" : "Auto";
}
} // namespace

std::optional<double> too_loud_db(const HostSettings& s, const FilterGains& gains) noexcept {
    if (s.gain_mode != GainMode::set || !same_gain(s.gain_db, 0) || !gains.estimate_db ||
        !(*gains.estimate_db < -loud_file_db) || (s.match_loudness && gains.level_db))
        return std::nullopt;
    return -*gains.estimate_db;
}

HostSettings with_match_loudness(HostSettings s, const FilterGains& gains, bool on) noexcept {
    if (on == s.match_loudness)
        return s;
    s.match_loudness = on;
    if (on) {
        s.gain_mode = GainMode::set;
        s.gain_db = 0;
    } else if (s.gain_mode == GainMode::set) {
        s.gain_db = std::clamp(s.gain_db + match_loudness_db(gains), min_gain_db, max_gain_db);
    }
    return s;
}

std::string too_loud_note(double db) {
    return "Set to Auto: this filter would play about " + std::to_string(std::lround(db)) +
           " dB too loud at 0 dB.";
}

std::string too_loud_line(double db) {
    return "Gain mode changed from Manual to Estimated: this filter would play about " +
           std::to_string(std::lround(db)) +
           " dB too loud at a Gain of 0 dB. Choose Manual to set its gain yourself.";
}

ManualGain manual_gain(GainMode from, const std::optional<double>& played_db, double stored_db) {
    ManualGain m;
    if (from == GainMode::set || !played_db || !std::isfinite(*played_db))
        return m;
    const std::string mode = short_name(from);
    if (*played_db < min_gain_db) {
        m.refused = true;
        m.note = "Still " + mode + ": Manual cannot go as low as " +
                 decibels(*played_db, min_gain_db) + ".";
        return m;
    }
    if (*played_db > max_gain_db) {
        m.gain_db = max_gain_db;
        m.note =
            "Stopped at 24 dB, below " + mode + "'s " + decibels(*played_db, max_gain_db) + ".";
    } else {
        // The figure itself, not the box's rounding of it. A host may keep a
        // float: the nearest one not above it, since rounding up could let
        // Clip-safe's gain clip.
        auto gain = static_cast<float>(*played_db);
        if (gain > *played_db)
            gain = std::nextafter(gain, -std::numeric_limits<float>::infinity());
        m.gain_db = gain;
        m.note = "Taken from " + mode + ".";
    }
    // As the box shows it: a Gain it writes as 0 was never set.
    if (std::isfinite(stored_db) && std::abs(stored_db) >= 0.05)
        // Shorter where the note has more to say: the longest note sets the
        // room under Gain, which the window takes from the plot.
        m.note += (*played_db > max_gain_db ? " Earlier Manual gain: "
                                            : " Your earlier Manual gain was ") +
                  decibels(stored_db, 0) + ".";
    return m;
}

std::string kept_gain_note(double gain_db, GainMode mode_before, double gain_before_db) {
    auto note =
        "Gain is " + decibels(gain_db, min_gain_db) + ", the level you compared at. It was ";
    note += mode_before == GainMode::set ? decibels(gain_before_db, min_gain_db)
                                         : std::string("set to ") + short_name(mode_before);
    return note + ".";
}

std::vector<std::string> gain_rule_texts() {
    return {too_loud_note(199.9), manual_gain(GainMode::no_clipping, -199.9, 0).note,
            manual_gain(GainMode::no_clipping, -99.9, -99.9).note,
            manual_gain(GainMode::no_clipping, 199.9, -99.9).note,
            kept_gain_note(-99.9, GainMode::no_clipping, 0)};
}

void ManualGainNote::read(std::uint64_t filter, GainMode reported,
                          const std::optional<double>& played_db, double mode, double gain_db) {
    now_ = {filter, mode, gain_db};
    reported_ = reported;
    played_db_ = played_db;
    if (!note_.empty() && !(now_.filter == for_.filter && now_.mode == for_.mode &&
                            same_gain(now_.gain_db, for_.gain_db)))
        note_.clear();
    const auto before = std::exchange(before_, std::nullopt);
    if (before && std::isfinite(gain_db) && std::isfinite(before->gain_db) &&
        !(before->mode == mode && same_gain(before->gain_db, gain_db))) {
        note_ = kept_gain_note(gain_db, static_cast<GainMode>(std::lround(before->mode)),
                               before->gain_db);
        for_ = now_;
    }
}

ManualGain ManualGainNote::choose() {
    // A figure that belongs to another mode than the host's is not the gain
    // that plays (gain_display()).
    const bool matches = now_.mode == static_cast<double>(reported_);
    auto chosen = manual_gain(reported_, matches ? played_db_ : std::nullopt, now_.gain_db);
    note_ = chosen.note;
    for_ = now_;
    if (!chosen.refused)
        for_.mode = static_cast<double>(GainMode::set);
    if (chosen.gain_db)
        for_.gain_db = *chosen.gain_db;
    return chosen;
}

} // namespace convolver
