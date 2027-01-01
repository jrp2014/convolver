// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "convolver/engine.hpp"

namespace convolver::detail {
// Private to the host adapter and engine tests. Never installed.
struct EngineAccess {
    // PERF-55, for HostProcessor: shift the engine's schedule of spread blocks by
    // a part of its largest block chosen from `instance`, and reset it. Output
    // stays aligned to input and changes only by float rounding; instances with
    // different numbers then do their largest work in different callbacks.
    // Instance 0 is unshifted. Returns the shift in frames. portable/engine.cpp.
    // Not during processing.
    static std::size_t stagger_schedule(Engine&, std::uint64_t instance) noexcept;
    // PERF-7, for HostProcessor: Engine::process on one buffer for each channel,
    // without its checks, so the caller makes them: a prepared engine,
    // input_channels() input pointers (or none, for silence), each null for a
    // silent channel or holding `frames` finite samples, and output_channels()
    // output pointers to `frames` samples each, none overlapping any input.
    // Output is bit-identical to Engine::process on the same samples
    // interleaved. portable/engine.cpp.
    static void process_checked(Engine&, std::span<const float* const> input,
                                std::span<float* const> output, std::size_t frames) noexcept;
    // PERF-87, for HostProcessor: about how many floating-point operations the
    // engine makes for each frame it plays, from its partitions, transforms and
    // paths: a whole number that depends on the filter and the latency alone.
    // PERF-89: for replay keep a transform's allowance per active path.
    // Sharing an inverse saves time without bringing the switch forward.
    enum class Work { scheduled, replay_budget };
    static std::size_t work_per_frame(const Engine&, Work = Work::scheduled) noexcept;
    // PERF-68, tests and measurements only: whether the largest stage may do
    // a transform one boundary early (on by default). Output is the same bit
    // for bit either way. Not during processing.
    static void look_ahead(Engine&, bool on) noexcept;
};
} // namespace convolver::detail
