// SPDX-License-Identifier: GPL-2.0-or-later
#include "reverb_notes.hpp"
#include "comparison_edit.hpp"

#include "decimal_text.hpp"
#include "host_log.hpp"

#include <cctype>
#include <cmath>
#include <utility>

namespace convolver {
namespace {
std::string decibels(double db) {
    return detail::fixed_text(std::abs(db), 1) + " dB";
}
// What the box would show as no change.
bool no_change(double db) noexcept {
    return std::abs(db) < 0.05;
}
std::string capital(std::string text) {
    if (!text.empty())
        text[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(text[0])));
    return text;
}
struct LoudnessNote {
    std::string text, advice, brief;
};
// `sound_file`: what plays_a_sound_file() says of the filter that plays;
// `gains`: its figures.
LoudnessNote loudness_note(const HostSettings& s, bool sound_file, const FilterGains& gains,
                           const std::string& name) {
    if (!sound_file)
        return {name + " is a configuration, so it plays as it was designed.",
                {},
                "not for a configuration"};
    if (!gains.level_db)
        return {"Convolver cannot work out how loud " + name + " is, so it plays as it is.",
                {},
                "no loudness for this file"};
    // How far from the input's level it would play, matched as far as it can be.
    const double level = *gains.level_db, match = match_loudness_db(gains), left = level + match;
    LoudnessNote note;
    if (!s.match_loudness) {
        note.text =
            name + " plays " +
            (no_change(level) ? "as loud as"
                              : decibels(level) + (level > 0 ? " louder than" : " quieter than")) +
            " the sound going in at 0 dB Gain.";
        note.advice = "Tick to match it: Gain mode becomes Manual at 0 dB.";
        return note;
    }
    if (s.gain_mode != GainMode::set) {
        note.text = std::string("Match loudness waits for Gain mode Manual: ") +
                    (s.gain_mode == GainMode::no_clipping ? "Clip-safe" : "Auto") +
                    " sets the gain now.";
        note.advice = "Choose Manual to use it.";
        note.brief = "waits for Manual";
        return note;
    }
    if (no_change(match)) {
        note.text = name + " is already as loud as the sound going in.";
        note.brief = "nothing to change";
    } else if (!no_change(left)) {
        note.text = name + " is turned up " + decibels(match) +
                    ", the most Match loudness adds, and still plays " + decibels(left) +
                    " quieter than the sound going in.";
        note.brief = "adds " + decibels(match) + " first, its most";
    } else {
        note.text = name + (match < 0 ? " is turned down " : " is turned up ") + decibels(match) +
                    " to play as loud as the sound going in.";
        note.brief = (match < 0 ? "takes off " : "adds ") + decibels(match) + " first";
    }
    note.advice = "Gain is added to that, and stays when you choose another reverb.";
    return note;
}

std::string width_off(std::size_t in, std::size_t out) {
    return "Width is off for this filter: it needs two inputs and two outputs, each output fed by "
           "the input of its own number. " +
           (in == 2 && out == 2 ? std::string("This one routes them another way.")
                                : "This one is " + std::to_string(in) + " in \u2192 " +
                                      std::to_string(out) + " out.");
}
constexpr const char* width_protected =
    "Width is off while Never play unfiltered sound is on: it could mix one speaker's sound into "
    "another's.";
std::string width_note(const HostFilter& filter, const Configuration& c,
                       const std::optional<HostLayout>& host) {
    const auto why = no_width_reason(filter, host);
    if (why.empty())
        return {};
    const auto dry = dry_signal_rule(filter, host);
    if (dry == HostDrySignal::chosen)
        return width_protected;
    if (dry != HostDrySignal::present && dry != HostDrySignal::filter_counts &&
        dry != HostDrySignal::filter_routes)
        return capital(why) + ", so Width has no effect.";
    const bool each = host && plays_on_each_channel(c, *host);
    return each ? width_off(host->inputs, host->outputs)
                : width_off(c.input_channels, c.output_channels);
}

std::string delay_note(const FilterDelay& delay) {
    if (delay.kind == FilterDelay::Kind::no_filter)
        return {};
    if (const auto why = no_filter_delay_reason(delay); !why.empty())
        return "The filter's delay is not reported: " + why + ".";
    return delay.frames ? std::string() : "This filter has no delay of its own to report.";
}

// The delay of the filter that plays or, compared, of both, in the host's
// time: a filter that does not suit the host may not have its rate.
std::optional<double> delay_told_ms(const FilterDelay& delay, const HostFilter& filter,
                                    const std::optional<HostLayout>& host) {
    const auto& c = filter.filter();
    const int rate = host ? host->sample_rate : c ? c->sample_rate : 0;
    if (!delay.frames || rate <= 0)
        return std::nullopt;
    return 1000.0 * static_cast<double>(delay.frames) / rate;
}

// EDGE-4: during a blind comparison only what is the same whichever of the
// two plays. The reason for no delay can follow the order of the two.
const char* const blind_match = "Not shown during a blind comparison.";
const char* const blind_delay = "The filters' delay is not reported. Reveal says why.";
HostReverb blind_notes(const HostSettings& s, const HostFilter& filter,
                       const std::optional<HostLayout>& host) {
    HostReverb r;
    r.match = blind_match;
    if (s.report_filter_delay) {
        r.delay_ms = delay_told_ms(filter.delay(), filter, host);
        if (!r.delay_ms)
            r.delay_note = blind_delay;
    }
    return r;
}
} // namespace

HostReverb reverb_notes(const HostSettings& s, const HostFilter& filter,
                        const std::optional<HostLayout>& host, const std::string& name) {
    HostReverb r;
    const auto& c = filter.filter();
    const auto match = match_gain(filter, s, host ? host->inputs : c ? c->input_channels : 1);
    if (filter.blind()) {
        r = blind_notes(s, filter, host);
        r.match_gain = match;
        return r;
    }
    r.match_gain = match;
    // Of every filter held, so also while No filter plays, delayed to match.
    if (c && s.report_filter_delay && !(filter.list() && !host)) {
        const auto delay = filter.delay();
        r.delay_note = delay_note(delay);
        if (r.delay_note.empty())
            r.delay_ms = delay_told_ms(delay, filter, host);
    }
    if (c && filter.slot().kind == HostSlotHead::Kind::no_filter) {
        r.match = "No filter plays your sound as it is, so there is nothing to match.";
        r.width_note = "No filter plays your sound as it is, so Width has no effect now.";
        return r;
    }
    if (!c || (filter.list() && !host)) {
        r.match_gain = {.sets = true};
        r.match = s.match_loudness
                      ? "Each reverb file you load will play as loud as the sound going in."
                      : "Tick to play each reverb file as loud as the sound going in.";
        return r;
    }
    const auto& gains = filter.gains();
    if (gains.level_db && s.match_loudness && s.gain_mode == GainMode::set)
        r.adds_db = match_loudness_db(gains);
    // A list says which of its entries are .cfg files, whatever their routing.
    const auto* entry = filter.list_entry();
    auto note =
        loudness_note(s, plays_a_sound_file(*c) && (!entry || entry->sound_file), gains, name);
    r.match = std::move(note.text);
    r.match_advice = std::move(note.advice);
    if (s.match_loudness)
        r.match_brief = std::move(note.brief);
    r.width_note = width_note(filter, *c, host);
    if (r.width_note.empty() && s.width != 1)
        r.width = s.width;
    return r;
}

ReverbNoteTexts reverb_note_texts() {
    ReverbNoteTexts texts;
    const std::string name = "Large stone church, balcony.wav";
    HostSettings s;
    FilterGains gains;
    for (const bool on : {false, true}) {
        s.match_loudness = on;
        for (const auto mode : {GainMode::set, GainMode::estimate, GainMode::no_clipping}) {
            s.gain_mode = mode;
            for (const double level : {99.9, -99.9}) {
                gains.level_db = level;
                auto note = loudness_note(s, true, gains, name);
                texts.match.push_back(std::move(note.text));
                texts.advice.push_back(std::move(note.advice));
                texts.brief.push_back(std::move(note.brief));
            }
        }
    }
    for (const bool sound_file : {true, false}) {
        auto note = loudness_note(s, sound_file, {}, name);
        texts.match.push_back(std::move(note.text));
        texts.brief.push_back(std::move(note.brief));
    }
    texts.match.emplace_back(blind_match);
    texts.width = {width_off(16, 16), width_off(2, 2), width_protected};
    for (const auto kind : {FilterDelay::Kind::shared, FilterDelay::Kind::silent,
                            FilterDelay::Kind::uneven, FilterDelay::Kind::routes_differ,
                            FilterDelay::Kind::filters_differ, FilterDelay::Kind::too_long})
        texts.delay.push_back(delay_note({.kind = kind}));
    texts.delay.emplace_back(blind_delay);
    return texts;
}
} // namespace convolver
