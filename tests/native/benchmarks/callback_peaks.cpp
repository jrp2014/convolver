// SPDX-License-Identifier: GPL-2.0-or-later
// PERF-68: the engine's callback times with the largest stage's early
// transforms off ("before") and on ("after"), in one process. For each
// workload one engine switches every 256 callbacks. The timed comparison
// always assigns even cycles to before and odd cycles to after. The two
// schedules share engine storage but have separate output buffers. See
// the Mac controls in fft-measurements.md for the balanced comparison.
// The busiest recurring position is the highest of the 256 position
// medians. The mean includes any pauses while the callback runs.
// --model reports the engine's own cost weights from two engines fed
// the same input. Their output must match bit for bit.
// docs/develop/fft-measurements.md#avoiding-simultaneous-transforms
#include "convolver/engine.hpp"
#include "engine_access.hpp"
#include "partitions.hpp"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace {
using namespace convolver;
using Clock = std::chrono::steady_clock;
double work = 0;
void probe(const detail::StageWork& w) noexcept {
    work += w.cost;
}
struct Case {
    unsigned taps, inputs, outputs, latency;
    bool dense; // Every input to every output.
};
struct Summary {
    double peak, mean, p99, p999;
};
Summary summarize(const std::vector<double>& samples, std::size_t period) {
    const auto cycles = samples.size() / period;
    double peak = 0;
    std::vector<double> at(cycles);
    for (std::size_t i = 0; i < period; ++i) {
        for (std::size_t j = 0; j < cycles; ++j)
            at[j] = samples[j * period + i];
        std::nth_element(at.begin(), at.begin() + static_cast<std::ptrdiff_t>(cycles / 2),
                         at.end());
        peak = std::max(peak, at[cycles / 2]);
    }
    auto sorted = samples;
    std::sort(sorted.begin(), sorted.end());
    double sum = 0;
    for (const auto x : samples)
        sum += x;
    const auto n = sorted.size();
    return {peak, sum / static_cast<double>(n), sorted[99 * n / 100], sorted[999 * n / 1000]};
}
void measure(const Case& c, bool model, std::size_t cycles) {
    Configuration config{48000, c.inputs, c.outputs, 0, {}, {}, {}};
    std::uint32_t seed = 42;
    const auto noise = [&] {
        seed = 1664525U * seed + 1013904223U;
        return static_cast<float>(seed >> 8) / 16777216.f - .5f;
    };
    for (unsigned i = 0; i < c.inputs; ++i)
        for (unsigned o = 0; o < c.outputs; ++o) {
            if (!c.dense && o % c.inputs != i)
                continue;
            auto& p = config.paths.emplace_back();
            p.inputs = {{i, 1}};
            p.outputs = {{o, 1}};
            p.impulse.resize(c.taps);
            for (auto& x : p.impulse)
                x = noise() * .001f;
        }
    constexpr std::size_t block = 64;
    const std::size_t period = detail::partition_layout().largest / block;
    detail::probe_stage_work(model ? probe : nullptr);
    Engine first(config, c.latency);
    std::optional<Engine> second;
    if (model)
        second.emplace(config, c.latency);
    detail::probe_stage_work(nullptr);
    std::vector<float> in(period * block * c.inputs);
    std::vector<float> out[2] = {std::vector<float>(period * block * c.outputs),
                                 std::vector<float>(period * block * c.outputs)};
    std::vector<double> samples[2];
    // Fill the history and settle the schedule, then measure.
    const std::size_t warm = c.taps / (block * period) + 3;
    for (std::size_t cycle = 0; cycle < warm + cycles; ++cycle) {
        for (auto& x : in)
            x = noise();
        for (int turn = 0; turn < 2; ++turn) {
            const int which = cycle % 2 ? 1 - turn : turn;
            // Only turn 0 runs in timing mode, so the cycle number alone
            // determines the schedule and which output buffer it uses.
            // Only --model sends the same input through both schedules.
            auto& engine = model && which ? *second : first;
            if (!model && turn)
                break;
            detail::EngineAccess::look_ahead(engine, which == 1);
            for (std::size_t i = 0; i < period; ++i) {
                const std::span<const float> from(in.data() + i * block * c.inputs,
                                                  block * c.inputs);
                const std::span<float> to(out[which].data() + i * block * c.outputs,
                                          block * c.outputs);
                work = 0;
                const auto start = Clock::now();
                engine.process(from, to, block);
                const auto ns =
                    std::chrono::duration<double, std::nano>(Clock::now() - start).count();
                if (cycle >= warm)
                    samples[which].push_back(model ? work : ns);
            }
        }
        if (model && std::memcmp(out[0].data(), out[1].data(), out[0].size() * sizeof(float)))
            throw std::runtime_error("the schedules' output differs");
    }
    const auto a = summarize(samples[0], period), b = summarize(samples[1], period);
    const auto change = [](double x, double y) { return 100 * (y / x - 1); };
    std::printf(
        "%s,%u,%u,%u,%zu,%u,%.1f,%.1f,%+.1f,%.1f,%.1f,%+.1f,%.1f,%.1f,%+.1f,%.1f,%.1f,%+.1f\n",
        fft_backend_name(), c.taps, c.inputs, c.outputs, config.paths.size(), c.latency, a.peak,
        b.peak, change(a.peak, b.peak), a.mean, b.mean, change(a.mean, b.mean), a.p99, b.p99,
        change(a.p99, b.p99), a.p999, b.p999, change(a.p999, b.p999));
    std::fflush(stdout);
}
} // namespace

int main(int argc, char** argv) {
    bool model = false;
    std::size_t cycles = 64;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--model")
            model = true;
        else if (arg == "--cycles" && i + 1 < argc) {
            const std::string_view value = argv[++i];
            const auto end = value.data() + value.size();
            const auto result = std::from_chars(value.data(), end, cycles);
            // Keep equal sample counts and at most 64 MiB per schedule at 256 calls/cycle.
            if (result.ec != std::errc{} || result.ptr != end || cycles < 2 || cycles > 65536 ||
                cycles % 2 != 0) {
                std::fprintf(stderr, "--cycles requires an even number from 2 to 65536\n");
                return 2;
            }
        } else {
            std::fprintf(stderr, "usage: %s [--model] [--cycles N]\n", argv[0]);
            return 2;
        }
    }
    constexpr Case cases[] = {
        {2048, 2, 2, 0, false},    {65536, 2, 2, 0, false},     {65536, 2, 2, 256, false},
        {65536, 2, 6, 0, false},   {65536, 6, 6, 0, false},     {65536, 8, 8, 0, false},
        {65536, 8, 8, 0, true},    {480000, 2, 2, 0, false},    {480000, 2, 6, 0, false},
        {1440000, 2, 2, 0, false}, {1440000, 2, 2, 256, false}, {1440000, 2, 2, 0, true}};
    std::printf("backend,taps,inputs,outputs,paths,latency,peak_before,peak_after,peak_change,"
                "mean_before,mean_after,mean_change,p99_before,p99_after,p99_change,"
                "p999_before,p999_after,p999_change\n");
    try {
        for (const auto& c : cases)
            measure(c, model, cycles);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
