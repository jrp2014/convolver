// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "convolver/engine.hpp"
#include <algorithm>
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
// Calls visit(o, i, length, tap) for each output o, in order, and each input i
// feeding it, in order: tap(n), n < length, is the combined input-to-output
// response k_oi[n], the sum over paths of out_gain * in_gain * h[n], taps
// below the smallest normal float counting as zero. Shared paths are summed
// in file order, so cancellation is preserved.
template <class Visit> void visit_kernels(const Configuration& c, Visit&& visit) {
    std::vector<double> kernel; // Reuse its storage across shared channel pairs.
    std::vector<std::pair<const FilterPath*, double>> others;
    for (std::size_t o = 0; o < c.output_channels; ++o) {
        for (std::size_t i = 0; i < c.input_channels; ++i) {
            const FilterPath* first = nullptr;
            double first_gain = 0;
            std::size_t length = 0;
            others.clear();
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
                continue;
            // PERF-31: the usual one-path pair needs no temporary kernel.
            if (others.empty()) {
                const float* taps = first->impulse.data();
                visit(o, i, first->impulse.size(),
                      [taps, first_gain](std::size_t n) { return first_gain * played(taps[n]); });
                continue;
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
            visit(o, i, length, [taps](std::size_t n) { return taps[n]; });
        }
    }
}
} // namespace convolver::detail
