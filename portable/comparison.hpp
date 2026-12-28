// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-4: what a comparison of two filters needs to know of them, worked out
// off the audio thread from the filters alone.
#pragma once
#include "convolver/engine.hpp"
#include <cmath>
#include <cstddef>
#include <optional>

namespace convolver {
// The loudness of uncorrelated pink noise on every input, K-weighted from
// 20 Hz to 20 kHz and summed over the outputs, relative to the same noise on
// one channel. Nothing for a filter more than 100 dB below it, which has no
// level to match. `validated` when validate_configuration() has passed it, so
// its samples are not read again to check them (PERF-84).
std::optional<double> pink_level_db(const Configuration&, bool validated = false);

// What a filter with one input and one output adds to that when it plays on
// each of `channels`, and the whole figure of No filter.
inline double channels_level_db(std::size_t channels) {
    return 10 * std::log10(static_cast<double>(channels));
}

// How many frames later `other` arrives than `first`, both laid out as they
// play: the lag at which their K-weighted cross-correlation, summed over the
// routes they share, is largest in size, whatever its sign. Nothing when they
// share none.
std::optional<std::ptrdiff_t> lag_frames(const Configuration& first, const Configuration& other);
} // namespace convolver
