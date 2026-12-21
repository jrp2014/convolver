// SPDX-License-Identifier: GPL-2.0-or-later
// What the response analysis's tests share: platform-independent noise and
// one-path configurations.
#pragma once
#include "convolver/engine.hpp"
#include <cmath>
#include <cstddef>
#include <numbers>
#include <random>
#include <utility>
#include <vector>

namespace convolver::test {
// Noise that is the same on every platform: std::mt19937's output is fixed
// by the standard, but its distributions are not, so libstdc++, libc++ and
// MSVC's library would each draw different noise.
class Noise {
  public:
    explicit Noise(unsigned seed) : engine_(seed) {}
    double uniform() { // In (0, 1).
        return (static_cast<double>(engine_()) + 0.5) / 4294967296.0;
    }
    double gaussian() { // Box and Muller.
        const double r = std::sqrt(-2 * std::log(uniform()));
        return r * std::cos(2 * std::numbers::pi * uniform());
    }

  private:
    std::mt19937 engine_;
};

inline Configuration mono(int rate, std::vector<float> taps) {
    Configuration c;
    c.sample_rate = rate;
    c.input_channels = c.output_channels = 1;
    c.paths.push_back({std::move(taps), {{0, 1}}, {{0, 1}}});
    return c;
}

// Exponentially decaying noise, ending in exact zeros (no noise floor) or
// over steady noise `floor_db` below its start (-400: none).
inline std::vector<float> decaying_noise(int rate, double seconds, double rt60, double floor_db,
                                         unsigned seed = 11) {
    Noise noise(seed);
    std::vector<float> taps(static_cast<std::size_t>(seconds * rate));
    const double floor = std::pow(10.0, floor_db / 20);
    for (std::size_t n = 0; n < taps.size(); ++n) {
        const double t = static_cast<double>(n) / rate;
        // One draw a statement: within one expression the compiler chooses
        // their order, and MSVC's gave Windows a different response.
        const double decaying = noise.gaussian();
        const double under = floor > 0 ? floor * noise.gaussian() : 0;
        taps[n] = static_cast<float>(decaying * std::pow(10.0, -3 * t / rt60) + under);
    }
    return taps;
}
} // namespace convolver::test
