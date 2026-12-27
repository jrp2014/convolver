// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-4. Compare a single engine with the continuously running pair.
// See docs/develop/fft-measurements.md for the workloads and timing limits.
#include "comparison.hpp"
#include "convolver/host.hpp"
#include "noise_fixture.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
using namespace convolver;
using Clock = std::chrono::steady_clock;
constexpr Workload cases[] = {
    {"room", 2, 2, 65536, false},         {"crossover", 2, 6, 65536, false},
    {"eight", 8, 8, 65536, false},        {"matrix", 8, 8, 65536, true},
    {"stereo10", 2, 2, 10 * rate, false}, {"stereo30", 2, 2, 30 * rate, false},
    {"true30", 2, 2, 30 * rate, true},
};
// As a host drives it: one buffer for each channel.
struct Player {
    HostProcessor& host;
    std::vector<const float*> in;
    std::vector<float*> out;
    void process(const std::vector<float>& input, std::vector<float>& output, std::size_t at,
                 unsigned frames) {
        for (std::size_t i = 0; i < in.size(); ++i)
            in[i] = input.data() + i * (input.size() / in.size()) + at;
        for (std::size_t o = 0; o < out.size(); ++o)
            out[o] = output.data() + o * frames;
        if (!host.process(in, out, frames))
            throw std::runtime_error("comparison refused audio");
    }
};
void measure(const Workload& w, const Configuration& a, const Configuration& b, unsigned block) {
    HostProcessor single(filter_playback(a), block), pair(filter_playback(a), block);
    pair.replace(filter_playback(b), 1);
    const auto bytes = analyze_configuration(a).accounted_buffer_bytes;
    constexpr unsigned frames = 262144;
    std::vector<float> input(frames * w.inputs), output(block * w.outputs);
    std::ranges::generate(input, Noise{7});
    const std::vector<const float*> in(w.inputs);
    const std::vector<float*> out(w.outputs);
    std::array<Player, 2> players{{{single, in, out}, {pair, in, out}}};
    // Fill each history completely before timing, including the longest IR.
    for (unsigned i = 0; i < w.taps; i += block)
        for (auto& player : players)
            player.process(input, output, i % frames, block);
    std::vector<double> times(frames / block);
    for (unsigned round = 0; round < 3; ++round)
        for (unsigned pass = 0; pass < 2; ++pass) {
            const bool both = (round + pass) % 2 != 0;
            for (unsigned at = 0; at < frames; at += block) {
                const auto start = Clock::now();
                if (both && at % 8192 == 0)
                    pair.select(1 - (at / 8192) % 2);
                players[both].process(input, output, at, block);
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
// What a second filter's load adds: each filter's loudness, and the
// difference in time between the two.
void prepare() {
    std::cout << "workload,round,level_a_ms,level_b_ms,lag_ms,level_a_db,level_b_db,lag_frames\n"
              << std::setprecision(12);
    for (const auto& w : cases) {
        const auto a = fixture(w, {42}), b = fixture(w, {101});
        for (unsigned round = 0; round < 5; ++round) {
            std::array<Clock::time_point, 4> at{Clock::now()};
            const auto level_a = pink_level_db(a);
            at[1] = Clock::now();
            const auto level_b = pink_level_db(b);
            at[2] = Clock::now();
            const auto lag = lag_frames(a, b);
            at[3] = Clock::now();
            std::cout << w.name << ',' << round;
            for (unsigned i = 0; i < 3; ++i)
                std::cout << ','
                          << std::chrono::duration<double, std::milli>(at[i + 1] - at[i]).count();
            std::cout << ',' << level_a.value() << ',' << level_b.value() << ',' << lag.value()
                      << '\n';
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
