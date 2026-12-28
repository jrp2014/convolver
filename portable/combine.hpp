// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-22: filters in series worked out once, as one filter. Not for the
// audio thread. combine_cli.cpp reads and writes the files.
#pragma once
#include "convolver/engine.hpp"
#include <span>

namespace convolver::detail {
// The filter that plays as `filters` play one after another, the first one's
// outputs feeding the second's inputs and so on. It has one path from each
// input to each output that a route joins, in output then input order, each
// with gain 1 on both sides and all of one length, so every gain on the way
// is in the taps, and any program that reads a .cfg's simplest paths can play
// it. The last filter's output delays stay delays, so the alignment of a
// crossover's drivers can still be read and changed; every other delay is in
// the taps. The speaker mask is the last filter's. The taps are worked out in
// double precision and rounded once, to float.
//
// Throws std::invalid_argument for fewer than two filters, or for two that do
// not fit (another sample rate, or inputs that are not the outputs before
// them), and an AdvisedError when nothing gets through the series, when a tap
// is too large for a float, or when the result would have more paths or taps
// than Convolver loads.
Configuration combine(std::span<const Configuration> filters);
} // namespace convolver::detail
