// SPDX-License-Identifier: GPL-2.0-or-later
#include "audio_thread_allocation.hpp"
#include "cases.hpp"
#include "comparison.hpp"
#include "require.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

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
}
void direct() {
    // Independently integrate a two-tap comb at 0.1 Hz by its closed
    // form, with the two K sections evaluated as real power ratios.
    auto c = mono(1);
    c.paths[0].impulse.resize(49);
    c.paths[0].impulse.back() = -1;
    double ref = 0, wet = 0;
    for (int i = 200; i <= 200000; ++i) {
        double omega = 2 * std::numbers::pi * (i * .1) / 48000;
        const auto power = [&](double a, double b, double d) {
            return std::pow(b + (a + d) * std::cos(omega), 2) +
                   std::pow((a - d) * std::sin(omega), 2);
        };
        double w = power(1.53512485958697, -2.69169618940638, 1.19839281085285) /
                   power(1, -1.69065929318241, .73248077421585) * power(1, -2, 1) /
                   power(1, -1.99004745483398, .99007225036621) / i;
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
void matching() {
    auto a = mono(.25f), b = mono(.5f), silent = mono(0);
    std::array<ComparisonFilter, 3> filters{{{a}, {b}, {silent}}};
    PreparedComparison bank(filters, true);
    require(bank.offset_db(0) == 0 && !bank.offset_db(2), "quietest or silent adjustment");
    require(std::abs(*bank.offset_db(1) + 20 * std::log10(2.)) < 1e-8, "loud filter");
    std::array<float, 513> in{}, out{};
    in.fill(1);
    require(bank.select(1) && !bank.select(3), "selection");
    require(bank.process(in, out, in.size()), "matched render");
    for (auto sample : out)
        require(sample == .25f, "matched fade changed level");
    filters[1].gain_db = -12;
    PreparedComparison cut(filters, true);
    require(cut.offset_db(1) == 0 && *cut.offset_db(0) < -5.97, "effective gain ignored");
    PreparedComparison off(filters);
    require(!off.offset_db(0) && !off.offset_db(1), "matching should start off");
    require(!off.process(in, out, in.size() + 1), "short buffers");
    b.sample_rate = 44100;
    try {
        PreparedComparison invalid(filters);
    } catch (const std::invalid_argument&) {
        return;
    }
    require(false, "accepted different rates");
}
void switching() {
    auto a = mono(.25f), b = mono(-.5f);
    std::array<ComparisonFilter, 2> filters{{{a}, {b}}};
    for (std::size_t block : {1u, 77u, 600u}) {
        PreparedComparison bank(filters, true);
        std::array<float, 540> in{}, out{};
        in.fill(1);
        audio_thread = true;
        bool ok = bank.select(1) && bank.process(in, out, 1) && bank.select(0);
        for (std::size_t i = 1; i < in.size(); i += block)
            ok = ok && bank.process(std::span(in).subspan(i), std::span(out).subspan(i),
                                    std::min(block, in.size() - i));
        audio_thread = false;
        require(ok, "switch during fade");
        for (std::size_t i = 0; i < out.size(); ++i) {
            auto n = std::min(i + 1, std::size_t{512});
            const auto expected = .25 - .5 * static_cast<double>(std::min(n, 512 - n)) / 256;
            require(out[i] == expected, "wrong switch sample");
        }
    }
}
} // namespace
int main() {
    return test::run_cases({{"routing", loudness},
                            {"direct", direct},
                            {"matching", matching},
                            {"switching", switching}},
                           [] { audio_thread = false; })
               ? 1
               : 0;
}
