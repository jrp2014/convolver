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

// A change in level too small to hear or to mention.
constexpr double unheard_db = 0.05;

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

// What Gain was before a note's change, to end it.
std::string it_was(GainMode mode, double gain_db) {
    return " It was " +
           (mode == GainMode::set ? decibels(gain_db, min_gain_db)
                                  : std::string("set to ") + short_name(mode)) +
           ".";
}
} // namespace

std::optional<double> too_loud_db(const HostSettings& s, const FilterGains& gains) noexcept {
    if (s.gain_mode != GainMode::set || !same_gain(s.gain_db, 0) || !gains.estimate_db ||
        !(*gains.estimate_db < -loud_file_db) || (s.match_loudness && gains.level_db))
        return std::nullopt;
    return -*gains.estimate_db;
}

HostSettings with_match_loudness(HostSettings s, const MatchGain& match, bool on) noexcept {
    if (on == s.match_loudness)
        return s;
    // Removing more attenuation than Manual can take over would raise
    // the level. Keep both the match and Gain as they were. Not for a filter
    // as loud as its input, whose figure may be a rounding error below 0.
    if (!on && s.gain_mode == GainMode::set &&
        s.gain_db + match.keeps_db <= min_gain_db - unheard_db)
        return s;
    s.match_loudness = on;
    if (on && match.sets) {
        s.gain_mode = GainMode::set;
        s.gain_db = 0;
    } else if (on && match.lowers && s.gain_mode == GainMode::set) {
        s.gain_db = std::min(s.gain_db, 0.);
    } else if (!on && s.gain_mode == GainMode::set) {
        s.gain_db = std::clamp(s.gain_db + match.keeps_db, min_gain_db, max_gain_db);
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
    return "Gain is " + decibels(gain_db, min_gain_db) + ", the level you compared at." +
           it_was(mode_before, gain_before_db);
}

namespace {
// EDGE-14: the note once Match loudness is ticked, or cleared with Gain now
// `gain_db`, which plays `off_db` from the level heard.
std::string matched_note(GainMode before, double before_db) {
    return "Match loudness set Gain to 0 dB." + it_was(before, before_db);
}
constexpr const char* match_kept =
    "Match loudness stays on. Keeping this level would need Gain below −100 dB.";
std::string unmatched_note(double gain_db, double off_db, double before_db, bool same_level) {
    // Gain stopped at its upper limit. Another filter compared may drop further,
    // and No Filter, which Gain does not act on, not at all.
    if (!same_level && off_db <= -unheard_db)
        return "Stopped at " + decibels(gain_db, 0) + ", at least " + decibels(-off_db, 0) +
               " short of keeping the level." + it_was(GainMode::set, before_db);
    if (!same_level)
        return "Gain is " + decibels(gain_db, min_gain_db) +
               ", so that neither filter gets louder." + it_was(GainMode::set, before_db);
    if (std::abs(off_db) >= unheard_db)
        return "Stopped at " + decibels(gain_db, 0) + ": the filter plays " +
               decibels(std::abs(off_db), 0) + (off_db < 0 ? " quieter" : " louder") +
               " than it did." + it_was(GainMode::set, before_db);
    return "Gain is " + decibels(gain_db, min_gain_db) + ", which keeps the level you heard." +
           it_was(GainMode::set, before_db);
}
} // namespace

std::vector<std::string> gain_rule_texts() {
    return {too_loud_note(199.9),
            manual_gain(GainMode::no_clipping, -199.9, 0).note,
            manual_gain(GainMode::no_clipping, -99.9, -99.9).note,
            manual_gain(GainMode::no_clipping, 199.9, -99.9).note,
            kept_gain_note(-99.9, GainMode::no_clipping, 0),
            matched_note(GainMode::no_clipping, 0),
            match_kept,
            unmatched_note(-99.9, 0, -99.9, true),
            unmatched_note(-99.9, 0, -99.9, false),
            unmatched_note(max_gain_db, -23.9, max_gain_db, true),
            unmatched_note(max_gain_db, -23.9, max_gain_db, false)};
}

void ManualGainNote::read(std::uint64_t filter, GainMode reported,
                          const std::optional<double>& played_db, double mode, double gain_db,
                          bool match_loudness) {
    now_ = {filter, mode, gain_db, match_loudness};
    reported_ = reported;
    played_db_ = played_db;
    if (!note_.empty() &&
        !(now_.filter == for_.filter && now_.mode == for_.mode &&
          now_.match_loudness == for_.match_loudness && same_gain(now_.gain_db, for_.gain_db)))
        note_.clear();
    const auto before = std::exchange(before_, std::nullopt);
    if (before && std::isfinite(gain_db) && std::isfinite(before->gain_db) &&
        std::isfinite(before->mode) && before->mode >= -0.5 &&
        before->mode < static_cast<double>(gain_mode_count) &&
        !(before->mode == mode && same_gain(before->gain_db, gain_db))) {
        const auto rounded = std::lround(before->mode);
        if (rounded >= 0 && rounded < static_cast<long>(gain_mode_count)) {
            note_ = kept_gain_note(gain_db, static_cast<GainMode>(rounded), before->gain_db);
            for_ = now_;
        }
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

ManualGain ManualGainNote::match_loudness(const MatchGain& match, bool on) {
    ManualGain chosen;
    // As read(): a mode or Gain the host cannot give is left alone.
    if (!std::isfinite(now_.mode) || !std::isfinite(now_.gain_db))
        return chosen;
    HostSettings before;
    before.gain_mode = static_cast<GainMode>(std::lround(now_.mode));
    before.gain_db = now_.gain_db;
    before.match_loudness = !on;
    const auto after = with_match_loudness(before, match, on);
    if (after.match_loudness != on) {
        chosen.refused = true;
        chosen.note = match_kept;
        note_ = chosen.note;
        for_ = now_;
        return chosen;
    }
    // At the upper limit the box can change the sound even if Gain
    // already reads +24 dB. Leave automatic modes alone.
    const double off_db = after.gain_db - before.gain_db - match.keeps_db;
    if (after.gain_mode == before.gain_mode && same_gain(after.gain_db, before.gain_db) &&
        (on || after.gain_mode != GainMode::set || std::abs(off_db) < unheard_db))
        return chosen;
    chosen.gain_db = after.gain_db;
    chosen.note = on ? matched_note(before.gain_mode, before.gain_db)
                     : unmatched_note(after.gain_db, off_db, before.gain_db, match.same_level);
    note_ = chosen.note;
    for_ = {now_.filter, static_cast<double>(after.gain_mode), after.gain_db, on};
    return chosen;
}

} // namespace convolver
