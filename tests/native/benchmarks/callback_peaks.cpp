// SPDX-License-Identifier: GPL-2.0-or-later
// PERF-68: the engine's callback times with the largest stage's early
// transforms off ("before") and on ("after"), in one process. For each
// workload one engine switches between the two schedules a cycle of the
// largest block at a time, alternating which comes first, so both use the
// same memory. The busiest recurring position is the highest, over the
// positions in that cycle, of the median time at that position; the mean
// is all the work. --model reports the engine's own cost weights instead
// of times, from two engines fed the same input, whose output must match
// bit for bit.
// docs/develop/fft-measurements.md#avoiding-simultaneous-transforms
#include "convolver/engine.hpp"
#include "engine_access.hpp"
#include "partitions.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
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
enum class Order { original, reversed, identical, balanced };
void measure(const Case& c, bool model, std::size_t cycles, Order order, int trial) {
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
    const bool diagnostic = trial != 0;
    std::clock_t cpu[2]{};
    std::uint32_t order_seed = 3271U * static_cast<unsigned>(trial);
    for (auto& v : samples)
        v.reserve((cycles / 2 + 1) * period);
    // Fill the history and settle the schedule, then measure.
    const std::size_t warm = c.taps / (block * period) + 3;
    for (std::size_t cycle = 0; cycle < warm + cycles; ++cycle) {
        for (auto& x : in)
            x = noise();
        // Assign each group of four ABBA or BAAB independently of
        // the audio RNG. Each schedule sees both parities equally.
        if (cycle >= warm && (cycle - warm) % 4 == 0)
            order_seed = 1664525U * order_seed + 1013904223U;
        for (int turn = 0; turn < 2; ++turn) {
            int which = cycle % 2 ? 1 - turn : turn;
            if (order == Order::reversed)
                which = 1 - which;
            if (order == Order::balanced && cycle >= warm) {
                const auto pos = (cycle - warm) % 4;
                which = int((pos == 1 || pos == 2) != (order_seed >> 31 != 0));
            }
            // One engine plays the input once, in one schedule or the
            // other; the model's two engines play it with both.
            auto& engine = model && which ? *second : first;
            if (!model && turn)
                break;
            detail::EngineAccess::look_ahead(engine, which == 1 && order != Order::identical);
            const auto start_cpu = diagnostic ? std::clock() : 0;
            for (std::size_t i = 0; i < period; ++i) {
                const std::span<const float> from(in.data() + i * block * c.inputs,
                                                  block * c.inputs);
                const std::span<float> to(out[order == Order::balanced ? 0 : which].data() +
                                              i * block * c.outputs,
                                          block * c.outputs);
                work = 0;
                const auto start = Clock::now();
                engine.process(from, to, block);
                const auto ns =
                    std::chrono::duration<double, std::nano>(Clock::now() - start).count();
                if (cycle >= warm)
                    samples[which].push_back(model ? work : ns);
            }
            if (diagnostic && cycle >= warm)
                cpu[which] += std::clock() - start_cpu;
        }
        if (model && std::memcmp(out[0].data(), out[1].data(), out[0].size() * sizeof(float)))
            throw std::runtime_error("the schedules' output differs");
    }
    const auto a = summarize(samples[0], period), b = summarize(samples[1], period);
    const auto change = [](double x, double y) { return 100 * (y / x - 1); };
    if (diagnostic) {
        // Keep the raw mean. For diagnosis, also cap pauses at twice
        // the median of the same callback position in the same arm.
        double capped[2]{}, typical[2]{}, longest[2]{};
        for (int arm = 0; arm < 2; ++arm) {
            const auto& times = samples[arm];
            const auto n = times.size() / period;
            std::vector<double> at(n);
            for (std::size_t pos = 0; pos < period; ++pos) {
                for (std::size_t j = 0; j < n; ++j)
                    at[j] = times[j * period + pos];
                std::sort(at.begin(), at.end());
                typical[arm] += at[n / 2] / double(period);
                longest[arm] = std::max(longest[arm], at.back());
                for (double x : at)
                    capped[arm] += std::min(x, 2 * at[n / 2]) / double(times.size());
            }
        }
        std::printf("DIAG,%d,%d,%u,%u,%u,%zu,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,"
                    "%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f,%.1f\n",
                    trial, int(order), c.taps, c.inputs, c.outputs, config.paths.size(), a.peak,
                    b.peak, a.mean, b.mean, a.p99, b.p99, a.p999, b.p999,
                    double(cpu[0]) * 1e9 / CLOCKS_PER_SEC / double(samples[0].size()),
                    double(cpu[1]) * 1e9 / CLOCKS_PER_SEC / double(samples[1].size()), typical[0],
                    typical[1], capped[0], capped[1], longest[0], longest[1]);
        std::fflush(stdout);
        return;
    }
    std::printf(
        "%s,%u,%u,%u,%zu,%u,%.1f,%.1f,%+.1f,%.1f,%.1f,%+.1f,%.1f,%.1f,%+.1f,%.1f,%.1f,%+.1f\n",
        fft_backend_name(), c.taps, c.inputs, c.outputs, config.paths.size(), c.latency, a.peak,
        b.peak, change(a.peak, b.peak), a.mean, b.mean, change(a.mean, b.mean), a.p99, b.p99,
        change(a.p99, b.p99), a.p999, b.p999, change(a.p999, b.p999));
    std::fflush(stdout);
}
} // namespace

int main(int argc, char** argv) {
    bool model = false, diagnose = false;
    std::size_t cycles = 64;
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--model")
            model = true;
        else if (arg == "--diagnose")
            diagnose = true;
        else if (arg == "--cycles" && i + 1 < argc)
            cycles = std::strtoul(argv[++i], nullptr, 10);
        else {
            std::fprintf(stderr, "usage: %s [--model] [--cycles N]\n", argv[0]);
            return 2;
        }
    }
    if (cycles < 2)
        cycles = 2;
    constexpr Case cases[] = {
        {2048, 2, 2, 0, false},    {65536, 2, 2, 0, false},     {65536, 2, 2, 256, false},
        {65536, 2, 6, 0, false},   {65536, 6, 6, 0, false},     {65536, 8, 8, 0, false},
        {65536, 8, 8, 0, true},    {480000, 2, 2, 0, false},    {480000, 2, 6, 0, false},
        {1440000, 2, 2, 0, false}, {1440000, 2, 2, 256, false}, {1440000, 2, 2, 0, true}};
    if (diagnose) {
        if (model || cycles % 4 != 0)
            return 2;
        std::puts("tag,trial,order,taps,inputs,outputs,paths,peak0,peak1,mean0,mean1,p990,p991,"
                  "p9990,p9991,cpu0,cpu1,typical0,typical1,capped0,capped1,max0,max1");
        for (int trial = 1; trial <= 4; ++trial)
            for (int j = 0; j < 4; ++j)
                for (auto index : {1, 3, 4, 5, 6, 9})
                    measure(cases[index], false, cycles, Order((j + trial - 1) % 4), trial);
        return 0;
    }
    std::printf("backend,taps,inputs,outputs,paths,latency,peak_before,peak_after,peak_change,"
                "mean_before,mean_after,mean_change,p99_before,p99_after,p99_change,"
                "p999_before,p999_after,p999_change\n");
    try {
        for (const auto& c : cases)
            measure(c, model, cycles, Order::original, 0);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
