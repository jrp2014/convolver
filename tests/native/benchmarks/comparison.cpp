// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-4. Compare a single engine with the continuously running pair.
// See docs/develop/fft-measurements.md for the workloads and timing limits.
#include "comparison.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <string_view>

namespace {
using namespace convolver;
using Clock = std::chrono::steady_clock;
constexpr unsigned rate = 48000;
struct Workload {
    std::string_view name;
    unsigned inputs, outputs, taps;
    bool dense;
};
constexpr Workload cases[] = {
    {"room", 2, 2, 65536, false},         {"crossover", 2, 6, 65536, false},
    {"eight", 8, 8, 65536, false},        {"matrix", 8, 8, 65536, true},
    {"stereo10", 2, 2, 10 * rate, false}, {"stereo30", 2, 2, 30 * rate, false},
    {"true30", 2, 2, 30 * rate, true},
};
struct Noise {
    std::uint32_t seed;
    float operator()() {
        seed = 1664525U * seed + 1013904223U;
        return static_cast<float>(seed >> 8) / 16777216.f - .5f;
    }
};
// Same routing and decay as zita.cpp, with distinct taps in each slot.
Configuration fixture(const Workload& w, Noise noise) {
    Configuration c{rate, w.inputs, w.outputs, 0, {}, {}, {}};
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
void measure(const Workload& w, const Configuration& a, const Configuration& b, unsigned block) {
    Engine single(a);
    const std::array<ComparisonFilter, 2> filters{{{a}, {b}}};
    PreparedComparison pair(filters);
    const auto bytes = analyze_configuration(a).accounted_buffer_bytes;
    constexpr unsigned frames = 262144;
    std::vector<float> input(frames * w.inputs), output(block * w.outputs);
    std::ranges::generate(input, Noise{7});
    const auto process = [&](bool both, unsigned at) {
        const auto in = std::span(input).subspan((at % frames) * w.inputs, block * w.inputs);
        if (both) {
            if (!pair.process(in, output, block))
                throw std::runtime_error("comparison refused audio");
        } else {
            single.process(in, output, block);
        }
    };
    // Fill each history completely before timing, including the longest IR.
    for (unsigned i = 0; i < w.taps; i += block) {
        process(false, i);
        process(true, i);
    }
    std::vector<double> times(frames / block);
    for (unsigned round = 0; round < 3; ++round)
        for (unsigned pass = 0; pass < 2; ++pass) {
            const bool both = (round + pass) % 2 != 0;
            for (unsigned at = 0; at < frames; at += block) {
                const auto start = Clock::now();
                if (both && at % 8192 == 0)
                    pair.select(1 - (at / 8192) % 2);
                process(both, at);
                times[at / block] =
                    std::chrono::duration<double, std::micro>(Clock::now() - start).count();
                if (!std::ranges::all_of(output, [](float v) { return std::isfinite(v); }))
                    throw std::runtime_error("nonfinite output");
            }
            std::ranges::sort(times);
            const double period = 1e6 * block / rate;
            const auto over =
                std::count_if(times.begin(), times.end(), [=](double t) { return t > period; });
            std::cout << w.name << ',' << block << ',' << round << ',' << (both ? "pair" : "one")
                      << ',' << bytes * (both ? 2 : 1) << ',' << times.size() << ','
                      << std::accumulate(times.begin(), times.end(), 0.) /
                             static_cast<double>(times.size())
                      << ',' << times[times.size() * 99 / 100] << ',' << times.back() << ',' << over
                      << '\n';
        }
}
void prepare() {
    std::cout << "workload,round,matching,prepare_ms,offset_a_db,offset_b_db\n"
              << std::setprecision(12);
    for (const auto& w : cases) {
        if (w.taps != 30 * rate)
            continue;
        auto a = fixture(w, {42}), b = fixture(w, {101});
        const std::array<ComparisonFilter, 2> filters{{{a}, {b}}};
        for (unsigned round = 0; round < 5; ++round)
            for (unsigned pass = 0; pass < 2; ++pass) {
                const bool match = (round + pass) % 2 == 0;
                const auto start = Clock::now();
                PreparedComparison pair(filters, match);
                const auto ms = std::chrono::duration<double, std::milli>(Clock::now() - start);
                std::cout << w.name << ',' << round << ',' << match << ',' << ms.count();
                for (unsigned i : {0u, 1u}) {
                    std::cout << ',';
                    if (match) {
                        const auto offset = pair.offset_db(i).value();
                        if (!std::isfinite(offset) || offset > 0)
                            throw std::runtime_error("invalid matching offset");
                        std::cout << offset;
                    }
                }
                std::cout << '\n';
            }
    }
}
} // namespace
int main(int argc, char** argv) {
    if (argc == 2 && std::string_view(argv[1]) == "--prepare") {
        prepare();
        return 0;
    }
    if (argc != 1) {
        std::cerr << "usage: convolver_comparison_benchmark [--prepare]\n";
        return 1;
    }
    std::cout
        << "workload,block,round,mode,accounted_bytes,calls,mean_us,p99_us,max_us,over_period\n";
    for (const auto& w : cases) {
        auto a = fixture(w, {42}), b = fixture(w, {101});
        for (unsigned block : {64u, 256u})
            measure(w, a, b, block);
        std::cout.flush();
    }
}
