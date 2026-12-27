// SPDX-License-Identifier: GPL-2.0-or-later
#include "summary.hpp"
#include "host_log.hpp"
#include "window_model.hpp"
#include <algorithm>
#include <cmath>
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
std::uint32_t entry_of(const SettingNow& now) {
    if (now.entries.empty() || !(now.value > 0))
        return 0;
    return static_cast<std::uint32_t>(
        std::min<double>(std::round(now.value), static_cast<double>(now.entries.size() - 1)));
}
} // namespace

Summary summary_of(const HostReport* report, const SettingsNow& settings) {
    // This window can load a file; it lists no examples yet.
    const view::WindowContent content = view::window_content(report, true, view::Examples::none);
    Summary s;
    s.filter = content.filter_name;
    s.description = view::filter_description(content);
    s.status = content.status_name;
    s.status_help = content.status_help;
    s.bypass_help = content.bypass_help;
    if (const auto top = view::top_message(content)) {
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
    return s;
}

void Said::next(const HostReport* report, std::optional<bool> load) {
    const view::WindowContent content = view::window_content(report, true, view::Examples::none);
    const auto top = view::top_message(content);
    const bool opened = opened_;
    const auto before = shown_;
    shown_ = top;
    opened_ = false;
    std::string words;
    if (top && top->kind != view::TopKind::notice) {
        if (load || view::message_announced(before, *top, opened))
            words = std::string(view::kind_word(top->kind)) + ": " + top->headline;
    } else if (load && *load) {
        words = std::string(view::words::loaded) + " " + content.filter_name + ".";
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
