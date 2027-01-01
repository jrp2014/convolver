// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "convolver/engine.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>
namespace convolver::detail {
// A tap as processing reads it at least: below the smallest normal float,
// zero (PERF-15). (A slightly larger tap in an FFT stage can also be lost to
// the spectrum's normalisation; the figures still count it.) Without this, a filter of subnormal
// taps, which plays silence, had figures of +738 dB (bound) and +753 dB (noise), worked out from
// taps that processing never uses (ROBUST-11).
inline float played(float tap) noexcept {
    return std::abs(tap) < std::numeric_limits<float>::min() ? 0.f : tap;
}
// Calls visit(length, tap) if input i feeds output o: tap(n), n < length, is
// the combined input-to-output response k_oi[n], the sum over paths of
// out_gain * in_gain * h[n], taps below the smallest normal float counting as
// zero. Shared paths are summed in file order, so cancellation is preserved.
// `kernel` is storage to reuse; tap may read it.
template <class Visit>
void visit_kernel(const Configuration& c, std::size_t o, std::size_t i, std::vector<double>& kernel,
                  Visit&& visit) {
    const FilterPath* first = nullptr;
    double first_gain = 0;
    std::size_t length = 0;
    std::vector<std::pair<const FilterPath*, double>> others;
    for (const auto& p : c.paths) {
        double gain_in = 0, gain_out = 0;
        for (const auto& r : p.inputs)
            if (r.channel == i)
                gain_in += r.gain;
        if (gain_in == 0)
            continue;
        for (const auto& r : p.outputs)
            if (r.channel == o)
                gain_out += r.gain;
        const double gain = gain_in * gain_out;
        if (gain == 0)
            continue;
        length = std::max(length, p.impulse.size());
        if (first) {
            others.emplace_back(&p, gain);
        } else {
            first = &p;
            first_gain = gain;
        }
    }
    if (!first)
        return;
    // PERF-31: the usual one-path pair needs no temporary kernel.
    if (others.empty()) {
        const float* taps = first->impulse.data();
        visit(first->impulse.size(),
              [taps, first_gain](std::size_t n) { return first_gain * played(taps[n]); });
        return;
    }
    // Release the previous pair's storage before growing: retaining
    // it during reallocation can double the peak scratch requirement.
    if (length > kernel.capacity())
        std::vector<double>().swap(kernel);
    kernel.assign(length, 0.0);
    const auto add = [&](const FilterPath& p, double gain) {
        for (std::size_t n = 0; n < p.impulse.size(); ++n)
            kernel[n] += gain * played(p.impulse[n]);
    };
    add(*first, first_gain);
    for (const auto& [path, gain] : others)
        add(*path, gain);
    const double* taps = kernel.data();
    visit(length, [taps](std::size_t n) { return taps[n]; });
}
// visit(o, i, length, tap) for each output o, in order, and each input i
// feeding it, in order.
template <class Visit> void visit_kernels(const Configuration& c, Visit&& visit) {
    std::vector<double> kernel; // Reuse its storage across shared channel pairs.
    for (std::size_t o = 0; o < c.output_channels; ++o)
        for (std::size_t i = 0; i < c.input_channels; ++i)
            visit_kernel(c, o, i, kernel,
                         [&](std::size_t length, const auto& tap) { visit(o, i, length, tap); });
}
// GAIN-7: processing adds paths in single precision, so where paths cancel,
// its error follows what they carry and not the little that is left. What to
// add to the sum of output o's absolute combined taps, `net`, to cover it:
// 2^-16 of what the paths carry beyond 64 times `net` (36 dB of cancellation;
// under that the error is at most a tenth of net * 2^-16). 2^-16 is well over
// the largest error measured, about 2^-23 of what they carry (`native.engine`'s
// cancelling_paths). Exactly 0 for an output that no input reaches twice, and
// reads no taps for it.
inline double cancellation_allowance(const Configuration& c, std::size_t o, double net) {
    std::array<bool, max_channel_count> reached{};
    bool twice = false;
    for (const auto& p : c.paths)
        for (const auto& out : p.outputs)
            if (out.channel == o && out.gain != 0)
                for (const auto& in : p.inputs)
                    if (in.gain != 0)
                        twice |= std::exchange(reached[in.channel], true);
    if (!twice)
        return 0;
    double carried = 0;
    for (const auto& p : c.paths) {
        double in = 0, out = 0, taps = 0;
        for (const auto& r : p.inputs)
            in += std::abs(static_cast<double>(r.gain));
        for (const auto& r : p.outputs)
            if (r.channel == o)
                out += std::abs(static_cast<double>(r.gain));
        if (in * out == 0)
            continue;
        for (const float tap : p.impulse)
            taps += std::abs(static_cast<double>(played(tap)));
        carried += in * out * taps;
    }
    return std::max(0.0, carried - 64 * net) / 65536;
}
} // namespace convolver::detail
