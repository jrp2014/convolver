// SPDX-License-Identifier: GPL-2.0-or-later
#include "convolver/host.hpp"
#include "advice.hpp"
#include "attenuation.hpp"
#include "convolver_identities.hpp"
#include "decimal_text.hpp"
#include "figure_cache.hpp"
#include "host_common.hpp"
#include "host_log.hpp"
#include "list_selection.hpp"
#include "true_stereo.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace convolver {
using detail::clamp_gain_db;
using detail::clamp_mix;
using detail::gain_from_db;
using detail::own_dry;
namespace {
std::string count(std::size_t n, const char* noun) {
    return std::to_string(n) + " " + noun + (n == 1 ? "" : "s");
}
std::string counts(std::size_t inputs, std::size_t outputs) {
    return count(inputs, "input") + " and " + count(outputs, "output");
}
using detail::Advice;
using detail::advice_text;
// EDGE-3: what plays on `host`: the accepted filter itself, shared; one with
// one input and one output on each of the host's channels, laid out only
// when a processor is built from it, so a filter that plays on with its
// history is never copied (PLUG-57).
HostPlayback played_on(std::shared_ptr<const Configuration> c, const HostLayout& host);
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
            return Mismatch{
                HostFailureKind::sample_rate,
                {filter + " is for " + made + ", and the host runs at " + runs,
                 "Convolver never resamples, and filters are made for a whole number of hertz, "
                 "so none plays at the host's rate.",
                 "Set the host's project or audio device to " + made + ". " +
                     std::string(detail::host_playback_rate_fix),
                 {}}};
        return Mismatch{
            HostFailureKind::sample_rate,
            {filter + " is for " + made + ", and the host runs at " + runs,
             "Convolver never resamples, so a filter plays only at the rate it was made for.",
             "Load a filter made for " + runs + ", or set the host's project or audio device to " +
                 made + ". " + std::string(detail::host_playback_rate_fix),
             {}}};
    }
    // PLUG-23: more inputs than the filter's are fine (it reads the first
    // ones); fewer are not, and the outputs must match. EDGE-3: a filter with
    // one input and one output plays on each channel.
    if (!detail::channels_fit(c.input_channels, c.output_channels, host)) {
        const auto made = counts(c.input_channels, c.output_channels),
                   given = counts(host.inputs, host.outputs);
        Advice a{filter + " has " + made + ", and the host gives the plug-in " + given,
                 "A filter plays only with the outputs it was made for, and with at least its "
                 "inputs: it reads the first ones and ignores any others.",
                 "Give the plug-in " + made +
                     " in the host's track or routing settings, or load a filter made for " +
                     given + ".",
                 {}};
        // GarageBand runs effects with one channel on a mono track (jrp's
        // first GarageBand run, 25 October 2026). Only a stereo filter is
        // fixed by a stereo track.
        if (host.inputs == 1 && host.outputs == 1 && c.input_channels == 2 &&
            c.output_channels == 2)
            a.note = "Hosts run an effect with one channel on a mono track (GarageBand does): "
                     "put Convolver on a stereo track instead.";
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
// A filter Convolver keeps although it does not suit the host: silence,
// and why it cannot play. The same record whether a load keeps it
// (keep_until_suited, or keep_unless_one_plays with nothing suiting
// playing: PLUG-42) or a start finds it (HostFilter::activation());
// each caller decides what happens next (DIAG-13).
HostFailure unsuited_failure(Mismatch&& m, const HostRequest& request, const Configuration& c) {
    HostFailure f;
    f.kind = m.kind;
    f.request = request;
    f.sample_rate = c.sample_rate;
    f.inputs = c.input_channels;
    f.outputs = c.output_channels;
    f.silent = true;
    f.message = std::move(m.why);
    return f;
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
    // decoded) is never laid out by a default routing.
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
    const auto at_rate = std::find_if(list.begin(), list.end(), [&](const HostListEntry& e) {
        return host.fractional_rate == 0 && e.filter->sample_rate == host.sample_rate;
    });
    const auto fits = std::find_if(list.begin(), list.end(), [&](const HostListEntry& e) {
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
        "no entry in the list fits " + runs + " with " + counts(host.inputs, host.outputs),
        std::string("Convolver chooses a list's entry for the host's sample rate and channel "
                    "counts at each start, and never resamples") +
            (host.fractional_rate != 0
                 ? "; filters are made for a whole number of hertz, so none plays at the "
                   "host's rate"
                 : "") +
            ". The list keeps " + kept + ".",
        std::move(fix),
        {}};
    return {{at_rate != list.end() ? HostFailureKind::channels : HostFailureKind::sample_rate,
             std::move(why)},
            static_cast<std::size_t>(suggested - list.begin())};
}
HostFailure list_unsuited_failure(ListMismatch&& m, const HostRequest& request,
                                  const HostList& list) {
    auto f = unsuited_failure(std::move(m.mismatch), request, *list[m.suggested].filter);
    f.list = true;
    return f;
}
// WAV channel-mask bits 0 to 17, the speakers every format shares.
constexpr std::uint32_t shared_speakers = (1U << identity::speakers.size()) - 1;
static_assert(identity::speakers.size() == 18);
static_assert(identity::max_channels == host_list_channels);
// A mask names speakers when it gives one known speaker per channel. One
// channel is never compared: a mono filter suits any single speaker.
bool names_speakers(std::uint32_t mask, std::size_t channels) {
    return channels > 1 && mask && !(mask & ~shared_speakers) &&
           static_cast<std::size_t>(std::popcount(mask)) == channels;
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
std::string speaker_list(std::uint32_t mask) {
    std::string names;
    for (std::size_t bit = 0; bit < identity::speakers.size(); ++bit)
        if (mask & (1U << bit)) {
            if (!names.empty())
                names += ' ';
            names += identity::speakers[bit].wav;
        }
    return names;
}
// The speaker of each channel, in bus order (bit order).
std::vector<std::size_t> speaker_bits(std::uint32_t mask) {
    std::vector<std::size_t> bits;
    for (std::size_t bit = 0; bit < identity::speakers.size(); ++bit)
        if (mask & (1U << bit))
            bits.push_back(bit);
    return bits;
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
    static constexpr char digits[] = "0123456789ABCDEF";
    std::string text;
    do {
        text.insert(text.begin(), digits[n % 16]);
        n /= 16;
    } while (n);
    return "0x" + text;
}
} // namespace

Advice preparation_message(const std::string& what) {
    return {"the filter could not be prepared" + (what.empty() ? std::string() : ": " + what),
            "Memory may have run out, or the filter is too long for this computer.",
            "Close other projects or programs, then load the filter again; a shorter filter needs "
            "less memory. If it keeps failing, copy the diagnostics and report it.",
            {}};
}

// Built when the library loads, not at its first use: a failure recorded
// without a message is explained when memory has run out, so a function's
// static built then fails with it. With MSVC, the next explanation then
// waited for ever, under the VST3 processor's lock, as if the static were
// still being built (VST3-20, `vst3.lifecycle` restore_short_of_memory).
const Advice unrecorded_failure{
    "the load failed, and memory ran out before Convolver could record why",
    "Memory had run out.",
    "Close other projects or programs, then load the filter again.",
    {}};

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
        "the filter's speaker labels differ from the host's output bus",
        "The filter's outputs are labelled for the speakers " + speaker_list(filter) +
            " (channel mask " + hex(filter) + " in its .cfg), and the host's output bus carries " +
            speaker_list(bus) + ". Convolver sends output channels to the bus in order, so " +
            differences + ".",
        "If the outputs feed speakers, set the host's track or bus to " + speaker_list(filter) +
            ". If they are not speakers (crossover bands, for example), set the channel mask at "
            "the end of the .cfg's first line to 0, then load the .cfg again (or make the preset "
            "again from it) and save the project.",
        "The filter plays as loaded either way."};
}

Advice filter_notice(const Configuration& c, const HostLayout& host, bool plays_silence) {
    if (plays_silence)
        return Advice{"the filter plays as silence: every tap of its IRs is zero or below the "
                      "smallest normal float (about 1.2e-38)",
                      "Taps below that play as zero, so the filter's outputs are silent.",
                      "Check that the right IR files are named, and how they were exported or "
                      "scaled.",
                      {}};
    return speaker_notice(c, host);
}

void set_host_rate(HostLayout& host, double hertz) noexcept {
    const double whole = std::round(hertz);
    if (std::abs(hertz - whole) <= 1e-12 * hertz) {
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
std::optional<double> figure_db(double peak) {
    const double db = peak > 0 ? -20 * std::log10(peak) : 0.0;
    if (!std::isfinite(db) || !std::isfinite(static_cast<float>(std::pow(10.0, db / 20))))
        return std::nullopt;
    return db;
}
// The noise estimate's figure, or absent with estimate_failed set when the
// noise peaks beyond the largest float; FFT-5: only a filter whose bound
// does too, so it has no figure at all.
// PERF-27: with the bound HostFilter found, so it is not computed again.
void find_estimate(FilterGains& g, const Configuration& c, double worst_peak,
                   const std::atomic<bool>* stop = nullptr) {
    try {
        g.estimate_db =
            figure_db(detail::estimate_attenuation(c, worst_peak, 0, 10, stop).noise_peak);
        g.estimate_failed = !g.estimate_db;
    } catch (const std::overflow_error&) {
        g.estimate_db.reset();
        g.estimate_failed = true;
    }
}
// filter_gains() with the bound and the noise gain already found (HostFilter
// has them).
FilterGains gains_for(const Configuration& c, double worst_peak, double noise_gain, bool estimate) {
    FilterGains g;
    g.bound_far_above_music = bound_far_above_music(worst_peak, noise_gain);
    // As the CLI's no-clip refuses a bound beyond the largest float.
    g.no_clipping_db =
        worst_peak <= std::numeric_limits<float>::max() ? figure_db(worst_peak) : std::nullopt;
    g.estimate_db.reset();
    if (estimate)
        find_estimate(g, c, worst_peak);
    return g;
}
} // namespace

bool bound_far_above_music(double peak, double noise) noexcept {
    constexpr double far_above = 21;
    return noise > 0 && peak > 0 && 20 * std::log10(peak / noise) > far_above;
}

FilterGains filter_gains(const Configuration& c, bool estimate) {
    validate_configuration(c);
    const auto sums = detail::kernel_sums(c);
    return gains_for(c, sums.peak, sums.noise_gain, estimate);
}

void HostFilter::AcceptedFilter::find_figures(std::size_t nonfinite_path, bool estimating,
                                              bool search) {
    // PERF-47: a filter accepted before in this process has its figures
    // already, the estimate too once any instance found it.
    if (const auto cached = detail::cached_figures({identity, keyed})) {
        peak = cached->peak;
        noise = cached->noise;
        tail = cached->tail;
        silent = cached->silent;
        gains = cached->gains;
        if (!estimating) {
            // As found without the estimate, which waits until Estimated
            // needs it (and is then taken from the cache).
            gains.estimate_db.reset();
            gains.estimate_failed = false;
        } else if (!cached->estimated) {
            find_estimate(gains, search);
        }
        return;
    }
    // PERF-27: the peak and noise gain from one pass over the kernels.
    const auto sums = detail::kernel_sums(*filter);
    peak = sums.peak;
    noise = sums.noise_gain;
    // Validates the filter, which throws for one HostFilter must refuse.
    tail = detail::configuration_tail_frames(*filter, nonfinite_path);
    gains = gains_for(*filter, peak, noise, false);
    silent = detail::plays_silence(*filter); // PLUG-69: once per accepted filter.
    detail::cache_figures({identity, keyed}, {peak, noise, tail, silent, gains, false});
    if (estimating && search)
        find_estimate(gains);
}

bool HostFilter::AcceptedFilter::find_estimate(FilterGains& into, bool search) const {
    // PERF-47: another instance, or an earlier load, may have found it.
    if (const auto cached = detail::cached_figures({identity, keyed});
        cached && cached->estimated) {
        into.estimate_db = cached->gains.estimate_db;
        into.estimate_failed = cached->gains.estimate_failed;
        return true;
    }
    if (!search)
        return false;
    convolver::find_estimate(into, *filter, peak);
    detail::count_estimate();
    detail::cache_figures({identity, keyed}, {peak, noise, tail, silent, into, true});
    return true;
}

HostEstimateFound detail::search_estimate(const HostEstimateSearch& s,
                                          const std::atomic<bool>* stop, SlotWhileWaiting* slot) {
    HostEstimateFound found{s.identity, s.keyed, std::nullopt, false};
    // Another instance's search for the same filter may be finding it.
    const FilterKey key{s.identity, s.keyed};
    FilterGains cached;
    const auto claim = claim_estimate(key, stop, cached, slot);
    if (claim == EstimateClaim::cached) {
        found.estimate_db = cached.estimate_db;
        found.estimate_failed = cached.estimate_failed;
        return found;
    }
    struct Release {
        const FilterKey& key;
        bool claimed;
        ~Release() {
            if (claimed)
                release_estimate(key);
        }
    } release{key, claim == EstimateClaim::claimed};
    auto gains = s.gains;
    convolver::find_estimate(gains, *s.filter, s.peak, stop);
    count_estimate();
    cache_figures(key, {s.peak, s.noise, s.tail, s.silent, gains, true});
    found.estimate_db = gains.estimate_db;
    found.estimate_failed = gains.estimate_failed;
    return found;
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
    const bool dry = own_dry(*c);
    return {std::move(c), dry, {}};
}

HostPlayback filter_playback(Configuration c) {
    return filter_playback(std::make_shared<const Configuration>(std::move(c)));
}

namespace {
HostPlayback played_on(std::shared_ptr<const Configuration> c, const HostLayout& host) {
    auto playback = filter_playback(std::move(c));
    if (plays_on_each_channel(*playback.filter, host))
        playback.each_channel = host.inputs;
    return playback;
}
} // namespace

HostPlayback unfiltered_playback(const HostLayout& host, bool failed, bool dry) {
    return {std::make_shared<const Configuration>(unfiltered_configuration(host, failed)),
            dry && host.inputs == host.outputs,
            {}};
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

std::uint64_t list_identity(const HostList& list) noexcept {
    // FNV-1a over each entry's own fields and its filter's identity.
    std::uint64_t h = 1469598103934665603ULL;
    const auto mix = [&](std::uint64_t v) {
        for (int i = 0; i < 8; ++i) {
            h ^= (v >> (8 * i)) & 0xff;
            h *= 1099511628211ULL;
        }
    };
    for (const auto& e : list) {
        mix(e.position);
        mix((e.sound_file ? 1U : 0U) | (e.ambisonic ? 2U : 0U));
        for (const auto ch : e.label)
            mix(static_cast<unsigned char>(ch));
        mix(e.label.size());
        mix(e.filter ? configuration_identity(*e.filter) : 0);
    }
    return h;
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

std::string HostFilter::error() const {
    const auto& f = failure();
    return f ? advice_text(f->message) : std::string();
}

std::string filter_file_name(const HostRequest& r) {
    if (r.source == HostFilterSource::file && !r.path.empty())
        return r.preset.empty() ? detail::utf8_string(detail::utf8_path(r.path).filename())
                                : r.name;
    return r.source == HostFilterSource::state ? r.name : std::string();
}

void HostFilter::offer_name(std::string name, std::uint64_t identity) {
    touch();
    OfferedName next{std::move(name), identity};
    // State of this filter is playing without a name: it takes this one.
    std::string shown;
    const bool names_playing = current_.filter && identity == saved_identity() &&
                               accepted_.source == HostFilterSource::state;
    if (names_playing)
        shown = next.name;
    offered_name_ = std::move(next);
    if (names_playing)
        accepted_.name = std::move(shown);
}

HostStateView HostFilter::saved_view() const noexcept {
    // PLUG-53: the preset name only with a filter (version 5 when named).
    // A failed load reopens silent (state version 2). EDGE-1: a list kept
    // whole is saved in place of the entry that plays (version 6).
    return {list_ ? nullptr : current_.filter.get(),
            false,
            failed(),
            std::nullopt,
            current_.filter ? std::string_view(accepted_.preset) : std::string_view(),
            list_.get()};
}
HostSnapshot HostFilter::snapshot() const {
    const auto saved = saved_view();
    HostSnapshot snapshot;
    if (list_)
        snapshot.list = list_;
    else
        snapshot.configuration = current_.filter;
    snapshot.preset_name = saved.preset_name;
    snapshot.failed = saved.failed;
    return snapshot;
}

HostFilter::AcceptedFilter HostFilter::figures_for(std::shared_ptr<const Configuration> filter,
                                                   bool estimating) const {
    std::size_t nonfinite_path = 0;
    const auto key = detail::filter_key(*filter, &nonfinite_path);
    const auto same = [&](const AcceptedFilter& held) {
        return held.filter && held.identity == key.identity &&
               (held.filter == filter || same_configuration(*held.filter, *filter));
    };
    const AcceptedFilter* held = same(current_) ? &current_ : nullptr;
    for (const auto& e : entries_)
        for (const auto* f : {&e.as_read, &e.true_stereo})
            if (!held && same(*f))
                held = f;
    if (held) {
        auto accepted = *held;
        if (estimating && !accepted.gains.estimate_db && !accepted.gains.estimate_failed)
            accepted.find_estimate(accepted.gains, !later_);
        return accepted;
    }
    AcceptedFilter accepted;
    accepted.filter = std::move(filter);
    accepted.identity = key.identity;
    accepted.keyed = key.keyed;
    accepted.find_figures(nonfinite_path, estimating, !later_);
    return accepted;
}

void HostFilter::remember_gains() noexcept {
    for (auto& e : entries_)
        for (auto* f : {&e.as_read, &e.true_stereo})
            if (f->filter && f->identity == current_.identity && f->filter == current_.filter)
                f->gains = current_.gains;
}

HostRequest HostFilter::numbered(HostRequest request) {
    request.number = request.number ? request.number : requests_ + 1;
    requests_ = std::max(requests_, request.number);
    return request;
}

void HostFilter::fail_request(HostProcessor* playing) noexcept {
    touch();
    if (state_.holds() != State::Holds::filter) {
        state_.fail_request();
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
    if (!state_.awaiting())
        return;
    touch();
    state_.confirm();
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
                                            const Configuration* carried) noexcept {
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
    f.silent = !current_.filter;
    return f;
}

void HostFilter::record(HostFailureKind kind, Advice why, const HostRequest& request,
                        const Configuration* carried) {
    auto& f = record_unexplained(kind, request, carried);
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
    fresh.processing_failure = since(now.processing_failure, before.processing_failure);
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
                        const Configuration* carried) {
    record(kind, std::move(why), request, carried);
    throw detail::AdvisedError<Refused>(load_failure_->message);
}

HostChange HostFilter::load(HostState state, const std::optional<HostLayout>& host,
                            const std::function<void(const HostPlayback&)>& install,
                            HostRequest request, HostProcessor* counting, HostLoadCheck check) {
    touch();
    // PLUG-42: a filter that does not suit a host that may start the plug-in
    // with another configuration later is refused only where that keeps
    // something playing: an accepted filter that suits the host (no failure
    // found at activation). refuse_mismatch (LV2, whose layout never
    // changes) refuses always.
    const bool keep_mismatch = check == HostLoadCheck::keep_until_suited ||
                               (check == HostLoadCheck::keep_unless_one_plays && !plays_suiting());
    request = numbered(std::move(request));
    auto& next = state.configuration;
    const auto* list = state.list.get(); // EDGE-1: never with `next`.
    // PLUG-39: what the request changes besides the filter, decided here once
    // for every format (the scope table). Its own settings apply, and their
    // Gain mode decides whether this load finds the estimate; restored state
    // brings its bypass, a chosen file none.
    HostChange change;
    change.settings = state.settings;
    if (request.kind != HostRequestKind::chosen_file)
        change.bypass = state.bypass;
    const bool estimating =
        state.settings ? state.settings->gain_mode == GainMode::estimate : estimating_;
    const Configuration* carried = next ? &*next : nullptr;
    // Everything that is kept is built before `install` publishes anything, so
    // that running out of memory rejects the request with the previous state
    // whole, and nothing after publication can throw: what plays and what is
    // saved never part (jrp's review of 0.4.30). Without the host's
    // configuration, activation checks the speakers.
    Advice notice;
    bool suits = false; // A filter that suits the host, which gets a notice.
    std::optional<HostFailure> saved_failure, kept_failure;
    std::uint64_t identity = 0;
    detail::FilterKey key;
    std::size_t nonfinite_path = 0; // PERF-61: from filter_key(), for find_figures().
    std::optional<OfferedName> offered;
    AcceptedFilter accepted;          // What the commit keeps: empty for no filter.
    std::vector<ListFilters> entries; // EDGE-1: for each entry of `list`.
    std::optional<ListPick> picked;   // The entry for `host`, when one fits.
    std::size_t entry = 0;            // The entry `accepted` is.
    std::uint64_t listed = 0;         // list_identity() of `list`.
    try {
        if ((state.failed && (next || list)) || (next && list))
            refuse(HostFailureKind::state_unreadable,
                   {"the saved project or preset is inconsistent: it records a failed load and "
                    "also holds a filter",
                    "The project or preset is damaged, or was not saved by Convolver.",
                    "Load the filter again, then save the project.",
                    {}},
                   request, carried);
        if (next && (!next->input_channels || !next->output_channels ||
                     next->input_channels > max_channels_ || next->output_channels > max_channels_))
            refuse(HostFailureKind::channels,
                   {"the filter has " + counts(next->input_channels, next->output_channels) +
                        ", which this plug-in cannot take",
                    "This plug-in takes 1 to " + std::to_string(max_channels_) +
                        " channels on each side.",
                    "Load a filter with 1 to " + std::to_string(max_channels_) +
                        " inputs and outputs, or render with the command-line tool, convolver, "
                        "which takes more.",
                    {}},
                   request, carried);
        if (list)
            for (const auto& e : *list)
                if (!e.filter->input_channels || !e.filter->output_channels ||
                    e.filter->input_channels > max_channels_ ||
                    e.filter->output_channels > max_channels_)
                    refuse(HostFailureKind::channels,
                           {"the list's entry " + entry_text(e) +
                                " has more channels than this "
                                "plug-in takes",
                            "This plug-in takes 1 to " + std::to_string(max_channels_) +
                                " channels on each side.",
                            "Choose the list again in a plug-in format that takes more channels, "
                            "or remove the entry from the list.",
                            {}},
                           request, nullptr);
        // PLUG-12: what is accepted is saved, so a filter the saved state
        // cannot hold is refused here, before it plays.
        if (next || list)
            if (auto why = host_state_size_error(state); !why.empty())
                refuse(HostFailureKind::too_large, std::move(why), request, carried);
        // PLUG-53: the preset's own name comes with its state, so a state
        // without one (a filter file chosen directly) clears the last name.
        // Only a name the state can save again is kept, so a name could
        // never make a later save fail.
        request.preset =
            storable_preset_name(state.preset_name) ? std::move(state.preset_name) : std::string();
        if (host && next) {
            // DIAG-26: a file chosen now is not a saved filter, whatever
            // the check.
            if (auto m = mismatch(*next, *host,
                                  check == HostLoadCheck::keep_until_suited &&
                                          request.kind != HostRequestKind::chosen_file
                                      ? "the saved filter"
                                      : "the filter")) {
                if (!keep_mismatch) {
                    // PLUG-42 (jrp, 21 November 2026): a refusal must be one
                    // the user can trust, so the refused filter is not held
                    // to replace the playing one at a later start.
                    if (check == HostLoadCheck::keep_unless_one_plays)
                        m->why.note += std::string(m->why.note.empty() ? "" : " ") +
                                       "The filter Convolver has now stays selected when the "
                                       "host restarts the plug-in, even with settings that suit "
                                       "this one: choose this one again after changing them.";
                    refuse(m->kind, std::move(m->why), request, carried);
                }
                // Kept, as activation() keeps a filter that does not suit.
                kept_failure = unsuited_failure(std::move(*m), request, *next);
            } else {
                suits = true; // Its notice follows its figures, below.
            }
        }
        // EDGE-1 (jrp, 6 December 2026): a list kept whole. Every entry's
        // figures are found now, for each way a start may play it, so that
        // a start only chooses; the entry for `host` is chosen as a start
        // chooses it, and a list with none for it is kept or refused as a
        // single filter that does not suit is.
        if (list) {
            entries.reserve(list->size());
            for (const auto& e : *list) {
                ListFilters f;
                f.as_read = figures_for(e.filter, estimating);
                const auto& c = *e.filter;
                if (e.sound_file && !e.ambisonic && c.input_channels == 4 && detail::read_as_is(c))
                    f.true_stereo = figures_for(
                        std::make_shared<const Configuration>(detail::as_true_stereo(c)),
                        estimating);
                entries.push_back(std::move(f));
            }
            listed = list_identity(*list);
            if (host)
                picked = pick_list(*list, *host);
            if (host && !picked) {
                auto m = list_mismatch(*list, *host);
                entry = m.suggested;
                if (!keep_mismatch) {
                    auto& why = m.mismatch.why;
                    if (check == HostLoadCheck::keep_unless_one_plays)
                        why.note = "The filter Convolver has now stays selected when the host "
                                   "restarts the plug-in, even with settings that suit this list: "
                                   "choose this one again after changing them.";
                    record(m.mismatch.kind, std::move(why), request, (*list)[entry].filter.get());
                    load_failure_->list = true;
                    throw detail::AdvisedError<Refused>(load_failure_->message);
                }
                kept_failure = list_unsuited_failure(std::move(m), request, *list);
            } else if (picked) {
                entry = picked->entry;
                suits = true;
            }
            const auto& f = entries[entry];
            accepted = picked && picked->true_stereo ? f.true_stereo : f.as_read;
            identity = listed;
        }
        // PLUG-39: whether the request holds the accepted filter, equal in
        // every stored value, not by name or identity alone (PLUG-38). Decided
        // once, before any analysis: the peak and gains depend on the filter
        // alone, so the accepted filter's figures stand, and only an estimate newly
        // needed is found. A restore that changes only the settings no longer
        // filters noise again for a long filter.
        bool same = list && current_.filter && accepted.filter == current_.filter;
        if (next) {
            key = detail::filter_key(*next, &nonfinite_path);
            identity = key.identity;
            same = current_.filter && identity == current_.identity &&
                   same_configuration(*current_.filter, *next);
        }
        // PLUG-39 step 4a (jrp, 20 November 2026): the accepted filter is
        // shared, immutable, by HostFilter, what it gives the processor and
        // any copy an adapter keeps for its diagnostics, so none of them
        // copies it. Built whole here, before anything is published; the
        // same filter keeps the one already shared.
        if (same) {
            accepted = current_;
        } else if (next) {
            accepted.filter = std::make_shared<const Configuration>(std::move(*next));
            accepted.identity = identity;
            accepted.keyed = key.keyed;
            carried = accepted.filter.get();
        }
        // PLUG-22, PLUG-39 step 4: a name shows only while its filter plays.
        // State that names nothing takes the name offered for its filter
        // (offer_name()), or keeps the one the same filter shows now; an
        // accepted file's own name is offered for the state saved from it.
        // EDGE-1: a list's name goes with the list, whichever entry plays.
        const bool same_saved = list ? list_ && listed == list_identity_ : same;
        if ((next || list) && request.source == HostFilterSource::state && request.name.empty()) {
            if (offered_name_ && offered_name_->identity == identity)
                request.name = offered_name_->name;
            else if (same_saved)
                request.name = filter_file_name(accepted_);
        }
        if ((next || list) && request.source == HostFilterSource::file)
            offered = OfferedName{filter_file_name(request), identity};
        // For the window's Worst-case peak; on the control side with the rest of
        // the preparation, so a report never has to compute it.
        if (same) {
            auto& gains = accepted.gains;
            if (estimating && !gains.estimate_db && !gains.estimate_failed)
                accepted.find_estimate(gains, !later_);
        } else if (accepted.filter && !list) {
            accepted.find_figures(nonfinite_path, estimating, !later_);
        }
        if (suits)
            notice = filter_notice(*accepted.filter, *host, accepted.silent);
        if (state.failed) {
            HostFailure f;
            f.kind = HostFailureKind::saved_failure;
            f.request = request;
            f.silent = true;
            // DIAG-26: what the user has, not the state's failed flag.
            f.message = {"no filter is stored in this project or preset, because a filter had "
                         "failed to load when it was saved",
                         "Convolver had no working filter when the project or preset was saved, "
                         "so there was none to keep with it.",
                         "Choose a filter made for the host's sample rate and channels, then save "
                         "the project or preset again.",
                         {}};
            saved_failure = std::move(f);
        }
        if (host && install) {
            // PLUG-84 (jrp, 6 December 2026): a kept filter that does not
            // suit plays silence, with no dry share and no bypass, as a
            // failed first load does.
            const auto unfiltered = kept_failure ? unfiltered_playback(*host, true, false)
                                    : accepted.filter
                                        ? HostPlayback{}
                                        : unfiltered_playback(*host, state.failed, !state.failed);
            // PLUG-42: what plays before a kept filter that does not suit
            // mutes at once, as for a failed first load, rather than for
            // the new playback's warm-up (the Latency); the silent playback
            // then takes over. Only a filter that suits the host, or an
            // empty instance's input, is heard there: a filter kept before,
            // or a failure, already plays silence.
            const bool heard_before = plays_suiting() || state_.holds() == State::Holds::nothing;
            const auto before = counting ? counting->publications() : 0;
            try {
                if (accepted.filter && !kept_failure) {
                    // Shared, not copied: a filter can be large.
                    auto playback = played_on(accepted.filter, *host);
                    playback.gains = accepted.gains;
                    // PLUG-38: the filter that plays now, unchanged, may play
                    // on with its history: one accepted, suiting the host
                    // (no failure found at activation keeps it silent), and
                    // equal in full, not by name or identity alone. A
                    // session the host is opening keeps nothing from before.
                    playback.playing =
                        same && plays_suiting() && request.kind != HostRequestKind::session;
                    install(playback);
                } else {
                    install(unfiltered);
                    if (kept_failure && heard_before && counting)
                        counting->silence(before);
                }
            } catch (const SupersededRequest&) {
                throw; // Abandoned: nothing recorded or changed.
            } catch (const std::exception& e) {
                refuse(HostFailureKind::preparation,
                       preparation_message(detail::advice_of(e).problem), request, carried);
            }
        }
    } catch (const Refused&) {
        throw; // Recorded above.
    } catch (const SupersededRequest&) {
        throw;
    } catch (...) {
        // Out of memory building a message, or a non-standard exception:
        // recorded first without a message, in case that fails too (ROBUST-7).
        // A record refuse() made for this request stands: only copying its
        // message into the exception, or its path, ran out.
        if (load_failure_ && load_failure_->request.number == request.number)
            throw;
        record_unexplained(HostFailureKind::preparation, request, carried);
        refuse(HostFailureKind::preparation, preparation_message({}), request, carried);
    }
    // The commit, which cannot throw.
    static_assert(std::is_nothrow_move_assignable_v<AcceptedFilter> &&
                  std::is_nothrow_move_assignable_v<HostRequest> &&
                  std::is_nothrow_move_assignable_v<std::optional<OfferedName>> &&
                  std::is_nothrow_move_assignable_v<std::optional<HostFailure>> &&
                  std::is_nothrow_move_assignable_v<Advice> &&
                  std::is_nothrow_move_assignable_v<std::vector<ListFilters>>);
    // PLUG-72: what is kept and how it plays, as one value; kept_failure is
    // built only from a filter.
    state_ = State(accepted.filter != nullptr, state.failed, kept_failure.has_value(),
                   request.kind == HostRequestKind::chosen_file &&
                       check == HostLoadCheck::keep_until_suited);
    current_ = std::move(accepted);
    list_ = std::move(state.list);
    entries_ = std::move(entries);
    entry_ = entry;
    entry_stereo_ = picked && picked->true_stereo;
    list_identity_ = listed;
    estimating_ = estimating;
    accepted_ = std::move(request);
    if (offered)
        offered_name_ = std::move(offered);
    load_failure_ = std::move(saved_failure);
    start_failure_ = std::move(kept_failure);
    notice_ = std::move(notice);
    // A new filter, or a new start for the same one: Fault clears. One
    // snapshot of the processor's counts is the baseline of both the audio
    // side's signal and faults(), so faults counted while the filter was
    // prepared are not shown against the new filter (jrp's review of 0.4.43).
    // The next observe() still logs them, as met around a filter change.
    faults_ = {};
    if (counting) {
        // Held first, so the audio side never shows Fault over a restored
        // load failure, even before the adapter updates its status.
        counting->hold_fault_signal(failure_shown());
        cleared_ = counting->clear_faults();
        changed_ = changed_ || since(cleared_, observed_).any();
    } else {
        cleared_ = observed_; // faults() counts on from what observe() last saw.
    }
    return change;
}

void HostFilter::reject(HostFailureKind kind, Advice why, HostRequest request,
                        const Configuration* carried) noexcept {
    touch();
    try {
        record(kind, std::move(why), numbered(std::move(request)), carried);
    } catch (...) { // Out of memory for the path: recorded without it (ROBUST-7).
    }
}

HostActivation HostFilter::activation(const HostLayout& host) const {
    HostActivation a;
    const auto& filter = current_.filter;
    if (!filter) {
        a.playback = unfiltered_playback(host, failed(), !failed());
        return a;
    }
    // EDGE-1: a list kept whole plays the entry chosen for this start, with
    // its own figures; an estimate found since for it, by any instance, is
    // taken from the cache.
    if (list_) {
        const auto pick = pick_list(*list_, host);
        if (!pick) {
            a.failure = list_unsuited_failure(list_mismatch(*list_, host), accepted_, *list_);
            a.playback = unfiltered_playback(host, true, false);
            return a;
        }
        const auto& e = entries_[pick->entry];
        const auto& chosen = pick->true_stereo ? e.true_stereo : e.as_read;
        auto gains = chosen.gains;
        if (estimating_ && !gains.estimate_db && !gains.estimate_failed)
            chosen.find_estimate(gains, !later_);
        a.notice = filter_notice(*chosen.filter, host, chosen.silent);
        a.playback = played_on(chosen.filter, host);
        a.playback.gains = gains;
        a.entry = pick->entry;
        a.true_stereo = pick->true_stereo;
        return a;
    }
    if (auto m = mismatch(*filter, host, "the saved filter")) {
        a.failure = unsuited_failure(std::move(*m), accepted_, *filter);
        // PLUG-84: silence, with no dry share or bypass (dry_signal_rule()).
        a.playback = unfiltered_playback(host, true, false);
        return a;
    }
    a.notice = filter_notice(*filter, host, current_.silent);
    a.playback = played_on(filter, host); // Shared, not copied.
    a.playback.gains = current_.gains;
    return a;
}

static_assert(std::is_nothrow_move_assignable_v<std::optional<HostFailure>> &&
                  std::is_nothrow_move_assignable_v<Advice>,
              "HostFilter::activate() must not throw");

void HostFilter::activate(HostActivation&& a) noexcept {
    touch();
    // EDGE-1: the entry chosen for this start becomes filter(); a failure
    // leaves the one chosen before (or the suggested one, from load()).
    if (list_ && a.entry && *a.entry < entries_.size()) {
        const auto& e = entries_[*a.entry];
        const auto& chosen = a.true_stereo ? e.true_stereo : e.as_read;
        if (chosen.filter) {
            current_ = chosen;
            current_.gains = a.playback.gains;
            entry_ = *a.entry;
            entry_stereo_ = a.true_stereo;
            remember_gains();
        }
    }
    state_.started(a.failure.has_value());
    start_failure_ = std::move(a.failure);
    notice_ = std::move(a.notice);
    faults_ = cleared_ = observed_ = {}; // The new processor counts from 0.
    changed_ = false;
}

void HostFilter::choose_entry(const HostLayout& host) {
    if (!list_)
        return;
    const auto pick = pick_list(*list_, host);
    if (!pick)
        return;
    const auto& e = entries_[pick->entry];
    auto chosen = pick->true_stereo ? e.true_stereo : e.as_read;
    if (estimating_ && !chosen.gains.estimate_db && !chosen.gains.estimate_failed)
        chosen.find_estimate(chosen.gains, !later_);
    touch();
    current_ = std::move(chosen);
    entry_ = pick->entry;
    entry_stereo_ = pick->true_stereo;
    remember_gains();
}

std::unique_ptr<HostProcessor> HostFilter::start(const HostLayout& host, std::size_t max_frames,
                                                 const HostSettings& settings, bool bypassed) {
    touch();
    auto found = activation(host);
    auto processor =
        std::make_unique<HostProcessor>(found.playback, max_frames, settings, host.inputs);
    processor->set_bypass(bypassed);
    processor->reset();
    activate(std::move(found)); // Nothing above changed this filter.
    // Before it plays, so its first block cannot show Fault over a failure.
    processor->hold_fault_signal(failure_shown());
    return processor;
}

bool HostFilter::estimate(bool on, const std::function<void(const FilterGains&)>& apply) {
    if (estimating_ != on) {
        estimating_ = on;
        touch();
    }
    if (!on || !current_.filter || current_.gains.estimate_db || current_.gains.estimate_failed)
        return false;
    auto gains = current_.gains;
    if (!current_.find_estimate(gains, !later_))
        return false; // PLUG-74: the adapter's HostEstimator searches.
    return take_estimate(gains, apply);
}

bool HostFilter::take_estimate(const FilterGains& gains,
                               const std::function<void(const FilterGains&)>& apply) {
    touch(); // A new figure also changes the report while playback is waiting.
    if (!plays_suiting()) {
        current_.gains = gains;
        remember_gains();
        return false; // It does not suit the host, or failed: silence plays.
    }
    if (apply)
        apply(gains);
    current_.gains = gains; // After everything that may throw, `apply` included.
    remember_gains();
    return true;
}

std::optional<HostEstimateSearch> HostFilter::estimate_wanted() const {
    const auto& c = current_;
    if (!estimating_ || !c.filter || c.gains.estimate_db || c.gains.estimate_failed)
        return std::nullopt;
    return HostEstimateSearch{c.filter, c.identity, c.keyed,  c.peak,
                              c.noise,  c.tail,     c.silent, c.gains};
}

bool HostFilter::estimate_found(const std::function<void(const FilterGains&)>& apply) {
    if (!estimating_)
        return false;
    const bool later = later_;
    later_ = true; // From the cache only, whatever the adapter chose.
    try {
        const bool applied = estimate(true, apply);
        later_ = later;
        return applied;
    } catch (...) {
        later_ = later;
        throw;
    }
}

bool HostFilter::estimate_found(const HostEstimateFound& found,
                                const std::function<void(const FilterGains&)>& apply) {
    auto& c = current_;
    if (!estimating_ || !c.filter || found.identity != c.identity || found.keyed != c.keyed ||
        c.gains.estimate_db || c.gains.estimate_failed ||
        (!found.estimate_db && !found.estimate_failed))
        return estimate_found(apply);
    auto gains = c.gains;
    gains.estimate_db = found.estimate_db;
    gains.estimate_failed = found.estimate_failed;
    // Cached again, for other instances, if others pushed it out meanwhile.
    detail::cache_figures({c.identity, c.keyed}, {c.peak, c.noise, c.tail, c.silent, gains, true});
    return take_estimate(gains, apply);
}

void HostFilter::fail_activation(const std::exception* error, HostProcessor* playing) noexcept {
    touch();
    // ROBUST-9: the record first, then its reason, which needs memory that
    // may have run out with the activation itself.
    fail_activation_unexplained();
    if (playing)
        playing->hold_fault_signal(failure_shown());
    try {
        explain_activation(error ? detail::advice_of(*error).problem
                                 : std::string("the processor could not be built."));
    } catch (...) { // Out of memory for the reason: the record stands.
    }
}

void HostFilter::fail_activation(std::string why, HostProcessor* playing) noexcept {
    touch();
    fail_activation_unexplained();
    if (playing)
        playing->hold_fault_signal(failure_shown());
    try {
        explain_activation(std::move(why));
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
    state_.not_started();
    f.kind = HostFailureKind::activation;
    f.request.source = accepted_.source;
    f.request.number = accepted_.number;
    if (const auto& filter = current_.filter) {
        f.sample_rate = filter->sample_rate;
        f.inputs = filter->input_channels;
        f.outputs = filter->output_channels;
    }
    f.silent = true;
}

void HostFilter::explain_activation(std::string why) {
    auto& f = *start_failure_;
    Advice message{"the filter could not be started when the host started the plug-in" +
                       (why.empty() ? std::string() : ": " + why),
                   why.empty() ? "Memory may have run out."
                               : "Usually memory has run out; the words after the colon are the "
                                 "reason given.",
                   "Close other projects or programs, then restart playback or load the filter "
                   "again. If it keeps failing, copy the diagnostics and report it.",
                   {}};
    auto request = accepted_; // The file's path and the files read with it.
    f.message = std::move(message);
    f.request = std::move(request);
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
    if (f.processing_failure)
        kinds.push_back({"the filter failed while processing (" + times(f.processing_failure) + ")",
                         "This is a fault in Convolver, not in your audio or settings. Convolver "
                         "silenced the audio and restarted the filter each time.",
                         "Copy the diagnostics and report it, with a line on what was playing.",
                         {}});
    if (f.output_overflow)
        kinds.push_back(
            {"the output became too large to represent (" + times(f.output_overflow) + ")",
             "The input level or the filter's gain is extreme, so Convolver silenced "
             "the output and restarted the filter.",
             "Lower the level going into Convolver, or the filter's gain (Gain, or "
             "the attenuation in its .cfg), then load the filter again.",
             {}});
    if (f.invalid_call)
        kinds.push_back({"the host passed audio that does not match its setup, such as more "
                         "frames than its largest block, or more or other channels than it "
                         "arranged (" +
                             times(f.invalid_call) + ")",
                         "Convolver refused those calls and wrote no output for them, so the "
                         "host may have played whatever its buffers held. This is a fault in "
                         "the host.",
                         "Report it to the host's developers, with the diagnostics.",
                         {}});
    if (f.rejected_input)
        kinds.push_back({"the host sent invalid samples (" + times(f.rejected_input) + ")",
                         "Samples that are not a number, infinite or beyond the 32-bit float "
                         "range usually come from a plug-in or source before Convolver. Convolver "
                         "played them as silence.",
                         "Bypass the plug-ins before Convolver one at a time to find the one "
                         "that makes them.",
                         {}});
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

std::string fault_message(const HostFaults& f) {
    if (!f.any())
        return {};
    return "While audio played: " + fault_lines(f) + " " + fault_clears;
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
    return fault_message(r.faults);
}

std::optional<double> applied_gain_db(const HostSettings& settings,
                                      const FilterGains& gains) noexcept {
    switch (settings.gain_mode) {
    case GainMode::estimate:
        return gains.estimate_db ? gains.estimate_db : gains.no_clipping_db;
    case GainMode::no_clipping:
        return gains.no_clipping_db;
    case GainMode::set:
        break;
    }
    return clamp_gain_db(settings.gain_db);
}

UnfilteredSound unfiltered_sound(const HostSettings& settings, bool identity) {
    // Without a filter, Estimated and Clip-safe play 0 dB (FilterGains).
    const double mix = clamp_mix(settings.mix),
                 db = applied_gain_db(settings, FilterGains{}).value_or(0);
    UnfilteredSound sound;
    sound.silent = !identity && mix == 1;
    sound.unchanged = mix == 0 || (identity && db == 0);
    if (sound.silent || sound.unchanged)
        return sound;
    // As HostProcessor::process() mixes them: Gain on the filtered path (the
    // input itself, or silence), and the rest of Mix as the dry input.
    const double level = (identity ? mix * gain_from_db(db) : 0.0) + (1 - mix);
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
    if (f.processing_failure)
        return "the filter failed while playing and was restarted.";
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
        if (host && f.inputs <= host->inputs && f.outputs == host->outputs)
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
} // namespace

namespace {
// PLUG-44: what a filter that waits for settings that suit it waits for,
// completing "Silent, waiting for ": "44100 Hz: the host runs at 48000 Hz.".
std::string waited_for(const HostFailure& f, const std::optional<HostLayout>& host) {
    if (f.kind == HostFailureKind::sample_rate)
        return (f.sample_rate > 0 ? std::to_string(f.sample_rate) + " Hz"
                                  : std::string("another sample rate")) +
               (host ? ": the host runs at " + host_rate_text(*host) + "." : ".");
    return (f.inputs || f.outputs ? ports(f.inputs, f.outputs) : std::string("other channels")) +
           (host ? ": the host has " + ports(host->inputs, host->outputs) + "." : ".");
}
// PLUG-44: the gain Estimated or Clip-safe plays, for hosts that show only
// the Gain setting ("Estimated gain -7.3 dB."), ASCII as the line is.
std::string played_gain_words(GainMode mode, double db) {
    return std::string(" ") + gain_mode_name(mode) + " gain " +
           detail::fixed_text(std::abs(db) < .05 ? 0.0 : db, 1) + " dB.";
}
} // namespace

HostDrySignal dry_signal_rule(const HostFilter& filter, const HostLayout& host) noexcept {
    // PLUG-84 (jrp, 6 December 2026): a kept filter that does not suit the
    // host has none, whatever the counts, as after a failed load.
    if (filter.kept_unsuited())
        return HostDrySignal::mismatch;
    const auto& f = filter.failure();
    const auto& c = filter.filter();
    if (c && !(f && f->silent)) // A filter plays: its own counts (PLUG-23).
        return c->input_channels == c->output_channels ? HostDrySignal::present
                                                       : HostDrySignal::filter_counts;
    // No filter plays. jrp, 7 November 2026: none after a failed load, as
    // nothing shows that the filter that failed was not a crossover, also
    // with one output (his answer of 19:42). A filter that could not be
    // started has no processor at all. An empty instance passes its input.
    if (host.inputs != host.outputs)
        return HostDrySignal::host_counts;
    if (c)
        return c->input_channels == c->output_channels ? HostDrySignal::present
                                                       : HostDrySignal::filter_counts;
    return filter.failed() || (f && f->silent) ? HostDrySignal::failed_load
                                               : HostDrySignal::present;
}

HostDrySignal dry_signal_before_host(const HostFilter& filter) noexcept {
    if (filter.kept_unsuited())
        return HostDrySignal::mismatch;
    const auto& f = filter.failure();
    const auto& c = filter.filter();
    if (!c)
        return filter.failed() || (f && f->silent) ? HostDrySignal::failed_load
                                                   : HostDrySignal::present;
    // EDGE-1: no entry is chosen yet, so a dry signal unless no entry can
    // give one.
    if (const auto& list = filter.list())
        return std::any_of(list->begin(), list->end(),
                           [](const HostListEntry& e) {
                               return e.filter->input_channels == e.filter->output_channels;
                           })
                   ? HostDrySignal::present
                   : HostDrySignal::filter_counts;
    return c->input_channels == c->output_channels ? HostDrySignal::present
                                                   : HostDrySignal::filter_counts;
}

const char* no_dry_reason(HostDrySignal rule) noexcept {
    switch (rule) {
    case HostDrySignal::present:
        return "";
    case HostDrySignal::filter_counts:
        return "the filter's inputs and outputs differ";
    case HostDrySignal::failed_load:
        return "a load failed and no filter is kept";
    case HostDrySignal::mismatch:
        return "the filter does not suit the host's audio settings";
    case HostDrySignal::host_counts:
        return "inputs and outputs differ";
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

} // namespace

HostStatus detail::playback_status(const HostFilter& filter, bool host_known,
                                   bool bypassed) noexcept {
    // DIAG-28: a filter kept only because the host's one start was a
    // placeholder (PLUG-27: Audacity's 44.1 kHz) is not judged yet, as
    // host_status_value() does not judge it.
    if (filter.kept_unsuited())
        return filter.waiting() ? HostStatus::unchecked : HostStatus::mismatch;
    if (filter.filter() && !filter.plays_suiting())
        return HostStatus::load_failed;
    return accepted_status(filter, host_known && !filter.waiting(), bypassed);
}

HostStatus host_status_value(const HostFilter& filter, bool host_known, bool bypassed) noexcept {
    if (filter.shown_failure())
        return filter.waits_for_settings() ? HostStatus::mismatch : HostStatus::load_failed;
    return accepted_status(filter, host_known && !filter.waiting(), bypassed);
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
    // PLUG-10: Mix lets the dry input through only with equal counts, which
    // are known once the host has started the instance (PLUG-23: the
    // filter's own counts while it plays). A failed load with no filter
    // kept never has one, whatever the host (jrp, 7 November 2026).
    const bool dry_known = host && dry_signal(filter, *host);
    const auto& failure = filter.shown_failure();
    const bool never_dry = dry_signal_before_host(filter) == HostDrySignal::failed_load;
    const bool dry_unknown = !host && !never_dry && clamp_mix(settings.mix) < 1;
    // PLUG-36 (jrp, 20 November 2026): bypass plays the untouched input
    // wherever there is a dry signal, so when no filter is heard the line
    // keeps the failure visible and says that bypass is on and what it plays.
    const bool bypass_dry = bypassed && dry_known;
    // What plays with no filter heard, before the reason: "Silent: " only
    // when Mix lets no dry signal through.
    const auto silent_words = [&]() -> std::string {
        if (dry_unknown)
            return "Load failed, no filter plays: ";
        if (dry_known && !unfiltered_sound(settings, false).silent)
            return "Load failed, only the dry signal plays: ";
        return "Silent: ";
    };
    // Which status, in the one order host_status_value() gives; then its words.
    line.status = host_status_value(filter, host.has_value(), bypassed);
    const auto& f = failure;
    switch (line.status) {
    case HostStatus::load_failed:
        if (!f) {
            // A failed load: no filter is kept, so no dry signal plays either.
            line.text = "Silent: an earlier load failed." + std::string(details);
            break;
        }
        {
            // A filter the adapter could not start has no processor, so nothing
            // plays, not even Mix's dry share (the independent review).
            if (f->silent && f->kind != HostFailureKind::activation && bypass_dry) {
                auto reason = short_reason(*f, host);
                if (!reason.empty())
                    reason[0] =
                        static_cast<char>(std::toupper(static_cast<unsigned char>(reason[0])));
                // No room for the log's pointer: the window's report and the log
                // give the details.
                line.text = "Load failed. Bypass is on: only the dry signal plays. " + reason;
            } else {
                line.text = (!f->silent ? "Load failed, previous filter kept: "
                             : f->kind == HostFailureKind::activation ? std::string("Silent: ")
                                                                      : silent_words()) +
                            short_reason(*f, host) + details;
            }
        }
        break;
    case HostStatus::fault:
        line.text = "Audio fault: " + short_fault(filter.faults()) + details;
        break;
    case HostStatus::bypassed: {
        // As HostProcessor bypasses: the delayed input on each output when
        // there is a dry signal, otherwise silence (dry_signal_rule).
        const auto rule = host ? dry_signal_rule(filter, *host) : HostDrySignal::present;
        line.text = !host ? "Bypassed: no filter is applied."
                    : rule == HostDrySignal::present
                        ? "Bypassed: the input plays unfiltered."
                        : std::string("Bypassed: silent, as ") + no_dry_reason(rule) + ".";
        break;
    }
    case HostStatus::active:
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
                        waited_for(*f, host) + details;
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
        // the notes below, so the 127-character limit cuts those first.
        // Without a figure the filter is silent, but Mix's dry share still
        // plays where there is one (PLUG-36's rule for "Silent: ").
        if (!applied_gain_db(settings, filter.gains())) {
            if (!mix_dry_only)
                line.text += dry_known && clamp_mix(settings.mix) < 1
                                 ? " No gain figure for this filter: only the dry signal plays."
                                 : " Silent: no gain figure for this filter.";
        } else if (settings.gain_mode == GainMode::estimate && !filter.gains().estimate_db) {
            line.text += " No estimate yet: Clip-safe gain plays.";
        } else if (settings.gain_mode != GainMode::set && !mix_dry_only) {
            // PLUG-44: the figure the Gain mode plays, which hosts without
            // Convolver's window cannot show beside the Gain setting.
            line.text +=
                played_gain_words(settings.gain_mode, *applied_gain_db(settings, filter.gains()));
        }
        if (host && !filter.notice().empty())
            // A silent filter's notice outranks a speaker notice.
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
            line.text = "No filter: silent, as inputs and outputs differ." + load;
        else if (bypassed)
            line.text = "No filter. Bypass is on: audio passes unchanged." + load;
        else if (const auto sound = unfiltered_sound(settings, true); !sound.unchanged)
            line.text = "No filter: audio passes at " + sound.level + " (Gain and Mix)." + load;
        else
            line.text = "No filter: audio passes unchanged." + load;
        break;
    }
    }
    // DIAG-10: a Latency chosen but not in use yet, after anything that needs
    // attention (a failure or a fault says more than this).
    if (latency_in_use && *latency_in_use != settings.latency &&
        line.status != HostStatus::load_failed && line.status != HostStatus::fault &&
        !filter.waits_for_settings())
        line.text += " Latency " + std::to_string(settings.latency) + " frames not in use yet.";
    // DIAG-26: too long, the log's pointer goes first, so the reason stays
    // whole where it can.
    if (const std::string_view pointer = details;
        line.text.size() > max_status_text && line.text.ends_with(pointer))
        line.text.resize(line.text.size() - pointer.size());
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
