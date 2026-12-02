// SPDX-License-Identifier: GPL-2.0-or-later
// PERF-54: many instances in Gain mode Estimated, each with a different long
// filter, as when a host opens a project. Each instance loads its filter (on
// the "host's" thread, one after another) and starts its search on its own
// HostEstimator thread, so the searches run at once. Prints the time from
// the first load to the last estimate, the estimates actually found (not
// taken from the figure cache) and the process's peak memory. Then plays the
// project again with fresh instances, as Audacity does at every Play.
// Run one filter count per process, so each peak is its own.
#include "convolver/host.hpp"
#include "figure_cache.hpp"
#include "host_estimator.hpp"
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <psapi.h>
#else
#include <sys/resource.h>
#endif

namespace {
using namespace convolver;
using Clock = std::chrono::steady_clock;

double peak_mib() {
#if defined(_WIN32)
    PROCESS_MEMORY_COUNTERS counters{};
    GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof counters);
    return static_cast<double>(counters.PeakWorkingSetSize) / (1024.0 * 1024.0);
#else
    rusage usage{};
    getrusage(RUSAGE_SELF, &usage);
#if defined(__APPLE__)
    return static_cast<double>(usage.ru_maxrss) / (1024.0 * 1024.0); // Bytes.
#else
    return static_cast<double>(usage.ru_maxrss) / 1024.0; // KiB.
#endif
#endif
}

// A stereo filter of decaying noise, different for each seed.
Configuration filter(std::uint32_t seed, std::size_t taps) {
    Configuration c{48000, 2, 2, 0, {}, {}, {}};
    for (std::size_t channel = 0; channel < 2; ++channel) {
        FilterPath p;
        p.inputs = {{channel, 1}};
        p.outputs = {{channel, 1}};
        p.impulse.resize(taps);
        for (std::size_t t = 0; t < taps; ++t) {
            seed = 1664525 * seed + 1013904223;
            p.impulse[t] = 0.1f * (static_cast<float>(seed >> 8) / 16777216.f - .5f) *
                           std::exp(-8.0f * static_cast<float>(t) / static_cast<float>(taps));
        }
        c.paths.push_back(std::move(p));
    }
    return c;
}

struct Instance {
    std::mutex mutex;
    HostFilter filter;
    std::unique_ptr<HostEstimator> estimator;
};

// Opens (or plays) the project: loads every filter in Estimated, starts each
// search, and waits for the last estimate. Returns the milliseconds to it.
double open(const std::vector<Configuration>& filters, GainMode mode, double& loading_ms) {
    std::mutex mutex;
    std::condition_variable arrived;
    std::size_t answers = 0, failures = 0, searches = 0;
    std::vector<std::unique_ptr<Instance>> instances;
    const auto start = Clock::now();
    for (const auto& c : filters) {
        auto instance = std::make_unique<Instance>();
        instance->estimator = std::make_unique<HostEstimator>(
            [&, i = instance.get()](const HostEstimateFound& found, const std::string& why) {
                {
                    const std::lock_guard lock(i->mutex);
                    static_cast<void>(i->filter.estimate_found(found));
                }
                const std::lock_guard lock(mutex);
                ++answers;
                failures += !why.empty();
                arrived.notify_all();
            });
        HostState state{c};
        state.settings = HostSettings{0, 1, 0, mode};
        {
            const std::lock_guard lock(instance->mutex);
            instance->filter.find_estimates_later(true);
            instance->filter.load(std::move(state), HostLayout{48000, 2, 2},
                                  [](const HostPlayback&) {});
            if (!instance->filter.filter())
                throw std::runtime_error("a filter was not accepted");
            // None wanted when the figure cache had the estimate.
            if (mode == GainMode::estimate && !instance->filter.gains().estimate_db &&
                !instance->filter.gains().estimate_failed && !instance->filter.estimate_wanted())
                throw std::runtime_error("no estimate and no search for one");
            if (instance->filter.estimate_wanted()) {
                ++searches;
                if (!instance->estimator->search(instance->filter))
                    throw std::runtime_error("a search could not start");
            }
        }
        instances.push_back(std::move(instance));
    }
    loading_ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    std::unique_lock lock(mutex);
    arrived.wait(lock, [&] { return answers >= searches; });
    const double ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
    lock.unlock();
    if (failures)
        throw std::runtime_error(std::to_string(failures) + " searches failed");
    for (auto& i : instances)
        i->estimator->stop(); // Before the instance's filter goes.
    return ms;
}
} // namespace

int main(int argc, char** argv) {
    try {
        if (argc < 3 || argc > 5)
            throw std::invalid_argument("usage: convolver_estimates_at_once_benchmark FILTERS "
                                        "SECONDS [PLAYS] [estimated|manual]");
        const auto count = std::stoul(argv[1]);
        const auto seconds = std::stod(argv[2]);
        const auto plays = argc >= 4 ? std::stoul(argv[3]) : 2UL;
        // Manual: the same instances with no estimate, for their own memory.
        const std::string mode_name = argc == 5 ? argv[4] : "estimated";
        const auto mode = mode_name == "manual" ? GainMode::set : GainMode::estimate;
        if (!count || count > 64 || !(seconds > 0) || seconds > 120 || plays > 10 ||
            (mode_name != "manual" && mode_name != "estimated"))
            throw std::invalid_argument("invalid filters, seconds, plays or mode");
        const auto taps = static_cast<std::size_t>(std::lround(seconds * 48000));
        std::vector<Configuration> filters;
        for (std::uint32_t i = 0; i < count; ++i)
            filters.push_back(filter(i + 1, taps));
        const double before = peak_mib();
        detail::clear_figure_cache();
        std::cout << "backend,kernels,mode,filters,seconds,pass,loading_ms,last_estimate_ms,"
                     "estimates_found,peak_mib,filters_mib\n";
        for (std::size_t pass = 0; pass <= plays; ++pass) {
            const auto found = detail::figure_cache_counts().estimates;
            double loading = 0;
            const double ms = open(filters, mode, loading);
            std::cout << fft_backend_name() << ',' << cpu_kernels_name() << ',' << mode_name << ','
                      << count << ',' << seconds << ','
                      << (pass ? "play " + std::to_string(pass) : "open") << ',' << std::fixed
                      << std::setprecision(1) << loading << ',' << ms << ','
                      << detail::figure_cache_counts().estimates - found << ',' << peak_mib() << ','
                      << before << '\n'
                      << std::defaultfloat << std::setprecision(6) << std::flush;
        }
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
