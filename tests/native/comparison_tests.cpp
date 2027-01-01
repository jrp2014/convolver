// SPDX-License-Identifier: GPL-2.0-or-later
#include "cases.hpp"
#include "comparison.hpp"
#include "require.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace convolver;
namespace {
using test::require;
Configuration mono(float value) {
    return {48000, 1, 1, 0, {}, {}, {{{value}, {{0, 1}}, {{0, 1}}}}};
}
void loudness() {
    auto c = mono(.5f);
    c.paths.push_back(c.paths[0]);
    require(std::abs(*pink_level_db(c)) < 1e-9, "paths on the same pair must sum");
    c.paths[1].outputs[0].gain = -1;
    require(!pink_level_db(c), "opposite routes did not cancel");
    c.input_channels = 2;
    c.paths[1].inputs[0].channel = 1;
    require(std::abs(*pink_level_db(c) + 10 * std::log10(2.)) < 1e-8, "independent inputs");
    c.output_channels = 2;
    c.paths[1].outputs[0].channel = 1;
    require(std::abs(*pink_level_db(c) + 10 * std::log10(2.)) < 1e-8, "equally weighted outputs");
    require(!pink_level_db(mono(.000001f)), "silent level");
    // One filter on each of n channels, and three responses at a time.
    for (const std::size_t n : {1u, 2u, 3u, 6u}) {
        Configuration each{48000, n, n, 0, {}, {}, {}};
        for (std::size_t i = 0; i < n; ++i)
            each.paths.push_back({{.5f}, {{i, 1}}, {{i, 1}}});
        require(std::abs(*pink_level_db(each) - *pink_level_db(mono(.5f)) - channels_level_db(n)) <
                    1e-9,
                "a filter on each channel");
    }
}
double k_power(double omega) {
    const auto power = [&](double a, double b, double d) {
        return std::pow(b + (a + d) * std::cos(omega), 2) + std::pow((a - d) * std::sin(omega), 2);
    };
    return power(1.53512485958697, -2.69169618940638, 1.19839281085285) /
           power(1, -1.69065929318241, .73248077421585) * power(1, -2, 1) /
           power(1, -1.99004745483398, .99007225036621);
}
void direct() {
    // Independently integrate a two-tap comb at 0.1 Hz by its closed
    // form, with the two K sections evaluated as real power ratios.
    auto c = mono(1);
    double ref = 0, wet = 0;
    for (int i = 200; i <= 200000; ++i) {
        double omega = 2 * std::numbers::pi * (i * .1) / 48000;
        double w = k_power(omega) / i;
        ref += w;
        wet += w * (2 - 2 * std::cos(48 * omega));
    }
    const auto expected = 10 * std::log10(wet / ref);
    for (int rate : {48000, 96000}) {
        c.sample_rate = rate;
        c.paths[0].impulse.assign(static_cast<std::size_t>(rate / 1000) + 1, 0);
        c.paths[0].impulse.front() = 1;
        c.paths[0].impulse.back() = -1;
        const double error = std::abs(*pink_level_db(c) - expected);
        std::cout << rate << " Hz, level error " << error << " dB\n";
        require(error < .01, "pink-noise oracle");
    }
}
void long_level() {
    // A 1 ms comb and the same comb at twice the level at the very
    // end of a 30 s reverb. Delay changes phase only. Losing the end
    // makes the second filter silent. Ignoring interference between
    // its taps changes the measured power.
    auto a = mono(.25f), b = mono(0);
    a.paths.front().impulse.resize(49);
    a.paths.front().impulse.back() = -.25f;
    auto& taps = b.paths.front().impulse;
    taps.resize(30 * 48000);
    taps[taps.size() - 49] = .5f;
    taps.back() = -.5f;
    const auto short_level = pink_level_db(a), long_level = pink_level_db(b);
    require(short_level && long_level, "lost the long filter");
    // As in direct(), the short and long grids approximate the same integral.
    const double error = std::abs(*long_level - *short_level - 20 * std::log10(2.));
    std::cout << "30 s delayed comb, level error " << error << " dB\n";
    require(error < .01, "the end of a 30 s response changed the comb level");
}
void anywhere() {
    // The frames a long response is measured in must take in every tap alike.
    // A 96 kHz frame has 2^17 of them, the last quarter in the next one too.
    auto c = mono(0);
    c.sample_rate = 96000;
    double worst = 0;
    for (const std::size_t at :
         {0u, 1u, 65535u, 98303u, 98304u, 110000u, 131071u, 131072u, 196608u, 200000u, 2879999u}) {
        auto& h = c.paths.front().impulse;
        h.assign(at + 1, 0);
        h[at] = 1;
        worst = std::max(worst, std::abs(*pink_level_db(c)));
    }
    std::cout << "One tap anywhere in 30 s, level error " << worst << " dB\n";
    require(worst < 1e-9, "a tap counts for more or less by its place");
}
void far_apart() {
    // Two taps from 10 ms to 20 s apart, alike and opposite, at the start, in
    // and beside the frames' overlaps, against their closed form integrated
    // so finely that it follows every ripple.
    auto c = mono(0);
    c.sample_rate = 96000;
    constexpr double step = .005;
    std::vector<double> weights;
    double reference = 0;
    for (int i = 0; i * step <= 19980; ++i) {
        const double hz = 20 + i * step;
        weights.push_back(k_power(2 * std::numbers::pi * hz / 48000) / hz);
        reference += weights.back();
    }
    double worst = 0;
    for (const double lag : {.01, .1, .34, .7, 1., 1.02, 1.36, 2.73, 20.}) {
        const auto apart = static_cast<std::size_t>(lag * 96000);
        const double turn =
            2 * std::numbers::pi * static_cast<double>(apart) / 96000; // For each Hz.
        double ripple = 0;
        for (std::size_t i = 0; i < weights.size(); ++i)
            ripple += weights[i] * std::cos(turn * (20 + static_cast<double>(i) * step));
        for (const std::size_t at : {0u, 32768u, 97000u, 110000u, 130000u})
            for (const float sign : {1.f, -1.f}) {
                auto& h = c.paths.front().impulse;
                h.assign(at + apart + 1, 0);
                h[at] = 1;
                h[at + apart] = sign;
                const double expected =
                    10 * std::log10(2 + 2 * static_cast<double>(sign) * ripple / reference);
                worst = std::max(worst, std::abs(*pink_level_db(c) - expected));
            }
    }
    std::cout << "Two taps up to 20 s apart, level error " << worst << " dB\n";
    require(worst < .01, "interference between distant taps");
}
// The lag of filters whose arrival is known by construction.
Configuration lay_out(int rate, std::vector<std::vector<float>> impulses) {
    const auto n = impulses.size();
    Configuration c{rate, n, n, 0, {}, {}, {}};
    for (std::size_t i = 0; i < n; ++i)
        c.paths.push_back({std::move(impulses[i]), {{i, 1}}, {{i, 1}}});
    return c;
}
void expect_lag(const Configuration& a, const Configuration& b, std::ptrdiff_t expected,
                const std::string& what) {
    const auto there = lag_frames(a, b), back = lag_frames(b, a);
    if (there != expected || back != -expected)
        throw std::runtime_error(what + ": lag " +
                                 (there ? std::to_string(*there) : std::string("none")) +
                                 ", back " + (back ? std::to_string(*back) : std::string("none")) +
                                 ", expected " + std::to_string(expected));
}
std::vector<float> decaying(std::size_t taps, std::size_t before, unsigned seed) {
    std::mt19937 random(seed);
    std::vector<float> h(before + taps);
    for (std::size_t i = 0; i < taps; ++i) // From -20 dB, down by 60 dB over its length.
        h[before + i] = static_cast<float>(
            (static_cast<double>(random()) / 4294967296. - .5) * .2 *
            std::pow(10, -3 * static_cast<double>(i) / static_cast<double>(taps)));
    return h;
}
void lags() {
    // A room correction's shape: one arrival with a little before and after,
    // each channel its own. The same one later, inverted or quieter keeps the
    // whole difference, whatever its length and rate.
    for (const int rate : {8000, 44100, 192000})
        for (const std::size_t late : {std::size_t{0}, std::size_t{1}, std::size_t{4801},
                                       static_cast<std::size_t>(rate) * 5 / 2}) {
            const auto shape = [](std::size_t before, float gain, unsigned seed) {
                auto h = decaying(3000, before, seed);
                h[before + 700] += 1;
                for (auto& v : h)
                    v *= gain;
                return h;
            };
            const auto a = lay_out(rate, {shape(10, 1, 1), shape(10, 1, 2)});
            const auto what = std::to_string(rate) + " Hz, " + std::to_string(late) + " later";
            expect_lag(a, lay_out(rate, {shape(10 + late, -.01f, 1), shape(10 + late, -.01f, 2)}),
                       static_cast<std::ptrdiff_t>(late), what);
            // The same as delays of the channels, on either end.
            auto delayed = a;
            delayed.input_delays = {late / 3, late};
            delayed.output_delays = {late - late / 3, 0};
            expect_lag(a, delayed, static_cast<std::ptrdiff_t>(late), what + ", as delays");
            // No filter is an impulse on each channel.
            expect_lag(lay_out(rate, {{1}, {1}}),
                       lay_out(rate, {shape(late, 1, 3), shape(late, 1, 4)}),
                       static_cast<std::ptrdiff_t>(late + 700), what + ", from no filter");
        }
}
void crossover_lags() {
    // Three drivers of one input, each with its own delay. A figure for each
    // filter, such as its largest sample, moves from one driver to another
    // when their levels change. The lag must not: it is none for the same
    // crossover at other levels, and the whole difference for a shorter one.
    constexpr std::size_t taps = 8193;
    const auto drivers = [](std::size_t centre, std::array<float, 3> gains) {
        const auto low_pass = [centre](double hz) {
            std::vector<double> h(taps);
            for (std::size_t i = 0; i < taps; ++i) {
                const double x = (static_cast<double>(i) - static_cast<double>(centre)) / 48000,
                             w = x * 48000 / 4096, f = 2 * std::numbers::pi * hz * x;
                if (std::abs(w) < 1)
                    h[i] = (x == 0 ? 1 : std::sin(f) / f) * 2 * hz / 48000 *
                           (.5 + .5 * std::cos(std::numbers::pi * w));
            }
            return h;
        };
        const auto low = low_pass(300), middle = low_pass(3000);
        Configuration c{48000, 1, 3, 0, {}, {100, 0, 40}, {}};
        for (std::size_t d = 0; d < 3; ++d) {
            auto& path =
                c.paths.emplace_back(FilterPath{std::vector<float>(taps), {{0, 1}}, {{d, 1}}});
            for (std::size_t i = 0; i < taps; ++i)
                path.impulse[i] =
                    gains[d] * static_cast<float>(d == 0   ? low[i]
                                                  : d == 1 ? middle[i] - low[i]
                                                           : (i == centre) - middle[i]);
        }
        return c;
    };
    const auto first = drivers(4096, {1, 1, 1});
    for (const auto& gains : {std::array<float, 3>{1, 1, 1},
                              {1, 1, .5f},
                              {1, 1, .05f},
                              {4, 1, .25f},
                              {.1f, 1, 1},
                              {-1, -1, -1}}) {
        const auto what = std::to_string(gains[0]) + " " + std::to_string(gains[2]);
        expect_lag(first, drivers(4096, gains), 0, "drivers at " + what);
        expect_lag(first, drivers(1024, gains), -3072, "a shorter crossover, drivers at " + what);
    }
}
void hard_lags() {
    // A reverb's later part alone tells these two apart: past the first
    // block, and longer than the lags searched.
    auto a = lay_out(8000, {decaying(100000, 0, 5)}), b = lay_out(8000, {decaying(100000, 240, 5)});
    expect_lag(a, b, 240, "a long reverb");
    std::fill_n(a.paths[0].impulse.begin(), 60000, 0.f);
    std::fill_n(b.paths[0].impulse.begin(), 60240, 0.f);
    expect_lag(a, b, 240, "the end of a long reverb");
    // K weighting: a slow swell is stronger than the click but hardly heard.
    auto click = lay_out(48000, {std::vector<float>(9000)}), swell = click;
    click.paths[0].impulse[5000] = 1;
    for (std::size_t i = 0; i < 9000; ++i)
        swell.paths[0].impulse[i] =
            static_cast<float>(1.5 - 1.5 * std::cos(2 * std::numbers::pi * double(i) / 9000));
    swell.paths[0].impulse[7000] += 1;
    expect_lag(click, swell, 2000, "a click in a swell");
    // And a 30 Hz hum with 4.5 times the click's energy.
    click = swell = lay_out(48000, {std::vector<float>(30000)});
    for (std::size_t i = 0; i < 20000; ++i) {
        const double x = static_cast<double>(i) - 10000,
                     hum = .0345 * std::exp(-x * x / 1.8e7) *
                           std::sin(x * 2 * std::numbers::pi / 1600);
        click.paths[0].impulse[i] = swell.paths[0].impulse[i + 7000] = static_cast<float>(hum);
    }
    click.paths[0].impulse[5000] += 1;
    swell.paths[0].impulse[7000] += 1;
    expect_lag(click, swell, 2000, "a click in a hum");
    // The largest samples half a second from the lag, and two lags as large.
    a = b = lay_out(48000, {std::vector<float>(24001)});
    a.paths[0].impulse.front() = b.paths[0].impulse.back() = 1;
    a.paths[0].impulse.back() = b.paths[0].impulse.front() = .9f;
    expect_lag(a, b, 0, "two echoes");
    expect_lag(lay_out(48000, {{1}}), lay_out(48000, {{0, 1, 0, 0, 0, 0, 1}}), 1, "a tie");
    expect_lag(lay_out(48000, {{0, 0, 0, 0, 1}}), lay_out(48000, {{0, 1, 0, 0, 0, 0, 1}}), 2,
               "a tie either side of none");
    // Only the routes both have count, and none, or a silent one, has no lag.
    auto two = lay_out(48000, {{1}, {0, 0, 0, 9}}), one = lay_out(48000, {{0, 1}, {1}});
    one.paths.pop_back();
    expect_lag(two, one, 1, "a route only one filter has");
    one.paths[0].outputs[0].channel = 1;
    require(!lag_frames(two, one) && !lag_frames(one, two), "a lag without a shared route");
    require(!lag_frames(two, lay_out(48000, {{0}, {0}})), "a lag to a silent filter");
    for (auto other : {lay_out(44100, {{1}, {1}}), lay_out(48000, {{1}})}) {
        try {
            static_cast<void>(lag_frames(two, other));
        } catch (const std::invalid_argument&) {
            continue;
        }
        require(false, "compared filters that cannot play together");
    }
}
} // namespace
int main(int argc, char** argv) {
    return test::run_selected({{"routing", loudness},
                               {"direct", direct},
                               {"long_level", long_level},
                               {"anywhere", anywhere},
                               {"far_apart", far_apart},
                               {"lags", lags},
                               {"crossover_lags", crossover_lags},
                               {"hard_lags", hard_lags}},
                              argc, argv)
               ? 1
               : 0;
}
