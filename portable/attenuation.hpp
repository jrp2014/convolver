// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// The filter analysis behind worst_case_peak() and estimate_attenuation(),
// shared with HostFilter so a newly accepted filter is analysed once
// (PERF-27, jrp's review of 7bd024f). Private to Convolver.
#include "convolver/engine.hpp"
#include <array>
#include <cstddef>
#include <optional>
#include <span>

namespace convolver::detail {
// Both figures of one pass over each output's kernels (for each input, the
// sum over paths of out_gain * in_gain * h, as worst_case_peak() documents):
// `peak` is worst_case_peak(), the largest output's sum of absolute taps,
// and `noise_gain` the largest output's root sum of squared taps (PLUG-52),
// each accumulated in the order its own pass used, so both are the same
// doubles as before. A pair joined by one path needs no scratch. Shared pairs reuse
// one kernel sized for their contributing paths and a list of those paths.
struct KernelSums {
    struct Output {
        double net = 0, largest = 0;
    };
    // For the routing decision and the scale of the noise spectrum.
    std::array<Output, max_channel_count> outputs{};
    double peak = 0;
    double noise_gain = 0;
    // PLUG-130: whether every output is fed by the input of its own number:
    // that input's share of the output's sum of squares, k_oo against every
    // k_oi, is more than own_input_share.
    bool own_inputs = false;
};
KernelSums kernel_sums(const Configuration&);
// Validated configurations only. Keep the declared tail and admission
// budget. The static gain must use the same routing decision as the engine.
std::optional<Configuration> combined_routes(const Configuration&);
double clip_safe_peak(const Configuration&, const KernelSums&);
// Float allowance used for PCM output. The quantizer precondition is also
// checked on the actual samples before writing.
inline constexpr double no_clip_rounding = 0x1p-16;
// -40 dB (jrp, 26 December 2026). 24-bit dither in an unused cell of a
// crossover's matrix, or gains that almost cancel, are not a feed: counting
// them would let bypass send the tweeter full-range sound.
inline constexpr double own_input_share = 1e-4;

// One output at a time, one combined kernel per input. Both the dry
// signal and the filter delay must count exactly the same feeds. Keep
// kernel_sums() allocation-free for unshared paths (PERF-31).
class OutputFeeds {
  public:
    struct Feed {
        std::size_t input;
        double energy;
    };
    void add(std::size_t input, double energy) {
        if (energy > 0)
            feeds_.at(count_++) = {input, energy};
    }
    void clear() noexcept {
        count_ = 0;
    }
    std::span<const Feed> significant();

  private:
    std::array<Feed, max_channel_count> feeds_;
    std::size_t count_ = 0;
};

// PERF-61: configuration_tail_frames(c), and what the filter takes prepared at
// no Latency (ConfigurationAnalysis), validating `c` as the first does, without
// another pass over its taps: `nonfinite_path` is the first path holding a
// nonfinite sample, or c.paths.size() for none, as filter_key() found while
// it hashed them.
struct ConfigurationSize {
    std::size_t tail_frames = 0, bytes = 0;
};
ConfigurationSize configuration_size(const Configuration& c, std::size_t nonfinite_path);
// ROBUST-11: whether every tap of every path is zero or below the smallest
// normal float, which processing flushes to zero (PERF-15), so the filter
// plays silence whatever its routes. One pass over the taps, cheap beside
// reading them. kernel_sums() and the noise estimate read such taps as zero
// too, so such a filter's figures are those of a silent one.
bool plays_silence(const Configuration&) noexcept;
// PERF-84: the caller has validated c. Reuse its figures, including
// the bound for the rendering plan when the host has already found it.
AttenuationEstimate estimate_attenuation(const Configuration&, const KernelSums&, double safe);
inline AttenuationEstimate estimate_attenuation(const Configuration& c, const KernelSums& sums) {
    return estimate_attenuation(c, sums, clip_safe_peak(c, sums));
}
// One uniform tap's contribution to s K'(s) - K(s), for t = s |h|
// at least 0.01 and e = exp(-2t). The series handles smaller t.
double saddle_exponent(double t, double e) noexcept;
// Below t = 0.01, where saddle_exponent() cancels: the same contribution
// is t2 * saddle_series(t2), for t2 = t * t, to the t^6 term.
double saddle_series(double t2) noexcept;
} // namespace convolver::detail
