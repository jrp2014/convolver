// SPDX-License-Identifier: GPL-2.0-or-later
// PERF-2 stress and soak tests of the non-uniform engine at its production
// partition layout (engine_tests.cpp also forces small layouts, so short
// filters reach every stage; this program uses the real one with real filter
// lengths).
//
// Each filter is sparse apart from a dense start: a tap at and beside every
// block boundary of the partitioning the engine plans for it, the first few
// hundred taps dense, the last tap and some random ones. A direct
// double-precision sum over the nonzero taps is then cheap enough to check
// every output frame of long filters, and a tap placed in the wrong partition,
// stage or time shows at once.
//
//   convolver_engine_stress                     the CTest run (fixed seed):
//                                               spreading, then stress trials
//   convolver_engine_stress --trials 500 --seed 7 --longest 1500000
//   convolver_engine_stress --soak 3600         an hour of audio, one engine
//
// The spreading check (see spreading()) counts each callback's share of the
// large blocks' work through the engine's test probe. Stress trials check,
// against the reference: every output frame (within 1e-5 of the peak, see
// Expected), that two host callback patterns give identical
// samples, that a reset part-way through gives the same samples as a fresh
// engine, and that a reset engine is silent. The soak runs one engine for the
// given seconds of audio at 48 kHz with loud, quiet, tiny and silent passages
// and a filter whose dense start decays into subnormal coefficients; it
// checks sampled callbacks against the reference, requires exact silence
// once a silent passage outlasts the filter, and reports callback times
// (reported, not judged: a shared machine's timing is not evidence).
#include "convolver/engine.hpp"
#include "engine_access.hpp"
#include "engine_run.hpp"
#include "partitions.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <map>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace convolver;

namespace {
using test::run;
struct Tap {
    std::size_t index;
    float value;
};
// The nonzero taps of each path, in the order of Configuration::paths.
using Taps = std::vector<std::vector<Tap>>;

Taps nonzero(const Configuration& c) {
    Taps taps;
    for (const auto& p : c.paths) {
        auto& list = taps.emplace_back();
        for (std::size_t k = 0; k < p.impulse.size(); ++k)
            if (p.impulse[k] != 0)
                list.push_back({k, p.impulse[k]});
    }
    return taps;
}

// Every tap index at or beside a block boundary of the partitioning planned
// for `length` taps at `latency`.
std::vector<std::size_t> boundaries(std::size_t length, std::size_t latency) {
    const auto plan = detail::partition(length, latency, detail::partition_layout());
    std::vector<std::size_t> result{plan.head_taps(length)};
    for (const auto& stage : plan.stages)
        for (std::size_t j = 0; j <= stage.partitions; ++j) {
            const auto time = stage.offset + j * stage.block;
            if (time >= plan.planned)
                result.push_back(time - plan.planned);
        }
    return result;
}

// A filter of `length` taps with taps at and beside the block boundaries the
// engine uses: those planned for the longest path, `planned_for` taps, since
// the engine plans every path by the longest.
std::vector<float> filter(std::mt19937& random, std::size_t length, std::size_t planned_for,
                          std::size_t latency, std::size_t dense) {
    std::uniform_real_distribution<float> sample(-.5f, .5f);
    std::vector<float> h(length, 0.f);
    for (std::size_t k = 0; k < std::min(dense, length); ++k)
        h[k] = sample(random);
    for (const auto b : boundaries(planned_for, latency))
        for (const auto k : {b - 1, b, b + 1})
            if (k < length) // b - 1 wraps to a huge value when b is 0.
                h[k] = sample(random);
    for (int i = 0; i < 40; ++i)
        h[random() % length] = sample(random);
    h.back() = sample(random);
    return h;
}

// A reference value: the output, and the largest part any one route from an
// input through a path to the output gave it. Routes can nearly cancel (one
// path sent to an output at 0.176 and again at -0.175), which leaves an output
// far smaller than what was added up in 32-bit floats to make it. Rounding
// follows the parts, so errors are judged against the larger of the two peaks
// (TEST-35). Taps that cancel within a filter are not excused.
struct Expected {
    double output = 0, largest_part = 0;
    [[nodiscard]] double scale() const {
        return std::max(std::abs(output), largest_part);
    }
};

// Output frame t's reference value for output channel o, from interleaved
// input history `x` (frame f at x[f * inputs + channel]; frames before 0 or at
// or after `frames` are silence).
Expected reference(const Configuration& c, const Taps& taps, std::size_t latency,
                   const std::vector<float>& x, std::size_t frames, std::size_t t, std::size_t o) {
    Expected expected;
    for (std::size_t p = 0; p < c.paths.size(); ++p) {
        const auto& path = c.paths[p];
        for (const auto& out : path.outputs) {
            if (out.channel != o)
                continue;
            for (const auto& in : path.inputs) {
                const auto shift = latency +
                                   (c.input_delays.empty() ? 0 : c.input_delays[in.channel]) +
                                   (c.output_delays.empty() ? 0 : c.output_delays[o]);
                if (t < shift)
                    continue;
                const auto at = t - shift;
                // Only taps from index at - frames + 1 to at meet input; raw
                // pointers keep the sanitizer build's reference fast.
                const auto* end = taps[p].data() + taps[p].size();
                const auto* tap = std::ranges::lower_bound(
                    taps[p].data(), end, at >= frames ? at - frames + 1 : 0, {}, &Tap::index);
                const float* input = x.data() + in.channel;
                double route = 0;
                for (; tap != end && tap->index <= at; ++tap)
                    route += static_cast<double>(input[(at - tap->index) * c.input_channels]) *
                             tap->value;
                const double part = route * in.gain * out.gain;
                expected.output += part;
                expected.largest_part = std::max(expected.largest_part, std::abs(part));
            }
        }
    }
    return expected;
}

// The worst error of `actual`, relative to the peak (Expected::scale()), after
// checking every frame of it. `peaks` receives the output's own peak and that
// of the largest part.
double check_output(const std::string& context, const Configuration& c, const Taps& taps,
                    std::size_t latency, const std::vector<float>& in, std::size_t in_frames,
                    const std::vector<float>& actual, Expected* peaks = nullptr) {
    const auto outputs = c.output_channels;
    Expected peak;
    double error = 0, wanted = 0;
    std::size_t at = 0;
    for (std::size_t i = 0; i < actual.size(); ++i) {
        const auto e = reference(c, taps, latency, in, in_frames, i / outputs, i % outputs);
        peak.output = std::max(peak.output, std::abs(e.output));
        peak.largest_part = std::max(peak.largest_part, e.largest_part);
        if (!std::isfinite(actual[i]))
            throw std::runtime_error(context + ": non-finite output at sample " +
                                     std::to_string(i));
        if (const auto off = std::abs(actual[i] - e.output); off > error) {
            error = off;
            wanted = e.output;
            at = i;
        }
    }
    if (peaks)
        *peaks = peak;
    const auto relative = peak.scale() > 0 ? error / peak.scale() : error;
    if (relative > 1e-5)
        throw std::runtime_error(
            context + ": error " + std::to_string(relative) + " of the peak at frame " +
            std::to_string(at / outputs) + ", output " + std::to_string(at % outputs) + " (" +
            std::to_string(actual[at]) + " against " + std::to_string(wanted) + ")");
    return relative;
}

struct Worst {
    double relative = 0;
    std::string where;
};

std::vector<std::size_t> chunk_pattern(std::mt19937& random) {
    static const std::size_t common[] = {1,   2,    3,    7,    31,   32,   63,
                                         64,  65,   127,  128,  256,  441,  480,
                                         512, 1000, 1024, 2048, 4096, 8192, 16384};
    std::vector<std::size_t> chunks;
    const auto count = random() % 3 == 0 ? 1 : 1 + random() % 8;
    for (std::size_t i = 0; i < count; ++i)
        chunks.push_back(random() % 4 == 0 ? 1 + random() % 5000
                                           : common[random() % std::size(common)]);
    return chunks;
}

std::string describe(const std::vector<std::size_t>& v) {
    std::string s;
    for (auto x : v) {
        if (!s.empty())
            s += ',';
        s += std::to_string(x);
    }
    return s;
}

void stress(std::uint32_t seed, std::size_t trials, std::size_t longest) {
    std::mt19937 random(seed);
    std::uniform_real_distribution<float> sample(-.6f, .6f);
    static const std::size_t latencies[] = {0,     1,     17,    63,    64,    65,   100,   128,
                                            256,   512,   1024,  2048,  4096,  8191, 16383, 16384,
                                            16385, 20000, 32767, 32768, 32769, 40000};
    Worst worst;
    for (std::size_t trial = 0; trial < trials; ++trial) {
        const auto latency = latencies[random() % std::size(latencies)];
        const std::size_t inputs = 1 + random() % 2, outputs = 1 + random() % 3;
        Configuration c{48000, inputs, outputs, 0, {}, {}, {}};
        if (random() % 2) {
            c.input_delays.resize(inputs);
            c.output_delays.resize(outputs);
            for (auto& d : c.input_delays)
                d = random() % 3 ? random() % 50 : random() % 5000;
            for (auto& d : c.output_delays)
                d = random() % 3 ? random() % 50 : random() % 5000;
        }
        const auto paths = 1 + random() % 4;
        std::vector<std::size_t> lengths;
        for (std::size_t p = 0; p < paths; ++p) {
            // Lengths at, just before and just after a stage or block boundary
            // of a plan, as well as random ones from 1 tap up.
            std::size_t length = 1 + random() % longest;
            if (random() % 2) {
                const auto b = boundaries(1 + random() % longest, latency);
                length = std::max<std::size_t>(1, b[random() % b.size()] + random() % 3);
                length = std::min(length + 1 - random() % 2, longest);
            } else if (random() % 4 == 0) {
                length = 1 + random() % 300;
            }
            lengths.push_back(length);
        }
        const auto length_of_longest = *std::max_element(lengths.begin(), lengths.end());
        for (const auto length : lengths) {
            FilterPath path;
            path.impulse = filter(random, length, length_of_longest, latency, 64 + random() % 600);
            path.inputs = {{random() % inputs, 1}};
            if (random() % 3 == 0)
                path.inputs.push_back({random() % inputs, sample(random)});
            path.outputs = {{random() % outputs, sample(random)}};
            if (random() % 3 == 0)
                path.outputs.push_back({random() % outputs, sample(random)});
            c.paths.push_back(std::move(path));
        }
        const auto taps = nonzero(c);
        const auto in_frames = 1 + random() % (length_of_longest + 20000);
        std::vector<float> in(in_frames * inputs);
        for (auto& x : in)
            x = sample(random);
        Engine engine(c, latency);
        if (engine.latency_frames() != latency)
            throw std::runtime_error("latency_frames differs from the latency asked for");
        const auto frames = in_frames + engine.tail_frames() + latency + 300;
        const auto first = chunk_pattern(random), second = chunk_pattern(random);
        const auto a = run(engine, in, frames, first);
        const auto context =
            "trial " + std::to_string(trial) + " (seed " + std::to_string(seed) + "): latency " +
            std::to_string(latency) + ", " + std::to_string(paths) + " paths, longest " +
            std::to_string(length_of_longest) + " taps, " + std::to_string(in_frames) +
            " input frames, callbacks " + describe(first);
        // Every frame against the reference.
        const auto relative = check_output(context, c, taps, latency, in, in_frames, a);
        if (relative > worst.relative)
            worst = {relative, context};
        // Another callback pattern after a reset part-way through noise: the
        // same samples as the first run, exactly.
        std::vector<float> noise((1 + random() % (2 * length_of_longest + 100)) * inputs);
        for (auto& x : noise)
            x = sample(random);
        run(engine, noise, noise.size() / inputs, chunk_pattern(random));
        engine.reset();
        const auto b = run(engine, in, frames, second);
        if (a != b)
            throw std::runtime_error(context + ": callbacks " + describe(second) +
                                     " after a reset give different samples");
        // A reset engine is silent.
        engine.reset();
        std::vector<float> silence(std::min<std::size_t>(frames, 200000) * outputs, 1.f);
        engine.process({}, silence, silence.size() / outputs);
        if (!std::all_of(silence.begin(), silence.end(), [](float x) { return x == 0; }))
            throw std::runtime_error(context + ": not silent after a reset");
    }
    std::cout << "engine stress: " << trials << " trials passed (seed " << seed << ", up to "
              << longest << " taps); worst error " << worst.relative << " of the peak, in "
              << worst.where << '\n';
}

// TEST-35: routes that nearly cancel, wherever the engine adds them up: into a
// path's input, and into an output from the blocks and, at latency 0 only,
// from the direct sum. The first case at latency 2048 is the overnight run's
// of 28 December 2026 (seed 677385025, trial 52), with a shorter filter.
void cancelling_routes(std::size_t latency) {
    std::mt19937 random(35);
    std::uniform_real_distribution<float> sample(-.6f, .6f);
    constexpr std::size_t length = 20000, in_frames = 20000;
    const auto impulse = filter(random, length, length, latency, 500);
    std::vector<float> in(in_frames * 2);
    for (auto& x : in)
        x = sample(random);
    const FilterPath twice_out{
        impulse, {{0, 1}, {1, -.359269828f}}, {{0, .175880551f}, {0, -.174655467f}}};
    const FilterPath twice_in{impulse, {{0, 1}, {0, -.999f}}, {{0, .5f}}};
    const FilterPath one{impulse, {{0, 1}}, {{0, .5f}}},
        opposite{impulse, {{0, 1}}, {{0, -.4995f}}};
    struct Case {
        const char* name;
        std::vector<FilterPath> paths;
    };
    for (const auto& [name, paths] : {Case{"one path twice into an output", {twice_out}},
                                      Case{"one input twice into a path", {twice_in}},
                                      Case{"two paths into an output", {one, opposite}}}) {
        const Configuration c{48000, 2, 2, 0, {}, {}, paths};
        Engine engine(c, latency);
        const auto out = run(engine, in, in_frames + engine.tail_frames() + latency, {4096});
        const auto context =
            "cancelling routes at latency " + std::to_string(latency) + ", " + name;
        Expected peaks;
        const auto worst =
            check_output(context, c, nonzero(c), latency, in, in_frames, out, &peaks);
        if (!(peaks.output > 0 && peaks.output * 100 < peaks.largest_part))
            throw std::runtime_error(context + ": the routes no longer nearly cancel");
        std::cout << context << ": worst error " << worst << " of the largest part's peak, "
                  << worst * peaks.largest_part / peaks.output << " of the output's\n";
    }
}

// The PERF-2 independent review: spreading a large block's work over the
// following callbacks is what keeps the worst callback short, and nothing
// else would notice if it stopped (the output stays right). Through the
// engine's test probe, each boundary's work per stage, in its cost weights,
// must stay within the block's even share plus one unit of work (the unit
// that may lag behind), and each block's shares must add up to its total.
// Only blocks no larger than the latency (or the first size) may be computed
// whole. Deterministic: no timing.
struct Spread {
    std::size_t first = 0, latency = 0, spread_jobs = 0;
    double worst = 0; // Largest cost / (share + unit) seen.
    std::string failure;
    std::map<std::pair<std::size_t, std::size_t>, double> sums; // (stage, job) -> cost so far.
};
Spread* spread_now = nullptr;

void observe(const detail::StageWork& w) noexcept {
    auto& s = *spread_now;
    if (!s.failure.empty())
        return;
    try {
        const auto where = "stage " + std::to_string(w.stage) + " (" + std::to_string(w.block) +
                           " frames) block " + std::to_string(w.job) + " boundary " +
                           std::to_string(w.boundary) + " of " + std::to_string(w.boundaries);
        if (w.whole) {
            if (w.block > std::max(s.first, s.latency))
                s.failure = where + ": computed whole, though larger than the latency";
            // PERF-60: a whole block is a spread block with one boundary,
            // which must do all of its work there. The weights are whole
            // numbers, so the sums are exact.
            else if (w.cost != w.total || w.boundary != 1 || w.boundaries != 1)
                s.failure = where + ": a whole block did " + std::to_string(w.cost) + " of " +
                            std::to_string(w.total);
            return;
        }
        const auto bound = w.total / static_cast<double>(w.boundaries) + w.unit;
        s.worst = std::max(s.worst, w.cost / bound);
        if (w.cost > bound * (1 + 1e-9))
            s.failure = where + ": did " + std::to_string(w.cost) + " of " +
                        std::to_string(w.total) + ", more than its share plus one unit (" +
                        std::to_string(bound) + ")";
        auto& sum = s.sums[{w.stage, w.job}];
        sum += w.cost;
        if (w.boundary == w.boundaries) {
            if (std::abs(sum - w.total) > 1e-9 * w.total)
                s.failure = where + ": the block's shares add up to " + std::to_string(sum) +
                            ", not its total " + std::to_string(w.total);
            if (w.total > 2 * bound)
                ++s.spread_jobs;
            s.sums.erase({w.stage, w.job});
        }
    } catch (...) {
        s.failure = "out of memory in the spreading check";
    }
}

// PERF-68: the work of each 64-frame callback, all stages, in the engine's
// cost weights, with and without moving the largest stage's transforms a
// boundary early. Moving must never raise a callback above the larger of
// itself and the next one as they were (on 15 December 2026, a 2-to-6
// crossover moved 12 of 28 transforms onto the busier callback), must keep
// the total, must lower the worst callback here, and must not change a
// sample, including when paths sum into one output.
double callback_work = 0;
void count_work(const detail::StageWork& w) noexcept {
    callback_work += w.cost;
}

void callback_peaks() {
    std::mt19937 random(1701);
    std::uniform_real_distribution<float> sample(-.25f, .25f);
    struct Case {
        const char* name;
        std::size_t inputs, outputs, taps;
        bool sum; // Every path into output 0.
    };
    for (const auto& c :
         {Case{"stereo into one output", 2, 1, 65536, true},
          Case{"2-to-6 crossover", 2, 6, 65536, false}, Case{"8x8", 8, 8, 65536, false},
          Case{"stereo reverb", 2, 2, 480000, false}}) {
        Configuration config{48000, c.inputs, c.outputs, 0, {}, {}, {}};
        const auto paths = c.sum ? c.inputs : c.outputs;
        for (std::size_t i = 0; i < paths; ++i) {
            auto& p = config.paths.emplace_back();
            p.inputs = {{i % c.inputs, 1}};
            p.outputs = {{c.sum ? 0 : i, 1}};
            p.impulse.resize(c.taps);
            for (auto& t : p.impulse)
                t = sample(random);
        }
        detail::probe_stage_work(&count_work);
        Engine reference(config);
        detail::EngineAccess::look_ahead(reference, false);
        Engine candidate(config);
        detail::probe_stage_work(nullptr);
        std::vector<float> in(64 * c.inputs), a(64 * c.outputs), b(64 * c.outputs);
        // Fill the whole history, then compare two cycles of the largest
        // stage (at most 256 callbacks with the default layout).
        const std::size_t warm = c.taps / 64 + 512, cycle = 512;
        std::vector<double> before, after;
        for (std::size_t i = 0; i < warm + cycle; ++i) {
            for (auto& x : in)
                x = sample(random);
            callback_work = 0;
            reference.process(in, a, 64);
            if (i >= warm)
                before.push_back(callback_work);
            callback_work = 0;
            candidate.process(in, b, 64);
            if (i >= warm)
                after.push_back(callback_work);
            if (std::memcmp(a.data(), b.data(), a.size() * sizeof(float)))
                throw std::runtime_error(std::string("early transform changed samples: ") + c.name);
        }
        double total_before = 0, total_after = 0;
        for (std::size_t i = 0; i < cycle; ++i) {
            total_before += before[i];
            total_after += after[i];
            if (i + 1 < cycle && after[i] > std::max(before[i], before[i + 1]) * (1 + 1e-12))
                throw std::runtime_error(std::string("early transform made callback ") +
                                         std::to_string(i) + " the busier one: " + c.name);
        }
        if (std::abs(total_after - total_before) > 1e-9 * total_before)
            throw std::runtime_error(std::string("early transform changed the total: ") + c.name);
        const auto peak_before = *std::max_element(before.begin(), before.end());
        const auto peak_after = *std::max_element(after.begin(), after.end());
        if (!(peak_after < peak_before))
            throw std::runtime_error(std::string("early transform did not lower the peak: ") +
                                     c.name);
        std::cout << "PERF-68 " << c.name << ": worst callback " << peak_before << " -> "
                  << peak_after << " (cost weights)\n";
        // In calls longer than one first block a move could make the call
        // heavier (found by review: a 2-to-6 crossover in 192-frame calls,
        // +8.7%), so there the schedule must stay exactly as it was.
        for (const std::size_t frames : {std::size_t{128}, std::size_t{192}, std::size_t{256}}) {
            detail::probe_stage_work(&count_work);
            Engine off(config), on(config);
            detail::EngineAccess::look_ahead(off, false);
            detail::probe_stage_work(nullptr);
            std::vector<float> long_in(frames * c.inputs), x(frames * c.outputs),
                y(frames * c.outputs);
            for (std::size_t i = 0; i < (warm + cycle) * 64 / frames; ++i) {
                for (auto& v : long_in)
                    v = sample(random);
                callback_work = 0;
                off.process(long_in, x, frames);
                const auto work_off = callback_work;
                callback_work = 0;
                on.process(long_in, y, frames);
                if (callback_work != work_off ||
                    std::memcmp(x.data(), y.data(), x.size() * sizeof(float)))
                    throw std::runtime_error(std::string("early transform in ") +
                                             std::to_string(frames) + "-frame calls: " + c.name);
            }
        }
    }
}

void spreading(std::uint32_t seed) {
    std::mt19937 random(seed);
    std::uniform_real_distribution<float> sample(-.5f, .5f);
    struct Case {
        detail::PartitionLayout layout;
        std::size_t latency, length, inputs, outputs;
        bool true_stereo;
    };
    const detail::PartitionLayout production = detail::partition_layout();
    const Case cases[] = {
        {production, 0, 300000, 2, 2, false},  {production, 256, 300000, 2, 2, false},
        {production, 0, 200000, 2, 2, true},   {production, 4096, 200000, 2, 2, false},
        {{16, 512, 2}, 0, 6000, 2, 2, false},  {{16, 512, 2}, 32, 6000, 2, 2, true},
        {{16, 1024, 4}, 0, 9000, 1, 2, false},
    };
    double worst = 0;
    for (const auto& c : cases) {
        detail::force_partition_layout(&c.layout);
        Configuration config{48000, c.inputs, c.outputs, 0, {}, {}, {}};
        for (std::size_t i = 0; i < c.inputs; ++i)
            for (std::size_t o = 0; o < c.outputs; ++o) {
                if (!c.true_stereo && i != o)
                    continue;
                FilterPath path;
                path.impulse.assign(c.length, 0.f);
                for (std::size_t k = 0; k < c.length; k += 97)
                    path.impulse[k] = sample(random);
                path.impulse.back() = sample(random);
                path.inputs = {{i, 1}};
                path.outputs = {{o, 1}};
                config.paths.push_back(std::move(path));
            }
        Spread s;
        s.first = c.layout.first;
        s.latency = c.latency;
        spread_now = &s;
        detail::probe_stage_work(&observe);
        {
            Engine engine(config, c.latency);
            std::vector<float> in((2 * c.length + 4 * c.layout.largest) * c.inputs);
            for (auto& x : in)
                x = sample(random);
            run(engine, in, in.size() / c.inputs, chunk_pattern(random));
        }
        detail::probe_stage_work(nullptr);
        detail::force_partition_layout(nullptr);
        spread_now = nullptr;
        const auto context = "spreading at latency " + std::to_string(c.latency) + ", blocks " +
                             std::to_string(c.layout.first) + " to " +
                             std::to_string(c.layout.largest) + ", " + std::to_string(c.length) +
                             " taps: ";
        if (!s.failure.empty())
            throw std::runtime_error(context + s.failure);
        if (s.spread_jobs < 4)
            throw std::runtime_error(context + "too few blocks large enough to show spreading (" +
                                     std::to_string(s.spread_jobs) + ")");
        worst = std::max(worst, s.worst);
    }
    std::cout << "engine spreading: " << std::size(cases)
              << " cases passed; the largest boundary did " << worst
              << " of its share plus one unit\n";
}

void soak(double seconds, std::uint32_t seed) {
    constexpr std::size_t rate = 48000, length = 480000, dense = 16384;
    const auto total = test::duration_frames(seconds, rate);
    std::mt19937 random(seed);
    std::uniform_real_distribution<float> sample(-1.f, 1.f);
    for (const std::size_t latency : {std::size_t(0), std::size_t(256)}) {
        Configuration c{static_cast<int>(rate), 2, 2, 0, {0, 3}, {0, 7}, {}};
        // True stereo: four paths. Each dense start decays from 0.5 to below
        // 1e-40, into subnormal coefficients.
        for (std::size_t p = 0; p < 4; ++p) {
            FilterPath path;
            path.impulse = filter(random, length, length, latency, 0);
            for (std::size_t k = 0; k < dense; ++k)
                path.impulse[k] =
                    .5f * sample(random) * std::exp(-static_cast<float>(k) * 92.f / dense);
            path.inputs = {{p / 2, 1}};
            path.outputs = {{p % 2, .5f}};
            c.paths.push_back(std::move(path));
        }
        const auto taps = nonzero(c);
        Engine engine(c, latency);
        // The input history the reference reads: all of it would be 1.3 GB for
        // an hour, so keep a power-of-two ring longer than the filter, delays
        // and latency together, and read it through a window copy.
        const std::size_t span = length + latency + 16 + 4096;
        std::size_t ring = 1;
        while (ring < span + 8192)
            ring <<= 1;
        std::vector<float> history(ring * 2, 0.f);
        std::size_t position = 0, checked = 0, silent_since = 0, exact_silence = 0;
        double residue = 0;
        std::vector<double> times;
        double worst = 0, worst_time = 0;
        std::vector<float> in, out, window;
        // Passages of 4 s cycle: loud noise, quiet noise, tiny noise (products
        // fall into the subnormal range), single clicks, and 16 s of silence,
        // longer than the filter.
        while (position < total) {
            const auto passage = (position / (rate * 4)) % 8;
            // Passage 3 has clicks only, and the rest are silent.
            const float level = passage == 0   ? 1.f
                                : passage == 1 ? 1e-3f
                                : passage == 2 ? 1e-30f
                                               : 0.f;
            const bool silent = passage >= 4;
            const std::size_t n = std::min<std::size_t>(
                random() % 4 == 0 ? 1 + random() % 1024 : std::size_t{64} << (random() % 4),
                total - position);
            in.assign(n * 2, 0.f);
            if (!silent)
                for (std::size_t i = 0; i < n; ++i) {
                    in[i * 2] = level * sample(random);
                    in[i * 2 + 1] = level * sample(random);
                    if (passage == 3 && random() % 9000 == 0)
                        in[i * 2 + random() % 2] = sample(random);
                }
            for (std::size_t i = 0; i < n; ++i)
                for (std::size_t ch = 0; ch < 2; ++ch)
                    history[((position + i) % ring) * 2 + ch] = in[i * 2 + ch];
            out.assign(n * 2, 0.f);
            const auto start = std::chrono::steady_clock::now();
            engine.process(in, out, n);
            const auto elapsed =
                std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start)
                    .count();
            times.push_back(elapsed);
            for (const auto x : out)
                if (!std::isfinite(x))
                    throw std::runtime_error("soak: non-finite output");
            if (silent) {
                if (!silent_since)
                    silent_since = position;
                // Past the filter's end, delays and latency, the largest
                // blocks' transforms may still leave rounding residue for up
                // to two of the largest blocks (their last partition is padded
                // with zeros, which rounding does not keep exactly zero); after
                // that nothing may remain in any buffer.
                const auto quiet = silent_since + span;
                const auto exact = quiet + 2 * detail::partition_layout().largest;
                for (std::size_t i = 0; i < n; ++i)
                    for (std::size_t o = 0; o < 2; ++o) {
                        const auto x = out[i * 2 + o];
                        if (position + i >= exact && x != 0)
                            throw std::runtime_error("soak: output not exactly silent " +
                                                     std::to_string(position + i - silent_since) +
                                                     " frames into silence, latency " +
                                                     std::to_string(latency));
                        if (position + i >= quiet)
                            residue = std::max(residue, std::abs(static_cast<double>(x)));
                    }
                if (position >= exact)
                    exact_silence += n;
            } else {
                silent_since = 0;
            }
            // Check about one callback in 40 against the reference, from a
            // linear copy of the ring's last `span` frames.
            if (random() % 40 == 0 && position + n > span) {
                const auto first = position + n - span;
                window.resize(span * 2);
                for (std::size_t f = 0; f < span; ++f)
                    for (std::size_t ch = 0; ch < 2; ++ch)
                        window[f * 2 + ch] = history[((first + f) % ring) * 2 + ch];
                double peak = 0, error = 0;
                for (std::size_t i = 0; i < n; ++i)
                    for (std::size_t o = 0; o < 2; ++o) {
                        // Frame position + i, relative to the window.
                        const auto e =
                            reference(c, taps, latency, window, span, position + i - first, o)
                                .output;
                        peak = std::max(peak, std::abs(e));
                        error = std::max(error, std::abs(out[i * 2 + o] - e));
                    }
                // Relative to this callback's peak, or to -20 dBFS when it is
                // quieter: transform rounding follows the signal in each block
                // (up to the largest block, 16,384 frames), so a full-scale click or passage leaves
                // errors near one float step of its own level in frames whose
                // true value is far smaller. A misplaced tap still shows: even
                // in the -60 dBFS passage its error is about 2e-4.
                const auto relative = error / std::max(peak, 0.1);
                if (relative > worst) {
                    worst = relative;
                    worst_time = static_cast<double>(position) / rate;
                }
                if (relative > 1e-5)
                    throw std::runtime_error("soak: error " + std::to_string(relative) + " at " +
                                             std::to_string(static_cast<double>(position) / rate) +
                                             " s, latency " + std::to_string(latency));
                ++checked;
            }
            position += n;
        }
        // The comparison starts once a whole filter's length has played.
        if (!checked)
            throw std::runtime_error("soak: no callback compared with the reference at latency " +
                                     std::to_string(latency) + " frames. Increase --soak.");
        std::sort(times.begin(), times.end());
        const auto at = [&](double q) {
            return times[std::min(times.size() - 1,
                                  static_cast<std::size_t>(q * static_cast<double>(times.size())))];
        };
        std::cout << "engine soak, latency " << latency << ": " << seconds
                  << " s of audio, 4 paths of " << length << " taps; " << checked
                  << " callbacks checked, worst error " << worst << " (at " << worst_time << " s); "
                  << exact_silence << " frames of exact silence, largest residue " << residue
                  << " before it; callback us p50 " << at(.5) << ", p99 " << at(.99) << ", p99.9 "
                  << at(.999) << ", max " << times.back() << '\n';
    }
}
} // namespace

int main(int argc, char** argv) {
    std::uint32_t seed = 0x5713e55;
    std::size_t trials = 12, longest = 40000;
    std::optional<double> soak_seconds;
    try {
        for (int i = 1; i < argc; ++i) {
            const std::string arg = argv[i];
            const auto value = [&]() -> std::string {
                if (i + 1 >= argc)
                    throw std::invalid_argument(arg + " needs a value");
                return argv[++i];
            };
            if (arg == "--seed")
                seed = static_cast<std::uint32_t>(std::stoul(value()));
            else if (arg == "--trials")
                trials = std::stoul(value());
            else if (arg == "--longest")
                longest = std::stoul(value());
            else if (arg == "--soak")
                soak_seconds = std::stod(value());
            else
                throw std::invalid_argument("unknown option " + arg);
        }
        if (soak_seconds)
            soak(*soak_seconds, seed);
        else {
            callback_peaks();
            spreading(seed);
            for (const std::size_t latency : {std::size_t{0}, std::size_t{2048}})
                cancelling_routes(latency);
            stress(seed, trials, std::max<std::size_t>(longest, 2));
        }
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
