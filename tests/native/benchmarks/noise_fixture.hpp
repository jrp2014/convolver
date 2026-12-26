// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// The repeatable filters that comparison.cpp and zita.cpp measure.
#include "convolver/engine.hpp"
#include <cmath>
#include <cstdint>
#include <string_view>

constexpr unsigned rate = 48000;
struct Workload {
    std::string_view name;
    unsigned inputs, outputs, taps;
    bool dense;
};
struct Noise {
    std::uint32_t seed;
    float operator()() {
        seed = 1664525U * seed + 1013904223U;
        return static_cast<float>(seed >> 8) / 16777216.f - .5f;
    }
};
// Distinct taps in each slot, decaying in the filters longer than 65,536.
inline convolver::Configuration fixture(const Workload& w, Noise noise) {
    convolver::Configuration c{rate, w.inputs, w.outputs, 0, {}, {}, {}};
    for (unsigned o = 0; o < w.outputs; ++o)
        for (unsigned i = 0; i < w.inputs; ++i) {
            if (!w.dense && i != o % w.inputs)
                continue;
            auto& p = c.paths.emplace_back();
            p.inputs = {{i, 1}};
            p.outputs = {{o, 1}};
            p.impulse.resize(w.taps);
            for (unsigned t = 0; t < w.taps; ++t) {
                const double envelope = w.taps > 65536 ? std::exp(-6. * t / w.taps) : 1;
                p.impulse[t] = static_cast<float>(noise() * .001 * envelope);
            }
        }
    return c;
}
