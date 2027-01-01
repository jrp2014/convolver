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
Mark mark_of(view::StatusSymbol symbol) {
    using Symbol = view::StatusSymbol;
    switch (symbol) {
    case Symbol::none:
        break;
    case Symbol::active:
        return Mark::active;
    case Symbol::failed:
        return Mark::failed;
    case Symbol::waiting:
        return Mark::waiting;
    case Symbol::fault:
        return Mark::fault;
    case Symbol::bypassed:
        return Mark::bypassed;
    case Symbol::empty:
        return Mark::empty;
    }
    return Mark::none;
}
Tone tone_of(view::StatusTone tone) {
    switch (tone) {
    case view::StatusTone::plain:
        break;
    case view::StatusTone::positive:
        return Tone::positive;
    case view::StatusTone::failure:
        return Tone::failure;
    case view::StatusTone::warning:
        return Tone::warning;
    }
    return Tone::plain;
}
std::uint32_t entry_of(const SettingNow& now) {
    if (now.entries.empty() || !(now.value > 0))
        return 0;
    return static_cast<std::uint32_t>(
        std::min<double>(std::round(now.value), static_cast<double>(now.entries.size() - 1)));
}
// `text` with its middle left out past `most` characters: the names in a menu
// must not make it wider than the screen.
std::string middle_cut(const std::string& text, std::size_t most) {
    std::vector<std::size_t> starts;
    for (std::size_t i = 0; i < text.size(); ++i)
        if ((static_cast<unsigned char>(text[i]) & 0xc0U) != 0x80U)
            starts.push_back(i);
    if (starts.size() <= most)
        return text;
    const std::size_t half = most / 2;
    std::string cut = text.substr(0, starts[half]);
    cut += "…";
    cut += text.substr(starts[starts.size() - half]);
    return cut;
}
// A slider that goes evenly between its ends: Mix or Width.
void even_slider(Slider& to, const SettingNow& now, const char* name, const char* unit) {
    to.name = name;
    to.unit = unit;
    to.slider_help = view::slider_help(name, "Ctrl-click");
    to.box_help = view::value_box_help;
    const double span = now.maximum - now.minimum;
    to.position = along(span > 0 ? (now.value - now.minimum) / span : 0);
    to.text = setting_text(now.value, now.minimum, now.maximum);
    to.spoken = view::spoken_setting(to.text, unit);
}
// EDGE-4: the comparison's rows. A play's `filters` and letter are in its act.
Compared compared(const view::ComparisonContent& c) {
    using Kind = ComparisonEdit::Kind;
    Compared to;
    if (!c.shown)
        return to;
    const auto act = [&c](Kind kind, std::uint32_t letter, bool on) {
        return encode_comparison_edit(
            {.kind = kind, .letter = letter, .on = on, .name = {}, .filters = c.filters});
    };
    to.shown = true;
    to.question = c.question;
    for (std::size_t i = 0; i < c.sides.size(); ++i) {
        const auto& side = c.sides[i];
        to.sides[i] = {.plays = side.plays,
                       .enabled = side.enabled,
                       .title = side.title,
                       .detail = side.detail,
                       .help = side.help,
                       .spoken = side.spoken,
                       .act = act(Kind::play, side.letter, false)};
    }
    to.levels = {.name = "Match levels",
                 .help = view::match_levels_help(),
                 .shown = true,
                 .enabled = true,
                 .ticked = c.match_levels,
                 .tick = act(Kind::match_levels, 0, true),
                 .untick = act(Kind::match_levels, 0, false)};
    to.timing = {.name = "Match timing",
                 .help = c.timing_help,
                 .shown = c.timing_shown,
                 .enabled = c.timing_enabled,
                 .ticked = c.match_timing,
                 .tick = act(Kind::match_timing, 0, true),
                 .untick = act(Kind::match_timing, 0, false)};
    return to;
}
FilterMenu filter_menu(const HostWindowFacts& facts) {
    using Does = view::ComparisonItem::Does;
    constexpr std::size_t most_letters = 60;
    FilterMenu menu;
    menu.name = "Filter menu";
    menu.help = "Compare with another filter, and more";
    menu.beside_title = view::compare_title;
    menu.asks_help = view::slot_name_help;
    menu.yes = view::slot_name_button;
    menu.no = view::words::cancel;
    menu.items.push_back({.does = FilterItem::Does::choose,
                          .title = view::choose_file_title(facts),
                          .help = {},
                          .act = {}});
    for (const auto& item : view::comparison_items(facts, true)) {
        FilterItem to;
        to.title = middle_cut(item.title, most_letters);
        if (!item.enabled) { // As a menu shows no tooltips everywhere.
            to.title += " — ";
            to.title += item.help;
        }
        to.help = item.help;
        to.enabled = item.enabled;
        to.checked = item.checked;
        to.separated = item.separated || menu.items.size() == 1;
        auto edit = item.edit;
        edit.name.clear();
        to.act = encode_comparison_edit(edit);
        if (item.does == Does::choose_file) {
            to.does = FilterItem::Does::beside;
        } else if (item.does == Does::ask_name) {
            to.does = FilterItem::Does::name;
            menu.asks = view::name_question(item);
            menu.now = item.edit.name;
        }
        menu.items.push_back(std::move(to));
    }
    return menu;
}
} // namespace

Summary summary_of(const HostReport* report, const SettingsNow& settings, bool bypassed,
                   const std::optional<std::size_t>& waiting) {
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
    s.mark = mark_of(content.symbol);
    s.tone = tone_of(content.tone);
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
    s.width.note_room = longest(view::width_note_texts());
    s.match_loudness.note_room = longest(view::match_brief_texts());
    s.report_filter_delay.note_room = longest(view::filter_delay_note_texts());

    even_slider(s.mix, settings.mix, words::mix, words::mix_unit);
    s.mix.low = words::dry;
    s.mix.high = words::wet;
    // Without a dry signal Mix has no effect: its controls take no
    // changes and the note says why.
    s.mix.takes = content.mix_note.empty();
    s.mix.note = content.mix_note;

    // EDGE-26: the same for Width, on a filter that it does nothing to.
    even_slider(s.width, settings.width, words::width, words::width_unit);
    s.width.low = words::mono;
    s.width.middle = words::as_recorded;
    s.width.high = words::wide;
    s.width.takes = content.reverb.width_note.empty();
    s.width.note = content.reverb.width_note;

    // EDGE-14: beside the box, in a few words, what it does to the filter
    // that plays; the whole of it is the box's tooltip.
    s.match_loudness.name = words::match_loudness;
    s.match_loudness.help = view::match_loudness_help;
    for (const auto* more : {&content.reverb.match, &content.reverb.match_advice})
        if (!more->empty())
            s.match_loudness.help += (more == &content.reverb.match ? "\n" : " ") + *more;
    s.match_loudness.ticked = settings.match_loudness.value >= 0.5;
    s.match_loudness.note = content.reverb.match_brief;

    s.latency.name = words::latency;
    s.latency.help = view::choice_help(words::latency);
    s.latency.entries = settings.latency.entries;
    s.latency.chosen = entry_of(settings.latency);
    s.latency.note = view::latency_choice_note(static_cast<std::ptrdiff_t>(s.latency.chosen),
                                               content.sample_rate, content.latency_waits,
                                               content.latency_next_start, content.reverb.delay_ms);
    // EDGE-13: beside the menu's note, what the host is told; and why it is
    // not told the filter's own delay, under them.
    s.report_filter_delay.name = words::report_filter_delay;
    s.report_filter_delay.help = view::report_filter_delay_help;
    s.report_filter_delay.ticked = settings.report_filter_delay.value >= 0.5;
    s.report_filter_delay.note = content.reverb.delay_note;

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
    s.compared = compared(view::comparison_content(content, waiting, content.sample_rate));
    s.filter_menu = filter_menu(content);
    return s;
}

void Asking::ask(std::optional<view::OutputQuestion> question, std::optional<Clear> clear) {
    if (question_ || clear_ || question || clear)
        ++count_;
    question_ = std::move(question);
    clear_ = std::move(clear);
}

std::optional<Asking::Clear> Asking::clear_now(const ComparisonEdit& edit,
                                               const HostReport* report) {
    if (!report || edit.kind != ComparisonEdit::Kind::clear_matching ||
        report->comparison.filters != edit.filters || !report->comparison.own_offset_db ||
        !report->comparison.clearing_is_louder)
        return std::nullopt;
    return Clear{edit, view::clear_question(*report)};
}

bool Asking::asks_first(const ComparisonEdit& edit, const HostReport* report) {
    ask(std::nullopt, clear_now(edit, report));
    return clear_.has_value();
}

void Asking::drop() {
    ask(std::nullopt);
}

Asking::Answer Asking::pressed(const Press& press, const HostReport* report) {
    if (!report)
        return {};
    using What = Press::What;
    OutputEdit edit;
    switch (press.what) {
    case What::reset:
        ask(view::reset_question(*report, std::nullopt));
        return {};
    case What::tick:
        drop();
        edit.kind = OutputEdit::Kind::protect;
        edit.on = true;
        return {.outputs = edit};
    case What::untick:
        ask(report->speaker_settings.never_unfiltered.value_or(false)
                ? std::optional(view::unprotect_question())
                : std::nullopt);
        return {};
    case What::no:
        if (press.asks == count_)
            drop();
        return {};
    case What::yes:
        break;
    }
    if (press.asks != count_)
        return {};
    if (clear_) {
        // As below: only what the question said.
        auto now = clear_now(clear_->edit, report);
        if (now && now->question.text != clear_->question.text) {
            ask(std::nullopt, std::move(now));
            return {};
        }
        Answer answer;
        if (now)
            answer.filters = clear_->edit;
        drop();
        return answer;
    }
    if (!question_) {
        if (note_.empty() || note_ != report->outputs_note)
            return {};
        edit.kind = OutputEdit::Kind::note_read;
        return {.outputs = edit};
    }
    // A load or the host may have changed the speakers since it was asked:
    // what is done is only what the question said, and another is asked.
    const auto now = view::question_now(*question_, *report);
    if (now != question_) {
        ask(now);
        return {};
    }
    edit = question_->edit;
    drop();
    return {.outputs = edit};
}

void Asking::show(const HostReport* report, Summary& s) {
    if (clear_ && !clear_now(clear_->edit, report))
        drop(); // Another filter, or Gain can take it by now.
    if (clear_) {
        s.headline = clear_->question.title;
        s.plays = clear_->question.text;
        s.reason = s.fix = s.cause = s.note = {};
        s.speakers.yes = clear_->question.button;
        s.speakers.no = view::words::cancel;
    } else if (question_) {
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

void Said::next(const HostReport* report, std::optional<bool> load, bool beside) {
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
    if (load && *load && (!top || notice || top->kind == view::TopKind::notice)) {
        words = view::words::loaded;
        words += ' ';
        if (beside && report && report->comparison.active)
            words += report->comparison.sides[report->comparison.sides[0].plays ? 1 : 0].title;
        else
            words += content.filter_name;
        words += '.';
    }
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
    if (!also_.empty()) {
        if (!words.empty())
            words += ' ';
        words += std::exchange(also_, {});
    }
    if (words.empty())
        return;
    words_ = std::move(words);
    ++count_;
}

void Said::also(const std::string& text) {
    if (!also_.empty())
        also_ += ' ';
    also_ += as_sentences(text);
}

double value_at(Setting setting, std::uint32_t position, const SettingNow& now) {
    const double part = static_cast<double>(std::min(position, whole)) / whole;
    if (setting == Setting::gain)
        return std::clamp(view::gain_at_position(part), now.minimum, now.maximum);
    return now.minimum + part * (now.maximum - now.minimum);
}
} // namespace convolver::window
