// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-22: filters in series combined into one. Every tap, route and delay of
// the result is compared with a cascade worked out here on its own: one unit
// impulse at a time goes through each filter in turn by the oracle's direct
// double-precision sums, with no transform and none of combine()'s code.
#include "cases.hpp"
#include "combine.hpp"
#include "convolver/engine.hpp"
#include "require.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <iterator>
#include <limits>
#include <random>
#include <string>
#include <utility>
#include <vector>

using namespace convolver;
namespace {
using ::convolver::test::rejects;
using ::convolver::test::require;
constexpr int rate = 48000;
double worst = 0; // Of every case, relative to its cascade's peak.

using Planar = std::vector<std::vector<double>>;
// `input` through `c`, path by path, in long double; the zeros of a long
// response are skipped, which changes no sum.
Planar play(const Configuration& c, const Planar& input) {
    std::size_t taps = 0, delay = 0;
    for (const auto& p : c.paths)
        taps = std::max(taps, p.impulse.size());
    for (const auto i : c.input_delays)
        for (const auto o : c.output_delays)
            delay = std::max(delay, i + o);
    const auto frames = input.front().size() + taps - 1 + delay;
    std::vector<std::vector<long double>> sums(c.output_channels, std::vector<long double>(frames));
    for (const auto& p : c.paths)
        for (const auto& i : p.inputs)
            for (const auto& o : p.outputs) {
                const auto at = c.input_delays[i.channel] + c.output_delays[o.channel];
                const auto gain = static_cast<long double>(i.gain) * o.gain;
                const auto& in = input[i.channel];
                for (std::size_t n = 0; n < in.size(); ++n) {
                    if (in[n] == 0)
                        continue;
                    const auto x = gain * in[n];
                    auto* out = sums[o.channel].data() + at + n;
                    for (std::size_t k = 0; k < p.impulse.size(); ++k)
                        out[k] += x * p.impulse[k];
                }
            }
    Planar output;
    for (const auto& s : sums)
        std::ranges::transform(s, std::back_inserter(output.emplace_back()),
                               [](long double v) { return static_cast<double>(v); });
    return output;
}
// combine(filters) against the cascade, from an impulse on each input.
Configuration check(const std::vector<Configuration>& filters, const std::string& what) {
    const auto combined = detail::combine(filters);
    require(combined.sample_rate == rate, what + ": rate");
    require(combined.input_channels == filters.front().input_channels &&
                combined.output_channels == filters.back().output_channels,
            what + ": channels");
    require(combined.channel_mask == filters.back().channel_mask, what + ": speakers");
    require(combined.output_delays == filters.back().output_delays, what + ": output delays");
    for (const auto delay : combined.input_delays)
        require(delay == 0, what + ": an input delay");
    for (const auto& p : combined.paths)
        require(p.inputs.size() == 1 && p.outputs.size() == 1 && p.inputs[0].gain == 1 &&
                    p.outputs[0].gain == 1 && p.impulse.size() == combined.paths[0].impulse.size(),
                what + ": a path of more than one plain route");
    validate_configuration(combined);
    double peak = 0, error = 0;
    for (std::size_t i = 0; i < combined.input_channels; ++i) {
        Planar signal(combined.input_channels, std::vector<double>(1));
        signal[i][0] = 1;
        const auto actual = play(combined, signal);
        for (const auto& f : filters)
            signal = play(f, signal);
        for (std::size_t o = 0; o < combined.output_channels; ++o)
            for (std::size_t n = 0; n < std::max(signal[o].size(), actual[o].size()); ++n) {
                const double expected = n < signal[o].size() ? signal[o][n] : 0;
                const double found = n < actual[o].size() ? actual[o][n] : 0;
                peak = std::max(peak, std::abs(expected));
                error = std::max(error, std::abs(found - expected));
            }
    }
    require(peak > 0, what + ": the cascade is silent");
    worst = std::max(worst, error / peak);
    // A float holds a tap to 2^-24 of itself; the sums before it are double.
    require(error <= 6.1e-8 * peak, what + ": worst error " + std::to_string(error / peak));
    return combined;
}

std::vector<float> noise(std::size_t frames, unsigned seed) {
    std::mt19937 random(seed);
    std::vector<float> taps(frames);
    for (std::size_t n = 0; n < frames; ++n)
        taps[n] = (static_cast<float>(random() >> 8) / 8388608.f - 1) *
                  std::exp(-4 * static_cast<float>(n) / static_cast<float>(frames));
    return taps;
}
Configuration filter(std::size_t inputs, std::size_t outputs, std::vector<FilterPath> paths) {
    Configuration c;
    c.sample_rate = rate;
    c.input_channels = inputs;
    c.output_channels = outputs;
    c.input_delays.resize(inputs);
    c.output_delays.resize(outputs);
    c.paths = std::move(paths);
    return c;
}
Configuration mono(std::vector<float> taps) {
    return filter(1, 1, {{std::move(taps), {{0, 1}}, {{0, 1}}}});
}

// The plan's first check: every one of the N + M - 1 taps.
void delayed_taps() {
    auto first = mono({0, 0.5f, 0, -0.25f}), second = mono({0, 0, 1, 0.5f, 0.125f});
    first.input_delays = {3};
    first.output_delays = {4};
    second.input_delays = {5};
    second.output_delays = {7};
    const auto c = check({first, second}, "delayed taps");
    std::vector<float> expected(12 + 4 + 5 - 1);
    const std::vector<float> taps{0.5f, 0.25f, -0.1875f, -0.125f, -0.03125f};
    std::ranges::copy(taps, expected.begin() + 12 + 3);
    require(c.paths.size() == 1 && c.paths[0].impulse == expected, "delayed taps: exact");
    require(c.output_delays[0] == 7, "delayed taps: the last delay stays one");
}
// A left and right correction, then three bands for each side, with a gain
// and a polarity on the way and the tweeters late.
void crossover() {
    auto room = filter(
        2, 2, {{noise(700, 1), {{0, 1}}, {{0, 0.5f}}}, {noise(650, 2), {{1, 1}}, {{1, 0.5f}}}});
    room.output_delays = {0, 9};
    std::vector<FilterPath> bands;
    for (std::size_t o = 0; o < 6; ++o)
        bands.push_back({noise(300 + 10 * o, 3 + static_cast<unsigned>(o)),
                         {{o / 3, o == 1 ? -1.f : 1.f}},
                         {{o, o % 3 == 2 ? 0.25f : 1.f}}});
    auto split = filter(2, 6, bands);
    split.output_delays = {0, 0, 24, 0, 0, 24};
    split.channel_mask = 0x3f;
    const auto c = check({room, split}, "crossover");
    require(c.paths.size() == 6, "crossover: a path for each driver");
    for (std::size_t o = 0; o < 6; ++o)
        require(c.paths[o].outputs[0].channel == o && c.paths[o].inputs[0].channel == o / 3,
                "crossover: routes");
}
// Every input reaches every output by two ways that overlap, through paths
// that mix inputs, feed several outputs and name a channel twice.
void matrices() {
    const auto first = filter(2, 3,
                              {{noise(40, 11), {{0, 0.5f}, {1, -0.5f}}, {{0, 1}, {2, -0.25f}}},
                               {noise(90, 12), {{1, 1}, {1, 0.5f}}, {{1, 0.75f}}},
                               {noise(10, 13), {{0, 1}}, {{1, 1}, {2, 1}}}});
    auto second = filter(3, 2,
                         {{noise(33, 14), {{0, 1}, {1, 1}}, {{0, 1}}},
                          {noise(70, 15), {{2, -1}}, {{0, 0.5f}, {1, 1}}},
                          {noise(5, 16), {{1, 0.25f}}, {{1, 1}}}});
    second.input_delays = {0, 17, 2};
    require(check({first, second}, "matrices").paths.size() == 4, "matrices: one path a pair");
    const auto third = filter(2, 1, {{noise(21, 17), {{0, 1}, {1, 1}}, {{0, 1}}}});
    check({first, second, third}, "three filters");
}
// Long enough for the transform, at lengths on both sides of a power of two,
// with silence at both ends that must stay silence.
void long_filters() {
    for (const std::size_t frames : {2048u, 2049u, 5000u}) {
        auto one = noise(frames, 21), two = noise(4097, 22);
        std::fill_n(one.begin(), 100, 0.f);
        std::fill_n(two.end() - 50, 50, 0.f);
        const auto c = check({mono(one), mono(two)}, "long " + std::to_string(frames));
        const auto& taps = c.paths[0].impulse;
        require(taps.size() == frames + 4097 - 1, "long: N + M - 1 taps");
        require(std::all_of(taps.begin(), taps.begin() + 100, [](float t) { return t == 0; }) &&
                    std::all_of(taps.end() - 50, taps.end(), [](float t) { return t == 0; }),
                "long: silence at the ends");
        // A short filter with a long one takes the direct sum.
        check({mono(one), mono({0, 0.5f, -1})}, "short after long");
        check({mono({0, 0.5f, -1}), mono(one)}, "long after short");
    }
    // Two long routes meet at each output, late by different amounts, and the
    // third filter needs a transform of another size.
    const auto matrix = [](std::size_t frames, unsigned seed) {
        std::vector<FilterPath> paths;
        for (std::size_t k = 0; k < 4; ++k)
            paths.push_back({noise(frames - 7 * k, seed + static_cast<unsigned>(k)),
                             {{k / 2, 1}},
                             {{k % 2, k == 3 ? -0.5f : 1.f}}});
        return filter(2, 2, std::move(paths));
    };
    auto first = matrix(1500, 23);
    first.output_delays = {0, 310};
    auto second = matrix(1200, 27);
    second.input_delays = {45, 0};
    require(check({first, second}, "long matrices").paths.size() == 4, "long matrices: paths");
    check({first, second, matrix(3000, 31)}, "three long matrices");
}
// What a listener would hear: the engine playing the combined filter, and the
// two engines one after the other.
void engines() {
    const std::vector<Configuration> filters{
        filter(2, 2, {{noise(900, 31), {{0, 1}}, {{0, 1}}}, {noise(900, 32), {{1, 1}}, {{1, 1}}}}),
        filter(2, 4,
               {{noise(400, 33), {{0, 1}}, {{0, 1}}},
                {noise(400, 34), {{0, 1}}, {{1, 1}}},
                {noise(400, 35), {{1, 1}}, {{2, 1}}},
                {noise(400, 36), {{1, 1}}, {{3, 1}}}})};
    const auto combined = detail::combine(filters);
    constexpr std::size_t frames = 4096;
    const auto render = [](const Configuration& c, const std::vector<float>& input) {
        Engine engine(c);
        std::vector<float> output(frames * c.output_channels);
        engine.process(input, output, frames);
        return output;
    };
    const auto input = noise(frames * 2, 37);
    const auto series = render(filters[1], render(filters[0], input));
    const auto once = render(combined, input);
    double peak = 0, error = 0;
    for (std::size_t n = 0; n < once.size(); ++n) {
        peak = std::max(peak, std::abs(static_cast<double>(series[n])));
        error = std::max(error, std::abs(static_cast<double>(once[n]) - series[n]));
    }
    std::cout << "engines: worst difference " << error / peak << " of the peak\n";
    require(error <= 2e-6 * peak, "engines: " + std::to_string(error / peak));
}
void refusals() {
    const auto one = mono({1});
    auto other_rate = one;
    other_rate.sample_rate = 44100;
    rejects([&] { detail::combine(std::vector{one}); }, "one filter");
    rejects([&] { detail::combine(std::vector{one, other_rate}); }, "two rates");
    const auto two = filter(2, 2, {{{1}, {{0, 1}}, {{0, 1}}}});
    rejects([&] { detail::combine(std::vector{one, two}); }, "one output into two inputs");
    const auto refused = [](const std::vector<Configuration>& filters, const std::string& part) {
        const auto message = rejects([&] { detail::combine(filters); }, part);
        require(message.find(part) != std::string::npos, message);
    };
    // The first plays on output 0 alone, and the second reads input 1 alone.
    refused({two, filter(2, 2, {{{1}, {{1, 1}}, {{0, 1}}}})}, "would be silent");
    refused({one, mono({0, 0})}, "would be silent");
    const auto huge = mono({std::numeric_limits<float>::max()});
    refused({huge, huge}, "too large for a 32-bit float");
    // One path from 100 inputs, then one to 100 outputs: 10,000 pairs.
    FilterPath gather{{1}, {}, {{0, 1}}}, spread{{1}, {{0, 1}}, {}};
    for (std::size_t c = 0; c < 100; ++c) {
        gather.inputs.push_back({c, 1});
        spread.outputs.push_back({c, 1});
    }
    refused({filter(100, 1, {gather}), filter(1, 100, {spread})}, "more than 4096 paths");
    // 4096 pairs of 20,000 taps are over 64 Mi, refused before they are made.
    gather.inputs.resize(64);
    spread.outputs.resize(64);
    spread.impulse = noise(20000, 41);
    refused({filter(64, 1, {gather}), filter(1, 64, {spread})}, "4096 paths of up to 20000 taps");
    // Unvalidated configuration (empty impulse) is rejected before convolution.
    Configuration empty_impulse = one;
    empty_impulse.paths[0].impulse.clear();
    refused({empty_impulse, one}, "impulse length");
    // Empty output_delays on the last filter is normalized to output_channels.
    Configuration no_delays = one;
    no_delays.output_delays.clear();
    const auto combined = detail::combine(std::vector{one, no_delays});
    require(combined.output_delays.size() == combined.output_channels,
            "combine() normalizes output_delays size");
}
} // namespace
int main(int argc, char** argv) {
    const auto failed = test::run_selected({{"delayed_taps", delayed_taps},
                                            {"crossover", crossover},
                                            {"matrices", matrices},
                                            {"long_filters", long_filters},
                                            {"engines", engines},
                                            {"refusals", refusals}},
                                           argc, argv);
    if (!failed)
        std::cout << "Combined filters match the cascade; worst error " << worst
                  << " of its peak\n";
    return failed != 0;
}
