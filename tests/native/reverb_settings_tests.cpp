// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-14, EDGE-26, EDGE-13: Match loudness, Width and Report filter delay:
// which filters each acts on, what a processor plays with them against a direct
// double-precision reference, that at their defaults nothing changes by a bit,
// and what an instance does when the delay it reports changes.
#include "cases.hpp"
#include "comparison.hpp"
#include "comparison_edit.hpp"
#include "convolver/host.hpp"
#include "gain_rules.hpp"
#include "host_instance.hpp"
#include "host_log.hpp"
#include "host_report.hpp"
#include "host_report_codec.hpp"
#include "oracle.hpp"
#include "require.hpp"
#include "window_model.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <memory>
#include <numbers>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

using namespace convolver;
namespace {
using ::convolver::test::require;
using Kind = FilterDelay::Kind;
using Taps = std::vector<float>;
using Sound = std::vector<std::vector<float>>; // One run of samples a channel.
constexpr HostLayout stereo{48000, 2, 2};

// Each channel through its own taps.
Configuration straight(const std::vector<Taps>& taps, int rate = 48000) {
    Configuration c{rate, taps.size(), taps.size(), 0, {}, {}, {}};
    for (std::size_t i = 0; i < taps.size(); ++i)
        c.paths.push_back({taps[i], {{i, 1}}, {{i, 1}}});
    return c;
}
// Left to left, left to right, right to left, right to right.
Configuration true_stereo(const std::vector<Taps>& taps, int rate = 48000) {
    Configuration c{rate, 2, 2, 0, {}, {}, {}};
    for (std::size_t i = 0; i < 4; ++i)
        c.paths.push_back({taps[i], {{i / 2, 1}}, {{i % 2, 1}}});
    return c;
}
Taps reverb(std::size_t frames, unsigned seed, double level = .1) {
    std::mt19937 random(seed);
    std::uniform_real_distribution<double> noise(-level, level);
    Taps taps(frames);
    for (std::size_t t = 0; t < frames; ++t)
        taps[t] = static_cast<float>(
            noise(random) * std::exp(-5. * static_cast<double>(t) / static_cast<double>(frames)));
    return taps;
}
// A linear-phase low pass whose middle is `half` frames in.
Taps linear_phase(std::size_t half, double cutoff = .1, double gain = 1) {
    Taps taps(2 * half + 1);
    for (std::size_t t = 0; t < taps.size(); ++t) {
        const double x = static_cast<double>(t) - static_cast<double>(half);
        const double window =
            .5 + .5 * std::cos(std::numbers::pi * x / (static_cast<double>(half) + 1));
        const double sinc =
            x == 0 ? 2 * cutoff
                   : std::sin(2 * std::numbers::pi * cutoff * x) / (std::numbers::pi * x);
        taps[t] = static_cast<float>(gain * window * sinc);
    }
    return taps;
}
Sound noise(std::size_t channels, std::size_t frames, unsigned seed = 7) {
    std::mt19937 random(seed);
    std::uniform_real_distribution<float> sample(-.5f, .5f);
    Sound s(channels, std::vector<float>(frames));
    for (auto& c : s)
        for (auto& v : c)
            v = sample(random);
    return s;
}
Sound play(HostProcessor& p, const Sound& in, std::size_t outputs, std::size_t block = 128) {
    const auto frames = in.front().size();
    Sound out(outputs, std::vector<float>(frames));
    for (std::size_t at = 0; at < frames; at += block) {
        std::vector<const float*> from;
        std::vector<float*> to;
        for (const auto& c : in)
            from.push_back(c.data() + at);
        for (auto& c : out)
            to.push_back(c.data() + at);
        require(p.process(from, to, std::min(block, frames - at)), "a call was refused");
    }
    return out;
}
HostPlayback playback(const Configuration& c) {
    auto p = filter_playback(c);
    p.gains = filter_gains(c);
    p.own_delay_frames = filter_delay(c).reported();
    return p;
}
HostSettings plain(std::size_t latency = 0) {
    HostSettings s;
    s.latency = latency;
    return s;
}
Sound played(const Configuration& c, const HostSettings& s, const Sound& in) {
    HostProcessor p(playback(c), 128, s);
    return play(p, in, c.output_channels);
}
double peak(const Sound& s) {
    double most = 0;
    for (const auto& c : s)
        for (const auto v : c)
            most = std::max(most, std::abs(static_cast<double>(v)));
    return most;
}

void delay_found() {
    const auto of = [](const Configuration& c) { return filter_delay(c); };
    const auto found = [&](const Configuration& c, Kind kind, std::size_t frames,
                           const char* what) {
        const auto d = of(c);
        require(d.kind == kind && d.frames == frames && d.reported() == frames, what);
    };
    const auto long_one = linear_phase(1000);
    found(straight({long_one, long_one}), Kind::shared, 1000, "a linear-phase filter");
    require(of(straight({long_one, long_one})).loudest == 1000, "its loudest sample");
    // An even count of taps: the middle is between two samples, rounded down.
    Taps even(100);
    for (std::size_t t = 0; t < 50; ++t)
        even[t] = even[99 - t] = static_cast<float>(t * t);
    found(straight({even}), Kind::shared, 49, "a middle between two samples");
    found(straight({{1.f}}), Kind::shared, 0, "a gain");
    Taps late(481);
    late.back() = -.5f;
    found(straight({late, late}), Kind::shared, 480, "a delay");
    // Written as 16-bit samples with dither, which mirrors no more.
    auto written = long_one;
    std::mt19937 random(3);
    std::uniform_real_distribution<double> dither(-.5, .5);
    for (auto& v : written)
        v = static_cast<float>(
            std::round(32768. * static_cast<double>(v) + dither(random) + dither(random)) / 32768.);
    require(written != long_one, "the dither changed nothing");
    found(straight({written, long_one}), Kind::shared, 1000, "a linear-phase 16-bit file");
    // Quiet taps far behind it, or before it, within what may not mirror.
    for (const std::size_t taps : {std::size_t{4095}, std::size_t{4096}}) {
        for (const bool smooth : {false, true})
            for (const bool behind : {true, false}) {
                Taps one(taps);
                for (std::size_t t = 0; t < taps; ++t) {
                    const double x = (static_cast<double>(t) - static_cast<double>(taps - 1) / 2) /
                                     (smooth ? 200 : 2);
                    one[t] = static_cast<float>(std::exp(-x * x / 2));
                }
                double energy = 0;
                for (const double v : one)
                    energy += v * v;
                Taps quiet(150000, static_cast<float>(std::sqrt(energy * 4e-5 / 150000)));
                std::size_t middle = (taps - 1) / 2;
                if (behind) {
                    one.insert(one.end(), quiet.begin(), quiet.end());
                } else {
                    quiet.resize(60000);
                    one.insert(one.begin(), quiet.begin(), quiet.end());
                    middle += quiet.size();
                }
                found(straight({one, one}), Kind::shared, middle,
                      "a linear-phase filter with a quiet tail");
            }
    }
    // Two equal peaks: neither is the middle, and most of the energy is far from it.
    Taps twins(3001);
    twins[500] = twins[2500] = 1;
    twins[1500] = .01f;
    twins[2900] = .009f;
    found(straight({twins}), Kind::shared, 1500, "two peaks about a middle");
    twins[2900] = .05f;
    found(straight({twins}), Kind::uneven, 0, "a tail too loud to leave out");
    // Long ones that hardly change from tap to tap, padded with silence, which
    // take the search longest: every route has the delay one alone has.
    for (const bool sine : {false, true})
        for (const float nudge : {1.f, .99f}) {
            constexpr std::size_t second = 48000;
            Taps padded(3 * second);
            for (std::size_t t = 0; t < second; ++t)
                padded[second + t] =
                    sine ? static_cast<float>(
                               1e-4 * std::sin(std::numbers::pi * (static_cast<double>(t) + .5) /
                                               static_cast<double>(second)))
                         : 1e-4f;
            padded[second + 1] *= nudge;
            for (const std::size_t channels : {1U, 2U, 8U})
                found(straight(std::vector<Taps>(channels, padded)), Kind::shared, 71999,
                      "a long flat filter on each channel");
        }
    // Low-pass filters written as 16-bit samples: a sample more or less hardly
    // changes how they mirror.
    for (unsigned seed = 1; seed < 9; ++seed) {
        Taps low(4001);
        for (std::size_t t = 0; t < low.size(); ++t) {
            const double x = (static_cast<double>(t) - 2000) / 300;
            low[t] = static_cast<float>(.02 * std::exp(-x * x / 2));
        }
        std::mt19937 noise(seed);
        std::vector<Taps> two{low, low};
        for (auto& one : two)
            for (auto& v : one)
                v = static_cast<float>(
                    std::round(32768. * static_cast<double>(v) + dither(noise) + dither(noise)) /
                    32768.);
        found(straight(two), Kind::shared, 2000, "a low-pass filter in a 16-bit file");
    }
    found(straight({reverb(4000, 1), reverb(4000, 2)}), Kind::uneven, 0, "a reverb");
    found(straight({long_one, reverb(4000, 2)}), Kind::uneven, 0, "a reverb on one side");
    require(of(straight({{0.f}, {0.f}})).kind == Kind::silent, "silence");

    // A crossover from two files, whose .cfg makes up the difference, and one
    // that does not.
    auto crossover = straight({linear_phase(1000), linear_phase(400, .3)});
    found(crossover, Kind::routes_differ, 0, "drivers at different times");
    crossover.output_delays = {0, 600};
    found(crossover, Kind::shared, 1000, "drivers lined up by a delay");
    crossover.input_delays = {50, 50};
    found(crossover, Kind::shared, 1050, "a delay on every input");
    // A feed as quiet as an unused cell's dither does not count.
    auto matrix = true_stereo({long_one, Taps(20, 1e-7f), Taps(20, 1e-7f), long_one});
    found(matrix, Kind::shared, 1000, "a matrix with dither in the cells it does not use");
    matrix = true_stereo({long_one, linear_phase(300), linear_phase(300), long_one});
    found(matrix, Kind::routes_differ, 0, "a matrix whose cells differ");

    Taps two_seconds(96001);
    two_seconds.back() = 1;
    found(straight({two_seconds}), Kind::shared, 96000, "2 s");
    two_seconds.back() = 0;
    two_seconds.push_back(1);
    found(straight({two_seconds}), Kind::too_long, 0, "more than 2 s");
    require(no_filter_delay_reason(of(straight({two_seconds}))) == "it is longer than 2 seconds" &&
                no_filter_delay_reason(of(straight({{1.f}}))).empty(),
            "the reasons");
}

// ROBUST-75: what the delay does not depend on. Each filter has the same one
// however its channels are numbered, its paths ordered and written, and
// whatever a route that does not count (own_input_share) holds.
void delay_decided_by_the_filter() {
    struct Route {
        Taps taps;
        std::size_t input, output;
    };
    const auto routed = [](const std::vector<Route>& routes, std::size_t inputs,
                           std::size_t outputs) {
        Configuration c{48000, inputs, outputs, 0, {}, {}, {}};
        for (const auto& r : routes)
            c.paths.push_back({r.taps, {{r.input, 1}}, {{r.output, 1}}});
        return c;
    };
    const auto same = [](const Configuration& c, const FilterDelay& d, const std::string& what) {
        const auto found = filter_delay(c);
        require(found == d, what + ": " + std::to_string(static_cast<int>(found.kind)) + ", " +
                                std::to_string(found.frames) + " frames, loudest at " +
                                std::to_string(found.loudest));
    };
    // `either` mirrors as well about 1,023.5 frames as about 1,024; `first`
    // only about 1,023.5 and `second` only about 1,024.
    Taps either(2048, 1);
    either[0] = .5f;
    const Taps first(2048, 1);
    Taps second(2049, 1);
    const Taps quiet(2048, 1e-4f);
    same(routed({{either, 0, 0}}, 1, 1), {Kind::shared, 1023, 1}, "the earlier of two as good");
    for (const bool swapped : {false, true}) {
        const std::size_t a = swapped, b = !swapped;
        same(routed({{either, a, 0}, {first, b, 0}}, 2, 1), {Kind::shared, 1023, 0},
             "the middle that suits both");
        same(routed({{either, a, 0}, {second, b, 0}}, 2, 1), {Kind::shared, 1024, 0},
             "the later middle, as only that suits both");
        same(routed({{either, a, 0}, {quiet, b, 0}}, 2, 1), {Kind::shared, 1023, 1},
             "a quiet route beside it");
        // A whole frame apart, each slow enough to mirror about both.
        same(routed({{linear_phase(1000, .0005), a, a}, {linear_phase(1001, .0005), b, b}}, 2, 2),
             {Kind::shared, 1000, 1000}, "two slow ones a frame apart");
        same(routed({{linear_phase(1000, .0005), a, a}, {linear_phase(1002, .0005), b, b}}, 2, 2),
             {Kind::shared, 1001, 1000}, "halfway between two slow ones");
        same(routed({{linear_phase(1000), a, a}, {linear_phase(1001), b, b}}, 2, 2),
             {Kind::routes_differ, 0, 1000}, "two sharp ones a frame apart");
        same(routed({{linear_phase(1000), a, a}, {reverb(4000, 2), b, b}}, 2, 2),
             {Kind::uneven, 0,
              filter_delay(straight({linear_phase(1000), reverb(4000, 2)})).loudest},
             "a reverb on one side");
    }
    // Two middles exactly as good, whatever the rounding at each place: the
    // earlier one.
    for (std::size_t n = 1400; n < 5000; n += 2)
        for (const std::size_t late : {0U, 1U, 17U, 333U}) {
            Taps flat(late + n, .37f);
            std::fill_n(flat.begin(), late, 0.f);
            flat[late] /= 2;
            same(routed({{flat, 0, 0}}, 1, 1), {Kind::shared, late + (n - 1) / 2, late + 1},
                 "two middles as good, " + std::to_string(n) + " taps");
        }
    // A slow response at the highest rate, whose middles differ least.
    Taps slowest(3000001);
    for (std::size_t t = 0; t < slowest.size(); ++t)
        slowest[t] = static_cast<float>(
            .5 - .5 * std::cos(2 * std::numbers::pi * static_cast<double>(t + 1) / 3000002));
    const auto slow_one = filter_delay(straight({slowest}, 768000));
    require(slow_one.kind == Kind::shared && slow_one.frames == 1500000, "a slow response");
    // One that takes long to search, and does not count, before one whose
    // middle its energies alone do not show.
    Taps slow(400000), wanted(36001);
    std::mt19937 random(4);
    std::uniform_real_distribution<double> sample(-1, 1);
    for (std::size_t t = 0; t < slow.size(); ++t) {
        const double x = (static_cast<double>(t) - 200000) / 20000;
        slow[t] = static_cast<float>(1e-5 * (std::exp(-x * x / 2) + 1.5e-3 * sample(random)));
    }
    for (std::size_t t = 0; t <= 18000; ++t)
        wanted[t] = wanted[36000 - t] = static_cast<float>(sample(random));
    for (std::size_t t = 0; t < 9000; ++t)
        wanted[t] += wanted[t] > 0 ? .015f : -.015f;
    const auto alone = filter_delay(routed({{wanted, 0, 0}}, 1, 1));
    require(alone.kind == Kind::shared && alone.frames == 18000, "a filter alone");
    same(routed({{slow, 0, 0}, {wanted, 1, 0}}, 2, 1), alone, "after one that takes long");
    same(routed({{wanted, 0, 0}, {slow, 1, 0}}, 2, 1), alone, "before one that takes long");

    // Any filter: its channels in another order, its paths in another order and
    // each written as two, its delays at the other end or as silence, and quiet
    // routes in the cells it does not use.
    unsigned kinds = 0;
    const auto below = [&](std::size_t n) {
        return std::uniform_int_distribution<std::size_t>(0, n - 1)(random);
    };
    for (unsigned round = 0; round < 150; ++round) {
        const std::size_t channels = 2 + below(3), half = 40 + below(400);
        std::vector<Route> routes;
        for (std::size_t o = 0; o < channels; ++o) {
            auto taps = linear_phase(half + (round % 3 == 0 ? below(2) : 0),
                                     .002 * static_cast<double>(1 + below(100)));
            if (below(3) == 0) // About a middle half a sample earlier.
                taps.erase(taps.begin());
            if (round % 5 == 0 && o == 0)
                taps = reverb(300, round);
            routes.push_back({std::move(taps), o, o});
        }
        const std::size_t late = below(50);
        auto c = routed(routes, channels, channels);
        c.input_delays.assign(channels, late);
        const auto expected = filter_delay(c);
        kinds |= 1U << static_cast<unsigned>(expected.kind);
        const auto name = "round " + std::to_string(round) + ", ";

        std::vector<std::size_t> to(channels);
        for (std::size_t i = 0; i < channels; ++i)
            to[i] = i;
        std::ranges::shuffle(to, random);
        auto moved = c;
        for (auto& p : moved.paths) {
            p.inputs[0].channel = to[p.inputs[0].channel];
            p.outputs[0].channel = to[p.outputs[0].channel];
        }
        std::ranges::shuffle(moved.paths, random);
        same(moved, expected, name + "channels in another order");

        auto written = c;
        written.input_delays.clear();
        written.output_delays.assign(channels, late);
        for (std::size_t i = 0; i < channels; ++i) {
            written.paths[i].inputs[0].gain = .25f;
            auto rest = written.paths[i];
            rest.inputs[0].gain = -.75f;
            rest.outputs[0].gain = -1;
            written.paths.push_back(std::move(rest));
        }
        same(written, expected, name + "each path as two");
        auto padded = c;
        padded.input_delays.clear();
        for (auto& p : padded.paths) {
            p.impulse.insert(p.impulse.begin(), late, 0.f);
            p.impulse.insert(p.impulse.end(), below(300), 0.f);
        }
        same(padded, expected, name + "delays as silence");

        auto matrix = c;
        for (std::size_t o = 0; o < channels; ++o)
            for (std::size_t i = 0; i < channels; ++i)
                if (i != o)
                    matrix.paths.push_back({reverb(500, round, 1e-6), {{i, 1}}, {{o, 1}}});
        same(matrix, expected, name + "quiet routes in the other cells");
    }
    require(kinds == (1U << static_cast<unsigned>(Kind::shared) |
                      1U << static_cast<unsigned>(Kind::uneven) |
                      1U << static_cast<unsigned>(Kind::routes_differ)),
            "the random filters do not reach every answer");
}

// ROBUST-76: the first response has energy 9999. A feed of energy 1
// reaches exactly the -40 dB cutoff. With energy 1 + 2^-52 instead it
// counts if 9999 * 2^-52 > quiet * 2^-42, i.e. for up to nine quiet
// routes. All of them can round away when the loudest is counted first.
void delay_feed_threshold() {
    const auto check = [](float extra, std::size_t quiet, Kind expected) {
        // The other outputs are fed by their own inputs at frame 3.
        // Only input 0 to output 0 can disqualify the dry path. If it
        // counts it also disagrees with every other feed's delay.
        const auto count = quiet + 2;
        auto c = straight(std::vector<Taps>(count, {0, 0, 0, 1}));
        c.paths.front().impulse = {1, extra};
        for (std::size_t i = 1; i < count; ++i)
            c.paths.push_back(
                {i == 1 ? Taps{9, 3, 3, 99, 3, 3, 9} : Taps{0x1p-21f}, {{i, 1}}, {{0, 1}}});
        for (std::size_t shift = 0; shift < count - 1; ++shift) {
            const auto where = "feed threshold with " + std::to_string(quiet) +
                               " quiet routes, rotation " + std::to_string(shift);
            require(filter_playback(c).dry == (expected == Kind::routes_differ), "dry: " + where);
            const auto d = filter_delay(c);
            require(d.kind == expected && d.frames == (expected == Kind::shared ? 3u : 0u) &&
                        d.loudest == 3,
                    "delay: " + where);
            for (std::size_t i = count; i < c.paths.size(); ++i) {
                auto& input = c.paths[i].inputs.front().channel;
                input = input % (count - 1) + 1;
            }
        }
    };
    check(0, 0, Kind::shared);
    check(0x1p-26f, 0, Kind::routes_differ);
    check(0x1p-26f, 9, Kind::routes_differ);
    check(0x1p-26f, 10, Kind::shared);
    check(0x1p-26f, 12, Kind::shared);
    check(0x1p-24f, 12, Kind::routes_differ);
}

// Reference for two separate outputs. Enumerate every half sample. Sum
// (tap - mirror)^2 directly, including both sides of the zero padding,
// without the energy bounds, FFT or candidate lists of filter_delay().
void delay_against_direct() {
    const auto shares = [](const Taps& taps) {
        double energy = 0;
        for (double x : taps)
            energy += x * x;
        std::vector<double> result(2 * taps.size() - 1);
        for (std::size_t m = 0; m < result.size(); ++m) {
            double error = 0;
            for (std::size_t i = 0; i < taps.size(); ++i) {
                const double x = taps[i];
                if (m < i || m - i >= taps.size()) {
                    error += 2 * x * x;
                } else {
                    const double difference = x - taps[m - i];
                    error += difference * difference;
                }
            }
            result[m] = error / (4 * energy);
        }
        return result;
    };
    for (const std::size_t half : {43u, 173u, 601u}) {
        const auto a = linear_phase(half, .001);
        const auto left = shares(a);
        for (const std::size_t shift : {0u, 1u, 3u, 20u}) {
            auto b = linear_phase(half, .003);
            b[half / 3] += shift == 20 ? .003f : .00025f;
            b.insert(b.begin(), shift, 0);
            const auto right = shares(b);
            std::vector<double> worst(left.size());
            for (std::size_t m = 0; m < left.size(); ++m)
                worst[m] = std::max(left[m], right[m]);
            const double least = std::ranges::min(worst);
            const auto best = std::ranges::find_if(
                worst, [least](double s) { return s <= 1e-4 && s <= least + 1e-14; });
            const auto expected = std::ranges::min(right) > 1e-4 ? Kind::uneven
                                  : least > 1e-4                 ? Kind::routes_differ
                                                                 : Kind::shared;
            const auto c = straight({a, b});
            const auto d = filter_delay(c);
            require(d.kind == expected &&
                        d.frames == (expected == Kind::shared
                                         ? static_cast<std::size_t>(best - worst.begin()) / 2
                                         : 0),
                    "delay against direct reflection at " + std::to_string(half) + ", shift " +
                        std::to_string(shift));
        }
    }
}

void which_are_matched() {
    require(plays_a_sound_file(straight({{1.f}})) && plays_a_sound_file(straight({{1.f}, {1.f}})) &&
                plays_a_sound_file(true_stereo({{1.f}, {.1f}, {.1f}, {1.f}})),
            "sound files used directly");
    auto delayed = straight({{1.f}, {1.f}});
    delayed.output_delays = {0, 10};
    auto gained = straight({{1.f}, {1.f}});
    gained.paths[0].outputs[0].gain = .5f;
    Configuration crossover{48000, 2, 4, 0, {}, {}, {}};
    for (std::size_t o = 0; o < 4; ++o)
        crossover.paths.push_back({{.5f}, {{o % 2, 1}}, {{o, 1}}});
    for (const auto& c : {delayed, gained, crossover})
        require(!plays_a_sound_file(c) && !filter_gains(c).level_db &&
                    match_loudness_db(filter_gains(c)) == 0,
                "a configuration plays as it was designed");
    require(!filter_gains(straight({{0.f}})).level_db, "a silent file has no level");

    // At every rate and with 1, 2 and true stereo's 4 files the filter then
    // plays pink noise as loud as as many inputs unfiltered.
    double worst = 0;
    for (const int rate : {44100, 48000, 96000})
        for (const std::size_t files : {1U, 2U, 4U}) {
            std::vector<Taps> taps;
            for (std::size_t i = 0; i < files; ++i)
                taps.push_back(reverb(static_cast<std::size_t>(rate) / 4, unsigned(i) + 1, .3));
            auto c = files == 4 ? true_stereo(taps, rate) : straight(taps, rate);
            const auto gains = filter_gains(c);
            require(gains.level_db && *gains.level_db > 6, "a loud reverb");
            const auto gain = std::pow(10., match_loudness_db(gains) / 20);
            for (auto& p : c.paths)
                for (auto& v : p.impulse)
                    v = static_cast<float>(gain * v);
            worst =
                std::max(worst, std::abs(*pink_level_db(c) - channels_level_db(c.input_channels)));
        }
    std::cout << "Match loudness: worst level difference " << worst << " dB\n";
    require(worst < .001, "a matched reverb is not as loud as its input");
    // A very quiet one is turned up by 24 dB and no more.
    const auto quiet = filter_gains(straight({{.01f}}));
    require(std::abs(*quiet.level_db + 40) < .001 && match_loudness_db(quiet) == max_match_db,
            "a quiet file is turned up too far");
}

// The gain that plays, in each Gain mode, and as its ramp ends.
void match_played() {
    const auto c = straight({reverb(2000, 1, .5), reverb(2000, 2, .5)});
    const auto gains = filter_gains(c);
    const auto in = noise(2, 4096);
    auto s = plain();
    s.gain_db = -3;
    const auto before = played(c, s, in);
    s.match_loudness = true;
    require(std::abs(*applied_gain_db(s, gains) - (-3 - *gains.level_db)) < 1e-9, "the gain found");
    const auto matched = played(c, s, in);
    const double gain = std::pow(10., match_loudness_db(gains) / 20);
    double worst = 0;
    for (std::size_t o = 0; o < 2; ++o)
        for (std::size_t t = 0; t < in[0].size(); ++t)
            worst = std::max(worst, std::abs(double(matched[o][t]) - gain * double(before[o][t])));
    require(worst < 2e-7 * peak(before), "the gain played");
    for (const auto mode : {GainMode::estimate, GainMode::no_clipping}) {
        s.gain_mode = mode;
        const auto on = played(c, s, in);
        s.match_loudness = false;
        require(on == played(c, s, in), "Match loudness acts in Manual only");
        s.match_loudness = true;
    }

    // Turned on and off while it plays: no step, and exact afterwards.
    const auto flat = straight({{4.f}, {4.f}});
    HostProcessor p(playback(flat), 128, plain());
    const Sound ones(2, std::vector<float>(1024, .1f));
    (void)play(p, ones, 2);
    float last = .4f;
    for (const bool on : {true, false}) {
        p.set_match_loudness(on);
        const auto heard = play(p, ones, 2);
        for (const auto v : heard[0]) {
            require(std::abs(v - last) < .006f, "Match loudness steps");
            last = v;
        }
        require(std::abs(last - (on ? .1f : .4f)) < 1e-6f, "Match loudness ends elsewhere");
    }
}

void match_from_the_window() {
    FilterGains loud;
    loud.level_db = 27.9;
    loud.estimate_db = -31;
    MatchGain matched{.sets = true, .keeps_db = match_loudness_db(loud)};
    HostSettings s;
    require(too_loud_db(s, loud) == 31, "a loud file");
    s.gain_db = -6;
    s.gain_mode = GainMode::estimate;
    const auto on = with_match_loudness(s, matched, true);
    require(on.match_loudness && on.gain_mode == GainMode::set && on.gain_db == 0,
            "ticking it makes Gain Manual at 0 dB");
    require(!too_loud_db(on, loud), "a matched file is not too loud");
    require(too_loud_db(on, FilterGains{-31, {}, false, false, {}}) == 31,
            "a loud configuration is not matched, so it still is");
    auto off = with_match_loudness(on, matched, false);
    require(!off.match_loudness &&
                std::abs(*applied_gain_db(off, loud) - *applied_gain_db(on, loud)) < 1e-9,
            "clearing it changes the level heard");
    auto automatic = on;
    automatic.gain_mode = GainMode::no_clipping;
    off = with_match_loudness(automatic, matched, false);
    require(off.gain_db == on.gain_db && off.gain_mode == GainMode::no_clipping,
            "clearing it in Auto changes nothing else");
    matched.keeps_db = -130;
    const auto refused = with_match_loudness(on, matched, false);
    require(refused.match_loudness && refused.gain_db == on.gain_db,
            "clearing the box would make the filter louder");
    s.match_loudness = false;
    const auto crossover = with_match_loudness(s, {}, true);
    require(crossover.match_loudness && crossover.gain_mode == s.gain_mode &&
                crossover.gain_db == s.gain_db,
            "a filter that is not matched changes its gain");
}

// What the window says under Gain once the box changed it.
void match_note_under_gain() {
    const auto ticked = [](GainMode mode, double gain, std::optional<double> match, bool on) {
        ManualGainNote note;
        note.read(3, mode, -31., static_cast<double>(mode), gain, !on);
        const auto chosen = note.match_loudness(
            match ? MatchGain{.sets = true, .keeps_db = *match} : MatchGain{}, on);
        require(!chosen.refused && chosen.note == note.text() &&
                    chosen.gain_db.has_value() == !chosen.note.empty(),
                "a note without a change, or a change without one");
        if (chosen.gain_db) {
            note.read(3, GainMode::set, {}, 0, *chosen.gain_db, on);
            require(note.text() == chosen.note, "the note went with its own change");
            auto other = note;
            other.read(3, GainMode::set, {}, 0, *chosen.gain_db + 1, on);
            require(other.text().empty(), "the note outlived another Gain");
            note.read(3, GainMode::set, {}, 0, *chosen.gain_db, !on);
            require(note.text().empty(), "the note outlived the setting");
        }
        return chosen;
    };
    const auto says = [](const ManualGain& chosen, double gain, const std::string& note) {
        require(chosen.gain_db && std::abs(*chosen.gain_db - gain) < 1e-9 && chosen.note == note,
                "\"" + chosen.note + "\" instead of \"" + note + "\"");
    };
    says(ticked(GainMode::set, -6, -27.9, true), 0,
         "Match loudness set Gain to 0 dB. It was \u22126.0 dB.");
    says(ticked(GainMode::no_clipping, 0, -27.9, true), 0,
         "Match loudness set Gain to 0 dB. It was set to Clip-safe.");
    says(ticked(GainMode::set, 0, -27.9, false), -27.9,
         "Gain is \u221227.9 dB, which keeps the level you heard. It was 0.0 dB.");
    says(ticked(GainMode::set, 10, 20, false), 24,
         "Stopped at 24.0 dB: the filter plays 6.0 dB quieter than it did. It was 10.0 dB.");
    says(ticked(GainMode::set, 24, 20, false), 24,
         "Stopped at 24.0 dB: the filter plays 20.0 dB quieter than it did. It was 24.0 dB.");
    for (double db : {min_gain_db, -90.}) {
        ManualGainNote note;
        note.read(3, GainMode::set, {}, 0, db, true);
        const auto keep = note.match_loudness({.sets = true, .keeps_db = -20}, false);
        require(keep.refused && !keep.gain_db &&
                    keep.note.find("Match loudness") != std::string::npos,
                "no explanation for keeping the match");
        note.read(3, GainMode::set, {}, 0, db, true);
        require(note.text() == keep.note, "the refusal vanished on refresh");
        note.read(3, GainMode::set, {}, 0, db, false);
        require(note.text().empty(), "the refusal outlived the match");
    }
    // ROBUST-73: at the minimum the box still clears for a filter that is as
    // loud as its input, whose figure may be a rounding error below 0.
    for (float tap : {1.f, 1.0001f}) {
        const auto c = straight({{tap}, {tap}});
        HostFilter f(8);
        f.load(HostState{c}, stereo, {}, {});
        HostSettings s;
        s.match_loudness = true;
        s.gain_db = min_gain_db;
        const auto match = match_gain(f, s, 2);
        require(match.sets && std::abs(match.keeps_db) < .001, "not a filter as loud as its input");
        const auto off = with_match_loudness(s, match, false);
        require(!off.match_loudness && off.gain_db == min_gain_db, "the box would not clear");
        require(!ticked(GainMode::set, min_gain_db, match.keeps_db, false).gain_db,
                "a change of Gain that changes nothing");
    }
    // The figure given, as the compiler decides its sign, and the tolerance.
    for (double db : {-1.4e-14, -.04, -.06}) {
        HostSettings s;
        s.match_loudness = true;
        s.gain_db = min_gain_db;
        const auto off = with_match_loudness(s, {.sets = true, .keeps_db = db}, false);
        require(off.match_loudness == (db == -.06) && off.gain_db == min_gain_db,
                "clearing at the minimum Gain: " + std::to_string(db));
    }
    // In a blind comparison the note says how far Gain falls short, but not
    // for which filter it falls further.
    for (double db : {24., 10., -6.}) {
        ManualGainNote note;
        note.read(3, GainMode::set, {}, 0, db, true);
        const auto blind = note.match_loudness({.keeps_db = 20, .same_level = false}, false);
        says(
            blind, std::min(db + 20, max_gain_db),
            db == 24
                ? "Stopped at 24.0 dB, at least 20.0 dB short of keeping the level. It was 24.0 dB."
            : db == 10
                ? "Stopped at 24.0 dB, at least 6.0 dB short of keeping the level. It was 10.0 dB."
                : "Gain is 14.0 dB, so that neither filter gets louder. It was "
                  "\u22126.0 dB.");
    }
    says(ticked(GainMode::set, -80, -20, false), -100,
         "Gain is \u2212100.0 dB, which keeps the level you heard. It was \u221280.0 dB.");
    // Nothing to change: Gain is there already, Auto sets it, the filter is
    // not matched, or the host gives no figure.
    require(!ticked(GainMode::set, 0, -27.9, true).gain_db &&
                !ticked(GainMode::estimate, -3, -27.9, false).gain_db &&
                !ticked(GainMode::estimate, -3, {}, true).gain_db &&
                !ticked(GainMode::set, std::nan(""), -27.9, true).gain_db,
            "the box changed Gain");
}

// A filter left alone keeps its level in Gain, which Match loudness still adds
// to; so does Manual taking over from Auto.
void match_and_gain_taken_over() {
    HostSettings s;
    s.match_loudness = true;
    s.gain_db = -2;
    HostSideLevel level{applied_gain_db(s, {{}, {}, false, false, 20.}), -1.5, 0, 0., -20};
    double own = -1.5;
    const auto kept = into_gain(own, level, -1.5, s);
    require(kept && own == 0 && std::abs(kept->gain_db + 3.5) < 1e-9 && kept->match_loudness,
            "the level heard was not kept in Gain");
    const auto c = straight({{8.f}, {8.f}});
    HostFilter f(8);
    f.load(HostState{c}, stereo, {}, {});
    s.gain_mode = GainMode::estimate;
    const auto taken = manual_takeover_db(f, s, 2);
    require(taken.has_value(), "nothing to take over");
    auto manual = s;
    manual.gain_mode = GainMode::set;
    manual.gain_db = *taken;
    require(std::abs(*applied_gain_db(manual, f.gains()) - *applied_gain_db(s, f.gains())) < 1e-9,
            "Manual does not play on at the level heard");
}

// Gain, then Width on the filtered signal, then Mix, against the oracle.
void width_played() {
    const auto c = true_stereo(
        {reverb(300, 1, .3), reverb(280, 2, .2), reverb(310, 3, .2), reverb(290, 4, .3)});
    const auto in = noise(2, 1500);
    std::vector<float> interleaved;
    for (std::size_t t = 0; t < in[0].size(); ++t)
        for (const auto& channel : in)
            interleaved.push_back(channel[t]);
    double worst = 0;
    for (const std::size_t latency : {0U, 64U}) {
        const auto wet = test::oracle(c, interleaved, latency);
        for (const double width : {0., .3, 1., 1.4, 2.})
            for (const double mix : {1., .35}) {
                auto s = plain(latency);
                s.gain_db = -4;
                s.width = width;
                s.mix = mix;
                const auto out = played(c, s, in);
                const double gain = std::pow(10., -4. / 20);
                double most = 0, error = 0;
                for (std::size_t t = 0; t < in[0].size(); ++t) {
                    const double l = gain * wet[2 * t], r = gain * wet[2 * t + 1];
                    const double middle = (l + r) / 2 * (width > 1 ? 1 / width : 1),
                                 side = (l - r) / 2 * (width > 1 ? 1 : width);
                    for (std::size_t o = 0; o < 2; ++o) {
                        const double dry = t < latency ? 0 : double(in[o][t - latency]);
                        const double want =
                            mix * (o ? middle - side : middle + side) + (1 - mix) * dry;
                        most = std::max(most, std::abs(want));
                        error = std::max(error, std::abs(want - double(out[o][t])));
                    }
                }
                worst = std::max(worst, error / most);
                if (width == 0 && mix == 1)
                    require(out[0] == out[1], "at 0% the outputs differ");
            }
    }
    std::cout << "Width: worst error " << worst << " of the output peak\n";
    require(worst < 1e-6, "Width does not play as calculated");
}

void width_left_alone() {
    const auto in = noise(2, 2000);
    const auto stereo_filter = straight({reverb(500, 1), reverb(500, 2)});
    // 100% is not calculated at all.
    HostProcessor p(playback(stereo_filter), 128, plain());
    p.set_width(1);
    p.set_match_loudness(false);
    require(play(p, in, 2) == played(stereo_filter, plain(), in), "100% changes a bit");
    p.set_width(NAN);
    (void)play(p, in, 2);
    // Outputs that are not their own input's, one channel, and four.
    Configuration swapped{48000, 2, 2, 0, {}, {}, {}};
    for (std::size_t o = 0; o < 2; ++o)
        swapped.paths.push_back({reverb(500, unsigned(o)), {{1 - o, 1}}, {{o, 1}}});
    for (const auto& c : {swapped, straight({reverb(500, 1)}),
                          straight({reverb(9, 1), reverb(9, 2), reverb(9, 3), reverb(9, 4)})}) {
        auto s = plain();
        s.width = 0;
        const auto from = noise(c.input_channels, 2000);
        require(played(c, s, from) == played(c, plain(), from),
                "Width acts on a filter it must not");
    }
    // Never play unfiltered sound holds it at 100%.
    auto s = plain();
    s.width = 0;
    HostProcessor held(playback(stereo_filter), 128, s);
    held.set_never_unfiltered(true);
    held.reset();
    require(play(held, in, 2) == played(stereo_filter, plain(), in),
            "Width acts though unfiltered sound may not play");

    // A two-way crossover with one input per driver looks like a stereo
    // filter. Turn protection on during playback, then automate Width.
    const Sound constant(2, std::vector<float>(512, .25f));
    HostProcessor split(playback(straight({{.5f, .5f}, {.5f, -.5f}})), 128, s);
    require(play(split, constant, 2)[1].back() > .1f, "mono did not mix the bands");
    split.set_never_unfiltered(true);
    (void)play(split, constant, 2); // Let the ramp finish.
    for (double width : {2., 0.}) {
        split.set_width(width);
        const auto out = play(split, constant, 2, 17);
        require(peak({out[1]}) < 1e-6 && out[0].back() > .24f,
                "automating Width mixed bass into the protected high output");
    }
}

// At 48 kHz all three controls take 64 frames. Interrupt them together
// after 20 frames, then cross 100% Width and run past the new endpoint.
// A unit filter on the left alone makes both the wet and dry shares known.
void interrupted_ramps() {
    const auto c = straight({{1.f}, {1.f}});
    const auto other = straight({reverb(500, 1), reverb(500, 2)});
    for (const std::size_t block : {1U, 17U, 128U})
        for (const bool cancel : {false, true}) {
            HostProcessor p(playback(c), 128, plain());
            const auto hear = [&](std::size_t n) {
                return play(p, {std::vector<float>(n, .5f), std::vector<float>(n, 0.f)}, 2, block);
            };
            (void)hear(128);
            p.set_gain_db(20 * std::log10(.5));
            p.set_mix(.25);
            p.set_width(0);
            // Also try a switch that never becomes audible. Cancelling
            // it must restore all three ramps where they have reached.
            if (cancel) {
                p.replace(playback(other), 1);
                require(p.select(1), "select the filter that must wait");
            }
            const auto first = hear(20);
            if (cancel)
                require(p.waiting_frames() && p.select(0), "cancel the pending switch");
            p.set_gain_db(0);
            p.set_mix(.75);
            p.set_width(2);
            const auto second = hear(80);
            for (std::size_t t = 0; t < 100; ++t) {
                const auto value = [t](double to, double then) {
                    const double at = 1 + (to - 1) * double(std::min(t + 1, std::size_t{20})) / 64;
                    return t < 20 ? at : std::lerp(at, then, std::min(1., double(t - 19) / 64));
                };
                const double gain = value(.5, 1), mix = value(.25, .75), width = value(0, 2);
                const double mid = .25 / std::max(1., width), side = .25 * std::min(1., width);
                const auto& out = t < 20 ? first : second;
                const auto frame = t < 20 ? t : t - 20;
                require(std::abs(out[0][frame] - (.5 * (1 - mix) + mix * gain * (mid + side))) <
                                1e-6 &&
                            std::abs(out[1][frame] - mix * gain * (mid - side)) < 1e-6,
                        "interrupted Gain, Mix and Width at frame " + std::to_string(t));
            }
        }
}

// Below one, neighbouring floats are 2^-24 apart. Choose a change of
// about 5/8 of that gap per frame. Repeated float addition takes a whole
// gap each time, overshoots the target, then runs backwards on the last frame.
void small_ramps() {
    constexpr double gap = 0x1p-24;
    for (const int rate : {44100, 48000, 96000, 192000, 768000}) {
        const auto frames = (static_cast<std::size_t>(rate) * 64 + 24000) / 48000;
        const std::size_t gaps = frames * 5 / 8; // Whole ones.
        const double target = 1 - static_cast<double>(gaps) * gap;
        // Opposite channels have only side. Invert both so the left wet
        // sample is -1 and its dry sample is +1. Each control is observable.
        const auto filter = filter_playback(straight({{-1.f}, {-1.f}}, rate));
        const Sound input{Taps(frames, 1), Taps(frames, -1)};
        const auto check = [&](const char* name, auto set, double setting, double end) {
            HostProcessor host(filter, 128, plain());
            (void)play(host, input, 2);
            (host.*set)(setting);
            const auto out = play(host, input, 2, 17);
            double previous = -1;
            for (std::size_t t = 0; t < frames; ++t) {
                const double expected = std::lerp(-1., end, double(t + 1) / double(frames));
                const double actual = out[0][t];
                // Mix doubles the rounding error of a single float conversion.
                if (!(previous <= actual && actual <= end && std::abs(actual - expected) <= gap &&
                      out[1][t] == -actual))
                    throw std::runtime_error(std::string(name) + " at " + std::to_string(rate) +
                                             " Hz, frame " + std::to_string(t));
                previous = actual;
            }
            require(previous == end, std::string(name) + " missed the endpoint");
        };
        check("Mix", &HostProcessor::set_mix, target, 1 - 2 * target);
        check("Gain", &HostProcessor::set_gain_db, 20 * std::log10(target), -target);
        check("Width", &HostProcessor::set_width, target, -target);
    }
}

void width_ramps() {
    const auto c = straight({{1.f}, {1.f}});
    HostProcessor p(playback(c), 128, plain());
    const Sound in{std::vector<float>(1024, .5f), std::vector<float>(1024, -.5f)};
    (void)play(p, in, 2);
    float last = .5f;
    for (const double width : {0., 2., 1.}) {
        p.set_width(width);
        const auto heard = play(p, in, 2);
        for (std::size_t t = 0; t < 1024; ++t) {
            require(std::abs(heard[0][t] - last) < .02f, "Width steps");
            last = heard[0][t];
        }
        // Only a side: 0 without it, and as it was from 100% up.
        require(std::abs(last - (width == 0 ? 0.f : .5f)) < 1e-6f, "Width ends elsewhere");
    }
}

// The dry signal is as late as the filter's middle, in Mix and in Bypass, and
// what the host is told is the time at which both come.
void dry_lined_up() {
    const auto taps = linear_phase(700, .2);
    const auto c = straight({taps, taps});
    for (const std::size_t latency : {0U, 256U}) {
        auto s = plain(latency);
        s.report_filter_delay = true;
        HostProcessor p(playback(c), 128, s);
        require(p.latency_frames() == latency && p.filter_delay_frames() == 700 &&
                    p.reported_latency_frames() == latency + 700,
                "the delay reported");
        Sound click(2, std::vector<float>(4096));
        click[0][10] = click[1][10] = 1;
        const auto wet = play(p, click, 2);
        const auto at = 10 + p.reported_latency_frames();
        require(std::abs(wet[0][at] - taps[700]) < 1e-6f &&
                    std::ranges::max_element(wet[0]) - wet[0].begin() ==
                        static_cast<std::ptrdiff_t>(at),
                "the filtered click is not where the host is told");
        for (const bool bypass : {false, true}) {
            HostProcessor dry(playback(c), 128, s);
            dry.set_mix(0);
            dry.set_bypass(bypass);
            dry.reset();
            const auto heard = play(dry, click, 2);
            for (std::size_t t = 0; t < heard[0].size(); ++t)
                require(heard[0][t] == (t == at ? 1.f : 0.f), "the dry click is not there too");
        }
    }
    // Not chosen, or with none to report: as before, bit for bit.
    auto s = plain(64);
    s.mix = .5;
    const auto in = noise(2, 3000);
    const auto uneven = straight({reverb(900, 1), reverb(900, 2)});
    const auto before = played(uneven, s, in);
    s.report_filter_delay = true;
    require(played(uneven, s, in) == before, "a filter without a delay changed");
}

// The processor's own rule for what can replace a filter in place.
void replaced_in_place() {
    const auto first = playback(straight({linear_phase(500), linear_phase(500)}));
    const auto same = playback(straight({linear_phase(500, .3), linear_phase(500, .3)}));
    const auto other = playback(straight({linear_phase(400), linear_phase(400)}));
    auto s = plain();
    HostProcessor off(first, 128, s);
    require(off.same_filter_delay(other) && off.filter_delay_frames() == 0, "not reported");
    require(!off.set_report_filter_delay(true) && off.same_filter_delay(other),
            "turned on without room for the delay");
    s.report_filter_delay = true;
    HostProcessor on(first, 128, s);
    require(on.same_filter_delay(same) && !on.same_filter_delay(other) &&
                !on.set_report_filter_delay(false) && on.set_report_filter_delay(true),
            "reported");
    auto turned_off = other;
    turned_off.settings = plain();
    require(!on.same_filter_delay(turned_off), "settings that turn it off");
    on.publish(on.prepare(same));
    bool threw = false;
    try {
        (void)on.prepare(other);
    } catch (const std::invalid_argument&) {
        threw = true;
    }
    require(threw, "a filter with another delay was prepared in place");
    // With no delay of its own there is nothing to make room for.
    HostProcessor none(playback(straight({{1.f}, {1.f}})), 128, plain());
    require(none.set_report_filter_delay(true) && !none.same_filter_delay(first) &&
                none.set_report_filter_delay(false) && none.same_filter_delay(first),
            "turned on and off with nothing to report");
}

struct Instance {
    HostInstance core{8, "Test #1"};
    HostSettings settings = plain(64);
    int offered = 0;
    Instance() {
        require(core.start(stereo, 128, settings, false), "the start failed");
        core.settling.played();
    }
    auto offer() {
        return [this](std::unique_ptr<HostProcessor> next, const auto&...) noexcept {
            ++offered;
            core.playing.offer(std::move(next));
        };
    }
    HostInstance::Restart restart() const {
        return {.max_frames = 128, .settings = settings};
    }
    HostInstance::Installed load(HostState s, HostRequestKind kind = HostRequestKind::restore,
                                 bool beside = false) {
        HostRequest r;
        r.kind = kind;
        r.source = kind == HostRequestKind::chosen_file ? HostFilterSource::file : r.source;
        r.path = "/music/filter.wav";
        r.beside = beside;
        auto done = core.install(std::move(s), r, stereo, restart(), offer());
        if (done.change.settings)
            settings = *done.change.settings;
        return done;
    }
    bool report(bool on) {
        settings.report_filter_delay = on;
        return core.keeps_timing(settings) ||
               core.change_latency(128, settings, false, nullptr, offer());
    }
    HostInstance::Compared edit(ComparisonEdit e) {
        e.filters = core.filter.filters_number();
        auto done = core.edit_comparison(e, settings, false, stereo, restart(), offer());
        if (done.installed && done.installed->change.settings)
            settings = *done.installed->change.settings;
        return done;
    }
    std::string log() {
        std::string all;
        for (const auto& line : core.lines.take())
            all += line.first + "\n";
        return all;
    }
    std::size_t delay() {
        return core.host()->filter_delay_frames();
    }
};
bool has(const std::string& text, const char* part) {
    return text.find(part) != std::string::npos;
}
HostState holding(std::size_t half, double cutoff = .1) {
    return HostState{straight({linear_phase(half, cutoff), linear_phase(half, cutoff)})};
}

void instance_restarts_for_a_delay() {
    Instance i;
    const HostInstance::Locked locked(i.core);
    require(i.report(true) && i.offered == 0, "an empty instance has nothing to report");
    (void)i.log();
    // The first filter, though the settings stay as they are.
    const auto* before = i.core.host();
    require(i.load(holding(500), HostRequestKind::chosen_file).restarted && i.offered == 1 &&
                i.core.host() != before && i.delay() == 500 &&
                i.core.host()->latency_frames() == 64,
            "the first filter's delay is not reported");
    auto log = i.log();
    require(has(log, "The filter's own delay, 500 frames, is now reported to the host; the sound "
                     "paused briefly"),
            "the delay reported was not logged: ");
    // One with the same delay crossfades, in place.
    before = i.core.host();
    require(!i.load(holding(500, .3), HostRequestKind::chosen_file).restarted &&
                i.core.host() == before && i.offered == 1,
            "a filter with the same delay did not take over in place");
    require(i.load(holding(400), HostRequestKind::chosen_file).restarted && i.delay() == 400,
            "a filter with another delay");
    require(has(i.log(), "The filter delay reported to the host changed from 500 to 400 frames"),
            "the change was not logged");
    require(i.load(HostState{straight({reverb(800, 1), reverb(800, 2)})}).restarted &&
                i.delay() == 0 && i.settings.report_filter_delay,
            "a filter without a delay still has one");
    require(has(i.log(), "The filter's own delay, 400 frames, is no longer reported"),
            "that it went was not logged");
    require(has(settings_words(i.settings, i.core.filter, stereo),
                "filter delay not reported (it is not the same at every frequency)"),
            "the settings in words");

    // A preset that turns it off, beside a filter that has one, and a refused
    // load, which changes nothing.
    i.load(holding(500));
    require(i.delay() == 500, "a restored filter");
    auto off = holding(500);
    off.settings = plain(64);
    require(i.load(std::move(off)).restarted && i.delay() == 0 && !i.settings.report_filter_delay,
            "settings that turn it off");
    require(i.report(true) && i.delay() == 500 && has(i.log(), "is now reported"), "turned on");
    before = i.core.host();
    bool threw = false;
    try {
        i.load(HostState{straight({{1.f}, {1.f}}, 44100)}, HostRequestKind::chosen_file);
    } catch (const std::exception&) {
        threw = true;
    }
    require(i.core.host() == before && i.delay() == (threw ? 500U : 0U), "a refused filter");
    i.core.stop(true);
}

void pair_reports_a_shared_delay() {
    Instance i;
    const HostInstance::Locked locked(i.core);
    i.settings.report_filter_delay = true;
    require(i.core.keeps_timing(i.settings), "nothing to report yet");
    i.load(holding(500), HostRequestKind::chosen_file);
    i.load(holding(400), HostRequestKind::chosen_file, true);
    require(i.core.filter.partner() && i.delay() == 0 &&
                i.core.filter.delay().kind == Kind::filters_differ,
            "two filters with different delays");
    (void)i.log();
    // Match timing makes them the same.
    auto done = i.edit({.kind = ComparisonEdit::Kind::match_timing, .on = true});
    require(done.refused.empty() && done.installed && done.installed->restarted &&
                i.delay() == 500 && i.core.filter.delay().kind == Kind::shared,
            "matched in time they have one delay");
    require(has(i.log(), "500 frames, is now reported"), "that was not logged");
    // Switching between them changes nothing for the host.
    const auto* before = i.core.host();
    const auto partner = i.core.filter.partner()->letter;
    done = i.edit({.kind = ComparisonEdit::Kind::play, .letter = partner});
    require(done.installed && !done.installed->restarted && i.core.host() == before,
            "switching started the sound again");
    // And both click at the same frame, dry signal included.
    Sound click(2, std::vector<float>(4096));
    (void)play(*i.core.host(), click, 2);
    click[0][5] = 1;
    const auto wet = play(*i.core.host(), click, 2);
    require(std::ranges::max_element(wet[0]) - wet[0].begin() ==
                static_cast<std::ptrdiff_t>(5 + i.core.host()->reported_latency_frames()),
            "the filter that plays is not where the host is told");
    i.core.stop(true);
}

// Match timing can change the reported delay and require a new processor.
// The audio thread can still have the old one until the next callback.
void blind_restart() {
    Instance i;
    const HostInstance::Locked locked(i.core);
    require(i.report(true), "cannot report filter delay");
    i.load(holding(500), HostRequestKind::chosen_file);
    i.load(holding(400), HostRequestKind::chosen_file, true);
    auto& old = *i.core.host();
    const Sound signal(2, std::vector<float>(26000, .25f));
    require(play(old, signal, 2)[0].back() > .1f, "the old filter was silent");
    const auto done = i.core.edit_comparison(
        {.kind = ComparisonEdit::Kind::blind_start, .filters = i.core.filter.filters_number()},
        i.settings, false, stereo, i.restart(),
        [&](std::unique_ptr<HostProcessor> next, const auto&) {
            const auto out = play(old, signal, 2);
            require(std::all_of(out[0].begin() + 64, out[0].end(), [](float v) { return v == 0; }),
                    "old processor resumed before the blind comparison took over");
            old.reset();
            const auto after_reset = play(old, signal, 2);
            require(std::ranges::all_of(after_reset[0], [](float v) { return v == 0; }),
                    "reset released the old processor during a blind restart");
            i.offer()(std::move(next));
        });
    require(done.installed && done.installed->restarted, "the blind round did not restart");
    i.core.host()->reset();
    const auto out = play(*i.core.host(), signal, 2);
    require(out[0][23999] == 0 && out[0].back() > .1f,
            "new processor did not resume after the pause");
    i.core.stop(true);
}

// While No filter plays beside it, the window goes on saying what is reported.
void no_filter_beside_reports_a_delay() {
    Instance i;
    const HostInstance::Locked locked(i.core);
    i.settings.match_loudness = true;
    require(i.report(true), "turned on");
    i.load(holding(500), HostRequestKind::chosen_file);
    require(i.edit({.kind = ComparisonEdit::Kind::no_filter}).refused.empty(), "No filter beside");
    HostReportFacts facts;
    facts.host = stereo;
    facts.running = true;
    for (const bool matched : {false, true}) {
        require(i.edit({.kind = ComparisonEdit::Kind::match_timing, .on = matched}).refused.empty(),
                "Match timing");
        bool heard = false;
        for (const std::uint32_t letter : {0U, 1U}) {
            (void)i.edit({.kind = ComparisonEdit::Kind::play, .letter = letter});
            facts.settings = i.settings;
            const auto report = host_report(i.core.filter, facts);
            const auto& r = report.reverb;
            require(i.delay() == (matched ? 500U : 0U), "the delay reported");
            require(r.delay_ms.has_value() == matched && r.delay_note.empty() == matched &&
                        (!matched || std::abs(*r.delay_ms - 500 / 48.) < 1e-9) &&
                        (matched || has(r.delay_note, "do not all have the same one")),
                    "what the window says of it: " + r.delay_note);
            if (i.core.filter.slot().kind == HostSlotHead::Kind::no_filter) {
                heard = true;
                require(has(r.match, "nothing to match") && report.gain_note.empty(),
                        "what the window says of the level: " + report.gain_note);
            }
        }
        require(heard, "No filter never played");
    }
    i.core.stop(true);
}

// Gain does not act on No filter, so clearing the match at the upper limit
// must not say that it plays quieter, nor tell the two apart.
void no_filter_in_a_blind_comparison() {
    Instance i;
    const HostInstance::Locked locked(i.core);
    i.settings.match_loudness = true;
    HostState quiet;
    quiet.configuration = straight({{.1f}, {.1f}});
    i.load(quiet, HostRequestKind::chosen_file);
    for (const auto kind : {ComparisonEdit::Kind::no_filter, ComparisonEdit::Kind::match_levels,
                            ComparisonEdit::Kind::blind_start}) // With neither matched.
        require(i.edit({.kind = kind}).refused.empty(), "no blind comparison with No filter");
    i.settings.gain_db = max_gain_db; // Whatever those did to it.
    require(!i.core.filter.comparison().match_levels, "the levels are matched");
    for (const std::uint32_t letter : {0U, 1U}) {
        (void)i.edit({.kind = ComparisonEdit::Kind::play, .letter = letter});
        require(i.core.filter.blind().has_value(), "the blind comparison ended");
        ManualGainNote note;
        note.read(1, GainMode::set, {}, 0, i.settings.gain_db, true);
        const auto cleared = note.match_loudness(match_gain(i.core.filter, i.settings, 2), false);
        require(cleared.note == "Stopped at 24.0 dB, at least 20.0 dB short of keeping the level. "
                                "It was 24.0 dB.",
                "beside No filter: " + cleared.note);
    }
    i.core.stop(true);
}

// A silent file plays nothing that could be late, on either side.
void silence_beside_reports_a_delay() {
    HostState nothing;
    nothing.configuration = straight({{0.f}, {0.f}});
    for (const bool silent_first : {false, true}) {
        Instance i;
        const HostInstance::Locked locked(i.core);
        require(i.report(true), "turned on");
        i.load(silent_first ? nothing : holding(500), HostRequestKind::chosen_file);
        if (silent_first)
            require(i.core.filter.delay().kind == Kind::silent, "a silent file alone");
        i.load(silent_first ? holding(500) : nothing, HostRequestKind::chosen_file, true);
        require(i.core.filter.partner() && i.core.filter.delay().kind == Kind::shared &&
                    i.delay() == 500,
                "a filter beside a silent one");
        i.core.stop(true);
    }
}

// EDGE-4: the host switches a bank without a new latency, so every filter of
// it must have the delay reported.
void bank_reports_a_shared_delay() {
    const auto bank = [](std::size_t third, int first_rate = 48000) {
        HostBank b;
        b.playing = 0;
        b.partner = 1;
        for (std::uint32_t letter = 0; letter < 3; ++letter) {
            HostSlot s;
            s.letter = letter;
            const auto taps = linear_phase(letter < 2 ? 500 : third, .1 + .1 * letter);
            s.filter = std::make_shared<const Configuration>(
                straight({taps, taps}, letter ? 48000 : first_rate));
            b.slots.push_back(std::move(s));
        }
        HostState state;
        state.bank = std::make_shared<const HostBank>(std::move(b));
        state.settings = plain(64);
        state.settings->report_filter_delay = true;
        return state;
    };
    Instance i;
    const HostInstance::Locked locked(i.core);
    require(i.load(bank(500)).restarted && i.delay() == 500, "three filters with one delay");
    const auto* before = i.core.host();
    require(i.core.host()->host_select(2) && i.core.host() == before && i.delay() == 500,
            "the host's switch changed the delay");
    require(i.load(bank(400)).restarted && i.delay() == 0 &&
                i.core.filter.delay().kind == Kind::filters_differ,
            "one filter of three with another delay");
    // The one that plays does not suit the track; the host may switch to the
    // others, without a new latency.
    require(i.load(bank(500, 44100)).restarted && i.delay() == 500 && i.core.filter.kept_unsuited(),
            "beside one that does not suit the track");
    before = i.core.host();
    require(i.core.host()->host_select(1), "the host's switch from it");
    Sound click(2, std::vector<float>(48000));
    (void)play(*i.core.host(), click, 2);
    click[0][5] = 1;
    const auto wet = play(*i.core.host(), click, 2);
    require(i.core.host() == before && std::ranges::max_element(wet[0]) - wet[0].begin() ==
                                           static_cast<std::ptrdiff_t>(5 + 64 + 500),
            "after it the filter is not where the host is told");
    i.core.stop(true);
}

// The same mono file plays on every channel. The window and log must
// agree with the sound on the actual track, including a wider one.
void width_on_track() {
    for (const auto layout : {stereo, HostLayout{48000, 4, 4}}) {
        HostFilter filter(8);
        HostReportFacts facts;
        facts.host = layout;
        facts.running = true;
        facts.settings.width = 0;
        Sound input(layout.inputs, std::vector<float>(32));
        input[0][0] = 1;
        Sound output;
        filter.load(HostState{straight({{1.f}})}, layout, [&](const HostPlayback& p) {
            HostProcessor host(p, 128, facts.settings);
            output = play(host, input, layout.outputs);
        });
        const bool active = layout.inputs == 2;
        if (active)
            input[0][0] = input[1][0] = .5f;
        require(output == input, "Width on a mono file copied to the track");
        const auto report = host_report(filter, facts);
        require(report.reverb.width.has_value() == active &&
                    report.reverb.width_note.empty() == active &&
                    has(report.settings, "no effect") != active,
                report.settings.c_str());
    }
}

void said_in_words() {
    const auto c = straight({reverb(2000, 1, .5), reverb(2000, 2, .5)});
    HostFilter f(8);
    f.load(HostState{c}, stereo, {}, {});
    HostSettings s;
    s.match_loudness = true;
    s.width = 1.4;
    const auto words = settings_words(s, f, stereo);
    require(has(words, "from Match loudness)") && has(words, "(0 dB, and -") &&
                has(words, ", width 140%") && !has(words, "no effect") && !has(words, "delay"),
            words.c_str());
    HostReportFacts facts;
    facts.host = stereo;
    facts.settings = s;
    facts.latency_frames = s.latency;
    const auto report = host_report(f, facts);
    require(report.settings == words, "the report's settings");
    f.set_never_unfiltered(true, nullptr);
    require(has(settings_words(s, f, stereo),
                "width 140% (no effect: you chose never to play unfiltered sound)"),
            "Width held at 100%");
    HostFilter four(8);
    four.load(HostState{straight({{1.f}, {1.f}, {1.f}, {1.f}})}, HostLayout{48000, 4, 4}, {}, {});
    require(has(settings_words(s, four, HostLayout{48000, 4, 4}),
                "(no effect: it is for two channels)"),
            "Width on four channels");
    require(settings_words(HostSettings{}, f, stereo) ==
                "gain 0 dB, mix 100% wet (you chose never to play unfiltered sound, so there is "
                "no dry signal), latency 0 frames",
            settings_words(HostSettings{}, f, stereo).c_str());
}

// What the window says beside the three.
void window_notes() {
    HostFilter f(8);
    HostReportFacts facts;
    facts.host = stereo;
    facts.running = true;
    auto& s = facts.settings;
    const auto notes = [&] { return host_report(f, facts).reverb; };
    const auto says = [](const std::string& said, const std::string& wanted) {
        require(said == wanted, "\"" + said + "\" instead of \"" + wanted + "\"");
    };
    auto r = notes();
    says(r.match, "Tick to play each reverb file as loud as the sound going in.");
    require(r.match_gain == MatchGain{.sets = true} && r.match_advice.empty() &&
                r.width_note.empty() && r.delay_note.empty(),
            "notes without a filter");
    s.report_filter_delay = true;
    require(notes().delay_note.empty(), "a delay without a filter");

    // Ten times as loud, and linear phase 100 frames in.
    auto taps = linear_phase(100, .5, 10);
    HostState room;
    room.configuration = straight({taps, taps});
    HostRequest named;
    named.name = "Hall.wav";
    f.load(room, stereo, {}, named);
    s.report_filter_delay = false;
    r = notes();
    const double match = r.match_gain.keeps_db;
    require(r.match_gain.sets && std::abs(match + 20) < .5, "the match given to the window");
    const std::string figure = "20.0 dB";
    says(r.match, "Hall.wav plays " + figure + " louder than the sound going in at 0 dB Gain.");
    says(r.match_advice, "Tick to match it: Gain mode becomes Manual at 0 dB.");
    require(r.match_brief.empty() && !r.delay_ms && r.delay_note.empty(), "notes while all is off");
    s.match_loudness = true;
    r = notes();
    says(r.match, "Hall.wav is turned down " + figure + " to play as loud as the sound going in.");
    says(r.match_advice, "Gain is added to that, and stays when you choose another reverb.");
    says(r.match_brief, "takes off " + figure + " first");
    require(r.adds_db && std::abs(*r.adds_db - match) < 1e-9 && !r.width, "what plays now");
    says(host_report(f, facts).gain_note,
         "0 dB is as loud as the input: Match loudness takes off " + figure + " first.");
    s.gain_mode = GainMode::estimate;
    s.width = 1.4;
    require(!notes().adds_db && notes().width == 1.4, "Auto plays without the match");
    s.width = 1;
    says(notes().match, "Match loudness waits for Gain mode Manual: Auto sets the gain now.");
    const auto automatic = host_report(f, facts);
    require(automatic.gain_played_db && automatic.manual_gain_db &&
                std::abs(*automatic.manual_gain_db + match - *automatic.gain_played_db) < 1e-9,
            "the Gain Manual takes over leaves out the match");
    s.gain_mode = GainMode::set;
    s.report_filter_delay = true;
    r = notes();
    require(r.delay_ms && std::abs(*r.delay_ms - 100 / 48.) < 1e-9 && r.delay_note.empty(),
            "the delay the host is told");
    f.set_never_unfiltered(true, nullptr);
    says(notes().width_note, "Width is off while Never play unfiltered sound is on: it could mix "
                             "one speaker's sound into another's.");

    // Far too quiet for 24 dB.
    room.configuration = straight({{.001f}, {.001f}});
    HostFilter quiet(8);
    quiet.load(room, stereo, {}, named);
    r = host_report(quiet, facts).reverb;
    says(r.match, "Hall.wav is turned up 24.0 dB, the most Match loudness adds, and still plays "
                  "36.0 dB quieter than the sound going in.");
    says(host_report(quiet, facts).gain_note,
         "Match loudness adds 24.0 dB first, the most it can.");
    says(r.delay_note, "This filter has no delay of its own to report.");

    // A crossover's shape, without a name.
    Configuration ways{48000, 2, 6, 0, {}, {}, {}};
    for (std::size_t o = 0; o < 6; ++o)
        ways.paths.push_back({reverb(300, unsigned(o)), {{o % 2, 1}}, {{o, 1}}});
    HostFilter crossover(8);
    crossover.load(HostState{ways}, HostLayout{48000, 2, 6}, {}, {});
    facts.host = HostLayout{48000, 2, 6};
    r = host_report(crossover, facts).reverb;
    require(!r.match_gain.sets && r.match_gain.keeps_db == 0, "a configuration is matched");
    says(r.match, "This filter is a configuration, so it plays as it was designed.");
    facts.settings.width = 1.4;
    require(!host_report(crossover, facts).reverb.width, "a Width that does nothing");
    says(r.width_note, "Width is off for this filter: it needs two inputs and two outputs, each "
                       "output fed by the input of its own number. This one is 2 in \u2192 6 out.");
    says(r.delay_note,
         "The filter's delay is not reported: it is not the same at every frequency.");
    require(host_report(crossover, facts).gain_note.empty(), "a note under Gain with no match");

    // A list's .cfg routed as a sound file is: the list says that it is none.
    HostState list;
    HostListEntry flat{1, false, false, "Flat",
                       std::make_shared<const Configuration>(straight({taps, taps}))};
    auto second = flat;
    second.position = 2;
    list.list = std::make_shared<const HostList>(HostList{flat, second});
    HostFilter listed(8);
    listed.load(list, stereo, {}, {});
    facts.host = stereo;
    r = host_report(listed, facts).reverb;
    require(!r.match_gain.sets && r.match_gain.keeps_db == 0, "a list's configuration is matched");
    says(r.match, "This filter is a configuration, so it plays as it was designed.");

    // And through the report's encoding, with the room each window keeps.
    const auto whole = host_report(f, facts);
    require(decode_report(encode_report(whole)) == whole, "the notes through the encoding");
    for (const auto& texts : {view::match_note_texts(), view::match_advice_texts(),
                              view::width_note_texts(), view::filter_delay_note_texts()})
        require(!texts.empty() && std::ranges::none_of(texts, &std::string::empty),
                "a text the window keeps room for is empty");
}
} // namespace

int main(int argc, char** argv) {
    const auto failed = ::convolver::test::run_selected(
        {{"delay_found", delay_found},
         {"delay_decided_by_the_filter", delay_decided_by_the_filter},
         {"delay_feed_threshold", delay_feed_threshold},
         {"delay_against_direct", delay_against_direct},
         {"which_are_matched", which_are_matched},
         {"match_played", match_played},
         {"match_from_the_window", match_from_the_window},
         {"match_note_under_gain", match_note_under_gain},
         {"match_and_gain_taken_over", match_and_gain_taken_over},
         {"width_played", width_played},
         {"width_left_alone", width_left_alone},
         {"width_ramps", width_ramps},
         {"small_ramps", small_ramps},
         {"interrupted_ramps", interrupted_ramps},
         {"dry_lined_up", dry_lined_up},
         {"replaced_in_place", replaced_in_place},
         {"instance_restarts_for_a_delay", instance_restarts_for_a_delay},
         {"pair_reports_a_shared_delay", pair_reports_a_shared_delay},
         {"blind_restart", blind_restart},
         {"no_filter_beside_reports_a_delay", no_filter_beside_reports_a_delay},
         {"no_filter_in_a_blind_comparison", no_filter_in_a_blind_comparison},
         {"silence_beside_reports_a_delay", silence_beside_reports_a_delay},
         {"bank_reports_a_shared_delay", bank_reports_a_shared_delay},
         {"width_on_track", width_on_track},
         {"said_in_words", said_in_words},
         {"window_notes", window_notes}},
        argc, argv);
    if (failed)
        return 1;
    std::cout << "reverb settings passed\n";
}
