// SPDX-License-Identifier: GPL-2.0-or-later
// PERF-68. Link the same driver against each revision's Release core.
// See docs/develop/fft-measurements.md. Linux thread CPU excludes descheduling.
#include "convolver/engine.hpp"
#include "partitions.hpp"
#include <algorithm>
#include <bit>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
using namespace convolver;
double work = 0;
void probe(const detail::StageWork& w) noexcept {
    work += w.cost;
}
double cpu_ns() {
    timespec t{};
    if (clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t))
        throw std::runtime_error("cannot read thread CPU time");
    return double(t.tv_sec) * 1e9 + t.tv_nsec;
}
struct Case {
    unsigned taps, inputs, outputs, latency;
    bool dense = false;
};
void measure(Case c, bool model) {
    Configuration config{48000, c.inputs, c.outputs, 0, {}, {}, {}};
    std::uint32_t seed = 42;
    auto noise = [&]() {
        seed = 1664525U * seed + 1013904223U;
        return float(seed >> 8) / 16777216.f - .5f;
    };
    for (unsigned i = 0; i < c.inputs; ++i) {
        for (unsigned o = 0; o < c.outputs; ++o) {
            if (!c.dense && o % c.inputs != i)
                continue;
            auto& p = config.paths.emplace_back();
            p.inputs = {{i, 1}};
            p.outputs = {{o, 1}};
            p.impulse.resize(c.taps);
            for (float& x : p.impulse)
                x = noise() * .001f;
        }
    }
    constexpr unsigned block = 64, period = 16384 / block, count = period * 32;
    std::vector<float> in(block * c.inputs), out(block * c.outputs);
    std::generate(in.begin(), in.end(), noise);
    detail::probe_stage_work(model ? probe : nullptr);
    Engine engine(config, c.latency);
    for (unsigned i = 0; i < c.taps / block + 2 * period; ++i)
        engine.process(in, out, block);
    std::vector<double> samples(count);
    std::uint64_t hash = 0;
    for (double& x : samples) {
        work = 0;
        const auto start = model ? 0 : cpu_ns();
        engine.process(in, out, block);
        x = model ? work : cpu_ns() - start;
        if (model)
            for (float y : out)
                hash = hash * 31 + std::bit_cast<std::uint32_t>(y);
    }
    double peak = 0;
    for (unsigned i = 0; i < period; i++) {
        std::vector<double> pos;
        for (unsigned j = i; j < count; j += period)
            pos.push_back(samples[j]);
        std::ranges::sort(pos);
        peak = std::max(peak, (pos[15] + pos[16]) / 2);
    }
    std::ranges::sort(samples);
    const auto start = cpu_ns();
    for (unsigned i = 0; i < count; ++i)
        engine.process(in, out, block);
    const double ns_frame = (cpu_ns() - start) / (count * block);
    std::printf("%s,%u,%u,%u,%zu,%u,%.1f,%.1f,%.1f,%.3f,%llx\n", fft_backend_name(), c.taps,
                c.inputs, c.outputs, config.paths.size(), c.latency, samples[99 * count / 100],
                samples[999 * count / 1000], peak, ns_frame, static_cast<unsigned long long>(hash));
}
} // namespace
int main(int argc, char** argv) {
    const bool model = argc == 2 && std::string_view(argv[1]) == "--model";
    if (argc != 1 && !model)
        return 2;
    constexpr Case cases[] = {{2048, 2, 2, 0},          {65536, 2, 2, 0},   {65536, 2, 2, 256},
                              {65536, 8, 8, 0},         {65536, 2, 6, 0},   {65536, 8, 8, 0, true},
                              {480000, 2, 2, 0},        {1440000, 2, 2, 0}, {1440000, 2, 2, 256},
                              {1440000, 2, 2, 0, true}, {2880000, 2, 2, 0}};
    for (auto c : cases)
        measure(c, model);
}
