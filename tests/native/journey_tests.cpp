// SPDX-License-Identifier: GPL-2.0-or-later
// HOST-17: journeys that reverb users report going wrong in other
// convolvers, through the layer every plug-in format shares: a filter file
// read as a window reads it (read_filter_file()), accepted by HostFilter,
// played by HostProcessor at the host's block size, saved and restored as
// the formats save it. Each filter has a few taps at known places and each
// input a few impulses, so the exact output is known without an oracle
// convolution, and a swapped channel, a crossfeed, a missing path or a cut
// tail shows as a wrong sample at a known frame.
#include "advice.hpp"
#include "cases.hpp"
#include "convolver/host.hpp"
#include "convolver/io.hpp"
#include "filter_file.hpp"
#include "host_log.hpp"
#include "host_report.hpp"
#include "require.hpp"
#include "sound_files.hpp"
#include "temp_path.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace convolver;
namespace {
using ::convolver::test::require;
// Frame -> value, for each channel of a filter file or an input.
using Taps = std::map<std::size_t, float>;
// A float WAV whose channel c holds taps[c], `frames` long.
void wave(const fs::path& path, int rate, const std::vector<Taps>& taps, std::size_t frames) {
    const auto channels = taps.size();
    std::vector<float> data(frames * channels, 0.f);
    for (std::size_t c = 0; c < channels; ++c)
        for (const auto& [t, v] : taps[c])
            data.at(t * channels + c) = v;
    AudioWriter writer(path, {rate, channels}, {Container::wav, SampleType::float32});
    writer.write(data);
    writer.close();
}
void text(const fs::path& path, const std::string& s) {
    std::ofstream f(path);
    f << s;
    require(static_cast<bool>(f), "could not write " + path.string());
}
// What a window does with a chosen file: read it for the host, and load it.
struct Loaded {
    HostFilter filter;
    std::optional<HostPlayback> playback;
};
void choose(Loaded& into, const fs::path& path, const HostLayout& host) {
    FilterFileFailure why;
    const auto name = detail::utf8_string(path);
    HostRequest request{HostFilterSource::file, name, 0};
    // The files a window watches for Auto-Reload (VST3-11).
    auto state = read_filter_file(name, host, detail::libsndfile_files(), why, &request.files);
    require(state.has_value(),
            path.filename().string() + " refused: " + detail::advice_text(why.message));
    into.playback.reset();
    into.filter.load(
        std::move(*state), host, [&](const HostPlayback& p) { into.playback = p; },
        std::move(request));
    require(into.playback.has_value(), path.filename().string() + " was not installed");
}
// What the window's List entry line says for `host` (HOST-17 (2)): empty
// when the filter is not a list.
std::string list_entry(const HostFilter& f, const HostLayout& host) {
    HostReportFacts facts;
    facts.format = "Journey #1";
    facts.host = host;
    facts.max_frames = 64;
    facts.running = true;
    // Named first: MSVC does not extend the life of a temporary whose base
    // class member a range-for walks.
    const auto report = host_report(f, facts);
    for (const auto& [label, value] : report.reference)
        if (label == "List entry")
            return value;
    return {};
}
// Plays `inputs` (frame -> value for each host input) through `playback` in
// callbacks of `block` frames for `frames` frames. `at`, when given, is
// called before the callback starting at each of its frames, for a
// replacement. `settings` are the window's Gain, Gain mode and Mix. Returns
// each output, the processor's latency removed.
using Callback = std::function<void(HostProcessor&)>;
std::vector<std::vector<float>> play(const HostPlayback& playback, const HostLayout& host,
                                     const std::vector<Taps>& inputs, std::size_t frames,
                                     std::size_t block,
                                     const std::map<std::size_t, Callback>& at = {},
                                     const HostSettings& settings = {}) {
    HostProcessor p(playback, block, settings);
    const auto latency = p.latency_frames();
    const auto total = frames + latency;
    std::vector<std::vector<float>> in(host.inputs, std::vector<float>(block));
    std::vector<std::vector<float>> out(host.outputs, std::vector<float>(block));
    std::vector<std::vector<float>> result(host.outputs, std::vector<float>(total));
    std::vector<const float*> ins;
    std::vector<float*> outs;
    for (auto& c : in)
        ins.push_back(c.data());
    for (auto& c : out)
        outs.push_back(c.data());
    for (std::size_t start = 0; start < total; start += block) {
        if (const auto call = at.find(start); call != at.end())
            call->second(p);
        const auto n = std::min(block, total - start);
        for (std::size_t c = 0; c < host.inputs; ++c) {
            std::fill(in[c].begin(), in[c].end(), 0.f);
            for (auto t = inputs[c].lower_bound(start);
                 t != inputs[c].end() && t->first < start + n; ++t)
                in[c][t->first - start] = t->second;
        }
        require(p.process(ins, outs, n), "a callback failed");
        for (std::size_t c = 0; c < host.outputs; ++c)
            std::copy_n(out[c].begin(), n, result[c].begin() + static_cast<std::ptrdiff_t>(start));
    }
    for (auto& c : result)
        c.erase(c.begin(), c.begin() + static_cast<std::ptrdiff_t>(latency));
    return result;
}
// The output an input's impulses give through taps, each scaled by `gain`.
void add_response(Taps& into, const Taps& input, const Taps& taps, float gain = 1) {
    for (const auto& [t, x] : input)
        for (const auto& [k, h] : taps)
            into[t + k] += gain * x * h;
}
// Compares output frames [from, to) with `expected` (zero elsewhere), to a
// thousandth of a percent of full scale: the transforms round. Every expected
// tap from `from` on must fall in the range, so a play cut short fails. A
// NaN or infinite sample fails too: each test asks whether the difference
// is within the bound, which is false for NaN, rather than whether it is
// beyond it, which is also false for NaN and would pass it (CI-74).
// GCC 12.3 warns -Wrestrict, wrongly, inside libstdc++ where an optimised
// build puts text in front of a temporary string (CI-48).
#if defined(__GNUC__) && !defined(__clang__) && !defined(CONVOLVER_CHECK_FALSE_WARNINGS)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wrestrict"
#endif
void compare(const std::vector<float>& output, const Taps& expected, std::size_t from,
             std::size_t to, const std::string& what) {
    if (!expected.empty() && expected.rbegin()->first >= from &&
        expected.rbegin()->first >= std::min(to, output.size()))
        throw std::runtime_error(
            what + ": the output ends at frame " + std::to_string(std::min(to, output.size())) +
            ", before the tap expected at frame " + std::to_string(expected.rbegin()->first));
    for (std::size_t t = from; t < std::min(to, output.size()); ++t) {
        const auto e = expected.contains(t) ? expected.at(t) : 0.f;
        if (!(std::abs(output[t] - e) <= 1e-5f)) {
            // The output's first sounding frames, to show where it went.
            std::string heard;
            int shown = 0;
            for (std::size_t u = from; u < std::min(to, output.size()) && shown < 8; ++u)
                if (!(std::abs(output[u]) <= 1e-5f)) {
                    heard += " " + std::to_string(u) + ":" + std::to_string(output[u]);
                    ++shown;
                }
            throw std::runtime_error(what + ": frame " + std::to_string(t) + " is " +
                                     std::to_string(output[t]) + ", not " + std::to_string(e) +
                                     " (sounding frames:" + heard + ")");
        }
    }
}
#if defined(__GNUC__) && !defined(__clang__) && !defined(CONVOLVER_CHECK_FALSE_WARNINGS)
#pragma GCC diagnostic pop
#endif

// The larger of a largest difference so far and a new one, where a NaN,
// once seen, stays the largest whatever follows, so that a check that the
// result is within a bound fails (CI-74). std::max, or a test of whether
// the new one is not within the old, would let a later number replace it.
double worst_of(double worst, double off) {
    if (std::isnan(worst))
        return worst;
    return std::isnan(off) || off > worst ? off : worst;
}

constexpr int rate = 48000;

// (0) compare() refuses a NaN or infinite sample, wherever it falls, and
// worst_of() keeps a NaN however many numbers follow it (CI-74).
void comparison_refuses_nonfinite(const fs::path&) {
    const Taps expected{{2, .5f}};
    for (const float bad : {std::nanf(""), INFINITY, -INFINITY})
        for (const std::size_t at : {std::size_t{1}, std::size_t{2}}) {
            std::vector<float> output{0, 0, .5f, 0};
            output[at] = bad;
            bool refused = false;
            try {
                compare(output, expected, 0, output.size(), "a nonfinite output");
            } catch (const std::runtime_error&) {
                refused = true;
            }
            require(refused,
                    "compare() passed " + std::to_string(bad) + " at frame " + std::to_string(at));
        }
    for (std::size_t at = 0; at < 3; ++at) {
        double worst = 0;
        for (std::size_t i = 0; i < 3; ++i)
            worst = worst_of(worst, i == at ? std::nan("") : 1e-7 * double(i));
        require(!(worst < 1e-5), "worst_of() lost a NaN at position " + std::to_string(at));
    }
    require(worst_of(worst_of(0, 2e-6), 1e-6) == 2e-6, "worst_of() is not the largest");
}

// (1) A long reverb at the small buffers of live monitoring: every tap of a
// 30 s filter arrives at its frame, the last included, at `block`-frame
// callbacks (64 and 128, each a CTest test of its own so that they run side
// by side, CI-74), and also after a long filter replaces it while one plays.
// How late each callback is at those buffers is measured by the load-timing
// tests' --small-blocks entries (docs/develop/load-timing.md), which only an
// optimised build without sanitizers can judge.
void long_reverb_small_buffers(const fs::path& dir, std::size_t block) {
    constexpr std::size_t length = 30 * rate;
    const std::vector<Taps> first{{{0, .5f}, {24000, .25f}, {length - 1, .125f}},
                                  {{1000, .5f}, {720000, -.25f}, {length - 1, .0625f}}};
    const std::vector<Taps> second{{{10, .75f}, {length / 2, .5f}, {length - 1, -.25f}},
                                   {{20, -.75f}, {length / 3, .375f}, {length - 1, .5f}}};
    wave(dir / "first.wav", rate, first, length);
    wave(dir / "second.wav", rate, second, length);
    const HostLayout host{rate, 2, 2};
    Loaded a, b;
    choose(a, dir / "first.wav", host);
    choose(b, dir / "second.wav", host);
    require(a.filter.filter_tail() == length - 1, "the 30 s filter's tail is not its length");
    const std::vector<Taps> input{{{0, 1.f}}, {{100, 1.f}}};
    const auto tag = std::to_string(block) + "-frame callbacks";
    const auto out = play(*a.playback, host, input, 100 + length, block);
    for (std::size_t c = 0; c < 2; ++c) {
        Taps expected;
        add_response(expected, input[c], first[c]);
        compare(out[c], expected, 0, out[c].size(),
                "the 30 s filter at " + tag + ", output " + std::to_string(c + 1));
    }
    // Replaced 1 s in, while the first filter rings (its taps at 15 and
    // 30 s still to come); a new impulse half a second later meets only
    // the second filter, through to its last tap.
    const std::size_t replaced = rate / block * block, again = replaced + rate / 2;
    const std::vector<Taps> later{{{0, 1.f}, {again, 1.f}}, {{100, 1.f}, {again + 7, -1.f}}};
    const auto swapped = play(*a.playback, host, later, again + 8 + length, block,
                              {{replaced, [&](HostProcessor& p) { p.replace(*b.playback); }}});
    for (std::size_t c = 0; c < 2; ++c) {
        Taps expected;
        add_response(expected, {{again + (c ? 7 : 0), c ? -1.f : 1.f}}, second[c]);
        // From well after the crossfade has ended (a block's warm-up and
        // 256 frames, with 4096 to spare) to the second filter's tail end.
        compare(swapped[c], expected, replaced + 2 * block + 4096, swapped[c].size(),
                "after a long filter replaced the 30 s one at " + tag + ", output " +
                    std::to_string(c + 1));
    }
}

// Plays one impulse on each input, input c at frame 50c with value c + 1,
// for `frames` frames at 64-frame callbacks.
std::vector<Taps> impulses(std::size_t inputs) {
    std::vector<Taps> in(inputs);
    for (std::size_t c = 0; c < inputs; ++c)
        in[c][50 * c] = static_cast<float>(c + 1);
    return in;
}
// Checks `out` against what `paths` give for impulses(inputs): each path is
// its taps, its input and output channel, a gain and a delay in frames.
struct Leg {
    const Taps* taps;
    std::size_t input, output;
    float gain = 1;
    std::size_t delay = 0;
};
void check_routes(const std::vector<std::vector<float>>& out, std::size_t inputs,
                  const std::vector<Leg>& routes, const std::string& what) {
    const auto in = impulses(inputs);
    for (std::size_t o = 0; o < out.size(); ++o) {
        Taps expected;
        for (const auto& r : routes)
            if (r.output == o) {
                Taps delayed;
                for (const auto& [t, v] : in[r.input])
                    delayed[t + r.delay] = v;
                add_response(expected, delayed, *r.taps, r.gain);
            }
        compare(out[o], expected, 0, out[o].size(), what + ", output " + std::to_string(o + 1));
    }
}

// (2) Which filter plays after the host's rate changes (EDGE-1, jrp, 6
// December 2026): a configuration list whose entries have different left
// and right echoes at 44.1 and 48 kHz, chosen at 48 kHz, then started at
// 44.1 kHz, at 96 kHz, which the list lacks, and at 48 kHz again, then
// reopened from its saved state with the original files gone. The list is
// kept whole, so each start plays its own rate's entry from the first
// block, a rate the list lacks plays silence and names a rate that plays,
// and nothing plays a wrong-rate or swapped entry. The window's List entry
// line names the entry that plays at the choice, after each rate change
// and after reopening (HOST-17 (2)).
void list_after_rate_change(const fs::path& dir) {
    const std::vector<Taps> slow{{{3, 1.f}}, {{5, .5f}}}, fast{{{7, 1.f}}, {{11, .5f}}};
    wave(dir / "slow.wav", 44100, slow, 16);
    wave(dir / "fast.wav", rate, fast, 16);
    text(dir / "rates.txt", "slow.wav\nfast.wav\n");
    const HostLayout at48{rate, 2, 2}, at44{44100, 2, 2}, at96{96000, 2, 2};
    Loaded l;
    choose(l, dir / "rates.txt", at48);
    require(l.filter.list() && l.filter.list()->size() == 2, "the list not kept whole");
    const std::vector<Leg> fast_routes{{&fast[0], 0, 0}, {&fast[1], 1, 1}};
    const std::vector<Leg> slow_routes{{&slow[0], 0, 0}, {&slow[1], 1, 1}};
    check_routes(play(*l.playback, at48, impulses(2), 200, 64), 2, fast_routes,
                 "the list chosen at 48 kHz");
    const std::string slow_entry = "slow.wav (entry 1; the list keeps 2 entries)",
                      fast_entry = "fast.wav (entry 2; the list keeps 2 entries)";
    const auto names = [&](const HostFilter& f, const HostLayout& host, const std::string& entry,
                           const std::string& what) {
        const auto shown = list_entry(f, host);
        require(shown == entry,
                what + ": the window's List entry is \"" + shown + "\", not \"" + entry + "\"");
    };
    names(l.filter, at48, fast_entry, "the list chosen at 48 kHz");
    const auto plays = [&](HostFilter& f, const HostLayout& host, const std::vector<Leg>& routes,
                           const std::string& what) {
        auto started = f.activation(host);
        require(!started.failure, what + ": refused");
        check_routes(play(started.playback, host, impulses(2), 200, 64), 2, routes, what);
        f.activate(std::move(started));
        require(f.filter()->sample_rate == host.sample_rate,
                what + ": the entry recorded is for another rate");
        names(f, host, host.sample_rate == rate ? fast_entry : slow_entry, what);
    };
    const auto silent = [&](HostFilter& f, const HostLayout& host, const std::string& what) {
        auto started = f.activation(host);
        require(started.failure && started.failure->kind == HostFailureKind::sample_rate &&
                    started.failure->silent && started.failure->list,
                what + ": a start did not explain the rate");
        const auto out = play(started.playback, host, impulses(2), 200, 64);
        for (const auto& c : out)
            require(std::all_of(c.begin(), c.end(), [](float v) { return v == 0; }),
                    what + ": not silent");
        f.activate(std::move(started));
        const auto line = host_status(f, host).text;
        // DIAG-34: every rate the list plays at, not only the suggested one.
        require(line.find("waiting for 44100 or 48000 Hz") != std::string::npos,
                what + ": the status does not name the rates that play: " + line);
        // The entry it would play at the rate suggested, with no entry fitting.
        names(f, host, "slow.wav (entry 1; the list keeps 2 entries, and none fits the host)",
              what);
    };
    plays(l.filter, at44, slow_routes, "the list started at 44.1 kHz");
    silent(l.filter, at96, "the list started at 96 kHz");
    plays(l.filter, at48, fast_routes, "the list back at 48 kHz");
    // Reopened as a project restores it, with the original files gone:
    // every entry still plays at its own rate.
    const auto saved = encode_host_state(l.filter.snapshot().view());
    for (const auto* name : {"slow.wav", "fast.wav", "rates.txt"})
        fs::remove(dir / name);
    HostFilter reopened;
    reopened.load(decode_host_state(saved), std::nullopt, {}, {}, nullptr,
                  HostLoadCheck::keep_until_suited);
    require(reopened.list() && reopened.list()->size() == 2, "the reopened state is not the list");
    plays(reopened, at48, fast_routes, "the reopened list at 48 kHz");
    plays(reopened, at44, slow_routes, "the reopened list at 44.1 kHz");
    silent(reopened, at96, "the reopened list at 96 kHz");
}

// (2b) Auto-Reload of a whole list (EDGE-1 step 5): the window watches the
// list, every configuration it visits and the IRs of every entry it keeps.
// Reading the list again after an edit to an entry that does not play
// keeps the playing entry's history (its tail rings on), and the saved list
// carries the edit, so a start at the edited entry's rate plays it, even
// reopened without the files. An edit to the entry that plays starts it
// afresh. A list with a kept entry's IR missing is refused when read.
void list_reload(const fs::path& dir) {
    const std::vector<Taps> slow{{{3, 1.f}}, {{5, .5f}}}, fast{{{7, 1.f}}, {{11, .5f}}};
    const std::vector<Taps> edited{{{13, -1.f}}, {{17, .25f}}}, louder{{{7, 2.f}}, {{11, 1.f}}};
    wave(dir / "slow.wav", 44100, slow, 32);
    wave(dir / "fast.wav", rate, fast, 32);
    text(dir / "slow.cfg", "44100 2 2 0\n0 0\n0 0\nslow.wav\n0\n0\n0\nslow.wav\n1\n1\n1\n");
    text(dir / "rates.txt", "slow.cfg\nfast.wav\n");
    const HostLayout at48{rate, 2, 2}, at44{44100, 2, 2};
    Loaded l;
    choose(l, dir / "rates.txt", at48);
    require(!l.playback->playing, "a first choice counted as the filter playing on");
    // What Auto-Reload watches: the list, the inactive entry's .cfg and its
    // IR, and the playing entry's IR file.
    HostReportFacts facts;
    facts.format = "Journey #1";
    facts.host = at48;
    facts.running = true;
    const auto watched = host_report(l.filter, facts).filter_files;
    for (const auto* name : {"rates.txt", "slow.cfg", "slow.wav", "fast.wav"})
        require(std::any_of(
                    watched.begin(), watched.end(),
                    [&](const std::string& f) { return detail::utf8_path(f).filename() == name; }),
                std::string("Auto-Reload does not watch ") + name);
    // The list read again unchanged: the same entry plays on.
    choose(l, dir / "rates.txt", at48);
    require(l.playback->playing, "the list read again unchanged did not keep its tail");
    // An edit to the 44.1 kHz entry, which does not play at 48 kHz.
    wave(dir / "slow.wav", 44100, edited, 32);
    choose(l, dir / "rates.txt", at48);
    require(l.playback->playing, "an edit to an entry that does not play cut the tail");
    const std::vector<Leg> fast_routes{{&fast[0], 0, 0}, {&fast[1], 1, 1}};
    check_routes(play(*l.playback, at48, impulses(2), 200, 64), 2, fast_routes,
                 "the list reloaded at 48 kHz");
    // A list with a kept entry's IR gone is refused when read, so a reload
    // then has nothing to replace the list with.
    fs::rename(dir / "slow.wav", dir / "away.wav");
    {
        FilterFileFailure why;
        require(!read_filter_file(detail::utf8_string(dir / "rates.txt"), at48,
                                  detail::libsndfile_files(), why),
                "a list with a kept entry's IR missing was read");
    }
    fs::rename(dir / "away.wav", dir / "slow.wav");
    // Saved, reopened without the files: the edit plays at 44.1 kHz.
    const auto saved = encode_host_state(l.filter.snapshot().view());
    HostFilter reopened;
    reopened.load(decode_host_state(saved), std::nullopt, {}, {}, nullptr,
                  HostLoadCheck::keep_until_suited);
    for (const auto* name : {"slow.wav", "slow.cfg", "fast.wav", "rates.txt"})
        fs::remove(dir / name);
    auto started = reopened.activation(at44);
    require(!started.failure, "the reopened list refused 44.1 kHz");
    const std::vector<Leg> edited_routes{{&edited[0], 0, 0}, {&edited[1], 1, 1}};
    check_routes(play(started.playback, at44, impulses(2), 200, 64), 2, edited_routes,
                 "the reloaded list's edited entry at 44.1 kHz");
    // An edit to the entry that plays: it starts afresh, louder.
    wave(dir / "slow.wav", 44100, edited, 32);
    wave(dir / "fast.wav", rate, louder, 32);
    text(dir / "slow.cfg", "44100 2 2 0\n0 0\n0 0\nslow.wav\n0\n0\n0\nslow.wav\n1\n1\n1\n");
    text(dir / "rates.txt", "slow.cfg\nfast.wav\n");
    choose(l, dir / "rates.txt", at48);
    require(!l.playback->playing, "an edit to the playing entry kept its old history");
    const std::vector<Leg> louder_routes{{&louder[0], 0, 0}, {&louder[1], 1, 1}};
    check_routes(play(*l.playback, at48, impulses(2), 200, 64), 2, louder_routes,
                 "the edited playing entry at 48 kHz");
}

// (3) Gain mode Estimated chosen while a long diffuse reverb plays in
// Clip-safe: the load found both figures (PLUG-87), so until the change it
// plays the Clip-safe gain, sample for sample, and then the estimate, louder
// by the difference of the two figures, with the filter's history kept.
void estimated_long_reverb(const fs::path& dir) {
    constexpr std::size_t length = 2 * rate;
    std::vector<Taps> reverb(2);
    std::uint32_t state = 12345;
    for (std::size_t t = 0; t < length; ++t)
        for (auto& c : reverb) {
            state = state * 1664525U + 1013904223U;
            const auto noise = static_cast<float>(state >> 8) / 16777216.f * 2 - 1;
            c[t] = .5f * noise * std::exp(-static_cast<float>(t) / (.4f * rate));
        }
    wave(dir / "hall.wav", rate, reverb, length);
    const HostLayout host{rate, 2, 2};
    Loaded l;
    choose(l, dir / "hall.wav", host);
    const auto clip_db = l.playback->gains.no_clipping_db;
    require(clip_db && l.playback->gains.estimate_db, "the reverb loaded without both figures");
    HostSettings clip_safe, estimated;
    clip_safe.gain_mode = GainMode::no_clipping;
    estimated.gain_mode = GainMode::estimate;
    HostProcessor safe(*l.playback, 64, clip_safe), est(*l.playback, 64, clip_safe);
    const auto shown_before = gain_played(clip_safe, l.filter.gains(), true);
    // Noise in, as music would be, through both: equal before the change,
    // but for float rounding: two processors living together are staggered
    // (PERF-55), and a different gain would part them far more than 1e-5.
    std::vector<float> left(64), right(64), a0(64), a1(64), b0(64), b1(64);
    std::uint32_t seed = 99;
    const auto block = [&](std::vector<float>& out0, std::vector<float>& out1) {
        for (std::size_t t = 0; t < 64; ++t) {
            seed = seed * 1664525U + 1013904223U;
            left[t] = static_cast<float>(seed >> 8) / 16777216.f - .5f;
            right[t] = -left[t] / 2;
        }
        const std::array<const float*, 2> in{left.data(), right.data()};
        const std::array<float*, 2> sa{a0.data(), a1.data()}, sb{out0.data(), out1.data()};
        require(safe.process(in, sa, 64) && est.process(in, sb, 64), "a callback failed");
    };
    double before = 0;
    for (std::size_t done = 0; done < length; done += 64) {
        block(b0, b1);
        for (std::size_t t = 0; t < 64; ++t)
            require(std::abs(a0[t] - b0[t]) <= 1e-5f && std::abs(a1[t] - b1[t]) <= 1e-5f,
                    "before the change, the processors differ at frame " +
                        std::to_string(done + t));
        if (done + 64 >= length)
            for (std::size_t t = 0; t < 64; ++t)
                before += double(b0[t]) * b0[t];
    }
    const auto change = change_gain_mode(l.filter, estimated);
    est.set_gain_mode(GainMode::estimate); // As each format applies it, per block.
    const auto estimate_db = l.filter.gains().estimate_db;
    require(!change.problem, "choosing Estimated for the reverb: " + change.line);
    require(*estimate_db > *clip_db, "the diffuse reverb's estimate is not above its bound");
    const auto shown_after = gain_played(estimated, l.filter.gains(), true);
    require(shown_after != shown_before && gain_note(estimated, l.filter.gains(), true).empty(),
            "in Estimated, the window shows " + shown_after);
    const auto ratio = static_cast<float>(std::pow(10.0, (*estimate_db - *clip_db) / 20));
    // After the ramp, the estimate's output is Clip-safe's times the ratio.
    for (std::size_t done = 0; done < 4096; done += 64)
        block(b0, b1);
    double after = 0, safe_level = 0, worst = 0;
    for (std::size_t done = 0; done < rate / 2; done += 64) {
        block(b0, b1);
        for (std::size_t t = 0; t < 64; ++t) {
            // A NaN difference stays the worst and fails below (CI-74).
            worst = worst_of(worst, std::abs(double(b0[t]) - double(a0[t]) * ratio));
            worst = worst_of(worst, std::abs(double(b1[t]) - double(a1[t]) * ratio));
            if (done + 64 >= rate / 2) {
                after += double(b0[t]) * b0[t];
                safe_level += double(a0[t]) * a0[t];
            }
        }
    }
    // Silence would pass both comparisons: the reverb must sound.
    require(before > 1e-6 && safe_level > 1e-6, "the reverb's output is silent");
    require(worst < 1e-5, "after the change, Estimated is not Clip-safe times " +
                              std::to_string(ratio) + ": off by " + std::to_string(worst));
    std::cout << "estimated reverb: bound " << *clip_db << " dB, estimate " << *estimate_db
              << " dB, shown " << shown_before << " then " << shown_after << ", level "
              << 10 * std::log10(after / safe_level) << " dB above Clip-safe\n";
}

// (5) A boosting filter, as room correction makes (HOST-17 (2)): a
// low-frequency boost on the left and a presence boost on the right, read
// from a file as a window reads it. Its theoretical peak is the sum of its
// taps' sizes, reached only by full-scale input whose samples have the
// taps' signs, time-reversed. That input played through the filter must
// stay within full scale, up to float rounding, at the Manual gain the
// window recommends, in Clip-safe, and with Mix at half; 0.1 dB above the
// recommendation it must clip, so the advice is no lower than it needs to
// be. A full-scale sine at the boost's centre, nearer what music makes,
// is reported against full scale.
std::vector<float> peaking(double hertz, double db, double q, std::size_t length) {
    // A peaking biquad (Robert Bristow-Johnson's cookbook), run on an impulse.
    const double pi = std::acos(-1.0), w = 2 * pi * hertz / rate, a = std::pow(10, db / 40);
    const double alpha = std::sin(w) / (2 * q), a0 = 1 + alpha / a;
    const double b0 = (1 + alpha * a) / a0, b1 = -2 * std::cos(w) / a0, b2 = (1 - alpha * a) / a0,
                 a1 = b1, a2 = (1 - alpha / a) / a0;
    std::vector<float> h(length);
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    for (std::size_t t = 0; t < length; ++t) {
        const double x = t == 0 ? 1 : 0, y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1;
        x1 = x;
        y2 = y1;
        y1 = y;
        h[t] = static_cast<float>(y);
    }
    return h;
}
// The Manual gain in decibels in the window's "set Manual gain to −4.9 dB or
// lower", or nothing.
std::optional<double> recommended_db(const std::string& note) {
    const std::string start = "set Manual gain to ";
    const auto at = note.find(start);
    if (at == std::string::npos)
        return std::nullopt;
    auto number = note.substr(at + start.size());
    number = number.substr(0, number.find(" dB"));
    if (number.starts_with("\u2212")) // −, the minus sign the window shows.
        number = "-" + number.substr(3);
    return std::stod(number);
}
void boosting_impulse(const fs::path& dir) {
    constexpr std::size_t length = 16384;
    const std::vector<std::vector<float>> h{peaking(60, 12, 1, length),
                                            peaking(3000, 9, 2, length)};
    std::vector<Taps> taps(2);
    for (std::size_t c = 0; c < 2; ++c)
        for (std::size_t t = 0; t < length; ++t)
            if (h[c][t] != 0)
                taps[c][t] = h[c][t];
    wave(dir / "boost.wav", rate, taps, length);
    const HostLayout host{rate, 2, 2};
    Loaded l;
    choose(l, dir / "boost.wav", host);
    // The window's advice in Manual at 0 dB.
    HostReportFacts facts;
    facts.format = "Journey #1";
    facts.host = host;
    facts.max_frames = 64;
    facts.running = true;
    std::string note;
    {
        const auto report = host_report(l.filter, facts);
        for (const auto& line : report.audio)
            if (line.label == "Theoretical peak")
                note = line.note;
    }
    const auto manual_db = recommended_db(note);
    require(manual_db.has_value(), "the window recommends no Manual gain: " + note);
    // The worst input for each output: the signs of its taps, time-reversed,
    // ending at frame `at`, where the output peaks.
    const std::size_t at = length - 1 + 64;
    std::vector<Taps> worst(2);
    double bound = 0;
    for (std::size_t c = 0; c < 2; ++c) {
        double sum = 0;
        for (std::size_t k = 0; k < length; ++k) {
            worst[c][at - k] = h[c][k] < 0 ? -1.f : 1.f;
            sum += std::abs(double(h[c][k]));
        }
        bound = std::max(bound, sum);
    }
    require(std::abs(20 * std::log10(bound) + *manual_db) < .1 + 1e-9,
            "the recommendation " + std::to_string(*manual_db) + " dB is not the bound's " +
                std::to_string(-20 * std::log10(bound)) + " dB rounded down");
    // The loudest sample of either output.
    const auto loudest = [&](const HostSettings& settings) {
        const auto out = play(*l.playback, host, worst, at + 64, 64, {}, settings);
        double peak = 0;
        for (const auto& c : out)
            for (const float x : c)
                peak = worst_of(peak, std::abs(double(x)));
        return peak;
    };
    // Float rounding: the transforms' sums of 16384 taps.
    constexpr double rounding = 1e-5;
    HostSettings manual;
    manual.gain_db = *manual_db;
    const auto at_advice = loudest(manual);
    require(at_advice <= 1 + rounding && at_advice > std::pow(10, -.1 / 20) - rounding,
            "at the recommended Manual gain the worst input peaks at " + std::to_string(at_advice));
    manual.mix = .5;
    const auto half_mix = loudest(manual);
    require(half_mix <= 1 + rounding && half_mix > .99,
            "with Mix at half the worst input peaks at " + std::to_string(half_mix));
    HostSettings over;
    over.gain_db = *manual_db + .1;
    const auto clipped = loudest(over);
    require(clipped > 1, "0.1 dB above the recommendation the worst input peaks only at " +
                             std::to_string(clipped));
    HostSettings clip_safe;
    clip_safe.gain_mode = GainMode::no_clipping;
    const auto safe = loudest(clip_safe);
    require(safe <= 1 + rounding && safe > 1 - rounding,
            "in Clip-safe the worst input peaks at " + std::to_string(safe));
    // A full-scale sine at the left boost's 60 Hz, for a second.
    std::vector<Taps> sine(2);
    const double pi = std::acos(-1.0);
    for (std::size_t t = 0; t < std::size_t{rate}; ++t)
        sine[0][t] = static_cast<float>(std::sin(2 * pi * 60 * double(t) / rate));
    manual.mix = 1;
    const auto out = play(*l.playback, host, sine, rate, 64, {}, manual);
    double sine_peak = 0;
    for (const float x : out[0])
        sine_peak = worst_of(sine_peak, std::abs(double(x)));
    require(sine_peak <= 1, "the 60 Hz sine clips at " + std::to_string(sine_peak));
    std::cout << "boosting filter: bound " << 20 * std::log10(bound)
              << " dB, window recommends Manual " << *manual_db << " dB; worst input peaks at "
              << 20 * std::log10(at_advice) << " dB there, " << 20 * std::log10(half_mix)
              << " dB with Mix at half, " << 20 * std::log10(clipped) << " dB 0.1 dB above, "
              << 20 * std::log10(safe) << " dB in Clip-safe; a full-scale 60 Hz sine peaks at "
              << 20 * std::log10(sine_peak) << " dB\n";
}

// (4) A moved IR library: a configuration and its impulse files chosen,
// saved with the project, then moved; the reopened project plays the same
// output, bit for bit, from the filter saved in it.
void moved_library(const fs::path& dir) {
    const auto library = dir / "library", moved = dir / "moved";
    fs::create_directory(library);
    const std::vector<Taps> left{{{2, .75f}, {300, -.25f}}}, right{{{9, .5f}, {401, .125f}}};
    wave(library / "left.wav", rate, left, 512);
    wave(library / "right.wav", rate, right, 512);
    text(library / "room.cfg", "48000 2 2 0\n0 0\n0 0\nleft.wav\n0\n0\n0\nright.wav\n0\n1\n1\n");
    const HostLayout host{rate, 2, 2};
    Loaded l;
    choose(l, library / "room.cfg", host);
    const auto first = play(*l.playback, host, impulses(2), 1000, 64);
    check_routes(first, 2, {{&left[0], 0, 0}, {&right[0], 1, 1}}, "the room as chosen");
    const auto saved = encode_host_state(l.filter.snapshot().view());
    fs::rename(library, moved);
    FilterFileFailure why;
    require(!read_filter_file(detail::utf8_string(library / "room.cfg"), host,
                              detail::libsndfile_files(), why),
            "the configuration still reads from where it was");
    HostFilter reopened;
    std::optional<HostPlayback> installed;
    reopened.load(decode_host_state(saved), host, [&](const HostPlayback& p) { installed = p; });
    require(installed && host_status(reopened, host).status == HostStatus::active,
            "the reopened project does not play its filter");
    require(play(*installed, host, impulses(2), 1000, 64) == first,
            "the reopened project does not play the same output");
}

// (5) Routing: each input's own impulse through a mono filter on each
// channel, a four-channel true-stereo file and a general matrix with input
// and output delays and gains, so crossfeed, a swapped channel or a
// missing path changes a known sample.
void routing(const fs::path& dir) {
    const HostLayout stereo{rate, 2, 2};
    const std::vector<Taps> each{{{3, .5f}}};
    wave(dir / "each.wav", rate, each, 8);
    Loaded mono;
    choose(mono, dir / "each.wav", stereo);
    check_routes(play(*mono.playback, stereo, impulses(2), 200, 64), 2,
                 {{&each[0], 0, 0}, {&each[0], 1, 1}}, "a mono filter on each channel");
    // Channels left to left, left to right, right to left, right to right.
    const std::vector<Taps> hall{{{1, .5f}}, {{2, .25f}}, {{3, -.125f}}, {{4, .0625f}}};
    wave(dir / "true-stereo.wav", rate, hall, 8);
    Loaded four;
    choose(four, dir / "true-stereo.wav", stereo);
    check_routes(play(*four.playback, stereo, impulses(2), 200, 64), 2,
                 {{&hall[0], 0, 0}, {&hall[1], 0, 1}, {&hall[2], 1, 0}, {&hall[3], 1, 1}},
                 "a four-channel file as true stereo");
    // Two inputs to three outputs: a from input 1 to output 1; b from input
    // 1 plus half of input 2 to output 2 and a quarter to output 3; c from
    // input 2 to half of output 1. Input 2 is delayed 2 ms (96 frames),
    // output 3 3 ms (144 frames).
    const std::vector<Taps> a{{{5, 1.f}}}, b{{{9, .5f}}}, c{{{13, -.75f}}};
    wave(dir / "a.wav", rate, a, 16);
    wave(dir / "b.wav", rate, b, 16);
    wave(dir / "c.wav", rate, c, 16);
    text(dir / "matrix.cfg", "48000 2 3 0\n0 2\n0 0 3\n"
                             "a.wav\n0\n0\n0\n"
                             "b.wav\n0\n0 1.5\n1 2.25\n"
                             "c.wav\n0\n1\n0.5\n");
    const HostLayout wide{rate, 2, 3};
    Loaded matrix;
    choose(matrix, dir / "matrix.cfg", wide);
    check_routes(play(*matrix.playback, wide, impulses(2), 400, 64), 2,
                 {{&a[0], 0, 0},
                  {&b[0], 0, 1},
                  {&b[0], 1, 1, .5f, 96},
                  {&b[0], 0, 2, .25f, 144},
                  {&b[0], 1, 2, .125f, 240},
                  {&c[0], 1, 0, .5f, 96}},
                 "a general matrix");
}
} // namespace

// Arguments choose the cases (select_cases()): CTest runs each 30 s reverb
// case as a test of its own and the rest as native.journeys (CI-74).
int main(int argc, char** argv) {
    // A new directory for each run, so that runs side by side never share
    // one: create_directory() makes it only if no other run has.
    const auto base = ::convolver::test::private_temp("convolver-journeys");
    fs::path dir;
    std::vector<convolver::test::Case> cases;
    try {
        for (int n = 0; dir.empty(); ++n)
            if (const auto tried = fs::path(base.string() + "-" + std::to_string(n));
                fs::create_directory(tried))
                dir = tried;
        cases = convolver::test::select_cases(
            {
                {"comparison_refuses_nonfinite", [&] { comparison_refuses_nonfinite(dir); }},
                {"long_reverb_64", [&] { long_reverb_small_buffers(dir, 64); }},
                {"long_reverb_128", [&] { long_reverb_small_buffers(dir, 128); }},
                {"list_after_rate_change", [&] { list_after_rate_change(dir); }},
                {"list_reload", [&] { list_reload(dir); }},
                {"estimated_long_reverb", [&] { estimated_long_reverb(dir); }},
                {"moved_library", [&] { moved_library(dir); }},
                {"routing", [&] { routing(dir); }},
                {"boosting_impulse", [&] { boosting_impulse(dir); }},
            },
            argc, argv);
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        std::error_code ec;
        if (!dir.empty())
            fs::remove_all(dir, ec);
        return 1;
    }
    const auto failed = convolver::test::run_cases(cases);
    std::error_code ec;
    fs::remove_all(dir, ec);
    if (failed)
        return 1;
    std::cout << "journey tests passed\n";
}
