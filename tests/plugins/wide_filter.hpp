// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../native/require.hpp"
#include "convolver/host.hpp"
#include <cmath>
#include <cstddef>
#include <utility>
#include <vector>

namespace convolver::test {
// Reverse the channels and give each output a distinct echo delay. A dry
// pass, a swapped pair or an adapter that stops at eight all sound different.
inline HostState wide_filter(std::size_t channels) {
    HostState state;
    state.configuration = Configuration{48000, channels, channels, 0, {}, {}, {}};
    for (std::size_t out = 0; out < channels; ++out) {
        std::vector<float> taps(out + 2);
        taps.front() = .5f;
        taps.back() = -.25f;
        state.configuration->paths.push_back(
            {std::move(taps), {{channels - 1 - out, 1}}, {{out, 1}}});
    }
    return state;
}

// Input c has just one impulse, (c + 1) / 16 at frame 0.
template <class Buffer>
void check_wide_output(const Buffer& samples, std::size_t out, std::size_t channels) {
    const double input = static_cast<double>(channels - out) / 16;
    for (std::size_t i = 0; i < samples.size(); ++i) {
        const double tap = i == default_host_latency             ? .5
                           : i == default_host_latency + out + 1 ? -.25
                                                                 : 0;
        require(std::abs(samples[i] - input * tap) < 1e-5, "wide filter routing or echo");
    }
}
} // namespace convolver::test
