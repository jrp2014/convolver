// SPDX-License-Identifier: GPL-2.0-or-later
#include "attenuation.hpp"
#include "cases.hpp"
#include "convolver/engine.hpp"
#include "engine_access.hpp"
#include "engine_run.hpp"
#include "kernels.hpp"
#include "oracle.hpp"
#include "partitions.hpp"
#include "require.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <limits>
#include <new>
#include <numbers>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#if defined(_WIN32)
#include <malloc.h>
#endif

// The processing and reset contract forbids C++ heap allocation. FFTW plans
// and scratch storage have already been prepared before this guard is enabled.
constexpr std::size_t unlimited = std::numeric_limits<std::size_t>::max();
static std::size_t allocation_limit = unlimited;
static std::size_t allocated_bytes = 0; // Every allocation's size (PERF-35).
void* operator new(std::size_t bytes) {
    bytes = std::max(bytes, std::size_t{1});
    allocated_bytes += bytes;
    if (bytes > allocation_limit)
        throw std::bad_alloc();
    if (auto* p = std::malloc(bytes))
        return p;
    throw std::bad_alloc();
}
// GCC warns that free() here mismatches the operator new above once this
// delete is inlined; both use malloc's heap, so the pair matches.
#if defined(__GNUC__) && !defined(__clang__) && !defined(CONVOLVER_CHECK_FALSE_WARNINGS)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#endif
void operator delete(void* p) noexcept {
    std::free(p);
}
#if defined(__GNUC__) && !defined(__clang__) && !defined(CONVOLVER_CHECK_FALSE_WARNINGS)
#pragma GCC diagnostic pop
#endif
#include "replaced_allocation.hpp"
// The aligned forms too: the engine's own FFT buffers use them (fft.hpp).
void* operator new(std::size_t bytes, std::align_val_t alignment) {
    bytes = std::max(bytes, std::size_t{1});
    allocated_bytes += bytes;
    if (bytes > allocation_limit)
        throw std::bad_alloc();
    const auto boundary = std::max(static_cast<std::size_t>(alignment), sizeof(void*));
    void* p = nullptr;
#if defined(_WIN32)
    p = _aligned_malloc(bytes, boundary);
#else
    if (posix_memalign(&p, boundary, bytes) != 0)
        p = nullptr;
#endif
    if (!p)
        throw std::bad_alloc();
    return p;
}
void* operator new[](std::size_t bytes, std::align_val_t alignment) {
    return ::operator new(bytes, alignment);
}
// The same GCC warning, and the same answer.
#if defined(__GNUC__) && !defined(__clang__) && !defined(CONVOLVER_CHECK_FALSE_WARNINGS)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#endif
void operator delete(void* p, std::align_val_t) noexcept {
#if defined(_WIN32)
    _aligned_free(p);
#else
    std::free(p);
#endif
}
void operator delete[](void* p, std::align_val_t alignment) noexcept {
    ::operator delete(p, alignment);
}
void operator delete(void* p, std::size_t, std::align_val_t alignment) noexcept {
    ::operator delete(p, alignment);
}
void operator delete[](void* p, std::size_t, std::align_val_t alignment) noexcept {
    ::operator delete(p, alignment);
}
#if defined(__GNUC__) && !defined(__clang__) && !defined(CONVOLVER_CHECK_FALSE_WARNINGS)
#pragma GCC diagnostic pop
#endif

using namespace convolver;
namespace {
using ::convolver::test::require;
template <class F> void rejects(F f) {
    try {
        f();
    } catch (const std::invalid_argument&) {
        return;
    } catch (const std::length_error&) {
        return;
    }
    throw std::runtime_error("expected invalid_argument/length_error");
}
Configuration mono(std::vector<float> impulse = {1}) {
    return {48000, 1, 1, 0, {0}, {0}, {{std::move(impulse), {{0, 1}}, {{0, 1}}}}};
}
using test::oracle;
using test::run;
using test::tail;
// The worst oracle error is reported relative to the peak of the case's
// expected output, because float rounding scales with the signal: a louder
// case has a larger absolute error at the same accuracy. The report names the
// case, so a new loud test is not mistaken for a loss of accuracy.
struct OracleError {
    double relative = 0, absolute = 0, peak = 0; // relative = absolute / peak.
    const char* group = "";
    const char* kernels = "";
    std::size_t block = 0;
};
const char* oracle_group = "";        // The test function running, set by main.
std::vector<OracleError> group_worst; // One entry per group and kernel set, in run order.
OracleError worst_absolute;           // The case with the largest |actual - oracle|.
void record(const std::vector<float>& actual, const std::vector<double>& expected,
            std::size_t block) {
    OracleError e{0, 0, 0, oracle_group, detail::kernels().name, block};
    for (std::size_t i = 0; i < actual.size(); ++i) {
        e.absolute = std::max(e.absolute, std::abs(actual[i] - expected[i]));
        e.peak = std::max(e.peak, std::abs(expected[i]));
    }
    if (e.peak > 0)
        e.relative = e.absolute / e.peak;
    if (e.absolute > worst_absolute.absolute || worst_absolute.group[0] == 0)
        worst_absolute = e;
    // Silent cases (any error is caught by the tolerance below) and the
    // single exact case of invalid() add nothing to the relative report.
    if (e.peak == 0 || std::string_view(e.group) == "invalid inputs")
        return;
    if (group_worst.empty() || std::string_view(group_worst.back().group) != e.group ||
        std::string_view(group_worst.back().kernels) != e.kernels)
        group_worst.push_back(e);
    else if (e.relative > group_worst.back().relative)
        group_worst.back() = e;
}
void report_oracle_errors() {
    if (group_worst.empty())
        return;             // No case compared with the oracle (an idle case run alone).
    std::ostringstream out; // Keeps the formatting off std::cout.
    const auto line = [&out](const std::string& label, const OracleError& e) {
        out << "  " << std::left << std::setw(46) << label << std::right << std::setprecision(3)
            << e.relative << " of peak (" << e.relative / std::numeric_limits<float>::epsilon()
            << " float epsilons); " << e.absolute << " absolute at peak " << e.peak
            << ", B = " << e.block << '\n';
    };
    const auto name = [](const OracleError& e) { return std::string(e.group) + ", " + e.kernels; };
    out << "Worst error against the double oracle, relative to the output peak, by group of "
           "cases and kernel set:\n";
    const OracleError* worst = &group_worst.front();
    for (const auto& e : group_worst) {
        line(name(e), e);
        if (e.relative > worst->relative)
            worst = &e;
    }
    line("overall: " + name(*worst), *worst);
    line("largest absolute: " + name(worst_absolute), worst_absolute);
    out << "  (Absolute errors grow with the signal level; compare the relative figures.)\n";
    std::cout << out.str();
}
void close(const std::vector<float>& actual, const std::vector<double>& expected,
           std::size_t block) {
    require(actual.size() == expected.size(), "output size");
    record(actual, expected, block);
    for (std::size_t i = 0; i < actual.size(); ++i)
        if (!std::isfinite(actual[i]) ||
            std::abs(actual[i] - expected[i]) > 2e-5 * (1 + std::abs(expected[i])))
            throw std::runtime_error("oracle mismatch at " + std::to_string(i) + ": " +
                                     std::to_string(actual[i]) + " versus " +
                                     std::to_string(expected[i]));
}
void scenario(const Configuration& c, std::size_t b, const std::vector<float>& in,
              FftOptions options = {}) {
    Engine engine(c, b, options);
    require(engine.latency_frames() == b, "latency");
    require(engine.tail_frames() == tail(c), "tail");
    auto expected = oracle(c, in, b);
    auto a = run(engine, in, expected.size() / c.output_channels, {1, 7, 2, 31, 3});
    close(a, expected, b);
    engine.reset();
    engine.process({}, {}, 0);
    auto whole = run(engine, in, expected.size() / c.output_channels, {expected.size()});
    require(a == whole, "chunk invariance");
    engine.reset();
    std::vector<float> silence((b * 4 + tail(c)) * c.output_channels, 1);
    engine.process({}, silence, silence.size() / c.output_channels);
    require(std::all_of(silence.begin(), silence.end(), [](float x) { return x == 0; }),
            "reset/silence");
}
void cases() {
    for (auto b :
         {std::size_t(1), std::size_t(3), std::size_t(8), std::size_t(17), std::size_t(64)}) {
        scenario(mono(), b, {1, 0, -0.25f, 0.75f, 0, 0});
        scenario(mono({0, 0, 0}), b, {1, 2, -1});
        for (auto length : {b, b + 1, 2 * b, 3 * b + 2}) {
            std::vector<float> h(length);
            h.front() = .5f;
            h.back() = -.25f;
            scenario(mono(h), b, {1, -1, .125f, .75f});
        }
    }
    std::mt19937 random(0x5eed1234);
    std::uniform_real_distribution<float> sample(-.6f, .6f);
    for (std::size_t trial = 0; trial < 30; ++trial) {
        std::size_t b = 1 + random() % 31;
        Configuration c{44100,
                        3,
                        4,
                        0,
                        {random() % 41, random() % 41, random() % 41},
                        {random() % 41, random() % 41, random() % 41, random() % 41},
                        {}};
        for (std::size_t path = 0; path < 5; ++path) {
            FilterPath p;
            p.impulse.resize(1 + random() % (b * 4 + 3));
            for (auto& x : p.impulse)
                x = sample(random);
            p.inputs = {{path % 3, sample(random)}, {(path + 1) % 3, sample(random)}};
            p.outputs = {{path % 4, sample(random)}, {(path + 2) % 4, sample(random)}};
            c.paths.push_back(std::move(p));
        }
        std::vector<float> in((1 + random() % 99) * c.input_channels);
        for (auto& x : in)
            x = sample(random);
        scenario(c, b, in);
        // Measured planning under every layout. Unlimited exhaustive planning
        // takes seconds a transform above 32 points (10 s at 128 in a Release
        // build), so it runs only under the smallest layout (to 32 points);
        // elsewhere it is time-limited, and a time-limited plan is no
        // exhaustive wisdom, so the wisdom-only exhaustive case runs there
        // alone. native.fft_planning tunes every size the default layout uses.
        if (trial < 4 && fft_supports_wisdom()) {
            const bool small = detail::partition_layout().largest <= 16;
            scenario(c, b, in, {FftPlanning::measure, false});
            scenario(c, b, in, {FftPlanning::patient, false});
            scenario(c, b, in, {FftPlanning::patient, true});
            scenario(c, b, in, {FftPlanning::exhaustive, false, small ? 0.0 : 0.02});
            if (small)
                scenario(c, b, in, {FftPlanning::exhaustive, true});
            scenario(c, b, in, {FftPlanning::patient, false, 0.5});
        }
    }
    // The largest input and output delays are on disconnected channels; they must not inflate tail.
    Configuration sparse{48000, 2, 2, 0, {2, 99}, {88, 3}, {{{1, 0, 0}, {{0, 1}}, {{1, 1}}}}};
    scenario(sparse, 7, {1, 0, 0, 1, .5f, 0});
    auto zero = mono({1, 2});
    zero.paths[0].inputs[0].gain = 0;
    scenario(zero, 3, {1});
    // Independent differently sized instances remain valid when their processing is interleaved.
    Engine one(mono({.5f, -.25f}), 3), two(mono({1, 0, 0, 1}), 8);
    std::vector<float> in = {1, .25f, -.5f};
    auto expected_one = oracle(mono({.5f, -.25f}), in, 3),
         expected_two = oracle(mono({1, 0, 0, 1}), in, 8);
    std::vector<float> first(1);
    one.process(std::span<const float>(in).first(1), first, 1);
    close(run(two, in, expected_two.size(), {1, 9}), expected_two, 8);
    std::vector<float> remaining(in.begin() + 1, in.end());
    auto rest = run(one, remaining, expected_one.size() - 1, {2, 1});
    first.insert(first.end(), rest.begin(), rest.end());
    close(first, expected_one, 3);
    Engine moved(std::move(one));
    moved.reset();
    close(run(moved, in, expected_one.size(), {7}), expected_one, 3);
}
// Paths with identical ordered input routes share one forward transform and history.
// Check sharing against the oracle and against separately prepared single-path engines.
void shared_input_mixes() {
    std::mt19937 random(0x5aa7ed);
    std::uniform_real_distribution<float> sample(-.6f, .6f);
    for (std::size_t trial = 0; trial < 24; ++trial) {
        const std::size_t b = 1 + random() % 19;
        Configuration c{48000, 2, 3, 0, {random() % 9, random() % 9}, {}, {}};
        if (trial % 2)
            c.output_delays = {random() % 9, random() % 9, random() % 9};
        const float g = sample(random);
        // Same channels in a different order, and signed zero gains, are distinct mixes.
        const std::vector<std::vector<Route>> pool{{{0, 1}},           {{1, g}},
                                                   {{0, g}, {1, .5f}}, {{1, .5f}, {0, g}},
                                                   {{0, 0.f}, {1, 1}}, {{0, -0.f}, {1, 1}}};
        const auto count = 2 + random() % 7;
        for (std::size_t path = 0; path < count; ++path) {
            FilterPath p;
            // Members of one mix get different lengths, so their partition counts differ.
            p.impulse.resize(1 + random() % (b * 5 + 4));
            for (auto& x : p.impulse)
                x = sample(random);
            p.inputs = pool[random() % pool.size()];
            p.outputs = {{random() % 3, sample(random)}};
            if (random() % 2)
                p.outputs.push_back({random() % 3, sample(random)});
            c.paths.push_back(std::move(p));
        }
        std::vector<float> in((1 + random() % 120) * c.input_channels);
        for (auto& x : in)
            x = sample(random);
        scenario(c, b, in);
        Engine shared(c, b);
        const auto frames = oracle(c, in, b).size() / c.output_channels;
        const auto together = run(shared, in, frames, {5, 1, 13});
        std::vector<double> separate(together.size());
        for (const auto& path : c.paths) {
            Configuration single = c;
            single.paths = {path};
            Engine alone(single, b);
            const auto part = run(alone, in, frames, {frames});
            for (std::size_t i = 0; i < part.size(); ++i)
                separate[i] += part[i];
        }
        for (std::size_t i = 0; i < together.size(); ++i)
            if (std::abs(together[i] - separate[i]) > 1e-6 * (1 + std::abs(separate[i])))
                throw std::runtime_error("shared mix differs from separate paths at " +
                                         std::to_string(i));
    }
}
// PERF-89: paths for the same speaker can be separated by paths to other
// speakers. Short members drop out in later stages, including the first
// and last members of a sum. A reset must discard a partly formed sum.
void shared_outputs() {
    const auto first = detail::partition_layout().first;
    std::mt19937 random(89);
    std::uniform_real_distribution<float> sample(-.25f, .25f);
    Configuration c{48000, 3, 4, 0, {4, 0, 1}, {0, 5, 2, 3}, {}};
    const auto add = [&](std::size_t input, std::size_t taps, std::vector<Route> outputs) {
        std::vector<float> h(taps);
        for (auto& x : h)
            x = sample(random);
        c.paths.push_back({std::move(h), {{input, 1}}, std::move(outputs)});
    };
    const std::vector<Route> pair{{0, .5f}, {2, -.25f}};
    add(0, first + 1, pair);
    add(0, first + 1, {{1, 1}});
    add(1, first * 43, {{1, 1}});
    add(2, first * 12, pair);
    add(0, first * 39, {{1, 1}});
    add(0, first * 10, pair);
    add(2, first * 41, {{1, 1}});
    add(2, first + 3, {{1, 1}});
    add(2, first * 9, {{2, .5f}});
    add(1, first * 13, pair);
    add(1, first * 40, {{3, 1}});
    add(2, first * 42, {{3, 1}});
    std::vector<float> in(32 * first * c.input_channels);
    for (auto& x : in)
        x = sample(random);
    for (const auto latency : {std::size_t{0}, first, 2 * first + 1}) {
        scenario(c, latency, in);
        Engine engine(c, latency);
        (void)run(engine, in, 13 * first, {first});
        engine.reset();
        const auto expected = oracle(c, in, latency);
        close(run(engine, in, expected.size() / c.output_channels, {3, first, 1}), expected,
              latency);
    }
}

// PERF-89: adding partitions directly into the preceding path's sum
// loses the quiet tap on only one side of this cancellation.
void inverse_cancellation() {
    std::vector<float> h(129), in(129);
    in[0] = in[64] = 1;
    h[64] = 32768;
    h[128] = 0x1p-10f;
    Configuration c{48000, 1, 1, 0, {}, {}, {{h, {{0, 1}}, {{0, 1}}}}};
    for (auto& x : h)
        x = -x;
    c.paths.push_back({h, {{0, 1}}, {{0, 1}}});
    Engine engine(c);
    const auto out = run(engine, in, 257, {64});
    require(std::ranges::all_of(out, [](float x) { return x == 0; }),
            "opposite paths did not cancel");

    // At 16 each small tap is half a float step. The two together
    // survive if the path is complete before it joins the group.
    c.paths.clear();
    const auto repeat = [&](std::size_t copies, float a, float b) {
        h[64] = a;
        h[128] = b;
        c.paths.insert(c.paths.end(), copies, FilterPath{h, {{0, 1}}, {{0, 1}}});
    };
    repeat(16, 1, 0);
    repeat(16, 0x1p-20f, 0x1p-20f);
    repeat(16, -1, 0);
    repeat(1, -0x1p-16f, -0x1p-16f);
    Engine quiet(c);
    require(run(quiet, in, 257, {3, 61})[128] == 0, "lost quiet path at unity gain");

    // A quieter tap at a different delay shares some bins with a loud
    // one. A float group sum loses those bins, even at unity gain.
    c.paths.clear();
    h.assign(97, 0);
    const auto append = [&](std::size_t copies, std::size_t delay, float tap, float gain) {
        h[delay] = tap;
        c.paths.insert(c.paths.end(), copies, FilterPath{h, {{0, 1}}, {{0, gain}}});
        h[delay] = 0;
    };
    append(24, 64, 1, 1);
    append(64, 96, 0x1p-20f, 1);
    append(24, 64, -1, 1);
    append(1, 96, -0x1p-14f, 1);
    Engine delayed(c);
    const auto zero = run(delayed, {1}, 192, {64});
    require(std::ranges::all_of(zero, [](float x) { return std::abs(x) < 1e-6f; }),
            "lost quiet bins at a different delay");

    // Sharing only the middle pair would round away the quieter tap
    // before cancellation with the contributions from scaled routes.
    c.paths.clear();
    append(1, 64, 32768, -1);
    append(1, 64, 32768, 1);
    append(1, 64, 0x1p-10f, 1);
    append(1, 64, 0x1p-10f, -1);
    Engine mixed(c);
    require(run(mixed, {1}, 129, {64})[64] == 0, "lost quiet tap between scaled routes");

    // Applying small gains after summation could overflow before scaling.
    c.paths.clear();
    h.assign(65, 0);
    h[64] = 0x1p124f;
    c.paths.resize(17, {h, {{0, 1}}, {{0, 0x1p-124f}}});
    c.paths.back().outputs.front().gain = -0x1p-120f;
    Engine scaled(c);
    const auto attenuated = run(scaled, {1}, 129, {64});
    require(std::isfinite(attenuated[64]) && std::abs(attenuated[64]) < 1e-5f,
            "inverse overflow before output attenuation");
}

// PERF-89: the 64-frame stage writes -2^127 to frame 512 first
// (tap 480 plus 32 frames of input delay). That scaled path ends
// before the 256-frame stage, so all 16 paths there share an inverse.
// Their sum, 2^128, fits in float only after adding the ring's prefix.
void shared_inverse_overflow() {
    Configuration c{48000, 2, 1, 0, {32, 0}, {}, {}};
    std::vector<float> taps(481);
    taps[480] = 0x1p124f;
    c.paths.push_back({taps, {{0, 1}}, {{0, -8}}});
    taps.assign(2049, 0);
    taps[512] = 0x1p124f;
    taps.back() = 1; // Keep the longer stage in the plan.
    c.paths.resize(17, {taps, {{1, 1}}, {{0, 1}}});
    Engine engine(c);
    using Access = detail::EngineAccess;
    require(Access::work_per_frame(engine) <
                Access::work_per_frame(engine, Access::Work::replay_budget),
            "overflow test did not share an inverse");
    const auto out = run(engine, {1, 1}, 513, {64});
    require(out[512] == 0x1p127f, "shared inverse overflow before ring addition");
}

// Four paths interleaved by input. Each transform costs 2,240 and each
// partition 520. Compare the work actually scheduled with the estimate.
void inverse_count() {
    Configuration c{48000, 2, 2, 0, {}, {}, {}};
    for (std::size_t i = 0; i < 2; ++i)
        for (std::size_t o = 0; o < 2; ++o)
            c.paths.push_back({std::vector<float>(65, .01f), {{i, 1}}, {{o, 1}}});
    const auto check = [&](std::size_t forwards, std::size_t inverses) {
        static double cost;
        cost = 0;
        detail::probe_stage_work([](const detail::StageWork& work) noexcept { cost += work.cost; });
        Engine engine(c);
        detail::probe_stage_work(nullptr);
        (void)run(engine, std::vector<float>(128, .1f), 64, {64});
        const auto block = (forwards + inverses) * 2240 + 4 * 520 + (4 - inverses) * 260;
        require(cost == static_cast<double>(block), "scheduled inverse count");
        require(detail::EngineAccess::work_per_frame(engine) == 4 * 128 + (block + 63) / 64,
                "estimated inverse count");
    };
    check(2, 2);
    // Four independent mixes leave no spare input history for a group.
    c.paths[1].inputs.front().gain = .5f;
    c.paths[3].inputs.front().gain = .5f;
    check(4, 4);
    c.paths[1].inputs.front().gain = 1;
    c.paths[3].inputs.front().gain = 1;
    c.paths[2].outputs[0].gain = -.5f;
    check(2, 3);
    // Now a path to both speakers comes between the two paths to speaker 1.
    c.paths[2].outputs.push_back({1, 1});
    check(2, 4);
}

// PERF-5: a path multiplies only the input history written since construction
// or reset. Reset invalidates the history without clearing it, so stale spectra
// stay in the ring. Check, for awkward partition sizes and host callback sizes
// unrelated to them, that output during the first blocks, after a reset at
// several points of the ring's cycle, and with members of one input mix of
// different lengths (a ring longer than some paths), matches the oracle and is
// bit-identical to a fresh engine given the same input.
void history_validity() {
    std::mt19937 random(0x417e5);
    std::uniform_real_distribution<float> sample(-.6f, .6f);
    for (const std::size_t b :
         {std::size_t(1), std::size_t(5), std::size_t(64), std::size_t(255), std::size_t(257)}) {
        Configuration c{48000, 2, 3, 0, {0, 3}, {2, 0, 1}, {}};
        // Two paths share input 0's mix with 5 and 2 partitions; one has its own.
        for (const auto& [channel, partitions] :
             {std::pair{std::size_t(0), std::size_t(5)}, std::pair{std::size_t(1), std::size_t(3)},
              std::pair{std::size_t(0), std::size_t(2)}}) {
            FilterPath p;
            p.impulse.resize((partitions - 1) * b + 1 + random() % b);
            for (auto& x : p.impulse)
                x = sample(random);
            p.inputs = {{channel, 1}};
            p.outputs = {{random() % 3, sample(random)}, {random() % 3, sample(random)}};
            c.paths.push_back(std::move(p));
        }
        std::vector<float> in((7 * b + 11) * c.input_channels);
        for (auto& x : in)
            x = sample(random);
        const auto expected = oracle(c, in, b);
        const auto frames = expected.size() / c.output_channels;
        Engine fresh(c, b);
        const auto reference = run(fresh, in, frames, {frames});
        close(reference, expected, b);
        // Reset after 1 to 9 blocks: before, at and after the 5-slot ring fills
        // and wraps, and part-way through a block.
        for (const std::size_t before : {b, 2 * b + 1, 5 * b, 6 * b + b / 2, 9 * b}) {
            for (const auto& chunks :
                 {std::vector<std::size_t>{64}, std::vector<std::size_t>{1, 63, 65, 100},
                  std::vector<std::size_t>{1000}}) {
                Engine engine(c, b);
                std::vector<float> noise(before * c.input_channels);
                for (auto& x : noise)
                    x = sample(random);
                run(engine, noise, before, chunks);
                engine.reset();
                const auto after = run(engine, in, frames, chunks);
                require(after == reference, "reset output differs from a fresh engine");
            }
        }
    }
}
// ROBUST-74: check the schedule separately from the arithmetic. Changing
// the cost model may pick different stages, but every legal choice needs
// the same tap coverage, deadlines and space. A shorter path shares the
// plan for the longest one and can end inside any of its partitions.
void partition_contract() {
    for (const auto& layout : {detail::PartitionLayout{4, 16, 2}, detail::PartitionLayout{2, 32, 4},
                               detail::PartitionLayout{}, detail::PartitionLayout{64, 8192, 4}}) {
        std::vector<std::size_t> edges{1};
        for (auto n = layout.first; n <= 4 * layout.largest; n *= 2)
            edges.insert(edges.end(), {n - 1, n, n + 1});
        auto latencies = edges;
        latencies.push_back(0);
        for (const auto latency : latencies)
            for (const auto length : edges) {
                const auto plan = detail::partition(length, latency, layout);
                require(plan.planned + plan.extra == latency, "partitioning changed the latency");
                require(plan.head == plan.head_taps(length) && plan.start >= layout.first &&
                            plan.head + plan.planned <= plan.start,
                        "direct head meets an unready block");
                require(std::has_single_bit(plan.input_ring) &&
                            std::has_single_bit(plan.output_ring),
                        "a ring cannot wrap by masking");
                require(plan.input_ring >= layout.first &&
                            (!plan.head || plan.output_ring >= plan.planned + layout.first),
                        "a direct block can overwrite live samples");
                for (const auto& stage : plan.stages) {
                    const auto n = stage.block;
                    require(n && n % layout.first == 0 && stage.offset >= (stage.whole ? n : 2 * n),
                            "FFT output due before the work finishes");
                    require(plan.input_ring >= 2 * n && plan.output_ring >= stage.offset + n,
                            "a live block can be overwritten");
                }
                for (const auto taps : edges) {
                    if (taps > length)
                        break;
                    auto covered = plan.head_taps(taps);
                    for (std::size_t s = 0; s < plan.stages.size(); ++s) {
                        const auto count = plan.partitions(s, taps);
                        if (!count)
                            continue;
                        const auto& stage = plan.stages[s];
                        require(stage.offset == covered + plan.planned,
                                "tap omitted or used by two stages");
                        require(covered + (count - 1) * stage.block < taps, "empty FFT partition");
                        covered = std::min(taps, covered + count * stage.block);
                    }
                    require(covered == taps, "last taps missing");
                }
            }
    }
}

// PERF-2: the non-uniform stages, under layouts small enough for short
// filters to reach every stage, many partitions of the largest block and the
// latency beyond the planned limit. Random routing, delays, filter lengths,
// latencies and host callback sizes, against the oracle, with chunk
// invariance, reset and silence checked by scenario().
void layouts() {
    std::mt19937 random(0x9a27);
    std::uniform_real_distribution<float> sample(-.6f, .6f);
    const auto& layout = detail::partition_layout();
    const auto largest = layout.largest;
    for (std::size_t trial = 0; trial < 40; ++trial) {
        const std::size_t latencies[] = {0,
                                         1,
                                         layout.first - 1,
                                         layout.first,
                                         layout.first + 3,
                                         2 * largest - 1,
                                         2 * largest,
                                         2 * largest + 37};
        const auto latency = latencies[trial % std::size(latencies)];
        Configuration c{48000, 2, 3, 0, {random() % 5, random() % 5}, {}, {}};
        if (trial % 3)
            c.output_delays = {random() % 7, random() % 7, random() % 7};
        const auto count = 1 + random() % 4;
        for (std::size_t path = 0; path < count; ++path) {
            FilterPath p;
            // Up to about 12 largest blocks, so the last stage has many partitions.
            p.impulse.resize(1 + random() % (12 * largest + 2 * layout.first));
            for (auto& x : p.impulse)
                x = sample(random);
            p.inputs = {{random() % 2, 1}};
            if (random() % 2)
                p.inputs.push_back({random() % 2, sample(random)});
            p.outputs = {{random() % 3, sample(random)}};
            c.paths.push_back(std::move(p));
        }
        std::vector<float> in((1 + random() % (30 * largest)) * c.input_channels);
        for (auto& x : in)
            x = sample(random);
        scenario(c, latency, in);
        Engine engine(c, latency);
        const auto expected = oracle(c, in, latency);
        std::vector<std::size_t> chunks;
        for (int i = 0; i < 9; ++i)
            chunks.push_back(1 + random() % (3 * largest));
        close(run(engine, in, expected.size() / c.output_channels, chunks), expected, latency);
    }
}
// The largest block a stage of the last engine built worked on.
std::size_t largest_stage_block = 0;
void observe_stage_block(const detail::StageWork& w) noexcept {
    largest_stage_block = std::max(largest_stage_block, w.block);
}
// PERF-49 (jrp's review): a filter whose 16,384-frame stages would take the
// engine past its storage limit, where the 8,192-frame stages that shipped
// before fit, still loads, with those stages; inspection, validation and
// construction agree. jrp's case was an 8x8 matrix of 1,035,000 taps per
// path at the real limit (1 GiB); a lowered limit puts this one-path filter
// at the same edge (the storage is counted per path, so more paths would add
// only time). One float below what the smaller stages need, all three refuse.
void fitting_layout() {
    std::mt19937 random(0x49f1);
    std::uniform_real_distribution<float> sample(-.6f, .6f);
    Configuration c{48000, 1, 1, 0, {}, {}, {}};
    FilterPath p;
    p.impulse.resize(140000); // Reaches the 16,384-frame stage.
    for (auto& x : p.impulse)
        x = sample(random) / 64;
    p.inputs = p.outputs = {{0, 1}};
    c.paths.push_back(std::move(p));
    std::vector<float> in(256);
    for (auto& x : in)
        x = sample(random);
    const auto expected = oracle(c, in, 0);
    const auto frames = expected.size();
    const detail::PartitionLayout before{64, detail::fitting_largest, 4};
    detail::force_partition_layout(&before);
    const auto smaller = analyze_configuration(c);
    detail::force_partition_layout(nullptr);
    const auto larger = analyze_configuration(c);
    require(larger.fft_frames == 2 * detail::partition_layout().largest &&
                smaller.fft_frames <= 2 * detail::fitting_largest &&
                larger.accounted_buffer_bytes > smaller.accounted_buffer_bytes,
            "the larger stages need more storage for this filter");
    detail::force_storage_limit(smaller.accounted_buffer_bytes / sizeof(float));
    const auto fitted = analyze_configuration(c);
    require(fitted.fft_frames == smaller.fft_frames &&
                fitted.accounted_buffer_bytes == smaller.accounted_buffer_bytes &&
                fitted.partitions_per_path == smaller.partitions_per_path,
            "inspection did not choose the stages that fit");
    validate_configuration(c);
    require(configuration_tail_frames(c) == larger.tail_frames &&
                detail::configuration_size(c, c.paths.size()).tail_frames == larger.tail_frames,
            "the tail changed");
    largest_stage_block = 0;
    detail::probe_stage_work(&observe_stage_block);
    Engine engine(c);
    detail::probe_stage_work(nullptr);
    close(run(engine, in, frames, {64, 1000, 4096}), expected, 0);
    require(2 * largest_stage_block == smaller.fft_frames,
            "the engine did not build the stages that fit");
    detail::force_storage_limit(smaller.accounted_buffer_bytes / sizeof(float) - 1);
    rejects([&] { (void)analyze_configuration(c); });
    rejects([&] { validate_configuration(c); });
    rejects([&] { Engine refused(c); });
    detail::force_storage_limit(0);
}
// PERF-76: the command line's latency for a render that asks for none.
void offline_latency() {
    const auto latency_for = [](std::vector<float> taps) {
        return detail::offline_latency(
            Configuration{48000, 1, 1, 0, {}, {}, {{std::move(taps), {{0, 1}}, {{0, 1}}}}});
    };
    std::vector<float> taps(70000, 0.f);
    taps[63] = 1;
    require(latency_for(taps) == 0, "a tap within the direct sum, then zeros, left Latency 0");
    taps[64] = .5f;
    require(latency_for(taps) == 16384, "a 65-tap filter did not render at 16384");
    const Configuration c{
        48000, 1, 1, 0, {}, {}, {{std::vector<float>(2000, .1f), {{0, 1}}, {{0, 1}}}}};
    const auto at_zero = analyze_configuration(c, 0).accounted_buffer_bytes;
    require(analyze_configuration(c, 16384).accounted_buffer_bytes > at_zero,
            "16384 needs no more storage than 0 for this filter");
    detail::force_storage_limit(at_zero / sizeof(float));
    const auto limited = detail::offline_latency(c);
    detail::force_storage_limit(0);
    require(limited == 0, "a filter that fits only at Latency 0 was given 16384");
    require(detail::offline_latency(c) == 16384, "the storage limit's restore left Latency 0");
}
// EDGE-11: an engine skips silent input once silence has outlasted
// everything that reaches its output. Its output must stay bit-identical to
// processing that silence, so compare it, sign of zero and NaN payloads
// included, with an engine built while idling is disabled. Bursts of noise
// separate silences shorter and longer than the filter, made of +0, -0 or
// empty spans, over random routing, delays, latencies, host callback sizes
// and a reset that may come during a silence. Some bursts are near the
// smallest normal float, so that sums cancel to subnormals, which the engine
// flushes to zero of either sign (found by the independent review).
bool same_bits(const std::vector<float>& a, const std::vector<float>& b) {
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](float x, float y) {
        return std::bit_cast<std::uint32_t>(x) == std::bit_cast<std::uint32_t>(y);
    });
}
// Feeds both engines the same calls: `silent` frames are passed as an empty
// span when `empty` is set for the call's segment.
struct Gapped {
    std::vector<float> input;
    std::vector<bool> silent;
    std::size_t frames = 0;
};
void run_both(Engine& idling, Engine& reference, const Gapped& g, std::size_t reset_at,
              std::mt19937& random) {
    const auto inputs = idling.input_channels(), outputs = idling.output_channels();
    const auto& layout = detail::partition_layout();
    std::vector<float> a(g.frames * outputs, 1), b(g.frames * outputs, 2);
    for (std::size_t done = 0; done < g.frames;) {
        if (done == reset_at) {
            idling.reset();
            reference.reset();
        }
        auto n = std::min<std::size_t>(1 + random() % (3 * layout.largest), g.frames - done);
        if (done < reset_at)
            n = std::min(n, reset_at - done);
        // An empty span only where every frame of the call is silent.
        const bool empty =
            random() % 2 && std::all_of(g.silent.begin() + static_cast<std::ptrdiff_t>(done),
                                        g.silent.begin() + static_cast<std::ptrdiff_t>(done + n),
                                        [](bool v) { return v; });
        const auto in = empty ? std::span<const float>{}
                              : std::span<const float>(g.input).subspan(done * inputs, n * inputs);
        idling.process(in, std::span<float>(a).subspan(done * outputs, n * outputs), n);
        reference.process(in, std::span<float>(b).subspan(done * outputs, n * outputs), n);
        done += n;
    }
    if (!same_bits(a, b))
        throw std::runtime_error("output after silence differs from processing it");
}
void idle_after_tail() {
    std::mt19937 random(0xed6e11);
    std::uniform_real_distribution<float> sample(-.6f, .6f);
    const auto& layout = detail::partition_layout();
    const auto largest = layout.largest;
    const auto build = [](const Configuration& c, std::size_t latency, bool idle) {
        detail::disable_idle(!idle);
        Engine e(c, latency);
        detail::disable_idle(false);
        return e;
    };
    // The default layout's long blocks make each trial long: fewer, shorter
    // ones, within the test's time limit in sanitized Ooura builds.
    const bool long_blocks = largest > 1024;
    const std::size_t trials = long_blocks ? 2 : 24;
    for (std::size_t trial = 0; trial < trials; ++trial) {
        const std::size_t latencies[] = {0, 1, layout.first, layout.first + 3, 2 * largest + 37};
        const auto latency = latencies[trial % std::size(latencies)];
        Configuration c{48000, 1 + random() % 2, 1 + random() % 3, 0, {}, {}, {}};
        if (trial % 2)
            for (std::size_t i = 0; i < c.input_channels; ++i)
                c.input_delays.push_back(random() % 9);
        if (trial % 3)
            for (std::size_t i = 0; i < c.output_channels; ++i)
                c.output_delays.push_back(random() % 9);
        std::size_t longest = 0;
        for (std::size_t path = 0, count = 1 + random() % 4; path < count; ++path) {
            FilterPath p;
            p.impulse.resize(1 + random() % ((long_blocks ? 2 : 6) * largest + 2 * layout.first));
            for (auto& x : p.impulse)
                x = sample(random);
            longest = std::max(longest, p.impulse.size());
            p.inputs = {{random() % c.input_channels, random() % 5 ? sample(random) : 0.f}};
            p.outputs = {{random() % c.output_channels, sample(random)}};
            c.paths.push_back(std::move(p));
        }
        // Silences from none to about three times what reaches the output.
        const auto reach = longest + latency + 8 * largest + 32;
        Gapped g;
        const auto add = [&](std::size_t frames, bool noise, float zero) {
            const bool tiny = random() % 3 == 0;
            for (std::size_t t = 0; t < frames * c.input_channels; ++t)
                g.input.push_back(!noise  ? zero
                                  : !tiny ? sample(random)
                                          : sample(random) * 0x1p-120f +
                                                (random() % 2 ? 1.3e-38f : -1.3e-38f));
            g.silent.insert(g.silent.end(), frames, !noise);
            g.frames += frames;
        };
        for (std::size_t segment = 0; segment < (long_blocks ? 4U : 7U); ++segment) {
            add(1 + random() % (2 * largest), true, 0);
            const auto zero = random() % 3 ? 0.f : -0.f;
            add(random() % 4 ? random() % (3 * reach) : random() % largest, false, zero);
        }
        Engine idling = build(c, latency, true), reference = build(c, latency, false);
        const auto reset_at = trial % 3 ? random() % g.frames : g.frames;
        run_both(idling, reference, g, reset_at, random);
    }
    // The independent review's finding: sound after an idle can cancel in an
    // output ring frame to a negative subnormal, which the flushing makes
    // -0, where a spread block begun on the silence, still running without
    // idling, would have added +0. The engine therefore never outputs -0.
    // Two paths of one tap share a mix, with gains 1 and -(1 + 2^-22), so
    // the direct sum leaves -x 2^-22 in each frame: flushed to -0 for tiny
    // positive x.
    {
        const Configuration c{48000,
                              1,
                              1,
                              0,
                              {},
                              {},
                              {{{1}, {{0, 1}}, {{0, 1}}}, {{1}, {{0, 1}}, {{0, -(1 + 0x1p-22f)}}}}};
        Engine engine(c, 0);
        std::vector<float> in(64, 1e-32f), out(64, 1);
        engine.process(in, out, 64);
        require(std::all_of(out.begin(), out.end(),
                            [](float x) { return std::bit_cast<std::uint32_t>(x) == 0; }),
                "the engine output -0");
    }
    // A finite filter whose transform overflows: silence through it is NaN,
    // never the zeros an idle engine would write.
    Configuration overflow = mono(std::vector<float>(4 * largest + 3, 3e38f));
    Engine idling = build(overflow, 0, true), reference = build(overflow, 0, false);
    Gapped g;
    g.input.assign(20 * largest, 0.f);
    g.input[0] = 1e-30f;
    g.silent.assign(g.input.size(), true);
    g.silent[0] = false;
    g.frames = g.input.size();
    run_both(idling, reference, g, g.frames, random);
}
// PERF-35: paths whose impulses hold the same bits up to their last nonzero
// tap share one prepared filter. Copies with other trailing padding share it,
// and neither they nor near-copies that differ in one tap's bits (a signed
// zero included) or in length may change the output. Over random routing, delays, latencies, host
// callback sizes and a reset, the output must match the oracle (short filters) and be bit-identical
// to an engine that prepares every path on its own.
void shared_filters() {
    std::mt19937 random(0x9e2f35);
    std::uniform_real_distribution<float> sample(-.6f, .6f);
    const auto& layout = detail::partition_layout();
    const bool long_blocks = layout.largest > 1024;
    const auto build = [](const Configuration& c, std::size_t latency, bool sharing) {
        detail::disable_filter_sharing(!sharing);
        Engine e(c, latency);
        detail::disable_filter_sharing(false);
        return e;
    };
    // Insert shorter filters before earlier keys, then revisit the originals
    // with different zero padding. Each output must still get its own filter.
    Configuration matrix{48000, 1, 8, 0, {}, {}, {}};
    for (std::size_t length : {129U, 65U, 0U, 97U, 129U, 0U, 65U, 97U}) {
        const auto channel = matrix.paths.size();
        std::vector<float> taps(129 + channel, -0.f);
        if (length)
            taps[length - 1] = .5f;
        matrix.paths.push_back({std::move(taps), {{0, 1}}, {{channel, 1}}});
    }
    scenario(matrix, 0, {1, -.25f});
    const std::size_t trials = long_blocks ? 4 : 18;
    for (std::size_t trial = 0; trial < trials; ++trial) {
        const std::size_t latencies[] = {0, 1, layout.first, layout.first + 3};
        const auto latency = latencies[trial % std::size(latencies)];
        std::vector<float> base(
            1 + random() % ((long_blocks ? 2 : 5) * layout.largest + 2 * layout.first));
        for (auto& x : base)
            x = sample(random);
        Configuration c;
        if (trial % 3 == 0) {
            c = on_each_channel(mono(base), 2 + random() % 7);
            for (auto& d : c.input_delays)
                d = random() % 9;
        } else {
            c = Configuration{48000, 2, 3, 0, {random() % 9, random() % 9}, {}, {}};
            if (trial % 2)
                c.output_delays = {random() % 9, random() % 9, random() % 9};
            const auto at = random() % base.size();
            for (std::size_t path = 0, count = 3 + random() % 6; path < count; ++path) {
                FilterPath p;
                p.impulse = base;
                switch (random() % 5) {
                case 0: // An exact copy.
                    break;
                case 1: // Other trailing padding, of either sign.
                    p.impulse.resize(base.size() + 1 + random() % 9, random() % 2 ? 0.f : -0.f);
                    break;
                case 2: // One tap +0 or -0: equal values, different bits.
                    p.impulse[at] = random() % 2 ? 0.f : -0.f;
                    break;
                case 3: // One tap a step away.
                    p.impulse[at] = std::nextafter(p.impulse[at], 1.f);
                    break;
                default: // Shorter.
                    p.impulse.resize(1 + random() % base.size());
                }
                p.inputs = {{random() % 2, random() % 5 ? sample(random) : 0.f}};
                p.outputs = {{random() % 3, sample(random)}};
                if (random() % 2)
                    p.outputs.push_back({random() % 3, sample(random)});
                c.paths.push_back(std::move(p));
            }
        }
        std::vector<float> in((1 + random() % (long_blocks ? 3 * layout.largest : 400)) *
                              c.input_channels);
        for (auto& x : in)
            x = sample(random);
        if (!long_blocks)
            scenario(c, latency, in);
        Engine shared = build(c, latency, true), separate = build(c, latency, false);
        const auto frames = in.size() / c.input_channels + latency + tail(c) + 1;
        const std::vector<std::size_t> chunks{1 + random() % 300, 64, 1 + random() % 7};
        require(same_bits(run(shared, in, frames, chunks), run(separate, in, frames, chunks)),
                "shared filters changed the output");
        shared.reset();
        separate.reset();
        require(same_bits(run(shared, in, frames, {frames}), run(separate, in, frames, {frames})),
                "shared filters changed the output after a reset");
    }
}
// PERF-35: a mono filter on each of eight channels prepares one filter, not
// eight. Each channel keeps its own input history, as large as the filter's
// spectra, so the engine holds about nine sets rather than sixteen.
void shared_filter_memory() {
    std::vector<float> impulse(48000);
    std::mt19937 random(0x35);
    std::uniform_real_distribution<float> sample(-.5f, .5f);
    for (auto& x : impulse)
        x = sample(random);
    const auto each = on_each_channel(mono(impulse), 8);
    const auto bytes = [&](bool sharing) {
        detail::disable_filter_sharing(!sharing);
        const auto before = allocated_bytes;
        Engine e(each, 0);
        detail::disable_filter_sharing(false);
        return allocated_bytes - before;
    };
    const auto shared = bytes(true), separate = bytes(false);
    std::cout << "8-channel mono filter: " << shared << " bytes prepared, " << separate
              << " without sharing\n";
    require(shared * 10 < separate * 7, "a mono filter on 8 channels is prepared more than once");
}
// PERF-55: a staggered engine starts its schedule part of the way through its
// largest block, as if after that much silence. Its output must match an
// unstaggered engine (not idling, so it convolves the silence) fed that many
// zeros first, from construction and after a reset, over random routing,
// delays, latencies and host callback sizes: bit for bit with one path, and
// within 1e-6 of the peak with several, since the silent blocks' spectra
// count in the reference's valid history and so move where each path's
// spread work falls, which changes the order of additions. A frame out of
// place would be far larger. Instance 0 is unshifted, and the first
// instances' shifts differ from one another.
void staggered_schedule() {
    std::mt19937 random(0x57a99e);
    std::uniform_real_distribution<float> sample(-.6f, .6f);
    const auto& layout = detail::partition_layout();
    const bool long_blocks = layout.largest > 1024;
    for (std::size_t trial = 0; trial < (long_blocks ? 4U : 16U); ++trial) {
        const std::size_t latencies[] = {0, 1, layout.first, layout.first + 3};
        const auto latency = latencies[trial % std::size(latencies)];
        Configuration c{48000, 1 + random() % 2, 1 + random() % 3, 0, {}, {}, {}};
        if (trial % 2)
            for (std::size_t i = 0; i < c.input_channels; ++i)
                c.input_delays.push_back(random() % 9);
        for (std::size_t path = 0, count = 1 + trial % 3; path < count; ++path) {
            FilterPath p;
            p.impulse.resize(1 + random() % ((long_blocks ? 2 : 5) * layout.largest));
            for (auto& x : p.impulse)
                x = sample(random);
            p.inputs = {{random() % c.input_channels, sample(random)}};
            p.outputs = {{random() % c.output_channels, sample(random)}};
            c.paths.push_back(std::move(p));
        }
        Engine staggered(c, latency);
        const auto shift = detail::EngineAccess::stagger_schedule(staggered, 1 + random() % 1000);
        require(shift % layout.first == 0 && shift < layout.largest, "stagger out of range");
        detail::disable_idle(true);
        Engine reference(c, latency);
        detail::disable_idle(false);
        std::vector<float> in((1 + random() % (long_blocks ? 3 * layout.largest : 400)) *
                              c.input_channels);
        for (auto& x : in)
            x = sample(random);
        const auto frames = in.size() / c.input_channels + latency + tail(c) + 1;
        std::vector<float> padded(shift * c.input_channels, 0.f);
        padded.insert(padded.end(), in.begin(), in.end());
        const std::vector<std::size_t> chunks{1 + random() % 300, 64, 1 + random() % 7};
        for (int round = 0; round < 2; ++round) {
            auto expected = run(reference, padded, shift + frames, chunks);
            expected.erase(expected.begin(), expected.begin() + static_cast<std::ptrdiff_t>(
                                                                    shift * c.output_channels));
            const auto got = run(staggered, in, frames, chunks);
            const auto finite = [](float v) { return std::isfinite(v); };
            require(std::all_of(got.begin(), got.end(), finite) &&
                        std::all_of(expected.begin(), expected.end(), finite),
                    "non-finite output in staggered comparison");
            bool same = same_bits(got, expected);
            if (!same && c.paths.size() > 1 && got.size() == expected.size()) {
                float peak = 0, worst = 0;
                for (std::size_t i = 0; i < got.size(); ++i) {
                    peak = std::max(peak, std::abs(expected[i]));
                    worst = std::max(worst, std::abs(got[i] - expected[i]));
                }
                same = worst <= 1e-6f * std::max(peak, 1e-3f);
            }
            require(same,
                    round ? "a staggered engine after a reset differs from one fed silence first"
                          : "a staggered engine differs from one fed silence first");
            staggered.reset();
            reference.reset();
        }
    }
    // A long filter's first instances: 0 unshifted, the rest apart. Only in
    // the default layout, whose 30 s filter's largest block of 16384 frames
    // gives 256 places; in the small test layouts the filter's largest block
    // in use leaves as few as 4.
    if (!long_blocks)
        return;
    Engine probe(mono(std::vector<float>(48000 * 30, .01f)), 0);
    std::vector<std::size_t> shifts;
    for (std::uint64_t instance = 0; instance < 8; ++instance)
        shifts.push_back(detail::EngineAccess::stagger_schedule(probe, instance));
    require(shifts[0] == 0, "instance 0 is shifted");
    std::sort(shifts.begin(), shifts.end());
    require(std::adjacent_find(shifts.begin(), shifts.end()) == shifts.end(),
            "two of the first eight instances share a shift");
}
// PERF-7: detail::EngineAccess::process_checked, HostProcessor's entry point, reads one
// buffer for each input and writes one for each output, and must give the
// same bits as Engine::process on the same samples interleaved: over random
// routing, delays, latencies and callback sizes, with a channel the caller
// leaves null (silence, never scanned), calls with no input at all, and
// silence long enough for both to idle (EDGE-11).
void planar_entry() {
    std::mt19937 random(0x9e7a17);
    std::uniform_real_distribution<float> sample(-.6f, .6f);
    const auto& layout = detail::partition_layout();
    for (std::size_t trial = 0; trial < 12; ++trial) {
        const std::size_t latencies[] = {0, 1, layout.first, layout.first + 3};
        const auto latency = latencies[trial % std::size(latencies)];
        Configuration c{48000, 1 + random() % 3, 1 + random() % 3, 0, {}, {}, {}};
        if (trial % 2)
            for (std::size_t i = 0; i < c.input_channels; ++i)
                c.input_delays.push_back(random() % 9);
        for (std::size_t path = 0, count = 1 + trial % 3; path < count; ++path) {
            FilterPath f;
            f.impulse.resize(1 + random() % (3 * layout.largest));
            for (auto& x : f.impulse)
                x = sample(random);
            f.inputs = {{random() % c.input_channels, sample(random)}};
            f.outputs = {{random() % c.output_channels, sample(random)}};
            c.paths.push_back(std::move(f));
        }
        Engine interleaved(c, latency), planar(c, latency);
        const auto inputs = c.input_channels, outputs = c.output_channels;
        // The last input is null throughout in odd trials.
        const bool null_last = trial % 2 && inputs > 1;
        const std::size_t heard = 1 + random() % (2 * layout.largest);
        const auto frames = heard + latency + tail(c) + 2 * layout.largest;
        std::vector<float> in(frames * inputs, 0.f);
        for (std::size_t t = 0; t < heard; ++t)
            for (std::size_t ch = 0; ch < inputs; ++ch)
                if (!(null_last && ch + 1 == inputs))
                    in[t * inputs + ch] = sample(random);
        std::vector<std::vector<float>> in_planar(inputs, std::vector<float>(frames)),
            out_planar(outputs, std::vector<float>(frames));
        for (std::size_t t = 0; t < frames; ++t)
            for (std::size_t ch = 0; ch < inputs; ++ch)
                in_planar[ch][t] = in[t * inputs + ch];
        std::vector<float> expected(frames * outputs);
        const std::size_t chunks[] = {1 + random() % 300, 64, 1 + random() % 7};
        std::vector<const float*> from(inputs);
        std::vector<float*> to(outputs);
        for (std::size_t done = 0, tick = 0; done < frames;) {
            const auto n = std::min(chunks[tick++ % std::size(chunks)], frames - done);
            // After the heard frames, every third call has no input at all.
            const bool none = done > heard && tick % 3 == 0;
            interleaved.process(none
                                    ? std::span<const float>{}
                                    : std::span<const float>(in).subspan(done * inputs, n * inputs),
                                std::span<float>(expected).subspan(done * outputs, n * outputs), n);
            for (std::size_t ch = 0; ch < inputs; ++ch)
                from[ch] = null_last && ch + 1 == inputs ? nullptr : in_planar[ch].data() + done;
            for (std::size_t ch = 0; ch < outputs; ++ch)
                to[ch] = out_planar[ch].data() + done;
            detail::EngineAccess::process_checked(
                planar, none ? std::span<const float* const>{} : from, to, n);
            done += n;
        }
        std::vector<float> got(frames * outputs);
        for (std::size_t t = 0; t < frames; ++t)
            for (std::size_t ch = 0; ch < outputs; ++ch)
                got[t * outputs + ch] = out_planar[ch][t];
        require(same_bits(got, expected), "the planar entry point differs from Engine::process");
    }
}
void no_processing_allocation() {
    // The guard sees an aligned allocation, the kind the engine's FFT buffers are.
    allocation_limit = 0;
    bool refused = false;
    try {
        ::operator delete(::operator new(64, std::align_val_t{64}), std::align_val_t{64});
    } catch (const std::bad_alloc&) {
        refused = true;
    }
    allocation_limit = unlimited;
    require(refused, "the allocation guard misses aligned allocations");
    Engine engine(mono(std::vector<float>(71, .01f)), 7);
    std::vector<float> input(100, 1), output(100);
    allocation_limit = 0;
    try {
        engine.process(input, output, 100);
        engine.process({}, output, 100);
        // Long enough for the engine to skip silent input (EDGE-11).
        for (int i = 0; i < 20; ++i)
            engine.process({}, output, 100);
        engine.process(input, output, 100);
        engine.reset();
    } catch (...) {
        allocation_limit = unlimited;
        throw;
    }
    allocation_limit = unlimited;
    Configuration c{48000, 2, 2, 0, {}, {}, {}};
    for (const std::size_t length :
         {std::size_t{5}, std::size_t{40}, std::size_t{17}, std::size_t{3}})
        c.paths.push_back(
            {std::vector<float>(length, .01f), {{length % 2, 1}}, {{0, 1}, {1, .5f}}});
    Engine shared(c, 4);
    std::vector<float> stereo(200, 1), stereo_out(200);
    allocation_limit = 0;
    try {
        shared.process(stereo, stereo_out, 100);
        shared.process({}, stereo_out, 100);
        shared.reset();
    } catch (...) {
        allocation_limit = unlimited;
        throw;
    }
    allocation_limit = unlimited;
}
void invalid() {
    rejects([] { Engine e(mono(), max_block_frames + 1); });
    rejects([] { Engine e(mono(), std::numeric_limits<std::size_t>::max()); });
    // FFT options every backend refuses (a negative time limit) are refused
    // whatever the filter length, including filters short enough for the
    // direct sum alone, which make no transform (jrp's review of f5d460e).
    for (const std::size_t taps : {1U, 64U, 65U, 5000U})
        for (const std::size_t latency : {0U, 256U})
            rejects([&] {
                Engine e(mono(std::vector<float>(taps, .1f)), latency,
                         FftOptions{FftPlanning::estimate, false, -1});
            });
    if (!fft_supports_wisdom())
        for (const std::size_t taps : {1U, 65U})
            rejects([&] {
                Engine e(mono(std::vector<float>(taps, .1f)), 0, FftOptions{FftPlanning::measure});
            });
    for (auto rate : {0, -1, 768001}) {
        auto c = mono();
        c.sample_rate = rate;
        rejects([&] { Engine e(c); });
    }
    auto c = mono();
    c.input_channels = 0;
    rejects([&] { Engine e(c); });
    c = mono();
    c.output_channels = 257;
    rejects([&] { Engine e(c); });
    c = mono();
    c.paths.clear();
    rejects([&] { Engine e(c); });
    c = mono();
    c.paths[0].impulse.clear();
    rejects([&] { Engine e(c); });
    c = mono();
    c.paths[0].inputs.clear();
    rejects([&] { Engine e(c); });
    c = mono();
    c.paths[0].outputs[0].channel = 1;
    rejects([&] { Engine e(c); });
    c = mono();
    c.paths[0].inputs[0].gain = std::numeric_limits<float>::infinity();
    rejects([&] { Engine e(c); });
    c = mono();
    c.paths[0].impulse[0] = std::numeric_limits<float>::quiet_NaN();
    rejects([&] { Engine e(c); });
    c = mono();
    c.input_delays = {0, 0};
    rejects([&] { Engine e(c); });
    c = mono();
    c.output_delays = {std::numeric_limits<std::size_t>::max()};
    rejects([&] { Engine e(c); });
    c = mono();
    c.input_channels = 256;
    c.output_channels = 256;
    c.input_delays.clear();
    c.output_delays.clear();
    rejects([&] { Engine e(c, 1U << 20); }); // Aggregate resource limit, before allocation.
    Engine engine(mono(), 3);
    std::vector<float> input(20, 1), output(20);
    rejects([&] { engine.process(input, output, 21); });
    rejects([&] { engine.process(std::span<const float>(input).first(1), output, 2); });
    rejects([&] { engine.process(input, input, 1); });
    rejects([&] { engine.process(input, std::span<float>(input).subspan(1), 3); });
    rejects([&] { engine.process({}, output, std::numeric_limits<std::size_t>::max()); });
    engine.process(std::span<const float>(input).first(2), std::span<float>(input).subspan(2, 2),
                   2); // Adjacent used ranges are legal.
    engine.reset();
    input[0] = std::numeric_limits<float>::quiet_NaN();
    rejects([&] { engine.process(input, output, 1); });
    // Rejections must leave the processing state untouched.
    close(run(engine, {1}, oracle(mono(), {1}, 3).size(), {1}), oracle(mono(), {1}, 3), 3);
    // IO-21: worst_case_peak() validates as the Engine does, so a NaN tap,
    // which std::max would have dropped to a peak of 0, a route to a
    // channel the filter lacks and a missing sample rate are refused.
    c = mono();
    c.paths[0].impulse[0] = std::numeric_limits<float>::quiet_NaN();
    rejects([&] { (void)worst_case_peak(c); });
    c = mono();
    c.paths[0].outputs[0].channel = 1;
    rejects([&] { (void)worst_case_peak(c); });
    c = mono();
    c.sample_rate = 0;
    rejects([&] { (void)worst_case_peak(c); });
    require(worst_case_peak(mono({.5f, -.25f})) == .75, "worst_case_peak of a valid filter");
    // ... and on_each_channel() refuses more channels than any Engine takes.
    rejects([] { (void)on_each_channel(mono(), max_channel_count + 1); });
    require(on_each_channel(mono(), max_channel_count).output_channels == max_channel_count,
            "on_each_channel at the channel limit");
}
// PERF-27 (jrp's review of 7bd024f): the worst-case peak and the noise gain
// from one pass are the same doubles as the two passes they replaced, which
// these reference copies keep, including where paths sharing an input and an
// output partly or wholly cancel: each figure sums the combined kernel, never
// the paths' own taps. The estimate given the bound matches the public one.
namespace two_pass {
std::vector<double> kernel(const Configuration& c, std::size_t i, std::size_t o) {
    std::vector<double> k;
    for (const auto& p : c.paths) {
        double gain_in = 0, gain_out = 0;
        for (const auto& r : p.inputs)
            if (r.channel == i)
                gain_in += r.gain;
        for (const auto& r : p.outputs)
            if (r.channel == o)
                gain_out += r.gain;
        const double gain = gain_in * gain_out;
        if (gain == 0)
            continue;
        k.resize(std::max(k.size(), p.impulse.size()));
        for (std::size_t n = 0; n < p.impulse.size(); ++n)
            k[n] += gain * p.impulse[n];
    }
    return k;
}
double peak(const Configuration& c) {
    double peak = 0;
    for (std::size_t o = 0; o < c.output_channels; ++o) {
        double total = 0;
        for (std::size_t i = 0; i < c.input_channels; ++i)
            for (const double v : kernel(c, i, o))
                total += std::abs(v);
        peak = std::max(peak, total);
    }
    return peak;
}
double noise_gain(const Configuration& c) {
    double loudest = 0;
    for (std::size_t o = 0; o < c.output_channels; ++o) {
        double energy = 0;
        for (std::size_t i = 0; i < c.input_channels; ++i)
            for (const double v : kernel(c, i, o))
                energy += v * v;
        loudest = std::max(loudest, energy);
    }
    return std::sqrt(loudest);
}
} // namespace two_pass
void kernel_sums_one_pass() {
    std::mt19937 random(27);
    std::uniform_real_distribution<float> uniform(-1, 1);
    const auto taps = [&](std::size_t n, float decay) {
        std::vector<float> h(n);
        for (std::size_t t = 0; t < n; ++t)
            h[t] = uniform(random) * std::exp(-static_cast<float>(t) / decay);
        return h;
    };
    const auto negated = [](std::vector<float> h) {
        for (auto& v : h)
            v = -v;
        return h;
    };
    std::vector<std::pair<const char*, Configuration>> cases;
    // True stereo with shared input mixes, fractional and negative gains.
    Configuration stereo{48000, 2, 2, 0, {0, 0}, {0, 0}, {}};
    for (std::size_t o = 0; o < 2; ++o)
        for (std::size_t i = 0; i < 2; ++i)
            stereo.paths.push_back(
                {taps(2000 + 500 * (2 * o + i), 400), {{i, .7f}, {1 - i, -.2f}}, {{o, 1.25f}}});
    cases.emplace_back("true stereo", stereo);
    // Two paths from one input to one output that cancel exactly: both
    // figures are 0 for that output, however loud each path is.
    const auto loud = taps(1500, 300);
    Configuration cancel{48000, 1, 2, 0, {0}, {0, 0}, {}};
    cancel.paths.push_back({loud, {{0, 1}}, {{0, 1}}});
    cancel.paths.push_back({negated(loud), {{0, 1}}, {{0, 1}}});
    cancel.paths.push_back({{.5f}, {{0, 1}}, {{1, 1}}});
    cases.emplace_back("wholly cancelling", cancel);
    // Partly: a longer path whose head cancels a shorter one.
    auto longer = taps(3000, 900);
    Configuration partly{48000, 1, 1, 0, {0}, {0}, {}};
    partly.paths.push_back({longer, {{0, 1}}, {{0, .5f}}});
    longer.resize(1000);
    partly.paths.push_back({negated(longer), {{0, 1}}, {{0, .5f}}});
    cases.emplace_back("partly cancelling", partly);
    // Silent routing: a zero gain.
    Configuration silent{48000, 1, 1, 0, {0}, {0}, {{taps(100, 50), {{0, 0}}, {{0, 1}}}}};
    cases.emplace_back("silent", silent);
    // PERF-31: one path for each input and output, summed without the
    // kernel; signed zero taps as well as fractional, negative and summed
    // route gains. (A subnormal tap reads as zero, which ROBUST-11's test
    // checks; the oracle here does not apply that.)
    auto signed_taps = taps(700, 200);
    signed_taps[3] = -0.f;
    signed_taps[4] = 0.f;
    signed_taps[5] = std::numeric_limits<float>::denorm_min();
    Configuration separate{48000, 2, 2, 0, {0, 0}, {0, 0}, {}};
    separate.paths.push_back({signed_taps, {{0, .6f}, {0, .3f}}, {{0, -1.5f}}});
    separate.paths.push_back({taps(1200, 500), {{1, 1}}, {{1, .25f}}});
    cases.emplace_back("one path per pair", separate);
    // One pair with one path, the next with two: the kernel is needed part
    // way through.
    Configuration mixed{48000, 1, 2, 0, {0}, {0, 0}, {}};
    mixed.paths.push_back({taps(900, 300), {{0, 1}}, {{0, .5f}}});
    mixed.paths.push_back({taps(600, 200), {{0, 1}}, {{1, 1}}});
    mixed.paths.push_back({taps(1100, 400), {{0, -.5f}}, {{1, 1}}});
    cases.emplace_back("one path, then two", mixed);
    // A path whose routes cancel to a zero gain, and one with a -0 route,
    // come first: neither may become the pair's one path.
    Configuration silent_first{48000, 1, 1, 0, {0}, {0}, {}};
    silent_first.paths.push_back({taps(700, 600), {{0, .5f}, {0, -.5f}}, {{0, 1}}});
    silent_first.paths.push_back({taps(500, 700), {{0, -0.f}}, {{0, 1}}});
    silent_first.paths.push_back({taps(800, 800), {{0, 1}}, {{0, .75f}}});
    cases.emplace_back("one path after silent ones", silent_first);
    // PERF-31: a pair joined by one path is summed straight from its taps.
    // Where the compiler fuses multiplies and adds as it chooses (GCC's
    // default -ffp-contract=fast with FMA), that loop and the oracle's may
    // fuse different squares, so its noise gain may differ in the last bits;
    // elsewhere, and for the peak (no product to fuse), it is exact.
    const auto close = [](double a, double b) {
        return std::abs(a - b) <= 4 * std::numeric_limits<double>::epsilon() * std::abs(b);
    };
    for (const auto& [name, c] : cases) {
        const bool one_path_pairs = std::string_view(name).starts_with("one path");
        const auto sums = detail::kernel_sums(c);
        const auto noise = two_pass::noise_gain(c);
        require(sums.peak == two_pass::peak(c) && sums.peak == worst_case_peak(c) &&
                    (one_path_pairs ? close(sums.noise_gain, noise) : sums.noise_gain == noise),
                (std::string(name) + ": one pass changed the worst-case peak or the noise gain")
                    .c_str());
    }
    // PERF-31: with one path for each pair nothing is allocated.
    allocation_limit = 0;
    (void)detail::kernel_sums(separate);
    allocation_limit = unlimited;
    // A long unshared path must not determine the scratch size for two short
    // paths that do share a pair. Their cancellation also checks the sums.
    cancel.paths.back().impulse.resize(16000);
    allocation_limit = 2 * loud.size() * sizeof(double);
    const auto skewed = detail::kernel_sums(cancel);
    allocation_limit = unlimited;
    require(skewed.peak == .5 && skewed.noise_gain == .5, "wrong mixed-routing kernel sums");
    const auto& wholly = cases[1].second;
    require(detail::kernel_sums(wholly).peak == .5 && detail::kernel_sums(wholly).noise_gain == .5,
            "cancelling paths were summed path by path");
    // The shorter path's 1000 taps cancel the longer one's head exactly, so
    // only the longer one's tail counts.
    double tail = 0, tail_energy = 0;
    for (std::size_t n = 1000; n < partly.paths[0].impulse.size(); ++n) {
        const double v = .5 * partly.paths[0].impulse[n];
        tail += std::abs(v);
        tail_energy += v * v;
    }
    require(detail::kernel_sums(partly).peak == tail &&
                detail::kernel_sums(partly).noise_gain == std::sqrt(tail_energy),
            "partly cancelling: the cancelled head was counted");
    const auto whole = estimate_attenuation(stereo);
    const auto given = detail::estimate_attenuation(stereo, detail::kernel_sums(stereo));
    require(whole.noise_peak == given.noise_peak && whole.worst_case_peak == given.worst_case_peak,
            "the estimate given the bound differs from the public one");
}
// Shared taps may round only once. Check the fast sums and the exact
// fallback against known binary values in both path orders.
void shared_tap_precision() {
    constexpr float u = 0x1p-23f;
    const auto check = [](std::vector<FilterPath> paths, double expected) {
        Configuration c{48000, 1, 1, 0, {}, {}, std::move(paths)};
        for (int order = 0; order != 2; ++order) {
            const auto sums = detail::kernel_sums(c);
            require(sums.peak == expected && sums.outputs[0].largest == expected,
                    "shared tap rounded before the last operation");
            std::ranges::reverse(c.paths);
        }
    };
    // A common wide multiplier. Rounding 1 + 2^-53 to one before
    // multiplying would discard just over half an ulp of the result.
    const double g = (1. + u) * (1. + u);
    check({{{1}, {{0, 1 + u}}, {{0, 1 + u}}}, {{-0x1p-53f}, {{0, 1 + u}}, {{0, -1 - u}}}},
          std::nextafter(g, 2.));
    // Different gains. The bottom bit of the cube is lost if its
    // product is rounded first.
    check({{{1 + u}, {{0, 1 + u}}, {{0, 1 + u}}}, {{-1}, {{0, 1 + 3 * u}}, {{0, 1}}}},
          (3. + u) * u * u);
    // No cancellation, but a lost bit would change the final rounding.
    check({{{1}, {{0, 1}}, {{0, 1}}},
           {{0x1p-53f}, {{0, 1}}, {{0, 1}}},
           {{0x1p-110f}, {{0, 1}}, {{0, 1}}}},
          std::nextafter(1., 2.));

    // The loudest tap and the absolute sum can belong to different
    // outputs. A disconnected output between them must stay silent.
    const Configuration sparse{
        48000, 1, 3, 0, {}, {}, {{{1, -2, 3}, {{0, 1}}, {{0, 1}}}, {{4}, {{0, 1}}, {{2, 1}}}}};
    const auto sums = detail::kernel_sums(sparse);
    require(sums.outputs[0].net == 6 && sums.outputs[0].largest == 3 && sums.outputs[1].net == 0 &&
                sums.outputs[1].largest == 0 && sums.outputs[2].net == 4 &&
                sums.outputs[2].largest == 4,
            "per-output figures crossed a silent channel");
}

// ROBUST-77: the known residual is a better reference than a second
// path sum here. Even double addition can lose some of the quiet taps.
void cancelling_paths() {
    std::mt19937 random(7);
    std::normal_distribution<float> normal(0, .1f);
    const auto noise = [&](std::size_t n) {
        std::vector<float> h(n);
        for (std::size_t t = 0; t < n; ++t)
            h[t] = normal(random) * std::exp(-5 * static_cast<float>(t) / static_cast<float>(n));
        return h;
    };
    for (const std::size_t taps : {1u, 48u, 5000u}) {
        for (int bits = 0; bits <= 45; bits += 5) {
            auto h = noise(taps), rest = noise(taps);
            double net = 0;
            for (auto& v : rest) {
                v = std::ldexp(v, -bits);
                net += std::abs(static_cast<double>(v));
            }
            // Reach the exact bound, then keep playing full-scale noise.
            std::vector<float> in(3 * taps + 512);
            for (std::size_t t = 0; t < in.size(); ++t)
                in[t] =
                    t < taps ? (rest[taps - 1 - t] > 0 ? 1.f : -1.f) : (random() & 1 ? 1.f : -1.f);
            Configuration c{48000, 1, 1, 0, {}, {}, {}};
            c.paths = {{h, {{0, 1}}, {{0, .75f}}},
                       {rest, {{0, 1}}, {{0, 1}}},
                       {h, {{0, .5f}}, {{0, -1.5f}}}};
            for (int order = 0; order < 2; ++order) {
                const auto figures = estimate_attenuation(c);
                const auto what =
                    std::to_string(taps) + " taps, residual 2^-" + std::to_string(bits);
                require(figures.worst_case_peak == net && figures.noise_peak <= net,
                        what + ": wrong residual peak");
                Engine engine(c);
                const auto out = run(engine, in, in.size(), {64});
                double peak = 0;
                for (const float v : out)
                    peak = std::max(peak, std::abs(static_cast<double>(v)));
                const double gain = std::pow(10., figures.worst_case_attenuation_db / 20);
                require(std::abs(peak * gain - 1) <= detail::no_clip_rounding,
                        what + ": wrong Clip-safe level");
                // Auto can raise a real peak above full scale. Its rounding
                // alone must not be audible at that gain.
                const double automatic = std::pow(10., figures.noise_attenuation_db / 20);
                require(std::abs(out[taps - 1] - net) * automatic < 0.001,
                        what + ": Auto amplified the rounding");
                std::swap(c.paths[1], c.paths[2]);
            }
        }
    }

    // Exactly 64:1 leaves this output alone. Cross the threshold on
    // the other output without changing the first one's routes.
    Configuration c{48000, 1, 2, 0, {}, {}, {}};
    c.paths = {{{65}, {{0, 1}}, {{0, 1}, {1, 1}}},
               {{-63}, {{0, 1}}, {{0, 1}}},
               {{-63}, {{0, 1}}, {{1, 1}}}};
    require(!detail::combined_routes(c), "64:1 changed the ordinary plan");
    c.paths.back().impulse[0] = -64;
    const auto plan = detail::combined_routes(c);
    require(plan && plan->paths.size() == 3 && plan->paths[0].outputs.size() == 1 &&
                plan->paths[0].outputs.front().channel == 0 && plan->paths[1].impulse[0] == -63 &&
                plan->paths[2].impulse[0] == 1,
            "did not isolate cancellation to the affected output");

    // Near 64:1 the small magnitudes disappear if added separately
    // to 1. The two outputs share one path, so its bound matters.
    Configuration shared{48000, 1, 2, 0, {}, {}, {}};
    shared.paths = {{{1},
                     {{0, 65.f / 128}, {0, -63.f / 128}, {0, 0x1p-53f}, {0, -0x1p-53f}},
                     {{0, 1}, {1, 1}}}};
    auto& inputs = shared.paths.front().inputs;
    for (int order = 0; order != 2; ++order) {
        const auto sums = detail::kernel_sums(shared);
        require(sums.peak == 1. / 64 && detail::clip_safe_peak(shared, sums) == 1 + 0x1p-52,
                "route order changed the shared path bound");
        std::ranges::reverse(inputs);
    }
}
// GAIN-1: the no-clip gain, rounded to float as the CLI applies it, keeps the
// input that reaches the bound (each input the sign of its time-reversed
// kernel) within full scale up to the convolution's float rounding. Prints
// the largest output sample, which docs/use/command-line.md quotes.
void no_clip_endpoint() {
    std::mt19937 random(17);
    std::uniform_real_distribution<float> uniform(-1, 1);
    constexpr std::size_t taps = 3000;
    Configuration c{48000, 2, 2, 0, {0, 0}, {0, 0}, {}};
    for (std::size_t o = 0; o < 2; ++o)
        for (std::size_t i = 0; i < 2; ++i) {
            std::vector<float> h(taps);
            for (std::size_t n = 0; n < taps; ++n)
                h[n] = uniform(random) * std::exp(-static_cast<float>(n) / 600);
            c.paths.push_back({std::move(h), {{i, 1}}, {{o, 1}}});
        }
    c.paths.push_back({{1}, {{0, 1}}, {{1, 0.5f}}}); // A Dirac too, on output 1.
    const double bound = worst_case_peak(c);
    const auto gain = static_cast<float>(std::pow(10., -20 * std::log10(bound) / 20));
    double reached = 0;
    for (const std::size_t block : {64u, 256u, 1024u})
        for (std::size_t o = 0; o < 2; ++o) {
            std::vector<float> in(taps * 2);
            for (std::size_t i = 0; i < 2; ++i) {
                const auto k = two_pass::kernel(c, i, o);
                require(k.size() == taps, "short kernel for the no-clip input");
                for (std::size_t t = 0; t < taps; ++t)
                    in[t * 2 + i] = k[taps - 1 - t] > 0 ? 1.f : k[taps - 1 - t] < 0 ? -1.f : 0.f;
            }
            Engine engine(c, block);
            const auto out = run(engine, in, taps + block, {block});
            for (std::size_t t = 0; t < taps + block; ++t) {
                const double y = std::abs(static_cast<double>(out[t * 2 + o] * gain));
                reached = std::max(reached, y);
            }
        }
    std::cout << "no-clip gain on the worst-case input: largest output " << std::setprecision(9)
              << reached << '\n';
    // GAIN-3's float-rounding allowance for integer output (2^-16, main.cpp)
    // is above this tolerance.
    require(reached > 1 - 1e-5 && reached < 1 + 1e-5,
            "the no-clip gain reaches full scale within float rounding");
}
// FFT-5: the estimate is the same, scaled, at any level a float filter can
// have, so whether it overflows is decided by the filter's level alone, not
// by the FFT library or the plan it chooses (one tap of 3e38 got no estimate
// in one Linux build and an estimate in another, when the estimate filtered
// noise). Scaling taps or route gains by a power of two scales both peaks
// exactly, down to the smallest normal float and up to the largest: the
// closed form works on taps relative to each output's largest.
void estimate_at_any_level(const Configuration& c) {
    // One tap's saddle exponent, t coth t - 1 - log(sinh t / t). Above
    // t = 400 the exponential correction is below double precision, so this
    // checks that the large terms cancel: subtracting two numbers near 1e15
    // used to lose several digits.
    for (const double t : {400.0, 1e8, 1e15})
        require(std::abs(detail::saddle_exponent(t, std::exp(-2 * t)) - (std::log(2 * t) - 1)) <
                    1e-13,
                "large saddle exponent");
    // Where every term of the closed form matters, against references
    // computed with mpmath at 50 digits for each double t. At t = 0.1 the
    // terms are about 3,000 times the result, so each libm function's
    // rounding is magnified that much: hence 1e-12 relative (1e-13 fails
    // on macOS with a correct implementation).
    for (const auto& [t, want] : {std::pair{0.1, 0.0016650017618185006878},
                                  {1.0, 0.15159592392813567003},
                                  {5.0, 1.3030845138645130509},
                                  {30.0, 3.0943445622221006848}})
        require(std::abs(detail::saddle_exponent(t, std::exp(-2 * t)) / want - 1) < 1e-12,
                "saddle exponent at t = " + std::to_string(t));
    // The series just below its 0.01 limit, as the estimate evaluates it
    // for one tap. 1e-13 relative fails without the t^6 term (1e-10 off).
    {
        const double t = 0.0099, t2 = t * t;
        require(std::abs(t2 * detail::saddle_series(t2) / 1.6334839902325444413e-5 - 1) < 1e-13,
                "saddle exponent series");
    }
    const auto base = estimate_attenuation(c);
    const auto same_scaled = [&](const Configuration& s, int shift, const std::string& what) {
        const auto e = estimate_attenuation(s);
        require(e.noise_peak == std::ldexp(base.noise_peak, shift) &&
                    e.worst_case_peak == std::ldexp(base.worst_case_peak, shift),
                (what + ": the estimate scales exactly").c_str());
    };
    // Base peaks 2.25 (bound) and above 0.5 (noise): 2^125 puts the bound near
    // 1.2e38 and the noise above 2^124.
    for (const int shift : {-100, -20, 20, 125}) {
        auto taps = c;
        for (auto& p : taps.paths)
            for (auto& v : p.impulse)
                v = std::ldexp(v, shift);
        same_scaled(taps, shift, "taps by 2^" + std::to_string(shift));
        // The same level reached by the route gains instead of the taps.
        auto routes = c;
        for (auto& p : routes.paths) {
            for (auto& r : p.inputs)
                r.gain = std::ldexp(r.gain, shift / 2);
            for (auto& r : p.outputs)
                r.gain = std::ldexp(r.gain, shift - shift / 2);
        }
        same_scaled(routes, shift, "route gains by 2^" + std::to_string(shift));
    }
    // Beyond the largest float only with the bound: the noise peak is capped
    // by the bound, so one tap at the largest float has an estimate.
    Configuration top;
    top.sample_rate = 48000;
    top.input_channels = top.output_channels = 1;
    top.paths.push_back({{std::numeric_limits<float>::max()}, {{0, 1}}, {{0, 1}}});
    const auto t = estimate_attenuation(top);
    require(t.noise_peak > 0.999 * t.worst_case_peak && t.noise_peak <= t.worst_case_peak,
            "a tap at the largest float has an estimate within its bound");
    // A route that cancels a far louder one on the same channel scales with
    // it, so the path that is left still sounds (Codex's review of PR #286:
    // a shared scale had flushed the quiet path's gain, giving 0 dB). Output
    // routes of +-1e38 on one path and 1.5 on another, then the same on the
    // input side: the noise peak is the quiet path's.
    for (const bool input_side : {false, true}) {
        Configuration cancel;
        cancel.sample_rate = 48000;
        cancel.input_channels = input_side ? 2 : 1;
        cancel.output_channels = 1;
        if (input_side) {
            cancel.paths.push_back({{1}, {{0, 1e38f}, {0, -1e38f}, {1, 1.5f}}, {{0, 1}}});
        } else {
            cancel.paths.push_back({{1}, {{0, 1}}, {{0, 1e38f}, {0, -1e38f}}});
            cancel.paths.push_back({{1}, {{0, 1}}, {{0, 1.5f}}});
        }
        const auto k = estimate_attenuation(cancel);
        require(k.worst_case_peak == 1.5 && k.noise_peak > 1.49 && k.noise_peak <= 1.5,
                input_side ? "a quiet input route beside cancelling loud ones is kept"
                           : "a quiet path beside cancelling loud routes is kept");
    }
    // Output that would be flushed to zero while processing (below the
    // smallest normal float) gives 0 dB, as a silent filter does.
    auto quiet = top;
    quiet.paths[0].impulse[0] = 1;
    quiet.paths[0].inputs[0].gain = 1e-20f;
    quiet.paths[0].outputs[0].gain = 1e-20f;
    const auto q = estimate_attenuation(quiet);
    require(q.noise_peak == 0 && q.noise_attenuation_db == 0 && q.worst_case_peak > 0,
            "noise below the smallest normal float is silence");
}
void attenuation() {
    // Two inputs, two outputs. Output 0 combines a cancelling pair on input 0
    // (kernel {0, 0.5, 0.25}) and a scaled path from input 1; output 1 mirrors.
    Configuration c;
    c.sample_rate = 48000;
    c.input_channels = c.output_channels = 2;
    c.paths.push_back({{1, 0.5f}, {{0, 1}}, {{0, 1}}});
    c.paths.push_back({{-1, 0, 0.25f}, {{0, 1}}, {{0, 1}}});
    c.paths.push_back({{0.25f, -0.5f}, {{1, -2}}, {{0, 1}, {1, 0.5f}}});
    const auto e = estimate_attenuation(c);
    // Output 0: |0|+|0.5|+|0.25| + 2*(0.25+0.5) = 2.25; output 1: 0.5*0.75*2 = 0.75.
    require(std::abs(e.worst_case_peak - 2.25) < 1e-12, "worst-case peak");
    require(std::abs(e.worst_case_attenuation_db + 20 * std::log10(2.25)) < 1e-9,
            "worst-case attenuation");
    // The bound is reached: inputs equal to the sign of the time-reversed kernels.
    const std::vector<double> k0{0, 0.5, 0.25}, k1{-0.5, 1, 0};
    std::vector<float> in;
    for (std::size_t t = 0; t < 3; ++t)
        for (const auto* k : {&k0, &k1}) {
            const double v = (*k)[2 - t];
            in.push_back(v > 0 ? 1.f : v < 0 ? -1.f : 0.f);
        }
    const auto out = oracle(c, in, 1);
    double reached = 0;
    for (std::size_t i = 0; i < out.size(); i += 2)
        reached = std::max(reached, std::abs(out[i]));
    require(std::abs(reached - e.worst_case_peak) < 1e-12, "worst-case peak is attainable");
    // The noise estimate is a typical peak, below the bound.
    require(e.noise_peak > 0.5 && e.noise_peak <= e.worst_case_peak, "noise peak range");
    require(std::abs(e.noise_attenuation_db + 20 * std::log10(e.noise_peak)) < 1e-9,
            "noise attenuation");
    // A unit impulse passes noise unchanged. One tap has the uniform's
    // exact tail, (1 - x) / 2, so the level its run of 65,536 + 1,000 frames
    // crosses once is 1 - 1 / 66,536.
    Configuration dirac;
    dirac.sample_rate = 48000;
    dirac.input_channels = dirac.output_channels = 1;
    dirac.paths.push_back({std::vector<float>(1000, 0.f), {{0, 1}}, {{0, 1}}});
    dirac.paths[0].impulse[0] = 1;
    const auto d = estimate_attenuation(dirac);
    require(d.worst_case_peak == 1 && std::abs(d.noise_peak - (1 - 1 / 66536.0)) < 1e-12,
            "unit impulse estimate");
    // Silent routing: no peak, no gain change.
    auto silent = dirac;
    silent.paths[0].outputs[0].gain = 0;
    const auto z = estimate_attenuation(silent);
    require(z.noise_peak == 0 && z.worst_case_peak == 0 && z.noise_attenuation_db == 0 &&
                z.worst_case_attenuation_db == 0,
            "silent estimate");
    // ROBUST-11: taps below the smallest normal float play as silence, so
    // they have the silent filter's figures, not +738 dB and +753 dB.
    auto subnormal = dirac;
    for (std::size_t n = 0; n < subnormal.paths[0].impulse.size(); ++n)
        subnormal.paths[0].impulse[n] = (n % 2 ? -1e-39f : 2e-40f);
    const auto s = estimate_attenuation(subnormal);
    require(detail::plays_silence(subnormal) && !detail::plays_silence(dirac) &&
                s.noise_peak == 0 && s.worst_case_peak == 0 && s.noise_attenuation_db == 0 &&
                s.worst_case_attenuation_db == 0,
            "a filter of subnormal taps plays as silence and has no figures");
    // ROBUST-12: a silent path is left out of the estimate, taps and all.
    // One of subnormal taps longer than the rest gives the figures of the
    // same filter with that path zeroed, bit for bit; one with no input gain
    // and taps at the largest float gives the figures of the filter without
    // it, not an overflow, as its bound is finite.
    {
        auto longer = dirac;
        longer.paths[0].impulse.resize(300);
        std::mt19937 random(0x12a);
        std::uniform_real_distribution<float> tap(-.5f, .5f);
        for (auto& x : longer.paths[0].impulse)
            x = tap(random);
        FilterPath quiet;
        quiet.impulse.assign(1000, 0.f);
        quiet.impulse.back() = 1e-39f;
        quiet.inputs = quiet.outputs = {{0, 1}};
        longer.paths.push_back(quiet);
        auto zeroed = longer;
        std::fill(zeroed.paths[1].impulse.begin(), zeroed.paths[1].impulse.end(), 0.f);
        const auto with = estimate_attenuation(longer), without = estimate_attenuation(zeroed);
        require(with.noise_peak == without.noise_peak &&
                    with.worst_case_peak == without.worst_case_peak,
                "a path of subnormal taps changed the estimate");
        auto unheard = dirac;
        FilterPath loud;
        loud.impulse.assign(8, std::numeric_limits<float>::max());
        loud.inputs = {{0, 0}};
        loud.outputs = {{0, 1}};
        unheard.paths.push_back(loud);
        const auto u = estimate_attenuation(unheard);
        require(u.worst_case_peak == d.worst_case_peak && u.noise_peak == d.noise_peak,
                "a path with no input gain changed the estimate or overflowed");
        // PLUG-87: trailing zeros change nothing that plays, so they must
        // not change the estimate either, though they change the size of
        // the path's transform: a short low-pass beside a long noise into
        // one output, then the low-pass padded to the noise's length.
        Configuration mixed{48000, 2, 1, 0, {}, {}, {}};
        std::normal_distribution<float> normal;
        FilterPath noise;
        noise.impulse.resize(40000);
        for (std::size_t n = 0; n < noise.impulse.size(); ++n)
            noise.impulse[n] =
                1e-4f * normal(random) * static_cast<float>(std::exp(-double(n) / 6000));
        noise.inputs = noise.outputs = {{0, 1}};
        FilterPath low;
        low.impulse.resize(1001);
        for (std::size_t n = 0; n < low.impulse.size(); ++n) {
            const double t = double(n) - 500, f = 500 / 48000.0;
            low.impulse[n] = static_cast<float>(
                (t == 0 ? 2 * f : std::sin(2 * std::numbers::pi * f * t) / (std::numbers::pi * t)) *
                (0.54 - 0.46 * std::cos(2 * std::numbers::pi * double(n) / 1000)));
        }
        low.inputs = {{1, 1}};
        low.outputs = {{0, 1}};
        mixed.paths = {noise, low};
        auto padded = mixed;
        padded.paths[1].impulse.resize(40000, 0.f);
        const double short_db = estimate_attenuation(mixed).noise_attenuation_db,
                     padded_db = estimate_attenuation(padded).noise_attenuation_db;
        require(std::abs(short_db - padded_db) < 0.01,
                "trailing zeros changed the estimate: " + std::to_string(short_db) +
                    " dB against " + std::to_string(padded_db) + " dB");
        // Codex's review of #585: a loud tap with seven faint echoes peaks
        // where the loud tap alone does, at almost 1 (the exact few-tap form
        // once cancelled to 0.07, +22.6 dB); and taps that fill a whole
        // transform must still show peaks (65,536 equal taps once had only
        // DC, a zero rate and 0 dB), as 65,535 of them do.
        const auto mono = [](std::vector<float> taps) {
            Configuration one{48000, 1, 1, 0, {}, {}, {}};
            one.paths.push_back({std::move(taps), {{0, 1}}, {{0, 1}}});
            return estimate_attenuation(one);
        };
        std::vector<float> echoes(8, 1e-6f);
        echoes[0] = 1;
        const auto faint = mono(echoes);
        require(faint.noise_peak > 0.999 && faint.noise_peak <= faint.worst_case_peak,
                "a tap with faint echoes: noise peak " + std::to_string(faint.noise_peak));
        for (const double echo : {1e-3, 1e-2, 0.1, 0.5}) {
            std::fill(echoes.begin() + 1, echoes.end(), static_cast<float>(echo));
            const auto echoed = mono(echoes);
            require(echoed.noise_peak >= 1 && echoed.noise_peak <= echoed.worst_case_peak,
                    "a tap with echoes of " + std::to_string(echo) + ": noise peak " +
                        std::to_string(echoed.noise_peak));
        }
        const double filled = mono(std::vector<float>(65536, 1.f)).noise_attenuation_db,
                     short_of = mono(std::vector<float>(65535, 1.f)).noise_attenuation_db,
                     doubled = mono(std::vector<float>(131072, 1.f)).noise_attenuation_db;
        require(std::abs(filled - short_of) < 0.01 && doubled < filled - 2,
                "equal taps filling the transform: " + std::to_string(filled) + " dB, " +
                    std::to_string(short_of) + " dB for one fewer, " + std::to_string(doubled) +
                    " dB for twice as many");
        // The review of that fix: a long linear-phase low-pass, whose taps
        // are largest in the middle, keeps its figure from one length to
        // the next (each doubling lengthens the run, so its figure falls by
        // about 0.4 dB), wherever the transforms' segments fall: an edge
        // through the middle once made 65,535 taps 1.4 dB quieter than the
        // trend (segments of half the transform), and 131,071 taps 1.3 dB
        // (whole transforms; 1.7 dB below 65,537 taps).
        const auto sinc = [&](std::size_t n) {
            std::vector<float> taps(n);
            const double centre = double(n - 1) / 2, f = 80 / 48000.0,
                         two_pi = 2 * std::numbers::pi;
            for (std::size_t k = 0; k < n; ++k) {
                const double t = double(k) - centre, phase = double(k) / double(n - 1);
                taps[k] = static_cast<float>(
                    (t == 0 ? 2 * f : std::sin(two_pi * f * t) / (std::numbers::pi * t)) *
                    (0.42 - 0.5 * std::cos(two_pi * phase) + 0.08 * std::cos(2 * two_pi * phase)));
            }
            return mono(std::move(taps)).noise_attenuation_db;
        };
        double previous = sinc(32767);
        for (const std::size_t n : {65535U, 65537U, 131071U}) {
            const double now = sinc(n);
            require(now < previous + 0.01 && now > previous - 0.7,
                    "an 80 Hz low-pass of " + std::to_string(n) + " taps: " + std::to_string(now) +
                        " dB after " + std::to_string(previous) + " dB");
            previous = now;
        }
    }
    rejects([&] { (void)estimate_attenuation(Configuration{}); });
    // Finite but enormous coefficients whose noise would peak beyond the
    // largest float have no estimate (jrp's review of 0.4.43 found a noise
    // peak and 0 dB here when the estimate filtered noise).
    auto huge = dirac;
    std::fill(huge.paths[0].impulse.begin(), huge.paths[0].impulse.end(),
              std::numeric_limits<float>::max());
    bool overflowed = false;
    try {
        (void)estimate_attenuation(huge);
    } catch (const std::overflow_error&) {
        overflowed = true;
    }
    require(overflowed, "a noise peak beyond the largest float is refused");
    estimate_at_any_level(c);
    no_clip_endpoint();
}
// PLUG-87: the closed-form estimate against the method it replaces. Each
// filter filters uniform white noise in [-1, 1) on every input for ten
// filter lengths (at least 65,536 frames) and its tail, as the historical
// engine did, for seven seeds; the estimate must be within 0.6 dB of their
// median (1.5 dB for the sharp resonance, which it overestimates, giving a
// quieter gain) and never above the bound. The filters are those where the
// distribution of the output differs most from a normal one (a direct
// sound with faint reflections), where samples are most dependent
// (low-pass and band-pass filters as narrow as 80 Hz at 48 kHz, two
// resonances), a decaying noise like a room's and a two-in, two-out matrix
// whose outputs mix both inputs, and four outputs that each peak in the
// run. Prints the largest difference.
void estimate_against_noise() {
    using std::numbers::pi;
    std::mt19937 random(0x87a1);
    std::normal_distribution<double> normal;
    const auto room = [&](std::size_t taps, double decay) {
        std::vector<float> h(taps);
        for (std::size_t n = 0; n < taps; ++n)
            h[n] = static_cast<float>(0.1 * normal(random) * std::exp(-double(n) / decay));
        return h;
    };
    // A windowed-sinc low-pass at `cutoff` cycles per sample, shifted to
    // `centre` (a band-pass of twice the cutoff's width) when it is not 0.
    const auto band = [&](std::size_t taps, double cutoff, double centre) {
        std::vector<float> h(taps);
        for (std::size_t n = 0; n < taps; ++n) {
            const double t = double(n) - double(taps - 1) / 2;
            const double sinc = t == 0 ? 1 : std::sin(2 * pi * cutoff * t) / (2 * pi * cutoff * t);
            const double x = 2 * pi * double(n) / double(taps - 1);
            const double window = 0.42 - 0.5 * std::cos(x) + 0.08 * std::cos(2 * x);
            const double shift = centre > 0 ? 2 * std::cos(2 * pi * centre * double(n)) : 1;
            h[n] = static_cast<float>(2 * cutoff * sinc * window * shift);
        }
        return h;
    };
    struct Case {
        const char* name;
        Configuration c;
        double tolerance = 0.6; // dB.
    };
    std::vector<Case> cases;
    auto direct = room(2000, 400);
    for (auto& v : direct)
        v *= 0.1f;
    direct[0] = 1;
    cases.push_back({"direct sound and faint reflections", mono(direct)});
    cases.push_back({"decaying noise", mono(room(4096, 800))});
    cases.push_back({"80 Hz low-pass", mono(band(4096, 80 / 48000.0, 0))});
    cases.push_back({"40 Hz band at 1 kHz", mono(band(4096, 20 / 48000.0, 1000 / 48000.0))});
    std::vector<float> resonance(4096);
    for (std::size_t n = 0; n < resonance.size(); ++n)
        resonance[n] = static_cast<float>(std::exp(-double(n) / 600) *
                                          std::sin(2 * pi * 5000 / 48000.0 * double(n)));
    cases.push_back({"5 kHz resonance", mono(resonance)});
    // A sharper one, where the estimate is furthest above the noise runs.
    std::vector<float> sharp(16384);
    for (std::size_t n = 0; n < sharp.size(); ++n)
        sharp[n] = static_cast<float>(std::exp(-double(n) / 3000) *
                                      std::sin(2 * pi * 5000 / 48000.0 * double(n)));
    cases.push_back({"sharp 5 kHz resonance", mono(sharp), 1.5});
    // Four outputs, each a chance to peak in the same run.
    Configuration four{48000, 4, 4, 0, {}, {}, {}};
    for (std::size_t k = 0; k < 4; ++k)
        four.paths.push_back({resonance, {{k, 1}}, {{k, 1}}});
    cases.push_back({"four outputs of the 5 kHz resonance", four});
    Configuration matrix{48000, 2, 2, 0, {}, {}, {}};
    matrix.paths.push_back({room(3000, 500), {{0, 1}}, {{0, 1}}});
    matrix.paths.push_back({room(3000, 300), {{1, 0.5f}}, {{0, 1}}});
    matrix.paths.push_back({room(2000, 700), {{1, 1}}, {{1, 1}}});
    matrix.paths.push_back({band(2048, 300 / 48000.0, 0), {{0, 1}}, {{1, 0.7f}, {0, -0.25f}}});
    cases.push_back({"two-in, two-out matrix", matrix});
    double worst = 0;
    for (const auto& [name, c, tolerance] : cases) {
        const auto e = estimate_attenuation(c);
        std::size_t longest = 0;
        for (const auto& p : c.paths)
            longest = std::max(longest, p.impulse.size());
        const auto frames = std::max<std::size_t>(10 * longest, 65536);
        std::vector<double> peaks;
        for (std::uint32_t seed = 1; seed <= 7; ++seed) {
            std::mt19937 noise(seed);
            std::vector<float> in(frames * c.input_channels);
            for (auto& x : in)
                x = static_cast<float>(noise() >> 8) * 0x1p-23f - 1.0f;
            Engine engine(c, 4096);
            const auto out = run(engine, in, frames + 4096 + longest, {4096});
            double peak = 0;
            for (const float y : out)
                peak = std::max(peak, static_cast<double>(std::abs(y)));
            peaks.push_back(peak);
        }
        std::sort(peaks.begin(), peaks.end());
        const double difference = 20 * std::log10(e.noise_peak / peaks[peaks.size() / 2]);
        std::cout << "estimate against noise runs, " << name << ": " << std::showpos << std::fixed
                  << std::setprecision(2) << difference << " dB" << std::noshowpos
                  << std::defaultfloat << '\n';
        worst = std::max(worst, std::abs(difference));
        require(std::abs(difference) < tolerance && e.noise_peak <= e.worst_case_peak,
                std::string(name) + ": estimate more than " + std::to_string(tolerance) +
                    " dB from noise runs");
    }
    std::cout << "estimate against noise runs: largest difference " << std::fixed
              << std::setprecision(2) << worst << " dB" << std::defaultfloat << '\n';
}
// PERF-4: the AVX2 set uses fused multiply-add (owner's decision, 24 October
// 2026), so it may round differently from the baseline set, but each set must
// stay within the standard floating-point error bound of the exact result:
// |computed - exact| <= (terms + 2) * eps * (sum of |terms|), checked in double
// over odd lengths (vector remainders) and values with a wide range of exponents.
// The layout functions do no arithmetic beyond one scaling, so they must still
// agree bit for bit (signed zeros and NaN payloads included).
// Exact (double) real and imaginary sums and the sums of absolute terms, per bin.
struct Exact {
    std::vector<double> re, im, re_size, im_size;
    std::size_t terms = 0;
    explicit Exact(std::size_t bins) : re(bins), im(bins), re_size(bins), im_size(bins) {}
    void add(const float* x, const float* h, std::size_t bins) {
        for (std::size_t j = 0; j < bins; ++j) {
            const double xr = x[j], xi = x[bins + j], hr = h[j], hi = h[bins + j];
            re[j] += xr * hr - xi * hi;
            im[j] += xr * hi + xi * hr;
            re_size[j] += std::abs(xr * hr) + std::abs(xi * hi);
            im_size[j] += std::abs(xr * hi) + std::abs(xi * hr);
        }
        terms += 2;
    }
};
void within_bound(const std::vector<float>& actual, const Exact& e, const char* message) {
    const auto bins = e.re.size();
    const double eps = std::numeric_limits<float>::epsilon() / 2, k = double(e.terms + 2) * eps;
    for (std::size_t j = 0; j < bins; ++j) {
        // The absolute part covers products that are subnormal in float.
        const double slack = double(e.terms) * std::numeric_limits<float>::denorm_min();
        require(std::abs(actual[j] - e.re[j]) <= k * e.re_size[j] + slack &&
                    std::abs(actual[bins + j] - e.im[j]) <= k * e.im_size[j] + slack,
                message);
    }
}
void kernels_agree() {
    const auto& fast = detail::kernels();
    const auto& base = detail::baseline_kernels();
    std::mt19937 random(7);
    std::uniform_real_distribution<float> value(-1, 1);
    std::uniform_int_distribution<int> exponent(-40, 40);
    std::size_t fused_differs = 0;
    for (std::size_t bins : {std::size_t(1), std::size_t(3), std::size_t(7), std::size_t(8),
                             std::size_t(9), std::size_t(17), std::size_t(33), std::size_t(257),
                             std::size_t(513), std::size_t(1025)}) {
        std::vector<float> x(2 * bins), h(2 * bins), interleaved(2 * bins);
        for (auto* v : {&x, &h, &interleaved})
            for (auto& f : *v)
                f = std::ldexp(value(random), exponent(random));
        std::vector<float> a(2 * bins), b(2 * bins);
        fast.deinterleave(interleaved.data(), a.data(), bins, 0.37f);
        base.deinterleave(interleaved.data(), b.data(), bins, 0.37f);
        require(same_bits(a, b), "deinterleave kernels differ");
        fast.interleave(x.data(), x.data() + bins, a.data(), bins);
        base.interleave(x.data(), x.data() + bins, b.data(), bins);
        require(same_bits(a, b), "interleave kernels differ");
        Exact exact(bins);
        exact.add(x.data(), h.data(), bins);
        fast.multiply(a.data(), a.data() + bins, x.data(), h.data(), bins);
        base.multiply(b.data(), b.data() + bins, x.data(), h.data(), bins);
        within_bound(a, exact, "multiply kernel (selected set) outside the error bound");
        within_bound(b, exact, "multiply kernel (baseline) outside the error bound");
        for (int repeat = 0; repeat < 8; ++repeat) {
            fast.multiply_accumulate(a.data(), a.data() + bins, x.data(), h.data(), bins);
            base.multiply_accumulate(b.data(), b.data() + bins, x.data(), h.data(), bins);
            exact.add(x.data(), h.data(), bins);
        }
        within_bound(a, exact, "multiply-accumulate (selected set) outside the error bound");
        within_bound(b, exact, "multiply-accumulate (baseline) outside the error bound");
        if (!same_bits(a, b))
            ++fused_differs;
        // A ring of five spectra, starting at each slot, summed over three partitions.
        std::vector<float> ring(5 * 2 * bins), filters(3 * 2 * bins);
        for (auto* v : {&ring, &filters})
            for (auto& f : *v)
                f = std::ldexp(value(random), exponent(random));
        for (std::size_t head = 0; head < 5; ++head) {
            fast.accumulate(a.data(), a.data() + bins, ring.data(), head, 5, filters.data(), 0, 3,
                            bins);
            base.accumulate(b.data(), b.data() + bins, ring.data(), head, 5, filters.data(), 0, 3,
                            bins);
            // PERF-60: spread blocks sum the same partitions in ranges, which
            // must give the whole sum bit for bit.
            for (const auto* set : {&fast, &base}) {
                const auto& whole = set == &fast ? a : b;
                for (std::size_t split = 1; split < 3; ++split) {
                    std::vector<float> parts(2 * bins, 1e30f);
                    set->accumulate(parts.data(), parts.data() + bins, ring.data(), head, 5,
                                    filters.data(), 0, split, bins);
                    set->accumulate(parts.data(), parts.data() + bins, ring.data(), head, 5,
                                    filters.data(), split, split, bins);
                    set->accumulate(parts.data(), parts.data() + bins, ring.data(), head, 5,
                                    filters.data(), split, 3, bins);
                    require(same_bits(parts, whole),
                            "partition sums in ranges differ from the whole");
                }
            }
            Exact sum(bins);
            for (std::size_t p = 0; p < 3; ++p)
                sum.add(ring.data() + ((head + 5 - p) % 5) * 2 * bins,
                        filters.data() + p * 2 * bins, bins);
            within_bound(a, sum, "partition accumulation (selected set) outside the error bound");
            within_bound(b, sum, "partition accumulation (baseline) outside the error bound");
        }
    }
    // The direct sum rounds alike in both sets, and a full 64-frame chunk,
    // which every set sums in registers (PERF-81, PERF-82), gives the same
    // bits as two 32-frame chunks and as the baseline set.
    for (std::size_t taps : {std::size_t(1), std::size_t(2), std::size_t(7), std::size_t(16),
                             std::size_t(64), std::size_t(65), std::size_t(200)}) {
        std::vector<float> h(taps), x(taps + 256);
        for (auto* v : {&h, &x})
            for (auto& f : *v)
                f = std::ldexp(value(random), exponent(random) / 4);
        const float* chunk = x.data() + taps;
        for (std::size_t frames : {std::size_t(1), std::size_t(33), std::size_t(63),
                                   std::size_t(64), std::size_t(65), std::size_t(128)}) {
            std::vector<float> a(frames, 1e30f), b(frames, 1e30f);
            fast.direct(a.data(), chunk, h.data(), taps, frames);
            base.direct(b.data(), chunk, h.data(), taps, frames);
            require(same_bits(a, b), "direct sum kernels differ");
        }
        for (const auto* set : {&fast, &base}) {
            std::vector<float> whole(64, 1e30f), halves(64, 1e30f);
            set->direct(whole.data(), chunk, h.data(), taps, 64);
            set->direct(halves.data(), chunk, h.data(), taps, 32);
            set->direct(halves.data() + 32, chunk + 32, h.data(), taps, 32);
            require(same_bits(whole, halves), "a full direct-sum chunk differs from two halves");
        }
    }
    // The bound must not be vacuous: with FMA some results do differ.
    if (&fast == &base)
        return;
    require(fused_differs > 0, "FMA kernels gave the baseline's results bit for bit");
    // A whole engine with long, shared and cross-routed paths renders within
    // float rounding of the baseline set (native.kernel_divergence measures
    // room-correction workloads; the oracle cases above check both sets).
    Configuration c{48000, 2, 3, 0, {0, 5}, {0, 0, 3}, {}};
    std::mt19937 fill(11);
    for (std::size_t p = 0; p < 4; ++p) {
        FilterPath path;
        path.impulse.resize(3000 + 517 * p);
        for (auto& f : path.impulse)
            f = value(fill) * 0.1f;
        path.inputs = {{p % 2, 1}, {(p + 1) % 2, 0.25f}};
        path.outputs = {{p % 3, 0.5f + 0.25f * float(p)}};
        c.paths.push_back(std::move(path));
    }
    std::vector<float> in(2 * 9000);
    for (auto& f : in)
        f = value(fill);
    std::vector<float> outputs[2];
    for (int pass = 0; pass < 2; ++pass) {
        detail::force_baseline_kernels(pass == 1);
        Engine engine(c, 128);
        outputs[pass] = run(engine, in, 9000 + 128 + tail(c), {128, 77, 300});
    }
    detail::force_baseline_kernels(false);
    float peak = 0, difference = 0;
    for (std::size_t i = 0; i < outputs[0].size(); ++i) {
        peak = std::max(peak, std::abs(outputs[1][i]));
        difference = std::max(difference, std::abs(outputs[0][i] - outputs[1][i]));
    }
    require(difference <= 1e-6f * peak, "engine output differs between kernel sets by more "
                                        "than float rounding");
}
// PERF-52: padding does not extend the active plan. A different partition
// geometry or addition order can change rendered samples by float rounding.
void trailing_zero_trimming() {
    oracle_group = "trailing_zero_trimming";
    std::mt19937 rng(0x52a1);
    std::uniform_real_distribution<float> dist(-0.25f, 0.25f);
    Configuration unpadded{48000, 2, 2, 0, {}, {}, {}};
    // Different path lengths, with two mixes feeding the same output.
    for (std::size_t ch = 0; ch < 2; ++ch) {
        std::vector<float> ir(ch == 0 ? 1000 : 250);
        for (auto& x : ir)
            x = dist(rng);
        unpadded.paths.push_back({ir, {{ch, 1.f}}, {{0, .5f}, {1, -.25f}}});
    }
    auto padded = unpadded;
    padded.paths[0].impulse.resize(65536, 0.f);
    padded.paths[1].impulse.resize(65536, -0.f);
    auto untrimmed = padded;
    // Keep every old partition live by placing a tap far beyond the samples
    // we compare. Its contribution cannot reach the comparison interval.
    for (auto& p : untrimmed.paths)
        p.impulse.back() = 1.f;
    std::vector<float> in(2 * 3000);
    for (auto& x : in)
        x = dist(rng);
    for (std::size_t latency : {std::size_t(0), std::size_t(256)}) {
        Engine active(unpadded, latency), trimmed(padded, latency), full(untrimmed, latency);
        require(trimmed.tail_frames() == 65535, "padded filter lost its declared tail_frames()");
        const auto expected = oracle(unpadded, in, latency);
        const auto frames = expected.size() / padded.output_channels;
        const auto a = run(trimmed, in, frames, {128, 77, 512});
        const auto b = run(full, in, frames, {128, 77, 512});
        close(a, expected, latency);
        close(b, expected, latency);
        require(same_bits(a, run(active, in, frames, {128, 77, 512})),
                "padding changed the active plan");
        double worst = 0, peak = 0;
        for (std::size_t i = 0; i < a.size(); ++i) {
            worst = std::max(worst, std::abs(static_cast<double>(a[i]) - b[i]));
            peak = std::max(peak, std::abs(static_cast<double>(b[i])));
        }
        // Same peak-relative and full-scale bounds as native.kernel_divergence.
        require(worst <= 1e-6 * std::min(1.0, peak),
                "padded and full plans exceed float rounding budget");
        if (worst > 0)
            std::cout << "Warning: padded versus full plan at latency " << latency
                      << ", maximum difference " << worst << " (" << worst / peak
                      << " of peak), expected to be inaudible at normal playback levels.\n";
    }
    // A subnormal in the last slot requires a stage even when preparation
    // runs with subnormal arithmetic flushed. Inspect the work, not its sound.
    for (float sign : {-1.f, 1.f}) {
        auto tiny = mono(std::vector<float>(2048, 0.f));
        tiny.paths.front().impulse.back() =
            std::copysign(std::numeric_limits<float>::denorm_min(), sign);
        static std::size_t stage_calls;
        stage_calls = 0;
        detail::probe_stage_work([](const detail::StageWork&) noexcept { ++stage_calls; });
        Engine engine(tiny, 0);
        detail::probe_stage_work(nullptr);
        run(engine, in, 2048, {128});
        require(stage_calls > 0, "a trailing subnormal was trimmed as zero");
    }
    // An all-zero filter (including -0.f) produces exact +0.f with no stage work,
    // while keeping its declared tail_frames() and latency_frames().
    Configuration silent{48000, 2, 2, 0, {}, {}, {}};
    silent.paths.push_back({std::vector<float>(16384, -0.f), {{0, 1.f}}, {{0, 1.f}}});
    silent.paths.push_back({std::vector<float>(16384, 0.f), {{1, 1.f}}, {{1, 1.f}}});
    static std::size_t silent_stage_calls = 0;
    silent_stage_calls = 0;
    detail::probe_stage_work([](const detail::StageWork&) noexcept { ++silent_stage_calls; });
    Engine e_silent(silent, 128);
    detail::probe_stage_work(nullptr);
    require(e_silent.tail_frames() == 16383 && e_silent.latency_frames() == 128,
            "silent filter metadata changed");
    const auto zero_out = run(e_silent, in, 4096, {256, 512});
    require(silent_stage_calls == 0, "all-zero filter still ran FFT stages");
    for (float v : zero_out)
        require(std::bit_cast<std::uint32_t>(v) == 0u, "all-zero filter did not output +0.0f");
}
} // namespace
// Arguments choose the cases (select_cases()): CTest runs the default
// layout's idle_after_tail cases as tests of their own and the rest as
// native.engine (PERF-49).
int main(int argc, char** argv) {
    // The selected kernels can be the baseline set too (e.g. on Apple silicon).
    // On AVX2+FMA machines the two sets round differently, so both need the oracle.
    const auto* selected = detail::kernels().name;
    // The default layout, then small ones in which short filters reach
    // every stage (PERF-2).
    static const detail::PartitionLayout small[] = {{4, 16, 2}, {2, 32, 4}, {8, 64, 4}};
    const auto defaults = [] {
        allocation_limit = unlimited;
        detail::force_partition_layout(nullptr);
        detail::force_baseline_kernels(false);
        detail::disable_idle(false);
        detail::disable_filter_sharing(false);
        detail::force_storage_limit(0);
    };
    std::vector<convolver::test::Case> list;
    for (const detail::PartitionLayout* layout :
         {static_cast<const detail::PartitionLayout*>(nullptr), &small[0], &small[1], &small[2]})
        for (bool baseline : {false, true}) {
            if (baseline && !CONVOLVER_AVX2_KERNELS)
                continue;
            const auto where =
                std::string(" (") + (baseline ? "baseline" : "selected") + " kernels, " +
                (layout ? "layout " + std::to_string(layout->first) + "/" +
                              std::to_string(layout->largest) + "/" + std::to_string(layout->growth)
                        : "default layout") +
                ")";
            const auto oracle = [layout, baseline](const char* group, void (*test)()) {
                return [=] {
                    detail::force_partition_layout(layout);
                    detail::force_baseline_kernels(baseline);
                    oracle_group = group;
                    test();
                };
            };
            list.push_back({"cases" + where, oracle("cases", cases)});
            list.push_back({"shared_outputs" + where, oracle("shared_outputs", shared_outputs)});
            list.push_back(
                {"shared_input_mixes" + where, oracle("shared_input_mixes", shared_input_mixes)});
            list.push_back(
                {"history_validity" + where, oracle("history_validity", history_validity)});
            if (layout)
                list.push_back({"layouts" + where, oracle("layouts", layouts)});
            list.push_back({"idle_after_tail" + where, oracle("idle_after_tail", idle_after_tail)});
            list.push_back({"shared_filters" + where, oracle("shared_filters", shared_filters)});
            list.push_back(
                {"staggered_schedule" + where, oracle("staggered_schedule", staggered_schedule)});
            list.push_back({"planar_entry" + where, oracle("planar_entry", planar_entry)});
        }
    const auto with_defaults = [&](void (*test)()) {
        return [=] {
            defaults();
            test();
        };
    };
    list.push_back({"partition_contract", with_defaults(partition_contract)});
    list.push_back({"inverse_cancellation", with_defaults(inverse_cancellation)});
    list.push_back({"shared_inverse_overflow", with_defaults(shared_inverse_overflow)});
    list.push_back({"inverse_count", with_defaults(inverse_count)});
    list.push_back({"kernels_agree", with_defaults(kernels_agree)});
    list.push_back({"trailing_zero_trimming", with_defaults(trailing_zero_trimming)});
    list.push_back({"attenuation", with_defaults(attenuation)});
    list.push_back({"shared_tap_precision", with_defaults(shared_tap_precision)});
    list.push_back({"cancelling_paths", with_defaults(cancelling_paths)});
    list.push_back({"kernel_sums_one_pass", with_defaults(kernel_sums_one_pass)});
    list.push_back({"estimate_against_noise", with_defaults(estimate_against_noise)});
    list.push_back({"shared_filter_memory", with_defaults(shared_filter_memory)});
    list.push_back({"fitting_layout", [=] {
                        defaults();
                        oracle_group = "fitting_layout";
                        fitting_layout();
                    }});
    list.push_back({"invalid", [=] {
                        defaults();
                        oracle_group = "invalid inputs";
                        invalid();
                    }});
    list.push_back({"no_processing_allocation", with_defaults(no_processing_allocation)});
    list.push_back({"offline_latency", with_defaults(offline_latency)});
    const auto failed = convolver::test::run_selected(list, argc, argv, defaults);
    report_oracle_errors();
    if (failed)
        return 1;
    std::cout << "native engine tests passed (" << fft_backend_name() << ", " << selected
              << " kernels)\n";
}
