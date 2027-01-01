// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "convolver/engine.hpp"
#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <functional>
#include <limits>
#include <span>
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
// Index the connected pairs once. A diagonal 256-channel filter has
// 256 candidate kernels, not 65,536. Multiple routes to a pair can
// cancel, so the index is an upper bound on the actual connections.
using Channels = std::bitset<max_channel_count>;
struct Routing {
    Channels overlap;
    explicit Routing(const Configuration& c) {
        for (const auto& path : c.paths) {
            Channels inputs;
            bool repeated = false;
            for (const auto& in : path.inputs)
                if (played(in.gain) != 0) {
                    repeated |= inputs.test(in.channel);
                    inputs.set(in.channel);
                }
            for (const auto& out : path.outputs) {
                if (played(out.gain) == 0)
                    continue;
                auto& row = seen.at(out.channel);
                if (repeated || (row & inputs).any())
                    overlap.set(out.channel);
                row |= inputs;
            }
        }
    }
    bool connects(std::size_t o, std::size_t i) const {
        return seen.at(o).test(i);
    }

  private:
    std::array<Channels, max_channel_count> seen{};
};

// ROBUST-77: a residual can be smaller than one double step at the
// magnitude of another path. Keep the non-overlapping parts of the sum
// (FastTwoSum, smallest first), including the low part of each product.
// All inputs are binary32. Three factors and at most 4096 choices for
// each give exponents from -447 to below 420, safely inside binary64.
class Expansion {
  public:
    void add(double x) {
        if (x == 0)
            return;
        double* data = extra_.empty() ? local_.data() : extra_.data();
        std::size_t kept = 0;
        for (double y : parts()) {
            if (std::abs(x) < std::abs(y))
                std::swap(x, y);
            const double sum = x + y;
            const double low = y - (sum - x);
            if (low != 0)
                data[kept++] = low;
            x = sum;
        }
        if (x != 0) {
            if (extra_.empty() && kept == local_.size()) {
                extra_.assign(local_.begin(), local_.end());
                data = extra_.data();
            }
            if (!extra_.empty() && kept == extra_.size())
                extra_.push_back(x);
            else
                data[kept] = x;
            ++kept;
        }
        count_ = kept;
    }
    void product(double a, double b) {
        const double high = a * b;
        add(std::fma(a, b, -high));
        add(high);
    }
    std::span<const double> parts() const {
        return {extra_.empty() ? local_.data() : extra_.data(), count_};
    }
    double value() const {
        const auto p = parts();
        if (p.empty())
            return 0;
        auto n = p.size();
        double high = p[--n];
        while (n > 0) {
            const double next = p[--n];
            const double sum = high + next;
            const double low = next - (sum - high);
            high = sum;
            if (low != 0) {
                // At a tie the next smaller part decides which side of
                // halfway the exact sum lies on. Twice the remainder is
                // then exactly one step, and only then adds exactly.
                if (n && std::signbit(low) == std::signbit(p[n - 1])) {
                    const double step = low * 2;
                    const double up = high + step;
                    if (up - high == step)
                        return up;
                }
                break;
            }
        }
        return high;
    }

  private:
    // A partial sum may occupy just one bit. Keep common short sums
    // inline, and grow as needed during preparation only.
    std::array<double, 8> local_{};
    std::vector<double> extra_;
    std::size_t count_ = 0;
};

// Calls visit(length, tap) if input i feeds output o. Form each combined
// coefficient before reducing it to a single double. For one path keep
// reading the taps in place, without allocating a kernel.
template <class Visit>
void visit_kernel(const Configuration& c, std::size_t o, std::size_t i, std::vector<double>& kernel,
                  Visit&& visit) {
    struct Term {
        std::span<const float> taps;
        Expansion gain;
    };
    const auto routes = [](const auto& list, std::size_t channel) {
        Expansion sum;
        for (const auto& r : list)
            if (r.channel == channel)
                sum.add(played(r.gain));
        return sum;
    };
    Term first;
    std::vector<Term> terms;
    for (const auto& p : c.paths) {
        const auto in = routes(p.inputs, i);
        if (in.parts().empty())
            continue;
        const auto out = routes(p.outputs, o);
        if (out.parts().empty())
            continue;
        Term term{p.impulse, {}};
        for (double x : in.parts())
            for (double y : out.parts())
                term.gain.product(x, y);
        if (first.taps.empty()) {
            first = term;
        } else {
            if (terms.empty())
                terms.push_back(first);
            terms.push_back(term);
        }
    }
    if (first.taps.empty())
        return;
    if (terms.empty()) {
        const double gain = first.gain.value();
        visit(first.taps.size(), [&](std::size_t n) { return gain * played(first.taps[n]); });
        return;
    }
    // Short paths drop out as soon as their taps run out. Work follows
    // the sum of path lengths even with a single very long tail.
    std::ranges::sort(terms, std::greater{}, [](const auto& term) { return term.taps.size(); });
    const auto length = terms.front().taps.size();
    if (length > kernel.capacity())
        std::vector<double>().swap(kernel);
    kernel.resize(length);
    for (std::size_t n = 0; n < length; ++n) {
        while (terms.back().taps.size() <= n)
            terms.pop_back();
        Expansion sum;
        for (const auto& term : terms) {
            const double h = played(term.taps[n]);
            for (double gain : term.gain.parts())
                sum.product(gain, h);
        }
        kernel[n] = sum.value();
    }
    const double* taps = kernel.data();
    visit(length, [taps](std::size_t n) { return taps[n]; });
}
// visit(o, i, length, tap) for each output o, in order, and each input i
// feeding it, in order.
template <class Visit> void visit_kernels(const Configuration& c, Visit&& visit) {
    const Routing routes(c);
    std::vector<double> kernel; // Reuse its storage across shared channel pairs.
    for (std::size_t o = 0; o < c.output_channels; ++o)
        for (std::size_t i = 0; i < c.input_channels; ++i)
            if (routes.connects(o, i))
                visit_kernel(c, o, i, kernel, [&](std::size_t length, const auto& tap) {
                    visit(o, i, length, tap);
                });
}
} // namespace convolver::detail
