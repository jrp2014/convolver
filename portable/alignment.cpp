// SPDX-License-Identifier: GPL-2.0-or-later
#include "alignment.hpp"
#include "decimal_text.hpp"
#include "host_common.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace convolver {
namespace {
std::size_t delay_at(const std::vector<std::size_t>& delays, std::size_t c) noexcept {
    return c < delays.size() ? delays[c] : 0;
}
// How far the gain of a route to channel `c` may be from the one wanted: a
// route's number holds the channel too, as a float.
double route_rounding(std::size_t c) noexcept {
    return 1e-6 * static_cast<double>(c + 1);
}
bool same_routes(const std::vector<Route>& a, const std::vector<Route>& b) noexcept {
    return std::ranges::equal(a, b, [](const Route& x, const Route& y) {
        return x.channel == y.channel && x.gain == y.gain;
    });
}

} // namespace

std::vector<HostOutputPlay> alignment_of(const HostOutputs& outputs, std::size_t count, int rate) {
    HostOutputs heard;
    heard.settings = outputs.settings;
    if (heard.settings)
        for (auto& s : *heard.settings)
            s.muted = false;
    std::vector<HostOutputPlay> plays;
    plays.reserve(count);
    for (std::size_t c = 0; c < count; ++c)
        plays.push_back(heard.play(c, rate));
    return plays;
}

bool aligns(std::span<const HostOutputPlay> plays) noexcept {
    return std::ranges::any_of(plays, [](const auto& p) { return p != HostOutputPlay{}; });
}

HostOutputs without_alignment(HostOutputs outputs, std::size_t count) {
    if (!outputs.settings)
        outputs.settings.emplace(1);
    for (std::size_t c = 0; c < std::min(count, outputs.settings->size()); ++c) {
        auto& s = (*outputs.settings)[c];
        s.trim_db = s.delay_ms = 0;
        s.inverted = false;
    }
    return outputs;
}

bool is_aligned_copy(const Configuration& copy, const Configuration& original,
                     std::span<const HostOutputPlay> plays) noexcept {
    if (copy.sample_rate != original.sample_rate ||
        copy.input_channels != original.input_channels ||
        copy.output_channels != original.output_channels ||
        copy.channel_mask != original.channel_mask || copy.paths.size() != original.paths.size())
        return false;
    for (std::size_t c = 0; c < copy.input_channels; ++c)
        if (delay_at(copy.input_delays, c) != delay_at(original.input_delays, c))
            return false;
    for (std::size_t c = 0; c < copy.output_channels; ++c)
        if (delay_at(copy.output_delays, c) !=
            delay_at(original.output_delays, c) + play_at(plays, c).delay)
            return false;
    return std::ranges::equal(
        copy.paths, original.paths, [&](const FilterPath& now, const FilterPath& was) {
            return same_routes(now.inputs, was.inputs) &&
                   std::ranges::equal(
                       now.outputs, was.outputs,
                       [&](const Route& a, const Route& b) {
                           const double wanted = b.gain * play_at(plays, b.channel).gain;
                           return a.channel == b.channel &&
                                  std::abs(a.gain - wanted) <= route_rounding(b.channel);
                       }) &&
                   now.impulse == was.impulse;
        });
}

AlignmentTaken take_alignment(const HostFilter& filter, const HostState& next,
                              const HostRequest& request, const std::optional<HostLayout>& host) {
    AlignmentTaken taken;
    const auto copies = [&](const Configuration& now, const Configuration* held) {
        // One output on several channels has no place for the settings of each.
        if (!held || (held->output_channels == 1 && host && host->outputs > 1))
            return false;
        const auto plays = alignment_of(filter.outputs(), held->output_channels, held->sample_rate);
        // Settings that no route plays leave the original as it is.
        return aligns(plays) && is_aligned_copy(now, *held, plays) &&
               !is_aligned_copy(now, *held, {});
    };
    const auto compared = filter.bank();
    const auto copy = [&](const Configuration* now) {
        return now && (copies(*now, filter.filter().get()) ||
                       (compared && std::ranges::any_of(compared->slots, [&](const HostSlot& slot) {
                            return copies(*now, slot.filter.get());
                        })));
    };
    const auto listed = [&](const HostList* list) {
        return list && std::ranges::any_of(
                           *list, [&](const auto& entry) { return copy(entry.filter.get()); });
    };
    // What comes alone, and what is one of several.
    const Configuration* one = next.configuration ? &*next.configuration : nullptr;
    bool among = listed(next.list.get());
    if (next.bank)
        for (const auto& slot : next.bank->slots) {
            if (next.bank->slots.size() == 1)
                one = slot.filter.get();
            else
                among = among || copy(slot.filter.get());
            among = among || listed(slot.list.get());
        }
    const bool chosen = request.kind == HostRequestKind::chosen_file;
    taken.copy = copy(one) || (chosen && among);
    if (!taken.copy)
        return taken;
    const auto refuse = [&](std::string cause, std::string fix) {
        taken.refused = {.problem = std::string(among ? "it holds" : "it is") +
                                    " an aligned copy, which has the trims, delays and "
                                    "polarities set in Speakers already",
                         .cause = std::move(cause),
                         .fix = std::move(fix)};
        return taken;
    };
    if (among)
        return refuse("Its other filters may need the settings, so they cannot go back to "
                      "neutral for all.",
                      "Choose the copy itself, or reset the alignment first.");
    if (chosen && (request.beside || filter.partner()))
        return refuse("Speakers' settings apply to every filter compared, so in this one they "
                      "would apply twice.",
                      filter.partner()
                          ? "Keep one filter alone, then choose the copy with Choose Filter."
                          : "Choose the copy with Choose Filter, or reset the alignment first.");
    if (chosen && !request.before)
        return refuse("This plug-in format cannot take the settings back, so they would apply "
                      "twice.",
                      "Choose the copy in a new instance of Convolver.");
    const auto name = filter_file_name(request);
    taken.note = "The alignment is now in " + (name.empty() ? "the filter" : "“" + name + "”") +
                 ", so Trim, Delay and Polarity are back to neutral here.";
    taken.outputs = without_alignment(filter.outputs(), one->output_channels);
    // A preset from the host is obeyed, whatever it plays at.
    if (!chosen)
        return taken;
    const auto& now = next.settings ? *next.settings : *request.before;
    // Protection as it will be: a preset can bring its own.
    const auto rule = dry_signal_rule(filter, host);
    const bool never =
        next.never_unfiltered.value_or(filter.outputs().never_unfiltered.value_or(false));
    const bool dry = (rule == HostDrySignal::present || rule == HostDrySignal::chosen) && !never;
    if (dry && (request.bypassed || now.mix < 1))
        return refuse("Unfiltered sound is playing, and it would lose the alignment.",
                      request.bypassed ? "Turn Bypass off, then choose the copy again."
                      : next.settings ? "The preset sets Mix below 100%: reset the alignment first."
                                      : "Set Mix to 100% wet, then choose the copy again.");
    // Width mixes the two channels before the output settings. In the
    // copy it mixes them afterwards. Only equal settings commute with it.
    if (dry && one->input_channels == 2 && one->output_channels == 2 &&
        detail::clamp_width(now.width) != 1) {
        const auto plays = alignment_of(filter.outputs(), 2, one->sample_rate);
        if (plays[0] != plays[1])
            return refuse("Width would mix the channels after their different speaker settings "
                          "and change the sound.",
                          next.settings
                              ? "The preset sets Width away from 100%. Reset the alignment first."
                              : "Set Width to 100% (As recorded) and keep it there, then choose "
                                "the copy again.");
    }
    // So is one that brings a Gain of its own.
    if (next.settings)
        return taken;
    // Inverting an already inverted route can make the copy eligible for
    // matching. Its correction would be added on top of the Gain we keep.
    if (now.match_loudness && plays_a_sound_file(*one))
        return refuse(
            "Match loudness would treat the copy as a sound file and could change its level.",
            "Clear Match loudness, then choose the copy again.");
    // What it plays at now, whatever its Gain mode would work out for the copy.
    const auto gain =
        filter.levels(now, host ? host->inputs : filter.filter()->input_channels)[0].total_db();
    if (!gain || *gain < min_gain_db || *gain > max_gain_db)
        return refuse(gain ? "The filter plays at a gain that Gain cannot be set to, so the copy "
                             "would not be as loud."
                           : "The filter that plays is silent.",
                      "Reset the alignment, then choose the copy again.");
    taken.settings = now;
    taken.settings->gain_db = *gain;
    taken.settings->gain_mode = GainMode::set;
    if (now.gain_mode != GainMode::set)
        taken.note += " Gain is Manual at " + detail::signed_text(detail::fixed_text(*gain, 1)) +
                      " dB, the level you aligned at: " + gain_mode_name(now.gain_mode) +
                      " would work out another for this filter.";
    // EDGE-14: the copy is a configuration, so what the match took off is in Gain now.
    else if (now.match_loudness && std::abs(match_loudness_db(filter.gains())) >= .05)
        taken.note += " Gain is " + detail::signed_text(detail::fixed_text(*gain, 1)) +
                      " dB, the level you aligned at: Match loudness does not act on this "
                      "filter.";
    return taken;
}
} // namespace convolver
