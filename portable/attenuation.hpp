// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// The filter analysis behind worst_case_peak() and estimate_attenuation(),
// shared with HostFilter so a newly accepted filter is analysed once
// (PERF-27, jrp's review of 7bd024f). Private to Convolver.
#include "convolver/engine.hpp"
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <exception>

namespace convolver::detail {
// Both figures of one pass over each output's kernels (for each input, the
// sum over paths of out_gain * in_gain * h, as worst_case_peak() documents):
// `peak` is worst_case_peak(), the largest output's sum of absolute taps,
// and `noise_gain` the largest output's root sum of squared taps (PLUG-52),
// each accumulated in the order its own pass used, so both are the same
// doubles as before. A pair joined by one path needs no scratch. Shared pairs reuse
// one kernel sized for their contributing paths and a list of those paths.
struct KernelSums {
    double peak = 0;
    double noise_gain = 0;
};
KernelSums kernel_sums(const Configuration&);
// PERF-61: configuration_tail_frames(c), validating `c` as it does, without
// another pass over its taps: `nonfinite_path` is the first path holding a
// nonfinite sample, or c.paths.size() for none, as filter_key() found while
// it hashed them.
std::size_t configuration_tail_frames(const Configuration& c, std::size_t nonfinite_path);
// ROBUST-11: whether every tap of every path is zero or below the smallest
// normal float, which processing flushes to zero (PERF-15), so the filter
// plays silence whatever its routes. One pass over the taps, cheap beside
// reading them. kernel_sums() and the noise estimate read such taps as zero
// too, so such a filter's figures are those of a silent one.
bool plays_silence(const Configuration&) noexcept;
// Thrown by estimate_attenuation() when `stop` was set while it ran.
struct EstimateStopped : std::exception {
    const char* what() const noexcept override {
        return "the estimate was stopped";
    }
};
// estimate_attenuation() with worst_case_peak(c) already found, as
// HostFilter has it, so the bound is not computed again. Validates `c` as
// estimate_attenuation() does; `worst_case_peak` must be worst_case_peak(c).
// PLUG-74, PLUG-75: `stop`, when given, set ends the estimate with
// EstimateStopped; it changes nothing else, so an estimate that runs to its
// end is the same. A host search (search_estimate() in figure_cache.hpp)
// reads it first in claim_estimate(), before anything is copied, and again
// after each wait behind another instance's search. Here it is read before
// each stage of preparation and between blocks of noise (4,096 frames):
// before validating `c`; before scaling a copy of it to unit level; before
// preparing the offline engine from that copy; before the first block; and
// after each block. Each stage, once begun, runs to its end: validating the
// taps, scaling the copy, and above all preparing the engine (allocating
// and transforming every partition of the filter), the longest of them for
// a long filter.
AttenuationEstimate estimate_attenuation(const Configuration& c, double worst_case_peak,
                                         std::uint64_t seed = 0, std::size_t lengths = 10,
                                         const std::atomic<bool>* stop = nullptr);
} // namespace convolver::detail
