// SPDX-License-Identifier: GPL-2.0-or-later
#include "host_report.hpp"
#include "advice.hpp"
#include "comparison_edit.hpp"
#include "convolver_version.hpp"
#include "decimal_text.hpp"
#include "file_pair.hpp"
#include "gain_rules.hpp"
#include "host_common.hpp"
#include "host_log.hpp"
#include "host_report_text.hpp"
#include "output_settings.hpp"
#include "reverb_notes.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace convolver {

HostTail published_tail(const HostProcessor* playing, const HostFilter& filter) noexcept {
    const std::size_t frames = playing ? playing->tail_frames() : filter.filter_tail();
    const auto& accepted = filter.filter();
    return {static_cast<std::uint32_t>(
                std::min<std::size_t>(frames, std::numeric_limits<std::uint32_t>::max())),
            !playing && accepted ? accepted->sample_rate : 0};
}
namespace {
bool no_filter(const HostSlotHead& s) noexcept {
    return s.kind == HostSlotHead::Kind::no_filter;
}
// A time for reading: "5.3 ms", "1.37 s"; empty without a rate.
std::string duration(std::size_t frames, int rate) {
    if (rate <= 0)
        return {};
    const double ms = 1000.0 * static_cast<double>(frames) / rate;
    return ms < 1000 ? detail::fixed_text(ms, 1) + " ms" : detail::fixed_text(ms / 1000, 2) + " s";
}

// PLUG-10: a Latency chosen but not yet in use: the adapter has not applied
// it yet, or could not (docs/develop/plugin-contract.md#settings).
bool latency_waits(const HostReportFacts& facts) {
    return facts.settings.latency != facts.latency_frames;
}

// DIAG-2: what the window shows above the form, from the most important
// thing to know: a load failure, then a fault, then the filter's notice (a
// filter that plays as silence, or speaker labels; filter_notice()), then
// what plays (docs/use/plugin-window.md).
// DIAG-2: a refused file's problem starts with its full path, for the log;
// the window names it by its file name (the reference lines keep the path).
// PLUG-52: in every part, so the Cause does not repeat a path that wraps.
std::string short_paths(std::string text, const HostFailure& failure) {
    const auto& path = failure.request.path;
    if (failure.request.source != HostFilterSource::file || path.empty())
        return text;
    const auto name = detail::chosen_name(path);
    // A disk's root ("D:\\") has no shorter name.
    if (name.empty() || name == path || path.ends_with('/') || path.ends_with('\\'))
        return text;
    for (auto at = text.find(path); at != std::string::npos; at = text.find(path, at + name.size()))
        text.replace(at, path.size(), name);
    return text;
}
// What to do with no filter loaded. PLUG-94: not where the window's
// examples are, which only the window knows (window_content()).
std::string load_fix(bool chooses_files) {
    return chooses_files
               ? "Choose an IR file, .cfg, configuration list or Convolver .vstpreset. "
                 "Drop a file here or load a Convolver preset from the host's preset menu."
               : "Load a Convolver preset from the host's preset menu. "
                 "Use convolver-preset to make one from an IR file, .cfg or configuration list.";
}
// Failures the window's Choose Filter menu puts right.
bool chosen_away(HostFailureKind kind) {
    return kind != HostFailureKind::preparation && kind != HostFailureKind::activation;
}
std::string file_name(const std::string& path) {
    if (detail::split_pair(path))
        return detail::chosen_name(path);
    const auto slash = path.find_last_of("/\\");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}
// The folder that holds `path`, as written ("/Users/me/Downloads"; "/" at
// the root); empty with none.
std::string file_name_folder(const std::string& chosen) {
    const auto path = detail::shown_path(chosen);
    const auto slash = path.find_last_of("/\\");
    return slash == std::string::npos ? std::string() : path.substr(0, slash == 0 ? 1 : slash);
}
// That folder's own name ("Downloads"), or the folder as written when it has
// none, as the root has not.
std::string folder_words(const std::string& path) {
    const auto folder = file_name_folder(path);
    const auto name = file_name(folder);
    return name.empty() ? folder : name;
}
// The heading's name for the accepted filter (PLUG-53): a named preset's
// own name; otherwise a chosen file's name with its extension, or the name
// saved beside state; `fallback` when it has none.
std::string heading_name(const HostRequest& accepted, const char* fallback) {
    if (!accepted.preset.empty())
        return accepted.preset;
    if (accepted.source == HostFilterSource::file && !accepted.path.empty())
        return file_name(accepted.path);
    return accepted.name.empty() ? std::string(fallback) : accepted.name;
}
// The name a refused request is told by: a chosen file's own name, even when
// a preset of another name was asked for, otherwise as in the heading.
std::string attempted_name(const HostRequest& request) {
    return request.source == HostFilterSource::file && !request.path.empty()
               ? file_name(request.path)
               : heading_name(request, "");
}
// DIAG-33: identify the retained copy in the full explanation, including
// a reload of the same file or a filter saved with the project.
std::string kept_origin(const HostRequest& refused, const HostRequest& kept) {
    const auto name = attempted_name(refused);
    if (name.empty() || name != heading_name(kept, ""))
        return {};
    if (kept.source != HostFilterSource::file || kept.path.empty())
        return ", saved with the project or preset,";
    if (refused.path == kept.path)
        return ", as it was last loaded,";
    const auto folder = folder_words(kept.path);
    return " from " + (folder_words(refused.path) == folder ? file_name_folder(kept.path) : folder);
}

// DIAG-44: the heading can name a list, or two different files can both
// be called filter.cfg. Compare the choice with the entry actually in use.
// Saved entries already carry a label, not the original absolute path.
// PLUG-102: its two parts, what was refused and what still plays, which
// the window shows apart; the note is the two on lines of their own.
struct RefusalNote {
    std::string refused, playing;
};
RefusalNote refusal_note(const HostRequest& request, const HostFilter& filter, bool playing,
                         const std::optional<std::string>& denied) {
    const auto& kept = filter.accepted();
    const auto* entry = playing ? filter.list_entry() : nullptr;
    const auto name = heading_name(kept, "");
    const auto attempted = attempted_name(request);
    const auto path = [](const HostRequest& r, const std::string& label) {
        auto text = r.source == HostFilterSource::file && file_name(r.path) == label
                        ? detail::shown_path(r.path)
                        : label;
        std::ranges::replace(text, '\\', '/');
        return detail::utf8_path(text);
    };
    const auto choice = path(request, attempted);
    const auto current = entry ? detail::utf8_path(entry->label) : path(kept, name);
    const auto parts = detail::distinguishing_names({choice, current}, 2);
    const auto label = [&](const std::filesystem::path& file,
                           const std::vector<std::string>& names) {
        if (file.filename() != "filter.cfg" && choice.filename() != current.filename())
            return detail::utf8_string(file.filename());
        if (names.size() == 1)
            return detail::utf8_string(file);
        auto text = names.front();
        for (std::size_t i = 1; i < names.size(); ++i)
            text = names[i] + "/" + text;
        return text;
    };
    auto refused = request.source == HostFilterSource::file ? label(choice, parts[0]) : attempted;
    // The denied home folder is more useful than an intermediate folder
    // with a generated name. Keep the distinguishing suffix if both are there.
    if (denied && std::find(current.begin(), current.end(), *denied) == current.end()) {
        const auto folder = choice.parent_path();
        const auto leaf = detail::utf8_string(choice.filename());
        refused = folder.filename() == *denied
                      ? *denied + "/" + leaf
                      : *denied + (folder.parent_path().filename() == *denied ? "/" : "/…/") +
                            detail::utf8_string(folder.filename()) + "/" + leaf;
    }
    const auto one_line = [](std::string text) {
        for (auto& c : text)
            if (c == '\n' || c == '\r' || c == '\t')
                c = ' ';
        return text;
    };
    RefusalNote note;
    note.refused = refused.empty() ? std::string("Could not load the requested filter.")
                                   : "Could not load “" + one_line(refused) + "”.";
    if (!playing)
        return note;
    auto selected = entry ? entry->label
                    : !kept.preset.empty() || kept.source != HostFilterSource::file
                        ? name
                        : label(current, parts[1]);
    if (denied && !entry && detail::utf8_string(current).ends_with("/Convolver/" + selected))
        selected = "Convolver/" + selected;
    auto& still = note.playing;
    still = "Still playing “" + one_line(selected) + "”";
    if (entry && !name.empty())
        still += "\nFrom “" + one_line(name) + "”";
    else if (refused == selected)
        still += kept.source == HostFilterSource::file ? " (last loaded version)" : " (saved copy)";
    else if (!entry && kept.source != HostFilterSource::file && name == attempted)
        still += " (saved copy)";
    still += ".";
    return note;
}

// Show the shortest way to a working choice at the host's current settings.
// DIAG-39: and whether it answers the refusal as it was explained: not when
// the host's settings have changed since, so that another problem (or none)
// is answered, as the refusal's cause then describes settings gone.
struct Remedy {
    std::string fix;
    bool answers_refusal = true;
};
Remedy first_remedy(const HostFailure& refusal, const std::optional<HostLayout>& host,
                    const std::string& original_fix) {
    const bool rate = refusal.kind == HostFailureKind::sample_rate;
    if (host && (rate || refusal.kind == HostFailureKind::channels)) {
        if (host->fractional_rate != 0)
            return {"Set the project or audio device to a whole-number sample rate.", rate};
        const bool rate_known = refusal.sample_rate > 0;
        if (rate_known ? refusal.sample_rate != host->sample_rate : rate)
            return {"Choose a filter made for " + host_rate_text(*host) + ".", rate};
        const bool channels_known = refusal.inputs > 0 && refusal.outputs > 0;
        if (channels_known ? !detail::channels_fit(refusal.inputs, refusal.outputs, *host)
                           : !rate) {
            if (host->inputs == 2 && host->outputs == 2)
                return {"Choose a mono, stereo or true-stereo filter for this stereo track.",
                        !rate};
            // DIAG-39: a mono track (GarageBand gives an effect one channel
            // there) takes a mono filter; a stereo one plays on a stereo
            // track, which GarageBand offers instead of routing settings.
            if (host->inputs == 1 && host->outputs == 1)
                return {channels_known && detail::channels_fit(refusal.inputs, refusal.outputs,
                                                               HostLayout{host->sample_rate, 2, 2})
                            ? "Choose a mono filter for this mono track, or put Convolver on a "
                              "stereo track."
                            : "Choose a mono filter for this mono track.",
                        !rate};
            return {"Choose a filter for " + ports(host->inputs, host->outputs) + ".", !rate};
        }
        return {"The host audio settings have changed. Try the filter again.", false};
    }
    return {original_fix.empty() ? "Technical details, below, give the whole reason."
                                 : original_fix};
}
// DIAG-41: whether the host has left the settings a refusal's message
// names (HostFailure::host: the rate, the channels or both, the others 0).
// A refusal that names none (one no host was known for, or one that holds
// whatever the host) counts as unchanged.
bool rate_named(const HostLayout& then) {
    return then.sample_rate != 0;
}
bool channels_named(const HostLayout& then) {
    return then.inputs != 0 || then.outputs != 0;
}
bool settings_changed(const HostFailure& refusal, const HostLayout& now) {
    if (!refusal.host)
        return false;
    const auto& then = *refusal.host;
    return (rate_named(then) && !same_rate(then, now)) ||
           (channels_named(then) && (then.inputs != now.inputs || then.outputs != now.outputs));
}
// DIAG-41: a refusal's problem once settings_changed(), in the past: what
// the refused filter is for and what the host had then, so the window never
// puts settings that have gone beside a fix for the present ones.
std::string refused_then(const HostFailure& f) {
    const auto& then = *f.host;
    const std::string since = "; the host's settings have changed since.";
    if (f.list)
        return "No entry in the list fitted " + host_rate_text(then) + " with " +
               detail::counts(then.inputs, then.outputs) + ", the host's settings at the time" +
               since;
    // "The filter", as the refusal's own problem calls it, and each setting
    // the message named, of the filter and of the host.
    std::string filter = "The filter", host = "the host";
    if (rate_named(then)) {
        filter += f.sample_rate > 0 ? " is for " + std::to_string(f.sample_rate) + " Hz"
                                    : std::string(" is for another rate");
        host += " ran at " + host_rate_text(then);
    }
    if (channels_named(then)) {
        const auto* both = rate_named(then) ? " and" : "";
        filter += both + (f.inputs || f.outputs ? " has " + detail::counts(f.inputs, f.outputs)
                                                : std::string(" has other channel counts"));
        host +=
            both + std::string(" gave the plug-in ") + detail::counts(then.inputs, then.outputs);
    }
    return filter + ", and " + host + " at the time" + since;
}
// Active can also mean that only the dry signal is heard. Mix has no
// effect where the filter has no dry path (a crossover, for example).
bool silent_filter(const HostFilter& filter, const HostSettings& settings) {
    return filter.filter_plays_silence() || !applied_gain_db(settings, filter.gains());
}
bool dry_only(const HostFilter& filter, const HostReportFacts& facts) {
    const auto mix = detail::clamp_mix(facts.settings.mix);
    return facts.host && dry_signal(filter, *facts.host) && mix < 1 &&
           (mix == 0 || silent_filter(filter, facts.settings));
}

// Put the choices that work on this track before the scrolling list of
// filenames. A rate that needs different channels is not a remedy here.
std::string list_rate_hint(const HostFilter& filter, const HostFailure& failure,
                           const std::optional<HostLayout>& host) {
    if (!host || !filter.list() || failure.kind != HostFailureKind::sample_rate)
        return {};
    auto layout = *host;
    layout.fractional_rate = 0;
    std::vector<std::string> rates;
    for (const int rate : list_choices(filter, failure, host).rates) {
        layout.sample_rate = rate;
        if (suits_host(*filter.list(), layout)) {
            if (rates.size() == 3)
                return " Try " + either(rates) + " Hz.";
            rates.push_back(std::to_string(rate));
        }
    }
    return rates.empty() ? "" : " This track can use " + either(rates) + " Hz.";
}

// The retained filter has its own sentence after the refusal. Keep its name
// verbatim, including the capitalization chosen by the user.
std::string kept_words(const HostFilter& filter, const HostReportFacts& facts) {
    const auto selected = heading_name(filter.accepted(), "");
    const auto& refusal = filter.rejection();
    const auto origin = refusal ? kept_origin(refusal->request, filter.accepted()) : "";
    const std::string name =
        selected.empty() ? "The previous filter" : "The filter “" + selected + "”" + origin;
    const auto& host = facts.host;
    const bool dry = host && dry_signal(filter, *host);
    if (filter.kept_unsuited()) {
        const auto& c = *filter.filter();
        // DIAG-34: a list plays at any of its entries' settings.
        const auto& failure = *filter.failure();
        const auto choices = list_choices(filter, failure, host);
        std::vector<std::string> wanted;
        if (failure.kind == HostFailureKind::sample_rate) {
            for (const auto rate : choices.rates)
                wanted.push_back(std::to_string(rate));
            if (wanted.empty())
                wanted.push_back(std::to_string(c.sample_rate));
        } else {
            for (const auto& [inputs, outputs] : choices.counts)
                wanted.push_back(ports(inputs, outputs));
            if (wanted.empty())
                wanted.push_back(ports(c.input_channels, c.output_channels));
        }
        return name + " is still selected and will play " +
               (failure.kind == HostFailureKind::sample_rate ? "at " + either(wanted) + " Hz."
                                                             : "with " + either(wanted) + ".") +
               // PLUG-84: silent until then, bypass too.
               (host && facts.bypassed ? std::string(" Until then the outputs are silent, with "
                                                     "bypass on too.")
                : host && facts.running
                    ? " " + failure_consequence(*filter.failure(), &*host, dry, false)
                    : std::string());
    }
    // A retained filter that failed to start has no processor to pass even dry audio.
    if (filter.failure()->silent)
        return name + " is still selected. Convolver plays silence.";
    if (facts.bypassed && host)
        return name + " is still selected. " + bypass_sentence(true, dry);
    if (!host || !facts.running)
        return name + " is still selected.";
    if (dry_only(filter, facts))
        return name + " is still selected. Only the dry signal plays.";
    if (silent_filter(filter, facts.settings))
        return name + " is still selected. Convolver plays silence.";
    return name + " keeps playing.";
}

void fill_message(HostReport& m, const HostFilter& filter, const HostReportFacts& facts) {
    const auto& host = facts.host;
    const auto* layout = host ? &*host : nullptr;
    const auto& failure = filter.shown_failure();
    // PLUG-44 (jrp's review of 735b0af): a request refused after the filter
    // Convolver keeps is the user's latest action, so it is explained first,
    // even while the kept filter's own wait is the failure Status shows.
    const auto& refusal = filter.rejection();
    const bool kept_after_refusal =
        filter.filter() && refusal && refusal->request.number != filter.accepted().number;
    const auto& explained = kept_after_refusal ? refusal : failure;
    const auto choose = facts.chooses_files ? "choose filter" : "";
    // PLUG-36 (jrp, 20 November 2026), PLUG-39 step 4: with bypass on, what
    // plays is what bypass plays, as host_status() says; playing_words() and
    // failure_consequence() say it.
    const auto no_filter_plays = [&] {
        // PLUG-44: before the host's settings, the heading's "No filter loaded" and the
        // status say there is no filter; what follows says why nothing is
        // known yet.
        if (!host)
            return std::string();
        // PLUG-52: the heading's "No filter loaded" and the status already say there is
        // no filter, so the message starts with what plays ("Audio passes
        // unchanged."); the log puts "No filter." before the same words.
        return no_filter_words(filter, *host, facts.settings, facts.bypassed);
    };
    const auto take = [&](const detail::Advice& a) {
        m.problem = detail::as_sentence(a.problem);
        m.cause = a.cause;
        m.fix = a.fix;
        m.note = a.note;
    };
    // Which state the report explains, in the order Status gives it
    // (host_status_value()).
    const auto status = host_status_value(filter, host, facts.settings, facts.bypassed);
    // PLUG-44: a filter that waits for settings that suit it shows Mismatch,
    // and is explained as a filter that does not suit the host.
    if ((status == HostStatus::load_failed || filter.waits_for_settings()) && explained) {
        auto a = failure_message(*explained);
        for (auto* part : {&a.problem, &a.cause, &a.fix, &a.note})
            *part = short_paths(std::move(*part), *explained);
        take(a);
        if (kept_after_refusal)
            m.plays = kept_words(filter, facts);
        else {
            m.plays = failure_consequence(*explained, layout, layout && dry_signal(filter, *layout),
                                          facts.bypassed);
            // PLUG-42 (jrp, 21 November 2026): a filter kept although it
            // does not suit the host plays at the next start that suits it.
            if (filter.kept_unsuited()) {
                m.plays += list_rate_hint(filter, *explained, facts.host);
                m.plays += " The filter is kept and waits until the host next starts "
                           "the plug-in with matching settings.";
            }
        }
        // DIAG-28 (jrp, 4 December 2026): a restored failure says first what
        // the user hears, in jrp's words; the log keeps the full message.
        if (explained->kind == HostFailureKind::saved_failure && !kept_after_refusal) {
            m.problem = "No filter is playing.";
            m.plays.clear();
            m.cause = "The project or preset was saved after a filter failed to load.";
            m.fix = facts.chooses_files ? "Choose a filter to hear audio again."
                                        : "Load a Convolver preset to hear audio again.";
            m.note.clear();
        }
        if (chosen_away(explained->kind))
            m.action = choose;
        // Faults the load failure hides from the status.
        if (filter.faults().any())
            detail::append(m.note,
                           detail::as_sentence("While audio played: " +
                                               fault_advice(filter.faults(), true).problem));
    } else if (status == HostStatus::fault) {
        take(fault_advice(filter.faults(), false));
        if (filter.filter()) {
            // With no processor running (stopped, or not started yet), even
            // with the host's layout still known after a stop, nothing
            // plays: say what happens when it starts.
            m.plays = facts.bypassed
                          ? bypass_sentence(host.has_value(), host && dry_signal(filter, *host))
                      : facts.running ? std::string("The filter keeps playing.")
                                      : std::string("The filter is kept and plays when the host "
                                                    "starts again.");
        } else {
            // Faults are counted with no filter too (the host's samples).
            m.plays = no_filter_plays();
            detail::append(m.note, load_fix(facts.chooses_files));
            m.action = choose;
        }
    } else if (status == HostStatus::bypassed) {
        // PLUG-76: Status already says "Bypassed: the input plays unfiltered."
        // (and copied diagnostics include Status), so ordinary dry-path bypass
        // shows no message box. Keep the visible explanation when a filter has
        // no dry signal (such as a crossover) or the host layout is unknown.
        const auto& c = *filter.filter();
        const auto rule = dry_signal_rule(filter, host);
        if (!host) {
            m.plays = "No filter is applied. Turn bypass off to hear the filter.";
        } else if (rule == HostDrySignal::chosen) {
            m.plays = std::string("The outputs are silent, as ") + no_dry_reason(rule) +
                      ". Turn bypass off to hear the filter.";
        } else if (rule != HostDrySignal::present) {
            m.plays = "The outputs are silent: " +
                      (rule == HostDrySignal::filter_counts
                           ? "with " + ports(c.input_channels, c.output_channels) + ", "
                           : std::string(no_dry_reason(rule)) + ", so ") +
                      "the filter has no unfiltered signal to play. Turn bypass off to hear the "
                      "filter.";
        }
    } else if (status == HostStatus::active || status == HostStatus::silent ||
               status == HostStatus::unchecked || status == HostStatus::mismatch) {
        // PLUG-22: while it plays, the window's heading names the filter and
        // the Audio section describes it, so nothing is said here.
        if (!host && filter.awaiting()) // PLUG-27, jrp's words (20 November 2026).
            m.plays = "Filter selected. Waiting for the host's audio settings. Convolver checks "
                      "the filter when the host plays audio through the plug-in.";
        else if (!host && filter.list()) // EDGE-1.
            m.plays = "Waiting for the host's sample rate and channels to select a list entry.";
        else if (!host)
            m.plays = "Waiting for the host's sample rate and channels to check the filter.";
        // DIAG-39: a Gain mode with no gain for the filter silences it,
        // which matters more than a notice; not for a list's provisional
        // entry, which the Gain row does not judge either (`unchosen`).
        if (const auto silent = gain_silence(facts.settings, filter.gains());
            filter.filter() && (host || !filter.list()) && !silent.problem.empty())
            take(silent);
        else if (host && !filter.notice().empty())
            take(filter.notice());
        // EDGE-4
        if (filter.refused_slot())
            detail::append(m.note, detail::as_sentence(slot_refusal(filter)));
        // DIAG-40: a filter that plays no sound, with Mix letting the dry
        // signal through, is Active, not Silent: the message says so.
        if (status == HostStatus::active && filter.filter() &&
            silent_filter(filter, facts.settings) && dry_only(filter, facts))
            m.plays = "Only the dry signal plays.";
    } else if (status == HostStatus::load_failed) {
        if (host) // Without one, what plays is said below.
            m.plays = playing_words(filter, *host, facts.settings, facts.bypassed);
        m.fix = "Load a filter made for the host's sample rate and channels.";
        m.action = choose;
    } else {
        m.plays = no_filter_plays();
        m.fix = load_fix(facts.chooses_files);
        m.action = choose;
    }
    // PLUG-52: with no filter, the part for what plays says that nothing
    // plays yet, rather than only why nothing is known.
    if (!host && !filter.filter() && !failure)
        m.plays = "Nothing plays until the host starts the plug-in.";
    else if (!host && !(filter.filter() && !failure))
        detail::append(m.plays, "The host has not sent its audio settings yet.");
    // PLUG-44: a Latency not in use yet is said by the window's Latency row
    // and the Status line, not again in the message.
}

// The message as text: the problem and what plays, then the labelled parts.
std::string explanation(const HostReport& m) {
    auto text = m.problem;
    detail::append(text, m.plays);
    return detail::advice_text({std::move(text), m.cause, m.fix, m.note});
}

std::size_t longest_taps(const Configuration& c) {
    std::size_t longest = 0;
    for (const auto& path : c.paths)
        longest = std::max(longest, path.impulse.size());
    return longest;
}

// Whose rate a problem note names: the filter that cannot play, or a
// refused file while the previous filter keeps playing.
std::string refused_words(const HostFailure& failure) {
    return failure.silent ? "the filter is for " : "the refused file is for ";
}

std::string decibels(double value) {
    // Anything that rounds to 0.0 reads "+0.0 dB", never "−0.0 dB".
    return detail::signed_text(detail::fixed_text(std::abs(value) < 0.05 ? 0.0 : value, 1, true) +
                               " dB");
}

// "In 2 ×0.5": one route's channel, from 1, with its gain when that is not 1.
std::string route_word(const Route& route, const char* side) {
    auto text = std::string(side) + " " + std::to_string(route.channel + 1);
    if (route.gain != 1)
        text += " ×" + detail::general_text(static_cast<double>(route.gain), 3);
    return text;
}

// DIAG-36: limit each route expression separately. A single path can
// repeat a mix of 4096 inputs on 4096 output routes.
constexpr std::size_t max_route_terms = 256;

// Which input feeds which output, in playback order. For a mono filter
// repeated on each channel, only the displayed channel number changes.
std::string routing_words(const Configuration& c, std::size_t channels) {
    constexpr std::size_t shown = 4;
    const auto total = c.paths.size() * std::max<std::size_t>(1, channels);
    std::string text;
    for (std::size_t i = 0; i < std::min(shown, total); ++i) {
        const auto& path = c.paths[i % c.paths.size()];
        const auto side = [&](const std::vector<Route>& routes, bool input) {
            if (routes.size() > max_route_terms)
                return std::to_string(routes.size()) + (input ? " input routes" : " output routes");
            std::string words;
            for (auto route : routes) {
                if (channels)
                    route.channel = i / c.paths.size();
                words += (words.empty() ? "" : " + ") + route_word(route, input ? "In" : "Out");
            }
            return words;
        };
        text += (text.empty() ? "" : ", ") + side(path.inputs, true) + " → " +
                side(path.outputs, false);
    }
    if (total > shown)
        text += ", and " + std::to_string(total - shown) + " more";
    return text;
}

// PLUG-51: one reference line for each output, so a crossover's every path
// shows and an output that nothing feeds can be seen: "Out 3" with the
// inputs that reach it through the filter, each path's own inputs in
// brackets when the path's output gain is not 1 ("(In 1 + In 2) ×0.5"),
// several paths joined by "; " (bracketed before the output's own delay),
// and the channels' delays. An output no path reaches is silent, in bypass
// too: its own input does not feed it, so there is no dry signal
// (PLUG-130). A filter that does not play (`idle`:
// kept unsuited, or the host could not start it) is only described, each
// line marked "(not playing)" as the Routing fact is, with no claim about
// what plays (independent review of e76eba6). `channels` > 0 is EDGE-3's
// one-channel filter on that many channels.
void add_output_routes(std::vector<HostOutput>& lines, const Configuration& c, std::size_t channels,
                       bool idle) {
    const auto delay_words = [&](const std::vector<std::size_t>& delays, std::size_t channel) {
        const auto frames = channel < delays.size() ? delays[channel] : 0;
        if (frames == 0)
            return std::string();
        // Under 0.05 ms in frames only, as Tail, not "(0.0 ms)".
        const auto time = static_cast<double>(frames) * 20000.0 >= c.sample_rate
                              ? duration(frames, c.sample_rate)
                              : std::string();
        return " delayed " + std::to_string(frames) + (frames == 1 ? " frame" : " frames") +
               (time.empty() ? "" : " (" + time + ")");
    };
    const std::size_t outputs = channels ? channels : c.output_channels;
    // What reaches each output, and through how many routes. PLUG-66: the
    // punctuation follows from the routes, not from searching the words.
    struct Feed {
        std::string text;
        std::size_t routes = 0;
        std::uint64_t terms = 0; // Inputs times outputs can exceed 32 bits across paths.
    };
    std::vector<Feed> feeds(outputs);
    for (std::size_t copy = 0; copy < std::max<std::size_t>(channels, 1); ++copy)
        for (const auto& path : c.paths) {
            if (path.inputs.empty())
                continue; // Nothing reaches the outputs; every loader refuses it.
            std::string from;
            const bool bare = path.inputs.size() == 1 && path.inputs[0].gain == 1 &&
                              delay_words(c.input_delays, path.inputs[0].channel).empty();
            for (const auto& route : path.outputs) {
                const auto out = channels ? copy : route.channel;
                if (out >= outputs)
                    continue;
                auto& feed = feeds[out];
                ++feed.routes;
                feed.terms += path.inputs.size();
                if (feed.terms > max_route_terms)
                    continue;
                // Build the input mix only if an output will show it.
                if (from.empty()) {
                    for (const auto& input : path.inputs) {
                        auto shown = input;
                        if (channels)
                            shown.channel = copy;
                        from += (from.empty() ? "" : " + ") + route_word(shown, "In") +
                                delay_words(c.input_delays, input.channel);
                    }
                }
                auto part = from;
                // The gain written as the inputs' are, in any host locale (PLUG-55).
                if (route.gain != 1)
                    part = (bare ? from : "(" + from + ")") + " ×" +
                           detail::general_text(static_cast<double>(route.gain), 3);
                feed.text += (feed.text.empty() ? "" : "; ") + part;
            }
        }
    for (std::size_t out = 0; out < outputs; ++out) {
        const auto own = std::to_string(out + 1);
        auto& feed = feeds[out];
        auto text = std::move(feed.text);
        const bool summarised = feed.terms > max_route_terms;
        if (summarised)
            text = std::to_string(feed.routes) +
                   (feed.routes == 1 ? " output route" : " output routes") + " (details omitted)";
        const auto later = delay_words(c.output_delays, channels ? 0 : out);
        if (!text.empty() && !later.empty())
            text = (feed.routes > 1 && !summarised ? "(" + text + ")" : text) + ", output" + later;
        if (idle)
            text = (text.empty() ? std::string("nothing") : text) + " (not playing)";
        else if (text.empty())
            text = "nothing: silent, in bypass too";
        lines.push_back({"Out " + own, {}, std::move(text)});
    }
}

bool delayed(const Configuration& c) {
    const auto any = [](const std::vector<std::size_t>& delays) {
        return std::ranges::any_of(delays, [](std::size_t d) { return d != 0; });
    };
    return any(c.input_delays) || any(c.output_delays);
}

// PLUG-44: channel counts as the facts under the filter's name write them,
// "2 in → 2 out", so the window uses one form (Status keeps ASCII ports()).
std::string arrow_ports(std::size_t inputs, std::size_t outputs) {
    return std::to_string(inputs) + " in → " + std::to_string(outputs) + " out";
}

// The Audio section: the host's values and what plays, each a short value
// with a short note; a mismatch is a problem note naming the filter's
// value (jrp, 7 November 2026: "Host sample rate" and the like rather than
// prose). The filter's own values are the facts under its name.
// (docs/use/plugin-window.md).
std::vector<HostFact> audio_facts(const HostFilter& filter, const HostReportFacts& facts) {
    std::vector<HostFact> audio;
    const auto& host = facts.host;
    const auto& c = filter.filter();
    const auto& failure = filter.shown_failure();
    const int rate = host ? host->sample_rate : 0;
    // EDGE-1: no entry of a list is chosen before the host's settings are
    // known, so no entry's routing, tail or headroom is shown.
    const bool unchosen = filter.list() && !host;
    if (!host) {
        // PLUG-44: one line, not two with the message's words again.
        // DIAG-26: a value of its own, capitalised as the others are; hosts
        // send their audio settings when they set the plug-in up, not on Play.
        audio.push_back({"Host audio settings",
                         "Not sent by the host yet",
                         {},
                         false,
                         "The sample rate and channels the host runs the plug-in with. Hosts "
                         "send them when they set the plug-in up, usually when it is added or "
                         "the project opens."});
    } else if (c &&
               !(failure && (failure->kind == HostFailureKind::sample_rate ||
                             failure->kind == HostFailureKind::channels)) &&
               host->fractional_rate == 0 && host->sample_rate == c->sample_rate &&
               host->inputs == c->input_channels && host->outputs == c->output_channels) {
        // PLUG-44: what the host gives matches the facts under the filter's
        // name, so one line says so rather than repeating them (also after
        // a refusal for another reason, an unreadable file say).
        audio.push_back({"Host audio settings",
                         host_rate_text(*host) + ", " + arrow_ports(host->inputs, host->outputs),
                         "✓ matches the filter", false,
                         "The sample rate and channels the host runs the plug-in with: the "
                         "filter's own."});
    } else {
        HostFact sample_rate{"Host sample rate",
                             host_rate_text(*host),
                             {},
                             false,
                             "The rate the host runs the plug-in at. A filter must be made for "
                             "the same rate: Convolver does not resample."};
        if (failure && failure->kind == HostFailureKind::sample_rate && failure->sample_rate > 0) {
            // DIAG-34: a kept list's entries, every rate it has.
            std::vector<std::string> rates;
            for (const auto choice : list_choices(filter, *failure, host).rates)
                rates.push_back(std::to_string(choice));
            sample_rate.note =
                refused_words(*failure) +
                (rates.empty() ? std::to_string(failure->sample_rate) : either(rates)) + " Hz";
            sample_rate.problem = true;
        }
        audio.push_back(std::move(sample_rate));

        HostFact channels{"Host channels",
                          arrow_ports(host->inputs, host->outputs),
                          {},
                          false,
                          "The inputs and outputs the host gives the plug-in."};
        if (failure && failure->kind == HostFailureKind::channels &&
            (failure->inputs || failure->outputs)) {
            std::vector<std::string> counts; // DIAG-34: as for the rate.
            for (const auto& [inputs, outputs] : list_choices(filter, *failure, host).counts)
                counts.push_back(arrow_ports(inputs, outputs));
            channels.note =
                (failure->silent ? std::string("the filter has ")
                                 : std::string("the refused file has ")) +
                (counts.empty() ? arrow_ports(failure->inputs, failure->outputs) : either(counts));
            channels.problem = true;
        } else if (c) {
            // PLUG-23: a host that gives more inputs than the filter reads.
            if (const auto ignored = ignored_inputs(*c, *host); !ignored.empty())
                channels.note = "(" + ignored + " ignored)";
        }
        audio.push_back(std::move(channels));
    }

    // PLUG-44: with no filter there is no routing to show; EDGE-1: nor
    // before a list's entry is chosen.
    if (c && !unchosen) {
        // A filter the host could not start stays accepted (it is saved),
        // but it does not play.
        const bool idle = failure && failure->silent;
        // EDGE-3: a one-channel filter shows the routes it plays on the
        // host's channels; true stereo is named.
        const bool each = host && !idle && plays_on_each_channel(*c, *host);
        auto routes = routing_words(*c, each ? host->inputs : 0);
        // DIAG-28: bypass is named here too, as the routes do not play then.
        const std::string kind = idle                      ? "not playing"
                                 : each                    ? "mono filter on each channel"
                                 : true_stereo_routing(*c) ? "true stereo"
                                 : delayed(*c)             ? "with input or output delays"
                                                           : "";
        const std::string bypass = facts.bypassed && !idle ? "bypassed" : "";
        audio.push_back(
            {"Routing", std::move(routes),
             kind.empty() && bypass.empty()
                 ? std::string()
                 : "(" + kind + (kind.empty() || bypass.empty() ? "" : ", ") + bypass + ")",
             false,
             "Which input feeds which output through the filter; ×0.5 is a linear "
             "gain on that route (half the level). A filter with one input and one "
             "output plays on each channel, and a four-channel IR file on two "
             "channels plays as true stereo. Technical details cover every output and "
             "summarise very long mixes."});
    }

    // PLUG-22: the latency is not a fact here; the Latency setting shows the
    // time it adds, and the note says when a choice is not in use yet.
    // PLUG-44: Tail shows only when it says more than the filter's
    // Length: a filter of n taps rings out for n - 1 frames at its own rate,
    // so the line shows for delays, a Latency, another rate, or with no
    // filter a tail that is not zero. Compared in frames, as the two round
    // differently as times.
    const auto frames = [](std::size_t n) { return std::to_string(n) + " frames"; };
    // PLUG-46: a stopped filter's tail counts at its own rate, so it is
    // shown and compared at that rate.
    const int tail_rate = facts.tail_rate > 0 ? facts.tail_rate : rate;
    const auto ring_out =
        facts.tail_frames == 0 ? std::string("none")
        // Under 0.05 ms reads as frames, not "0.0 ms".
        : tail_rate && static_cast<double>(facts.tail_frames) * 20000.0 >= tail_rate
            ? duration(facts.tail_frames, tail_rate)
            : frames(facts.tail_frames);
    // EDGE-1: before a list's entry is chosen, no tail is shown: the one
    // published is the first entry's.
    const bool says_more = unchosen ? false
                           : c      ? facts.tail_frames + 1 != longest_taps(*c) ||
                                          (tail_rate && tail_rate != c->sample_rate)
                                    : facts.tail_frames != 0;
    if (says_more)
        audio.push_back({"Tail", ring_out, "", false,
                         "How long the output goes on after the input stops (the filter's tail)."});

    if (c && !unchosen && filter.filter_peak() > 0) {
        // As HostProcessor::process() applies them: Gain on the filtered
        // path only, then Mix adds the dry input at 1 - m (with a dry
        // signal; otherwise Mix is 1). The bound is
        // m * g * peak + (1 - m), so for any m > 0 the Gain that rules out
        // clipping is 1 / peak whatever the Mix, and at m = 0 nothing can.
        const double peak = filter.filter_peak();
        const bool mixes = dry_signal_rule(filter, host) == HostDrySignal::present;
        // EDGE-4: No filter leaves the settings alone.
        const bool none = no_filter(filter.slot());
        const double mix = mixes && !none ? detail::clamp_mix(facts.settings.mix) : 1.0;
        // PLUG-10: the gain that plays in the Gain mode (silence without a
        // figure, which cannot clip either).
        const auto played =
            none ? std::optional(0.) : applied_gain_db(facts.settings, filter.gains());
        const double no_clip_db = -20 * std::log10(peak);
        const bool within_full_scale = mix == 0 || !played || *played <= no_clip_db;
        const bool set = facts.settings.gain_mode == GainMode::set;
        // EDGE-14: the Gain to set, as Match loudness adds its own part.
        const double gain_limit_db =
            no_clip_db -
            (set && facts.settings.match_loudness ? match_loudness_db(filter.gains()) : 0);
        // PLUG-52: a long reverb's bound is far above what music makes
        // through it (bound_far_above_music()), so following the bound alone
        // leaves it almost silent. The note then names Estimated first, with
        // its figure.
        const bool far = filter.gains().bound_far_above_music;
        const auto estimate = filter.gains().estimate_db;
        const std::string rarely =
            !far       ? std::string()
            : estimate ? "rarely reached by music: Gain mode Auto (Estimated) plays " +
                             decibels(*estimate) + "; "
                       : std::string("rarely reached by music: try Gain mode Auto (Estimated); ");
        std::string note;
        if (within_full_scale) {
            // DIAG-28: the bound holds for input up to full scale.
            // DIAG-31: Clip-safe on such a filter is far quieter than music
            // needs (a user's 7 s cathedral reverb: -37.9 dB, 35 dB below Estimated).
            note = none  ? "won't clip input up to full scale"
                   : set ? "won't clip input up to full scale at this Gain and Mix"
                   : facts.settings.gain_mode == GainMode::no_clipping
                       ? rarely + "won't clip input up to full scale in this Gain mode and Mix"
                       : "won't clip input up to full scale in this Gain mode and Mix";
        } else if (set && gain_limit_db >= min_gain_db) {
            // The user enters this number. Rounding to nearest could suggest
            // a gain above the bound (a twofold peak needs more than -6.0 dB).
            const double manual_db = std::floor(gain_limit_db * 10) / 10;
            note = rarely + "set Manual gain to " + decibels(manual_db) + " or lower";
        } else if (!filter.gains().no_clipping_db) {
            note = "reduce the filter's gain in the source file; Clip-safe plays silence";
        } else if (set) {
            note = rarely + "Manual gain cannot go low enough; use Gain mode Clip-safe (Static)";
        } else {
            note = facts.settings.gain_mode == GainMode::estimate && far
                       ? "rarely reached by music; Gain mode Clip-safe (Static) rules out clipping"
                       : rarely + "Gain mode Clip-safe (Static) rules out clipping";
        }
        audio.push_back(
            // jrp (29 November 2026): the bound rounds up for display, the
            // mirror of the Manual gain rounding down, so the two agree
            // ("up to +6.1 dB", "set Manual gain to −6.1 dB") and the figure
            // shown is never below the bound; the calculations above keep
            // full precision.
            // DIAG-28: not a meter of what plays, so not "peak" alone.
            {"Theoretical peak", "up to " + decibels(std::ceil(-no_clip_db * 10) / 10),
             "(" + note + ")", false,
             "The loudest output any full-scale input could make through the filter, at most, "
             "rounded up to a tenth of a decibel. "
             "Allow for float rounding. Music is usually quieter. For a long reverb "
             "it can be tens of decibels above what music reaches; Gain mode Auto (Estimated) "
             "plays a level worked out from how loud noise would come out of the filter."});
    }
    // EDGE-13: when the loudest sample comes, which for many filters is their
    // delay, and whether the filter has one at every frequency.
    if (c && !unchosen && !no_filter(filter.slot()) && !filter.kept_unsuited() &&
        filter.filter_peak() > 0 && rate > 0)
        if (const auto delay = filter.delay(); delay.loudest || delay.frames)
            audio.push_back(
                {"Loudest sample", "after " + duration(delay.loudest, c->sample_rate),
                 delay.kind == FilterDelay::Kind::shared
                     ? "(the filter delays every frequency alike, so its delay can be reported)"
                     : "",
                 false,
                 "How long after a click goes in the filter's loudest sample plays, beside "
                 "Latency. Report filter delay tells the host this time for a filter that "
                 "delays every frequency by the same time, such as a linear-phase one."});
    // PLUG-52 (jrp's look at the window, 26 November 2026): the host's
    // block size is with the reference lines, so its milliseconds are not
    // read as delay the plug-in adds beside Latency.
    return audio;
}

// DIAG-28: the request's number is the log's ("Request 3: ").
std::string request_reference(const HostRequest& r) {
    return (r.source == HostFilterSource::file && !r.path.empty()
                ? r.path
                : std::string("the project or preset")) +
           (r.number ? " (request " + std::to_string(r.number) + " in the log)" : std::string());
}
// PLUG-53: the accepted filter's file, and with a named preset the filter
// file's name it keeps first, since the heading names the preset
// ("impulse.wav, from /presets/echo.vstpreset (request 3 in the log)").
std::string filter_reference(const HostRequest& r) {
    if (!r.preset.empty() && !r.name.empty())
        return r.name + ", from " + request_reference(r);
    return request_reference(r);
}

std::atomic<std::uint64_t> reports_built{0};
} // namespace

std::uint64_t host_reports_built() noexcept {
    return reports_built.load(std::memory_order_relaxed);
}

std::uint64_t HostReportCount::operator()(const HostFilter& filter, const HostReportFacts& facts) {
    if (count_ != 0 && filter.revision() == revision_ && facts == facts_)
        return count_;
    // Shared by every instance, as HostFilter::revision() is.
    static std::atomic<std::uint64_t> last{0};
    auto copied = facts; // First: it may throw, and nothing then changes.
    facts_ = std::move(copied);
    revision_ = filter.revision();
    count_ = last.fetch_add(1, std::memory_order_relaxed) + 1;
    return count_;
}

std::string mix_note(HostDrySignal dry) {
    if (dry == HostDrySignal::present)
        return {};
    std::string note = std::string(no_dry_reason(dry)) +
                       ", so there is no dry signal: Mix has no effect, and bypass plays silence.";
    note[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(note[0])));
    return note;
}

std::string no_filter_note() {
    return "No filter plays your sound as it is, so Gain and Mix have no effect now.";
}

namespace {
// EDGE-4: why No filter cannot play, short enough for the button that would.
std::string no_filter_reason(const HostFilter& filter, const Advice& refused) {
    if (refused.empty())
        return {};
    return filter.outputs().never_unfiltered.value_or(false)
               ? "Never play unfiltered sound is on."
               : "Not for a crossover: unfiltered sound could reach a tweeter.";
}
// EDGE-4: HostWindowFacts::comparison.
void fill_comparison(HostComparison& to, const HostFilter& filter, const HostReportFacts& facts) {
    to.filters = filter.filters_number();
    if (const auto* last = filter.put_back()) {
        const auto& slots = last->bank->slots;
        const auto gone = std::ranges::find(slots, last->removed, &HostSlot::letter);
        if (gone != slots.end()) {
            to.put_back = slot_title(*gone);
            // The host may have chosen another filter meanwhile, so neither of
            // the versions need be one of the two compared.
            if (last->bank->is_version(gone->letter)) {
                const auto before = *last->bank->before;
                const auto names =
                    version_names(last->sources[before % max_bank_slots].changed,
                                  last->sources[last->bank->now % max_bank_slots].changed);
                to.put_back = gone->letter == before ? names.before : names.now;
            }
        }
    }
    if (!filter.filter())
        return;
    to.can_compare = true;
    const auto& plays = filter.slot();
    const auto* other = filter.partner();
    const auto levels = filter.levels(facts.settings, facts.host ? facts.host->inputs
                                                                 : filter.filter()->input_channels);
    if (const auto& kept = filter.accepted();
        kept.newer && !filter.comparison().is_version(plays.letter)) {
        auto names = version_names(kept.changed, *kept.newer);
        to.newer = true;
        to.kept_title = std::move(names.before);
        to.newer_at = std::move(names.now_time);
    }
    if (!other) {
        to.no_filter_refused = no_filter_reason(filter, filter.no_filter_refusal());
        if (plays.offset_db != 0) {
            to.own_offset_db = plays.offset_db;
            // As into_gain() asks.
            const auto total =
                levels[0].total_db().value_or(INFINITY) - levels[0].loudness_match_db;
            to.clearing_is_louder = !(total >= min_gain_db && total <= max_gain_db);
        }
        return;
    }
    to.active = true;
    to.blind_refused = detail::as_sentence(blind_refusal(filter).problem);
    if (const auto& r = filter.revealed()) {
        to.revealed = r->line;
        to.revealed_whole = r->whole;
    }
    if (!no_filter(plays) && !no_filter(*other))
        to.no_filter_refused = no_filter_reason(filter, filter.no_filter_refusal());
    // Two versions of a file are one slot, so the mark of either is both's.
    const auto marked = [&](const HostSlotHead& slot) {
        const auto& head = filter.comparison();
        const auto of = [&](std::uint32_t letter) {
            const auto* found = filter.slot(letter);
            return found && found->reference;
        };
        return head.is_version(slot.letter) ? of(*head.before) || of(head.now) : slot.reference;
    };
    if (!marked(plays))
        to.reference_refused = detail::as_sentence(reference_refusal(filter).problem);
    to.match_levels = filter.comparison().match_levels;
    to.match_timing = filter.comparison().match_timing;
    const auto lag = filter.partner_lag_ms();
    to.versions = filter.versions();
    to.holds_versions = filter.comparison().before.has_value();
    const auto shown = [&](std::uint32_t letter) {
        return filter.comparison().is_version(letter) ? *filter.comparison().before : letter;
    };
    const auto before = filter.comparison().before.value_or(0);
    if (to.versions)
        to.changed_at =
            version_names(filter.version_before().changed, filter.version_now().changed).now_time;
    const auto unavailable = [&](const HostSlotHead& slot, const Advice& unsuited) {
        return no_filter(slot)
                   ? no_filter_reason(filter,
                                      unsuited.empty() ? filter.no_filter_refusal() : unsuited)
                   : detail::as_sentence(unsuited.problem);
    };
    auto titles = compared_titles(filter);
    for (std::size_t i = 0; i < 2; ++i) {
        const auto& slot = i ? *other : plays;
        const bool first = to.versions ? slot.letter == before : filter.plays_second() == (i == 1);
        auto& side = to.sides[first ? 0 : 1];
        side.letter = slot.letter;
        side.slot = shown(slot.letter);
        side.none = no_filter(slot);
        side.title = std::move(titles[i]);
        side.name = slot_title(slot);
        if (const auto& r = filter.revealed())
            side.was = slot.letter == r->letters[0] ? 1 : slot.letter == r->letters[1] ? 2 : 0;
        side.plays = i == 0;
        side.reference = marked(slot);
        side.silent = !levels[i].level_db;
        side.reduction_db = levels[i].offset_db + levels[i].match_db;
        side.total_db = levels[i].total_db();
        side.loudness_match_db = levels[i].loudness_match_db;
        if (lag && (i ? *lag > 0 : *lag < 0))
            side.later_ms = std::abs(*lag);
        if (to.match_timing && slot.delay_ms > 0)
            side.delay_ms = slot.delay_ms;
        side.unavailable = unavailable(slot, i ? filter.partner_unsuited() : Advice{});
    }
    to.host_switches = !to.versions && facts.host && filter.host_switching(*facts.host).on;
    for (std::size_t i = 0; i < filter.others(); ++i) {
        const auto& slot = filter.other(i);
        to.others.push_back({.letter = slot.letter,
                             .slot = shown(slot.letter),
                             .title = compared_title(filter, slot),
                             .none = no_filter(slot),
                             .reference = marked(slot),
                             .silent = !levels[i + 2].level_db,
                             .unavailable = unavailable(slot, filter.unsuited(slot.letter))});
    }
}
// Which instance this is, in which program.
std::string report_title(const HostReportFacts& facts) {
    const auto program = host_program_name();
    // PLUG-44: the release version; the Software line keeps the build's
    // full identity ("0.18.5+gb3b45578b60f").
    std::string version = CONVOLVER_VERSION_STRING;
    version = version.substr(0, version.find('+'));
    // DIAG-28: Apple's hosting service is left to the Software detail.
    return "Convolver " + version + ", " + facts.format +
           (program.empty() || program.starts_with("AUHostingService") ? std::string()
                                                                       : " in " + program);
}
// The reference lines that no filter changes.
void add_environment(HostReport& r, const HostReportFacts& facts) {
    // PLUG-52: what the host sends at a time; not delay Convolver adds.
    if (facts.max_frames)
        r.reference.emplace_back(
            "Host block size",
            "up to " + std::to_string(facts.max_frames) + " frames" +
                (r.sample_rate ? " (" + duration(facts.max_frames, r.sample_rate) + ")" : "") +
                "; the host's own, not delay Convolver adds");
    auto software = execution_line();
    if (software.starts_with("Session: "))
        software.erase(0, 9);
    if (!facts.file_reader.empty()) {
        // DIAG-26: the session line ends its sentence; this continues it.
        if (software.ends_with('.'))
            software.pop_back();
        software += "; sound files read with " + facts.file_reader + ".";
    }
    r.reference.emplace_back("Software", software);

    r.log_written = facts.log_written;
    r.log_path = detail::utf8_string(host_log_path());
#ifdef _WIN32
    const bool turned_off = false;
#else
    const char* chosen = std::getenv("CONVOLVER_LOG");
    const bool turned_off = chosen && !*chosen;
#endif
    if (turned_off)
        r.reference.emplace_back("Log", "turned off (CONVOLVER_LOG is set empty)");
    else if (r.log_path.empty())
        r.reference.emplace_back("Log", "none (there is no home folder in the environment)");
    else
        r.reference.emplace_back("Log",
                                 r.log_path + (facts.log_written ? "" : " (could not be written)"));
}
// EDGE-4: the report during a blind comparison. It is made of what is the same
// whichever of the two plays, and of nothing else, so that no word, tooltip or
// spoken name of a window can tell them apart. The exceptions, which a state
// saved meanwhile needs and no window shows, are filter_identity and
// filter_saved_name.
HostReport blind_report(const HostFilter& filter, const HostReportFacts& facts) {
    const auto& blind = *filter.blind();
    const auto& host = facts.host;
    HostReport r;
    r.status = host_status(filter, host, facts.log_written, facts.settings, facts.bypassed,
                           facts.chooses_files, facts.latency_frames);
    r.status_name = host_status_names.at(static_cast<std::size_t>(r.status.status));
    r.playback_status = r.status.status;
    r.title = report_title(facts);
    if (const auto trouble = blind_trouble(filter); !trouble.empty()) {
        r.problem = detail::as_sentence(trouble.problem);
        r.fix = trouble.fix;
    } else if (r.status.status == HostStatus::fault) {
        r.problem = r.status.text;
    }
    r.explanation = explanation(r);
    r.filter_name = "Blind comparison";
    r.filter_identity = filter_identity_text(filter.saved_identity());
    r.filter_saved_name = filter_file_name(filter.accepted());
    r.audio.push_back({"Host audio settings",
                       host
                           ? host_rate_text(*host) + ", " + arrow_ports(host->inputs, host->outputs)
                           : "Not sent by the host yet",
                       {},
                       false,
                       "The sample rate and channels the host runs the plug-in with."});
    r.settings = settings_words(facts.settings, HostDrySignal::present, nullptr);
    r.reported_gain_mode = facts.settings.gain_mode;
    if (facts.settings.gain_mode != GainMode::set)
        r.gain_note = "Not shown during a blind comparison";
    r.manual_gain_db = manual_takeover_db(filter, facts.settings,
                                          host ? host->inputs : filter.filter()->input_channels);
    r.reverb = reverb_notes(facts.settings, filter, host, {});
    r.sample_rate = host ? host->sample_rate : 0;
    r.latency_waits = latency_waits(facts);
    r.latency_next_start = !facts.running && !r.latency_waits;
    auto& c = r.comparison;
    c.filters = filter.filters_number();
    c.active = c.blind = true;
    c.answered = blind.answered;
    c.rounds = blind.rounds;
    for (std::size_t i = 0; i < 2; ++i) {
        c.sides[i].letter = c.sides[i].slot = i;
        c.sides[i].title = std::to_string(i + 1);
        c.sides[i].plays = filter.slot().letter == blind.letters[i];
    }
    if (host)
        for (std::size_t i = 0; i < host->outputs; ++i)
            r.outputs.push_back({"Out " + std::to_string(i + 1), {}, {}});
    r.speaker_settings = filter.outputs();
    r.step_refused = step_refusal(filter);
    for (std::uint32_t number = 0; number < max_bank_slots; ++number)
        r.slot_labels[number] = slot_label(filter, number);
    r.host_inputs = host ? host->inputs : 0;
    r.host_outputs = host ? host->outputs : 0;
    r.reference.emplace_back("Filters", "hidden during a blind comparison; click Reveal, then "
                                        "copy the diagnostics again");
    add_environment(r, facts);
    return r;
}
} // namespace

// EDGE-19: the list's entries; with none chosen, none of them plays.
namespace {
void list_rows(HostReport& r, const HostFilter& filter, bool unchosen) {
    std::vector<int> rates;
    for (const auto& e : *filter.list()) {
        const bool plays = !unchosen && filter.list_entry() == &e;
        // The one that plays as it is routed for the host (EDGE-3).
        const auto& f = plays ? *filter.filter() : *e.filter;
        if (std::ranges::find(rates, f.sample_rate) == rates.end())
            rates.push_back(f.sample_rate);
        const auto length = duration(longest_taps(f), f.sample_rate);
        r.list.push_back({e.label, std::to_string(f.sample_rate) + " Hz",
                          std::to_string(f.input_channels) + " in, " +
                              std::to_string(f.output_channels) + " out",
                          length, plays});
    }
    r.list_rates = rates.size();
}
} // namespace

std::string step_refusal(const HostFilter& filter) {
    if (filter.blind()) // EDGE-4: it would replace the one that plays, whichever that is.
        return "A blind comparison is going on. Click Reveal first, then step through the folder.";
    const auto& refusal = filter.rejection();
    if (refusal && refusal->request.step.position)
        return {}; // A step that was refused: the next goes past it.
    const auto& playing = filter.accepted();
    if (!filter.filter())
        return "Choose a filter first. These then step through the filters in its folder.";
    if (no_filter(filter.slot()))
        return "No filter plays, so there is no folder to step through.";
    if (playing.source != HostFilterSource::file || playing.path.empty())
        return "The project keeps the filter, not the folder it came from. Choose the file again "
               "to step through its folder.";
    if (playing.folder_hidden)
        return "The host does not let Convolver see the other files in this folder. Choose each "
               "with Choose Filter.";
    if (playing.is_folder)
        return "This folder plays as one filter, with a file for each sample rate.";
    return {};
}

HostReport host_report(const HostFilter& filter, const HostReportFacts& given) {
    reports_built.fetch_add(1, std::memory_order_relaxed);
    // PLUG-27: a chosen filter awaiting validation is not judged against a
    // start that may have been at a placeholder rate (HostFilter::waiting()).
    HostReportFacts facts = given;
    if (filter.waiting())
        facts.host.reset();
    if (filter.blind())
        return blind_report(filter, facts);
    HostReport r;
    r.status = host_status(filter, facts.host, facts.log_written, facts.settings, facts.bypassed,
                           facts.chooses_files, facts.latency_frames);
    r.status_name = host_status_names.at(static_cast<std::size_t>(r.status.status));
    const auto program = host_program_name();
    // Out of process (GarageBand, Logic) the program is Apple's hosting
    // service, which names no host; the Software detail still gives it.
    const bool service = program.starts_with("AUHostingService");
    r.title = report_title(facts);
    fill_message(r, filter, facts);
    r.explanation = explanation(r);

    const auto& c = filter.filter();
    const auto& accepted = filter.accepted();
    if (c)
        r.filter_name = accepted.preset.empty() && !filter.slot().name.empty()
                            ? filter.slot().name
                            : heading_name(accepted, "Saved filter (no name)"); // DIAG-28
    else
        r.filter_name = "No filter loaded";
    // EDGE-1, DIAG-54: before the host's settings are known, or while a kept
    // list has no entry that suits the host, describe all entries kept rather
    // than one entry alone.
    const bool unchosen = c && filter.list() && !facts.host;
    const bool describe_list = unchosen || (c && filter.list() && filter.kept_unsuited());
    if (describe_list) {
        std::vector<std::string> rates, layouts;
        std::size_t taps = 0, most_taps = 0; // The longest in time; the most taps.
        int taps_rate = 0;
        for (const auto& e : *filter.list()) {
            const auto& f = *e.filter;
            const auto add = [](std::vector<std::string>& to, std::string text) {
                if (std::ranges::find(to, text) == to.end())
                    to.push_back(std::move(text));
            };
            add(rates, std::to_string(f.sample_rate) + " Hz");
            add(layouts, arrow_ports(f.input_channels, f.output_channels));
            // The longest in time, at each entry's own rate.
            const auto t = longest_taps(f);
            most_taps = std::max(most_taps, t);
            if (!taps ||
                (f.sample_rate > 0 && taps_rate > 0 &&
                 static_cast<double>(t) / f.sample_rate > static_cast<double>(taps) / taps_rate)) {
                taps = t;
                taps_rate = f.sample_rate;
            }
        }
        r.filter_rate = detail::joined(rates, ", ");
        r.filter_channels = detail::joined(layouts, ", ");
        const auto length = duration(taps, taps_rate);
        r.filter_taps = "up to " + std::to_string(most_taps) + " taps";
        r.filter_length = length.empty() ? r.filter_taps : "up to " + length;
        r.filter_identity = filter_identity_text(filter.saved_identity());
        r.filter_saved_name = filter_file_name(accepted);
    } else if (c && !no_filter(filter.slot())) {
        r.filter_rate = std::to_string(c->sample_rate) + " Hz";
        r.filter_channels = arrow_ports(c->input_channels, c->output_channels);
        const auto taps = longest_taps(*c);
        const auto length = duration(taps, c->sample_rate);
        r.filter_taps = std::to_string(taps) + " taps";
        r.filter_length = length.empty() ? r.filter_taps : length;
        r.filter_identity = filter_identity_text(filter.saved_identity());
        r.filter_saved_name = filter_file_name(accepted);
        // A list on its own, so it starts with a capital: "Front left, front right".
        r.filter_speakers = speaker_names(c->channel_mask, c->output_channels);
        if (!r.filter_speakers.empty())
            r.filter_speakers[0] =
                static_cast<char>(std::toupper(static_cast<unsigned char>(r.filter_speakers[0])));
    }
    r.filter_request = accepted.number;
    if (c && accepted.source == HostFilterSource::file) {
        const auto& watched = filter.version_now();
        r.filter_watched = watched.read_as ? watched.read_as : watched.number;
        r.filter_path = accepted.path;
        r.filter_files = watched.files;
        r.filter_stamps = watched.stamps;
        r.step = accepted.step;
    }
    r.step_refused = step_refusal(filter); // EDGE-19
    if (c && filter.list())
        list_rows(r, filter, describe_list);
    // A refused request (not a failure found when the host started the
    // accepted filter, which names no new file). Named even while a kept
    // filter's wait is the failure shown, so a file refused then is not
    // only in the log (jrp, 21 November 2026, PLUG-44).
    const auto& refusal = filter.rejection();
    const bool refused_request = refusal && refusal->request.number != accepted.number;
    if (refused_request) {
        const auto& request = refusal->request;
        r.playback_status =
            detail::playback_status(filter, facts.host, facts.settings, facts.bypassed);
        const bool playing = facts.running && r.playback_status == HostStatus::active &&
                             !dry_only(filter, facts) &&
                             (filter.list_entry() || !heading_name(accepted, "").empty());
        const auto denied =
            r.fix == detail::music_folder_fix
                ? detail::hosting_service_refused_folder(detail::utf8_path(request.path))
                : std::nullopt;
        auto note = refusal_note(request, filter, playing, denied);
        r.filter_refused = std::move(note.refused);
        r.filter_playing = std::move(note.playing);
        if (refusal->kind == HostFailureKind::several_filters) { // EDGE-19
            r.several_filters = request.path;
            r.action = facts.chooses_files ? "step through" : "";
            r.filter_refused =
                "Could not load the folder “" + file_name(request.path) + "” as one filter.";
            // "FOLDER: the folder holds 3 different filters: ..."
            if (const auto at = r.problem.find("he folder holds "); at != std::string::npos)
                r.problem.replace(0, at + std::string_view("he folder").size(), "It");
            r.cause.clear();
        }
        if (playing)
            r.plays.clear(); // Now beside the refused file. The explanation retains both.
        auto remedy = first_remedy(*refusal, facts.host, r.fix);
        r.refusal_advice = std::move(remedy.fix);
        // DIAG-39: the window shows the refusal's cause beside that remedy
        // only while it still describes the host; the explanation (Failed
        // load details) keeps it whole. DIAG-41: also once the host has left
        // the settings the refusal was checked against, though they still
        // refuse the filter, and then the problem, which named them, says
        // what they were. It is the refusal's own only when the message
        // explains the refusal: a kept filter, or a failure that is this
        // refusal.
        const bool changed = facts.host && settings_changed(*refusal, *facts.host);
        if (!remedy.answers_refusal || changed)
            r.cause.clear();
        const auto& shown = filter.shown_failure();
        if (changed &&
            (filter.filter() || (shown && shown->request.number == refusal->request.number)))
            r.problem = refused_then(*refusal);
        // With both names above the box, give the two rates once. Keep the
        // detailed cause and any alternatives for lists in Failed load details.
        // In hertz, as Sample rate and the rest of the window give rates.
        if (playing && !changed && remedy.answers_refusal && facts.host &&
            refusal->kind == HostFailureKind::sample_rate && !refusal->list &&
            refusal->sample_rate > 0 && facts.host->fractional_rate == 0 &&
            facts.host->sample_rate > 0 && refusal->sample_rate != facts.host->sample_rate) {
            const auto rate = [](int hz) { return std::to_string(hz) + " Hz"; };
            const auto now = rate(facts.host->sample_rate);
            r.problem = "The new filter is for " + rate(refusal->sample_rate) + ". " +
                        (program.empty() || service ? "The host" : program) + " is running at " +
                        now + ".";
            r.cause.clear();
            r.refusal_advice = "Choose a filter made for " + now + ".";
        }
        if (denied) {
            r.problem = "macOS prevents this Audio Unit from reading " + *denied + ".";
            r.cause.clear();
            r.refusal_advice = "Copy the whole filter folder, including its audio files, to "
                               "Music/Convolver. Then choose the copy.";
        }
    }

    r.audio = audio_facts(filter, facts);
    const auto& host = facts.host;
    // Before the host starts the instance only the filter's counts are known,
    // and a failed load with no filter kept has no dry signal whatever the
    // host (jrp, 7 November 2026), as Status says.
    const auto dry = dry_signal_rule(filter, host);
    // DIAG-17: as host_status() says: a filter the plug-in could not start
    // has no processor, so nothing plays, bypassed or not.
    const auto& shown = filter.shown_failure();
    // Before the host's layout is known too: a first start that fails
    // never records it (independent review).
    r.bypass_silence = shown && shown->kind == HostFailureKind::activation
                           ? "the plug-in could not start the filter"
                           : no_dry_reason(dry);
    // EDGE-1: no gain figure before a list's entry is chosen.
    const auto* gains = filter.filter() && !unchosen ? &filter.gains() : nullptr;
    r.settings = unchosen ? settings_words(facts.settings, dry, gains)
                          : settings_words(facts.settings, filter, host);
    r.reported_gain_mode = facts.settings.gain_mode;
    // EDGE-14: No filter plays the input as it is: nothing makes it as loud.
    const bool as_it_is = filter.slot().kind == HostSlotHead::Kind::no_filter,
               manual = facts.settings.gain_mode == GainMode::set;
    r.gain_note = facts.turned_down_db && facts.settings.gain_mode == GainMode::estimate
                      ? too_loud_note(*facts.turned_down_db)
                      : gain_note(facts.settings, filter.gains(), gains && !(as_it_is && manual));
    r.gain_played = gain_played(facts.settings, filter.gains(), gains != nullptr);
    if (!r.gain_played.empty())
        r.gain_played_db = applied_gain_db(facts.settings, filter.gains());
    // EDGE-4
    fill_comparison(r.comparison, filter, facts);
    r.manual_gain_db =
        gains && filter.partner()
            ? manual_takeover_db(filter, facts.settings, host ? host->inputs : c->input_channels)
            : r.gain_played_db;
    // EDGE-14: Manual adds the match to it.
    if (r.manual_gain_db && gains && !filter.partner() && facts.settings.match_loudness)
        *r.manual_gain_db -= match_loudness_db(*gains);
    r.mix_note = c && no_filter(filter.slot()) ? no_filter_note()
                                               : mix_note(dry); // PLUG-23 (dry_signal_rule()).
    r.reverb = reverb_notes(facts.settings, filter, host,
                            heading_name(accepted, "").empty() && filter.slot().name.empty()
                                ? "This filter"
                                : r.filter_name);
    r.sample_rate = host ? host->sample_rate : 0;
    r.host_inputs = host ? host->inputs : 0;
    r.host_outputs = host ? host->outputs : 0;
    r.latency_waits = latency_waits(facts);
    r.latency_next_start = !facts.running && !r.latency_waits;

    if (c)
        r.reference.emplace_back("Filter source", no_filter(filter.slot())
                                                      ? "none: No filter plays"
                                                      : filter_reference(accepted));
    if (auto words = comparison_words(filter); !words.empty()) // EDGE-4.
        r.reference.emplace_back("Comparison", std::move(words));
    if (host && filter.partner())
        r.reference.emplace_back("Host switching", host_switching_words(filter, *host));
    for (std::uint32_t number = 0; number < max_bank_slots; ++number)
        r.slot_labels[number] = slot_label(filter, number);
    // EDGE-1: which of a list's entries this start chose, and how many the
    // list keeps, so names that repeat can be told apart.
    if (unchosen)
        r.reference.emplace_back("List entry",
                                 "none yet: chosen when the host starts the plug-in (the list "
                                 "keeps " +
                                     std::to_string(filter.list()->size()) + " entries)");
    else if (const auto* e = filter.list_entry())
        r.reference.emplace_back(
            "List entry", e->label + " (entry " + std::to_string(e->position) +
                              "; the list keeps " + std::to_string(filter.list()->size()) +
                              " entries" +
                              (filter.kept_unsuited() ? ", and none fits the host" : "") + ")");
    if (c && !unchosen) {
        // PLUG-51: as the Routing fact plays it (EDGE-3's one-channel
        // filter on each of the host's channels, unless it does not play).
        const bool idle = filter.shown_failure() && filter.shown_failure()->silent;
        const bool each = host && !idle && plays_on_each_channel(*c, *host);
        add_output_routes(r.outputs, *c, each ? host->outputs : 0, idle);
        // A host's 5.1 bus says nothing about a 2 → 6 crossover's
        // drivers. Only borrow the bus layout for equal-channel filters.
        // Explicit filter labels still take precedence for any layout.
        auto speakers = speaker_name_list(c->channel_mask, c->output_channels);
        if (speakers.size() != r.outputs.size() && host && c->input_channels == c->output_channels)
            speakers = speaker_name_list(host->output_speakers, host->outputs);
        if (speakers.size() == r.outputs.size())
            for (std::size_t i = 0; i < speakers.size(); ++i)
                r.outputs[i].speaker = speakers[i];
        for (const auto& out : r.outputs)
            r.reference.emplace_back(out.name, out.feed);
    }
    // EDGE-20: what each output does after the filter, whatever filter plays.
    const auto& own = filter.outputs();
    r.speaker_settings = own;
    r.outputs_note = filter.outputs_note();
    const auto rate = host ? host->sample_rate : 0;
    const auto count = c ? c->input_channels == 1 && c->output_channels == 1 && host
                               ? host->outputs
                               : c->output_channels
                         : max_host_outputs;
    if (auto words = detail::outputs_words(own, rate, 0, count); !words.empty())
        r.reference.emplace_back("Speaker settings", std::move(words));
    if (auto words = detail::outputs_words(own, rate, count); !words.empty())
        r.reference.emplace_back("Speaker settings not used by this filter", std::move(words));
    if (!own.soloed.empty())
        r.reference.emplace_back("Solo", detail::soloed_words(own) +
                                             "; every other output is silent, in exports too");
    if (own.never_unfiltered)
        r.reference.emplace_back("Never play unfiltered sound",
                                 *own.never_unfiltered ? "on" : "off");
    if (refused_request)
        r.reference.emplace_back(
            refusal->request.source == HostFilterSource::file ? "Refused file" : "Refused preset",
            request_reference(refusal->request));
    add_environment(r, facts);
    return r;
}
} // namespace convolver
