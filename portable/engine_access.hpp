// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "convolver/engine.hpp"

namespace convolver::detail {
// Private to the host adapter, comparison processor and engine tests. Never installed.
struct EngineAccess {
    // EDGE-4: bytes of sample buffers cleared on reset of a prepared engine.
    static std::size_t reset_bytes(const Engine&) noexcept;
    // As Engine::process, after checking sizes, disjoint spans and finite
    // samples for the complete callback before processing its first chunk.
    static void process_interleaved_checked(Engine&, std::span<const float> in,
                                            std::span<float> out, std::size_t frames) noexcept;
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
    // PERF-68, tests and measurements only: whether the largest stage may do
    // a transform one boundary early (on by default). Output is the same bit
    // for bit either way. Not during processing.
    static void look_ahead(Engine&, bool on) noexcept;
};
} // namespace convolver::detail
