// SPDX-License-Identifier: GPL-2.0-or-later
#include "convolver/engine.hpp"
#include "attenuation.hpp"
#include "denormals.hpp"
#include "engine_access.hpp"
#include "fft.hpp"
#include "kernels.hpp"
#include "partitions.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <compare>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <utility>

namespace convolver {
namespace {
// Bound both dimensions and total prepared storage before any large allocation.
constexpr std::size_t max_paths = 4096, max_routes = 4096, max_storage = 1U << 28;
// Tests only (detail::force_storage_limit): a lower limit; 0 means max_storage.
std::size_t forced_storage_limit = 0;
// Tests only (detail::count_validated_taps): where validate() adds the taps
// it reads; null for none.
std::size_t* validated_taps = nullptr;
std::size_t checked_add(std::size_t a, std::size_t b) {
    if (b > std::numeric_limits<std::size_t>::max() - a)
        throw std::length_error("sample count overflow");
    return a + b;
}
std::size_t checked_mul(std::size_t a, std::size_t b) {
    if (a && b > std::numeric_limits<std::size_t>::max() / a)
        throw std::length_error("sample count overflow");
    return a * b;
}
struct Delay {
    std::vector<float> samples;
    std::size_t position = 0, pending_zeros = 0;
    explicit Delay(std::size_t delay) : samples(delay + 1) {}
    bool active() const noexcept {
        return samples.size() > 1;
    }
    // Only called for a nonzero delay. Test once per channel and chunk.
    float push(float value) noexcept {
        samples[position] = value;
        if (++position == samples.size())
            position = 0;
        if (pending_zeros) {
            --pending_zeros;
            return 0.f;
        }
        return samples[position];
    }
    void reset() noexcept {
        // Each push overwrites one old sample. By the first real read
        // the whole ring has been written since this reset.
        pending_zeros = samples.size() - 1;
        position = 0;
    }
};
std::size_t delay_at(const std::vector<std::size_t>& delays, std::size_t channel) {
    return delays.empty() ? 0 : delays[channel];
}
// Inspect the stored bits: preparation enables DAZ/FTZ, but even the smallest
// subnormal tap belongs in the plan. Both signs of zero are padding.
std::size_t active_taps(const std::vector<float>& impulse) noexcept {
    std::size_t n = impulse.size();
    while (n > 0 && (std::bit_cast<std::uint32_t>(impulse[n - 1]) & 0x7fffffffU) == 0)
        --n;
    return n;
}
struct ActivePlan {
    std::vector<std::size_t> taps;
    detail::Partitioning layout;
};
// Inspection and preparation use the same stage geometry and path lengths.
ActivePlan active_plan(const Configuration& c, std::size_t latency,
                       const detail::PartitionLayout& sizes) {
    ActivePlan plan;
    plan.taps.reserve(c.paths.size());
    for (const auto& path : c.paths)
        plan.taps.push_back(active_taps(path.impulse));
    plan.layout = detail::partition(*std::ranges::max_element(plan.taps), latency, sizes);
    return plan;
}
struct DeclaredResources {
    std::size_t tail_frames = 0, accounted_buffer_bytes = 0;
};
// The declared filter lengths govern the tail and admission limit, including
// exact-zero padding. No FFT planning or spectral allocation here.
// Read: validate() reads every tap to check that it is finite. PERF-61: a
// caller that has read them already (detail::filter_key()) passes the first
// path holding a nonfinite sample instead, or c.paths.size() for none, so the
// same checks run in the same order without another pass over the taps.
constexpr std::size_t read_taps = static_cast<std::size_t>(-1);
DeclaredResources validate(const Configuration& c, std::size_t latency,
                           const detail::PartitionLayout& stages = detail::partition_layout(),
                           std::size_t nonfinite_path = read_taps) {
    if (latency > max_block_frames)
        throw std::invalid_argument("latency must be between 0 and " +
                                    std::to_string(max_block_frames) + " frames");
    if (c.sample_rate <= 0 || c.sample_rate > max_sample_rate)
        throw std::invalid_argument("sample rate must be between 1 and " +
                                    std::to_string(max_sample_rate));
    if (!c.input_channels || !c.output_channels || c.input_channels > max_channel_count ||
        c.output_channels > max_channel_count)
        throw std::invalid_argument("channel count must be between 1 and " +
                                    std::to_string(max_channel_count));
    if ((!c.input_delays.empty() && c.input_delays.size() != c.input_channels) ||
        (!c.output_delays.empty() && c.output_delays.size() != c.output_channels))
        throw std::invalid_argument("delay count must match channel count");
    if (c.paths.empty() || c.paths.size() > max_paths)
        throw std::invalid_argument("filter path count must be between 1 and 4096");
    std::size_t longest = 0;
    for (const auto& p : c.paths) {
        if (p.impulse.empty() || p.impulse.size() > max_impulse_frames)
            throw std::invalid_argument("impulse length must be between 1 and " +
                                        std::to_string(max_impulse_frames));
        longest = std::max(longest, p.impulse.size());
    }
    const auto layout = detail::partition(longest, latency, stages);
    std::size_t storage = 0;
    auto account = [&](std::size_t size) {
        storage = checked_add(storage, size);
        if (storage > (forced_storage_limit ? forced_storage_limit : max_storage))
            throw std::length_error("prepared engine exceeds storage limit");
    };
    const auto first = stages.first;
    // Delayed input for one chunk, the direct sum's chunk, and the output buffers.
    account(checked_mul(c.input_channels, first));
    account(first);
    account(checked_mul(c.output_channels, layout.output_ring));
    DeclaredResources result;
    for (const auto& stage : layout.stages) {
        // Per-stage frequency-domain accumulator (re, im).
        account(2 * (stage.block + 1));
    }
    // PERF-51: one shared FftScratch for all stages, sized to the longest FFT.
    if (const auto fft_frames = layout.fft_frames())
        account(detail::fft_storage(fft_frames));
    for (std::size_t channel = 0; channel < c.input_channels + c.output_channels; ++channel) {
        const auto d = channel < c.input_channels
                           ? delay_at(c.input_delays, channel)
                           : delay_at(c.output_delays, channel - c.input_channels);
        if (d > max_engine_delay_frames)
            throw std::length_error("delay exceeds " + std::to_string(max_engine_delay_frames) +
                                    " frames");
        account(checked_add(d, channel < c.input_channels ? 1 : layout.extra + 1));
    }
    for (std::size_t index = 0; index < c.paths.size(); ++index) {
        const auto& p = c.paths[index];
        if (nonfinite_path == read_taps && validated_taps)
            *validated_taps += p.impulse.size();
        if (nonfinite_path == read_taps ? !std::ranges::all_of(p.impulse, detail::finite_sample)
                                        : index == nonfinite_path)
            throw std::invalid_argument("impulse contains nonfinite samples");
        auto routes = [&](const std::vector<Route>& values, std::size_t channels) {
            if (values.empty() || values.size() > max_routes)
                throw std::invalid_argument("route count must be between 1 and 4096");
            for (const auto& r : values)
                if (r.channel >= channels || !std::isfinite(r.gain))
                    throw std::invalid_argument("invalid route channel or gain");
            // Include route storage in the aggregate budget, rounded to floats.
            account(
                checked_mul(values.size(), (sizeof(Route) + sizeof(float) - 1) / sizeof(float)));
        };
        routes(p.inputs, c.input_channels);
        routes(p.outputs, c.output_channels);
        // Filter spectra and input history, complex pairs per partition. Paths
        // sharing an input mix share history, the mixed input and the direct
        // sum's history, and paths with the same taps share spectra and the
        // direct taps (PERF-35), so this per-path count is an upper bound: the
        // limit admits, and the layout fit() picks, the same as before them.
        for (std::size_t s = 0; s < layout.stages.size(); ++s) {
            const auto count = layout.partitions(s, p.impulse.size());
            account(checked_mul(checked_mul(count, layout.stages[s].block + 1), 4));
        }
        const auto head = layout.head_taps(p.impulse.size());
        account(head);
        account(layout.input_ring);
        if (head)
            account(head - 1 + first);
        bool has_input = false, has_output = false;
        std::size_t input_delay = 0, output_delay = 0;
        for (const auto& r : p.inputs)
            if (r.gain != 0) {
                has_input = true;
                input_delay = std::max(input_delay, delay_at(c.input_delays, r.channel));
            }
        for (const auto& r : p.outputs)
            if (r.gain != 0) {
                has_output = true;
                output_delay = std::max(output_delay, delay_at(c.output_delays, r.channel));
            }
        if (has_input && has_output)
            result.tail_frames =
                std::max(result.tail_frames,
                         checked_add(p.impulse.size() - 1, checked_add(input_delay, output_delay)));
    }
    result.accounted_buffer_bytes = checked_mul(storage, sizeof(float));
    return result;
}
// PERF-49: the default layout, or, when its stages take the engine past the
// storage limit, the same with blocks of at most fitting_largest frames;
// what neither fits throws as validate() does with the default.
struct Fitted {
    detail::PartitionLayout sizes;
    DeclaredResources resources;
};
Fitted fit(const Configuration& c, std::size_t latency, std::size_t nonfinite_path = read_taps) {
    auto sizes = detail::partition_layout();
    try {
        return {sizes, validate(c, latency, sizes, nonfinite_path)};
    } catch (const std::length_error&) {
        if (sizes.largest <= detail::fitting_largest)
            throw;
        auto fallback = sizes;
        fallback.largest = detail::fitting_largest;
        try {
            return {fallback, validate(c, latency, fallback, nonfinite_path)};
        } catch (const std::length_error&) {
        }
        throw; // The default layout's error.
    }
}
detail::StageWorkProbe stage_work_probe = nullptr;
bool idle_disabled = false;
bool sharing_disabled = false;
} // namespace

void detail::probe_stage_work(StageWorkProbe p) noexcept {
    stage_work_probe = p;
}
void detail::disable_idle(bool disabled) noexcept {
    idle_disabled = disabled;
}
void detail::disable_filter_sharing(bool disabled) noexcept {
    sharing_disabled = disabled;
}

Configuration on_each_channel(const Configuration& c, std::size_t channels) {
    if (c.input_channels != 1 || c.output_channels != 1 || channels == 0)
        throw std::invalid_argument("only a filter with one input and one output plays on "
                                    "each channel");
    // IO-21: no larger than any Engine accepts, before allocating for it.
    if (channels > max_channel_count)
        throw std::invalid_argument("a filter plays on each of at most " +
                                    std::to_string(max_channel_count) + " channels");
    Configuration each;
    each.sample_rate = c.sample_rate;
    each.input_channels = each.output_channels = channels;
    each.input_delays.assign(channels, c.input_delays.empty() ? 0 : c.input_delays.front());
    each.output_delays.assign(channels, c.output_delays.empty() ? 0 : c.output_delays.front());
    each.paths.reserve(channels * c.paths.size());
    for (std::size_t channel = 0; channel < channels; ++channel)
        for (const auto& path : c.paths) {
            auto copy = path;
            for (auto& route : copy.inputs)
                route.channel = channel;
            for (auto& route : copy.outputs)
                route.channel = channel;
            each.paths.push_back(std::move(copy));
        }
    return each;
}

ConfigurationAnalysis analyze_configuration(const Configuration& c, std::size_t latency) {
    const auto fitted = fit(c, latency);
    const auto& resources = fitted.resources;
    const auto plan = active_plan(c, latency, fitted.sizes);
    ConfigurationAnalysis result;
    result.latency_frames = latency;
    result.tail_frames = resources.tail_frames;
    result.accounted_buffer_bytes = resources.accounted_buffer_bytes;
    const auto combined = detail::combined_routes(c);
    if (combined)
        (void)validate(*combined, latency, fitted.sizes);
    result.fft_frames = combined ? active_plan(*combined, latency, fitted.sizes).layout.fft_frames()
                                 : plan.layout.fft_frames();
    result.partitions_per_path.reserve(plan.taps.size());
    for (const auto taps : plan.taps) {
        std::size_t count = 0;
        for (std::size_t s = 0; s < plan.layout.stages.size(); ++s)
            count += plan.layout.partitions(s, taps);
        result.partitions_per_path.push_back(count);
    }
    return result;
}
std::size_t configuration_tail_frames(const Configuration& c, std::size_t latency) {
    return fit(c, latency).resources.tail_frames;
}
detail::ConfigurationSize detail::configuration_size(const Configuration& c,
                                                     std::size_t nonfinite_path) {
    // A path number beyond the filter's could only be a mistake: read the
    // taps then, so it costs a pass rather than the check.
    const auto found = fit(c, 0, nonfinite_path <= c.paths.size() ? nonfinite_path : read_taps);
    return {found.resources.tail_frames, found.resources.accounted_buffer_bytes};
}
void validate_configuration(const Configuration& c, std::size_t latency) {
    (void)fit(c, latency);
}
// Paths whose ordered input routes are identical (channel and gain bits) produce
// the same mixed signal, so they share its forward transforms and spectrum history.
bool same_mix(const std::vector<Route>& a, const std::vector<Route>& b) noexcept {
    return std::ranges::equal(a, b, [](const Route& x, const Route& y) {
        return x.channel == y.channel &&
               std::bit_cast<std::uint32_t>(x.gain) == std::bit_cast<std::uint32_t>(y.gain);
    });
}
// PERF-2: non-uniformly partitioned convolution (see partitions.hpp). Output is
// gathered in a ring per output channel: the direct sum adds to the frames
// being produced, and each stage adds its blocks' results ahead of time, so a
// frame leaves the ring complete. The output order of additions differs from
// the uniform engine's, which changes results by float rounding only.
//
// EDGE-11: once the input has been exactly silent (every sample zero, of
// either sign, or an empty span) for `idle_after` frames, every buffer that
// can reach the output holds only zeros: the delay lines, the mixed input and
// the direct sum's history, every stage's spectrum history (spectra of silent
// blocks; `valid` has reached each ring's size) and the output rings. Each
// further silent chunk then only advances `time` and writes +0, which is what
// processing it would produce: the rings start every frame at +0 and adding a
// zero of either sign to +0 gives +0. The spread work a stage had in progress
// is dropped; it would only have added zeros, and its next block starts from
// begin() at the same boundary, with the same `valid`, as without idling, so
// the schedule, and the order of every later addition, is unchanged. Those
// zeros could matter in one way: with subnormals flushed, sound after the
// silence can cancel in a ring frame to -0, which a dropped +0 would have
// made +0. Frames leave the ring as their value + 0.f, which turns -0 into +0
// and changes nothing else, so the sign of a zero never depends on dropped
// work. The output is therefore bit-identical to processing the silence,
// and differs from the engine before EDGE-11 only where that one gave -0 for
// a ring frame, now +0. `idle_after`
// is a structural bound (below), not the filter's mathematical tail, because
// the transforms' rounding leaves tiny values up to a block past the last
// tap. A filter with an infinite spectrum never idles: 0 x inf is NaN.
struct Engine::Impl {
    // Per stage, the spectra of one input mix's recent blocks.
    struct MixStage {
        std::size_t partitions = 0; // History ring: the longest member path's count.
        // Spectra written since construction or reset, at most the ring size.
        // The partitions beyond them would meet the silence before the first
        // block, so a path multiplies only the valid ones. The products skipped
        // are zeros, and the output sum discards the sign of a zero, so the
        // output is bit-identical to visiting every partition (PERF-5). That
        // assumes finite filter spectra: with an infinite one (a finite IR
        // whose transform overflows), 0 x inf would have made the first blocks
        // NaN; now the NaN comes when audio reaches that partition.
        std::size_t valid = 0;
        std::vector<float> history;
    };
    struct Mix {
        std::vector<Route> routes;
        std::size_t head = 0;      // Taps of the longest member's direct sum.
        std::vector<float> recent; // The mixed signal, input_ring frames.
        // The last head - 1 frames before the current chunk, then the chunk.
        std::vector<float> head_history;
        std::vector<MixStage> stages;
    };
    struct FilterStage {
        std::size_t partitions = 0;
        std::vector<float> spectra;
    };
    // PERF-35: the immutable part of a path, prepared once for every path
    // whose impulse holds the same bits up to its last nonzero tap, such as a
    // mono filter played on each channel (on_each_channel()). The spectra of
    // equal taps are equal, so sharing them changes no output bit; each path
    // keeps its own routes. Inverse sharing depends on the output plan.
    struct Filter {
        std::vector<float> head; // Taps summed directly.
        std::vector<FilterStage> stages;
    };
    struct Path {
        std::vector<Route> outputs;
        std::size_t mix;
        std::size_t filter; // Index into filters.
    };
    // PERF-89: only paths with partitions in this stage. The first path
    // starts the sum, the last transforms and routes it. Both for a single path.
    struct Contribution {
        std::size_t path;
        float scale = 1;
        bool first = true, last = true;
        bool shared() const noexcept {
            return scale != 1;
        }
    };
    struct Stage {
        std::vector<Contribution> terms;
        std::size_t block = 0, bins = 0, offset = 0;
        std::unique_ptr<detail::RealFft> fft;
        // The split sum (bins real, then bins imaginary). After its last
        // use, the same storage holds an early inverse until the original
        // boundary for adding it to the output rings.
        detail::AlignedFloats sum;
        std::vector<double> group;
        double merge_cost = 0;
        bool inverse_ready = false;

        double due(std::size_t step) const noexcept {
            return total * static_cast<double>(step) / static_cast<double>(boundaries);
        }
        // Cost weights in floating-point operations: a real transform of 2n
        // points is about 5 n log2(2n); a partition's complex multiply-add is
        // 8 per bin. They spread a block's work evenly over its slack.
        double transform_cost = 0, partition_cost = 0;
        // The block being computed, and how far the work has gone.
        bool whole = false, active = false;
        std::size_t job = 0, boundaries = 0, boundary = 0;
        std::size_t next_mix = 0, next_term = 0, next_partition = 0;
        double total = 0, done = 0;
    };
    std::size_t inputs, outputs, latency, tail, first, planned, ring_mask, recent_mask;
    std::uint64_t time = 0; // Frames processed since construction or reset, plus start.
    // PERF-55: where time starts, a multiple of the first block below the
    // largest (detail::EngineAccess::stagger_schedule); 0 unless staggered.
    std::uint64_t start = 0;
    // EDGE-11: exactly silent input frames since the last nonzero one (or
    // since construction or reset), counted in whole chunks, and how many
    // there must be before silent chunks are skipped.
    std::uint64_t silent_run = 0, idle_after = 0;
    std::vector<float> delayed;      // Delayed input for the current chunk, per channel.
    std::vector<float> output_rings; // outputs x output_ring.
    std::vector<float> direct;       // One path's direct sum for a chunk.
    std::vector<Delay> input_delays, output_delays;
    std::vector<Mix> mixes;
    std::vector<Filter> filters;
    std::vector<Path> paths;
    // PERF-51: declared before `stages` so the shared scratch outlives every
    // stage's RealFft (and any FFTW plan referencing these buffers).
    detail::FftScratch fft_scratch;
    std::vector<Stage> stages;
    // PERF-68: the stages below the largest, whole or spread, repeat their
    // work every `other_work.size()` boundaries (the second-largest block
    // over the first). other_work holds what they did at each position of
    // that cycle, in cost weights, and other_now what they did at the
    // current boundary. `recorded` counts boundaries since a reset or an
    // idle chunk; two cycles pass before the record is trusted, so every
    // stage has begun a block and recorded a whole one. `short_call` holds
    // whether the host's current call is at most one first block: only
    // then is each boundary a callback of its own, so a move that lowers
    // the busier boundary lowers the busier callback. In a longer call two
    // neighbouring boundaries can share one callback or straddle two, and
    // the schedule stays as it was.
    std::vector<double> other_work;
    double other_now = 0;
    std::size_t recorded = 0;
    bool short_call = false;
    const detail::Kernels& k = detail::kernels();
    bool look_ahead = true; // detail::EngineAccess::look_ahead, for comparisons.
    const detail::StageWorkProbe probe = stage_work_probe; // Tests only.
    Impl(const Configuration& c, std::size_t l, const DeclaredResources& v, FftOptions options,
         const detail::PartitionLayout& sizes)
        : inputs(c.input_channels), outputs(c.output_channels), latency(l), tail(v.tail_frames),
          first(sizes.first) {
        const auto plan = active_plan(c, l, sizes);
        const auto& layout = plan.layout;
        planned = layout.planned;
        ring_mask = layout.output_ring - 1;
        recent_mask = layout.input_ring - 1;
        delayed.assign(inputs * first, 0.f);
        output_rings.assign(outputs * layout.output_ring, 0.f);
        direct.assign(first, 0.f);
        input_delays.reserve(inputs);
        output_delays.reserve(outputs);
        for (std::size_t i = 0; i < inputs; ++i)
            input_delays.emplace_back(delay_at(c.input_delays, i));
        for (std::size_t i = 0; i < outputs; ++i)
            output_delays.emplace_back(delay_at(c.output_delays, i) + layout.extra);
        if (const auto max_fft = layout.fft_frames())
            fft_scratch = detail::FftScratch(max_fft);
        stages.reserve(layout.stages.size());
        for (const auto& s : layout.stages) {
            // Member by member, so each allocation is owned as soon as it is made.
            auto& stage = stages.emplace_back();
            const auto n = static_cast<double>(s.block);
            stage.block = s.block;
            stage.bins = s.block + 1;
            stage.offset = s.offset;
            stage.whole = s.whole;
            stage.transform_cost = 5.0 * n * std::log2(2.0 * n);
            stage.partition_cost = 8.0 * static_cast<double>(stage.bins);
            stage.sum = detail::AlignedFloats(2 * stage.bins);
            stage.fft = std::make_unique<detail::RealFft>(2 * s.block, options, &fft_scratch);
            stage.fft->allow_permuted_bins();
        }
        if (stages.size() > 1)
            other_work.assign(stages[stages.size() - 2].block / first, 0.0);
        paths.reserve(c.paths.size());
        bool finite = true; // Every filter spectrum (EDGE-11).
        std::vector<FilterKey> prepared;
        for (std::size_t i = 0; i < c.paths.size(); ++i) {
            const auto& source = c.paths[i];
            std::size_t m = 0;
            while (m < mixes.size() && !same_mix(mixes[m].routes, source.inputs))
                ++m;
            if (m == mixes.size()) {
                mixes.push_back({source.inputs, 0, {}, {}, {}});
                mixes.back().stages.resize(stages.size());
            }
            auto& mix = mixes[m];
            const auto taps = plan.taps[i];
            const auto f = sharing_disabled
                               ? filters.size()
                               : filter_index(prepared, std::span(source.impulse).first(taps));
            if (f == filters.size()) {
                finite =
                    prepare_filter(filters.emplace_back(), source.impulse, taps, layout) && finite;
            }
            const auto& filter = filters[f];
            mix.head = std::max(mix.head, filter.head.size());
            for (std::size_t s = 0; s < stages.size(); ++s)
                mix.stages[s].partitions =
                    std::max(mix.stages[s].partitions, filter.stages[s].partitions);
            paths.push_back({source.outputs, m, f});
        }
        for (std::size_t s = 0; s < stages.size(); ++s)
            plan_outputs(stages[s], s);
        for (auto& mix : mixes) {
            mix.recent.assign(layout.input_ring, 0.f);
            if (mix.head)
                mix.head_history.assign(mix.head - 1 + first, 0.f);
            for (std::size_t s = 0; s < stages.size(); ++s)
                mix.stages[s].history.assign(mix.stages[s].partitions * 2 * stages[s].bins, 0.f);
        }
        idle_after = finite && !idle_disabled ? quiet_frames(c, layout)
                                              : std::numeric_limits<std::uint64_t>::max();
    }
    // Group by speaker, even for an input-major matrix. Keep all
    // contributions to a speaker separate if any is scaled or feeds
    // several outputs: rounding a partial sum to float before it meets
    // the other routes can lose quiet signals through cancellation.
    void plan_outputs(Stage& stage, std::size_t s) const {
        // Admission (including the host bank limit) reserves one input
        // history per path. A double spectrum fits in two float spectra
        // saved by sharing histories. Otherwise keep the ordinary plan.
        std::size_t reserved = 0, used_history = 0;
        std::vector<bool> plain(outputs, true);
        for (const auto& path : paths) {
            const auto count = filters[path.filter].stages[s].partitions;
            reserved += count;
            if (count && (path.outputs.size() != 1 || path.outputs.front().gain != 1.f))
                for (const auto& route : path.outputs)
                    plain[route.channel] = false;
        }
        for (const auto& mix : mixes)
            used_history += mix.stages[s].partitions;
        static_assert(sizeof(double) == 2 * sizeof(float));
        const bool room = reserved >= used_history + 2;
        stage.terms.reserve(paths.size());
        std::vector<std::vector<std::size_t>> groups(room ? outputs : 0);
        for (std::size_t i = 0; i < paths.size(); ++i) {
            const auto& path = paths[i];
            if (!filters[path.filter].stages[s].partitions)
                continue;
            const auto channel = path.outputs.front().channel;
            if (room && plain[channel])
                groups[channel].push_back(i);
            else
                stage.terms.push_back({i});
        }
        // The groups are disjoint from each other and every ungrouped
        // output. Within a group the paths stay in configuration order.
        for (const auto& group : groups) {
            if (group.size() > 1 && stage.group.empty()) {
                stage.group.resize(2 * stage.bins);
                // Per bin: one addition for each path after the first
                // and one scaling of the sum, spread over the group.
                stage.merge_cost = 2.0 * static_cast<double>(stage.bins);
            }
            const auto scale = static_cast<float>(std::bit_ceil(group.size()));
            for (const auto i : group)
                stage.terms.push_back({i, scale, i == group.front(), i == group.back()});
        }
    }
    // PERF-78: sort only the keys. Each borrows the active taps from the
    // configuration during preparation and remembers the first-use index.
    // Stop at equality so a shared impulse needs no second full comparison.
    struct FilterKey {
        std::span<const float> taps;
        std::size_t index;
    };
    static std::size_t filter_index(std::vector<FilterKey>& keys, std::span<const float> taps) {
        auto first = keys.begin(), last = keys.end();
        while (first != last) {
            const auto mid = first + (last - first) / 2;
            const auto other = mid->taps;
            auto order = other.size() <=> taps.size();
            if (std::is_eq(order) && !taps.empty())
                order = std::memcmp(other.data(), taps.data(), taps.size_bytes()) <=> 0;
            if (std::is_eq(order))
                return mid->index;
            if (std::is_lt(order))
                first = mid + 1;
            else
                last = mid;
        }
        return keys.insert(first, {taps, keys.size()})->index;
    }
    // The taps summed directly and each stage's partition spectra; false if
    // any spectrum is not finite.
    bool prepare_filter(Filter& filter, const std::vector<float>& impulse, std::size_t taps,
                        const detail::Partitioning& layout) {
        const auto head = layout.head_taps(taps);
        filter.head.assign(impulse.begin(), impulse.begin() + static_cast<std::ptrdiff_t>(head));
        filter.stages.resize(stages.size());
        bool finite = true;
        for (std::size_t s = 0; s < stages.size(); ++s) {
            auto& stage = stages[s];
            auto& own = filter.stages[s];
            own.partitions = layout.partitions(s, taps);
            own.spectra.assign(own.partitions * 2 * stage.bins, 0.f);
            float* time_data = stage.fft->time();
            const float normalization = 1.0f / static_cast<float>(2 * stage.block);
            for (std::size_t p = 0; p < own.partitions; ++p) {
                std::fill_n(time_data, 2 * stage.block, 0.f);
                // Output time offset + p * block + i carries tap (that - latency).
                const auto from = stage.offset + p * stage.block - layout.planned;
                const auto count = std::min(stage.block, taps - from);
                std::copy_n(impulse.data() + from, count, time_data);
                float* spectrum = own.spectra.data() + p * 2 * stage.bins;
                stage.fft->forward_split(spectrum, normalization); // PERF-8.
                finite = finite &&
                         std::all_of(spectrum, spectrum + 2 * stage.bins, detail::finite_sample);
            }
        }
        return finite;
    }
    // EDGE-11: silent input frames after which every buffer that can reach
    // the output holds only zeros. Delayed input frame t of a stage's block
    // j = t / B reaches the blocks computed for jobs j to j + P - 1 (P the
    // longest filter's partitions), whose results land at most offset + 2B
    // frames after their job's block and are complete by (j + 2) B; so all
    // its effects are in the rings by t + offset + (P + 2) B, and its
    // spectrum has left the P-slot history by then too. The direct sum's
    // reach is start + first, the mixed input ring's input_ring and the
    // direct sum's history head + first. Input delays come before all this
    // and output delays (with any latency beyond the planned one) after it;
    // one first block more covers the chunked count of silent frames.
    std::uint64_t quiet_frames(const Configuration& c,
                               const detail::Partitioning& layout) const noexcept {
        std::uint64_t reach =
            std::max<std::uint64_t>({layout.input_ring, layout.head + first, layout.start + first});
        for (const auto& stage : layout.stages)
            reach =
                std::max<std::uint64_t>(reach, stage.offset + (stage.partitions + 2) * stage.block);
        const auto longest = [](const std::vector<std::size_t>& delays) {
            return delays.empty() ? std::size_t(0) : *std::ranges::max_element(delays);
        };
        return longest(c.input_delays) + 1 + reach + longest(c.output_delays) + layout.extra + 1 +
               first;
    }

    // Unit work of a stage's block `job`: the forward transform of one mix,
    // a run of partitions' multiply-adds for one path (the kernel's
    // accumulate), a path's addition to the group, or one group's inverse
    // transform and its addition to the output rings.
    void forward(Stage& stage, std::size_t s, Mix& mix, std::size_t job) noexcept {
        auto& own = mix.stages[s];
        float* data = stage.fft->time();
        const auto n = stage.block;
        const auto from = static_cast<std::size_t>(job * n) & recent_mask;
        const auto first_part = std::min(n, mix.recent.size() - from);
        std::copy_n(mix.recent.data() + from, first_part, data);
        std::copy_n(mix.recent.data(), n - first_part, data + first_part);
        std::fill_n(data + n, n, 0.f);
        // PERF-8: straight into the history's split form.
        stage.fft->forward_split(own.history.data() + (job % own.partitions) * 2 * stage.bins, 1.f);
        if (own.valid < own.partitions)
            ++own.valid;
    }
    // begin() and look-ahead may precede the input's forward transform.
    // Its new block will be in history when this path runs.
    std::size_t used(std::size_t s, const Path& path) const noexcept {
        const auto& own = mixes[path.mix].stages[s];
        const auto pending = path.mix >= stages[s].next_mix ? 1U : 0U;
        return std::min(filters[path.filter].stages[s].partitions, own.valid + pending);
    }
    void add_output(const Path& path, std::size_t at, std::span<const float> data,
                    double scale = 1) noexcept {
        const std::size_t ring = ring_mask + 1;
        for (const auto& route : path.outputs) {
            float* out = output_rings.data() + route.channel * ring;
            std::size_t i = 0;
            while (i < data.size()) {
                const auto position = (at + i) & ring_mask;
                const auto count = std::min(data.size() - i, ring - position);
                if (scale == 1) {
                    for (std::size_t j = 0; j < count; ++j)
                        out[position + j] += data[i + j] * route.gain;
                } else {
                    // Only unity routes share. Restore the group's scale in
                    // double: its contribution alone may exceed float range
                    // even though the result in the ring fits.
                    for (std::size_t j = 0; j < count; ++j)
                        out[position + j] =
                            static_cast<float>(out[position + j] + data[i + j] * scale);
                }
                i += count;
            }
        }
    }
    // Start a stage's block `job`, to be done over `boundaries` boundaries of
    // the first size: one for a block computed whole (the first size, or one
    // no larger than the latency without slack to spread it), which then
    // completes at its first advance().
    void begin(Stage& stage, std::size_t s, std::size_t job, std::size_t boundaries) noexcept {
        stage.active = true;
        stage.inverse_ready = false;
        stage.job = job;
        stage.boundaries = boundaries;
        stage.boundary = 0;
        stage.next_mix = stage.next_term = stage.next_partition = 0;
        stage.done = 0;
        stage.total = 0;
        for (const auto& mix : mixes)
            if (mix.stages[s].partitions)
                stage.total += stage.transform_cost;
        for (const auto& term : stage.terms) {
            const auto& path = paths[term.path];
            const auto count = used(s, path);
            stage.total += static_cast<double>(count) * stage.partition_cost;
            if (term.shared())
                stage.total += stage.merge_cost;
            if (term.last)
                stage.total += stage.transform_cost;
        }
    }
    // PERF-68: the work advance() would do on the next boundary, in cost
    // weights, if nothing were moved: the units that fit its share, in
    // order, as advance() decides them. Only a prediction, so a rounding
    // difference changes which boundary does a unit, never the output.
    double next_share(const Stage& stage, std::size_t s) const noexcept {
        const bool last = stage.boundary + 1 == stage.boundaries;
        const double target = stage.due(stage.boundary + 1);
        double done = stage.done;
        const auto take = [&](double cost, std::size_t units) {
            const auto room = target - done;
            const auto fit = last || units == 0 ? units
                             : room < cost ? std::size_t{0}
                                           : std::min(units, static_cast<std::size_t>(room / cost));
            done += cost * static_cast<double>(fit);
            return fit == units;
        };
        for (auto m = stage.next_mix; m < mixes.size(); ++m)
            if (mixes[m].stages[s].partitions && !take(stage.transform_cost, 1))
                return done - stage.done;
        for (auto p = stage.next_term; p < stage.terms.size(); ++p) {
            const auto& term = stage.terms[p];
            const auto count = used(s, paths[term.path]);
            const auto from = p == stage.next_term ? stage.next_partition : 0;
            if (!take(stage.partition_cost, count - std::min(count, from)))
                return done - stage.done;
            if (term.shared() && from <= count && !take(stage.merge_cost, 1))
                return done - stage.done;
            // No inverse is saved here: a move needs done == before, and an
            // early inverse leaves done past the target until the next job.
            if (term.last && !take(stage.transform_cost, 1))
                return done - stage.done;
        }
        return done - stage.done;
    }
    // PERF-68: do one of the largest stage's transforms, due on the next
    // boundary, on this one instead, when that lowers the larger of the two
    // boundaries' work, so no boundary's work rises above the larger of the
    // pair's. Every other stage has already done its share of this boundary
    // (the largest stage comes last); their share of the next is the one
    // recorded a cycle ago. The largest stage has done nothing yet here.
    bool early_transform(const Stage& stage, std::size_t s, double before) const noexcept {
        if (s + 1 != stages.size() || s == 0 || stage.done != before || !look_ahead ||
            !short_call || recorded < 2 * other_work.size())
            return false;
        // Only a unit due on the next boundary may move. On the last one
        // all the rest is due, so rounding in due() must not refuse it.
        if (stage.boundary + 1 != stage.boundaries &&
            stage.done + stage.transform_cost > stage.due(stage.boundary + 1))
            return false;
        const auto next = static_cast<std::size_t>((time / first + 1) % other_work.size());
        return other_now + stage.transform_cost < other_work[next] + next_share(stage, s);
    }
    // Sum completed paths in double, keeping quiet bins through
    // cancellation. Divide by a power of two at least as large as the
    // group so the float inverse gets at most the mean absolute level.
    static void merge(Stage& stage, const Contribution& term) noexcept {
        auto* const bins = stage.sum.data();
        auto& group = stage.group;
        if (term.first) {
            std::copy_n(bins, group.size(), group.begin());
        } else if (term.last) {
            const double factor = 1.0 / term.scale;
            for (std::size_t i = 0; i < group.size(); ++i)
                bins[i] = static_cast<float>((group[i] + bins[i]) * factor);
        } else {
            for (std::size_t i = 0; i < group.size(); ++i)
                group[i] += bins[i];
        }
    }
    // One boundary's share. An early transform puts done ahead of the
    // target so no other unit can run on this stage until the next call.
    void advance(Stage& stage, std::size_t s) noexcept {
        const auto before = stage.done;
        ++stage.boundary;
        const bool last = stage.boundary == stage.boundaries;
        const double target = stage.due(stage.boundary);
        const auto fits = [&](double cost) { return last || stage.done + cost <= target; };
        while (stage.next_mix < mixes.size()) {
            auto& mix = mixes[stage.next_mix];
            if (mix.stages[s].partitions) {
                if (!fits(stage.transform_cost) && !early_transform(stage, s, before))
                    return;
                forward(stage, s, mix, stage.job);
                stage.done += stage.transform_cost;
            }
            ++stage.next_mix;
        }
        while (stage.next_term < stage.terms.size()) {
            const auto& term = stage.terms[stage.next_term];
            const auto& path = paths[term.path];
            const auto count = used(s, path);
            float* const re = stage.sum.data();
            float* const im = re + stage.bins;
            if (stage.next_partition < count) {
                // The partitions that fit, decided one at a time as for the
                // other units, then summed by one kernel call (PERF-60).
                auto to = stage.next_partition;
                while (to < count && fits(stage.partition_cost)) {
                    stage.done += stage.partition_cost;
                    ++to;
                }
                if (to == stage.next_partition)
                    return;
                const auto& own = mixes[path.mix].stages[s];
                k.accumulate(re, im, own.history.data(), stage.job % own.partitions, own.partitions,
                             filters[path.filter].stages[s].spectra.data(), stage.next_partition,
                             to, stage.bins);
                stage.next_partition = to;
                continue;
            }
            if (term.shared() && stage.next_partition == count) {
                if (!fits(stage.merge_cost))
                    return;
                merge(stage, term);
                stage.done += stage.merge_cost;
                ++stage.next_partition; // A deferred inverse must not merge twice.
            }
            if (term.last) {
                const auto at = stage.job * stage.block + stage.offset;
                if (!stage.inverse_ready) {
                    const bool early = !fits(stage.transform_cost);
                    if (early && !early_transform(stage, s, before))
                        return;
                    // Smaller stages reuse time() before the next boundary.
                    // Write an early inverse straight over its spent sum.
                    stage.fft->inverse_split(re, im, early ? re : stage.fft->time());
                    stage.done += stage.transform_cost;
                    if (early) {
                        stage.inverse_ready = true;
                        return;
                    }
                }
                add_output(path, at,
                           {stage.inverse_ready ? re : stage.fft->time(), 2 * stage.block},
                           term.scale);
                stage.inverse_ready = false;
            }
            ++stage.next_term;
            stage.next_partition = 0;
        }
        stage.active = false;
    }
    void boundary() noexcept {
        const auto largest = stages.size() - 1;
        double other = 0;
        for (std::size_t s = 0; s < stages.size(); ++s) {
            auto& stage = stages[s];
            if (time % stage.block)
                continue;
            const auto job = static_cast<std::size_t>(time / stage.block - 1);
            if (!stage.whole) {
                begin(stage, s, job, stage.block / first);
                continue;
            }
            // Whole blocks are done here, before any spread block's share, in
            // the order the output rings have always been added to.
            begin(stage, s, job, 1);
            advance(stage, s);
            if (s != largest)
                other += stage.done;
            if (probe)
                probe({s, stage.block, job, 1, 1, true, stage.done, stage.total,
                       std::max(stage.transform_cost, stage.partition_cost)});
        }
        for (std::size_t s = 0; s < stages.size(); ++s) {
            auto& stage = stages[s];
            if (!stage.active)
                continue;
            const auto before = stage.done;
            if (s == largest)
                other_now = other;
            advance(stage, s);
            if (s != largest)
                other += stage.done - before;
            if (probe)
                probe({s, stage.block, stage.job, stage.boundary, stage.boundaries, false,
                       stage.done - before, stage.total,
                       std::max(stage.transform_cost, stage.partition_cost)});
        }
        if (!other_work.empty()) {
            other_work[static_cast<std::size_t>((time / first) % other_work.size())] = other;
            if (recorded < 2 * other_work.size())
                ++recorded;
        }
    }
    // PERF-7: where the frames come from and go to: interleaved spans
    // (Engine::process) or one buffer for each channel
    // (detail::EngineAccess::process_checked). Empty input, and a null input channel, is
    // silence. Each channel's delay is its own, so reading a channel at a
    // time is the same as reading a frame at a time.
    struct Interleaved {
        std::span<const float> input;
        std::span<float> output;
        std::size_t inputs, outputs;
        float in(std::size_t c, std::size_t t) const noexcept {
            return input.empty() ? 0.f : input[t * inputs + c];
        }
        float& out(std::size_t c, std::size_t t) const noexcept {
            return output[t * outputs + c];
        }
        // EDGE-11: stops at the first nonzero sample, so music costs little.
        bool silent(std::size_t at, std::size_t count) const noexcept {
            return input.empty() ||
                   std::all_of(input.begin() + static_cast<std::ptrdiff_t>(at * inputs),
                               input.begin() + static_cast<std::ptrdiff_t>((at + count) * inputs),
                               [](float v) { return v == 0; });
        }
        void zero(std::size_t at, std::size_t count) const noexcept {
            std::fill_n(output.begin() + static_cast<std::ptrdiff_t>(at * outputs), count * outputs,
                        0.f);
        }
    };
    struct Planar {
        std::span<const float* const> input;
        std::span<float* const> output;
        float in(std::size_t c, std::size_t t) const noexcept {
            return input.empty() || !input[c] ? 0.f : input[c][t];
        }
        float& out(std::size_t c, std::size_t t) const noexcept {
            return output[c][t];
        }
        bool silent(std::size_t at, std::size_t count) const noexcept {
            return std::ranges::all_of(input, [&](const float* channel) {
                return !channel || std::all_of(channel + at, channel + at + count,
                                               [](float v) { return v == 0; });
            });
        }
        void zero(std::size_t at, std::size_t count) const noexcept {
            for (auto* channel : output)
                std::fill_n(channel + at, count, 0.f);
        }
    };
    // Frames up to the next boundary of the first block size.
    template <class IO> void chunk(const IO& io, std::size_t at, std::size_t frames) noexcept {
        for (std::size_t c = 0; c < inputs; ++c) {
            auto& delay = input_delays[c];
            float* dest = delayed.data() + c * first;
            if (delay.active()) {
                for (std::size_t t = 0; t < frames; ++t)
                    dest[t] = delay.push(io.in(c, at + t));
            } else {
                for (std::size_t t = 0; t < frames; ++t)
                    dest[t] = io.in(c, at + t);
            }
        }
        const auto from = static_cast<std::size_t>(time) & recent_mask;
        for (auto& mix : mixes) {
            float* x = mix.recent.data() + from;
            std::fill_n(x, frames, 0.f);
            for (const auto& route : mix.routes)
                for (std::size_t t = 0; t < frames; ++t)
                    x[t] += delayed[route.channel * first + t] * route.gain;
            if (mix.head)
                std::copy_n(x, frames, mix.head_history.data() + mix.head - 1);
        }
        const std::size_t ring = ring_mask + 1;
        const auto position = static_cast<std::size_t>(time) & ring_mask;
        for (const auto& path : paths) {
            const auto& head = filters[path.filter].head;
            const auto taps = head.size();
            if (!taps)
                continue;
            const auto& mix = mixes[path.mix];
            k.direct(direct.data(), mix.head_history.data() + mix.head - 1, head.data(), taps,
                     frames);
            // Tap k plays at output time k + planned (planned < first here).
            const auto tap_start = static_cast<std::size_t>(time + planned) & ring_mask;
            const auto before_wrap = std::min(frames, ring - tap_start);
            for (const auto& route : path.outputs) {
                float* out = output_rings.data() + route.channel * ring;
                for (std::size_t t = 0; t < before_wrap; ++t)
                    out[tap_start + t] += direct[t] * route.gain;
                for (std::size_t t = before_wrap; t < frames; ++t)
                    out[tap_start + t - ring] += direct[t] * route.gain;
            }
        }
        for (auto& mix : mixes)
            if (mix.head > 1)
                std::copy(mix.head_history.begin() + static_cast<std::ptrdiff_t>(frames),
                          mix.head_history.begin() +
                              static_cast<std::ptrdiff_t>(frames + mix.head - 1),
                          mix.head_history.begin());
        for (std::size_t c = 0; c < outputs; ++c) {
            float* out = output_rings.data() + c * ring + position;
            // + 0.f makes a -0 +0 (EDGE-11, the comment above Impl).
            auto& delay = output_delays[c];
            if (delay.active()) {
                for (std::size_t t = 0; t < frames; ++t)
                    io.out(c, at + t) = delay.push(out[t] + 0.f);
            } else {
                for (std::size_t t = 0; t < frames; ++t)
                    io.out(c, at + t) = out[t] + 0.f;
            }
            std::fill_n(out, frames, 0.f);
        }
        time += frames;
        if (time % first == 0)
            boundary();
    }
    // EDGE-11: a silent chunk once everything that reaches the output is
    // zero: the same output as chunk(), without the work.
    template <class IO> void idle(const IO& io, std::size_t at, std::size_t frames) noexcept {
        io.zero(at, frames);
        for (auto& s : stages)
            s.active = false;
        recorded = 0;
        time += frames;
    }
    // Every frame, a chunk at a time, after the caller's checks.
    template <class IO> void run(const IO& io, std::size_t frames) noexcept {
        short_call = frames <= first;
        for (std::size_t done = 0; done < frames;) {
            const auto count =
                std::min(frames - done, first - static_cast<std::size_t>(time % first));
            const bool silent = io.silent(done, count);
            if (silent && silent_run >= idle_after) {
                idle(io, done, count);
            } else {
                chunk(io, done, count);
                silent_run = silent ? silent_run + count : 0;
            }
            done += count;
        }
    }
    void reset() noexcept {
        time = start;
        silent_run = 0;
        std::ranges::fill(output_rings, 0.f);
        for (auto& d : input_delays)
            d.reset();
        for (auto& d : output_delays)
            d.reset();
        // Invalidating the history instead of clearing it keeps the cost of a
        // reset independent of the filter length.
        for (auto& m : mixes) {
            std::ranges::fill(m.recent, 0.f);
            std::ranges::fill(m.head_history, 0.f);
            for (auto& s : m.stages)
                s.valid = 0;
        }
        for (auto& s : stages)
            s.active = false;
        recorded = 0;
    }
};
void tune_fft(std::size_t b, FftPlanning planning) {
    tune_fft(b, FftOptions{planning, false, 0});
}
void tune_fft(std::size_t b, FftOptions options) {
    if (b > max_block_frames)
        throw std::invalid_argument("FFT block size must be between 0 and " +
                                    std::to_string(max_block_frames));
    if (options.planning == FftPlanning::estimate || options.wisdom_only)
        throw std::invalid_argument(
            "FFT tuning requires measure, patient or exhaustive planning, without wisdom-only");
    // The engine's transforms are those of its stages, the same for every
    // latency (PERF-2): plan each size a long filter would use.
    const auto& layout = detail::partition_layout();
    for (std::size_t n = layout.first;; n = std::min(n * layout.growth, layout.largest)) {
        detail::RealFft fft(2 * n, options);
        if (n == layout.largest)
            break;
    }
    // PERF-49: and the largest block of a filter built with the stages that
    // fit (fit() above), which the default steps pass over.
    if (layout.largest > detail::fitting_largest)
        detail::RealFft fft(2 * detail::fitting_largest, options);
}
namespace detail {
void force_storage_limit(std::size_t floats) noexcept {
    forced_storage_limit = floats;
}
void count_validated_taps(std::size_t* count) noexcept {
    validated_taps = count;
}
std::size_t offline_latency(const Configuration& c) {
    constexpr std::size_t faster = 16384;
    std::size_t longest = 0;
    for (const auto& path : c.paths)
        longest = std::max(longest, active_taps(path.impulse));
    if (longest <= partition_layout().first)
        return 0;
    try {
        validate_configuration(c, faster);
        return faster;
    } catch (const std::length_error&) {
        return 0;
    }
}
} // namespace detail
// PERF-15: preparation flushes subnormals too. A long filter's decaying tail
// has subnormal samples and spectra, and transforming them without flushing
// made a 30 s filter's preparation about three times slower.
Engine::Engine(const Configuration& c, std::size_t b, FftOptions options)
    : impl_([&] {
          const detail::ScopedFlushDenormals flush;
          const auto fitted = fit(c, b);
          detail::check_fft_options(options);
          const auto combined = detail::combined_routes(c);
          if (combined)
              (void)validate(*combined, b, fitted.sizes);
          return std::make_unique<Impl>(combined ? *combined : c, b, fitted.resources, options,
                                        fitted.sizes);
      }()) {}
void detail::EngineAccess::look_ahead(Engine& e, bool on) noexcept {
    if (e.impl_)
        e.impl_->look_ahead = on;
}
// The units begin() counts, over one of the largest blocks, and the direct sum.
// In whole numbers, so that every machine and compiler gives the same.
std::size_t detail::EngineAccess::work_per_frame(const Engine& e, Work kind) noexcept {
    if (!e.impl_)
        return 0;
    const auto& s = *e.impl_;
    const std::uint64_t period = s.stages.empty() ? 1 : s.stages.back().block;
    std::uint64_t work = 0;
    for (const auto& path : s.paths)
        work += period * 2 * s.filters[path.filter].head.size();
    for (std::size_t i = 0; i < s.stages.size(); ++i) {
        const std::uint64_t n = s.stages[i].block;
        const std::uint64_t transform = 5 * n * static_cast<std::uint64_t>(std::bit_width(n));
        std::uint64_t block = 0;
        for (const auto& mix : s.mixes)
            block += mix.stages[i].partitions ? transform : 0;
        for (const auto& term : s.stages[i].terms) {
            const auto& path = s.paths[term.path];
            const std::uint64_t count = s.filters[path.filter].stages[i].partitions;
            block += count * 8 * (n + 1);
            if (term.last || kind == Work::replay_budget)
                block += transform;
            if (term.shared() && kind == Work::scheduled)
                block += 2 * (n + 1);
        }
        work += period / n * block;
    }
    return static_cast<std::size_t>((work + period - 1) / period);
}
// PERF-55: starting at frame `start` of the schedule is the same as having
// processed `start` frames of silence after a reset, with the work on them
// skipped: the history holds no spectra of them (PERF-5), the rings and
// delays hold zeros, and every later block covers the same input frames
// relative to the reset as the silence would have shifted it to. So output
// stays aligned to input, and matches an unstaggered engine fed `start`
// zeros first: bit for bit with one path, and to float rounding with
// several, because that engine's valid history counts the silent blocks'
// spectra and spreads each block's work by that count, so a path's inverse
// transform can fall on another boundary and the additions to the output
// change order. Against an engine fed no silence, block boundaries fall at
// other input frames, which also changes output by float rounding. The offset is
// the fractional part of instance x (golden ratio - 1), which spreads any
// run of consecutive numbers evenly, in steps of the first block, over the
// largest block the engine uses: the one whose last boundary carries the
// most work (docs/develop/fft-measurements.md, "Staggered instances").
std::size_t detail::EngineAccess::stagger_schedule(Engine& e, std::uint64_t instance) noexcept {
    if (!e.impl_)
        return 0;
    auto& s = *e.impl_;
    const auto period = s.stages.empty() ? s.first : s.stages.back().block;
    const auto slots = period / s.first;
    // 0x9e3779b97f4a7c15 is 2^64 x (golden ratio - 1), rounded.
    const auto fraction = instance * 0x9e3779b97f4a7c15ULL;
    // The top 32 bits times the slot count (at most max_block_frames / 64)
    // fits in 64 bits without a 128-bit type, which MSVC lacks.
    const auto slot = ((fraction >> 32) * slots) >> 32;
    s.start = slot * s.first;
    s.reset();
    return static_cast<std::size_t>(s.start);
}
Engine::~Engine() = default;
Engine::Engine(Engine&&) noexcept = default;
Engine& Engine::operator=(Engine&&) noexcept = default;
std::size_t Engine::input_channels() const noexcept {
    return impl_ ? impl_->inputs : 0;
}
std::size_t Engine::output_channels() const noexcept {
    return impl_ ? impl_->outputs : 0;
}
std::size_t Engine::latency_frames() const noexcept {
    return impl_ ? impl_->latency : 0;
}
std::size_t Engine::tail_frames() const noexcept {
    return impl_ ? impl_->tail : 0;
}
void Engine::reset() noexcept {
    if (impl_)
        impl_->reset();
}
void Engine::process(std::span<const float> input, std::span<float> output, std::size_t frames) {
    // PERF-15: subnormals flushed to zero while processing, the caller's mode
    // restored on return or exception.
    const detail::ScopedFlushDenormals flush;
    if (!impl_)
        throw std::invalid_argument("cannot process moved-from engine");
    auto& s = *impl_;
    const auto in_samples = checked_mul(frames, s.inputs),
               out_samples = checked_mul(frames, s.outputs);
    if ((!input.empty() && input.size() < in_samples) || output.size() < out_samples)
        throw std::invalid_argument("processing span is too small");
    if (frames == 0)
        return;
    if (!input.empty()) {
        const auto in_bytes = checked_mul(in_samples, sizeof(float)),
                   out_bytes = checked_mul(out_samples, sizeof(float));
        const auto in_start = reinterpret_cast<std::uintptr_t>(input.data()),
                   out_start = reinterpret_cast<std::uintptr_t>(output.data());
        // Subtraction avoids overflowing end addresses and is defined across allocations.
        const bool overlap = in_start <= out_start ? out_start - in_start < in_bytes
                                                   : in_start - out_start < out_bytes;
        if (overlap)
            throw std::invalid_argument("processing input and output overlap");
        if (!std::ranges::all_of(input.first(in_samples), detail::finite_sample))
            throw std::invalid_argument("input contains nonfinite samples");
    }
    s.run(Impl::Interleaved{input, output, s.inputs, s.outputs}, frames);
}
// PERF-7: the caller (HostProcessor) has checked what Engine::process checks,
// so this only runs the chunks, and the input stays in the caller's buffers.
void detail::EngineAccess::process_checked(Engine& e, std::span<const float* const> input,
                                           std::span<float* const> output,
                                           std::size_t frames) noexcept {
    const detail::ScopedFlushDenormals flush;
    e.impl_->run(Engine::Impl::Planar{input, output}, frames);
}
} // namespace convolver
