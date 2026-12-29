// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-20: what every system's window shows of an instance's outputs, and what
// typing, a question's answer and a notice's button there send to it.
#include "cases.hpp"
#include "outputs_view.hpp"
#include "require.hpp"
#include "utf8.hpp"
#include <cmath>
#include <iostream>
#include <optional>
#include <string>
#include <vector>

using namespace convolver;
using namespace convolver::view;
namespace {
using ::convolver::test::require;
using Kind = OutputEdit::Kind;

void same(const std::string& got, const std::string& want, const char* what) {
    require(got == want, std::string(what) + ": \"" + got + "\", not \"" + want + "\"");
}

// A crossover: two labelled outputs and two without a label, the third named
// by the user, trimmed, delayed and inverted, the fourth muted.
HostWindowFacts crossover() {
    HostWindowFacts f;
    f.sample_rate = 48000;
    f.outputs = {{"Out 1", "Front left", "In 1"},
                 {"Out 2", "Front right", "In 2"},
                 {"Out 3", "", "In 1"},
                 {"Out 4", "", "In 2"}};
    f.speaker_settings.settings = {
        {}, {}, {"Left treble", -3, 22000. / 48000, true, false}, {"", 0, 0, false, true}};
    return f;
}
OutputMeterContent metered(std::size_t rows) {
    OutputMeterContent m;
    m.available = true;
    m.summary = "No audio";
    for (std::size_t c = 1; c <= rows; ++c)
        m.rows.push_back({"Out " + std::to_string(c), "level " + std::to_string(c), c == 1});
    return m;
}

void rows() {
    auto facts = crossover();
    auto c = outputs_content(facts, metered(4));
    require(c.rows.size() == 4 && c.named && c.adjusted && !c.soloed && !c.never_unfiltered,
            "the content's flags");
    same(c.rows[0].name, "Front left", "the filter's label");
    same(c.rows[0].number, "Out 1", "a labelled output's number");
    same(c.rows[2].name, "Left treble", "the user's name");
    same(c.rows[2].adjusted, "\u22123.0 dB, 0.46 ms (22 samples), inverted", "its adjustments");
    same(c.rows[2].mute_label, "Mute, Left treble", "Mute's name");
    same(c.rows[2].solo_label, "Solo, Left treble", "Solo's name");
    same(c.rows[3].name + c.rows[3].number, "Out 4", "an output with no name");
    require(c.rows[3].muted && c.rows[3].adjusted.empty(), "a mute is its box's");
    same(c.rows[2].title, "Left treble \u00b7 Out 3", "a row's first line");
    same(c.rows[3].title, "Out 4", "and without a name");
    same(c.rows[2].details, "In 1 \u00b7 \u22123.0 dB, 0.46 ms (22 samples), inverted",
         "its last line");
    same(c.rows[3].details, "In 2 \u00b7 muted", "and of a muted one");
    same(c.rows[0].details, "In 1", "and with nothing adjusted");
    require(c.input.empty() && !c.input_over, "no word of the input before it is measured");
    auto meters = metered(4);
    meters.input = "Input: no audio";
    meters.input_help = "help";
    meters.input_over = true;
    const auto heard = outputs_content(facts, meters);
    require(heard.input == meters.input && heard.input_help == "help" && heard.input_over &&
                !(heard == c),
            "the input's peak");
    same(c.rows[1].feed + ", " + c.rows[1].level, "In 2, level 2", "what feeds it, and its level");
    require(c.rows[0].active && !c.rows[1].active, "which receive audio");
    require(c.unused.empty(), "every setting is used");

    facts.speaker_settings.soloed = {2, 3};
    facts.speaker_settings.never_unfiltered = true;
    c = outputs_content(facts, metered(4));
    require(c.soloed && c.never_unfiltered && c.rows[0].silenced && !c.rows[2].silenced &&
                c.rows[2].soloed && c.rows[3].soloed && c.rows[3].muted,
            "a solo");
    same(c.rows[0].details, "In 1 \u00b7 silent: another is soloed", "why a row is silent");
    same(c.rows[3].details, "In 2 \u00b7 muted", "a mute, though soloed");

    // The filter now playing has fewer outputs: the settings wait.
    facts.outputs.resize(2);
    c = outputs_content(facts, metered(2));
    same(c.unused,
         "Not used by this filter: Out 3, Left treble: \u22123.0 dB, 0.46 ms (22 samples), "
         "inverted; Out 4: muted.",
         "settings of outputs the filter lacks");
    require(c.rows.size() == 2 && c.adjusted, "they can still be reset");

    // Before a filter and before the meters.
    c = outputs_content({}, {});
    require(c.rows.empty() && !c.named && !c.adjusted, "nothing yet");
    same(c.summary, no_levels_yet, "what to expect");
    c = outputs_content({}, metered(2));
    require(c.rows.size() == 2 && c.rows[1].output == 1 && c.rows[1].feed.empty(),
            "the meters' outputs without a filter");
}

// Every output has a row, more than the sixteen the levels alone list.
void many_rows() {
    HostMeters meters;
    meters.sample_rate = 48000;
    meters.frames = 512;
    meters.outputs.assign(20, {});
    meters.outputs[19].peak = meters.outputs[19].level = .5F;
    HostWindowFacts facts;
    for (std::size_t c = 0; c < 20; ++c)
        facts.outputs.push_back({"Out " + std::to_string(c + 1), "", "In 1"});
    OutputMeterReader every;
    const auto c = outputs_content(facts, every.read(meters));
    require(c.rows.size() == 20 && c.rows[19].active && !c.rows[18].active,
            "the twentieth output's level");
    require(c.rows[19].level.find("now, peak") != std::string::npos, c.rows[19].level);
    // -6.02 dB on a bar whose empty end is -60 dB.
    require(std::abs(c.rows[19].bar - .8997) < .001 && c.rows[19].bar == c.rows[19].bar_peak &&
                c.rows[18].bar == 0 && c.rows[18].bar_peak == 0,
            "the level bar: " + std::to_string(c.rows[19].bar));
    meters.outputs[19].peak = meters.outputs[19].level = 2;
    meters.outputs[18].peak = meters.outputs[18].level = .0009F;
    const auto ends = outputs_content(facts, every.read(meters));
    require(ends.rows[19].bar == 1 && ends.rows[18].bar == 0 && ends.rows[18].active,
            "a level past either end of the bar");
}

void adjusting() {
    const auto facts = crossover();
    auto a = adjust_content(facts, 2, DelayUnit::ms);
    same(a.heading, "Adjust Left treble", "the heading");
    same(a.trim, "\u22123.0", "the trim");
    same(a.delay + ", " + a.delay_other, "0.458, 22 samples", "a delay in ms");
    same(a.trim_label + "; " + a.delay_label + "; " + a.polarity_label + "; " + a.name_label +
             "; " + a.reset_label,
         "Trim, Left treble; Delay, Left treble; Polarity, Left treble; Name, Left treble; Reset "
         "Alignment, Left treble",
         "the controls' names");
    same(a.name + "|" + a.name_hint, "Left treble|Out 3", "its name, and what it had");
    require(a.inverted && a.adjusted, "polarity");
    a = adjust_content(facts, 2, DelayUnit::samples);
    same(a.delay + ", " + a.delay_other, "22, 0.458 ms", "a delay in samples");
    a = adjust_content(facts, 0, DelayUnit::ms);
    same(a.trim + ", " + a.delay + ", " + a.delay_other, "0.0, 0, 0 samples", "neutral");
    require(!a.adjusted && !a.inverted, "nothing to reset");
    same(a.name + "|" + a.name_hint, "|Front left", "the filter's name");
    auto waiting = facts;
    waiting.sample_rate = 0;
    a = adjust_content(waiting, 2, DelayUnit::ms);
    require(a.delay == "0.458" && a.delay_other.empty(), "no samples before the host starts");
    a = adjust_content(waiting, 2, DelayUnit::samples);
    require(a.delay.empty() && a.delay_other == "0.458 ms", "nor in the box");
}

// What the window lays out again, and what it only changes in place.
void updating() {
    auto facts = crossover();
    const auto before = outputs_content(facts, metered(4));
    require(outputs_update(std::nullopt, before).lay_out, "the first time");
    auto meters = metered(4);
    meters.rows[0].level = "another level";
    (*facts.speaker_settings.settings)[0].muted = true;
    auto u = outputs_update(before, outputs_content(facts, meters));
    require(!u.lay_out && !u.announce, "a level or a mute changes in place");
    meters.over = true;
    require(outputs_update(before, outputs_content(facts, meters)).announce, "newly over");
    require(
        !outputs_update(outputs_content(facts, meters), outputs_content(facts, meters)).announce,
        "still over");
    (*facts.speaker_settings.settings)[0].name = "Woofer";
    require(outputs_update(before, outputs_content(facts, metered(4))).lay_out, "a new name");
    facts = crossover();
    facts.outputs.pop_back();
    const auto fewer = outputs_content(facts, metered(3));
    require(outputs_update(before, fewer).lay_out, "fewer outputs");
    require(selected_row(before, 3) == 3 && selected_row(fewer, 3) == 0 && selected_row({}, 2) == 0,
            "the output selected");
}

void tabs() {
    auto facts = crossover();
    auto content = outputs_content(facts, metered(4));
    auto tab = speakers_tab(facts, content);
    same(tab.title + "|" + tab.help, "\u2022 Speakers|Out 4 is muted.", "a mute's dot");
    content.over = true;
    tab = speakers_tab(facts, content);
    same(tab.title + "|" + tab.help,
         "\u26a0 Speakers|Samples went over full scale: Speakers says what to do. Out 4 is muted.",
         "over full scale comes first");
    // EDGE-2: Speakers has no button while it stands beside Response.
    tab = speakers_tab(facts, content, true);
    same(tab.title + "|" + tab.help,
         "\u26a0 Response|Samples went over full scale: Speakers says what to do. Out 4 is muted.",
         "the sign on Response's button");
    facts.speaker_settings = {};
    facts.outputs = {{"Out 1", "", "In 1"}};
    tab = speakers_tab(facts, outputs_content(facts, metered(1)));
    same(tab.title + "|" + tab.help, "Outputs|", "nothing to mark");
}

void lines() {
    auto facts = crossover();
    facts.outputs.resize(3);
    auto content = outputs_content(facts, metered(3));
    HostMeters meters;
    meters.waiting = 0;
    content.over = true;
    // Each is said until what comes before it has gone.
    auto line = outputs_line(facts, content, meters, typed_trim(5, "2").refused);
    same(line.text,
         "The trim of Out 6 must be from \u221224.0 dB to 0.0 dB. Trim only lowers a speaker. To "
         "raise this one by 2.0 dB, lower the others by 2.0 dB and raise Gain, in Manual, by 2.0 "
         "dB.",
         "why it was refused");
    require(line.warning, "a refusal warns");
    facts.speaker_settings.soloed = {2};
    line = outputs_line(facts, content, meters, {});
    require(line.text.starts_with("Left treble is soloed") && line.warning, "a solo");
    facts.speaker_settings.soloed.clear();
    line = outputs_line(facts, content, meters, {});
    same(line.text, waiting_note(meters), "a filter on its way");
    require(!line.warning, "which is no fault");
    line = outputs_line(facts, content, HostMeters{}, {});
    require(line.text == clip_note() && line.help == clip_advice() && line.warning, "over");
    content.input_over = true;
    line = outputs_line(facts, content, HostMeters{}, {});
    require(line.text == input_clip_note() && line.warning &&
                line.text.starts_with("The input is over full scale too."),
            "the input over as well: " + line.text);
    content.over = false;
    same(outputs_line(facts, content, std::nullopt, {}).text,
         "Not used by this filter: Out 4: muted.", "settings of outputs the filter lacks");
    content.unused.clear();
    line = outputs_line(facts, content, std::nullopt, {});
    require(line.text == meter_note() && line.help == meter_help(), "what the levels measure");
    require(outputs_line_texts().size() == 8, "each has a text to make room for");
}

void typing() {
    const auto value = [](const TypedOutput& t, Kind kind, double want, const char* what) {
        require(t.edit && t.refused.empty() && t.edit->kind == kind && t.edit->output == 5 &&
                    std::abs(t.edit->value - want) < 1e-9 &&
                    !std::signbit(t.edit->value + 0.) == (want >= 0),
                std::string(what) +
                    (t.edit ? ": " + std::to_string(t.edit->value) : ": " + t.refused.problem));
    };
    value(typed_trim(5, "-3"), Kind::trim, -3, "a trim");
    value(typed_trim(5, "\u22122,55 dB"), Kind::trim, -2.6, "a tenth, as people type it");
    value(typed_trim(5, "-0.01"), Kind::trim, 0, "nothing rounded to no negative zero");
    value(typed_delay(5, "0.4583", DelayUnit::ms, 0), Kind::delay, .4583, "a delay in ms");
    value(typed_delay(5, "22", DelayUnit::samples, 44100), Kind::delay, 22000. / 44100,
          "a delay in samples");
    value(typed_delay(5, "21.6", DelayUnit::samples, 48000), Kind::delay, 22000. / 48000,
          "to a whole sample");

    auto t = typed_trim(5, "2");
    require(!t.edit, "a trim that raises");
    same(t.refused.problem + ". " + t.refused.cause + " " + t.refused.fix,
         "the trim of Out 6 must be from \u221224.0 dB to 0.0 dB. Trim only lowers a speaker. To "
         "raise this one by 2.0 dB, lower the others by 2.0 dB and raise Gain, in Manual, by 2.0 "
         "dB.",
         "why");
    t = typed_delay(5, "2401", DelayUnit::samples, 48000);
    require(!t.edit && t.refused.problem == "the delay of Out 6 must be from 0 to 50 ms",
            "a delay too long: " + t.refused.problem);
    require(typed_delay(5, "2400", DelayUnit::samples, 48000).edit.has_value(), "the longest");
    t = typed_delay(5, "22", DelayUnit::samples, 0);
    require(!t.edit && !t.refused.empty(), "samples before the host starts");
    for (const auto* text : {"", "loud", "-"}) {
        t = typed_trim(5, text);
        require(!t.edit && t.refused.empty(), std::string("not a number: ") + text);
        t = typed_delay(5, text, DelayUnit::ms, 48000);
        require(!t.edit && t.refused.empty(), std::string("not a delay: ") + text);
    }

    t = typed_name(5, "  Left treble\n");
    require(t.edit && t.edit->kind == Kind::name && t.edit->name == "Left treble", "a name");
    t = typed_name(5, "   ");
    require(t.edit && t.edit->name.empty(), "the filter's name again");
    t = typed_name(5, std::string(max_output_name_bytes + 1, 'x'));
    require(!t.edit && t.refused.problem == "the name of Out 6 cannot be saved", "a long name");
}

void questions() {
    auto facts = crossover();
    auto q = reset_question(facts, 2);
    require(q && q->edit.kind == Kind::reset && q->edit.output == 2, "reset one");
    same(q->title + " " + q->text,
         "Reset the alignment of Left treble? This removes: Out 3, Left treble: \u22123.0 dB, "
         "0.46 ms (22 samples), inverted.",
         "what it removes");
    q = reset_question(facts, 3);
    require(q.has_value(), "a mute can be reset");
    same(q->text, "This unmutes Out 4. It removes: Out 4: muted.", "a mute it lifts");
    require(!reset_question(facts, 0) && !reset_question(facts, 9) &&
                !reset_question({}, std::nullopt),
            "nothing to reset");
    // Also what the filter now playing does not use.
    facts.outputs.resize(1);
    q = reset_question(facts, std::nullopt);
    require(q && q->edit.kind == Kind::reset_all, "reset all");
    require(q->text.find("Left treble") != std::string::npos &&
                q->text.starts_with("This unmutes Out 4. It removes: "),
            q->text);
    const auto u = unprotect_question();
    require(u.edit.kind == Kind::protect && !u.edit.on, "turning the box off");

    // The answer comes after the settings changed: a mute the question did
    // not name is not lifted by it.
    facts = crossover();
    const auto one = *reset_question(facts, 2), all = *reset_question(facts, std::nullopt);
    require(question_now(one, facts) == one && question_now(all, facts) == all,
            "nothing changed since");
    (*facts.speaker_settings.settings)[2].muted = true;
    const auto more = question_now(one, facts);
    require(more && *more != one &&
                more->text.starts_with("This unmutes Left treble. It removes: ") &&
                question_now(all, facts) != all,
            "a mute since the question");
    facts.speaker_settings.settings.reset();
    require(!question_now(one, facts) && !question_now(all, facts), "nothing left to reset");
    require(!question_now(u, facts), "the box is off already");
    facts.speaker_settings.never_unfiltered = true;
    require(question_now(u, facts) == u, "the box is still on");
}

// EDGE-20: every adjusted output in words, for a window without rows.
void adjusted_in_words() {
    auto facts = crossover();
    auto words = adjusted_words(facts);
    same(words.text,
         "Out 3, Left treble: \u22123.0 dB, 0.46 ms (22 samples), inverted; Out 4: muted",
         "two outputs");
    require(words.adjusted && words.whole == words.text, "both fit");
    // One that this filter lacks still plays with another filter.
    facts.outputs.resize(3);
    require(adjusted_words(facts).text.ends_with("Out 4: muted (not used by this filter)"),
            "an unused output");
    facts.outputs.clear();
    require(adjusted_words(facts).text.ends_with("Out 4: muted"), "no filter: none is unused");
    // As many as fit, the rest counted; the tooltip has them all.
    facts.speaker_settings.settings.emplace(16, HostOutputSettings{"", -1.5, 0, false, true});
    words = adjusted_words(facts);
    require(words.text.size() <= adjusted_words_room().size() &&
                words.text.starts_with("Out 1: muted, \u22121.5 dB; Out 2: ") &&
                words.text.ends_with(" more"),
            words.text);
    std::size_t named = 0;
    for (std::size_t at = 0; (at = words.text.find("Out ", at)) != std::string::npos; ++at)
        ++named;
    require(words.text.ends_with("; and " + std::to_string(16 - named) + " more"),
            "every output is named or counted: " + words.text);
    require(words.whole.ends_with("; Out 16: muted, \u22121.5 dB"), words.whole);
    // An output's settings are there however long its name, which is cut
    // between characters; the tooltip has it whole.
    facts = crossover();
    facts.outputs.resize(3);
    facts.speaker_settings.settings.emplace(16, HostOutputSettings{"", -1.5, 0, false, true});
    for (std::size_t c = 0; c < 3; ++c)
        (*facts.speaker_settings.settings)[c] = {};
    std::string accents;
    while (accents.size() < max_output_name_bytes)
        accents += "\u00e9";
    for (const auto& name :
         {std::string(max_output_name_bytes, 'n'), accents, "n" + accents.substr(2) + "n"}) {
        (*facts.speaker_settings.settings)[3] = {name, -24.0, 49.98, true, true};
        words = adjusted_words(facts);
        require(words.text.size() <= adjusted_words_room().size() &&
                    detail::valid_utf8(words.text) &&
                    words.text.ends_with("\u2026: muted, \u221224.0 dB, 49.98 ms (2399 samples), "
                                         "inverted (not used by this filter); and 12 more"),
                std::to_string(words.text.size()) + " bytes: " + words.text);
        require(words.whole.starts_with("Out 4, " + name + ": muted"), words.whole);
    }
    facts.speaker_settings.settings = {{"Only a name", 0, 0, false, false}};
    words = adjusted_words(facts);
    require(!words.adjusted && words.text == "No speaker is adjusted.", "a name adjusts nothing");
    require(speakers_named(facts) && !speakers_named({}), "a name of the user's");
}

// EDGE-20: Save Aligned Copy… in the menu, and what it then says.
void aligned_copies() {
    auto facts = crossover();
    facts.filter_path = "/filters/main.cfg";
    facts.filter_files = {"/filters/main.cfg", "/filters/one.wav"};
    auto item = aligned_copy_item(facts);
    require(item.enabled && item.help.ends_with("main.cfg stays as it is."), item.help);
    auto message = aligned_copy_saved(facts, "/filters/main aligned.cfg");
    same(message.title, "Use “main aligned.cfg” here now?", "the question");
    require(message.button == "Use the Copy" &&
                message.text.starts_with("It is saved beside main.cfg, with ") &&
                message.text.ends_with(
                    "Out 4 is muted. A .cfg cannot hold a mute, so it is not in the copy."),
            message.text);
    (*facts.speaker_settings.settings)[3].muted = false;
    message = aligned_copy_saved(facts, "/filters/main aligned.cfg");
    require(message.text.ends_with(" in Manual."), "no mute: " + message.text);
    message = aligned_copy_refused(
        {"the file already exists", "Convolver never replaces one.", "choose another name."});
    require(
        message.button.empty() && message.title == "No aligned copy was saved" &&
            message.text ==
                "The file already exists. Cause: Convolver never replaces one. Fix: choose another "
                "name.",
        message.text);
    message = files_refused({"only one filter can be loaded at a time",
                             "Several files were chosen together.", "Choose one file."});
    require(message.title == "Only one filter can be loaded at a time" && message.button.empty() &&
                message.text == "Several files were chosen together. Choose one file.",
            "files refused: " + message.title + ": " + message.text);
    facts.filter_path = "/filters/main L.wav + main R.wav";
    require(!aligned_copy_item(facts).enabled, "a left and a right file");
    facts.filter_path = "/filters/main.cfg";
    // Greyed without a file of the .cfg's own, and with nothing to put in it.
    facts.filter_files.resize(1);
    require(!aligned_copy_item(facts).enabled, "a sound file");
    facts = crossover();
    require(aligned_copy_item(facts).help == "choose a .cfg first", "a filter with no file");
    facts.filter_path = "/filters/main.cfg";
    facts.filter_files = {"/filters/main.cfg", "/filters/one.wav"};
    facts.speaker_settings.settings.emplace(4, HostOutputSettings{"Left", 0, 0, false, true});
    require(aligned_copy_item(facts).help == "set a trim, delay or polarity in Speakers first",
            "a mute alone");
    // Delay-only alignment stays enabled even before host playback sets sample_rate.
    facts.sample_rate = 0;
    (*facts.speaker_settings.settings)[0].delay_ms = 1.5;
    require(aligned_copy_item(facts).enabled, "delay-only before playback");
    // Non-period punctuation and empty problem text stay safe.
    same(files_refused({"why?", "Cause.", "Fix."}).title, "Why?", "non-period kept");
    same(files_refused({"", "Cause.", "Fix."}).title, "", "empty problem safe");
    same(outputs_line({}, {}, std::nullopt, {"", "Cause.", "Fix."}).text, "Cause. Fix.",
         "outputs_line empty problem safe");
}

void notices() {
    auto facts = crossover();
    require(!outputs_notice(facts), "nothing to say");
    facts.outputs_note = "The project or preset unmuted Out 1.";
    auto n = outputs_notice(facts);
    require(n && n->shows_outputs && n->edit.kind == Kind::note_read, "what a load did");
    same(n->text + " " + n->button, facts.outputs_note + " Show Speakers", "its words");
    // With a solo too it comes first: Clear Solo may be what makes it heard.
    facts.speaker_settings.soloed = {2};
    auto both = outputs_message(std::nullopt, facts, false);
    require(both && both->headline == facts.outputs_note &&
                both->action == WindowAction::show_speakers &&
                both->note.starts_with("Left treble is soloed"),
            "what a load did, and a solo");
    both = outputs_message(std::nullopt, facts, true);
    require(both && both->headline == facts.outputs_note && both->note.empty() &&
                outputs_line(facts, {}, std::nullopt, {}).text.starts_with("Left treble is soloed"),
            "both, with Speakers open");
    facts.outputs_note.clear();
    n = outputs_notice(facts);
    require(n && !n->shows_outputs && n->edit.kind == Kind::clear_solo, "a solo");
    same(n->text + " " + n->button,
         "Left treble is soloed: the other speakers are silent, in exports too. Clear Solo",
         "one soloed");
    facts.speaker_settings.soloed = {0, 2, 3};
    same(outputs_notice(facts)->text,
         "Front left, Left treble and Out 4 are soloed: the other speakers are silent, in exports "
         "too.",
         "several soloed");
    HostWindowFacts bare;
    bare.outputs_note = "A note.";
    same(outputs_notice(bare)->button, "Show Outputs", "no speaker has a name");

    // In the problems area: alone, or after a problem's own words.
    require(!outputs_message(std::nullopt, {}, false), "no message");
    auto m = outputs_message(std::nullopt, bare, false);
    require(m && m->headline == "A note." && m->button == "Show Outputs" &&
                m->action == WindowAction::show_speakers && m->kind == TopKind::warning &&
                m->note.empty(),
            "what a load did, alone");
    m = outputs_message(std::nullopt, facts, false);
    require(m && m->action == WindowAction::clear_solo && m->button == "Clear Solo" &&
                m->kind == TopKind::notice,
            "a solo, alone");
    require(!outputs_message(std::nullopt, facts, true), "a solo while Speakers is open");
    m = outputs_message(std::nullopt, bare, true);
    require(m && m->button == "OK" && m->action == WindowAction::show_speakers,
            "a load's note while Speakers is open");
    TopMessage problem;
    problem.headline = "The filter is missing.";
    problem.action = WindowAction::choose_filter;
    m = outputs_message(problem, bare, false);
    require(m && m->headline == problem.headline && m->note == "A note." &&
                m->action == WindowAction::choose_filter && m->button.empty(),
            "after a problem");
    problem.note = "Music plays unfiltered.";
    same(outputs_message(problem, bare, false)->note, "Music plays unfiltered.\nA note.",
         "after its note");
    require(outputs_message(problem, {}, false) == problem, "a problem alone");

    facts = crossover();
    same(muted_words(facts), "Out 4 is muted.", "the mark");
    (*facts.speaker_settings.settings)[0].muted = true;
    same(muted_words(facts), "Front left and Out 4 are muted.", "two muted");
    facts.outputs.resize(3);
    same(muted_words(facts), "Front left is muted.", "an output the filter lacks");
    require(muted_words({}).empty(), "none");
    HostMeters meters;
    require(waiting_note(std::nullopt).empty() && waiting_note(meters).empty(), "no wait");
    meters.waiting = 0;
    require(!waiting_note(meters).empty(), "a filter on its way");
    require(!bypass_note(facts, true).empty() && bypass_note(facts, false).empty() &&
                bypass_note({}, true).empty(),
            "alignment under Bypass");
    facts.speaker_settings.settings = {{"Only a name", 0, 0, false, false}};
    require(bypass_note(facts, true).empty() && !outputs_content(facts, {}).adjusted &&
                !reset_question(facts, std::nullopt),
            "a name adjusts nothing");
}
} // namespace

int main(int argc, char** argv) {
    const auto failed = convolver::test::run_selected({{"rows", rows},
                                                       {"many_rows", many_rows},
                                                       {"adjusting", adjusting},
                                                       {"updating", updating},
                                                       {"tabs", tabs},
                                                       {"lines", lines},
                                                       {"typing", typing},
                                                       {"questions", questions},
                                                       {"adjusted_in_words", adjusted_in_words},
                                                       {"aligned_copies", aligned_copies},
                                                       {"notices", notices}},
                                                      argc, argv);
    if (failed)
        return 1;
    std::cout << "outputs view passed\n";
}
