// SPDX-License-Identifier: GPL-2.0-or-later
// ROBUST-1: filter changes repeated while audio plays, through the layer
// every plug-in format shares. A control thread loads filters of 1 tap to
// 5 s into a HostFilter, which publishes each to the HostProcessor (back to
// back, so that pending changes coalesce; the same filter again, which plays
// on; and collections), as fast as it can or a few milliseconds apart, and
// sets each output's trim, polarity, mute and delay (EDGE-20), while
// an audio thread calls process() with noise in callbacks of every length up
// to the block, resets now and then and changes bypass, Gain, Mix and Gain
// mode as adapters do. The audio thread runs under an allocation guard (any
// allocation or free there aborts). Checks: every callback succeeds, every
// output sample is finite and within what the filters can make of the input
// (the largest bound, times the input's peak, plus the dry share), and
// nothing allocates on the audio thread. Reported, not judged: each block
// size's callback times (worst, 99.9th percentile, median), since a shared
// machine's timing is not evidence (docs/develop/load-timing.md judges them
// in an optimised build).
//
//   convolver_transition_stress                  the CTest run: 4 s, seed 1
//   convolver_transition_stress --seconds 600 --seed 7
//
// A failure prints the seed and block size that reproduce it.
#include "audio_thread_allocation.hpp"
#include "convolver/host.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace convolver;
namespace {
using Clock = std::chrono::steady_clock;

// A small generator that never allocates, for the audio thread too.
struct Random {
    std::uint64_t state;
    std::uint32_t next() noexcept {
        state = state * 6364136223846793005ULL + 1442695040888963407ULL;
        return static_cast<std::uint32_t>(state >> 33);
    }
    std::size_t below(std::size_t n) noexcept {
        return n ? next() % n : 0;
    }
    float uniform() noexcept { // -1 to 1
        return static_cast<float>(next() >> 7) / 8388608.f - 1.f;
    }
};

constexpr int rate = 48000;
constexpr float input_peak = 0.5f;

// A stereo filter `length` taps long: a dense start, sparse taps after, and
// its last tap, with crossfeed on half of them.
Configuration filter(std::size_t length, Random& r) {
    Configuration c{rate, 2, 2, 0, {}, {}, {}};
    for (std::size_t in = 0; in < 2; ++in)
        for (std::size_t out = 0; out < 2; ++out) {
            if (in != out && r.below(2))
                continue;
            FilterPath p;
            p.impulse.assign(length, 0.f);
            for (std::size_t t = 0; t < std::min<std::size_t>(length, 32); ++t)
                p.impulse[t] = r.uniform() * (in == out ? 0.8f : 0.2f) / float(1 + t);
            for (std::size_t k = 0; k < 64 && length > 32; ++k)
                p.impulse[32 + r.below(length - 32)] = r.uniform() * 0.05f;
            p.impulse.back() = 0.01f;
            p.inputs = {{in, 1.f}};
            p.outputs = {{out, 1.f}};
            c.paths.push_back(std::move(p));
        }
    return c;
}

// The largest sum of tap sizes into one output: the most a full-scale
// input can make there.
double bound(const Configuration& c) {
    std::vector<double> sums(c.output_channels, 0.0);
    for (const auto& p : c.paths) {
        double s = 0;
        for (const float h : p.impulse)
            s += std::abs(double(h));
        for (const auto& o : p.outputs)
            sums[o.channel] += s * std::abs(double(o.gain));
    }
    return *std::max_element(sums.begin(), sums.end());
}

struct Failure {
    std::atomic<bool> seen{false};
    // Written once by the audio thread before `seen`; plain values, so the
    // audio thread does not allocate.
    const char* what = "";
    std::size_t callback = 0;
    double value = 0;
};

struct Run {
    std::size_t block;
    double seconds;
    std::uint64_t seed;
};

// One run: returns false after printing what failed.
bool run(const Run& run) {
    Random r{run.seed * 0x9E3779B97F4A7C15ULL + run.block};
    const HostLayout host{rate, 2, 2};
    std::vector<HostState> filters;
    double largest = 0;
    for (const std::size_t length : {std::size_t{1}, std::size_t{300}, std::size_t{4800},
                                     std::size_t{48000}, std::size_t{5 * 48000}}) {
        auto c = filter(length, r);
        largest = std::max(largest, bound(c));
        filters.push_back(HostState{std::move(c)});
    }
    HostFilter accepted(8);
    HostProcessor processor(unfiltered_playback(host, false, true), run.block);
    const auto install = [&](const HostPlayback& p) {
        if (!processor.keep(p))
            processor.replace(p);
    };

    // Everything the audio thread uses is allocated here.
    std::vector<float> in_l(run.block), in_r(run.block), out_l(run.block), out_r(run.block);
    const std::vector<const float*> ins{in_l.data(), in_r.data()};
    const std::vector<float*> outs{out_l.data(), out_r.data()};
    constexpr std::size_t kept = 1 << 22;
    std::vector<float> times(kept); // Microseconds per callback.
    std::size_t callbacks = 0;
    Failure failure;
    std::atomic<bool> stop{false};
    // The Manual gain at most 0 dB and Clip-safe's at most the inverse of the
    // filter's bound; Mix's dry share at most the input. Estimated may raise
    // a filter, so this test leaves it to native.host_settings.
    const double most = input_peak * std::max(1.0, largest) + input_peak + 1e-4;

    std::thread audio([&] {
        audio_thread = true;
        Random a{run.seed + 17};
        while (!stop.load(std::memory_order_relaxed)) {
            switch (a.below(64)) {
            case 0:
                processor.reset();
                break;
            case 1:
                processor.set_bypass(a.below(4) == 0);
                break;
            case 2:
                processor.set_gain_db(-static_cast<double>(a.below(240)) / 10.0);
                processor.set_mix(static_cast<double>(a.below(101)) / 100.0);
                break;
            case 3:
                processor.set_gain_mode(a.below(2) ? GainMode::set : GainMode::no_clipping);
                processor.set_width(static_cast<double>(a.below(201)) / 100.0);
                processor.set_match_loudness(a.below(2) != 0);
                break;
            default:
                break;
            }
            const std::size_t n = a.below(4) ? run.block : 1 + a.below(run.block);
            for (std::size_t t = 0; t < n; ++t) {
                in_l[t] = a.uniform() * input_peak;
                in_r[t] = a.uniform() * input_peak;
            }
            const auto begun = Clock::now();
            const bool ok = processor.process(ins, outs, n);
            const auto took = std::chrono::duration<float, std::micro>(Clock::now() - begun);
            times[callbacks % kept] = took.count();
            ++callbacks;
            const auto fail = [&](const char* what, double value) {
                if (failure.seen.load(std::memory_order_relaxed))
                    return;
                failure.what = what;
                failure.callback = callbacks;
                failure.value = value;
                failure.seen.store(true, std::memory_order_release);
            };
            if (!ok)
                fail("a callback failed", double(n));
            for (std::size_t t = 0; t < n; ++t)
                for (const float y : {out_l[t], out_r[t]}) {
                    if (!std::isfinite(y))
                        fail("an output sample is not finite", double(y));
                    else if (std::abs(double(y)) > most)
                        fail("an output sample is beyond the filters' bound", double(y));
                }
        }
        audio_thread = false; // The thread's own state is freed as it ends.
    });

    // The control side: loads as an adapter makes them.
    std::size_t loads = 0, refused = 0;
    const auto end = Clock::now() + std::chrono::duration<double>(run.seconds);
    while (Clock::now() < end && !failure.seen.load(std::memory_order_acquire)) {
        const auto pick = r.below(filters.size());
        std::array<HostOutputPlay, 2> plays;
        for (auto& p : plays)
            p = {static_cast<double>(r.uniform()), r.below(2) ? r.below(2401) : 0};
        // At once, or with the filter that comes next.
        const auto after = processor.publications() + r.below(2);
        processor.set_outputs(plays, after);
        processor.set_never_unfiltered(r.below(4) == 0, after);
        try {
            accepted.load(HostState{filters[pick]}, host, install, {}, &processor);
            ++loads;
            if (r.below(4) == 0) { // A newer one at once: the pending change coalesces.
                accepted.load(HostState{filters[r.below(filters.size())]}, host, install, {},
                              &processor);
                ++loads;
            }
            if (r.below(8) == 0) { // The same again plays on (PLUG-38).
                accepted.load(HostState{filters[pick]}, host, install, {}, &processor);
                ++loads;
            }
        } catch (const std::exception& e) {
            ++refused;
            std::cout << "refused: " << e.what() << '\n';
        }
        processor.collect();
        if (r.below(2))
            std::this_thread::sleep_for(std::chrono::microseconds(r.below(5000)));
    }
    stop = true;
    audio.join();
    processor.collect();

    std::vector<float> seen(times.begin(),
                            times.begin() + static_cast<std::ptrdiff_t>(std::min(callbacks, kept)));
    std::sort(seen.begin(), seen.end());
    const auto at = [&](double q) {
        return seen.empty() ? 0.f
                            : seen[std::min(seen.size() - 1,
                                            std::size_t(q * static_cast<double>(seen.size())))];
    };
    const double period_us = 1e6 * double(run.block) / rate;
    char line[256];
    std::snprintf(line, sizeof line,
                  "block %4zu: %zu loads (%zu refused), %zu callbacks; callback us: median %.1f, "
                  "99.9%% %.1f, worst %.1f (period %.0f)\n",
                  run.block, loads, refused, callbacks, double(at(0.5)), double(at(0.999)),
                  seen.empty() ? 0.0 : double(seen.back()), period_us);
    std::cout << line;
    if (failure.seen.load(std::memory_order_acquire)) {
        std::cout << "FAILED: " << failure.what << " (" << failure.value << ") at callback "
                  << failure.callback << "; reproduce with --seed " << run.seed << " --block "
                  << run.block << '\n';
        return false;
    }
    if (refused || loads == 0 || callbacks == 0) {
        std::cout << "FAILED: a load was refused, or nothing ran\n";
        return false;
    }
    return true;
}
} // namespace

int main(int argc, char** argv) {
    double seconds = 4;
    std::uint64_t seed = 1;
    std::size_t only_block = 0;
    try {
        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            if (i + 1 >= argc)
                throw std::invalid_argument("missing value for " + arg);
            if (arg == "--seconds")
                seconds = std::stod(argv[++i]);
            else if (arg == "--seed")
                seed = std::stoull(argv[++i]);
            else if (arg == "--block")
                only_block = std::stoul(argv[++i]);
            else
                throw std::invalid_argument("unknown argument " + arg);
        }
    } catch (const std::exception& e) {
        std::cerr << e.what()
                  << "\nusage: convolver_transition_stress [--seconds S] [--seed N] [--block B]\n";
        return 2;
    }
    bool ok = true;
    const std::vector<std::size_t> blocks =
        only_block ? std::vector<std::size_t>{only_block} : std::vector<std::size_t>{64, 512};
    for (const auto block : blocks)
        ok = run({block, seconds / double(blocks.size()), seed}) && ok;
    if (!ok)
        return 1;
    std::cout << "transition stress passed\n";
}
