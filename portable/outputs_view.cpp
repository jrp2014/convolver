// SPDX-License-Identifier: GPL-2.0-or-later
#include "outputs_view.hpp"
#include "advice.hpp"
#include "alignment.hpp"
#include "decimal_text.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <cctype>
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
std::string speaker_name(const HostWindowFacts& facts, std::size_t c) {
    return view::speaker_name(facts.outputs, facts.speaker_settings, c);
}
// "Left treble", "Left treble and Out 6", "Left treble, Out 6 and Out 7".
std::string listed(const std::vector<std::string>& names) {
    return detail::join_words(names);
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

std::string speaker_name(const std::vector<HostOutput>& outputs, const HostOutputs& own,
                         std::size_t c) {
    if (auto name = setting_of(own, c).name; !name.empty())
        return name;
    return c < outputs.size() && !outputs[c].speaker.empty() ? outputs[c].speaker : number_name(c);
}

bool speakers_named(const HostWindowFacts& facts) {
    const auto& own = facts.speaker_settings.settings;
    return std::ranges::any_of(facts.outputs,
                               [](const HostOutput& o) { return !o.speaker.empty(); }) ||
           (own && std::ranges::any_of(*own, [](const auto& s) { return !s.name.empty(); }));
}

OutputsContent outputs_content(const HostWindowFacts& facts, const OutputMeterContent& meters) {
    OutputsContent content;
    const auto& own = facts.speaker_settings;
    content.summary = meters.available ? meters.summary : std::string(no_levels_yet);
    content.over = meters.over;
    content.input = meters.input;
    content.input_help = meters.input_help;
    content.input_over = meters.input_over;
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
        row.title = row.name + (row.number.empty() ? "" : " \u00b7 " + row.number);
        if (c < facts.outputs.size())
            row.feed = facts.outputs[c].feed;
        if (const auto at = std::ranges::find(meters.rows, number, &OutputMeterRow::name);
            at != meters.rows.end()) {
            row.level = at->level;
            row.active = at->active;
            row.bar = at->bar;
            row.bar_peak = at->bar_peak;
        }
        // The box says that it is muted.
        auto shown = own;
        row.muted = setting_of(own, c).muted;
        if (row.muted)
            (*shown.settings)[c].muted = false;
        row.adjusted = detail::output_words(c, shown, facts.sample_rate);
        row.soloed = std::ranges::binary_search(own.soloed, c);
        row.silenced = content.soloed && !row.soloed;
        for (const auto& part : {row.feed, row.adjusted,
                                 std::string(row.muted      ? "muted"
                                             : row.silenced ? "silent: another is soloed"
                                                            : "")})
            if (!part.empty())
                row.details += (row.details.empty() ? "" : " \u00b7 ") + part;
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

std::size_t selected_row(const OutputsContent& content, std::size_t output) {
    return output < content.rows.size() ? output : 0;
}

OutputsUpdate outputs_update(const std::optional<OutputsContent>& shown,
                             const OutputsContent& now) {
    if (!shown)
        return {.lay_out = true, .announce = false};
    // A row's name is as wide as its words.
    return {.lay_out = !std::ranges::equal(shown->rows, now.rows, {}, &OutputRow::title,
                                           &OutputRow::title),
            .announce = now.over && !shown->over};
}

SpeakersTab speakers_tab(const HostWindowFacts& facts, const OutputsContent& content, bool beside) {
    const std::string name = workspace_name(Workspace::speakers, content.named);
    const auto muted = muted_words(facts);
    SpeakersTab tab;
    tab.title = (content.over    ? "\u26a0 "
                 : muted.empty() ? ""
                                 : "\u2022 ") +
                (beside ? workspace_name(Workspace::response, content.named) : name);
    if (content.over)
        tab.help = "Samples went over full scale: " + name + " says what to do.";
    if (!muted.empty())
        tab.help += (tab.help.empty() ? "" : " ") + muted;
    return tab;
}

DelayUnit& chosen_delay_unit() {
    static DelayUnit unit = DelayUnit::ms;
    return unit;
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
    content.name = setting.name;
    content.name_hint = view::speaker_name(facts.outputs, {}, output);
    const auto labelled = [&](const char* what) { return std::string(what) + ", " + name; };
    content.trim_label = labelled(words::trim);
    content.delay_label = labelled(words::delay);
    content.polarity_label = labelled(words::polarity);
    content.name_label = labelled(words::name);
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
    OutputEdit edit;
    edit.kind = OutputEdit::Kind::name;
    edit.output = output;
    edit.name = std::string(detail::trim_ascii(text));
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
    // What starts to sound comes first: a small window may show only the
    // start of a long list.
    question.text = "This ";
    if (!unmuted.empty()) {
        question.text += "unmutes ";
        question.text += listed(unmuted);
        question.text += ". It ";
    }
    question.text += "removes: ";
    question.text += adjusted;
    question.text += '.';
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

std::optional<OutputQuestion> question_now(const OutputQuestion& asked,
                                           const HostWindowFacts& facts) {
    if (asked.edit.kind == OutputEdit::Kind::protect)
        return facts.speaker_settings.never_unfiltered.value_or(false)
                   ? std::optional(unprotect_question())
                   : std::nullopt;
    return reset_question(facts, asked.edit.kind == OutputEdit::Kind::reset
                                     ? std::optional(asked.edit.output)
                                     : std::nullopt);
}

namespace {
// "Left treble is soloed: …"; empty for no solo.
std::string solo_words(const HostWindowFacts& facts) {
    const auto& soloed = facts.speaker_settings.soloed;
    if (soloed.empty())
        return {};
    std::vector<std::string> names;
    names.reserve(soloed.size());
    for (const auto c : soloed)
        names.push_back(speaker_name(facts, c));
    return listed(names) + (names.size() == 1 ? " is" : " are") +
           " soloed: the other speakers are silent, in exports too.";
}
} // namespace

std::optional<OutputsNotice> outputs_notice(const HostWindowFacts& facts) {
    OutputsNotice notice;
    if (facts.outputs_note.empty()) {
        notice.text = solo_words(facts);
        if (notice.text.empty())
            return std::nullopt;
        notice.button = words::clear_solo;
        notice.edit.kind = OutputEdit::Kind::clear_solo;
        return notice;
    }
    // First, as clearing the solo may be what makes it heard.
    notice.text = facts.outputs_note;
    notice.shows_outputs = true;
    notice.edit.kind = OutputEdit::Kind::note_read;
    notice.button =
        std::string("Show ") + workspace_name(Workspace::speakers, speakers_named(facts));
    return notice;
}

std::optional<TopMessage> outputs_message(std::optional<TopMessage> message,
                                          const HostWindowFacts& facts, bool outputs_shown) {
    const auto notice = outputs_notice(facts);
    if (!notice || (outputs_shown && !notice->shows_outputs))
        return message;
    const auto soloed = notice->shows_outputs && !outputs_shown ? solo_words(facts) : std::string();
    if (message) {
        for (const auto& text : {notice->text, soloed})
            if (!text.empty())
                message->note += (message->note.empty() ? "" : "\n") + text;
        return message;
    }
    TopMessage m;
    m.headline = notice->text;
    m.note = soloed;
    m.button = outputs_shown ? words::ok : notice->button;
    // What a load did to a mute can be heard, so it is said as a warning is.
    m.kind = notice->shows_outputs ? TopKind::warning : TopKind::notice;
    m.action = notice->shows_outputs ? WindowAction::show_speakers : WindowAction::clear_solo;
    return m;
}

namespace {
// The most bytes that adjusted_words() gives, two lines in the narrowest
// window, and the most of a name in it: an output with every setting then
// fits, and a name without a space is no wider than a line.
constexpr std::size_t most_adjusted = 140;
constexpr std::size_t most_name_adjusted = 30;
void shorten_name(std::string& name) {
    if (name.size() <= most_name_adjusted)
        return;
    std::size_t end = 0;
    while (const auto length = detail::utf8_character_length(std::string_view(name).substr(end))) {
        if (end + length > most_name_adjusted)
            break;
        end += length;
    }
    name.resize(end);
    name += "\u2026";
}
std::string and_more(std::size_t count) {
    if (count == 0)
        return {};
    // Appended piece by piece: GCC 12.3 warns wrongly of a sum (CI-118).
    std::string more = "; and ";
    more += std::to_string(count);
    more += " more";
    return more;
}
} // namespace

AdjustedWords adjusted_words(const HostWindowFacts& facts) {
    const auto& own = facts.speaker_settings;
    HostOutputs shorter = own;
    const auto held = own.settings ? own.settings->size() : 0;
    std::vector<std::string> texts, wholes;
    for (std::size_t c = 0; c < held; ++c) {
        auto whole = detail::outputs_words(own, facts.sample_rate, c, c + 1);
        if (whole.empty())
            continue;
        shorten_name((*shorter.settings)[c].name);
        auto text = detail::outputs_words(shorter, facts.sample_rate, c, c + 1);
        if (!facts.outputs.empty() && c >= facts.outputs.size())
            for (auto* words : {&text, &whole})
                *words += " (not used by this filter)";
        texts.push_back(std::move(text));
        wholes.push_back(std::move(whole));
    }
    if (texts.empty())
        return {"No speaker is adjusted.", "No speaker is adjusted.", false};
    AdjustedWords words{texts[0], wholes[0], true};
    std::size_t shown = 1;
    for (std::size_t i = 1; i < texts.size(); ++i) {
        words.whole += "; " + wholes[i];
        const auto next = "; " + texts[i];
        if (shown == i && words.text.size() + next.size() + and_more(texts.size() - i - 1).size() <=
                              most_adjusted) {
            words.text += next;
            ++shown;
        }
    }
    words.text += and_more(texts.size() - shown);
    return words;
}

std::string adjusted_words_room() {
    // One output with every setting.
    std::string room = "Out 16, Left surround treble: muted, -24.0 dB, 50.00 ms (9600 samples), "
                       "inverted (not used by this filter)";
    return room.append(most_adjusted > room.size() ? most_adjusted - room.size() : 0, 'n');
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

OutputsLine outputs_line(const HostWindowFacts& facts, const OutputsContent& content,
                         const std::optional<HostMeters>& meters, const Advice& refused) {
    if (!refused.empty()) {
        // "the trim of Out 5 must be…": as sentences of its own.
        auto text = detail::as_sentence(refused.problem);
        for (const auto& more : {refused.cause, refused.fix})
            if (!more.empty())
                text += (text.empty() ? "" : " ") + more;
        return {text, text, true};
    }
    if (const auto soloed = solo_words(facts); !soloed.empty())
        return {soloed, soloed, true};
    if (auto waits = waiting_note(meters); !waits.empty())
        return {waits, waits, false};
    if (content.over)
        return {content.input_over ? input_clip_note() : clip_note(), clip_advice(), true};
    if (!content.unused.empty())
        return {content.unused, content.unused, false};
    return {meter_note(), meter_help(), false};
}

std::vector<std::string> outputs_line_texts() {
    HostMeters meters;
    meters.waiting = 1;
    std::vector<std::string> texts{meter_note(), clip_note(), input_clip_note(),
                                   waiting_note(meters)};
    for (const auto& typed :
         {typed_trim(max_host_outputs - 1, "24"), typed_delay(max_host_outputs - 1, "-1", {}, 0),
          typed_delay(0, "1", DelayUnit::samples, 0), typed_name(max_host_outputs - 1, "\x01")})
        texts.push_back(outputs_line({}, {}, std::nullopt, typed.refused).text);
    return texts;
}

AlignedCopyItem aligned_copy_item(const HostWindowFacts& facts) {
    // A .cfg is read with its IR files; HostWindowFacts has none for a filter
    // that came with the project.
    if (facts.filter_path.empty() || facts.filter_files.size() < 2 ||
        pair_or_folder(facts.filter_path))
        return {false, "choose a .cfg first"};
    const bool has_alignment = [&] {
        if (facts.sample_rate > 0)
            return convolver::aligns(
                alignment_of(facts.speaker_settings, max_host_outputs, facts.sample_rate));
        if (!facts.speaker_settings.settings)
            return false;
        const auto& settings = *facts.speaker_settings.settings;
        const auto count = std::min(max_host_outputs, settings.size());
        return std::ranges::any_of(std::span(settings).first(count), [](const auto& s) {
            return s.trim_db != 0 || s.delay_ms > 0 || s.inverted;
        });
    }();
    if (!has_alignment)
        return {false, "set a trim, delay or polarity in Speakers first"};
    return {true, "Writes a new .cfg with the trims, delays and polarities set in Speakers, for "
                  "this and other programs. " +
                      file_name(facts.filter_path) + " stays as it is."};
}

AlignedCopyMessage aligned_copy_refused(const Advice& why) {
    return {"No aligned copy was saved", detail::as_sentence(detail::advice_line(why)), {}};
}

AlignedCopyMessage files_refused(const Advice& why) {
    auto title = detail::as_sentence(why.problem);
    if (title.ends_with('.'))
        title.pop_back(); // Its full stop.
    return {std::move(title), why.cause + " " + why.fix, {}};
}

AlignedCopyMessage aligned_copy_saved(const HostWindowFacts& facts, const std::string& path) {
    const auto name = file_name(path);
    AlignedCopyMessage message;
    message.title = "Use “" + name + "” here now?";
    message.text = "It is saved beside " + file_name(facts.filter_path) +
                   ", with the trims, delays and polarities set in Speakers. Used here, it plays "
                   "as the speakers do now: those settings go back to neutral, as it holds them, "
                   "and Gain stays as loud as it is, in Manual.";
    if (const auto muted = muted_words(facts); !muted.empty())
        message.text += " " + muted + " A .cfg cannot hold a mute, so it is not in the copy.";
    message.button = "Use the Copy";
    return message;
}

const char* const mute_help =
    "Silences this speaker, under Bypass too, and is saved with the project. The host's own "
    "bypass goes round Convolver, so it plays a muted speaker. While a new filter is on its way, "
    "unmuting waits for it, for up to 3 seconds.";
const char* const solo_help =
    "Plays only the speakers soloed, in exports too. It lasts until you clear it or reopen the "
    "project, and never unmutes a speaker.";
const char* const trim_help =
    "Lowers this speaker by up to 24 dB. To raise one, lower the others and raise Gain, in "
    "Manual. While a "
    "new filter is on its way, a raised trim waits for it, for up to 3 seconds.";
const char* const delay_help =
    "Delays this speaker by up to 50 ms, in whole samples. To play one earlier, delay the others.";
const char* const polarity_help =
    "Inverted turns this speaker's signal upside down, at the same level.";
const char* const name_help =
    "What this speaker is called, in this project. Without one it keeps the filter's name for it.";
const char* const reset_alignment_help =
    "Removes this speaker's mute, trim, delay and polarity, after asking. Its name stays.";
const char* const reset_all_help =
    "Removes every speaker's mute, trim, delay and polarity, after asking. The names stay. "
    "To keep the alignment in a .cfg, choose Save Aligned Copy… from the Choose Filter menu first.";
const char* const clear_solo_help = "Plays every speaker that is not muted again.";
const char* const never_unfiltered_help =
    "Bypass plays silence, and Mix below 100% adds nothing unfiltered. Tick it when a speaker "
    "driver, such as a tweeter, is connected directly. The host's own bypass goes round "
    "Convolver, so this cannot hold there.";
} // namespace convolver::view
