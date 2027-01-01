// SPDX-License-Identifier: GPL-2.0-or-later
// Offline gain estimates; the historical engine called this "optimum attenuation".
#include "attenuation.hpp"
#include "convolver/engine.hpp"
#include "denormals.hpp"
#include "fft.hpp"
#include "routed_kernels.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <bitset>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <numbers>
#include <set>
#include <stdexcept>
#include <utility>
#include <vector>

namespace convolver {
// Evaluate the difference before summing bins. The terms linear in t
// cancel exactly, even when t is near the upper bracket of 1e15.
double detail::saddle_exponent(double t, double e) noexcept {
    return 2 * t * e / (1 - e) - 1 - std::log1p(-e) + std::log(2 * t);
}
double detail::saddle_series(double t2) noexcept {
    return 1 / 6.0 - t2 * (1 / 60.0 - t2 / 567.0);
}
namespace {
using detail::visit_kernels;
double attenuation_db(double peak) {
    return peak > 0 ? -20 * std::log10(peak) : 0;
}
} // namespace
// ROBUST-76: adding quiet routes to a loud one can lose them all, or
// only some, depending on the input numbering. Use a fixed order and
// retain what rounding each addition lost (Neumaier summation).
std::span<const detail::OutputFeeds::Feed> detail::OutputFeeds::significant() {
    auto feeds = std::span(feeds_).first(count_);
    std::ranges::sort(feeds, {}, &Feed::energy);
    double total = 0, correction = 0;
    for (const auto& feed : feeds) {
        const double e = feed.energy, next = total + e;
        correction += total >= e ? (total - next) + e : (e - next) + total;
        total = next;
    }
    // Compare 10000 * energy with the total without rounding the
    // product or the cutoff to the borderline energy first.
    const auto first = std::ranges::find_if(feeds, [&](const Feed& feed) {
        return std::fma(1.0 / own_input_share, feed.energy, -total) > correction;
    });
    return {first, feeds.end()};
}

// Exact peak bound: output o is sum_i (k_oi * x_i) with k_oi the sum over paths of
// out_gain * in_gain * h. Its largest magnitude for |x| <= 1 is sum_i sum_n |k_oi[n]|.
// PERF-27: the noise gain's squares are summed in the same traversal, each
// total in its own order (native.engine checks both exactly).
detail::KernelSums detail::kernel_sums(const Configuration& c) {
    KernelSums sums;
    double loudest = 0; // The largest output's sum of squares.
    std::size_t current = 0, fed_by_own = 0;
    OutputFeeds feeds;
    double total = 0, energy = 0;
    const auto finish = [&] {
        sums.peak = std::max(sums.peak, total);
        loudest = std::max(loudest, energy);
        fed_by_own += std::ranges::any_of(feeds.significant(),
                                          [&](const auto& feed) { return feed.input == current; });
        feeds.clear();
        total = energy = 0;
    };
    visit_kernels(c, [&](std::size_t o, std::size_t i, std::size_t length, const auto& tap) {
        if (o != current) {
            finish();
            current = o;
        }
        double squares = 0; // This input's alone.
        for (std::size_t n = 0; n < length; ++n) {
            const double v = tap(n);
            total += std::abs(v);
            energy += v * v;
            squares += v * v;
        }
        feeds.add(i, squares);
    });
    finish();
    sums.noise_gain = std::sqrt(loudest);
    sums.own_inputs = fed_by_own == c.output_channels;
    return sums;
}
// ROBUST-77: for |x| <= 1 it is safe to take absolute values *after*
// combining paths only if the renderer can do the same cancellation.
// Keep the original factored plan if one path per pair could exceed its
// declared resources. The original lengths bound the storage at every
// partition size.
namespace {
using Channels = std::bitset<max_channel_count>;
struct Reduction {
    Channels outputs;
    double separate_peak = 0;
};

// Per output, compare the gross sum of magnitudes with the net sum
// after cancellation. A pair reached just once cannot cancel, so an
// ordinary matrix needs no tap scan or copy here.
Reduction reduction(const Configuration& c) {
    std::array<Channels, max_channel_count> seen{};
    Channels overlap;
    for (const auto& path : c.paths) {
        Channels inputs;
        bool repeated = false;
        for (const auto& in : path.inputs)
            if (detail::played(in.gain) != 0) {
                repeated |= inputs.test(in.channel);
                inputs.set(in.channel);
            }
        for (const auto& out : path.outputs) {
            if (detail::played(out.gain) == 0)
                continue;
            auto& row = seen[out.channel];
            if (repeated || (row & inputs).any())
                overlap.set(out.channel);
            row |= inputs;
        }
    }
    Reduction plan;
    if (overlap.none())
        return plan;

    // A one-bit change at the threshold can switch a shared matrix
    // between two very different gains. Sum routes independently of order.
    std::array<detail::Expansion, max_channel_count> magnitudes{};
    std::array<std::size_t, max_channel_count> additions{}, fan_in{};
    for (const auto& path : c.paths) {
        if (std::ranges::none_of(path.outputs,
                                 [&](const auto& r) { return overlap.test(r.channel); }))
            continue;
        detail::Expansion inputs;
        for (const auto& in : path.inputs)
            inputs.add(std::abs(detail::played(in.gain)));
        double taps = 0;
        for (const float x : path.impulse)
            taps += std::abs(detail::played(x));
        const double level = inputs.value() * taps;
        for (const auto& out : path.outputs) {
            const auto o = out.channel;
            magnitudes[o].product(level, std::abs(detail::played(out.gain)));
            ++additions[o];
            fan_in[o] = std::max(fan_in[o], path.inputs.size());
        }
    }
    std::vector<double> kernel;
    for (std::size_t o = 0; o < c.output_channels; ++o) {
        if (!overlap.test(o))
            continue;
        double net = 0;
        for (std::size_t i = 0; i < c.input_channels; ++i)
            if (seen[o].test(i))
                detail::visit_kernel(c, o, i, kernel, [&](std::size_t length, const auto& tap) {
                    for (std::size_t n = 0; n < length; ++n)
                        net += std::abs(tap(n));
                });
        // 64:1 (about 36 dB) is a conditioning threshold. Also
        // reduce when routing alone could consume the PCM allowance.
        // Each rounded multiply-add costs up to a factor 1 + u per
        // term in the normal range. Its error scales with the gross
        // contributions, but the allowance scales with the residual.
        constexpr double u = std::numeric_limits<float>::epsilon() / 2;
        const auto count = static_cast<double>(fan_in[o] + additions[o]);
        const double factor = std::pow(1 + u, count);
        const double gross = magnitudes[o].value();
        if (gross > 64 * net || (factor - 1) * gross > detail::no_clip_rounding * net) {
            plan.outputs.set(o);
            const double bound = factor > 1 + detail::no_clip_rounding ? gross * factor : gross;
            plan.separate_peak = std::max(plan.separate_peak, bound);
        }
    }
    return plan;
}

// Every combined response needs a distinct declared path at least as long.
// Assign the shortest that fits. Any other valid assignment could exchange
// those two lengths, so this works in any order. Zero responses need none.
bool fits(const Configuration& c, Channels outputs, Configuration* result) {
    std::multiset<std::size_t> lengths;
    const auto replaced = [&](const Route& r) { return outputs.test(r.channel); };
    for (const auto& path : c.paths) {
        if (std::ranges::all_of(path.outputs, replaced)) {
            lengths.insert(path.impulse.size());
        } else if (result) {
            auto& kept = result->paths.emplace_back(path);
            std::erase_if(kept.outputs, replaced);
        }
    }
    std::vector<double> kernel;
    for (std::size_t o = 0; o < c.output_channels; ++o) {
        if (!outputs.test(o))
            continue;
        for (std::size_t i = 0; i < c.input_channels; ++i) {
            bool room = true;
            detail::visit_kernel(c, o, i, kernel, [&](std::size_t length, const auto& tap) {
                while (length && tap(length - 1) == 0)
                    --length;
                if (!length)
                    return;
                const auto at = lengths.lower_bound(length);
                if (at == lengths.end()) {
                    room = false;
                    return;
                }
                lengths.erase(at);
                if (!result)
                    return;
                double largest = 0;
                for (std::size_t n = 0; n < length; ++n)
                    largest = std::max(largest, std::abs(tap(n)));
                if (largest > std::numeric_limits<float>::max()) {
                    // Clip-safe is unavailable. Keep the original scaling
                    // for Manual, even for inputs as quiet as zero.
                    room = false;
                    return;
                }
                // A power of two keeps taps near unity without changing
                // significand bits. Round only the combined response.
                const int shift = std::clamp(std::ilogb(largest), -126, 127);
                auto& p = result->paths.emplace_back();
                p.inputs.push_back({i, 1});
                p.outputs.push_back({o, std::ldexp(1.f, shift)});
                p.impulse.reserve(length);
                for (std::size_t n = 0; n < length; ++n)
                    p.impulse.push_back(
                        detail::played(static_cast<float>(std::ldexp(tap(n), -shift))));
            });
            if (!room)
                return false;
        }
    }
    if (result && result->paths.empty())
        result->paths.push_back({{0}, {{0, 1}}, {{0, 1}}});
    return true;
}
} // namespace

double detail::clip_safe_peak(const Configuration& c, double peak) {
    // With no fan-out, the longest contributing path is itself a
    // witness for each pair. Skip a second traversal in that common case.
    if (std::ranges::all_of(c.paths, [](const auto& path) {
            return path.inputs.size() == 1 && path.outputs.size() == 1;
        }))
        return peak;
    const auto plan = reduction(c);
    if (plan.outputs.none() || fits(c, plan.outputs, nullptr))
        return peak;
    return std::max(peak, plan.separate_peak);
}

std::optional<Configuration> detail::combined_routes(const Configuration& c) {
    const auto plan = reduction(c);
    if (plan.outputs.none())
        return std::nullopt;
    Configuration result{c.sample_rate,
                         c.input_channels,
                         c.output_channels,
                         c.channel_mask,
                         c.input_delays,
                         c.output_delays,
                         {}};
    if (!fits(c, plan.outputs, &result))
        return std::nullopt;
    return result;
}

bool detail::plays_silence(const Configuration& c) noexcept {
    for (const auto& p : c.paths)
        for (const float tap : p.impulse)
            if (played(tap) != 0)
                return false;
    return true;
}
double worst_case_peak(const Configuration& c) {
    // IO-21: validated as every other public function taking a
    // Configuration, so a non-finite tap or a route to a channel the filter
    // lacks is refused rather than giving a figure.
    validate_configuration(c);
    return detail::kernel_sums(c).peak;
}
namespace {
// PLUG-87: the noise figure in closed form. The historical engine filtered
// uniform white noise in [-1, 1) on every input for ten filter lengths and
// took the largest |output|; each output sample is then a sum of the
// output's taps times independent uniforms, Y = sum_k h_k U_k. Rather than
// filter noise, this finds the level that sum exceeds about once in the
// run, as follows.
//
// - Each output's taps, relative to its largest, go into a histogram of 64
//   steps per octave over 64 octaves (smaller ones share one bin), each bin
//   standing for its taps' root mean square, so the variance is exact.
// - The tail P(Y > x) comes from the saddle-point (Lugannani-Rice)
//   approximation of that sum's cumulant generating function,
//   K(s) = sum_k log(sinh(h_k s) / (h_k s)). An output of at most eight taps
//   has its exact distribution instead, the piecewise polynomial of a sum of
//   uniforms, where the approximation is weakest; a tap far narrower than
//   the distance to the top of that sum counts at its mean (few_tail()).
// - Samples near each other are not independent once the filter is
//   narrowband (a subwoofer low-pass, a resonance): a peak then spans many
//   samples, so a run holds fewer chances to peak. As Rice's formula for a
//   Gaussian process counts them, the rate of peaks is cut to the rate of
//   upward crossings of x, by the output itself or by its envelope,
//   whichever is lower, from the first moments of the output's power
//   spectrum. A broadband filter, such as a room's response or a direct
//   sound with its reflections, crosses at every sample, so this changes
//   nothing for it.
// - The figure is the level whose expected count of peaks, positive and
//   negative, over the run (ten lengths of the longest filter, at least
//   65,536 frames, and its tail) and over every output together is one:
//   the sum over outputs of P(Y > x) * rate is 1 / (2 * frames), as the
//   run took the largest |output| of any channel. It is never above
//   worst_case_peak().
//
// Against the median of seven noise runs through the Engine
// (`native.engine`'s estimate_against_noise), it is within 0.4 dB for a
// direct sound with faint reflections, decaying noise, low-pass and
// band-pass filters as narrow as 80 Hz at 48 kHz, a resonance, a matrix
// and four outputs of one resonance, and 0.96 dB above (a quieter gain)
// for a resonance decaying over 3000 samples (1.2 dB against 31 runs);
// sharper resonances come out further above, about 1.5 dB for a decay of
// 6000 samples and 2 dB for a pure tone, as the tails of their spectra
// raise the rate of the envelope's crossings. One noise run alone moves by
// up to 1.8 dB with its seed. It takes one pass over the taps for the histogram
// and, for the spectrum, transforms of at most 65,536 points: of the whole
// response, or of windowed segments each half over the last.
constexpr int octaves = 64, steps = 64;
constexpr std::size_t histogram_bins = octaves * steps + 1;
constexpr std::size_t few_taps = 8;
constexpr double few_smallest = 1e-9; // Relative taps the exact form leaves out.
constexpr std::size_t largest_transform = 65536;
constexpr double pi = std::numbers::pi;

// What the figure needs of one output, its taps relative to the largest.
struct OutputShape {
    double largest = 0;
    std::size_t taps = 0; // Nonzero.
    std::array<double, few_taps> few{};
    std::size_t few_count = 0;
    double energy = 0; // Sum of squared relative taps.
    std::vector<double> count, squares;
    // Sums over the power spectrum's bins, 0..pi, of w^j |K(w)|^2.
    std::array<double, 3> moments{};
};

// The transforms the spectrum moments use, one per length, and the window
// for the longest.
class Transforms {
  public:
    detail::RealFft& of(std::size_t n) {
        for (auto& [length, fft] : made_)
            if (length == n)
                return *fft;
        return *made_.emplace_back(n, std::make_unique<detail::RealFft>(n)).second;
    }
    // sin(pi (k + 1/2) / n) for k < n: shifted by half its length, its
    // squares add up to 1 at every tap.
    const std::vector<float>& window(std::size_t n) {
        if (window_.size() != n) {
            window_.resize(n);
            for (std::size_t k = 0; k < n; ++k)
                window_[k] = static_cast<float>(
                    std::sin(pi * (static_cast<double>(k) + 0.5) / static_cast<double>(n)));
        }
        return window_;
    }

  private:
    std::vector<std::pair<std::size_t, std::unique_ptr<detail::RealFft>>> made_;
    std::vector<float> window_;
};

template <class Tap>
void add_taps(OutputShape& s, std::size_t length, const Tap& tap, Transforms& transforms) {
    if (s.count.empty()) {
        s.count.assign(histogram_bins, 0);
        s.squares.assign(histogram_bins, 0);
    }
    const int top = std::ilogb(s.largest);
    for (std::size_t n = 0; n < length; ++n) {
        const double v = std::abs(tap(n));
        if (v == 0)
            continue;
        const double r = v / s.largest;
        s.energy += r * r;
        ++s.taps;
        if (s.few_count < few_taps && r >= few_smallest)
            s.few[s.few_count++] = r;
        // The octave below the largest tap's, and 64 steps of the mantissa.
        const auto bits = std::bit_cast<std::uint64_t>(v);
        const int below = top - std::ilogb(v);
        const std::size_t bin = below < octaves
                                    ? static_cast<std::size_t>(below) * steps + ((bits >> 46) & 63)
                                    : histogram_bins - 1;
        s.count[bin] += 1;
        s.squares[bin] += r * r;
    }
    // The power spectrum: of the whole response, with zeros after it, when
    // it takes at most half the largest transform. A longer one is cut into
    // segments of the largest transform's length, each half over the last,
    // under a sine window whose squares add up to 1 at every tap (Welch's
    // method), so that every tap counts once and no segment's edge cuts
    // through the response: a cut adds the spectrum of a step, which made a
    // narrow low-pass of 65,535 taps 1.4 dB too quiet, and a response that
    // filled its transform unwindowed showed only DC for equal taps.
    // Dropping the segments' cross terms smooths the spectrum a little,
    // which only raises the rates below.
    const auto size = std::clamp<std::size_t>(std::bit_ceil(2 * length), 512, largest_transform);
    auto& fft = transforms.of(size);
    const std::size_t half = size / 2;
    const bool whole = length <= half;
    const float* window = whole ? nullptr : transforms.window(size).data();
    // Segment starts, from half a segment before the first tap.
    for (std::ptrdiff_t start = whole ? 0 : -static_cast<std::ptrdiff_t>(half);
         std::cmp_less(start, length); start += static_cast<std::ptrdiff_t>(half)) {
        // The taps this segment holds: time[first..last) from tap start + k.
        const auto first = static_cast<std::size_t>(std::max<std::ptrdiff_t>(-start, 0));
        const auto last = static_cast<std::size_t>(std::min<std::ptrdiff_t>(
            static_cast<std::ptrdiff_t>(size), static_cast<std::ptrdiff_t>(length) - start));
        float* time = fft.time();
        std::fill(time, time + first, 0.f);
        std::fill(time + last, time + size, 0.f);
        const double scale = 1 / s.largest;
        for (std::size_t k = first; k < last; ++k) {
            auto r = static_cast<float>(
                tap(static_cast<std::size_t>(start + static_cast<std::ptrdiff_t>(k))) * scale);
            if (window)
                r *= window[k];
            time[k] = std::abs(r) < std::numeric_limits<float>::min() ? 0.f : r;
        }
        fft.forward();
        const float* f = fft.frequency();
        // DC and Nyquist count half, as the ends of 0..pi.
        const double dc = 0.5 * double(f[0]) * f[0];
        const double nyquist = 0.5 * double(f[size]) * f[size];
        double m0 = dc + nyquist, m1 = pi * nyquist, m2 = pi * pi * nyquist;
        for (std::size_t m = 1; m < half; ++m) {
            const double power = double(f[2 * m]) * f[2 * m] + double(f[2 * m + 1]) * f[2 * m + 1];
            const double w = pi * static_cast<double>(m) / static_cast<double>(half);
            m0 += power;
            m1 += w * power;
            m2 += w * w * power;
        }
        // Per bin, so segments of every size weigh by their taps' energy:
        // the unnormalised transform's sums grow with its size.
        const double per_bin = 1 / static_cast<double>(half);
        s.moments[0] += m0 * per_bin;
        s.moments[1] += m1 * per_bin;
        s.moments[2] += m2 * per_bin;
    }
}

double upper_normal(double z) {
    return 0.5 * std::erfc(z / std::numbers::sqrt2);
}
// exp(-z^2 / 2) / upper_normal(z), for z >= 0, without underflow.
double density_ratio(double z) {
    if (z < 25)
        return std::exp(-0.5 * z * z) / upper_normal(z);
    const double r = 1 / (z * z);
    return std::sqrt(2 * pi) * z / (1 - r + 3 * r * r);
}
// The share of samples beyond z standard deviations that start a new peak:
// Rice's rate of upward crossings, by the output or its envelope, over the
// rate of samples beyond z, at most 1. One excursion of the envelope beyond
// z carries peaks of both signs, so it counts half for each.
double peak_share(const OutputShape& s, double z) {
    const auto& m = s.moments;
    if (!(m[0] > 0))
        return 1;
    const double mean = m[1] / m[0], square = m[2] / m[0];
    const double crossings = std::sqrt(square) / (2 * pi);
    const double envelope =
        z * std::sqrt(std::max(square - mean * mean, 0.0)) / std::sqrt(2 * pi) / 2;
    return std::min(1.0, density_ratio(z) * std::min(crossings, envelope));
}

// P(sum a_k U_k > x), for a few taps a_k > 0 and x >= 0: the lower tail
// of the sum of uniforms on [0, 2 a_k] at t = total - x, so the terms do
// not cancel where the figure needs them. A uniform far narrower than t
// (narrow_tap) is taken at its mean, moving t by half its width: the
// inclusion-exclusion terms would otherwise cancel to nothing beside its
// tiny width (a loud tap with faint echoes came out 22 dB too quiet), and
// leaving its spread out moves the figure by a share of (width / t)^2.
constexpr double narrow_tap = 1e-2;
double few_tail(const OutputShape& s, double x) {
    double total = 0;
    for (std::size_t k = 0; k < s.few_count; ++k)
        total += s.few[k];
    double t = total - x;
    if (t <= 0)
        return 0;
    std::array<double, few_taps> wide{};
    std::size_t n = 0;
    const double edge = t;
    for (std::size_t k = 0; k < s.few_count; ++k) {
        if (2 * s.few[k] < narrow_tap * edge)
            t -= s.few[k];
        else
            wide[n++] = s.few[k];
    }
    double scale = 1;
    for (std::size_t k = 0; k < n; ++k)
        scale *= 2 * wide[k] * static_cast<double>(k + 1);
    double cdf = 0;
    for (unsigned mask = 0; mask < (1U << n); ++mask) {
        double shift = 0;
        for (std::size_t k = 0; k < n; ++k)
            if (mask >> k & 1)
                shift += 2 * wide[k];
        if (const double d = t - shift; d > 0)
            cdf += (std::popcount(mask) & 1 ? -1 : 1) * std::pow(d, static_cast<double>(n));
    }
    return std::clamp(cdf / scale, 0.0, 0.5);
}

struct Bin {
    double count, tap;
};
struct Cumulants {
    double exponent, k1, k2; // s K'(s) - K(s), K'(s) and K''(s).
};
Cumulants cumulants(const std::vector<Bin>& bins, double s) {
    Cumulants c{0, 0, 0};
    for (const auto& [count, h] : bins) {
        const double t = h * s;
        if (t < 1e-2) {
            // Series, where the closed forms below cancel.
            const double t2 = t * t;
            c.exponent += count * t2 * detail::saddle_series(t2);
            c.k1 += count * h * t * (1 / 3.0 - t2 * (1 / 45.0 - t2 * 2 / 945.0));
            c.k2 += count * h * h * (1 / 3.0 - t2 * (1 / 15.0 - t2 * 2 / 189.0));
        } else {
            const double e = std::exp(-2 * t);
            c.exponent += count * detail::saddle_exponent(t, e);
            c.k1 += count * h * ((1 + e) / (1 - e) - 1 / t);
            c.k2 += count * h * h * (1 / (t * t) - 4 * e / ((1 - e) * (1 - e)));
        }
    }
    return c;
}

// One output's tail, relative to its largest tap.
class OutputTail {
  public:
    explicit OutputTail(const OutputShape& s) : shape_(s), sigma_(std::sqrt(s.energy / 3)) {
        if (s.taps <= few_taps) {
            for (std::size_t k = 0; k < s.few_count; ++k)
                total_ += s.few[k];
            return;
        }
        for (std::size_t b = 0; b < histogram_bins; ++b)
            if (s.count[b] > 0) {
                const double h = std::sqrt(s.squares[b] / s.count[b]);
                bins_.push_back({s.count[b], h});
                total_ += s.count[b] * h;
            }
    }
    // The largest |output| any input can give, relative to the largest tap.
    double total() const noexcept {
        return total_;
    }
    // The expected count of peaks above x per sample, of one sign.
    double rate(double x) {
        if (!(x < total_))
            return 0;
        return tail(x) * peak_share(shape_, x / sigma_);
    }

  private:
    // P(Y > x): exact for a few taps (but for narrow ones), otherwise Lugannani and Rice at the
    // saddle point K'(s) = x, found by Newton's method on log s, kept
    // within a bisection's bracket, from the last one found.
    double tail(double x) {
        if (shape_.taps <= few_taps)
            return few_tail(shape_, x);
        double lo = std::log(1e-6), hi = std::log(1e15), u = log_s_;
        Cumulants c{};
        for (int i = 0; i < 200; ++i) {
            c = cumulants(bins_, std::exp(u));
            const double f = c.k1 - x;
            if (std::abs(f) <= 1e-12 * total_)
                break;
            (f < 0 ? lo : hi) = u;
            double next = u - f / (c.k2 * std::exp(u));
            if (!(next > lo && next < hi))
                next = 0.5 * (lo + hi);
            if (std::abs(next - u) < 1e-13)
                break;
            u = next;
        }
        log_s_ = u;
        const double s = std::exp(u);
        const double w = std::sqrt(std::max(2 * c.exponent, 0.0));
        if (w < 1e-4)
            return 0.5;
        const double v = s * std::sqrt(c.k2);
        const double density = std::exp(-0.5 * w * w) / std::sqrt(2 * pi);
        return std::clamp(upper_normal(w) + density * (1 / v - 1 / w), 0.0, 0.5);
    }

    const OutputShape& shape_;
    double sigma_;
    double total_ = 0;
    std::vector<Bin> bins_;
    double log_s_ = 0;
};

// The noise figure of a validated filter whose worst_case_peak() is
// `worst_peak`.
double noise_peak(const Configuration& c, double worst_peak) {
    if (!(worst_peak > 0))
        return 0;
    std::size_t longest = 0;
    for (const auto& p : c.paths)
        longest = std::max(longest, p.impulse.size());
    // The historical run: ten filter lengths, at least 65,536 frames, and
    // the filter's tail.
    constexpr std::size_t minimum_frames = 65536;
    const auto frames = static_cast<double>(std::max(10 * longest, minimum_frames) + longest);
    std::vector<OutputShape> shapes(c.output_channels);
    visit_kernels(c, [&](std::size_t o, std::size_t, std::size_t length, const auto& tap) {
        for (std::size_t n = 0; n < length; ++n)
            shapes[o].largest = std::max(shapes[o].largest, std::abs(tap(n)));
    });
    // The spectrum's transforms carry relative taps, so a tap's own size,
    // up to the largest float times a gain, cannot overflow them.
    const detail::ScopedFlushDenormals flush;
    Transforms transforms;
    visit_kernels(c, [&](std::size_t o, std::size_t, std::size_t length, const auto& tap) {
        if (shapes[o].largest > 0)
            add_taps(shapes[o], length, tap, transforms);
    });
    // The level the outputs' peaks, of both signs, cross once in the run
    // together: each output is a chance to peak, as each was in the run.
    struct Heard {
        double largest;
        OutputTail tail;
    };
    std::vector<Heard> heard;
    double hi = 0;
    for (const auto& s : shapes) {
        if (s.taps) {
            heard.push_back({s.largest, OutputTail(s)});
            hi = std::max(hi, s.largest * heard.back().tail.total());
        }
    }
    const double target = 1 / (2 * frames);
    const auto count = [&](double level) {
        double sum = 0;
        for (auto& [largest, tail] : heard)
            sum += tail.rate(level / largest);
        return sum;
    };
    double lo = 0;
    for (int i = 0; i < 100 && hi - lo > 1e-15 * hi; ++i) {
        const double mid = 0.5 * (lo + hi);
        (count(mid) > target ? lo : hi) = mid;
    }
    return std::min(lo, worst_peak);
}
} // namespace
AttenuationEstimate detail::estimate_attenuation(const Configuration& c, double worst_peak) {
    AttenuationEstimate result; // PERF-84: `c` was validated by the caller.
    result.worst_case_peak = worst_peak;
    const double safe = clip_safe_peak(c, worst_peak);
    result.worst_case_attenuation_db = attenuation_db(safe);
    double peak = noise_peak(c, worst_peak);
    // Output below the smallest normal float is flushed to zero while
    // Convolver processes (PERF-15), so such a filter plays silence: 0 dB
    // rather than a gain beyond the largest float.
    if (peak < std::numeric_limits<float>::min())
        peak = 0;
    // Only the level of the output decides overflow, in double, the same in
    // every build: whether single-precision processing could carry the
    // noise, as the CLI's no-clip refuses a bound beyond it. So the estimate
    // has a figure whenever the bound has one.
    if (!(peak <= std::numeric_limits<float>::max()))
        throw std::overflow_error(
            "cannot estimate the attenuation: full-scale noise through the filter peaks beyond "
            "the largest single-precision value, so the filter coefficients are too large. Check "
            "how the IR files are scaled");
    result.noise_peak = peak;
    // Keep Auto's level relative to Clip-safe. Applying the ideal noise
    // gain to a factored render could amplify the same cancellation error.
    // A silent estimate has no ratio and needs no boost.
    const double adjusted = safe == worst_peak ? peak
                            : peak > 0         ? safe * (peak / worst_peak)
                                               : std::max(1., safe);
    if (adjusted > std::numeric_limits<float>::max())
        throw std::overflow_error("the separately mixed routes exceed single-precision range");
    result.noise_attenuation_db = attenuation_db(adjusted);
    return result;
}
AttenuationEstimate estimate_attenuation(const Configuration& c) {
    validate_configuration(c);
    return detail::estimate_attenuation(c, detail::kernel_sums(c).peak);
}
} // namespace convolver
