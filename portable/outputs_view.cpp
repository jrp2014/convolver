// SPDX-License-Identifier: GPL-2.0-or-later
#include "outputs_view.hpp"
#include "decimal_text.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <span>
#include <utility>

namespace convolver::view {
namespace {
HostOutputSettings setting_of(const HostOutputs& outputs, std::size_t c) {
    return outputs.settings && c < outputs.settings->size() ? (*outputs.settings)[c]
                                                            : HostOutputSettings{};
}
bool aligns(const HostOutputSettings& s) {
    return s.muted || s.inverted || s.trim_db != 0 || s.delay_ms != 0;
}
std::string number_name(std::size_t c) {
    return "Out " + std::to_string(c + 1);
}
// The filter's or the host's label for output `c`; empty for none.
std::string label_of(const HostWindowFacts& facts, std::size_t c) {
    return c < facts.outputs.size() ? facts.outputs[c].speaker : std::string();
}
std::string speaker_name(const HostWindowFacts& facts, std::size_t c) {
    if (auto own = setting_of(facts.speaker_settings, c).name; !own.empty())
        return own;
    auto label = label_of(facts, c);
    return label.empty() ? number_name(c) : label;
}
// "Left treble", "Left treble and Out 6", "Left treble, Out 6 and Out 7".
std::string listed(const std::vector<std::string>& names) {
    std::string text;
    for (std::size_t i = 0; i < names.size(); ++i)
        text += (i == 0 ? "" : i + 1 == names.size() ? " and " : ", ") + names[i];
    return text;
}
std::string trim_number(double db) {
    return detail::signed_text(detail::fixed_text(db, 1));
}
// To a thousandth, finer than a sample at any rate a host runs at.
std::string ms_number(double ms) {
    auto text = detail::fixed_text(ms, 3);
    text.erase(text.find_last_not_of('0') + 1);
    if (text.ends_with('.'))
        text.pop_back();
    return text;
}
std::string sample_words(std::size_t samples) {
    return std::to_string(samples) + (samples == 1 ? " sample" : " samples");
}
std::optional<double> number_in(std::string_view text) {
    constexpr auto most = std::numeric_limits<double>::max();
    return typed_value(text, -most, most);
}
TypedOutput checked(OutputEdit edit) {
    if (auto why = output_edit_error(edit); !why.empty())
        return {std::nullopt, std::move(why)};
    return {std::move(edit), {}};
}
} // namespace

OutputsContent outputs_content(const HostWindowFacts& facts, const OutputMeterContent& meters) {
    OutputsContent content;
    const auto& own = facts.speaker_settings;
    content.summary = meters.available ? meters.summary : std::string(no_levels_yet);
    content.over = meters.over;
    content.soloed = !own.soloed.empty();
    content.never_unfiltered = own.never_unfiltered.value_or(false);
    content.adjusted = own.settings && std::ranges::any_of(*own.settings, aligns);
    const auto count = facts.outputs.empty() ? meters.rows.size() : facts.outputs.size();
    for (std::size_t c = 0; c < count; ++c) {
        OutputRow row;
        row.output = c;
        row.name = speaker_name(facts, c);
        const auto number = number_name(c);
        if (row.name != number) {
            row.number = number;
            content.named = true;
        }
        if (c < facts.outputs.size())
            row.feed = facts.outputs[c].feed;
        if (const auto at = std::ranges::find(meters.rows, number, &OutputMeterRow::name);
            at != meters.rows.end()) {
            row.level = at->level;
            row.active = at->active;
        }
        // The box says that it is muted.
        auto shown = own;
        row.muted = setting_of(own, c).muted;
        if (row.muted)
            (*shown.settings)[c].muted = false;
        row.adjusted = detail::output_words(c, shown, facts.sample_rate);
        row.soloed = std::ranges::binary_search(own.soloed, c);
        row.silenced = content.soloed && !row.soloed;
        row.mute_label = std::string(words::mute) + ", " + row.name;
        row.solo_label = std::string(words::solo) + ", " + row.name;
        content.rows.push_back(std::move(row));
    }
    if (!facts.outputs.empty())
        if (const auto rest = detail::outputs_words(own, facts.sample_rate, facts.outputs.size());
            !rest.empty())
            content.unused = "Not used by this filter: " + rest + ".";
    return content;
}

AdjustContent adjust_content(const HostWindowFacts& facts, std::size_t output, DelayUnit unit) {
    const auto setting = setting_of(facts.speaker_settings, output);
    const auto name = speaker_name(facts, output);
    AdjustContent content;
    content.heading = "Adjust " + name;
    content.trim = trim_number(setting.trim_db);
    const auto ms = ms_number(setting.delay_ms);
    const bool rated = facts.sample_rate > 0;
    const auto samples = facts.speaker_settings.play(output, facts.sample_rate).delay;
    if (unit == DelayUnit::ms) {
        content.delay = ms;
        if (rated)
            content.delay_other = sample_words(samples);
    } else {
        content.delay = rated ? std::to_string(samples) : std::string();
        content.delay_other = ms + " ms";
    }
    content.inverted = setting.inverted;
    content.adjusted = aligns(setting);
    const auto labelled = [&](const char* what) { return std::string(what) + ", " + name; };
    content.trim_label = labelled(words::trim);
    content.delay_label = labelled(words::delay);
    content.polarity_label = labelled(words::polarity);
    content.reset_label = labelled("Reset Alignment");
    return content;
}

TypedOutput typed_trim(std::size_t output, std::string_view text) {
    const auto db = number_in(text);
    if (!db)
        return {};
    OutputEdit edit;
    edit.kind = OutputEdit::Kind::trim;
    edit.output = output;
    edit.value = std::round(*db * 10) / 10 + 0.; // No negative zero.
    return checked(std::move(edit));
}

TypedOutput typed_delay(std::size_t output, std::string_view text, DelayUnit unit,
                        int sample_rate) {
    const auto typed = number_in(text);
    if (!typed)
        return {};
    OutputEdit edit;
    edit.kind = OutputEdit::Kind::delay;
    edit.output = output;
    edit.value = *typed + 0.;
    if (unit == DelayUnit::samples) {
        if (sample_rate <= 0)
            return {std::nullopt,
                    {.problem = "a delay in samples needs the host's sample rate",
                     .cause = "The host has not started the plug-in yet.",
                     .fix = "Enter the delay in ms, or start playback first."}};
        edit.value = std::round(*typed) * 1000 / sample_rate + 0.;
    }
    return checked(std::move(edit));
}

TypedOutput typed_name(std::size_t output, std::string_view text) {
    constexpr std::string_view spaces = " \t\r\n";
    const auto from = std::min(text.size(), text.find_first_not_of(spaces));
    text.remove_prefix(from);
    text = text.substr(0, text.find_last_not_of(spaces) + 1);
    OutputEdit edit;
    edit.kind = OutputEdit::Kind::name;
    edit.output = output;
    edit.name = std::string(text);
    return checked(std::move(edit));
}

std::optional<OutputQuestion> reset_question(const HostWindowFacts& facts,
                                             std::optional<std::size_t> output) {
    const auto& own = facts.speaker_settings;
    const auto held = own.settings ? own.settings->size() : 0;
    const auto first = output.value_or(0), last = output ? *output + 1 : held;
    std::vector<std::string> unmuted;
    for (auto c = first; c < std::min(last, held); ++c)
        if (setting_of(own, c).muted)
            unmuted.push_back(speaker_name(facts, c));
    const auto adjusted = detail::outputs_words(own, facts.sample_rate, first, last);
    if (adjusted.empty())
        return std::nullopt;
    OutputQuestion question;
    question.title = output ? "Reset the alignment of " + speaker_name(facts, *output) + "?"
                            : "Reset the alignment of every speaker?";
    question.text = "This removes: " + adjusted + ".";
    if (!unmuted.empty()) {
        question.text += ' ';
        question.text += listed(unmuted);
        question.text += " will play again.";
    }
    question.button = "Reset";
    question.edit.kind = output ? OutputEdit::Kind::reset : OutputEdit::Kind::reset_all;
    question.edit.output = first;
    return question;
}

OutputQuestion unprotect_question() {
    OutputQuestion question;
    question.title = "Allow unfiltered sound?";
    question.text = "Bypass, and Mix below 100%, will play the input unfiltered through every "
                    "speaker. Don't do this with a tweeter connected directly.";
    question.button = "Allow";
    question.edit.kind = OutputEdit::Kind::protect;
    question.edit.on = false;
    return question;
}

std::optional<OutputsNotice> outputs_notice(const HostWindowFacts& facts) {
    const auto& soloed = facts.speaker_settings.soloed;
    OutputsNotice notice;
    if (!soloed.empty()) {
        std::vector<std::string> names;
        names.reserve(soloed.size());
        for (const auto c : soloed)
            names.push_back(speaker_name(facts, c));
        notice.text = listed(names) + (names.size() == 1 ? " is" : " are") +
                      " soloed: the other speakers are silent, in exports too.";
        notice.button = words::clear_solo;
        notice.edit.kind = OutputEdit::Kind::clear_solo;
        return notice;
    }
    if (facts.outputs_note.empty())
        return std::nullopt;
    notice.text = facts.outputs_note;
    notice.shows_outputs = true;
    notice.edit.kind = OutputEdit::Kind::note_read;
    const auto& own = facts.speaker_settings.settings;
    const bool named =
        std::ranges::any_of(facts.outputs,
                            [](const HostOutput& o) { return !o.speaker.empty(); }) ||
        (own && std::ranges::any_of(*own, [](const auto& s) { return !s.name.empty(); }));
    notice.button = std::string("Show ") + workspace_name(Workspace::speakers, named);
    return notice;
}

std::string muted_words(const HostWindowFacts& facts) {
    const auto& own = facts.speaker_settings.settings;
    // An output the filter lacks is silent whatever its settings say.
    const auto count = facts.outputs.empty() ? max_host_outputs : facts.outputs.size();
    std::vector<std::string> names;
    for (std::size_t c = 0; own && c < std::min(own->size(), count); ++c)
        if ((*own)[c].muted)
            names.push_back(speaker_name(facts, c));
    if (names.empty())
        return {};
    return listed(names) + (names.size() == 1 ? " is muted." : " are muted.");
}

std::string waiting_note(const std::optional<HostMeters>& meters) {
    return meters && meters->waiting
               ? "A new filter is about to play. Until it does, no speaker gets louder: one you "
                 "unmute, or whose trim you raise, waits for it."
               : std::string();
}

std::string bypass_note(const HostWindowFacts& facts, bool bypassed) {
    const auto& own = facts.speaker_settings.settings;
    return bypassed && own && std::ranges::any_of(*own, aligns)
               ? "The alignment still applies while bypassed."
               : std::string();
}

const char* const mute_help =
    "Silences this speaker, under Bypass too, and is saved with the project. The host's own "
    "bypass goes round Convolver, so it plays a muted speaker. While a new filter is on its way, "
    "unmuting waits for it, for up to 3 seconds.";
const char* const solo_help =
    "Plays only the speakers soloed, in exports too. It lasts until you clear it or reopen the "
    "project, and never unmutes a speaker.";
const char* const trim_help =
    "Lowers this speaker by up to 24 dB. To raise one, lower the others and raise Gain. While a "
    "new filter is on its way, a raised trim waits for it, for up to 3 seconds.";
const char* const delay_help =
    "Delays this speaker by up to 50 ms, in whole samples. To play one earlier, delay the others.";
const char* const polarity_help =
    "Inverted turns this speaker's signal upside down, at the same level.";
const char* const never_unfiltered_help =
    "Bypass plays silence, and Mix below 100% adds nothing unfiltered. Tick it when a speaker "
    "driver, such as a tweeter, is connected directly. The host's own bypass goes round "
    "Convolver, so this cannot hold there.";
} // namespace convolver::view
