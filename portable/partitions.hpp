// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstddef>
#include <vector>

namespace convolver {
struct Configuration;
}
namespace convolver::detail {
// PERF-2: how the engine divides a filter. The first taps, up to the first
// block's output time, are summed directly, which gives zero latency. The
// rest is covered by stages of uniform blocks that grow by `growth` from
// `first` to `largest` frames; each stage is a uniformly partitioned
// overlap-add convolution whose output starts at `offset` frames after its
// input block. Blocks of `first` frames are computed whole when they
// complete; larger blocks' work is spread over the callbacks of the following
// block period, which the layout leaves as slack (an offset of at least twice
// the block). With a latency of `first` or more, a block no larger than the
// latency may also be computed whole, as the uniform engine did before PERF-2,
// where its offset leaves too little slack to spread it (an offset from one to
// two blocks): otherwise those taps would need more, smaller blocks. Measured
// on 7 and 8 November 2026; the largest block raised from 8,192 to 16,384
// frames on 2 December 2026 (PERF-49): docs/develop/fft-measurements.md.
struct PartitionLayout {
    std::size_t first = 64, largest = 16384, growth = 4;
};
// PERF-49: the largest block before 2 December 2026. A filter whose larger
// stages would take the engine past its storage limit is built with blocks
// of at most this many frames when they fit, so every filter that loaded
// before still loads (found by jrp's review: an 8x8 matrix of 1,035,000
// taps per path). Inspection, validation and construction choose alike.
inline constexpr std::size_t fitting_largest = 8192;
const PartitionLayout& partition_layout() noexcept;
// Tests only: smaller blocks, so short filters exercise every stage and
// boundary. Powers of two, first <= largest, growth 2 or 4; nullptr restores
// the default. Not thread-safe: call before constructing engines.
void force_partition_layout(const PartitionLayout* layout) noexcept;

struct Stage {
    std::size_t block = 0, offset = 0, partitions = 0;
    bool whole = false; // Computed when a block completes, not spread.
};
struct Partitioning {
    // The latency the stages use, at most twice the largest block; any more
    // is a plain delay on the outputs (`extra`), since a later start saves
    // nothing beyond it and would only enlarge the output buffers.
    std::size_t planned = 0, extra = 0;
    std::size_t start = 0;       // Output time of the first stage.
    std::size_t head = 0;        // Directly summed taps of the longest filter.
    std::size_t output_ring = 0; // Frames buffered per output, a power of two.
    std::size_t input_ring = 0;  // Mixed input frames kept per input mix.
    std::vector<Stage> stages;
    // Stages are ordered by increasing block size.
    std::size_t fft_frames() const noexcept {
        return stages.empty() ? 0 : 2 * stages.back().block;
    }
    // Partitions of stage s that a filter of `taps` taps uses.
    std::size_t partitions(std::size_t s, std::size_t taps) const noexcept;
    std::size_t head_taps(std::size_t taps) const noexcept;
};
Partitioning partition(std::size_t longest_taps, std::size_t latency,
                       const PartitionLayout& = partition_layout());

// Tests only (the PERF-2 independent review): the work one stage does at one
// boundary of the first block size, in the engine's cost weights. A whole
// block reports all of it at the boundary where it completes; a spread
// block reports each boundary's share while it is active. `unit` is the
// stage's largest unit of work (a transform or one partition's multiply-add)
// and `boundaries` the boundaries a spread block's work may use.
struct StageWork {
    std::size_t stage = 0, block = 0, job = 0, boundary = 0, boundaries = 0;
    bool whole = false;
    double cost = 0, total = 0, unit = 0;
};
using StageWorkProbe = void (*)(const StageWork&) noexcept;
// Every engine calls `probe` with each stage's work; nullptr stops it. Not
// thread-safe: set it before constructing engines.
void probe_stage_work(StageWorkProbe probe) noexcept;
// Tests and measurements only (EDGE-11): engines constructed while this is
// true never skip silent input, so their output is the reference an idling
// engine must match bit for bit. Not thread-safe: set it before constructing
// engines.
void disable_idle(bool disabled) noexcept;
// Tests only (PERF-35): engines constructed while this is true prepare every
// path's spectra separately, the reference that shared spectra must match bit
// for bit. Not thread-safe: set it before constructing engines.
void disable_filter_sharing(bool disabled) noexcept;
// Tests only: the storage limit, in floats, that every Engine checks, lowered
// so that a filter at the limit can be tested without one of 1 GiB; 0
// restores the limit. Not thread-safe: call before constructing engines.
void force_storage_limit(std::size_t floats) noexcept;
// Tests only (PERF-84): validation adds to `*count` the taps it reads to
// check that they are finite; nullptr stops it. Not thread-safe.
void count_validated_taps(std::size_t* count) noexcept;
// PERF-76 (jrp, 13 December 2026): the latency for an offline render that
// asks for none. Latency 16384 rendered 1.2 to 3.1 times faster than 0 in
// the measured renders and, trimmed, differs from it only by float rounding
// (docs/develop/fft-measurements.md#command-line-renders). It stays 0 where
// every path's taps, without trailing zeros, fall in Latency 0's direct sum,
// which is exact (a gain, delay or routing alone), and where 16384 would
// exceed the storage limit that 0 meets.
std::size_t offline_latency(const Configuration&);
} // namespace convolver::detail
