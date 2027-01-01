// SPDX-License-Identifier: GPL-2.0-or-later
#include "convolver/host.hpp"
#include "advice.hpp"
#include "alignment.hpp"
#include "attenuation.hpp"
#include "comparison.hpp"
#include "comparison_edit.hpp"
#include "convolver_identities.hpp"
#include "decimal_text.hpp"
#include "figure_cache.hpp"
#include "file_pair.hpp"
#include "host_common.hpp"
#include "host_log.hpp"
#include "list_selection.hpp"
#include "output_settings.hpp"
#include "true_stereo.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <vector>

namespace convolver {
using detail::clamp_gain_db;
using detail::clamp_mix;
using detail::counts;
using detail::gain_from_db;
using detail::own_dry;
namespace {
using detail::Advice;
using detail::advice_text;
struct Mismatch {
    HostFailureKind kind;
    Advice why;
};
// DIAG-2: why a filter does not suit the host, or nothing if it does, as
// problem, cause and fix (advice.hpp). `filter` names it: "the filter", or
// "the saved filter" when the host starts one that was accepted before.
std::optional<Mismatch> mismatch(const Configuration& c, const HostLayout& host,
                                 const std::string& filter = "the filter") {
    if (c.sample_rate != host.sample_rate || host.fractional_rate != 0) {
        const auto made = std::to_string(c.sample_rate) + " Hz", runs = host_rate_text(host);
        if (host.fractional_rate != 0) // VST3-9: no filter can be made for it.
            return Mismatch{HostFailureKind::sample_rate,
                            detail::fractional_rate_advice(filter, c.sample_rate, host)};
        return Mismatch{HostFailureKind::sample_rate,
                        {.problem = filter + " is for " + made + ", and the host runs at " + runs,
                         .cause = "Convolver never resamples.",
                         .fix = "Load a filter made for " + runs +
                                ", or set the host's project or audio device to " + made + ". " +
                                std::string(detail::host_playback_rate_fix)}};
    }
    // PLUG-23: more inputs than the filter's are fine (it reads the first
    // ones); fewer are not, and the outputs must match. EDGE-3: a filter with
    // one input and one output plays on each channel.
    if (!detail::channels_fit(c.input_channels, c.output_channels, host)) {
        const auto made = counts(c.input_channels, c.output_channels),
                   given = counts(host.inputs, host.outputs);
        Advice a{.problem = filter + " has " + made + ", and the host gives the plug-in " + given,
                 .cause =
                     "The track must match the filter's outputs and provide at least its inputs. "
                     "Convolver ignores extra inputs.",
                 .fix = "Give the plug-in " + made +
                        " in the host's track or routing settings, or load a filter made for " +
                        given + "."};
        // GarageBand runs effects with one channel on a mono track (jrp's
        // first GarageBand run, 25 October 2026). Only a stereo filter is
        // fixed by a stereo track. DIAG-39: that fix first, since GarageBand
        // has no routing settings to give the plug-in two channels.
        if (host.inputs == 1 && host.outputs == 1 && c.input_channels == 2 &&
            c.output_channels == 2) {
            a.fix = "Put Convolver on a stereo track, or load a filter made for " + given + ".";
            a.note = detail::mono_track_note;
        }
        // EDGE-3: a four-channel IR file is read as true stereo only for two
        // channels, so one chosen before the host gave the plug-in its
        // channels was read with four.
        if (host.inputs == 2 && host.outputs == 2 && c.input_channels == 4 &&
            c.output_channels == 4)
            a.note = "A four-channel IR file plays as true stereo when it is chosen while the "
                     "host gives the plug-in two channels: if this is one, choose it again.";
        return Mismatch{HostFailureKind::channels, std::move(a)};
    }
    return std::nullopt;
}
// EDGE-1: the entry of `list` a host start plays (detail::pick_entry(), as a
// chosen list's entry has always been chosen), and whether as true stereo;
// none at a fractional rate, which no entry can be made for.
struct ListPick {
    std::size_t entry = 0;
    bool true_stereo = false;
};
std::optional<ListPick> pick_list(const HostList& list, const HostLayout& host) {
    if (host.fractional_rate != 0)
        return std::nullopt;
    std::vector<detail::ListCandidate> entries;
    entries.reserve(list.size());
    // An entry not shaped as an IR file read as it is (refused when state is
    // decoded or loaded, ROBUST-18) is never laid out by a default routing.
    for (const auto& e : list) {
        const bool as_file = e.sound_file && detail::read_as_is(*e.filter);
        entries.push_back({e.filter->sample_rate, e.filter->input_channels,
                           e.filter->output_channels, as_file, as_file && e.ambisonic});
    }
    const auto pick = detail::pick_entry(entries, host.sample_rate, host.inputs, host.outputs);
    if (!pick)
        return std::nullopt;
    return ListPick{pick->index, pick->layout == detail::FilterLayout::true_stereo};
}
std::string entry_text(const HostListEntry& e) {
    const auto& c = *e.filter;
    return e.label + " (" + std::to_string(c.sample_rate) + " Hz, " +
           counts(c.input_channels, c.output_channels) + ")";
}
// EDGE-1: why no entry of `list` fits the host, naming the entries and one
// setting that plays one of them, and that entry (`suggested`): the first
// for the host's rate when there is one (change the channels), else the
// first whose channels fit (change the rate), else the first.
struct ListMismatch {
    Mismatch mismatch;
    std::size_t suggested = 0;
};
ListMismatch list_mismatch(const HostList& list, const HostLayout& host) {
    const auto runs = host_rate_text(host);
    const auto at_rate = std::ranges::find_if(list, [&](const HostListEntry& e) {
        return host.fractional_rate == 0 && e.filter->sample_rate == host.sample_rate;
    });
    const auto fits = std::ranges::find_if(list, [&](const HostListEntry& e) {
        return detail::channels_fit(e.filter->input_channels, e.filter->output_channels, host);
    });
    const auto suggested = at_rate != list.end() ? at_rate
                           : fits != list.end()  ? fits
                                                 : list.begin();
    const auto& c = *suggested->filter;
    std::string kept;
    constexpr std::size_t named = 8;
    for (std::size_t i = 0; i < list.size() && i < named; ++i)
        kept += (i == 0 ? "" : "; ") + entry_text(list[i]);
    if (list.size() > named)
        kept += "; and " + std::to_string(list.size() - named) + " more";
    const auto made = counts(c.input_channels, c.output_channels);
    std::string fix;
    if (at_rate != list.end())
        fix = "Give the plug-in " + made + " in the host's track or routing settings to play " +
              suggested->label + ".";
    else if (fits != list.end())
        fix = "Set the host's project or audio device to " + std::to_string(c.sample_rate) +
              " Hz to play " + suggested->label + ". " +
              std::string(detail::host_playback_rate_fix);
    else
        fix = "Set the host's project or audio device to " + std::to_string(c.sample_rate) +
              " Hz and give the plug-in " + made + " to play " + suggested->label + ". " +
              std::string(detail::host_playback_rate_fix);
    Advice why{
        .problem =
            "no entry in the list fits " + runs + " with " + counts(host.inputs, host.outputs),
        .cause =
            std::string("Convolver chooses a list's entry for the host's sample rate and channel "
                        "counts at each start, and never resamples") +
            (host.fractional_rate != 0
                 ? "; filters are made for a whole number of hertz, so none plays at the "
                   "host's rate"
                 : "") +
            ". The list keeps " + kept + ".",
        .fix = std::move(fix)};
    return {{at_rate != list.end() ? HostFailureKind::channels : HostFailureKind::sample_rate,
             std::move(why)},
            static_cast<std::size_t>(suggested - list.begin())};
}
// The one check of whether what an instance holds plays on `host`, for a
// load checked against the host and for every start: a single filter `c`,
// or a list kept whole (EDGE-1), whose entry is chosen as a start chooses
// it (`pick`). When nothing plays, `unsuited` says why, and `named` is the
// filter the advice names: `c`, or the list's entry `suggested`. `name` is
// how a single filter's advice calls it ("the filter", "the saved filter").
struct Fit {
    std::optional<ListPick> pick;
    std::optional<Mismatch> unsuited;
    bool list = false;
    std::size_t suggested = 0;
    const Configuration* named = nullptr;
};
Fit fit(const Configuration* c, const HostList* list, const HostLayout& host,
        const std::string& name) {
    Fit f;
    f.list = list != nullptr;
    if (list) {
        f.pick = pick_list(*list, host);
        if (!f.pick) {
            auto m = list_mismatch(*list, host);
            f.suggested = m.suggested;
            f.named = (*list)[m.suggested].filter.get();
            f.unsuited = std::move(m.mismatch);
        }
    } else if (c) {
        f.unsuited = mismatch(*c, host, name);
        f.named = c;
    }
    return f;
}
// A filter or list Convolver keeps although it does not suit the host:
// silence, and why it cannot play (`f.unsuited`, which must be set). The
// same record whether a load keeps it (keep_until_suited, or
// keep_unless_one_plays with nothing suiting playing: PLUG-42) or a start
// finds it (HostFilter::activation()); each caller decides what happens
// next (DIAG-13).
HostFailure unsuited_failure(Fit&& f, const HostRequest& request) {
    HostFailure r;
    r.kind = f.unsuited->kind;
    r.request = request;
    r.sample_rate = f.named->sample_rate;
    r.inputs = f.named->input_channels;
    r.outputs = f.named->output_channels;
    r.silent = true;
    r.list = f.list;
    r.message = std::move(f.unsuited->why);
    return r;
}
// WAV channel-mask bits 0 to 17, the speakers every format shares.
constexpr std::uint32_t shared_speakers = (1U << identity::speakers.size()) - 1;
static_assert(identity::speakers.size() == 18);
static_assert(identity::max_channels == host_list_channels);
// A mask names speakers when it gives one known speaker per channel. One
// channel is never compared: a mono filter suits any single speaker.
bool names_speakers(std::uint32_t mask, std::size_t channels) {
    return channels > 1 && mask && !(mask & ~shared_speakers) &&
           std::cmp_equal(std::popcount(mask), channels);
}
// What each WAV mask bit means, for explanations (abbreviations in the PLUG-4
// table: FL, FR, FC, ...).
constexpr std::array<const char*, 18> speaker_words{
    "front left",      "front right",      "front centre",      "subwoofer",
    "back left",       "back right",       "front left-centre", "front right-centre",
    "back centre",     "side left",        "side right",        "top centre",
    "top front left",  "top front centre", "top front right",   "top back left",
    "top back centre", "top back right"};
static_assert(speaker_words.size() == identity::speakers.size());
std::string speaker_name(std::size_t bit) {
    return std::string(speaker_words[bit]) + " (" + std::string(identity::speakers[bit].wav) + ")";
}
// The speaker of each channel, in bus order (bit order).
std::vector<std::size_t> speaker_bits(std::uint32_t mask) {
    std::vector<std::size_t> bits;
    for (std::size_t bit = 0; bit < identity::speakers.size(); ++bit)
        if (mask & (1U << bit))
            bits.push_back(bit);
    return bits;
}
std::string speaker_list(std::uint32_t mask) {
    std::string names;
    for (const auto bit : speaker_bits(mask)) {
        if (!names.empty())
            names += ' ';
        names += identity::speakers[bit].wav;
    }
    return names;
}
// Layouts such as 5.1 and quadraphonic are written with back (BL BR) or side
// (SL SR) speakers for the same surround pair. In a layout with side speakers
// and no back ones, SL and SR are compared as BL and BR, channel by channel, so
// bus order still counts (6.1 FL FR FC LFE BC SL SR is not FL FR FC LFE BL BR BC).
std::size_t compared_as(std::size_t bit, std::uint32_t mask) {
    constexpr std::uint32_t back = 0x30;
    if (!(mask & back) && (bit == 9 || bit == 10))
        return bit - 5;
    return bit;
}
std::string hex(std::uint32_t n) {
    std::array<char, 11> text{};
    std::snprintf(text.data(), text.size(), "0x%X", static_cast<unsigned>(n));
    return text.data();
}
} // namespace

Advice detail::fractional_rate_advice(const std::string& filter, int rate, const HostLayout& host) {
    const auto made = std::to_string(rate) + " Hz";
    return {.problem =
                filter + " is for " + made + ", and the host runs at " + host_rate_text(host),
            .cause = "Convolver never resamples, and filters are made for a whole number of hertz, "
                     "so none plays at the host's rate.",
            .fix = "Set the host's project or audio device to " + made + ". " +
                   std::string(host_playback_rate_fix)};
}

Advice preparation_message(Advice why) {
    why.problem = "the filter could not be prepared" +
                  (why.problem.empty() ? std::string() : ": " + why.problem);
    if (why.cause.empty())
        why.cause = "Memory may have run out, or the filter is too long for this computer.";
    if (why.fix.empty())
        why.fix =
            "Close other projects or programs, then load the filter again. A shorter filter needs "
            "less memory. If it keeps failing, copy the diagnostics and report it.";
    return why;
}

// Built when the library loads, not at its first use: a failure recorded
// without a message is explained when memory has run out, so a function's
// static built then fails with it. With MSVC, the next explanation then
// waited for ever, under the VST3 processor's lock, as if the static were
// still being built (VST3-20, `vst3.lifecycle` restore_short_of_memory).
const Advice unrecorded_failure{
    .problem = "the load failed, and memory ran out before Convolver could record why",
    .cause = "Memory had run out.",
    .fix = "Close other projects or programs, then load the filter again."};

const Advice& failure_message(const HostFailure& f) {
    return f.message.empty() ? unrecorded_failure : f.message;
}

Advice state_read_message(const std::exception& e) {
    auto a = detail::advice_of(e);
    a.problem = "the saved project or preset could not be read: " + a.problem;
    if (a.fix.empty()) {
        a.cause = "The project or preset is damaged, or was not saved by Convolver.";
        a.fix = "Load the filter again, then save the project.";
    }
    return a;
}

std::string speaker_names(std::uint32_t mask, std::size_t channels) {
    if (!names_speakers(mask, channels))
        return {};
    std::string names;
    for (const auto bit : speaker_bits(mask))
        names += (names.empty() ? "" : ", ") + std::string(speaker_words[bit]);
    return names;
}

std::vector<std::string> speaker_name_list(std::uint32_t mask, std::size_t channels) {
    std::vector<std::string> names;
    if (!names_speakers(mask, channels))
        return names;
    for (const auto bit : speaker_bits(mask)) {
        std::string name(speaker_words[bit]);
        name[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(name[0])));
        names.push_back(std::move(name));
    }
    return names;
}

Advice speaker_notice(const Configuration& c, const HostLayout& host) {
    const auto filter = c.channel_mask, bus = host.output_speakers;
    if (c.output_channels != host.outputs || !names_speakers(filter, c.output_channels) ||
        !names_speakers(bus, host.outputs))
        return {};
    std::string differences;
    const auto ours = speaker_bits(filter), theirs = speaker_bits(bus);
    for (std::size_t i = 0; i < ours.size(); ++i)
        if (compared_as(ours[i], filter) != compared_as(theirs[i], bus))
            differences += std::string(differences.empty() ? "" : "; ") + "output " +
                           std::to_string(i + 1) + " is filtered for the " + speaker_name(ours[i]) +
                           " speaker but plays on the " + speaker_name(theirs[i]);
    if (differences.empty())
        return {};
    return Advice{
        .problem = "the filter's speaker labels differ from the host's output bus",
        .cause = "The filter's outputs are labelled for the speakers " + speaker_list(filter) +
                 " (channel mask " + hex(filter) +
                 " in its .cfg), and the host's output bus carries " + speaker_list(bus) +
                 ". Convolver sends output channels to the bus in order, so " + differences + ".",
        .fix =
            "If the outputs feed speakers, set the host's track or bus to " + speaker_list(filter) +
            ". If they are not speakers (crossover bands, for example), set the channel mask at "
            "the end of the .cfg's first line to 0, then load the .cfg again (or make the preset "
            "again from it) and save the project.",
        .note = "The filter plays as loaded either way."};
}

Advice filter_notice(const Configuration& c, const HostLayout& host, bool plays_silence) {
    if (plays_silence)
        // DIAG-39: in a listener's words: 1.2e-38 is the smallest normal
        // float, below which processing reads a tap as zero.
        return Advice{.problem = "the filter produces no sound",
                      .cause = "Every value in its IR files is zero or too small to play.",
                      .fix = "Check the IR files and their export levels."};
    return speaker_notice(c, host);
}

void set_host_rate(HostLayout& host, double hertz) noexcept {
    constexpr double max_rate = static_cast<double>(std::numeric_limits<int>::max());
    if (!std::isfinite(hertz) || hertz <= 0 || hertz > max_rate) {
        host.sample_rate = 0;
        host.fractional_rate = 0;
        return;
    }
    const double whole = std::round(hertz);
    if (std::abs(hertz - whole) <= 1e-12 * hertz && whole <= max_rate) {
        host.sample_rate = static_cast<int>(whole);
        host.fractional_rate = 0;
    } else {
        host.sample_rate = static_cast<int>(std::floor(hertz));
        host.fractional_rate = hertz;
    }
}

std::string host_rate_text(const HostLayout& host) {
    if (host.fractional_rate == 0)
        return std::to_string(host.sample_rate) + " Hz";
    // Ten significant digits: 47952.04795 for 48000/1.001. A rate so close
    // to whole hertz that those read as whole gets every digit it needs, so
    // it never reads as the whole rate.
    std::array<char, 32> text{};
    auto* const last = text.data() + text.size();
    auto written =
        std::to_chars(text.data(), last, host.fractional_rate, std::chars_format::general, 10);
    if (written.ec == std::errc() && std::find(text.data(), written.ptr, '.') == written.ptr)
        written = std::to_chars(text.data(), last, host.fractional_rate);
    return std::string(text.data(), written.ec == std::errc() ? written.ptr : text.data()) + " Hz";
}

bool same_rate(const HostLayout& a, const HostLayout& b) noexcept {
    return a.sample_rate == b.sample_rate && a.fractional_rate == b.fractional_rate;
}

bool same_configuration(const HostLayout& a, const HostLayout& b) noexcept {
    return same_rate(a, b) && a.inputs == b.inputs && a.outputs == b.outputs;
}

namespace {
// PLUG-10: a filter's figure in decibels for a peak, as the CLI's --gain-db
// auto and no-clip choose it for float output; absent when the gain to play
// is not a finite float.
std::optional<double> playable_db(double db) {
    if (!std::isfinite(db) || !std::isfinite(static_cast<float>(std::pow(10.0, db / 20))))
        return std::nullopt;
    return db;
}
constexpr int lowest_loudness_rate = 1000;
// filter_gains() with the bound and the noise gain already found (HostFilter
// has them, so it is valid). The estimate is absent, with estimate_failed set, when the
// noise peaks beyond the largest float; FFT-5: only a filter whose bound
// does too, so it has no figure at all.
FilterGains gains_for(const Configuration& c, const detail::KernelSums& sums, double safe) {
    FilterGains g;
    g.bound_far_above_music = bound_far_above_music(sums.peak, sums.noise_gain);
    // As the CLI's no-clip refuses a bound beyond the largest float.
    g.no_clipping_db = safe <= std::numeric_limits<float>::max()
                           ? playable_db(safe > 0 ? -20 * std::log10(safe) : 0)
                           : std::nullopt;
    try {
        g.estimate_db =
            playable_db(detail::estimate_attenuation(c, sums.peak).noise_attenuation_db);
        g.estimate_failed = !g.estimate_db;
    } catch (const std::overflow_error&) {
        g.estimate_db.reset();
        g.estimate_failed = true;
    }
    // EDGE-14: against as many inputs unfiltered. Loudness has no meaning at a
    // rate whose band ends near 20 Hz.
    if (plays_a_sound_file(c) && c.sample_rate >= lowest_loudness_rate)
        if (const auto level = pink_level_db(c, true); level && std::isfinite(*level))
            g.level_db = *level - channels_level_db(c.input_channels);
    return g;
}
} // namespace

bool bound_far_above_music(double peak, double noise) noexcept {
    constexpr double far_above = 21;
    return noise > 0 && peak > 0 && 20 * std::log10(peak / noise) > far_above;
}

double match_loudness_db(const FilterGains& gains) noexcept {
    return gains.level_db ? std::min(max_match_db, -*gains.level_db) : 0;
}

bool plays_a_sound_file(const Configuration& c) noexcept {
    const auto undelayed = [&] {
        for (const auto* delays : {&c.input_delays, &c.output_delays})
            if (std::ranges::any_of(*delays, [](std::size_t d) { return d != 0; }))
                return false;
        return true;
    };
    return detail::read_as_is(c) || (true_stereo_routing(c) && undelayed());
}

FilterGains filter_gains(const Configuration& c) {
    validate_configuration(c);
    const auto sums = detail::kernel_sums(c);
    return gains_for(c, sums, detail::clip_safe_peak(c, sums.peak));
}

void HostFilter::AcceptedFilter::find_figures(std::size_t nonfinite_path) {
    // PERF-47: a filter accepted before in this process has its figures
    // already.
    if (const auto cached = detail::cached_figures({identity, keyed})) {
        peak = cached->peak;
        tail = cached->tail;
        bytes = cached->bytes;
        silent = cached->silent;
        dry = cached->dry;
        gains = cached->gains;
        file_level_db = gains.level_db;
        delay = cached->delay;
        return;
    }
    // Validate first so an invalid filter is rejected before summing kernels.
    const auto size = detail::configuration_size(*filter, nonfinite_path);
    tail = size.tail_frames;
    bytes = size.bytes;
    // PERF-27: the peak, and the noise gain for gains_for(), from one pass.
    const auto sums = detail::kernel_sums(*filter);
    peak = detail::clip_safe_peak(*filter, sums.peak);
    gains = gains_for(*filter, sums, peak);
    silent = detail::plays_silence(*filter); // PLUG-69: once per accepted filter.
    dry = own_dry(*filter, sums.own_inputs);
    file_level_db = gains.level_db;
    delay = filter_delay(*filter);
    detail::cache_figures({identity, keyed}, {peak, tail, bytes, silent, dry, gains, delay});
}

// EDGE-3: one with one input and one output plays on each of the host's
// channels, laid out only when a processor is built from it, so a filter that
// plays on with its history is never copied (PLUG-57).
HostPlayback HostFilter::AcceptedFilter::playback(const HostLayout& host) const {
    HostPlayback p{filter, dry, gains};
    if (plays_on_each_channel(*filter, host))
        p.each_channel = host.inputs;
    return p;
}

const char* gain_mode_label(GainMode mode) noexcept {
    switch (mode) {
    case GainMode::estimate:
        return "Auto (Estimated)";
    case GainMode::no_clipping:
        return "Clip-safe (Static)";
    case GainMode::set:
        break;
    }
    return "Manual";
}

const char* gain_mode_name(GainMode mode) noexcept {
    switch (mode) {
    case GainMode::estimate:
        return "Estimated";
    case GainMode::no_clipping:
        return "Clip-safe";
    case GainMode::set:
        break;
    }
    return "Manual";
}

HostPlayback filter_playback(std::shared_ptr<const Configuration> c) {
    if (!c)
        throw std::invalid_argument("no filter to play");
    const bool dry = own_dry(*c, detail::kernel_sums(*c).own_inputs);
    return {std::move(c), dry, {}};
}

HostPlayback filter_playback(Configuration c) {
    return filter_playback(std::make_shared<const Configuration>(std::move(c)));
}

HostPlayback unfiltered_playback(const HostLayout& host, bool failed, bool dry) {
    HostPlayback playback{
        std::make_shared<const Configuration>(unfiltered_configuration(host, failed)),
        dry && host.inputs == host.outputs,
        {}};
    playback.unfiltered = !failed && host.inputs == host.outputs;
    return playback;
}

bool suits_host(const Configuration& c, const HostLayout& host) noexcept {
    return c.sample_rate == host.sample_rate && host.fractional_rate == 0 &&
           detail::channels_fit(c.input_channels, c.output_channels, host);
}

bool suits_host(const HostList& list, const HostLayout& host) {
    return pick_list(list, host).has_value();
}

Configuration unfiltered_configuration(const HostLayout& host, bool failed) {
    Configuration c;
    c.sample_rate = host.sample_rate;
    c.input_channels = host.inputs;
    c.output_channels = host.outputs;
    if (failed || host.inputs != host.outputs) {
        // One all-zero response: exact silence on every output, and no tail.
        c.paths.push_back({{0.f}, {{0, 1}}, {{0, 1}}});
        return c;
    }
    for (std::size_t i = 0; i < host.inputs; ++i)
        c.paths.push_back({{1.f}, {{i, 1}}, {{i, 1}}});
    return c;
}

template <class Identity>
static std::uint64_t list_identity_with(const HostList& list, Identity identify) noexcept {
    // FNV-1a over each entry's own fields and its filter's identity.
    std::uint64_t h = 1469598103934665603ULL;
    const auto mix = [&](std::uint64_t v) {
        for (int i = 0; i < 8; ++i) {
            h ^= (v >> (8 * i)) & 0xff;
            h *= 1099511628211ULL;
        }
    };
    for (std::size_t i = 0; i < list.size(); ++i) {
        const auto& e = list[i];
        mix(e.position);
        mix((e.sound_file ? 1U : 0U) | (e.ambisonic ? 2U : 0U));
        for (const auto ch : e.label)
            mix(static_cast<unsigned char>(ch));
        mix(e.label.size());
        mix(identify(i));
    }
    return h;
}
std::uint64_t list_identity(const HostList& list) noexcept {
    return list_identity_with(list, [&](std::size_t i) {
        const auto& f = list[i].filter;
        return f ? configuration_identity(*f) : 0;
    });
}

std::uint64_t configuration_identity(const Configuration& c) noexcept {
    // FNV-1a over 32-bit words: every sample counts, at a quarter of the
    // byte-wise cost. PERF-47: computed with the figure cache's keyed hash,
    // in the same pass.
    return detail::filter_key(c).identity;
}

bool plays_on_each_channel(const Configuration& c, const HostLayout& host) noexcept {
    return detail::mono_on_each_channel(c.input_channels, c.output_channels, host);
}

bool true_stereo_routing(const Configuration& c) noexcept {
    if (c.input_channels != 2 || c.output_channels != 2 || c.paths.size() != 4)
        return false;
    for (std::size_t i = 0; i < 4; ++i) {
        const auto& p = c.paths[i];
        const auto& route = detail::true_stereo_routes[i];
        if (p.inputs.size() != 1 || p.outputs.size() != 1 || p.inputs[0].channel != route.input ||
            p.outputs[0].channel != route.output || p.inputs[0].gain != 1 || p.outputs[0].gain != 1)
            return false;
    }
    return true;
}

std::string routing_sentence(const Configuration& c, const HostLayout& host) {
    if (plays_on_each_channel(c, host))
        return "The filter has one input and one output, so it plays on each of the host's " +
               std::to_string(host.inputs) + " channels.";
    if (true_stereo_routing(c))
        return "It plays as true stereo: left to left, left to right, right to left and right "
               "to right.";
    return {};
}

std::string ignored_inputs(const Configuration& c, const HostLayout& host, const char* dash) {
    if (host.inputs <= c.input_channels || plays_on_each_channel(c, host))
        return {};
    const auto first = std::to_string(c.input_channels + 1);
    if (host.inputs == c.input_channels + 1)
        return "input " + first;
    return "inputs " + first + dash + std::to_string(host.inputs);
}

// The one that plays first, its partner, then the others.
template <class Self> auto HostFilter::all_of(Self& self) {
    std::vector<decltype(&self.held_)> all{&self.held_};
    if (self.partner_)
        all.push_back(&*self.partner_);
    for (auto& other : self.others_)
        all.push_back(&other);
    return all;
}

void HostFilter::mark_held(HostPlayback& p, std::span<const HeldFilter* const> all,
                           const HostLayout& host) const {
    std::vector<HostPlayback*> plays{&p};
    std::optional<HostPlayback> partner;
    if (p.partner)
        plays.push_back(&partner.emplace(*p.partner));
    for (auto& other : p.idle)
        plays.push_back(&other);
    const auto now = all_of(*this);
    std::vector<char> used(now.size());
    // Equal in full (figures_for() shares it), and as late as before. Its own
    // slot comes first, as a bank may hold one filter twice.
    for (const bool same_slot : {true, false})
        for (std::size_t i = 0; i < all.size(); ++i)
            for (std::size_t k = 0; k < now.size(); ++k) {
                const auto &next = *all[i], &held = *now[k];
                const bool suited = k ? held.unsuited.empty() : plays_suiting();
                if (plays[i]->held || used[k] || !suited || !next.unsuited.empty() ||
                    (same_slot && next.slot.letter != held.slot.letter) ||
                    next.chosen.filter != held.chosen.filter || next.none() != held.none() ||
                    plays[i]->delay_frames != side(held, comparison_, host, true).delay_frames)
                    continue;
                plays[i]->held = slot_number(comparison_, held.slot.letter);
                used[k] = 1;
            }
    if (partner)
        p.partner = std::make_shared<const HostPlayback>(*std::move(partner));
}

const HostSlotHead* HostFilter::slot(std::uint32_t letter) const noexcept {
    if (held_.slot.letter == letter)
        return &held_.slot;
    if (partner_ && partner_->slot.letter == letter)
        return &partner_->slot;
    const auto found =
        std::ranges::find(others_, letter, [](const HeldFilter& h) { return h.slot.letter; });
    return found == others_.end() ? nullptr : &found->slot;
}

const Advice& HostFilter::unsuited(std::uint32_t letter) const noexcept {
    for (const auto& other : others_)
        if (other.slot.letter == letter)
            return other.unsuited;
    return partner_ && partner_->slot.letter == letter ? partner_->unsuited : held_.unsuited;
}

HostSwitching HostFilter::switching(std::span<const HeldFilter* const> all, bool one_suits,
                                    const HostLayout& host) {
    HostSwitching s;
    if (all.size() < 2)
        return s;
    std::size_t longest = 0;
    for (const auto* held : all) {
        const auto& f = held->chosen;
        // One that does not suit the host is not prepared.
        if (!measurable(*held, all, one_suits) || held->none() || !f.filter)
            continue;
        const auto times = plays_on_each_channel(*f.filter, host) ? host.inputs : 1;
        s.prepared_bytes += f.bytes * times;
        longest = std::max(longest, f.tail);
    }
    if (all.size() > 2) // The input an idle one starts with.
        s.prepared_bytes += std::uint64_t(longest) * host.inputs * sizeof(float);
    const auto count = std::to_string(all.size());
    constexpr auto fix = "Compare fewer or shorter filters to switch them from the host. In "
                         "Convolver's window they can be switched all the same.";
    if (s.prepared_bytes > max_switched_bytes) {
        const auto mib = [](std::uint64_t bytes) {
            return std::to_string((bytes + (1U << 20) - 1) >> 20) + " MiB";
        };
        s.refused = {.problem = "Host switching is off: the " + count +
                                " filters prepared would need " + mib(s.prepared_bytes) +
                                ", and at most " + mib(max_switched_bytes) +
                                " is prepared for host switching",
                     .fix = fix};
    }
    s.on = s.refused.empty();
    return s;
}

std::uint32_t slot_number(const HostBankHead& head, std::uint32_t letter) noexcept {
    std::array<std::uint32_t, 2> places{letter, letter};
    if (head.blind) {
        if ((*head.blind)[0] > (*head.blind)[1])
            places = *head.blind;
    } else if (head.before && !head.before_chosen) {
        places = {*head.before, head.now};
    }
    return letter == places[0] ? places[1] : letter == places[1] ? places[0] : letter;
}
std::optional<std::uint32_t> first_free_slot(const std::vector<HostSlot>& slots) noexcept {
    for (std::uint32_t letter = 0; letter < max_bank_slots; ++letter)
        if (std::ranges::find(slots, letter, &HostSlot::letter) == slots.end())
            return letter;
    return std::nullopt;
}
bool host_may_choose(const HostBankHead& head, std::uint32_t letter) noexcept {
    return head.blind ? !head.before && std::ranges::find(*head.blind, letter) != head.blind->end()
                      : letter != head.hidden_version();
}
const HostSlotHead* HostFilter::numbered_slot(std::uint32_t number) const noexcept {
    const auto* const found = slot(slot_number(comparison_, number));
    // Two versions of a file are one slot to the host.
    return found && comparison_.is_version(found->letter) && number != *comparison_.before ? nullptr
                                                                                           : found;
}

HostSwitching HostFilter::host_switching(const HostLayout& host) const {
    const auto all = all_of(*this);
    return switching(all, plays_suiting(), host);
}

bool HostFilter::follow(const HostProcessor* processor, const std::optional<HostLayout>& host,
                        std::optional<std::uint32_t> asked,
                        std::optional<std::uint32_t> chosen) noexcept {
    asked_ = processor ? std::optional(processor->requests()) : std::nullopt;
    const auto elsewhere = [&] { return asked && held_.chosen.filter && *asked != shown_number(); };
    // Whether the host may choose the slot it asks for, as far as is known.
    const auto may_play = [&] {
        try {
            const auto* found = numbered_slot(*asked);
            return found && host_may_choose(comparison_, found->letter) && !withheld(*found) &&
                   unsuited(found->letter).empty() && (!host || host_switching(*host).on);
        } catch (...) { // Out of memory: said the next time.
            return true;
        }
    };
    bool moved = false;
    if (processor) {
        const auto now = processor->slots();
        moved = follow_slots(now.plays, now.beside, host);
    } else if (host && asked && held_.chosen.filter &&
               chosen.value_or(*asked) != playing_number() && may_play()) {
        moved = follow_slots(*asked, playing_number(), host);
    }
    const auto refused = elsewhere() && !may_play() ? asked : std::nullopt;
    if (std::exchange(refused_slot_, refused) != refused)
        touch();
    return moved;
}

// Whether the filter that plays is the second side once `now` plays beside
// `other`, where `was` played beside `beside`: a filter that stays keeps its
// side, whichever of the two it is.
bool HostFilter::second_side(std::uint32_t was, std::uint32_t beside, std::uint32_t now,
                             std::uint32_t other) const noexcept {
    if (now == was || other == beside)
        return plays_second_;
    return now == beside || other == was ? !plays_second_ : now > other;
}

// The same once a load leaves `now` beside `other`, by the letters they had: of
// two versions, the one now is second.
bool HostFilter::second_after(std::uint32_t now, std::uint32_t other, const HostBankHead& head,
                              bool goes_on) const noexcept {
    if (head.is_version(now) && head.is_version(other))
        return now == head.now;
    if (!partner_)
        return now > other;
    const auto was = held_.slot.letter, beside = partner_->slot.letter;
    return goes_on || std::minmax(was, beside) == std::minmax(now, other)
               ? second_side(was, beside, now, other)
               : now > other;
}

bool HostFilter::follow_slots(std::size_t playing, std::optional<std::size_t> compared,
                              const std::optional<HostLayout>& host) noexcept {
    if (!partner_)
        return false;
    const auto letter_of = [&](std::size_t number) { // Before anything moves.
        return slot_number(comparison_, static_cast<std::uint32_t>(number));
    };
    const auto next = letter_of(playing), second = letter_of(compared.value_or(playing));
    const auto find = [&](std::uint32_t letter) -> HeldFilter* {
        for (auto& other : others_)
            if (other.slot.letter == letter)
                return &other;
        return partner_->slot.letter == letter ? &*partner_ : nullptr;
    };
    auto* const plays = find(next);
    auto* const beside = compared ? find(second) : nullptr;
    const bool moves = plays != nullptr;
    if (!moves && (!beside || beside == &*partner_))
        return false;
    if (moves) {
        try {
            // All that may fail comes first.
            auto from = plays->from, before = accepted_;
            // The comparison's own name stays with what plays.
            from.preset = accepted_.preset;
            if (from.source == HostFilterSource::file && !from.preset.empty() && from.name.empty())
                from.name = plays->slot.source;
            auto notice =
                host ? filter_notice(*plays->chosen.filter, *host, plays->chosen.silent) : Advice{};
            held_.unsuited = start_failure_ ? start_failure_->message : Advice{};
            start_failure_.reset();
            held_.from = std::move(before);
            accepted_ = std::move(from);
            notice_ = std::move(notice);
        } catch (...) {
            return false;
        }
        plays_second_ = second_side(held_.slot.letter, partner_->slot.letter, next, second);
        std::swap(held_, *plays);
    }
    comparison_.playing = held_.slot.letter;
    // The one that played is where the new one was, perhaps not beside it.
    if (auto* const other = compared ? find(second) : nullptr; other && other != &*partner_)
        std::swap(*partner_, *other);
    comparison_.partner = partner_->slot.letter;
    try {
        std::vector<HeldFilter*> all{&held_, &*partner_};
        for (auto& other : others_)
            all.push_back(&other);
        if (host)
            measure_lags(std::span(all).first(2), all, *host,
                         moves ? held_.unsuited.empty() : plays_suiting());
    } catch (...) { // Out of memory: the window shows no lag.
    }
    std::ranges::sort(others_, {}, [](const HeldFilter& h) { return h.slot.letter; });
    touch();
    return moves;
}

std::string HostFilter::error() const {
    const auto& f = failure();
    return f ? advice_text(f->message) : std::string();
}

std::string filter_file_name(const HostRequest& r) {
    if (r.source == HostFilterSource::file && !r.path.empty())
        return r.preset.empty() ? detail::chosen_name(r.path) : r.name;
    return r.source == HostFilterSource::state ? r.name : std::string();
}

void HostFilter::offer_name(std::string name, std::uint64_t identity) {
    touch();
    OfferedName next{std::move(name), identity};
    // State of this filter is playing without a name: it takes this one.
    std::string shown;
    const bool names_playing = held_.chosen.filter && identity == saved_identity() &&
                               accepted_.source == HostFilterSource::state;
    if (names_playing)
        shown = next.name;
    offered_name_ = std::move(next);
    if (names_playing)
        accepted_.name = std::move(shown);
}

namespace {
// EDGE-4: whether a slot alone says something only a bank can hold. Not its
// file's name, which each format saves beside the state.
bool says_something(const HostSlotHead& s) noexcept {
    return s.letter != 0 || s.reference || !s.name.empty() || s.offset_db != 0 || s.delay_ms != 0;
}
bool same_list(const HostList& a, const HostList& b) noexcept {
    return std::ranges::equal(a, b, [](const HostListEntry& x, const HostListEntry& y) {
        return x.position == y.position && x.sound_file == y.sound_file &&
               x.ambisonic == y.ambisonic && x.label == y.label &&
               (x.filter == y.filter || same_configuration(*x.filter, *y.filter));
    });
}
} // namespace

namespace {
// `bank` without `gone`, one of the two versions of a file; the other takes the
// slot both stood for.
HostBank without_version(HostBank bank, std::uint32_t gone) {
    const auto kept = gone == bank.now ? *bank.before : bank.now;
    const auto marked = std::ranges::find(bank.slots, gone, &HostSlot::letter)->reference;
    std::erase_if(bank.slots, [&](const HostSlot& s) { return s.letter == gone; });
    if (bank.playing == gone)
        bank.playing = kept;
    if (bank.partner == gone && kept != bank.playing)
        bank.partner = kept;
    if (bank.partner == gone || bank.partner == bank.playing) {
        bank.partner.reset();
        for (const auto& s : bank.slots) // The uncorrected reference, or the first.
            if (s.letter != bank.playing && (!bank.partner || s.reference))
                bank.partner = s.letter;
    }
    auto& slot = *std::ranges::find(bank.slots, kept, &HostSlot::letter);
    slot.reference = slot.reference || marked;
    slot.letter = one_version(bank, kept);
    if (!bank.partner)
        bank.match_levels = bank.match_timing = false;
    bank.delays_known = false;
    for (auto& s : bank.slots) {
        s.delay_ms = 0;
        s.entry = 0;
    }
    std::ranges::sort(bank.slots, {}, &HostSlot::letter);
    return bank;
}
// Whether two banks hold the same filters under the same names, as loud as each
// other to what is heard; which of them play aside.
bool same_filters(const HostBank& a, const HostBank& b) {
    return a.match_levels == b.match_levels && a.match_timing == b.match_timing &&
           std::ranges::equal(a.slots, b.slots, [](const HostSlot& x, const HostSlot& y) {
               return x.letter == y.letter && x.kind == y.kind && x.name == y.name &&
                      x.reference == y.reference && std::abs(x.offset_db - y.offset_db) < .005 &&
                      (x.list     ? y.list && same_list(*x.list, *y.list)
                       : x.filter ? y.filter && same_configuration(*x.filter, *y.filter)
                                  : !y.filter);
           });
}
} // namespace

HostSnapshot HostFilter::snapshot(const HostSettings& now, std::size_t inputs) const {
    // Save the whole list in place of its playing entry. Only a filter
    // carries a preset name. A failed first load reopens silent.
    HostSnapshot saved;
    saved.failed = failed();
    if (held_.chosen.filter)
        saved.preset_name = accepted_.preset;
    saved.outputs = outputs_.settings;
    saved.never_unfiltered = outputs_.never_unfiltered;
    // PERF-84: what HostFilter holds was validated when it was accepted.
    if (held_.chosen.filter && comparison_.before && !others_.empty()) {
        // EDGE-4 (jrp, 26 December 2026): the version selected, among the other
        // filters: the one that plays, or did last.
        saved.validated = saved.bank = std::make_shared<HostBank>(saved_with(
            comparison_.before_chosen, now, inputs ? inputs : held_.chosen.filter->input_channels));
    } else if (held_.chosen.filter && versions()) {
        // The version that plays alone, as it is heard.
        auto alone = std::make_shared<HostBank>();
        auto both = std::make_shared<HostBank>(*bank());
        if (blind_)
            blind_->put_back(*both);
        alone->slots.push_back(
            *std::ranges::find(both->slots, held_.slot.letter, &HostSlot::letter));
        auto& slot = alone->slots.front();
        alone->playing = slot.letter = *comparison_.before;
        alone->delays_known = slot.delay_ms != 0;
        if (!alone->delays_known)
            slot.entry = 0; // Which entry of a list the delay was for.
        const auto level = levels(now, inputs ? inputs : held_.chosen.filter->input_channels,
                                  both->match_levels)[0];
        slot.offset_db = level.offset_db + level.match_db;
        if (storable_preset_name(slot.name))
            saved.preset_name = std::exchange(slot.name, {});
        slot.preset_name = false;
        if (says_something(slot))
            saved.validated = saved.bank = std::move(alone);
        else if (slot.list)
            saved.validated = saved.list = slot.list;
        else
            saved.validated = saved.configuration = slot.filter;
    } else if (in_a_bank()) {
        auto held = std::make_shared<HostBank>(*bank());
        if (blind_) // As if it had ended: a project says nothing of it.
            blind_->put_back(*held);
        saved.validated = saved.bank = std::move(held);
    } else if (held_.list)
        saved.validated = saved.list = held_.list;
    else
        saved.validated = saved.configuration = held_.chosen.filter;
    return saved;
}

bool HostFilter::in_a_bank() const noexcept {
    return held_.chosen.filter && (partner_ || says_something(held_.slot));
}

std::shared_ptr<const HostBank> HostFilter::bank() const {
    auto bank = std::make_shared<HostBank>();
    static_cast<HostBankHead&>(*bank) = comparison_;
    const auto add = [&](const HeldFilter& held, std::string source) {
        HostSlot s;
        static_cast<HostSlotHead&>(s) = held.slot;
        if (!held.none()) {
            s.kind = held.list ? HostSlotHead::Kind::list : HostSlotHead::Kind::filter;
            s.source = std::move(source);
            s.list = held.list;
            if (!held.list)
                s.filter = held.chosen.filter;
        }
        s.loudness = held.loudness;
        if (!comparison_.delays_known) // One does not suit the host: see compare().
            s.delay_ms = 0;
        bank->slots.push_back(std::move(s));
    };
    add(held_, !held_.slot.source.empty() ? held_.slot.source
                                          : slot_source_name(filter_file_name(accepted_)));
    if (partner_)
        add(*partner_, partner_->slot.source);
    for (const auto& other : others_)
        add(other, other.slot.source);
    if (!blind_) // Reveal could not be loaded: the next edit gives the letters back.
        bank->blind.reset();
    std::ranges::sort(bank->slots, {}, &HostSlot::letter);
    return bank;
}

void HostFilter::set_blind(const HostBlind& blind) noexcept {
    if (!blind_ || (blind_->answered && !blind.answered))
        ++filters_number_;
    blind_ = blind;
    revealed_.reset();
    touch();
}
void HostFilter::reveal(HostRevealed revealed) noexcept {
    ++filters_number_;
    blind_.reset();
    revealed_ = std::move(revealed);
    touch();
}

bool HostFilter::keeps_versions(const HostState& next, const HostRequest& request) const {
    // One that brings settings, or is an aligned copy, changes more than the
    // filter, and the version before would not play as it did.
    if (!request.reloaded || request.kind != HostRequestKind::chosen_file || request.beside ||
        request.aligned || !held_.chosen.filter || next.settings || next.outputs ||
        next.never_unfiltered || (next.bank && next.bank->slots.size() != 1) ||
        accepted_.source != HostFilterSource::file || version_now().path != request.path)
        return false;
    if (comparison_.is_version(held_.slot.letter))
        return true;
    // One file at a time, and only where a slot is free for it.
    if (comparison_.before || others_.size() + 2 >= max_bank_slots)
        return false;
    if (!(request.followed || accepted_.newer) || held_.none() || kept_unsuited())
        return false;
    const auto* one = next.configuration ? &*next.configuration : nullptr;
    const auto* list = next.list.get();
    if (next.bank) {
        one = next.bank->slots.front().filter.get();
        list = next.bank->slots.front().list.get();
    }
    if (list ? held_.list && same_list(*held_.list, *list)
             : !one || (!held_.list && same_configuration(*held_.chosen.filter, *one)))
        return false; // Nothing to compare: the file was only written again.
    if (partner_)     // A project holds this one with the bank, and load() checks the next.
        return true;
    // Either may be the one saved, with an offset only a bank holds. One too
    // large for that is reloaded as it always was.
    const auto fits = [&](const Configuration* c, const HostList* l) {
        HostStateView alone(l ? nullptr : c, false, false, std::nullopt, {}, l);
        alone.outputs = outputs_.settings ? &*outputs_.settings : nullptr;
        alone.never_unfiltered = outputs_.never_unfiltered;
        return largest_host_state_size(alone) <= max_host_state_bytes;
    };
    return fits(one, list) && fits(held_.chosen.filter.get(), held_.list.get());
}

std::shared_ptr<const HostBank>
HostFilter::restored_version(const HostState& state, const std::optional<HostLayout>& host) const {
    if (!comparison_.before || state.failed)
        return {};
    if (!others_.empty()) {
        // The bank as a project holds it now, with either version, whichever of
        // its filters play.
        if (!state.bank)
            return {};
        const auto inputs = host ? host->inputs : held_.chosen.filter->input_channels;
        for (const bool before : {comparison_.before_chosen, !comparison_.before_chosen}) {
            if (!same_filters(saved_with(before, state.settings.value_or(HostSettings{}), inputs),
                              *state.bank))
                continue;
            auto next = std::make_shared<HostBank>(*bank());
            if (blind_)
                blind_->put_back(*next);
            const auto slot = *comparison_.before, kept = before ? slot : comparison_.now;
            const auto held = [&](std::uint32_t letter) { return letter == slot ? kept : letter; };
            next->before_chosen = before;
            next->playing = held(state.bank->playing);
            next->partner = held(*state.bank->partner);
            // Either of the two may be beside another that plays, and stays.
            if (next->partner == kept && before == comparison_.before_chosen &&
                !comparison_.is_version(held_.slot.letter) &&
                comparison_.is_version(*comparison_.partner))
                next->partner = comparison_.partner;
            if (versions() && next->playing == kept) // Which are still compared.
                next->partner = before ? comparison_.now : slot;
            return next;
        }
        return {};
    }
    if (!versions() || (state.bank && state.bank->slots.size() != 1))
        return {};
    const auto* slot = state.bank ? &state.bank->slots.front() : nullptr;
    const auto* one = slot                  ? slot->filter.get()
                      : state.configuration ? &*state.configuration
                                            : nullptr;
    const auto* list = slot ? slot->list.get() : state.list.get();
    const auto holds = [&](const HeldFilter& held) {
        return list ? held.list && same_list(*held.list, *list)
                    : one && !held.list && same_configuration(*held.chosen.filter, *one);
    };
    const bool playing = holds(held_);
    if (!playing && !holds(*partner_))
        return {};
    const auto& held = playing ? held_ : *partner_;
    const double offset = slot ? slot->offset_db : 0, delay = slot ? slot->delay_ms : 0;
    auto next = std::make_shared<HostBank>(*bank());
    if (blind_)
        blind_->put_back(*next);
    // As loud and as late as it was saved, or it is no longer this comparison.
    const auto as_loud = [&](bool matched) {
        const auto level = levels(state.settings.value_or(HostSettings{}),
                                  host ? host->inputs : held.chosen.filter->input_channels,
                                  matched)[playing ? 0 : 1];
        return std::abs(level.offset_db + level.match_db - offset) < .005;
    };
    if (!as_loud(next->match_levels)) {
        // Matched ever since they were compared: this state is older than that,
        // and is played alone rather than Match levels turned off.
        if (next->match_levels && !unmatched_)
            return {};
        next->match_levels = !next->match_levels;
        if (!as_loud(next->match_levels))
            return {};
    }
    if (std::abs(delay - held.slot.delay_ms) > 1e-6) {
        if (delay != 0)
            return {};
        next->match_timing = next->delays_known = false;
        for (auto& s : next->slots) {
            s.delay_ms = 0;
            s.entry = 0;
        }
    }
    next->playing = held.slot.letter;
    next->partner = (playing ? *partner_ : held_).slot.letter;
    return next;
}

Advice HostFilter::size_error(const HostState& state) {
    if (!state.bank || !state.bank->before)
        return host_state_size_error(state);
    for (const auto letter : {*state.bank->before, state.bank->now}) {
        HostState saved;
        saved.outputs = state.outputs;
        saved.never_unfiltered = state.never_unfiltered;
        saved.bank = std::make_shared<HostBank>(without_version(*state.bank, letter));
        if (auto why = host_state_size_error(saved); !why.empty())
            return why;
    }
    return {};
}

HostBank HostFilter::saved_with(bool before, const HostSettings& now, std::size_t inputs) const {
    auto held = *bank();
    if (blind_) // As if it had ended: a project says nothing of it.
        blind_->put_back(held);
    const auto gone = before ? comparison_.now : *comparison_.before;
    if (held.match_levels) {
        // Each as loud as it is beside the version that is not saved.
        auto rest = held;
        std::erase_if(rest.slots, [&](const HostSlot& s) { return s.letter == gone; });
        keep_levels(*this, rest, gone, levels(now, inputs, true));
        for (auto& slot : held.slots)
            for (const auto& other : rest.slots)
                if (slot.letter == other.letter)
                    slot.offset_db = other.offset_db;
    }
    return without_version(std::move(held), gone);
}

const HostRequest& HostFilter::source_of(std::uint32_t letter) const noexcept {
    for (const auto& other : others_)
        if (other.slot.letter == letter)
            return other.from;
    return partner_ && partner_->slot.letter == letter ? partner_->from : accepted_;
}

std::shared_ptr<const HostBank> HostFilter::in_its_slot(HostState& state,
                                                        HostRequest& request) const {
    const bool version = comparison_.is_version(held_.slot.letter);
    const bool keeps = keeps_versions(state, request), begins = keeps && !version;
    // Another file, or one that changes more than the filter, ends a
    // comparison of versions, and takes the slot both stood for.
    const bool ends = version && !keeps && !request.beside;
    if (keeps && !begins && held_.slot.letter == *comparison_.before)
        request.beside = true;                    // The version before plays on.
    const auto now = [&]() -> const HeldFilter& { // Whose place this file takes.
        for (const auto& other : others_)
            if (keeps && request.beside && other.slot.letter == comparison_.now)
                return other;
        return request.beside && partner_ ? *partner_ : held_;
    };
    // A preset saved from what a comparison left holds a bank of one, which
    // comes into a pair, or again into its slot, as its filter.
    const bool chosen = request.kind == HostRequestKind::chosen_file;
    const bool pair = (partner_ && !(ends && others_.empty())) || request.beside || begins;
    const bool joins = pair || (request.reloaded && in_a_bank());
    // `state` holds it until its slot is in the bank this returns.
    const auto left =
        chosen && joins && state.bank && state.bank->slots.size() == 1 ? state.bank : nullptr;
    const auto* alone = left ? &left->slots.front() : nullptr;
    if (!chosen || (state.bank && !left) || !(alone || state.configuration || state.list) ||
        !(in_a_bank() || request.beside || begins))
        return {};
    // A file loaded again is the same filter, corrected: it keeps what the
    // user or a comparison said of it. Another takes only the slot.
    HostSlot s;
    if (request.reloaded)
        static_cast<HostSlotHead&>(s) = now().slot;
    // But a file that brings a Gain, or an aligned copy given one, is as loud
    // and as late as when it is chosen.
    const bool brings = state.settings && !request.beside;
    if (brings) {
        s.offset_db = alone ? alone->offset_db : 0;
        s.delay_ms = alone ? alone->delay_ms : 0;
    }
    s.letter = ends ? *comparison_.before
               : begins || (request.beside && !keeps)
                   ? *first_free_slot(this->bank()->slots) // load() refuses a ninth.
                   : now().slot.letter;
    auto file = request;
    file.preset = storable_preset_name(state.preset_name) ? state.preset_name : std::string();
    s.source = slot_source_name(filter_file_name(file));
    auto head = comparison_;
    if (blind_) // Which ends here.
        blind_->put_back(head);
    head.blind.reset(); // As in bank().
    if (ends) {
        head.before.reset();
        head.before_chosen = false;
        head.playing = s.letter;
        if (others_.empty()) {
            head = {};
            head.playing = s.letter;
        }
        if (!brings)
            s.delay_ms = 0;
        // What the version before was called, which only a comparison marks
        // so: this file brings its own.
        if (std::exchange(s.preset_name, false))
            s.name.clear();
        if (request.reloaded) // The mark of either version is both's.
            s.reference = slot(*comparison_.before)->reference || slot(comparison_.now)->reference;
        if (alone) {
            if (s.name.empty())
                s.name = alone->name;
            s.reference = s.reference || alone->reference;
        }
    }
    if (pair) {
        // Worked out again for the new filter.
        head.delays_known = false;
        s.delay_ms = 0;
        // A name the user gave the slot outlasts the file read again.
        const bool named = request.reloaded && !s.name.empty() && !s.preset_name;
        if (!named && storable_preset_name(state.preset_name)) {
            s.name = std::move(state.preset_name);
            s.preset_name = true;
        }
        state.preset_name = partner_ ? accepted_.preset : std::string(); // The comparison's own.
        if (alone && !request.reloaded) {
            if (s.name.empty())
                s.name = alone->name;
            s.reference = alone->reference;
            // It goes with the preset's Gain, which one to compare does not bring.
            if (!request.beside)
                s.offset_db = alone->offset_db;
        }
    } else if (!alone && !says_something(s)) {
        return {}; // The filter needs no slot. One that came in one keeps it.
    }
    s.entry = 0;
    if (brings && !pair) {
        head.delays_known = alone && left->delays_known;
        s.entry = alone ? alone->entry : 0;
    }
    s.kind = state.list ? HostSlotHead::Kind::list : HostSlotHead::Kind::filter;
    s.list = std::move(state.list);
    if (state.configuration)
        s.filter = std::make_shared<const Configuration>(std::move(*state.configuration));
    state.configuration.reset();
    if (alone) {
        s.kind = alone->kind;
        s.filter = alone->filter;
        s.list = alone->list;
        // Beside others it is measured with theirs (compare()).
        if (!pair)
            s.loudness = alone->loudness;
        if (!alone->source.empty())
            s.source = alone->source;
    }
    auto bank = std::make_shared<HostBank>();
    if (pair)
        bank->slots = this->bank()->slots;
    if (ends)
        std::erase_if(bank->slots,
                      [&](const HostSlot& held) { return comparison_.is_version(held.letter); });
    if (request.beside)
        head.partner = s.letter;
    else if (keeps) { // The two are compared, whatever was.
        if (begins) {
            head.before = held_.slot.letter;
            head.now = head.playing = s.letter;
        }
        head.partner = head.before;
    } else if (ends && pair && comparison_.is_version(*head.partner)) {
        head.partner.reset();
        for (const auto& held : bank->slots) // The uncorrected reference, or the first.
            if (!head.partner || held.reference)
                head.partner = held.letter;
    }
    if (!partner_ && pair) {
        // Neither should win for being louder (jrp, 26 December 2026).
        head.match_levels = true;
        // What was the instance's name is now that filter's.
        if (auto& first = bank->slots.front(); first.name.empty() && !accepted_.preset.empty()) {
            first.name = accepted_.preset;
            first.preset_name = true;
        }
    }
    std::erase_if(bank->slots, [&](const HostSlot& held) { return held.letter == s.letter; });
    for (auto& held : bank->slots) {
        held.delay_ms = 0;
        held.entry = 0;
    }
    // The mark of one held stays where it is.
    s.reference = s.reference && std::ranges::none_of(bank->slots, &HostSlot::reference);
    bank->slots.push_back(std::move(s));
    std::ranges::sort(bank->slots, {}, &HostSlot::letter);
    static_cast<HostBankHead&>(*bank) = head;
    return bank;
}

HostFilter::AcceptedFilter
HostFilter::figures_for(std::shared_ptr<const Configuration> filter) const {
    std::size_t nonfinite_path = 0;
    const auto key = detail::filter_key(*filter, &nonfinite_path);
    const auto same = [&](const AcceptedFilter& held) {
        return held.filter && held.identity == key.identity &&
               (held.filter == filter || same_configuration(*held.filter, *filter));
    };
    const AcceptedFilter* found = nullptr;
    for (const auto* held : all_of(*this)) {
        if (!found && same(held->chosen))
            found = &held->chosen;
        for (const auto& e : held->entries)
            for (const auto* f : {&e.as_read, &e.true_stereo})
                if (!found && same(*f))
                    found = f;
    }
    if (found) {
        // EDGE-14: as a filter of its own, whatever it is in a list.
        auto again = *found;
        again.gains.level_db = again.file_level_db;
        return again;
    }
    AcceptedFilter accepted;
    accepted.filter = std::move(filter);
    accepted.identity = key.identity;
    accepted.keyed = key.keyed;
    accepted.find_figures(nonfinite_path);
    return accepted;
}

HostFilter::HeldFilter HostFilter::hold(std::shared_ptr<const Configuration> filter,
                                        std::shared_ptr<const HostList> list, std::size_t entry,
                                        bool true_stereo) const {
    HeldFilter held;
    if (list) {
        held.entries.reserve(list->size());
        for (const auto& e : *list) {
            ListFilters f;
            f.as_read = figures_for(e.filter);
            const auto& c = *e.filter;
            if (e.sound_file && !e.ambisonic && c.input_channels == 4 && detail::read_as_is(c))
                f.true_stereo =
                    figures_for(std::make_shared<const Configuration>(detail::as_true_stereo(c)));
            // EDGE-14: the list says which entries are .cfg files.
            if (!e.sound_file)
                f.as_read.gains.level_db.reset();
            held.entries.push_back(std::move(f));
        }
        // figures_for already hashed every tap. The list names the
        // original filter even when a track plays its true-stereo form.
        held.list_identity = list_identity_with(
            *list, [&](std::size_t i) { return held.entries[i].as_read.identity; });
        held.loudness.resize(list->size());
        held.list = std::move(list);
        held.take(entry, true_stereo);
    } else if (filter) {
        held.chosen = figures_for(std::move(filter));
        held.loudness.resize(1);
    }
    return held;
}

namespace {
// EDGE-4: No filter beside filters that all have, or not, a dry signal
// (AcceptedFilter::dry).
std::optional<Mismatch> no_filter_mismatch(bool dry, const HostLayout* host) {
    if (dry && (!host || host->inputs == host->outputs))
        return std::nullopt;
    return Mismatch{
        HostFailureKind::channels,
        {.problem = "No filter cannot play beside this filter",
         .cause = "The filter's outputs are not each fed by their own input, as in a crossover, "
                  "so unfiltered sound could reach a tweeter or another speaker it does not "
                  "suit.",
         .fix = "Compare the filter with another filter instead."}};
}
// What No filter is held as, for `host` or beside `other`.
std::shared_ptr<const Configuration> no_filter(const std::optional<HostLayout>& host,
                                               const Configuration* other) {
    HostLayout as{host    ? host->sample_rate
                  : other ? other->sample_rate
                          : 48000,
                  host    ? host->inputs
                  : other ? other->output_channels
                          : 2,
                  0};
    as.outputs = as.inputs;
    return std::make_shared<const Configuration>(unfiltered_configuration(as, false));
}
// fit(), for No filter as the one that plays: `filter`, what it is held as,
// beside one with, or without, a dry signal.
Fit fit_none(const Configuration* filter, bool dry, const HostLayout& host) {
    Fit f;
    f.unsuited = no_filter_mismatch(dry, &host);
    f.named = filter;
    return f;
}
// Whether every filter of a bank has a dry signal, so that No filter may be
// heard among them.
template <class Held> bool all_dry(const std::vector<Held*>& all) {
    return std::ranges::all_of(all, [](const auto* h) { return h->none() || h->chosen.dry; });
}
} // namespace

HostFailureKind HostFilter::fit_other(HeldFilter& other, bool beside_dry, const HostLayout& host,
                                      const char* name) {
    if (other.none()) {
        const auto refused = no_filter_mismatch(beside_dry, &host);
        other.unsuited = refused ? refused->why : Advice{};
        return HostFailureKind::channels;
    }
    auto found = fit(other.chosen.filter.get(), other.list.get(), host, name);
    if (other.list)
        other.take(found.pick ? found.pick->entry : found.suggested,
                   found.pick && found.pick->true_stereo);
    other.unsuited = found.unsuited ? found.unsuited->why : Advice{};
    return found.unsuited ? found.unsuited->kind : HostFailureKind::channels;
}

bool HostFilter::withheld(const HostSlotHead& slot) const noexcept {
    return slot.kind == HostSlotHead::Kind::no_filter && !blind_ &&
           outputs_.never_unfiltered.value_or(false);
}

Advice HostFilter::no_filter_refusal() const {
    if (outputs_.never_unfiltered.value_or(false))
        return {.problem = "No filter would play unfiltered sound",
                .cause = "Never play unfiltered sound is on.",
                .fix = "Turn it off in Speakers to compare with No Filter."};
    const auto refused = no_filter_mismatch(all_dry(all_of(*this)), nullptr);
    return refused ? refused->why : Advice{};
}

bool HostFilter::measurable(const HeldFilter& held, std::span<const HeldFilter* const> all,
                            bool one_suits) noexcept {
    return &held == all[0] ? one_suits : held.unsuited.empty();
}

void HostFilter::measure_lags(std::span<HeldFilter* const> which, std::span<HeldFilter* const> all,
                              const HostLayout& host, bool one_suits) {
    // The filters as they are laid out for the host decide the lags, each
    // against the first of the bank that suits it, so that what plays changes
    // none of them.
    const HeldFilter* found_first = nullptr;
    for (const auto* held : all)
        if (measurable(*held, all, one_suits) &&
            (!found_first || held->slot.letter < found_first->slot.letter))
            found_first = held;
    if (!found_first) {
        for (auto* held : which)
            held->lag = {};
        return;
    }
    const auto& first = *found_first;
    std::optional<Configuration> from;
    const auto laid_out = [&](const HeldFilter& held) {
        if (held.none())
            return unfiltered_configuration(host, false);
        const auto& c = *held.chosen.filter;
        return plays_on_each_channel(c, host) ? on_each_channel(c, host.inputs) : c;
    };
    for (auto* held : which) {
        auto& lag = held->lag;
        if (!measurable(*held, all, one_suits)) {
            lag = {};
            continue;
        }
        if (lag.first == first.chosen.filter && lag.other == held->chosen.filter &&
            lag.host == host)
            continue;
        HostLag found{first.chosen.filter, held->chosen.filter, host, std::nullopt};
        if (held == &first) {
            found.ms = 0;
        } else {
            if (!from)
                from = laid_out(first);
            const auto other = laid_out(*held);
            // One may read fewer inputs than the host has, and the other all.
            if (from->input_channels == other.input_channels)
                if (const auto frames = lag_frames(*from, other))
                    found.ms = static_cast<double>(*frames) * 1000 / host.sample_rate;
        }
        lag = std::move(found);
    }
}

void HostFilter::compare(std::span<HeldFilter* const> all, HostBankHead& head,
                         const HostLayout& host, bool one_suits) {
    // Figures a state gave serve among themselves, so that a project sounds as
    // it was saved. Beside a filter measured now, each is measured again:
    // Convolver up to 1.6 summed another way, which differs by decibels for a
    // filter that is mostly a tone at the edge of the band. So are a list's
    // other entries, once they play.
    const auto known = [](const HeldFilter& held) -> const HostLoudness& {
        return held.loudness[held.entry];
    };
    const bool as_saved = std::ranges::all_of(all, [&](const HeldFilter* held) {
        return held->none() ||
               (known(*held).saved && known(*held).state != HostLoudness::State::not_measured);
    });
    for (auto* held : all) {
        if (held->none())
            continue;
        auto& loudness = held->loudness[held->entry];
        if (as_saved || (!loudness.saved && loudness.state != HostLoudness::State::not_measured))
            continue;
        // A filter as true stereo is as loud as it is as read.
        const auto& c = *held->chosen.filter;
        const auto db =
            held->chosen.file_level_db
                ? std::optional(*held->chosen.file_level_db + channels_level_db(c.input_channels))
                : pink_level_db(c, true);
        loudness = {db ? HostLoudness::State::measured : HostLoudness::State::silent,
                    db.value_or(0)};
        held->forget_saved_loudness();
    }
    // The window shows the lag of the two compared; Match timing needs them all.
    // It takes most of the time a bank does, so the others wait
    // (follow_slots(), widest_lag_ms()).
    measure_lags(head.match_timing ? all : all.first(2), all, host, one_suits);
    const auto entry = [](const HeldFilter& held) {
        return held.list ? static_cast<std::uint32_t>(held.entry) : 0U;
    };
    if (head.delays_known && std::ranges::all_of(all, [&](const HeldFilter* held) {
            return held->slot.entry == entry(*held);
        }))
        return;
    // Worked out for other entries of a list, or not at all: each earlier one is
    // delayed to meet the latest. One that shares no route is left alone, and
    // so is one that does not suit the host: where it does, all are worked out
    // again.
    head.delays_known = head.match_timing && std::ranges::all_of(all, [&](const HeldFilter* held) {
                            return measurable(*held, all, one_suits);
                        });
    double latest = 0, earliest = 0;
    for (const auto* held : all) {
        latest = std::max(latest, held->lag.ms.value_or(0));
        earliest = std::min(earliest, held->lag.ms.value_or(0));
    }
    const bool near = head.match_timing && latest - earliest <= max_slot_delay_ms;
    for (auto* held : all) {
        held->slot.delay_ms = near && held->lag.ms ? latest - *held->lag.ms : 0;
        held->slot.entry = head.delays_known ? entry(*held) : 0;
    }
}

namespace {
// EDGE-4: what Match timing's `ms` is in whole samples.
std::size_t matched_frames(double ms, int rate) noexcept {
    return static_cast<std::size_t>(std::llround(ms * rate / 1000));
}
} // namespace

std::optional<double> HostFilter::partner_lag_ms() const noexcept {
    return partner_ && partner_->lag.ms && held_.lag.ms
               ? std::optional(*partner_->lag.ms - *held_.lag.ms)
               : std::nullopt;
}

double HostFilter::widest_lag_ms() const {
    if (!partner_)
        return 0;
    // Of the two compared, one was measured if either suits the host.
    const auto& known = held_.lag.first ? held_.lag : partner_->lag;
    if (!known.first)
        return 0;
    std::vector<HeldFilter> measured;
    std::vector<HeldFilter*> all;
    for (const auto* held : all_of(*this))
        measured.push_back(*held);
    for (auto& held : measured)
        all.push_back(&held);
    measure_lags(all, all, known.host, plays_suiting());
    const auto [earliest, latest] = std::ranges::minmax(
        measured, {}, [](const HeldFilter& held) { return held.lag.ms.value_or(0); });
    return latest.lag.ms.value_or(0) - earliest.lag.ms.value_or(0);
}

HostLevels HostFilter::levels(const HostSettings& settings, std::size_t inputs,
                              bool matched) const noexcept {
    HostLevels levels;
    for (std::size_t i = 0; i < others_.size() + 2; ++i) {
        const auto* held = i > 1 ? &others_[i - 2] : i ? (partner_ ? &*partner_ : nullptr) : &held_;
        if (!held || !held->chosen.filter)
            continue;
        auto& l = levels[i];
        l.gain_db =
            held->none() ? std::optional(0.) : applied_gain_db(settings, held->chosen.gains);
        if (settings.match_loudness && !held->none())
            l.loudness_match_db = match_loudness_db(held->chosen.gains);
        l.offset_db = held->slot.offset_db;
        l.level_db = level_db(*held, inputs);
    }
    if (matched)
        match_sides(levels);
    return levels;
}

std::optional<double> HostFilter::level_db(const HeldFilter& held, std::size_t inputs) noexcept {
    if (!inputs)
        return std::nullopt;
    if (held.none())
        return channels_level_db(inputs);
    if (held.entry >= held.loudness.size() ||
        held.loudness[held.entry].state != HostLoudness::State::measured)
        return std::nullopt;
    const auto& c = *held.chosen.filter;
    const bool each = c.input_channels == 1 && c.output_channels == 1;
    return held.loudness[held.entry].db + (each ? channels_level_db(inputs) : 0);
}

HostPlayback HostFilter::side(const HeldFilter& held, const HostBankHead& head,
                              const HostLayout& host, bool suits) {
    // One that does not suit the host is silence at its own gain, so that the
    // other stays matched to it.
    auto p = suits && !held.none() ? held.chosen.playback(host)
                                   : unfiltered_playback(host, !suits, suits);
    p.plain = held.none();
    p.gains = held.chosen.gains;
    p.offset_db = held.slot.offset_db;
    p.level_db = level_db(held, host.inputs);
    // Alone, a filter keeps the delay it was compared with.
    if (suits && (head.match_timing || !head.partner))
        p.delay_frames = matched_frames(held.slot.delay_ms, host.sample_rate);
    return p;
}

FilterDelay HostFilter::delay_of(std::span<const HeldFilter* const> all, const HostBankHead& head,
                                 bool one_suits) noexcept {
    // No filter, as a side, is as early as its input.
    const auto side_delay = [&](const HeldFilter& held) {
        auto d = held.none() ? FilterDelay{FilterDelay::Kind::shared, 0, 0} : held.chosen.delay;
        // As side() delays it.
        if (held.chosen.filter && (head.match_timing || !head.partner)) {
            const auto late = matched_frames(held.slot.delay_ms, held.chosen.filter->sample_rate);
            d.frames += d.kind == FilterDelay::Kind::shared ? late : 0;
            d.loudest += late;
        }
        return d;
    };
    // Switching among them changes no latency, so they must agree; whichever
    // has none says why. One that does not suit the host, and a silent one,
    // play nothing.
    FilterDelay d;
    int rate = 0;
    for (const auto* held : all) {
        if (held == all.front() ? !one_suits : !held->unsuited.empty())
            continue;
        if (held->chosen.filter)
            rate = held->chosen.filter->sample_rate;
        const auto beside = side_delay(*held);
        if (d.kind == FilterDelay::Kind::no_filter || d.kind == FilterDelay::Kind::silent)
            d = beside;
        else if (beside.kind == FilterDelay::Kind::silent)
            continue;
        else if (d.kind != FilterDelay::Kind::shared)
            break;
        else if (beside.kind != d.kind)
            d.kind = beside.kind;
        else if (beside.frames != d.frames)
            d.kind = FilterDelay::Kind::filters_differ;
    }
    if (d.kind == FilterDelay::Kind::shared && rate &&
        d.frames > matched_frames(max_slot_delay_ms, rate))
        d.kind = FilterDelay::Kind::too_long;
    if (d.kind != FilterDelay::Kind::shared)
        d.frames = 0;
    return d;
}

FilterDelay HostFilter::delay() const {
    return delay_of(all_of(*this), comparison_, !kept_unsuited());
}

HostPlayback HostFilter::playback(std::span<const HeldFilter* const> all, bool one_suits,
                                  const HostBankHead& head, const HostLayout& host) {
    if (all.size() == 1 && !one_suits) {
        auto silence = unfiltered_playback(host, true, false);
        silence.slot = all[0]->slot.letter;
        return silence;
    }
    const bool on = all.size() > 1 && switching(all, one_suits, host).on;
    const auto of = [&](std::size_t i) {
        const bool suits = i ? all[i]->unsuited.empty() : one_suits;
        auto p = side(*all[i], head, host, suits);
        p.slot = slot_number(head, all[i]->slot.letter);
        p.offered = on && suits && host_may_choose(head, all[i]->slot.letter);
        p.guarded = all[i]->none() && !head.blind;
        // What the host may not choose is prepared when the window does.
        p.unprepared = i > 1 && !p.offered;
        return p;
    };
    auto p = of(0);
    if (all.size() > 1) {
        p.partner = std::make_shared<const HostPlayback>(of(1));
        for (std::size_t i = 2; i < all.size(); ++i)
            p.idle.push_back(of(i));
        p.match_levels = head.match_levels;
    }
    p.own_delay_frames = delay_of(all, head, one_suits).reported();
    return p;
}

HostRequest HostFilter::numbered(HostRequest request) {
    request.number = request.number ? request.number : requests_ + 1;
    requests_ = std::max(requests_, request.number);
    return request;
}

void HostFilter::fail_request(HostProcessor* playing) noexcept {
    touch();
    if (!held_.chosen.filter) {
        failed_load_ = true;
        // Silencing again, after an earlier failed request, changes nothing.
        if (playing)
            playing->silence();
    }
    if (playing) // PLUG-86: the refusal now shown comes before Audio fault.
        playing->hold_fault_signal(failure_shown());
}

void HostFilter::confirm(HostProcessor* playing) noexcept {
    // PERF-64: an open window confirms at every read; only a change raises
    // revision().
    if (!awaiting_)
        return;
    touch();
    awaiting_ = false;
    if (playing)
        playing->hold_fault_signal(failure_shown());
}

namespace {
// PLUG-86: the statuses that come before Audio fault.
bool shows_failure(HostStatus s) noexcept {
    return s == HostStatus::load_failed || s == HostStatus::mismatch;
}
} // namespace

bool HostFilter::failure_shown() const noexcept {
    return shows_failure(host_status_value(*this, true));
}

HostFailure& HostFilter::record_unexplained(HostFailureKind kind, const HostRequest& request,
                                            const Configuration* carried,
                                            const std::optional<HostLayout>& host) noexcept {
    // ROBUST-7: what needs no memory, so that running out afterwards still
    // leaves the request failed: an instance with no filter fails (plays
    // silence, saves the failure), and the record names the request and the
    // kind of failure, without the message or the file's path.
    fail_request();
    HostFailure& f = load_failure_.emplace(); // Empty strings: nothing allocated.
    f.kind = kind;
    f.request.source = request.source;
    f.request.number = request.number;
    if (carried) {
        f.sample_rate = carried->sample_rate;
        f.inputs = carried->input_channels;
        f.outputs = carried->output_channels;
    }
    f.silent = !held_.chosen.filter;
    f.host = host;
    return f;
}

void HostFilter::record(HostFailureKind kind, Advice why, const HostRequest& request,
                        const Configuration* carried, const std::optional<HostLayout>& host) {
    auto& f = record_unexplained(kind, request, carried, host);
    // DIAG-2: what failed, why and what to do; what plays instead follows
    // from `silent` (failure_consequence() in host_log.hpp).
    f.message = std::move(why);
    f.request = request; // May run out of memory; the record above stands.
}

namespace {
// Counts only increase, except that a new processor starts again from 0.
std::uint64_t since(std::uint64_t now, std::uint64_t before) noexcept {
    return now >= before ? now - before : now;
}
HostFaults since(const HostFaults& now, const HostFaults& before) noexcept {
    HostFaults fresh;
    fresh.rejected_input = since(now.rejected_input, before.rejected_input);
    fresh.output_overflow = since(now.output_overflow, before.output_overflow);
    fresh.invalid_call = since(now.invalid_call, before.invalid_call);
    return fresh;
}
// A rejection load() has already recorded, told apart from any other
// std::invalid_argument thrown while checking.
class Refused : public std::invalid_argument {
  public:
    using std::invalid_argument::invalid_argument;
};
} // namespace

void HostFilter::refuse(HostFailureKind kind, Advice why, const HostRequest& request,
                        const Configuration* carried, const std::optional<HostLayout>& host,
                        bool list) {
    record(kind, std::move(why), request, carried, host);
    load_failure_->list = list;
    throw detail::AdvisedError<Refused>(load_failure_->message);
}

HostChange HostFilter::load(HostState state, const std::optional<HostLayout>& host,
                            const std::function<void(const HostPlayback&)>& install,
                            HostRequest request, HostProcessor* counting, HostLoadCheck check) {
    touch();
    // PERF-16: each stage's time, kept only when the load is accepted.
    using Clock = std::chrono::steady_clock;
    const auto begun = Clock::now();
    HostLoadTimes times;
    const auto seconds_since = [](Clock::time_point t) {
        return std::chrono::duration<double>(Clock::now() - t).count();
    };
    // PLUG-42: a filter that does not suit a host that may start the plug-in
    // with another configuration later is refused only where that keeps
    // something playing: an accepted filter that suits the host (no failure
    // found at activation). refuse_mismatch (LV2, whose layout never
    // changes) refuses always.
    const bool keep_mismatch = check == HostLoadCheck::keep_until_suited ||
                               (check == HostLoadCheck::keep_unless_one_plays && !plays_suiting());
    request = numbered(std::move(request));
    // EDGE-4: a file to compare with needs something to be compared, and brings
    // no settings: Gain, Gain mode and Mix are what the other plays with.
    request.beside = request.beside && held_.chosen.filter;
    if (request.beside)
        state.settings.reset();
    const bool edited = request.kind == HostRequestKind::edited;
    // PLUG-39: what the request changes besides the filter, decided here once
    // for every format (the scope table). Its own settings apply; restored
    // state brings its bypass, a chosen file none.
    HostChange change;
    change.settings = state.settings;
    if (request.kind != HostRequestKind::chosen_file && !edited)
        change.bypass = state.bypass;
    // The filter, or the one that plays of a bank.
    const auto playing_slot = [&]() -> const HostSlot* {
        const auto* slots = state.bank ? &state.bank->slots : nullptr;
        const auto found = slots ? std::ranges::find(*slots, state.bank->playing, &HostSlot::letter)
                                 : std::vector<HostSlot>::const_iterator{};
        return slots && found != slots->end() ? &*found : nullptr;
    };
    const Configuration* carried = state.configuration ? &*state.configuration : nullptr;
    if (const auto* slot = playing_slot())
        carried = slot->filter.get();
    // Everything that is kept is built before `install` publishes anything, so
    // that running out of memory rejects the request with the previous state
    // whole, and nothing after publication can throw: what plays and what is
    // saved never part (jrp's review of 0.4.30). Without the host's
    // configuration, activation checks the speakers.
    Advice notice;
    bool suits = false; // A filter that suits the host, which gets a notice.
    std::optional<HostFailure> saved_failure, kept_failure;
    std::optional<OfferedName> offered;
    std::shared_ptr<const Configuration> next; // What `carried` points to.
    HeldFilter accepted;                       // What the commit keeps: empty for no filter.
    std::optional<HeldFilter> partner;         // EDGE-4: and the one it is compared with,
    std::vector<HeldFilter> others;            // and the rest of its bank.
    HostBankHead comparison;
    bool second = false; // plays_second() then.
    std::optional<HostPutBack> put_back;
    // EDGE-4: what accepted_ becomes, and whether the filter that plays is the
    // one that did, where it was: only what it is compared with changed.
    HostRequest origin;
    bool unchanged = false;
    // Filters this instance holds already, by the user or by a host.
    bool ours = edited;
    HostOutputs speakers; // EDGE-20: outputs(), once accepted.
    HostOutputsNote speakers_note;
    try {
        const int filters = (state.configuration ? 1 : 0) + (state.list ? 1 : 0) +
                            (state.bank ? 1 : 0) + (state.failed ? 1 : 0);
        if (filters > 1)
            refuse(HostFailureKind::state_unreadable,
                   {.problem =
                        "the saved project or preset is inconsistent: it records a failed load and "
                        "also holds a filter",
                    .cause = "The project or preset is damaged, or was not saved by Convolver.",
                    .fix = "Load the filter again, then save the project."},
                   request, carried, std::nullopt);
        // EDGE-4: a bank an adapter's own mistake made, as for a list below.
        if (state.bank &&
            !storable_host_bank(*state.bank, state.validated_bank.lock() == state.bank))
            refuse(HostFailureKind::state_unreadable,
                   {.problem = "the filters to compare are damaged: one is missing, or cannot be "
                               "saved",
                    .cause = "The project or preset is damaged, or was not saved by Convolver.",
                    .fix = "Choose the filters again, then save the project."},
                   request, nullptr, std::nullopt);
        if (state.bank && request.beside && state.bank->slots.size() > 1)
            refuse(HostFailureKind::filter_file,
                   {.problem = "the preset holds several filters, and only one can be compared "
                               "with the one that plays",
                    .fix = "Choose it with Choose File to load them all, or choose another "
                           "file."},
                   request, nullptr, std::nullopt);
        if (request.beside && comparison_.before)
            refuse(HostFailureKind::filter_file,
                   {.problem = "Convolver holds two versions of a filter to compare",
                    .fix = "Keep one of the versions first, then compare with another filter."},
                   request, nullptr, std::nullopt);
        if (request.beside && others_.size() + 2 >= max_bank_slots)
            refuse(HostFailureKind::filter_file,
                   {.problem = "Convolver holds eight filters to compare already, its most",
                    .fix = "Remove one first, then add another."},
                   request, nullptr, std::nullopt);
        const auto check_channels = [&](const Configuration* one, const HostList* list) {
            if (one &&
                (!one->input_channels || !one->output_channels ||
                 one->input_channels > max_channels_ || one->output_channels > max_channels_))
                refuse(HostFailureKind::channels,
                       {.problem = "the filter has " +
                                   counts(one->input_channels, one->output_channels) +
                                   ", which this plug-in cannot take",
                        .cause = "This plug-in takes 1 to " + std::to_string(max_channels_) +
                                 " channels on each side.",
                        .fix = "Load a filter with 1 to " + std::to_string(max_channels_) +
                               " inputs and outputs, or render with the command-line tool, "
                               "convolver, which takes more."},
                       request, one, std::nullopt);
            if (!list)
                return;
            for (const auto& e : *list)
                if (!e.filter->input_channels || !e.filter->output_channels ||
                    e.filter->input_channels > max_channels_ ||
                    e.filter->output_channels > max_channels_)
                    refuse(
                        HostFailureKind::channels,
                        {.problem = "the list's entry " + entry_text(e) +
                                    " has more channels than this plug-in takes",
                         .cause = "This plug-in takes 1 to " + std::to_string(max_channels_) +
                                  " channels on each side.",
                         .fix =
                             "Choose the list again in a plug-in format that takes more channels, "
                             "or remove the entry from the list."},
                        request, nullptr, std::nullopt);
        };
        // ROBUST-18: a list a saved state could not hold (an adapter's own
        // mistake, as decoding and importing check the same) is refused
        // before any entry is read.
        if (state.list &&
            !storable_host_list(*state.list, state.validated_list.lock() == state.list))
            refuse(HostFailureKind::state_unreadable,
                   {.problem =
                        "the list of filters is damaged: it has too few or too many entries, an "
                        "entry without a filter, or one that cannot be saved",
                    .cause = "The project or preset is damaged, or was not saved by Convolver.",
                    .fix = "Choose the list again, then save the project."},
                   request, nullptr, std::nullopt);
        check_channels(state.configuration ? &*state.configuration : nullptr, state.list.get());
        if (state.bank)
            for (const auto& slot : state.bank->slots)
                check_channels(slot.filter.get(), slot.list.get());
        // EDGE-20: what the file holds of the output settings does not apply
        // again. A preset that records its own is obeyed.
        AlignmentTaken taken;
        if ((request.kind == HostRequestKind::chosen_file ||
             request.kind == HostRequestKind::restore) &&
            !state.outputs)
            taken = take_alignment(*this, state, request, host);
        if (taken.copy) {
            if (!taken.refused.empty())
                refuse(HostFailureKind::filter_file, std::move(taken.refused), request, carried,
                       std::nullopt);
            request.aligned = request.kind == HostRequestKind::chosen_file;
            state.outputs = std::move(taken.outputs.settings);
            if (taken.settings)
                state.settings = change.settings = taken.settings;
        }
        // EDGE-4: a host's restore of one of the two versions compared, as
        // when it undoes something else, or the choice of the other.
        if (request.kind == HostRequestKind::restore && !taken.copy)
            if (auto bank = restored_version(state, host)) {
                ours = true;
                state.validated_bank = state.bank = std::move(bank);
                state.configuration.reset();
                state.list.reset();
                state.preset_name = accepted_.preset;
                carried = playing_slot()->filter.get();
            }
        // EDGE-4: whether the file came into a slot of what this instance holds.
        const bool in_place = [&] {
            auto bank = in_its_slot(state, request);
            if (!bank)
                return false;
            state.bank = std::move(bank);
            carried = playing_slot()->filter.get();
            return true;
        }();
        if (state.outputs)
            if (auto why = output_settings_error(*state.outputs); !why.empty())
                refuse(HostFailureKind::state_unreadable, std::move(why), request, carried,
                       std::nullopt);
        // EDGE-20 (jrp, 26 December 2026): the settings describe the speakers
        // wired to the outputs, so a state that holds none leaves the
        // instance's own alone, except in a project the host is opening,
        // which starts afresh. What the state records is obeyed.
        const bool opening = request.kind == HostRequestKind::session;
        if (!opening)
            speakers = outputs_;
        if (state.outputs)
            speakers.settings = std::move(state.outputs);
        if (state.never_unfiltered)
            speakers.never_unfiltered = state.never_unfiltered;
        // PLUG-12: what is accepted is saved, so a filter the saved state
        // cannot hold is refused here, before it plays, with the output
        // settings that would be saved with it.
        state.outputs = speakers.settings;
        state.never_unfiltered = speakers.never_unfiltered;
        if (state.configuration || state.list || state.bank)
            if (auto why = size_error(state); !why.empty())
                refuse(HostFailureKind::too_large, std::move(why), request, carried, std::nullopt);
        // Shared from here on, immutable (PLUG-39 step 4a).
        if (state.configuration)
            next = std::make_shared<const Configuration>(std::move(*state.configuration));
        auto list = std::move(state.list); // EDGE-1: never with `next`.
        const HostSlot* compared = nullptr;
        std::vector<const HostSlot*> rest;
        if (const auto* slot = playing_slot()) {
            next = slot->filter;
            list = slot->list;
            accepted.slot = *slot;
            comparison = *state.bank;
            if (comparison.is_version(comparison.playing))
                comparison.before_chosen = comparison.playing == *comparison.before;
            for (const auto& other : state.bank->slots)
                if (other.letter == comparison.partner)
                    compared = &other;
                else if (&other != slot)
                    rest.push_back(&other);
        }
        const auto loudness =
            playing_slot() ? playing_slot()->loudness : std::vector<HostLoudness>{};
        carried = next.get();
        // EDGE-4: what plays on is the file it was, and so is every other
        // filter this instance held, whatever is done to the comparison. An
        // unsuitable one that played on cannot be refused either.
        const bool again = edited && put_back_ && state.bank == put_back_->bank;
        const auto came_from = [&](const HostSlotHead& s) {
            if (s.kind == HostSlotHead::Kind::no_filter) {
                HostRequest nothing;
                nothing.name = "No filter";
                return nothing;
            }
            if (again)
                return put_back_->sources[s.letter % max_bank_slots];
            if (ours || in_place) {
                const bool file = in_place && s.letter == (request.beside ? *state.bank->partner
                                                                          : state.bank->playing);
                if (!file && s.letter == held_.slot.letter)
                    return accepted_;
                if (!file && partner_ && s.letter == partner_->slot.letter)
                    return partner_->from;
                for (const auto& other : others_)
                    if (!file && s.letter == other.slot.letter)
                        return other.from;
            }
            auto from = request;
            if (from.kind != HostRequestKind::chosen_file || !in_place)
                from.name = s.source;
            return from;
        };
        unchanged = (ours || request.beside) && !again && playing_slot() &&
                    accepted.slot.letter == held_.slot.letter;
        if (ours || request.beside) {
            origin = playing_slot() ? came_from(accepted.slot) : HostRequest{};
            if (!origin.read_as)
                origin.read_as = origin.number;
            if (!unchanged)
                origin.number = request.number;
        } else {
            origin = request;
            if (origin.reloaded && origin.path == accepted_.path)
                origin.step = accepted_.step;
            origin.before.reset();
            // The slot says which file it came from; a host names the project's.
            if (state.bank && !in_place && request.source == HostFilterSource::state &&
                !accepted.slot.source.empty())
                origin.name = accepted.slot.source;
        }
        // PLUG-53: the preset's own name comes with its state, so a state
        // without one (a filter file chosen directly) clears the last name.
        // Only a name the state can save again is kept, so a name could
        // never make a later save fail.
        origin.preset =
            storable_preset_name(state.preset_name) ? std::move(state.preset_name) : std::string();
        // EDGE-4: a comparison's own name is not its file's.
        if (origin.source == HostFilterSource::file && !origin.preset.empty() &&
            origin.name.empty())
            origin.name = accepted.slot.source;
        // Whether the filter, or a list's entry chosen as a start chooses
        // it (EDGE-1, jrp, 6 December 2026), suits the host, checked once for
        // both, as a start checks it (fit()) and before any figures are
        // found, so a refused filter or list is never analysed. A list with
        // no entry for the host is kept or refused as a single filter that
        // does not suit is. DIAG-26: a file chosen now is not a saved
        // filter, whatever the check.
        std::optional<ListPick> picked; // The entry for `host`, when one fits.
        std::size_t entry = 0;
        const auto held = [&](std::shared_ptr<const Configuration> one,
                              std::shared_ptr<const HostList> many, std::size_t which, bool stereo,
                              const std::vector<HostLoudness>& measured) {
            try {
                auto h = hold(std::move(one), std::move(many), which, stereo);
                if (measured.size() == h.loudness.size())
                    h.loudness = measured;
                return h;
            } catch (const std::logic_error& e) {
                // Validation includes the engine's length limits. Keep its reason,
                // leaving allocation failures to the fallback below.
                refuse(HostFailureKind::preparation,
                       {.problem = "the filter could not be prepared: " + std::string(e.what()),
                        .fix = "Check the filter and its routing, or choose another filter."},
                       request, carried, std::nullopt);
            }
        };
        // EDGE-4: No filter is the input itself, on the host's channels. Beside
        // it the filter compared comes first: it decides whether unfiltered
        // sound may be heard.
        const bool none = accepted.none();
        const auto hold_other = [&](const HostSlot& slot) {
            const bool empty = slot.kind == HostSlotHead::Kind::no_filter;
            auto other = held(empty ? no_filter(host, carried) : slot.filter, slot.list, 0, false,
                              slot.loudness);
            if (empty)
                other.loudness.clear();
            other.slot = slot;
            other.from = came_from(slot);
            return other;
        };
        // Those compared with what plays: No filter last, as it depends on the
        // others.
        const auto held_before = all_of(*this);
        const bool adds_none =
            edited && !again &&
            std::ranges::none_of(held_before, [](const auto* h) { return h->none(); });
        const auto hold_others = [&] {
            partner = hold_other(*compared);
            for (const auto* slot : rest)
                others.push_back(hold_other(*slot));
            if (!host)
                return;
            std::vector<HeldFilter*> all{&*partner};
            for (auto& other : others)
                all.push_back(&other);
            std::ranges::stable_partition(all, [](const HeldFilter* h) { return !h->none(); });
            for (auto* other : all) {
                const bool beside = other == &*partner, empty = other->none();
                const auto kind =
                    fit_other(*other, all_dry(all) && (accepted.none() || accepted.chosen.dry),
                              *host, beside && request.beside ? "the filter" : "the other filter");
                // As one that is to play (`check`), but nothing here plays silence.
                const bool new_here =
                    beside && ((request.beside && check != HostLoadCheck::keep_until_suited) ||
                               (adds_none && empty));
                if (new_here && !other->unsuited.empty())
                    refuse(kind, std::move(other->unsuited), request, other->chosen.filter.get(),
                           host, other->list != nullptr);
            }
        };
        const auto everyone = [&] {
            std::vector<HeldFilter*> all{&accepted};
            if (partner)
                all.push_back(&*partner);
            for (auto& other : others)
                all.push_back(&other);
            return all;
        };
        if (none) {
            hold_others();
            next = no_filter(host, partner->chosen.filter.get());
            carried = next.get();
        }
        if (host && (next || list)) {
            auto found = none ? fit_none(next.get(), all_dry(everyone()), *host)
                              : fit(carried, list.get(), *host,
                                    check == HostLoadCheck::keep_until_suited &&
                                            request.kind != HostRequestKind::chosen_file
                                        ? "the saved filter"
                                        : "the filter");
            picked = found.pick;
            entry = picked ? picked->entry : found.suggested;
            if (auto& m = found.unsuited) {
                // A file beside No filter that leaves it no dry signal is refused.
                if ((none && request.beside) || (!keep_mismatch && !unchanged)) {
                    // PLUG-42 (jrp, 21 November 2026): a refusal must be one
                    // the user can trust, so the refused filter is not held
                    // to replace the playing one at a later start.
                    if (check == HostLoadCheck::keep_unless_one_plays && !edited)
                        m->why.note += std::string(m->why.note.empty() ? "" : " ") +
                                       "The filter Convolver has now stays selected when the "
                                       "host restarts the plug-in, even with settings that suit " +
                                       (list ? "this list" : "this one") +
                                       ": choose this one again after changing them.";
                    // DIAG-41: the one refusal checked against the host's
                    // settings, which its message describes; the others
                    // (the plug-in's channel limit, damaged state, size,
                    // preparation) hold whatever the host.
                    refuse(m->kind, std::move(m->why), request, found.named,
                           detail::named_settings(
                               *host, found.list || m->kind == HostFailureKind::sample_rate,
                               found.list || m->kind == HostFailureKind::channels),
                           found.list);
                }
                // Kept, as activation() keeps a filter that does not suit.
                kept_failure = unsuited_failure(std::move(found), origin);
            } else {
                suits = true; // Its notice follows its figures, below.
            }
        }
        // Every figure is found now, on the control side, so that no report has
        // to; EDGE-1: for each way a start may play each entry of a list, so
        // that a start only chooses. PLUG-39: the accepted filter, equal in
        // every stored value and not by name or identity alone (PLUG-38), is
        // the one already shared, with its figures, so a restore that changes
        // only the settings finds none again and nothing copies a filter.
        const auto figures_begun = Clock::now();
        {
            auto slot = std::move(accepted.slot);
            accepted = held(next, list, entry, picked && picked->true_stereo, loudness);
            accepted.slot = std::move(slot);
            if (none)
                accepted.loudness.clear();
        }
        const auto& filter = accepted.chosen.filter;
        carried = filter.get();
        const bool same = filter && filter == held_.chosen.filter;
        if (compared && !none)
            hold_others();
        // The version before is not kept in a bank that the host could then no
        // longer switch.
        if (in_place && partner_ && comparison.before && !comparison_.before && host &&
            host_switching(*host).on) {
            const auto all = everyone();
            if (!switching(std::vector<const HeldFilter*>(all.begin(), all.end()), suits, *host)
                     .on) {
                const auto beside =
                    std::ranges::find(others, partner_->slot.letter,
                                      [](const HeldFilter& h) { return h.slot.letter; });
                accepted.slot.reference = partner->slot.reference;
                partner = std::move(*beside);
                others.erase(beside);
                comparison.partner = partner->slot.letter;
                accepted.slot.letter = one_version(comparison, accepted.slot.letter);
            }
        }
        if (host && partner) {
            const auto all = everyone();
            // A filter held already has its lag, which is not measured again
            // against a filter that is still there; the lag keeps that one.
            for (const auto* now : all_of(*this))
                if (std::ranges::any_of(all, [&](const HeldFilter* h) {
                        return h->chosen.filter == now->lag.first;
                    }))
                    for (auto* next_one : all)
                        if (now->lag.other == next_one->chosen.filter)
                            next_one->lag = now->lag;
            compare(all, comparison, *host, !kept_failure);
        }
        if (list || partner || !same)
            times.figures = seconds_since(figures_begun);
        const auto identity = list ? accepted.list_identity : accepted.chosen.identity;
        // PLUG-22, PLUG-39 step 4: a name shows only while its filter plays.
        // State that names nothing takes the name its slot has, the name
        // offered for its filter (offer_name()), or keeps the one the same
        // filter shows now; an accepted file's own name is offered for the
        // state saved from it. EDGE-1: a list's name goes with the list,
        // whichever entry plays.
        const bool same_saved = list ? held_.list && identity == held_.list_identity : same;
        if (filter && origin.source == HostFilterSource::state && origin.name.empty()) {
            if (!accepted.slot.source.empty())
                origin.name = accepted.slot.source;
            else if (offered_name_ && offered_name_->identity == identity)
                origin.name = offered_name_->name;
            else if (same_saved)
                origin.name = filter_file_name(accepted_);
        }
        if (filter && origin.source == HostFilterSource::file)
            offered = OfferedName{filter_file_name(origin), identity};
        if (suits)
            notice = filter_notice(*filter, *host, accepted.chosen.silent);
        if (state.failed) {
            HostFailure f;
            f.kind = HostFailureKind::saved_failure;
            f.request = origin;
            f.silent = true;
            // DIAG-26: what the user has, not the state's failed flag.
            f.message = {
                .problem = "no filter is stored in this project or preset, because a filter had "
                           "failed to load when it was saved",
                .cause = "Convolver had no working filter when the project or preset was saved, "
                         "so there was none to keep with it.",
                .fix = "Choose a filter made for the host's sample rate and channels, then save "
                       "the project or preset again."};
            saved_failure = std::move(f);
        }
        speakers_note =
            detail::outputs_load_note(outputs_note_, outputs_, speakers, held_.chosen.filter.get(),
                                      filter.get(), request.kind != HostRequestKind::session);
        for (auto* const text : {&speakers_note.last, &speakers_note.text})
            if (taken.copy)
                *text = taken.note + (text->empty() ? "" : " ") + *text;
        // An empty instance is what No filter leaves.
        const auto gone = [&]() -> std::optional<std::uint32_t> {
            for (const auto* before : all_of(*this)) {
                const auto letter = before->slot.letter;
                const bool stays = filter ? std::ranges::any_of(everyone(),
                                                                [&](const HeldFilter* h) {
                                                                    return h->slot.letter == letter;
                                                                })
                                          : before->none();
                if (edited && partner_ && !stays)
                    return letter;
            }
            return std::nullopt;
        }();
        if (gone && request.before) {
            put_back = HostPutBack{bank(), accepted_.preset, *request.before, {}, *gone};
            for (const auto* before : all_of(*this))
                put_back->sources[before->slot.letter % max_bank_slots] =
                    source_of(before->slot.letter);
        }
        if (partner)
            second = in_place && partner_ && !comparison.is_version(accepted.slot.letter)
                         ? plays_second_
                         : second_after(accepted.slot.letter, partner->slot.letter, comparison,
                                        edited || request.beside);
        if (edited && !again && comparison_.before && !comparison.before && filter)
            for (auto* const kept : everyone()) {
                // The version kept takes the slot both stood for. The file
                // holds the one now, so if that was set aside, nothing reads it
                // again until it changes or the user asks.
                if (!comparison_.is_version(kept->slot.letter))
                    continue;
                if (kept->slot.letter == *comparison_.before) {
                    const auto& now = source_of(comparison_.now);
                    auto& from = kept == &accepted ? origin : kept->from;
                    from.files = now.files;
                    from.stamps = now.stamps;
                    from.newer = now.changed;
                    from.read_as = now.read_as ? now.read_as : now.number;
                }
                comparison.before = comparison_.before;
                kept->slot.letter = one_version(comparison, kept->slot.letter);
                std::ranges::sort(others, {}, [](const HeldFilter& h) { return h.slot.letter; });
                break;
            }
        if (host && install) {
            // PLUG-84 (jrp, 6 December 2026): a kept filter that does not
            // suit plays silence, with no dry share and no bypass, as a
            // failed first load does.
            auto unfiltered = kept_failure ? unfiltered_playback(*host, true, false)
                              : filter ? HostPlayback{}
                                       : unfiltered_playback(*host, state.failed, !state.failed);
            // PLUG-42: what plays before a kept filter that does not suit
            // mutes at once, as for a failed first load, rather than for
            // the new playback's warm-up (the Latency); the silent playback
            // then takes over. Only a filter that suits the host, or an
            // empty instance's input, is heard there: a filter kept before,
            // or a failure, already plays silence.
            const bool heard_before = plays_suiting() || (!held_.chosen.filter && !failed_load_);
            const auto before = counting ? counting->publications() : 0;
            const auto install_begun = Clock::now();
            times.installed = true;
            // EDGE-20: with the filter, so that the one before it plays on
            // with its mutes until it has gone, and before the handover, as
            // the audio thread may take the filter at once. Where the filter
            // goes to a processor of its own (HostInstance's Restart),
            // `counting` never plays that publication: it keeps the quieter
            // of both until the new one takes its place.
            if (counting)
                detail::give_outputs(*counting, speakers, outputs_, before + 1);
            const auto undo = [&]() noexcept {
                if (counting)
                    detail::give_outputs(*counting, outputs_, speakers, before);
            };
            // EDGE-4: how what plays goes on until this is heard, also when
            // the project or preset holds no filter: a file may follow at once.
            const auto arrives = [&](HostPlayback& playback) {
                playback.at_once = request.kind == HostRequestKind::session;
                playback.settings = state.settings;
                playback.unknown_settings =
                    request.kind == HostRequestKind::restore && !state.settings;
                playback.left_alone = edited && (!partner || gone);
                playback.apart = taken.copy;
                playback.asked = asked_;
                playback.never_unfiltered = speakers.never_unfiltered.value_or(false);
            };
            try {
                if (filter && (!kept_failure || partner)) {
                    // Shared, not copied: a filter can be large.
                    const auto all = everyone();
                    const std::vector<const HeldFilter*> held_now(all.begin(), all.end());
                    auto playback =
                        HostFilter::playback(held_now, !kept_failure, comparison, *host);
                    // PLUG-38: the filter that plays now, unchanged, may play
                    // on with its history: one accepted, suiting the host
                    // (no failure found at activation keeps it silent), and
                    // equal in full, not by name or identity alone. A
                    // session the host is opening keeps nothing from before,
                    // nor does one whose playing filter does not suit:
                    // silence() below mutes all that was published before.
                    if (!opening && !kept_failure)
                        mark_held(playback, held_now, *host);
                    // EDGE-20: outputs that change would do so for what plays.
                    if (playback.held && *playback.held != playing_number() && speakers != outputs_)
                        playback.held.reset();
                    playback.blind_round = comparison.blind && (!blind_ || blind_->answered);
                    arrives(playback);
                    install(playback);
                    // Kept: nothing is published for it, so nothing to wait
                    // for but a filter that came before.
                    if (counting && playback.held && counting->playing_publication() <= before)
                        detail::give_outputs(*counting, speakers, outputs_, before);
                } else {
                    arrives(unfiltered);
                    install(unfiltered);
                }
                if (kept_failure && heard_before && counting)
                    counting->silence(before);
            } catch (const SupersededRequest&) {
                undo();
                throw; // Abandoned: nothing recorded or changed.
            } catch (const std::exception& e) {
                undo();
                refuse(HostFailureKind::preparation, preparation_message(detail::advice_of(e)),
                       request, carried, std::nullopt);
            }
            times.playback = seconds_since(install_begun);
        }
    } catch (const Refused&) {
        throw; // Recorded above.
    } catch (const SupersededRequest&) {
        throw;
    } catch (const std::bad_alloc&) {
        // ROBUST-7: keep any reason already recorded by refuse(). Otherwise
        // record the failure without allocating and let failure_message()
        // supply the prebuilt explanation. Building another message here
        // can throw again while handling the original allocation failure.
        if (!load_failure_ || load_failure_->request.number != request.number)
            record_unexplained(HostFailureKind::preparation, request, carried, std::nullopt);
        throw;
    } catch (...) {
        // Record an unexpected failure before trying to explain it.
        if (load_failure_ && load_failure_->request.number == request.number)
            throw;
        record_unexplained(HostFailureKind::preparation, request, carried, std::nullopt);
        refuse(HostFailureKind::preparation, preparation_message({}), request, carried,
               std::nullopt);
    }
    // The commit, which cannot throw.
    static_assert(std::is_nothrow_move_assignable_v<HeldFilter> &&
                  std::is_nothrow_move_assignable_v<std::optional<HeldFilter>> &&
                  std::is_nothrow_move_assignable_v<std::vector<HeldFilter>> &&
                  std::is_nothrow_move_assignable_v<HostRequest> &&
                  std::is_nothrow_move_assignable_v<std::optional<OfferedName>> &&
                  std::is_nothrow_move_assignable_v<std::optional<HostFailure>> &&
                  std::is_nothrow_move_assignable_v<Advice> &&
                  std::is_nothrow_move_assignable_v<HostOutputsNote>);
    // PLUG-72: what is kept and how it plays (kept_failure, below, is built
    // only from a filter). load() refuses state that records a failed load
    // and holds a filter, so failed_load_ is never set with one.
    failed_load_ = !accepted.chosen.filter && state.failed;
    refused_slot_.reset(); // Of what was held before.
    if (!unchanged)
        awaiting_ = accepted.chosen.filter && request.kind == HostRequestKind::chosen_file &&
                    check == HostLoadCheck::keep_until_suited;
    const bool had_versions = comparison_.before.has_value(),
               unmatched = had_versions && unmatched_;
    plays_second_ = second;
    held_ = std::move(accepted);
    partner_ = std::move(partner);
    others_ = std::move(others);
    comparison_ = comparison;
    unmatched_ = comparison_.before && (unmatched || !comparison_.match_levels);
    put_back_ = std::move(put_back);
    if (!edited)
        blind_.reset();
    if (!request.reloaded)
        revealed_.reset();
    else if (revealed_) // The version read now was in no round.
        std::ranges::replace(revealed_->letters, versions() ? comparison_.now : held_.slot.letter,
                             HostRevealed::replaced);
    // Two versions of a file are a comparison the window has not shown.
    if (!ours && (!request.reloaded || (comparison_.before && !had_versions)))
        ++filters_number_;
    accepted_ = std::move(origin);
    if (offered)
        offered_name_ = std::move(offered);
    // EDGE-4: a file that was refused as it was read again is refused still,
    // whatever was done to the comparison; and any refused during a blind one
    // until its reason has been told, which Reveal's own load must not lose.
    const bool untold = edited && blind_;
    if (!(untold || (ours && load_failure_ && load_failure_->request.reloaded &&
                     load_failure_->request.path == version_now().path)))
        load_failure_ = std::move(saved_failure);
    start_failure_ = std::move(kept_failure);
    notice_ = std::move(notice);
    // The processor has them already, unless nothing was installed.
    commit_outputs(std::move(speakers), times.installed ? nullptr : counting);
    outputs_note_ = std::move(speakers_note);
    times.checks = std::max(0.0, seconds_since(begun) - times.figures - times.playback);
    load_times_ = times;
    // A new filter, or a new start for the same one: Fault clears. One
    // snapshot of the processor's counts is the baseline of both the audio
    // side's signal and faults(), so faults counted while the filter was
    // prepared are not shown against the new filter (jrp's review of 0.4.43).
    // The next observe() still logs them, as met around a filter change.
    if (unchanged) {
        if (counting)
            counting->hold_fault_signal(failure_shown());
        return change;
    }
    count_afresh(counting);
    return change;
}

void HostFilter::count_afresh(HostProcessor* counting) noexcept {
    faults_ = {};
    if (counting) {
        // Held first, so the audio side never shows Fault over a restored
        // load failure, even before the adapter updates its status.
        counting->hold_fault_signal(failure_shown());
        cleared_ = counting->clear_faults();
        changed_ = changed_ || since(cleared_, observed_).any();
        // PLUG-10: the meters' peaks too are the new filter's.
        counting->reset_meters();
    } else {
        cleared_ = observed_; // faults() counts on from what observe() last saw.
    }
}

void HostFilter::reject(HostFailureKind kind, Advice why, HostRequest request,
                        const Configuration* carried,
                        const std::optional<HostLayout>& host) noexcept {
    touch();
    try {
        record(kind, std::move(why), numbered(std::move(request)), carried, host);
    } catch (...) { // Out of memory for the path: recorded without it (ROBUST-7).
    }
}

HostActivation HostFilter::activation(const HostLayout& host) const {
    HostActivation a;
    if (!held_.chosen.filter) {
        a.playback = unfiltered_playback(host, failed(), !failed());
        return a;
    }
    // EDGE-1: a list kept whole plays the entry chosen for this start, with
    // its own figures; a single filter plays itself. Checked as a load
    // checks it (fit()).
    auto one = held_;
    auto head = comparison_;
    std::vector<HeldFilter> rest;
    if (partner_)
        rest.push_back(*partner_);
    rest.insert(rest.end(), others_.begin(), others_.end());
    std::vector<HeldFilter*> all{&one};
    for (auto& other : rest)
        all.push_back(&other);
    // No filter last, as it depends on the others.
    const auto fit_others = [&](bool none) {
        for (auto& other : rest)
            if (other.none() == none)
                fit_other(other, all_dry(all), host, "the other filter");
    };
    fit_others(false);
    auto found = one.none() && !rest.empty()
                     ? fit_none(one.chosen.filter.get(), all_dry(all), host)
                     : fit(one.chosen.filter.get(), one.list.get(), host, "the saved filter");
    if (found.pick) {
        a.entry = found.pick->entry;
        a.true_stereo = found.pick->true_stereo;
        one.take(*a.entry, a.true_stereo);
    }
    // PLUG-84: otherwise silence, with no dry share or bypass (dry_signal_rule()).
    const bool suits = !found.unsuited;
    if (suits)
        a.notice = filter_notice(*one.chosen.filter, host, one.chosen.silent);
    else
        a.failure = unsuited_failure(std::move(found), accepted_);
    if (!rest.empty()) {
        fit_others(true);
        compare(all, head, host, suits);
        for (const auto* held : all)
            a.compared.push_back(
                {held->list ? std::optional(held->entry) : std::nullopt, held->true_stereo,
                 held->none() ? HostLoudness{} : held->loudness[held->entry], held->slot.entry,
                 held->slot.delay_ms, held->unsuited, held->lag});
        a.delays_known = head.delays_known;
    }
    // Shared, not copied.
    a.playback =
        playback(std::vector<const HeldFilter*>(all.begin(), all.end()), suits, head, host);
    a.playback.never_unfiltered = outputs_.never_unfiltered.value_or(false);
    return a;
}

static_assert(std::is_nothrow_move_assignable_v<std::optional<HostFailure>> &&
                  std::is_nothrow_move_assignable_v<Advice>,
              "HostFilter::activate() must not throw");

void HostFilter::HeldFilter::take(std::size_t entry_, bool true_stereo_) noexcept {
    static_assert(std::is_nothrow_copy_assignable_v<AcceptedFilter>);
    if (entry_ >= entries.size() || !entries[entry_].played(true_stereo_).filter)
        return;
    chosen = entries[entry_].played(true_stereo_);
    entry = entry_;
    true_stereo = true_stereo_;
}

void HostFilter::HeldFilter::forget_saved_loudness() noexcept {
    for (auto& l : loudness)
        if (l.saved)
            l = {};
}

void HostFilter::activate(HostActivation&& a) noexcept {
    touch();
    // EDGE-1: the entry chosen for this start becomes filter(); a failure
    // leaves the one chosen before (or the suggested one, from load()).
    if (a.entry)
        held_.take(*a.entry, a.true_stereo);
    // EDGE-4: and what comparing them needed.
    if (partner_ && a.compared.size() == others_.size() + 2) {
        for (std::size_t i = 0; i < a.compared.size(); ++i) {
            auto* const held = i > 1 ? &others_[i - 2] : i ? &*partner_ : &held_;
            auto& found = a.compared[i];
            if (found.entry)
                held->take(*found.entry, found.true_stereo);
            if (!held->none()) {
                held->loudness[held->entry] = found.loudness;
                if (!found.loudness.saved)
                    held->forget_saved_loudness();
            }
            held->slot.entry = found.timed_entry;
            held->slot.delay_ms = found.delay_ms;
            held->unsuited = std::move(found.unsuited);
            held->lag = std::move(found.lag);
        }
        comparison_.delays_known = a.delays_known;
    }
    // PLUG-103: only a filter can be kept unsuited (kept_unsuited()), so a
    // failure without one, which activation() never finds, is not kept.
    if (held_.chosen.filter)
        start_failure_ = std::move(a.failure);
    else
        start_failure_.reset();
    notice_ = std::move(a.notice);
    faults_ = cleared_ = observed_ = {}; // The new processor counts from 0.
    changed_ = false;
}

void HostFilter::restarted() noexcept {
    touch();
    faults_ = cleared_ = observed_ = {};
    changed_ = false;
}

void HostFilter::choose_entry(const HostLayout& host) {
    // EDGE-4: No filter has the host's channels.
    for (auto* held : all_of(*this))
        if (held->none()) {
            touch();
            held->chosen = figures_for(no_filter(host, nullptr));
        }
    if (!held_.list)
        return;
    if (const auto pick = pick_list(*held_.list, host)) {
        touch();
        held_.take(pick->entry, pick->true_stereo);
    }
}

std::unique_ptr<HostProcessor> HostFilter::start(const HostLayout& host, std::size_t max_frames,
                                                 const HostSettings& settings, bool bypassed) {
    touch();
    auto found = activation(host);
    auto processor =
        std::make_unique<HostProcessor>(found.playback, max_frames, settings, host.inputs);
    processor->set_bypass(bypassed);
    give_outputs(*processor);
    processor->reset();
    activate(std::move(found)); // Nothing above changed this filter.
    // Before it plays, so its first block cannot show Fault over a failure.
    processor->hold_fault_signal(failure_shown());
    return processor;
}

void HostFilter::fail_activation(const std::exception* error, HostProcessor* playing) noexcept {
    touch();
    // ROBUST-9: the record first, then its reason, which needs memory that
    // may have run out with the activation itself.
    fail_activation_unexplained();
    if (playing)
        playing->hold_fault_signal(failure_shown());
    try {
        auto reason = error ? detail::advice_of(*error)
                            : Advice{.problem = "the processor could not be built."};
        auto request = accepted_;
        reason.problem = "the filter could not be started when the host started the plug-in" +
                         (reason.problem.empty() ? std::string() : ": " + reason.problem);
        if (reason.cause.empty())
            reason.cause = "Memory may have run out.";
        if (reason.fix.empty())
            reason.fix =
                "Close other projects or programs, then restart playback or load the filter "
                "again. If it keeps failing, copy the diagnostics and report it.";
        start_failure_->message = std::move(reason);
        start_failure_->request = std::move(request);
    } catch (...) { // Out of memory for the reason: the record stands.
    }
}

// What fail_activation_unexplained() and record_unexplained() build without
// allocating (ROBUST-7, ROBUST-9): an empty failure record.
static_assert(std::is_nothrow_default_constructible_v<HostFailure>);

void HostFilter::fail_activation_unexplained() noexcept {
    // First, as for any new start: nothing counts on from the processor
    // that is gone. ROBUST-9 (pre-1.0 review of 0.19.21): then, without
    // allocating, the failure itself, as record_unexplained() keeps a load
    // failure (ROBUST-7). Recorded only once the reason was built, an
    // instance that ran out of memory again reported Active with no
    // processor playing.
    notice_ = {};
    faults_ = cleared_ = observed_ = {};
    changed_ = false;
    HostFailure& f = start_failure_.emplace(); // Empty strings: nothing allocated.
    f.kind = HostFailureKind::activation;
    f.request.source = accepted_.source;
    f.request.number = accepted_.number;
    if (const auto& filter = held_.chosen.filter) {
        f.sample_rate = filter->sample_rate;
        f.inputs = filter->input_channels;
        f.outputs = filter->output_channels;
    }
    f.silent = true;
}

namespace {
std::string times(std::uint64_t n) {
    return n == 1 ? "once" : std::to_string(n) + " times";
}
} // namespace

HostFaultReport HostFilter::observe(const HostFaults& totals) noexcept {
    HostFaultReport report{since(totals, observed_), changed_, host_status_value(*this, true)};
    observed_ = totals;
    const auto faults = since(totals, cleared_);
    if (faults != faults_) // PERF-64: an open window observes every ten seconds.
        touch();
    faults_ = faults;
    changed_ = false;
    return report;
}

void HostFilter::stepped(HostRequest asked) noexcept {
    if (asked.path != accepted_.path)
        return;
    touch();
    asked.step.chosen = accepted_.step.chosen || !accepted_.step.position;
    accepted_.step = std::move(asked.step);
}

void HostFilter::touch() noexcept {
    // Shared by every HostFilter, so a copy's revision is never another
    // state's. Not on the audio thread: only control calls change one.
    static std::atomic<std::uint64_t> last{1};
    revision_ = last.fetch_add(1, std::memory_order_relaxed) + 1;
}

namespace {
// DIAG-2: each kind of fault as problem, cause and fix, the most serious
// first (as short_fault() ranks them).
std::vector<Advice> fault_kinds(const HostFaults& f) {
    std::vector<Advice> kinds;
    if (f.output_overflow)
        kinds.push_back(
            {.problem =
                 "the output became too large to represent (" + times(f.output_overflow) + ")",
             .cause = "The input level or the filter's gain is extreme, so Convolver silenced "
                      "the output and restarted the filter.",
             .fix = "Lower the level going into Convolver, or the filter's gain (Gain, or "
                    "the attenuation in its .cfg), then load the filter again."});
    if (f.invalid_call)
        kinds.push_back(
            {.problem = "the host passed audio that does not match its setup, such as more "
                        "frames than its largest block, or more or other channels than it "
                        "arranged (" +
                        times(f.invalid_call) + ")",
             .cause = "Convolver refused those calls and wrote no output for them, so the host may "
                      "have played whatever its buffers held. This is a fault in the host.",
             .fix = "Report it to the host's developers, with the diagnostics."});
    if (f.rejected_input)
        kinds.push_back(
            {.problem = "the host sent invalid samples (" + times(f.rejected_input) + ")",
             .cause = "Samples that are not a number, infinite or beyond the 32-bit float "
                      "range usually come from a plug-in or source before Convolver. Convolver "
                      "played them as silence.",
             .fix = "Bypass the plug-ins before Convolver one at a time to find the one "
                    "that makes them."});
    return kinds;
}
// Each kind on the log's one line.
std::string fault_lines(const HostFaults& f) {
    std::string text;
    for (const auto& kind : fault_kinds(f))
        text += (text.empty() ? "" : " ") + detail::advice_line(kind);
    return text;
}
constexpr const char* fault_clears =
    "The status shows Audio fault until a filter is loaded again or the host restarts the plug-in.";
// The current filter's faults while the status shows Load failed, which comes
// first (the 0.5.2 review: the log said Fault was shown).
constexpr const char* fault_held =
    "The status shows Load failed instead of Audio fault, because a load failure comes first; "
    "these "
    "faults are cleared when a filter is loaded or the host restarts the plug-in.";
// ROBUST-14: the same while the status shows Mismatch for a kept filter that
// does not suit the host (DIAG-28: the word the host shows).
constexpr const char* fault_waits =
    "The status shows Mismatch instead of Audio fault, because the filter waits for audio settings "
    "that suit it; these faults are cleared when a filter is loaded or the host restarts the "
    "plug-in.";
} // namespace

Advice fault_advice(const HostFaults& f, bool held) {
    auto kinds = fault_kinds(f);
    if (kinds.empty())
        return {};
    auto advice = kinds.front();
    std::string also;
    for (std::size_t i = 1; i < kinds.size(); ++i)
        also += (also.empty() ? "" : "; ") + kinds[i].problem;
    if (!also.empty())
        advice.note = detail::as_sentence("Also: " + also) + " ";
    advice.note += held ? fault_held : fault_clears;
    return advice;
}

bool HostFaultReport::held() const noexcept {
    return shows_failure(status);
}

bool HostFaultReport::waits() const noexcept {
    return status == HostStatus::mismatch;
}

std::string fault_message(const HostFaultReport& r) {
    if (!r.any())
        return {};
    if (r.held())
        return "While audio played: " + fault_lines(r.faults) + " " +
               (r.waits() ? fault_waits : fault_held);
    if (r.changed)
        return "While audio played around a filter change: " + fault_lines(r.faults) +
               " The new filter started afresh, so the status shows only those met after it took "
               "over.";
    return "While audio played: " + fault_lines(r.faults) + " " + fault_clears;
}

std::optional<double> applied_gain_db(const HostSettings& settings,
                                      const FilterGains& gains) noexcept {
    switch (settings.gain_mode) {
    case GainMode::estimate:
        return gains.estimate_db; // Absent only with the bound (FilterGains).
    case GainMode::no_clipping:
        return gains.no_clipping_db;
    case GainMode::set:
        break;
    }
    const double db = clamp_gain_db(settings.gain_db);
    return settings.match_loudness ? db + match_loudness_db(gains) : db;
}

UnfilteredSound unfiltered_sound(const HostSettings& settings) {
    // Without a filter, Estimated and Clip-safe play 0 dB (FilterGains).
    const double mix = clamp_mix(settings.mix),
                 db = applied_gain_db(settings, FilterGains{}).value_or(0);
    UnfilteredSound sound;
    sound.unchanged = mix == 0 || db == 0;
    if (sound.unchanged)
        return sound;
    // As HostProcessor::process() mixes them: Gain on the input as the
    // filtered path, and the rest of Mix as the dry input.
    const double level = mix * gain_from_db(db) + (1 - mix);
    // One decimal, or two significant digits for a change too small to show
    // in one ("-0.0087 dB", not "-0.0 dB").
    const double db_out = 20 * std::log10(level);
    sound.level = (std::abs(db_out) < .05 ? detail::general_text(db_out, 2, true)
                                          : detail::fixed_text(db_out, 1, true)) +
                  " dB";
    return sound;
}

namespace {
// The short reason of a processing fault, the most serious first.
std::string short_fault(const HostFaults& f) {
    if (f.output_overflow)
        return "output too large, silenced and the filter restarted.";
    if (f.invalid_call)
        return "the host passed buffers that do not match its setup.";
    return "invalid input samples (NaN or infinite) played as silence.";
}
// The short reason of a failure, completing "Silent: " or "Load failed, ...: ".
std::string short_reason(const HostFailure& f, const std::optional<HostLayout>& host) {
    switch (f.kind) {
    case HostFailureKind::filter_file:
        return "the filter file could not be read.";
    case HostFailureKind::several_filters:
        return "the folder holds several filters.";
    case HostFailureKind::state_unreadable:
        return "the saved project or preset could not be read.";
    case HostFailureKind::state_newer:
        return "the project or preset was saved by a newer Convolver.";
    case HostFailureKind::sample_rate:
        if (f.list) // EDGE-1: the entries differ; the window names them.
            return host ? "no list entry is for the host's " + host_rate_text(*host) + "."
                        : "no list entry is for the host's rate.";
        if (f.sample_rate <= 0) // Not recorded: say only what is known.
            return host ? "the filter is not for the host's " + host_rate_text(*host) + "."
                        : "the filter is for another rate.";
        // A refused load's rate may suit the host now (it changed its rate
        // since): say only what was refused.
        if (host && host->fractional_rate == 0 && host->sample_rate == f.sample_rate)
            return "the filter is for " + std::to_string(f.sample_rate) +
                   " Hz; the rate has changed since.";
        return "the filter is for " + std::to_string(f.sample_rate) + " Hz" +
               (host ? ", the host runs at " + host_rate_text(*host) + "." : ".");
    case HostFailureKind::channels:
        if (f.list)
            return host
                       ? "no list entry fits the host's " + ports(host->inputs, host->outputs) + "."
                       : "no list entry fits the host's channels.";
        if (f.inputs == 0 && f.outputs == 0) // Not recorded (jrp's GarageBand run).
            return host ? "the filter does not fit the host's " +
                              ports(host->inputs, host->outputs) + "."
                        : "the filter has other channel counts.";
        // PLUG-23: a refused load's counts may suit the host now (it
        // changed its buses since): then say only what was refused, not
        // counts that look as if they still conflict (jrp's crossover
        // retest, 7 November 2026).
        if (host && detail::channels_fit(f.inputs, f.outputs, *host))
            return "the filter has " + ports(f.inputs, f.outputs) +
                   "; the channels have changed since.";
        return "the filter has " + ports(f.inputs, f.outputs) +
               (host ? ", the host " + ports(host->inputs, host->outputs) + "." : ".");
    case HostFailureKind::preparation:
        return "the filter could not be prepared.";
    case HostFailureKind::activation:
        return "the plug-in could not start the filter.";
    case HostFailureKind::saved_failure:
        return "a load had failed when this was saved.";
    case HostFailureKind::too_large:
        return "the filter is too large to save with the project.";
    }
    return "the filter could not be loaded.";
}

// PLUG-44: what a filter that waits for settings that suit it waits for,
// completing "Silent, waiting for ": "44100 Hz: the host runs at 48000 Hz.".
// DIAG-34: a list waits for any of its entries ("44100 or 96000 Hz").
std::string waited_for(const HostFilter& filter, const HostFailure& f,
                       const std::optional<HostLayout>& host) {
    const auto choices = list_choices(filter, f, host);
    if (f.kind == HostFailureKind::sample_rate) {
        std::vector<std::string> rates;
        for (const auto rate : choices.rates)
            rates.push_back(std::to_string(rate));
        const auto wanted = !rates.empty()      ? either(rates) + " Hz"
                            : f.sample_rate > 0 ? std::to_string(f.sample_rate) + " Hz"
                                                : std::string("another sample rate");
        return wanted + (host ? ": the host runs at " + host_rate_text(*host) + "." : ".");
    }
    std::vector<std::string> counts;
    for (const auto& [inputs, outputs] : choices.counts)
        counts.push_back(ports(inputs, outputs));
    const auto wanted = !counts.empty()         ? either(counts)
                        : f.inputs || f.outputs ? ports(f.inputs, f.outputs)
                                                : std::string("other channels");
    return wanted + (host ? ": the host has " + ports(host->inputs, host->outputs) + "." : ".");
}
// PLUG-44: the gain Estimated or Clip-safe plays, for hosts that show only
// the Gain setting ("Estimated gain -7.3 dB."), ASCII as the line is.
std::string played_gain_words(GainMode mode, double db) {
    return std::string(" ") + gain_mode_name(mode) + " gain " +
           detail::fixed_text(std::abs(db) < .05 ? 0.0 : db, 1) + " dB.";
}
} // namespace

namespace {
// dry_signal_rule() but for the user's choice.
HostDrySignal playing_dry_signal(const HostFilter& filter,
                                 const std::optional<HostLayout>& host) noexcept {
    // PLUG-84 (jrp, 6 December 2026): a kept filter that does not suit the
    // host has none, whatever the counts, as after a failed load. DIAG-34:
    // not while it is waiting() and the host is hidden from the rule
    // (host_status(), host_report()), which judge no start that may have
    // been at a placeholder rate (PLUG-27); the log, given the host, still
    // says what that start found.
    if (filter.kept_unsuited() && (host || !filter.waiting()))
        return HostDrySignal::mismatch;
    const auto& f = filter.failure();
    const auto& c = filter.filter();
    const bool silent = f && f->silent;
    // No filter plays: with the host known, its counts decide first. jrp, 7
    // November 2026: none after a failed load, as nothing shows that the
    // filter that failed was not a crossover, also with one output (his
    // answer of 19:42). A filter that could not be started has no processor
    // at all. An empty instance passes its input.
    if (host && (!c || silent) && host->inputs != host->outputs)
        return HostDrySignal::host_counts;
    if (!c)
        return filter.failed() || silent ? HostDrySignal::failed_load : HostDrySignal::present;
    // A filter's own counts and routes (PLUG-23, PLUG-130), the one that
    // plays or is kept. EDGE-1: before the host is known no entry of a list
    // is chosen, so a dry signal unless no entry can give one.
    const auto& list = filter.list();
    if (list && !host ? filter.any_entry_dry() : filter.filter_dry())
        return HostDrySignal::present;
    const auto differ = [](const Configuration& entry) {
        return entry.input_channels != entry.output_channels;
    };
    const bool counts_differ =
        list && !host
            ? std::ranges::all_of(*list, [&](const HostListEntry& e) { return differ(*e.filter); })
            : differ(*c);
    return counts_differ ? HostDrySignal::filter_counts : HostDrySignal::filter_routes;
}
} // namespace

HostDrySignal dry_signal_rule(const HostFilter& filter,
                              const std::optional<HostLayout>& host) noexcept {
    // EDGE-20: the choice matters only where there would be a dry signal, so
    // the reason a filter itself gives comes first.
    const auto rule = playing_dry_signal(filter, host);
    return rule == HostDrySignal::present && filter.outputs().never_unfiltered.value_or(false)
               ? HostDrySignal::chosen
               : rule;
}

const char* no_dry_reason(HostDrySignal rule) noexcept {
    switch (rule) {
    case HostDrySignal::present:
        return "";
    case HostDrySignal::filter_counts:
        return "the filter's inputs and outputs differ";
    case HostDrySignal::filter_routes:
        return "not every output is fed by its own input";
    case HostDrySignal::failed_load:
        return "a load failed and no filter is kept";
    case HostDrySignal::mismatch:
        return "the filter does not suit the host's audio settings";
    case HostDrySignal::host_counts:
        return "inputs and outputs differ";
    case HostDrySignal::chosen:
        return "you chose never to play unfiltered sound";
    }
    return "";
}

namespace {
HostStatus accepted_status(const HostFilter& filter, bool host_known, bool bypassed) noexcept {
    if (filter.faults().any() && !filter.failed())
        return HostStatus::fault;
    if (bypassed && filter.filter())
        return HostStatus::bypassed;
    if (filter.filter())
        return host_known ? HostStatus::active : HostStatus::unchecked;
    if (filter.failed())
        return HostStatus::load_failed;
    return HostStatus::no_filter;
}

// DIAG-40: Active becomes Silent when the filter's outputs are silent
// (every tap zero or too small, or no gain in the Gain mode) and Mix lets
// no dry signal through under `host`, which is nullopt while not judged.
HostStatus silent_or(HostStatus status, const HostFilter& filter,
                     const std::optional<HostLayout>& host, const HostSettings& settings) noexcept {
    if (status != HostStatus::active || !filter.filter())
        return status;
    const bool silent_filter =
        filter.filter_plays_silence() || !applied_gain_db(settings, filter.gains());
    const bool dry_heard =
        dry_signal_rule(filter, host) == HostDrySignal::present && clamp_mix(settings.mix) < 1;
    return silent_filter && !dry_heard ? HostStatus::silent : status;
}
} // namespace

HostStatus detail::playback_status(const HostFilter& filter, const std::optional<HostLayout>& known,
                                   const HostSettings& settings, bool bypassed) noexcept {
    // DIAG-28: a filter kept only because the host's one start was a
    // placeholder (PLUG-27: Audacity's 44.1 kHz) is not judged yet, as
    // host_status_value() does not judge it.
    if (filter.kept_unsuited())
        return filter.waiting() ? HostStatus::unchecked : HostStatus::mismatch;
    if (filter.filter() && !filter.plays_suiting())
        return HostStatus::load_failed;
    const auto host = filter.waiting() ? std::optional<HostLayout>() : known;
    return silent_or(accepted_status(filter, host.has_value(), bypassed), filter, host, settings);
}

HostStatus host_status_value(const HostFilter& filter, bool host_known, bool bypassed) noexcept {
    if (filter.shown_failure())
        return filter.waits_for_settings() ? HostStatus::mismatch : HostStatus::load_failed;
    return accepted_status(filter, host_known && !filter.waiting(), bypassed);
}

namespace {
// During a blind comparison: no mismatch or silence of one side alone.
HostStatus blind_status(const HostFilter& filter, bool host_known, bool bypassed) noexcept {
    if (!blind_stopped(filter).empty())
        return !filter.partner_unsuited().empty() || filter.kept_unsuited()
                   ? HostStatus::mismatch
                   : HostStatus::load_failed;
    const auto status = host_status_value(filter, host_known, bypassed);
    return status == HostStatus::mismatch ? HostStatus::active : status;
}
std::string blind_status_text(const HostFilter& filter, HostStatus status) {
    if (const auto stopped = blind_stopped(filter); !stopped.empty())
        return "Blind comparison: " + stopped.problem + ". " + stopped.fix;
    switch (status) {
    case HostStatus::fault:
        return "Blind comparison: audio fault: " + short_fault(filter.faults());
    case HostStatus::bypassed:
        return "Blind comparison: Bypass is on.";
    case HostStatus::unchecked:
        return "Blind comparison: waiting for audio settings from the host.";
    default: { // A file refused meanwhile leaves both playing.
        std::string text = filter.slot().letter == filter.blind()->letters[0]
                               ? "Blind comparison: 1 plays."
                               : "Blind comparison: 2 plays.";
        if (status == HostStatus::load_failed)
            text += " A file could not be loaded: click Reveal to see why.";
        return text;
    }
    }
}
} // namespace

HostStatus host_status_value(const HostFilter& filter, const std::optional<HostLayout>& known,
                             const HostSettings& settings, bool bypassed) noexcept {
    // PLUG-27: a chosen filter awaiting validation is not judged against a
    // start that may have been at a placeholder rate.
    const auto host = filter.waiting() ? std::optional<HostLayout>() : known;
    if (filter.blind()) // EDGE-4: the same whichever plays.
        return blind_status(filter, host.has_value(), bypassed);
    return silent_or(host_status_value(filter, host.has_value(), bypassed), filter, host, settings);
}

HostStatusLine host_status(const HostFilter& filter, const std::optional<HostLayout>& known,
                           bool log_written, const HostSettings& settings, bool bypassed,
                           bool chooses_files, std::optional<std::size_t> latency_in_use) {
    // PLUG-27: a chosen filter awaiting validation is not judged against a
    // start that may have been at a placeholder rate.
    const auto host = filter.waiting() ? std::optional<HostLayout>() : known;
    const char* details =
        log_written ? " Details in the Convolver log." : " The log could not be written.";
    HostStatusLine line;
    if (filter.blind()) { // EDGE-4
        line.status = host_status_value(filter, known, settings, bypassed);
        line.text = blind_status_text(filter, line.status);
        if (line.status == HostStatus::fault)
            line.text += details;
        return line;
    }
    // DIAG-34: the Gain mode's figure, which a long line gives up before a
    // notice that the filter plays as silence (below).
    std::string gain_part;
    // PLUG-10: Mix lets the dry input through only with equal counts, which
    // are known once the host has started the instance (PLUG-23, PLUG-130:
    // the filter's own counts and routes while it plays). A failed load with no filter
    // kept never has one, whatever the host (jrp, 7 November 2026). Before
    // the host is known, the rule says only that (dry_signal_rule()).
    const auto dry_rule = dry_signal_rule(filter, host);
    const bool dry_known = host && dry_rule == HostDrySignal::present;
    const auto& failure = filter.shown_failure();
    // Which status, in the one order host_status_value() gives; then its words.
    line.status = host_status_value(filter, host, settings, bypassed);
    const auto& f = failure;
    switch (line.status) {
    case HostStatus::load_failed:
        if (!f) {
            // A failed load: no filter is kept, so no dry signal plays either.
            line.text = "Silent: an earlier load failed." + std::string(details);
            break;
        }
        // Silent whatever Mix: no failure that leaves no filter playing has a
        // dry signal (dry_signal_rule()).
        line.text = (f->silent ? "Silent: " : "Load failed, previous filter kept: ") +
                    short_reason(*f, host) + details;
        break;
    case HostStatus::fault:
        line.text = "Audio fault: " + short_fault(filter.faults()) + details;
        break;
    case HostStatus::bypassed: {
        // As HostProcessor bypasses: the delayed input on each output when
        // there is a dry signal, otherwise silence (dry_signal_rule).
        line.text = !host ? "Bypassed: no filter is applied."
                    : dry_rule == HostDrySignal::present
                        ? "Bypassed: the input plays unfiltered."
                        : std::string("Bypassed: silent, as ") + no_dry_reason(dry_rule) + ".";
        break;
    }
    case HostStatus::active:
    case HostStatus::silent: // DIAG-40: the same words, which say why.
    case HostStatus::unchecked:
    case HostStatus::mismatch: {
        const auto& c = filter.filter();
        if (!host && filter.awaiting()) { // PLUG-27, jrp's words (20 November 2026).
            line.text = "Filter selected. Waiting for the host's audio settings.";
            break;
        }
        // EDGE-1: a list's entry is chosen at each start, so none is named
        // before the host's settings are known.
        if (!host && filter.list()) {
            line.text = "Configuration list loaded (" + std::to_string(filter.list()->size()) +
                        " entries); waiting for audio settings from the host to choose one.";
            break;
        }
        if (filter.waits_for_settings() && f) {
            // PLUG-44 (jrp, 21 November 2026): what plays first, then what
            // the kept filter waits for. PLUG-84 (jrp, 6 December 2026):
            // silence, also with bypass on, which the line says so that
            // the user does not look for a fault in bypass.
            line.text = (!host      ? std::string("Filter kept, waiting for ")
                         : bypassed ? std::string("Silent, bypass too, waiting for ")
                                    : std::string("Silent, waiting for ")) +
                        waited_for(filter, *f, host) + details;
            break;
        }
        const auto ignored = host ? ignored_inputs(*c, *host, "-") : std::string();
        // EDGE-3: a default routing is named where it plays.
        const auto routing = !host ? std::string()
                             : plays_on_each_channel(*c, *host)
                                 ? "; on each of " + std::to_string(host->inputs) + " channels"
                             : true_stereo_routing(*c) ? std::string("; true stereo")
                                                       : std::string();
        line.text = "Filter loaded: " + std::to_string(c->sample_rate) + " Hz, " +
                    ports(c->input_channels, c->output_channels) + routing +
                    (!host             ? "; waiting for audio settings from the host."
                     : ignored.empty() ? "."
                                       : "; plug-in " + ignored + " ignored.");
        const bool mix_dry_only = dry_known && clamp_mix(settings.mix) == 0;
        // DIAG-10: what the window's Gain mode note says, in short, before
        // the notes below; a line too long for the 127-character limit drops
        // it before it cuts a notice (DIAG-34).
        // Without a gain the filter is silent, but Mix's dry share still
        // plays where there is one (PLUG-36's rule for "Silent: ").
        // DIAG-42: "gain", not "figure", as the window says (DIAG-39).
        if (!applied_gain_db(settings, filter.gains())) {
            if (!mix_dry_only)
                line.text +=
                    dry_known && clamp_mix(settings.mix) < 1
                        ? " The Gain mode has no gain for this filter: only the dry signal plays."
                        : " Silent: the Gain mode has no gain for this filter.";
        } else if (settings.gain_mode != GainMode::set && !mix_dry_only) {
            // PLUG-44: the figure the Gain mode plays, which hosts without
            // Convolver's window cannot show beside the Gain setting.
            gain_part =
                played_gain_words(settings.gain_mode, *applied_gain_db(settings, filter.gains()));
            line.text += gain_part;
        }
        if (filter.refused_slot())
            line.text += " " + slot_refusal(filter) + ".";
        if (host && !filter.notice().empty())
            // A silent filter's notice outranks a speaker notice. No input
            // reaches its outputs, so it has no dry signal either (PLUG-130).
            line.text += std::string(filter.filter_plays_silence() ? " The filter plays as silence"
                                                                   : " Speaker labels differ") +
                         (log_written ? "; see the Convolver log." : ".");
        if (mix_dry_only)
            line.text += " Mix 0%: only the dry signal plays.";
        break;
    }
    case HostStatus::no_filter: {
        const std::string load = chooses_files ? " Choose a filter or load a Convolver preset."
                                               : " Load a Convolver preset.";
        if (!host)
            line.text = "No filter loaded." + load;
        else if (!dry_known)
            line.text =
                std::string("No filter: silent, as ") + no_dry_reason(dry_rule) + "." + load;
        else if (bypassed)
            line.text = "No filter. Bypass is on: audio passes unchanged." + load;
        else if (const auto sound = unfiltered_sound(settings); !sound.unchanged)
            line.text = "No filter: audio passes at " + sound.level + " (Gain and Mix)." + load;
        else
            line.text = "No filter: audio passes unchanged." + load;
        break;
    }
    }
    // DIAG-10: a Latency chosen but not in use yet, after anything that needs
    // attention (a failure or a fault says more than this).
    // DIAG-34: only where it fits, as the Latency row says it too, so it
    // never cuts what comes before it.
    if (latency_in_use && *latency_in_use != settings.latency &&
        line.status != HostStatus::load_failed && line.status != HostStatus::fault &&
        !filter.waits_for_settings()) {
        const auto latency =
            " Latency " + std::to_string(settings.latency) + " frames not in use yet.";
        if (line.text.size() + latency.size() <= max_status_text)
            line.text += latency;
    }
    // DIAG-26: too long, the log's pointer goes first, so the reason stays
    // whole where it can.
    if (const std::string_view pointer = details;
        line.text.size() > max_status_text && line.text.ends_with(pointer))
        line.text.resize(line.text.size() - pointer.size());
    // DIAG-34: then a notice's pointer to the log, then the Gain mode's
    // figure, so that "The filter plays as silence" stays whole.
    if (const std::string_view see = "; see the Convolver log."; line.text.size() > max_status_text)
        if (const auto at = line.text.find(see); at != std::string::npos)
            line.text.replace(at, see.size(), ".");
    if (line.text.size() > max_status_text && !gain_part.empty())
        if (const auto at = line.text.find(gain_part); at != std::string::npos)
            line.text.erase(at, gain_part.size());
    if (line.text.size() > max_status_text) {
        // DIAG-26: cut at a word, and say that it is cut; the window and the
        // log give the whole of it.
        auto end = line.text.rfind(' ', max_status_text - 3);
        if (end == std::string::npos || end == 0)
            end = max_status_text - 3;
        while (end > 0 && (line.text[end - 1] == ',' || line.text[end - 1] == ';' ||
                           line.text[end - 1] == ':' || line.text[end - 1] == '.' ||
                           line.text[end - 1] == ' '))
            --end;
        line.text.resize(end);
        line.text += "...";
    }
    return line;
}

} // namespace convolver
