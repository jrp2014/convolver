// SPDX-License-Identifier: GPL-2.0-or-later
#include "summary.hpp"
#include "host_log.hpp"
#include "window_model.hpp"
#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

namespace convolver::window {
namespace {
std::uint32_t along(double part) {
    return static_cast<std::uint32_t>(std::lround(std::clamp(part, 0.0, 1.0) * whole));
}
// The longest of the texts a note can show.
std::string longest(const std::vector<std::string>& texts) {
    std::string most;
    for (const auto& text : texts)
        if (text.size() > most.size())
            most = text;
    return most;
}
// The message above the settings, with what a load did to the speakers.
std::optional<view::TopMessage> message_of(const view::WindowContent& content) {
    return view::outputs_message(view::top_message(content), content, true);
}
std::uint32_t entry_of(const SettingNow& now) {
    if (now.entries.empty() || !(now.value > 0))
        return 0;
    return static_cast<std::uint32_t>(
        std::min<double>(std::round(now.value), static_cast<double>(now.entries.size() - 1)));
}
} // namespace

Summary summary_of(const HostReport* report, const SettingsNow& settings, bool bypassed) {
    // This window can load a file; it lists no examples yet.
    const view::WindowContent content = view::window_content(report, true, view::Examples::none);
    Summary s;
    s.filter = content.filter_name;
    s.description = view::filter_description(content);
    s.bypass = bypassed;
    if (const auto aligned = view::bypass_note(content, bypassed); !aligned.empty())
        s.description += (s.description.empty() ? "" : " · ") + aligned;
    s.status = content.status_name;
    s.status_help = content.status_help;
    s.bypass_help = content.bypass_help;
    if (const auto top = message_of(content)) {
        s.headline = top->kind == view::TopKind::notice
                         ? top->headline
                         : std::string(view::kind_word(top->kind)) + ": " + top->headline;
        s.plays = top->plays;
        s.reason = top->reason;
        s.fix = top->fix;
        s.cause = top->cause;
        s.note = top->note;
    }

    // The rows, as the other windows fill theirs (the Windows window's
    // read_settings()). A host's change of mode can arrive before the
    // report that goes with it: a mode's figure and note are shown only
    // with that mode's report.
    namespace words = view::words;
    const auto display = view::gain_display(settings.gain_mode.value, content.reported_gain_mode);
    const bool automatic = display != view::GainDisplay::manual;
    const bool pending = display == view::GainDisplay::pending;

    s.gain.name = words::gain;
    s.gain.unit = words::gain_unit;
    s.gain.slider_help = view::slider_help(words::gain, "Ctrl-click");
    s.gain.takes = !automatic;
    if (automatic) {
        // The gain the mode plays, where the report gives it; the slider
        // stays where Manual left it otherwise.
        s.gain.position = along(view::gain_position(
            !pending && content.gain_played_db ? *content.gain_played_db : settings.gain.value));
        s.gain.text = pending ? "…" : content.gain_played;
        s.gain.spoken = pending ? view::pending_gain_help
                        : content.gain_played.empty()
                            ? content.gain_note
                            : view::spoken_setting(content.gain_played, words::gain_unit);
        s.gain.box_help = pending ? view::pending_gain_help : view::automatic_gain_help;
    } else {
        s.gain.position = along(view::gain_position(settings.gain.value));
        s.gain.text =
            setting_text(settings.gain.value, settings.gain.minimum, settings.gain.maximum);
        s.gain.spoken = view::spoken_setting(s.gain.text, words::gain_unit);
        s.gain.box_help = view::value_box_help;
    }

    s.gain_mode.name = words::gain_mode;
    s.gain_mode.help = view::choice_help(words::gain_mode);
    s.gain_mode.entries = settings.gain_mode.entries;
    s.gain_mode.chosen = entry_of(settings.gain_mode);
    if (display == view::GainDisplay::automatic)
        s.gain_mode.note = content.gain_note;

    s.gain_mode.note_room = longest(view::gain_note_texts());
    s.mix.note_room = longest(view::mix_note_texts());
    s.latency.note_room = longest(view::latency_note_texts());

    s.mix.name = words::mix;
    s.mix.unit = words::mix_unit;
    s.mix.low = words::dry;
    s.mix.high = words::wet;
    s.mix.slider_help = view::slider_help(words::mix, "Ctrl-click");
    s.mix.box_help = view::value_box_help;
    const double span = settings.mix.maximum - settings.mix.minimum;
    s.mix.position = along(span > 0 ? (settings.mix.value - settings.mix.minimum) / span : 0);
    s.mix.text = setting_text(settings.mix.value, settings.mix.minimum, settings.mix.maximum);
    s.mix.spoken = view::spoken_setting(s.mix.text, words::mix_unit);
    // Without a dry signal Mix has no effect: its controls take no
    // changes and the note says why.
    s.mix.takes = content.mix_note.empty();
    s.mix.note = content.mix_note;

    s.latency.name = words::latency;
    s.latency.help = view::choice_help(words::latency);
    s.latency.entries = settings.latency.entries;
    s.latency.chosen = entry_of(settings.latency);
    s.latency.note = view::latency_choice_note(static_cast<std::ptrdiff_t>(s.latency.chosen),
                                               content.sample_rate, content.latency_waits,
                                               content.latency_next_start);

    // The speakers' name and words. (No solo: it is never saved, and this
    // window sets none.)
    const auto adjusted = view::adjusted_words(content);
    s.speakers.name =
        view::workspace_name(view::Workspace::speakers, view::speakers_named(content));
    s.speakers.text = adjusted.text;
    s.speakers.whole = adjusted.whole;
    s.speakers.text_room = view::adjusted_words_room();
    s.speakers.reset = words::reset_all_alignment;
    s.speakers.reset_help = view::reset_all_help;
    s.speakers.resets = adjusted.adjusted;
    s.speakers.box = words::never_unfiltered;
    s.speakers.box_help = view::never_unfiltered_help;
    s.speakers.ticked = content.speaker_settings.never_unfiltered.value_or(false);
    return s;
}

void Asking::ask(std::optional<view::OutputQuestion> question) {
    if (question_ || question)
        ++count_;
    question_ = std::move(question);
}

void Asking::drop() {
    ask(std::nullopt);
}

std::optional<OutputEdit> Asking::pressed(const Press& press, const HostReport* report) {
    if (!report)
        return std::nullopt;
    using What = Press::What;
    OutputEdit edit;
    switch (press.what) {
    case What::reset:
        ask(view::reset_question(*report, std::nullopt));
        return std::nullopt;
    case What::tick:
        drop();
        edit.kind = OutputEdit::Kind::protect;
        edit.on = true;
        return edit;
    case What::untick:
        ask(report->speaker_settings.never_unfiltered.value_or(false)
                ? std::optional(view::unprotect_question())
                : std::nullopt);
        return std::nullopt;
    case What::no:
        if (press.asks == count_)
            drop();
        return std::nullopt;
    case What::yes:
        break;
    }
    if (press.asks != count_)
        return std::nullopt;
    if (!question_) {
        if (note_.empty() || note_ != report->outputs_note)
            return std::nullopt;
        edit.kind = OutputEdit::Kind::note_read;
        return edit;
    }
    // A load or the host may have changed the speakers since it was asked:
    // what is done is only what the question said, and another is asked.
    const auto now = view::question_now(*question_, *report);
    if (now != question_) {
        ask(now);
        return std::nullopt;
    }
    edit = question_->edit;
    drop();
    return edit;
}

void Asking::show(const HostReport* report, Summary& s) {
    if (question_) {
        s.headline = question_->title;
        s.plays = question_->text;
        s.reason = s.fix = s.cause = s.note = {};
        s.speakers.yes = question_->button;
        s.speakers.no = view::words::cancel;
    } else {
        const std::string note = report ? report->outputs_note : std::string();
        if (note != note_) {
            note_ = note;
            ++count_;
        }
        if (!note_.empty())
            s.speakers.yes = view::words::ok;
    }
    s.speakers.asks = count_;
}

namespace {
// `text` as one line for a screen reader: each of its lines ends as a
// sentence does, so that the next is not run into it ("Still playing
// “a.cfg”" and "From “list.txt”." are two lines of one text).
std::string as_sentences(const std::string& text) {
    std::string said;
    std::size_t at = 0;
    while (at <= text.size()) {
        const std::size_t end = std::min(text.find('\n', at), text.size());
        if (end > at) {
            if (!said.empty())
                said += ' ';
            said.append(text, at, end - at);
            if (std::string_view(".!?:").find(said.back()) == std::string_view::npos)
                said += '.';
        }
        at = end + 1;
    }
    return said;
}
} // namespace

void Said::next(const HostReport* report, std::optional<bool> load) {
    const view::WindowContent content = view::window_content(report, true, view::Examples::none);
    const auto top = message_of(content);
    const bool opened = opened_;
    const auto before = shown_;
    shown_ = top;
    opened_ = false;
    // A notice of what loads did to the speakers is not the load's result:
    // both are said, the notice when it is new.
    const std::string& note = content.outputs_note;
    const bool notice = top && !note.empty() && top->headline == note;
    const bool noted = !opened && !note.empty() && note != noted_;
    noted_ = note;
    std::string words;
    if (load && *load && (!top || notice || top->kind == view::TopKind::notice))
        words = std::string(view::words::loaded) + " " + content.filter_name + ".";
    const auto add = [&words](view::TopKind kind, const std::string& text) {
        if (!words.empty())
            words += ' ';
        words += view::kind_word(kind);
        words += ": ";
        words += text;
    };
    // What a load did to the speakers closes the text when it is new, and
    // its room is kept: the lines under a headline take what is left.
    const std::string closing =
        noted ? std::string(view::kind_word(view::TopKind::warning)) + ": " + note : std::string();
    if (top && !notice && top->kind != view::TopKind::notice &&
        (load || view::message_announced(before, *top, opened))) {
        add(top->kind, top->headline);
        // Then all that the window shows under the headline, in its order
        // (Session::read()): a reader that hears only that a file was
        // refused has to go and find out what plays now, why, and what to
        // do. A line too long for what is left of the text's room
        // (`most_name`) is left out with all that follow it: a text cut
        // off in the middle of a path says less than none. The note is the
        // problem's own: the window adds what a load did to the speakers
        // to it (outputs_message()), which is said by itself, in closing.
        const auto own = view::top_message(content);
        const std::string none;
        const std::pair<const char*, const std::string*> lines[] = {{"", &top->plays},
                                                                    {"", &top->reason},
                                                                    {fix_label, &top->fix},
                                                                    {cause_label, &top->cause},
                                                                    {"", own ? &own->note : &none}};
        const std::size_t room =
            closing.empty() ? most_name : most_name - std::min(most_name, closing.size() + 1);
        for (const auto& [label, line] : lines) {
            if (line->empty())
                continue;
            const std::string sentence = as_sentences(label + *line);
            if (words.size() + 1 + sentence.size() > room)
                break;
            words += ' ';
            words += sentence;
        }
    }
    if (!closing.empty()) {
        if (!words.empty())
            words += ' ';
        words += closing;
    }
    if (words.empty())
        return;
    words_ = std::move(words);
    ++count_;
}

double value_at(Setting setting, std::uint32_t position, const SettingNow& now) {
    const double part = static_cast<double>(std::min(position, whole)) / whole;
    if (setting == Setting::gain)
        return std::clamp(view::gain_at_position(part), now.minimum, now.maximum);
    return now.minimum + part * (now.maximum - now.minimum);
}
} // namespace convolver::window
