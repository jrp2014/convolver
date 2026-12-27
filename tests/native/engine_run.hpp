// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "convolver/engine.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <span>
#include <stdexcept>
#include <vector>

namespace convolver::test {
inline std::size_t duration_frames(double seconds, int rate) {
    const double frames = seconds * rate;
    // Use the exact exclusive bound: converting SIZE_MAX to double can round up.
    if (rate <= 0 ||
        !(frames >= 1 && frames < std::ldexp(1.0, std::numeric_limits<std::size_t>::digits)))
        throw std::invalid_argument("duration must give at least one frame and fit in size_t");
    return static_cast<std::size_t>(frames);
}

// Repeat the callback sizes, splitting at the end of the input so that
// callbacks draining the tail get an empty input span.
inline std::vector<float> run(Engine& engine, const std::vector<float>& input, std::size_t frames,
                              const std::vector<std::size_t>& chunks) {
    const auto ins = engine.input_channels(), outs = engine.output_channels();
    std::vector<float> out(frames * outs);
    const auto in_frames = input.size() / ins;
    std::size_t done = 0, tick = 0;
    while (done < frames) {
        auto n = std::min(chunks[tick++ % chunks.size()], frames - done);
        if (done < in_frames)
            n = std::min(n, in_frames - done);
        const auto in = done < in_frames
                            ? std::span<const float>(input).subspan(done * ins, n * ins)
                            : std::span<const float>{};
        engine.process(in, std::span<float>(out).subspan(done * outs, n * outs), n);
        done += n;
    }
    return out;
}
} // namespace convolver::test
