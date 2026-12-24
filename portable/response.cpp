// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-2: the response analysis (response.hpp). Everything is computed in
// double precision with the vendored double-precision Ooura transform, so the
// results are the same whatever FFT the engine uses.
#include "response.hpp"
#include "decimal_text.hpp"
#include "third_party/ooura/fftsg_double.hpp"
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <map>
#include <numbers>
#include <span>
#include <utility>

namespace convolver {
namespace {
using cplx = std::complex<double>;
constexpr double nan = std::numeric_limits<double>::quiet_NaN();
constexpr double infinity = std::numeric_limits<double>::infinity();
constexpr double minus_infinity = -infinity;
constexpr double lowest_cell_hz = 10;
constexpr double cells_per_octave = 48;
constexpr double narrowest_cell_hz = 0.145; // The 10 Hz cell, rounded down.
constexpr std::size_t least_bins = 4;       // Fewer: four frequencies evaluated directly.
constexpr double long_decay_s = 0.5;
constexpr double before_arrival_s = 0.005, after_arrival_s = 0.050;
constexpr double band_ringing_s = 0.1; // Silence appended before band filtering.

void check(const std::atomic<bool>* cancel) {
    if (cancel && cancel->load(std::memory_order_relaxed))
        throw ResponseCancelled();
}
double db_power(double p) {
    return p > 0 ? 10 * std::log10(p) : minus_infinity;
}
std::size_t frames_of(double seconds, int rate) {
    return static_cast<std::size_t>(std::llround(seconds * rate));
}
// i * total / parts in 64 bits: a 32-bit size_t would overflow for a long
// response (i * total passes 2^32 beyond about 89 s at 48 kHz).
std::size_t spread(std::size_t i, std::size_t total, std::size_t parts) {
    return static_cast<std::size_t>(static_cast<std::uint64_t>(i) * total / parts);
}

// The padded transform: a power of two at or above max(L, min(8L, rate / 0.145 Hz)).
std::size_t transform_size(std::size_t frames, int rate) {
    // At most 2^30 (Ooura's transform takes an int), whatever the rate.
    const auto fine = static_cast<std::size_t>(
        std::min(std::ceil(rate / narrowest_cell_hz), static_cast<double>(1 << 30)));
    const auto wanted = std::max(frames, std::min(8 * frames, fine));
    std::size_t n = 2;
    while (n < wanted)
        n *= 2;
    return n;
}

// The cells' edges: 10 Hz * 2^(k/48) below the Nyquist frequency, then the Nyquist frequency.
std::vector<double> cell_edges(int rate) {
    const double nyquist = rate / 2.0;
    std::vector<double> edges;
    for (int k = 0;; ++k) {
        const double f = lowest_cell_hz * std::exp2(k / cells_per_octave);
        if (f >= nyquist)
            break;
        edges.push_back(f);
    }
    if (!edges.empty())
        edges.push_back(nyquist);
    return edges;
}

// Per cell: the mean of |H|^2 over its frequencies, and the sums the phase and
// group delay need. H is the transform of a sequence whose first sample is at
// absolute frame `origin`; the phase is taken after removing a delay of
// `arrival` frames, and the group delay is in absolute frames.
struct Cells {
    std::vector<double> power; // Mean |H|^2.
    std::vector<cplx> rotated; // Sum of H e^{j w arrival}.
    std::vector<double> delay; // Sum Re(G conj H) / sum |H|^2, in frames.
};
struct CellRule {
    std::size_t first = 0, last = 0; // Bins first..last (inclusive) lie in the cell.
    bool direct = false;             // Fewer than four bins.
};
// Bins k with lo <= k * rate / n < hi (<= hi for the last cell, at the Nyquist frequency).
std::vector<CellRule> cell_rules(const std::vector<double>& edges, std::size_t n, int rate) {
    std::vector<CellRule> rules;
    if (edges.size() < 2)
        return rules;
    const double step = static_cast<double>(rate) / static_cast<double>(n);
    // The first bin at or above f.
    const auto bin_at_or_above = [&](double f) {
        auto k = static_cast<std::size_t>(std::max(0.0, std::ceil(f / step)));
        while (k > 0 && static_cast<double>(k - 1) * step >= f)
            --k;
        while (static_cast<double>(k) * step < f)
            ++k;
        return k;
    };
    for (std::size_t c = 0; c + 1 < edges.size(); ++c) {
        const bool top = c + 2 == edges.size();
        const auto first = bin_at_or_above(edges[c]);
        // One past the last bin below hi; at the top, the Nyquist bin is included.
        auto end = bin_at_or_above(edges[c + 1]);
        if (top)
            end = n / 2 + 1;
        CellRule rule;
        rule.first = first;
        rule.last = end > first ? end - 1 : first;
        rule.direct = end <= first || end - first < least_bins;
        rules.push_back(rule);
    }
    return rules;
}

// H and, when `weighted`, the transform of n h[n] (relative frames) at four
// frequencies, directly from the taps, in one pass. The phasors are
// recomputed exactly every 512 frames. Written in real arithmetic: a
// std::complex product checks for infinities and NaNs on every multiply.
void direct_sums(const double* h, std::size_t frames, const std::array<double, 4>& cycles,
                 bool weighted, std::array<cplx, 4>& value, std::array<cplx, 4>& moment) {
    constexpr std::size_t anchor = 512;
    std::array<double, 4> step_re{}, step_im{}, z_re{}, z_im{}, v_re{}, v_im{}, w_re{}, w_im{};
    for (std::size_t j = 0; j < 4; ++j) {
        step_re[j] = std::cos(2 * std::numbers::pi * cycles[j]);
        step_im[j] = -std::sin(2 * std::numbers::pi * cycles[j]);
    }
    for (std::size_t from = 0; from < frames; from += anchor) {
        for (std::size_t j = 0; j < 4; ++j) {
            const double turns = cycles[j] * static_cast<double>(from);
            const double angle = -2 * std::numbers::pi * (turns - std::floor(turns));
            z_re[j] = std::cos(angle);
            z_im[j] = std::sin(angle);
        }
        const auto to = std::min(frames, from + anchor);
        for (auto n = from; n < to; ++n) {
            const double x = h[n], nx = static_cast<double>(n) * h[n];
            for (std::size_t j = 0; j < 4; ++j) {
                v_re[j] += x * z_re[j];
                v_im[j] += x * z_im[j];
                if (weighted) {
                    w_re[j] += nx * z_re[j];
                    w_im[j] += nx * z_im[j];
                }
                const double re = z_re[j] * step_re[j] - z_im[j] * step_im[j];
                z_im[j] = z_re[j] * step_im[j] + z_im[j] * step_re[j];
                z_re[j] = re;
            }
        }
    }
    for (std::size_t j = 0; j < 4; ++j) {
        value[j] = {v_re[j], v_im[j]};
        moment[j] = {w_re[j], w_im[j]};
    }
}

struct Buffers {
    std::vector<double> a, b, w;
    std::vector<int> ip;
};
void transform(std::vector<double>& data, Buffers& buffers) {
    const auto n = data.size();
    if (buffers.w.size() != n / 2) {
        buffers.w.assign(n / 2, 0);
        buffers.ip.assign(
            2 + static_cast<std::size_t>(std::ceil(std::sqrt(static_cast<double>(n) / 2))) + 1, 0);
    }
    detail::ooura_double::rdft(static_cast<int>(n), 1, data.data(), buffers.ip.data(),
                               buffers.w.data());
}
// Ooura's layout holds R and I with X[k] = R[k] - j I[k].
cplx bin(const std::vector<double>& a, std::size_t k) {
    const auto n = a.size();
    if (k == 0)
        return {a[0], 0};
    if (k == n / 2)
        return {a[1], 0};
    return {a[2 * k], -a[2 * k + 1]};
}

// Evaluate the cells of h (frames, starting at absolute frame origin) with a
// transform of n points. With `phase` false only the power is computed.
Cells evaluate(const std::vector<double>& h, std::size_t origin, std::size_t n, int rate,
               const std::vector<double>& edges, std::size_t arrival, bool phase, Buffers& buffers,
               const std::atomic<bool>* cancel) {
    const auto rules = cell_rules(edges, n, rate);
    Cells cells;
    cells.power.assign(rules.size(), 0);
    cells.rotated.assign(rules.size(), {});
    cells.delay.assign(rules.size(), nan);
    const bool any_bins = std::ranges::any_of(rules, [](const CellRule& r) { return !r.direct; });
    if (any_bins) {
        check(cancel);
        buffers.a.assign(n, 0);
        std::copy(h.begin(), h.end(), buffers.a.begin());
        transform(buffers.a, buffers);
        if (phase) {
            check(cancel);
            buffers.b.assign(n, 0);
            for (std::size_t i = 0; i < h.size(); ++i)
                buffers.b[i] = static_cast<double>(i) * h[i];
            transform(buffers.b, buffers);
        }
    }
    const double shift = static_cast<double>(arrival) - static_cast<double>(origin);
    for (std::size_t c = 0; c < rules.size(); ++c) {
        const auto& rule = rules[c];
        double power = 0, numerator = 0;
        cplx rotated;
        std::size_t count = 0;
        const auto add = [&](cplx value, cplx weighted, double cycles) {
            const double p = std::norm(value);
            power += p;
            ++count;
            if (phase) {
                const double angle = 2 * std::numbers::pi * cycles * shift;
                const double cosine = std::cos(angle), sine = std::sin(angle);
                rotated += cplx{value.real() * cosine - value.imag() * sine,
                                value.real() * sine + value.imag() * cosine};
                numerator += weighted.real() * value.real() + weighted.imag() * value.imag() +
                             static_cast<double>(origin) * p;
            }
        };
        if (rule.direct) {
            check(cancel);
            const double lo = edges[c], hi = edges[c + 1];
            std::array<double, 4> cycles{};
            for (std::size_t j = 0; j < 4; ++j)
                cycles[j] = (lo + (static_cast<double>(j) + 0.5) * (hi - lo) / 4) / rate;
            std::array<cplx, 4> value{}, weighted{};
            direct_sums(h.data(), h.size(), cycles, phase, value, weighted);
            for (std::size_t j = 0; j < 4; ++j)
                add(value[j], weighted[j], cycles[j]);
        } else {
            for (std::size_t k = rule.first; k <= rule.last; ++k)
                add(bin(buffers.a, k), phase ? bin(buffers.b, k) : cplx{},
                    static_cast<double>(k) / static_cast<double>(n));
        }
        cells.power[c] = power / static_cast<double>(count);
        cells.rotated[c] = rotated;
        if (phase && power > 0)
            cells.delay[c] = numerator / power;
    }
    return cells;
}

// --- Decay ------------------------------------------------------------------

// A sixth-order Butterworth octave band (IEC 61260's class): the third-order
// low-pass prototype moved to the band, by the bilinear transform with the
// band edges prewarped, as three biquads normalised to unity at the centre.
struct Biquad {
    double b0, b1, b2, a1, a2;
};
std::vector<Biquad> octave_band(double centre, int rate) {
    const double fs = rate;
    const double f1 = centre / std::numbers::sqrt2, f2 = centre * std::numbers::sqrt2;
    const auto warp = [&](double f) { return 2 * fs * std::tan(std::numbers::pi * f / fs); };
    const double w1 = warp(f1), w2 = warp(f2);
    const double w0 = std::sqrt(w1 * w2), bandwidth = w2 - w1;
    // Upper-half-plane prototype poles of the third-order Butterworth: -1/2 + j sqrt(3)/2, -1.
    const std::array<cplx, 2> prototype{cplx{-0.5, std::sqrt(3.0) / 2}, cplx{-1, 0}};
    std::vector<cplx> analog;
    for (const auto p : prototype) {
        // s^2 - p B s + w0^2 = 0.
        const cplx root = std::sqrt(p * p * bandwidth * bandwidth - 4 * w0 * w0);
        const cplx s1 = (p * bandwidth + root) / 2.0, s2 = (p * bandwidth - root) / 2.0;
        if (p.imag() > 0) {
            analog.push_back(s1);
            analog.push_back(s2);
        } else {
            analog.push_back(s1.imag() >= 0 ? s1 : s2); // Its conjugate is the other root.
        }
    }
    std::vector<Biquad> sections;
    for (const auto s : analog) {
        const cplx z = (2 * fs + s) / (2 * fs - s);
        sections.push_back({1, 0, -1, -2 * z.real(), std::norm(z)});
    }
    // Unity gain at the centre.
    const cplx e = std::polar(1.0, -2 * std::numbers::pi * centre / fs);
    cplx response{1, 0};
    for (const auto& q : sections)
        response *= (q.b0 + q.b1 * e + q.b2 * e * e) / (1.0 + q.a1 * e + q.a2 * e * e);
    const double scale = std::cbrt(1 / std::abs(response));
    for (auto& q : sections) {
        q.b0 *= scale;
        q.b1 *= scale;
        q.b2 *= scale;
    }
    return sections;
}
std::vector<double> band_filtered(const std::vector<double>& h, double centre, int rate) {
    std::vector<double> x(h.size() + frames_of(band_ringing_s, rate), 0);
    std::copy(h.begin(), h.end(), x.begin());
    for (const auto& q : octave_band(centre, rate)) {
        double z1 = 0, z2 = 0; // Transposed direct form II.
        for (auto& v : x) {
            const double in = v;
            const double out = q.b0 * in + z1;
            z1 = q.b1 * in - q.a1 * out + z2;
            z2 = q.b2 * in - q.a2 * out;
            v = out;
        }
    }
    return x;
}

// Least-squares slope of y against x.
std::optional<std::pair<double, double>> regression(const std::vector<double>& x,
                                                    const std::vector<double>& y) {
    if (x.size() < 2)
        return std::nullopt;
    double mx = 0, my = 0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        mx += x[i];
        my += y[i];
    }
    mx /= static_cast<double>(x.size());
    my /= static_cast<double>(x.size());
    double sxx = 0, sxy = 0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        sxx += (x[i] - mx) * (x[i] - mx);
        sxy += (x[i] - mx) * (y[i] - my);
    }
    if (sxx <= 0)
        return std::nullopt;
    const double slope = sxy / sxx;
    return std::pair{slope, my - slope * mx};
}

// Mean energy in intervals of `length` frames, in dB, with each interval's centre.
struct Envelope {
    std::vector<double> centre, level;
};
// Mean levels of `length`-frame intervals of [from, frames).
Envelope intervals(const std::vector<double>& energy, std::size_t from, std::size_t frames,
                   std::size_t length) {
    Envelope e;
    length = std::max<std::size_t>(length, 1);
    for (std::size_t start = from; start < frames; start += length) {
        const auto end = std::min(frames, start + length);
        double sum = 0;
        for (auto i = start; i < end; ++i)
            sum += energy[i];
        e.centre.push_back((static_cast<double>(start) + static_cast<double>(end) - 1) / 2);
        e.level.push_back(db_power(sum / static_cast<double>(end - start)));
    }
    return e;
}
double mean_db(const std::vector<double>& energy, std::size_t from, std::size_t to) {
    double sum = 0;
    for (auto i = from; i < to; ++i)
        sum += energy[i];
    return db_power(sum / static_cast<double>(std::max<std::size_t>(to - from, 1)));
}
// The regression of the envelope's finite levels from the interval at `from`
// while they stay at or above `floor`, and at or below `ceiling`.
std::optional<std::pair<double, double>> fit_envelope(const Envelope& e, std::size_t from,
                                                      double ceiling, double floor) {
    std::vector<double> x, y;
    for (auto i = from; i < e.level.size(); ++i) {
        if (!std::isfinite(e.level[i]) || e.level[i] < floor)
            break;
        if (e.level[i] <= ceiling) {
            x.push_back(e.centre[i]);
            y.push_back(e.level[i]);
        }
    }
    return regression(x, y);
}

// Lundeby, Vigran, Bietz and Vorländer (1995): where the decay meets the
// noise floor, in frames, and the floor's level in dB. Nullopt when no decay
// is found above the noise, or when the floor is not established: the method
// measures the noise only after the decay has fallen 10 dB below it, over at
// least the last tenth, so a crossing later than that leaves the noise
// unmeasured (a response cut off while still decaying slowly).
struct Floor {
    std::size_t limit = 0;
    double noise_db = 0;
};
// The response is [first, frames): its intervals start at its first sound,
// so leading silence (a delay) changes nothing.
std::optional<Floor> lundeby(const std::vector<double>& energy, std::size_t first,
                             std::size_t frames, int rate) {
    const auto tail = std::max<std::size_t>((frames - first) / 10, 1);
    // 1-2: 10 ms intervals; the noise from the last tenth.
    auto e = intervals(energy, first, frames, frames_of(0.01, rate));
    double noise = mean_db(energy, frames - tail, frames);
    const auto loudest =
        static_cast<std::size_t>(std::distance(e.level.begin(), std::ranges::max_element(e.level)));
    // 3-4: the decay from the loudest interval to 10 dB above the noise, and where it meets it.
    auto line = fit_envelope(e, loudest, std::numeric_limits<double>::infinity(), noise + 10);
    if (!line || line->first >= 0)
        return std::nullopt;
    double crossing = (noise - line->second) / line->first;
    for (int iteration = 0; iteration < 5; ++iteration) {
        // 5-6: five intervals for every 10 dB of decay.
        const double per_10_db = -10 / line->first;
        const auto length = static_cast<std::size_t>(std::max(1.0, std::round(per_10_db / 5)));
        e = intervals(energy, first, frames, length);
        // 7: the noise from where the decay would be 10 dB below it, at least the last tenth.
        const double from = std::clamp(crossing + per_10_db, static_cast<double>(first),
                                       static_cast<double>(frames - tail));
        noise = mean_db(energy, static_cast<std::size_t>(from), frames);
        // 8: the late decay, from 25 dB to 5 dB above the noise.
        const auto peak = static_cast<std::size_t>(
            std::distance(e.level.begin(), std::ranges::max_element(e.level)));
        auto next = fit_envelope(e, peak, noise + 25, noise + 5);
        if (!next || next->first >= 0)
            break;
        line = next;
        // 9: the new crossing point.
        const double moved = (noise - line->second) / line->first;
        const bool settled = std::abs(moved - crossing) < static_cast<double>(length);
        crossing = moved;
        if (settled)
            break;
    }
    if (crossing - 10 / line->first > static_cast<double>(frames - tail))
        return std::nullopt;
    Floor f;
    f.noise_db = noise;
    f.limit = static_cast<std::size_t>(std::clamp(
        std::round(crossing), static_cast<double>(first + 1), static_cast<double>(frames)));
    return f;
}

// The band's decay curve (Schroeder's backward integral, relative to the
// energy from the band's onset) up to its integration limit.
struct Decay {
    DecayCurve summary;
    std::vector<float> curve; // decay_curve_points over [0, summary.limit_frames).
};
// `content` frames are the response; any after them are a band filter's
// ringing, which the curve integrates but the noise floor and the range ignore.
Decay decay(const std::vector<double>& x, std::size_t content, int rate) {
    Decay result;
    result.summary.analysed = true;
    std::vector<double> energy(x.size());
    std::size_t first = x.size(), last = 0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        energy[i] = x[i] * x[i];
        if (energy[i] > 0) {
            first = std::min(first, i);
            last = i + 1;
        }
    }
    if (last == 0)
        return result; // Silent.
    // The levels, the noise floor and the range are measured from the first
    // sound: a delay before it must not change the decay's measures.
    const auto frames = std::max(std::min(content, x.size()), first + 1);
    const auto block = intervals(energy, first, frames, frames_of(0.01, rate));
    const double loudest = *std::ranges::max_element(block.level);
    // No noise floor when the last tenth (up to the last sound) is still
    // decaying: its second half more than 3 dB below its first. A noise floor is steady, so a
    // tail whose second half is more than 3 dB louder (a late arrival) has none
    // either. A response cut off before it has decayed for its own RT60 drops
    // less than 3 dB; Lundeby's method then finds no established floor, and
    // the end is indeterminate. The decay times' end check below does not
    // use this classification: it measures the last tenth itself.
    const auto tail = std::max<std::size_t>((frames - first) / 10, 1);
    const auto middle = frames - tail / 2; // One frame: no second half, so no floor.
    const double first_half = mean_db(energy, frames - tail, middle);
    const double second_half = mean_db(energy, middle, frames);
    double tail_energy = 0; // The mean energy of the last tenth.
    for (auto i = frames - tail; i < frames; ++i)
        tail_energy += energy[i];
    tail_energy /= static_cast<double>(tail);
    const bool still_decaying = !std::isfinite(second_half) || second_half < first_half - 3;
    const bool steady = second_half <= first_half + 3;
    std::size_t limit = last;
    if (still_decaying) {
        double end_level = minus_infinity;
        for (auto i = block.level.size(); i-- > 0;)
            if (std::isfinite(block.level[i])) {
                end_level = block.level[i];
                break;
            }
        result.summary.range_db = loudest - end_level;
    } else if (const auto floor =
                   steady ? lundeby(energy, first, frames, rate) : std::optional<Floor>{};
               floor && floor->noise_db < loudest) {
        result.summary.noise_floor = NoiseFloor::found;
        result.summary.range_db = loudest - floor->noise_db;
        limit = std::min(floor->limit, last);
    } else {
        // Neither clearly decaying nor an established floor: no range
        // is claimed, and the curve runs to the end.
        result.summary.noise_floor = NoiseFloor::indeterminate;
    }
    // Schroeder's integral, in place, relative to its total.
    // The limit is after the first sound, so the integral is not zero.
    limit = std::clamp(limit, first + 1, last);
    if (result.summary.noise_floor == NoiseFloor::found)
        result.summary.floor_frames = limit;
    double sum = 0;
    for (auto i = limit; i-- > 0;) {
        sum += energy[i];
        energy[i] = sum;
    }
    energy.resize(limit);
    for (auto& v : energy)
        v /= sum;
    const auto& d = energy;
    result.summary.limit_frames = limit;
    // The curve starts at the band's onset, its first sample within 20 dB of its
    // peak, as ISO 3382-1 measures decays. Before it, leading silence (or a band
    // filter's delay) would hold the curve near 0 dB.
    // The peak is taken before the integration limit: a later spike that
    // Lundeby's method left out with the noise would leave no onset, and
    // the curve's 0 dB would fall at the limit.
    std::size_t onset = 0;
    {
        double top = 0;
        for (std::size_t i = 0; i < limit; ++i)
            top = std::max(top, std::abs(x[i]));
        while (onset + 1 < limit && std::abs(x[onset]) < 0.1 * top)
            ++onset;
    }
    // ISO 3382-1's 0 dB for a decay; before the onset the curve is above it.
    const double from_onset = d[onset];
    result.curve.resize(decay_curve_points);
    for (std::size_t k = 0; k < decay_curve_points; ++k)
        result.curve[k] = static_cast<float>(db_power(
            d[std::min(limit - 1, spread(k, limit, decay_curve_points - 1))] / from_onset));
    // EDGE-27: measure each decay time, then decide whether the curve
    // supports it. The levels in dB from the onset to the first sample below
    // the lowest level any fit uses replace the energies in place: the fits
    // make several passes over them.
    const double lowest = from_onset * std::pow(10.0, decay_intervals.back().lower_db / 10);
    auto stop = onset;
    while (stop < limit && d[stop] >= lowest)
        ++stop;
    for (auto i = onset; i < stop; ++i)
        energy[i] = db_power(energy[i] / from_onset);
    const std::span<const double> level(energy.data(), stop);
    const double onset_db = db_power(from_onset * sum); // The curve's 0 dB, as energy.
    for (std::size_t m = 0; m < decay_times; ++m) {
        const auto& interval = decay_intervals[m];
        auto& time = result.summary.times[m];
        time.issue = DecayIssue::none;
        // Reliability: ISO 3382-1 fits no lower than 10 dB above the noise.
        if (result.summary.range_db && *result.summary.range_db < interval.range_db)
            time.issue = DecayIssue::range;
        // The samples from the first at or below the upper level to the last
        // at or above the lower level: the curve never rises, so they are
        // one run.
        auto begin = onset;
        while (begin < stop && level[begin] > interval.upper_db)
            ++begin;
        auto end = begin;
        while (end < stop && level[end] >= interval.lower_db)
            ++end;
        const auto refuse = [&](DecayIssue issue) {
            if (time.issue == DecayIssue::none)
                time.issue = issue;
        };
        if (end == limit) {
            refuse(DecayIssue::incomplete);
            continue;
        }
        const auto n = end - begin;
        if (n < 2) {
            refuse(DecayIssue::coverage); // The curve steps across the range: no line to fit.
            continue;
        }
        // Least squares of level against time, in frames from the first
        // sample: the times are evenly spaced, so their sums are exact.
        const double count = static_cast<double>(n);
        double mean = 0;
        for (auto i = begin; i < end; ++i)
            mean += level[i];
        mean /= count;
        const double centre = (count - 1) / 2;
        const double tt = count * (count * count - 1) / 12;
        DecayFit fit;
        fit.samples = n;
        fit.first_db = level[begin];
        fit.last_db = level[end - 1];
        // Coverage: the largest step in level that no sample falls in,
        // from the upper level to the lower.
        fit.step_db = std::max(interval.upper_db - fit.first_db, fit.last_db - interval.lower_db);
        double ty = 0, yy = 0;
        for (auto i = begin; i < end; ++i) {
            const double y = level[i] - mean;
            ty += (static_cast<double>(i - begin) - centre) * y;
            yy += y * y;
            if (i + 1 < end)
                fit.step_db = std::max(fit.step_db, level[i] - level[i + 1]);
        }
        const double per_frame = ty / tt;
        // Linearity: ISO 3382-2 Annex B's non-linearity, 1000 (1 - r^2).
        fit.nonlinearity = yy > 0 ? 1000 * std::max(0.0, 1 - ty * ty / (tt * yy)) : 1000;
        fit.seconds = per_frame < 0 ? -60 / (per_frame * rate) : infinity;
        // Reliability where the end may be noise or a cut-off: how far the
        // curve at the last fitted sample is above the energy that the
        // response's last tenth, at its mean level, would hold from there
        // to the integration limit.
        fit.end_margin_db = tail_energy > 0
                                ? fit.last_db + onset_db -
                                      db_power(tail_energy * static_cast<double>(limit - (end - 1)))
                                : infinity;
        time.fit = fit;
        if (fit.step_db > decay_largest_step * (interval.upper_db - interval.lower_db))
            refuse(DecayIssue::coverage);
        else if (fit.end_margin_db < decay_end_margin_db)
            refuse(DecayIssue::end);
        else if (!(per_frame < 0) || fit.nonlinearity > decay_most_nonlinearity)
            refuse(DecayIssue::linearity);
        if (time.issue == DecayIssue::none)
            time.seconds = fit.seconds;
    }
    return result;
}

// --- Pairs ------------------------------------------------------------------

struct Contribution {
    std::size_t path;
    double gain;
};
std::vector<double> summed(const Configuration& c, const std::vector<Contribution>& parts,
                           std::size_t delay, std::size_t frames) {
    std::vector<double> h(frames, 0);
    for (const auto& part : parts) {
        const auto& taps = c.paths[part.path].impulse;
        for (std::size_t n = 0; n < taps.size(); ++n)
            h[delay + n] += part.gain * static_cast<double>(taps[n]);
    }
    return h;
}
PairResponse analyse_pair(const Configuration& c, std::size_t input, std::size_t output,
                          const std::vector<Contribution>& parts, const std::vector<double>& edges,
                          Buffers& buffers, const std::atomic<bool>* cancel) {
    const int rate = c.sample_rate;
    PairResponse r;
    r.input = input;
    r.output = output;
    r.delay_frames = (c.input_delays.empty() ? 0 : c.input_delays[input]) +
                     (c.output_delays.empty() ? 0 : c.output_delays[output]);
    std::size_t longest = 0;
    for (const auto& part : parts)
        longest = std::max(longest, c.paths[part.path].impulse.size());
    r.frames = r.delay_frames + longest;
    r.transform_frames = transform_size(r.frames, rate);
    for (const auto& part : parts)
        r.paths.push_back({part.path, part.gain, {}});
    const auto cells = edges.empty() ? 0 : edges.size() - 1;
    const auto h = summed(c, parts, r.delay_frames, r.frames);
    std::size_t peak = 0;
    for (std::size_t n = 0; n < h.size(); ++n)
        if (std::abs(h[n]) > std::abs(h[peak]))
            peak = n;
    // Each path's own magnitude, on the pair's transform: also when the
    // pair is silent, since paths that cancel each have a response.
    const auto path_magnitudes = [&](std::size_t arrival) {
        if (parts.size() < 2)
            return;
        for (std::size_t i = 0; i < parts.size(); ++i) {
            const auto own = summed(c, {parts[i]}, r.delay_frames, r.frames);
            const auto cells_of =
                evaluate(own, 0, r.transform_frames, rate, edges, arrival, false, buffers, cancel);
            r.paths[i].magnitude_db.resize(cells);
            for (std::size_t k = 0; k < cells; ++k)
                r.paths[i].magnitude_db[k] = static_cast<float>(db_power(cells_of.power[k]));
        }
    };
    r.silent = h.empty() || h[peak] == 0;
    if (r.silent) {
        r.magnitude_db.assign(cells, static_cast<float>(minus_infinity));
        r.phase_deg.assign(cells, static_cast<float>(nan));
        r.group_delay_ms.assign(cells, nan);
        path_magnitudes(0);
        return r;
    }
    const double top = std::abs(h[peak]);
    r.peak_frame = peak;
    r.peak = h[peak];
    std::size_t arrival = 0;
    while (std::abs(h[arrival]) < 0.1 * top)
        ++arrival;
    r.first_arrival_frame = arrival;
    r.first_arrival = h[arrival];
    std::size_t end = h.size();
    while (std::abs(h[end - 1]) < 1e-3 * top)
        --end;
    r.end_60_db_frame = end;
    r.phase_from_start = static_cast<double>(end - arrival) > long_decay_s * rate;
    // The Start window, within the response.
    const auto before = frames_of(before_arrival_s, rate), after = frames_of(after_arrival_s, rate);
    r.start_frame = arrival > before ? arrival - before : 0;
    const auto start_end = std::min(h.size(), arrival + after + 1);
    r.start.resize(start_end - r.start_frame);
    std::ranges::transform(h.begin() + static_cast<std::ptrdiff_t>(r.start_frame),
                           h.begin() + static_cast<std::ptrdiff_t>(start_end), r.start.begin(),
                           [](double v) { return static_cast<float>(v); });
    // The envelope.
    const auto columns = std::min(envelope_columns, h.size());
    r.envelope_frames_per_column = static_cast<double>(h.size()) / static_cast<double>(columns);
    r.envelope_db.resize(columns);
    for (std::size_t col = 0; col < columns; ++col) {
        const auto from = spread(col, h.size(), columns), to = spread(col + 1, h.size(), columns);
        double m = 0;
        for (auto n = from; n < to; ++n)
            m = std::max(m, std::abs(h[n]));
        r.envelope_db[col] = static_cast<float>(m > 0 ? 20 * std::log10(m / top) : minus_infinity);
    }
    // Magnitude, phase and group delay.
    const auto whole = evaluate(h, 0, r.transform_frames, rate, edges, arrival, !r.phase_from_start,
                                buffers, cancel);
    Cells timing;
    if (r.phase_from_start) {
        const std::vector<double> window(h.begin() + static_cast<std::ptrdiff_t>(r.start_frame),
                                         h.begin() + static_cast<std::ptrdiff_t>(start_end));
        timing = evaluate(window, r.start_frame, transform_size(window.size(), rate), rate, edges,
                          arrival, true, buffers, cancel);
    }
    const auto& phase_cells = r.phase_from_start ? timing : whole;
    buffers = {}; // A long filter's transforms are larger than the rest of the pair.
    r.magnitude_db.resize(cells);
    r.phase_deg.resize(cells);
    r.group_delay_ms.resize(cells);
    double loudest = minus_infinity;
    for (std::size_t k = 0; k < cells; ++k) {
        const double level = db_power(whole.power[k]);
        r.magnitude_db[k] = static_cast<float>(level);
        loudest = std::max(loudest, level);
    }
    for (std::size_t k = 0; k < cells; ++k) {
        const auto rotated = phase_cells.rotated[k];
        r.phase_deg[k] = static_cast<float>(
            std::norm(rotated) > 0 ? std::arg(rotated) * 180 / std::numbers::pi : nan);
        const bool audible = db_power(whole.power[k]) >= loudest - 40;
        r.group_delay_ms[k] = audible ? phase_cells.delay[k] * 1000 / rate : nan;
    }
    // Decay, broadband and by octave. Each band's floor and range are judged
    // only up to the response's last sound: zeros padding a measured response
    // are not evidence about its floor, and a band filter rings on through them.
    auto sounding = h.size();
    while (sounding > 0 && h[sounding - 1] == 0)
        --sounding;
    for (std::size_t b = 0; b < decay_bands; ++b) {
        check(cancel);
        const double centre = decay_band_centres_hz[b];
        if (b > 0 && centre * std::numbers::sqrt2 >= rate / 2.0)
            continue; // The band reaches the Nyquist frequency.
        auto band = decay(b == 0 ? h : band_filtered(h, centre, rate), sounding, rate);
        r.decay[b] = band.summary;
        r.decay_db[b] = std::move(band.curve);
        if (b > 0) {
            // Jacobsen's limit for a forward-filtered octave band: the
            // bandwidth times the decay time at least 16, a margin over the
            // band filter's own ringing, which would otherwise shape the
            // time measured.
            const double bandwidth = centre * (std::numbers::sqrt2 - 1 / std::numbers::sqrt2);
            for (auto& time : r.decay[b].times)
                if (time.seconds && bandwidth * *time.seconds < decay_least_bandwidth_time) {
                    time.seconds.reset();
                    time.issue = DecayIssue::band;
                }
        }
    }
    path_magnitudes(arrival);
    return r;
}

// --- Words ------------------------------------------------------------------

// A fixed-point decimal, with a sign when `sign` is set, in the C locale's
// digits (the summaries never use a locale's separators).
std::string fixed(double v, int decimals, bool sign = false) {
    // The C locale's digits whatever locale a host runs with (PLUG-55).
    return detail::fixed_text(v, decimals, sign);
}
std::string seconds(double s) {
    if (std::abs(s) < 1)
        return fixed(s * 1000, std::abs(s) < 0.01 ? 3 : 2) + " ms";
    return fixed(s, 2) + " s";
}
std::string hertz(double f) {
    if (f >= 999.5)
        return fixed(f / 1000, f >= 9950 ? 0 : 1) + " kHz";
    return fixed(f, f >= 99.5 ? 0 : 1) + " Hz";
}
std::string level(double db) {
    return std::abs(db) < 0.05 ? "0.0 dB" : fixed(db, 1, true) + " dB";
}
std::string decibels(double db) {
    return fixed(db, 0) + " dB";
}
// A measured value beside the limit it failed: with as many decimals as it
// takes to read differently from the limit, so that the refusal explains
// itself (10.4993 against 10 reads 10.5, not 10).
std::string beside(double value, double limit, int decimals) {
    while (decimals < 6 && fixed(value, decimals) == fixed(limit, decimals))
        ++decimals;
    return fixed(value, decimals);
}
std::vector<double> centres(const std::vector<double>& edges) {
    std::vector<double> c;
    for (std::size_t i = 0; i + 1 < edges.size(); ++i)
        c.push_back(std::sqrt(edges[i] * edges[i + 1]));
    return c;
}
std::size_t nearest_cell(const std::vector<double>& centre, double f) {
    std::size_t best = 0;
    for (std::size_t i = 0; i < centre.size(); ++i)
        if (std::abs(std::log(centre[i] / f)) < std::abs(std::log(centre[best] / f)))
            best = i;
    return best;
}

std::string impulse_words(const PairResponse& p, int rate) {
    const double r = rate;
    return pair_name(p) + ": first arrival at " +
           seconds(static_cast<double>(p.first_arrival_frame) / r) + ", " +
           (p.first_arrival > 0 ? "positive" : "negative") + "; peak at " +
           seconds(static_cast<double>(p.peak_frame) / r) + ", " +
           (p.peak > 0 ? "positive" : "negative") + "; falls 60 dB below the peak by " +
           seconds(static_cast<double>(p.end_60_db_frame) / r) + ".";
}
std::string frequency_words(const PairResponse& p, const std::vector<double>& edges,
                            const SummarySmoothing& smoothing) {
    const auto centre = centres(edges);
    const auto smooth = power_smoothed(p.magnitude_db, smoothing.half);
    const auto named = " (" + smoothing.name + ").";
    const double top_hz = std::min(20000.0, edges.back());
    std::vector<std::size_t> shown;
    for (std::size_t i = 0; i < centre.size(); ++i)
        if (centre[i] >= 20 && centre[i] <= top_hz)
            shown.push_back(i);
    if (shown.empty())
        return pair_name(p) + ": no frequencies between 20 Hz and the Nyquist frequency.";
    const auto range = "between 20 Hz and " + hertz(top_hz);
    auto high = shown.front(), low = shown.front();
    for (const auto i : shown) {
        if (smooth[i] > smooth[high])
            high = i;
        if (smooth[i] < smooth[low])
            low = i;
    }
    std::string text = pair_name(p) + ": ";
    if (smooth[high] - smooth[low] < 0.1)
        return text + "flat at " + level(smooth[high]) + " " + range + named;
    const auto at = [&](std::size_t i) {
        return std::isfinite(smooth[i]) ? level(smooth[i]) + " at " + hertz(centre[i])
                                        : "silent at " + hertz(centre[i]);
    };
    text += "from " + at(low) + " to " + at(high) + " " + range;
    // The longest run within 1 dB of 0 dB, if it spans a third of an octave.
    std::size_t best_from = 0, best_length = 0;
    for (std::size_t k = 0; k < shown.size();) {
        if (std::abs(smooth[shown[k]]) > 1) {
            ++k;
            continue;
        }
        auto j = k;
        while (j < shown.size() && std::abs(smooth[shown[j]]) <= 1)
            ++j;
        if (j - k > best_length) {
            best_from = k;
            best_length = j - k;
        }
        k = j;
    }
    if (best_length >= 16)
        text += "; within 1 dB of 0 dB from " + hertz(centre[shown[best_from]]) + " to " +
                hertz(centre[shown[best_from + best_length - 1]]);
    // Where the level first falls 6 dB below its highest, each side of it.
    std::string down;
    const double limit = smooth[high] - 6;
    for (auto k = high; k-- > shown.front();)
        if (smooth[k] <= limit) {
            down = hertz(centre[k]);
            break;
        }
    for (auto k = high + 1; k <= shown.back(); ++k)
        if (smooth[k] <= limit) {
            down += (down.empty() ? "" : " and ") + hertz(centre[k]);
            break;
        }
    if (!down.empty())
        text += "; 6 dB below its highest at " + down;
    return text + named;
}
std::string phase_words(const PairResponse& p, const std::vector<double>& edges, int rate) {
    const auto centre = centres(edges);
    std::string text = pair_name(p) + ": group delay";
    bool any = false;
    for (const double f : {1000.0, 100.0}) {
        if (centre.empty() || f > edges.back())
            continue;
        const auto k = nearest_cell(centre, f);
        const double d = p.group_delay_ms[k];
        text += (any ? ", " : " ") +
                (std::isfinite(d) ? seconds(d / 1000) : std::string("not shown (too quiet)")) +
                " at " + hertz(f);
        any = true;
    }
    if (!any)
        text += " not available below the Nyquist frequency";
    text += ", including the first arrival at " +
            seconds(static_cast<double>(p.first_arrival_frame) / rate);
    if (p.phase_from_start)
        text += "; phase and group delay from 5 ms before to 50 ms after the first arrival, "
                "since the decay lasts longer than 0.5 s";
    return text + ".";
}
// What the whole band's energy decay curve shows, then its decay times:
// T30, or T20 where T30 is not given, and EDT, each with why when it is not
// given. An ordinary filter has too little decay range for any of them, and
// one sentence says so.
std::string decay_times_words(const DecayCurve& curve) {
    const auto reason = [&](std::size_t m) { return decay_time_reason(curve, m, 0); };
    // Decay times read in seconds from a tenth of a second up.
    const auto given = [&](std::size_t m) {
        const double s = *curve.times[m].seconds;
        return std::string(decay_intervals[m].name) + " " +
               (s >= 0.0995 ? fixed(s, 2) + " s" : seconds(s));
    };
    constexpr std::size_t edt = 0, t20 = 1, t30 = 2;
    if (std::ranges::all_of(curve.times,
                            [](const DecayTime& t) { return t.issue == DecayIssue::range; }))
        return "No decay times: " + reason(edt) + ", T20 " +
               decibels(decay_intervals[t20].range_db) + " and T30 " +
               decibels(decay_intervals[t30].range_db) + ".";
    std::string text;
    if (curve.times[t30].seconds)
        text = given(t30);
    else if (curve.times[t20].seconds)
        text = given(t20) + " (no T30: " + reason(t30) + ")";
    else
        text = "No T20 or T30: " + reason(t20);
    if (curve.times[edt].seconds)
        return text + "; " + given(edt) + ".";
    return text + "; no EDT: " + reason(edt) + ".";
}
std::string decay_words(const PairResponse& p, int rate) {
    std::string text = pair_name(p) + ": ";
    const auto& broadband = p.decay[0];
    const auto at = [&](std::size_t frames) { return seconds(static_cast<double>(frames) / rate); };
    const double range = broadband.range_db.value_or(0);
    if (broadband.noise_floor == NoiseFloor::found)
        text += "the energy decays " + decibels(range) + " to the noise floor, which it meets at " +
                at(broadband.floor_frames.value_or(broadband.limit_frames));
    else if (broadband.noise_floor == NoiseFloor::indeterminate)
        text += "whether the energy reaches a noise floor is indeterminate, so no decay range is "
                "given; the curve runs to the end at " +
                at(broadband.limit_frames);
    else if (range >= 1)
        text += "the energy decays " + decibels(range) + " before the response ends at " +
                at(broadband.limit_frames);
    else
        text +=
            "the response ends " + at(broadband.limit_frames - p.peak_frame) + " after its peak";
    return text + ". " + decay_times_words(broadband);
}
std::string gain_words(double g) {
    if (g == 1)
        return "";
    if (g == 0)
        return ", gain 0";
    if (g == -1)
        return ", inverted";
    return ", " + level(20 * std::log10(std::abs(g))) + (g < 0 ? ", inverted" : "");
}
} // namespace

const char* decay_issue_name(DecayIssue issue) {
    switch (issue) {
    case DecayIssue::none:
        return "";
    case DecayIssue::silent:
        return "silent";
    case DecayIssue::range:
        return "range";
    case DecayIssue::incomplete:
        return "incomplete";
    case DecayIssue::coverage:
        return "coverage";
    case DecayIssue::end:
        return "end";
    case DecayIssue::linearity:
        return "linearity";
    case DecayIssue::band:
        return "band";
    }
    return "";
}

std::string decay_time_reason(const DecayCurve& curve, std::size_t time, double centre_hz) {
    const auto& t = curve.times.at(time);
    const auto& interval = decay_intervals[time];
    const std::string name = interval.name;
    const double width = interval.upper_db - interval.lower_db;
    switch (t.issue) {
    case DecayIssue::none:
        return "";
    case DecayIssue::silent:
        return "the band is silent";
    case DecayIssue::range:
        return "the decay range is " + beside(curve.range_db.value_or(0), interval.range_db, 0) +
               " dB and " + name + " needs " + decibels(interval.range_db);
    case DecayIssue::incomplete:
        return "the curve ends before it falls to " + decibels(interval.lower_db);
    case DecayIssue::coverage:
        if (!t.fit)
            return "the curve steps across " + name + "'s whole range from one sample to the next";
        return "the curve falls " + beside(t.fit->step_db, decay_largest_step * width, 1) +
               " dB from one sample to the next, and " + name + " allows " +
               fixed(decay_largest_step * width, 1) + " dB";
    case DecayIssue::end:
        return (curve.noise_floor == NoiseFloor::found
                    ? "the noise floor is too close to " + name +
                          "'s range to keep it from shaping the curve there"
                    : "the response's end is too close to " + name +
                          "'s range, so noise or a cut-off there may shape the curve") +
               " (margin " + beside(t.fit ? t.fit->end_margin_db : 0, decay_end_margin_db, 1) +
               " dB, " + fixed(decay_end_margin_db, 0) + " dB needed)";
    case DecayIssue::linearity:
        if (!t.fit || !std::isfinite(t.fit->seconds))
            return "the curve does not fall across " + name + "'s range";
        return "the curve is not a straight fall across " + name + "'s range (non-linearity " +
               beside(t.fit->nonlinearity, decay_most_nonlinearity, 0) + " per mille, at most " +
               fixed(decay_most_nonlinearity, 0) + ")";
    case DecayIssue::band:
        return seconds(t.fit ? t.fit->seconds : 0) + " is too short a decay for the " +
               hertz(centre_hz) + " band filter to measure (bandwidth times decay time under " +
               fixed(decay_least_bandwidth_time, 0) + ")";
    }
    return "";
}

std::string hertz_text(double hz) {
    return hertz(hz);
}
std::string seconds_text(double s) {
    return seconds(s);
}
std::string level_text(double db) {
    return level(db);
}
std::vector<double> cell_centres(const std::vector<double>& edges) {
    return centres(edges);
}
std::vector<double> power_smoothed(const std::vector<float>& magnitude_db, std::ptrdiff_t half) {
    const auto n = static_cast<std::ptrdiff_t>(magnitude_db.size());
    std::vector<double> out(magnitude_db.size());
    for (std::ptrdiff_t i = 0; i < n; ++i) {
        if (half <= 0) {
            out[static_cast<std::size_t>(i)] = magnitude_db[static_cast<std::size_t>(i)];
            continue;
        }
        double sum = 0;
        std::ptrdiff_t count = 0;
        for (auto j = std::max<std::ptrdiff_t>(0, i - half); j <= std::min(n - 1, i + half); ++j) {
            const double v = magnitude_db[static_cast<std::size_t>(j)];
            sum += std::isfinite(v) ? std::pow(10.0, v / 10) : 0;
            ++count;
        }
        out[static_cast<std::size_t>(i)] = db_power(sum / static_cast<double>(count));
    }
    return out;
}

std::string pair_name(const PairResponse& p) {
    return "In " + std::to_string(p.input + 1) + " to Out " + std::to_string(p.output + 1);
}

FilterResponse analyse_response(const Configuration& c, const ResponseOptions& options,
                                const std::atomic<bool>* cancel) {
    if (c.sample_rate <= 0)
        throw std::invalid_argument("response analysis needs a sample rate");
    if ((!c.input_delays.empty() && c.input_delays.size() != c.input_channels) ||
        (!c.output_delays.empty() && c.output_delays.size() != c.output_channels))
        throw std::invalid_argument("response analysis: a delay for each channel or none");
    std::size_t longest = 0;
    for (const auto& path : c.paths) {
        if (!std::ranges::all_of(path.impulse, [](float v) { return std::isfinite(v); }))
            throw std::invalid_argument("response analysis: a sample is not finite");
        for (const auto* routes : {&path.inputs, &path.outputs})
            for (const auto& r : *routes)
                if (!std::isfinite(r.gain))
                    throw std::invalid_argument("response analysis: a route gain is not finite");
        longest = std::max(longest, path.impulse.size());
    }
    const auto delays = [](const std::vector<std::size_t>& d) {
        return d.empty() ? std::size_t{0} : *std::ranges::max_element(d);
    };
    // The transforms take an int size: keep every pair's length below 2^29
    // frames (about 3 hours at 48 kHz), so the transform stays at or below 2^30.
    constexpr std::size_t most_frames = std::size_t{1} << 29;
    const auto in_delay = delays(c.input_delays), out_delay = delays(c.output_delays);
    if (longest > most_frames || in_delay > most_frames - longest ||
        out_delay > most_frames - longest - in_delay) // No sum that could wrap.
        throw std::invalid_argument("response analysis: a response longer than 2^29 frames");
    // Each pair's contributions, by input then output.
    std::map<std::pair<std::size_t, std::size_t>, std::vector<Contribution>> pairs;
    for (std::size_t p = 0; p < c.paths.size(); ++p) {
        std::map<std::size_t, double> in, out;
        for (const auto& r : c.paths[p].inputs) {
            if (r.channel >= c.input_channels)
                throw std::invalid_argument("response analysis: a route names a missing input");
            in[r.channel] += r.gain;
        }
        for (const auto& r : c.paths[p].outputs) {
            if (r.channel >= c.output_channels)
                throw std::invalid_argument("response analysis: a route names a missing output");
            out[r.channel] += r.gain;
        }
        for (const auto& [i, gi] : in)
            for (const auto& [o, go] : out)
                pairs[{i, o}].push_back({p, gi * go});
    }
    FilterResponse result;
    result.sample_rate = c.sample_rate;
    result.cell_edges_hz = cell_edges(c.sample_rate);
    Buffers buffers;
    for (const auto& [key, parts] : pairs) {
        if (result.pairs.size() >= options.max_pairs) {
            ++result.pairs_left_out;
            continue;
        }
        check(cancel);
        result.pairs.push_back(
            analyse_pair(c, key.first, key.second, parts, result.cell_edges_hz, buffers, cancel));
    }
    return result;
}

std::string frequency_summary(const FilterResponse& f, std::size_t pair,
                              const SummarySmoothing& smoothing) {
    const auto& p = f.pairs.at(pair);
    if (p.silent)
        return pair_name(p) + ": silent (every sample is zero).";
    if (f.cell_edges_hz.empty())
        return pair_name(p) + ": no frequencies above 10 Hz at " + std::to_string(f.sample_rate) +
               " Hz.";
    return frequency_words(p, f.cell_edges_hz, smoothing);
}

std::vector<ResponseSummary> response_summaries(const FilterResponse& f,
                                                const SummarySmoothing& smoothing) {
    std::vector<ResponseSummary> out;
    for (std::size_t i = 0; i < f.pairs.size(); ++i) {
        const auto& p = f.pairs[i];
        ResponseSummary s;
        s.pair = i;
        if (p.silent) {
            s.impulse = s.frequency = s.phase = s.decay =
                pair_name(p) + ": silent (every sample is zero).";
        } else if (f.cell_edges_hz.empty()) {
            s.impulse = impulse_words(p, f.sample_rate);
            s.phase = pair_name(p) + ": no frequencies above 10 Hz at " +
                      std::to_string(f.sample_rate) + " Hz.";
            s.decay = decay_words(p, f.sample_rate);
        } else {
            s.impulse = impulse_words(p, f.sample_rate);
            s.phase = phase_words(p, f.cell_edges_hz, f.sample_rate);
            s.decay = decay_words(p, f.sample_rate);
        }
        if (!p.silent)
            s.frequency = frequency_summary(f, i, smoothing);
        out.push_back(std::move(s));
    }
    return out;
}

std::vector<std::string> routing_summary(const FilterResponse& f,
                                         std::span<const std::string> path_names) {
    std::vector<std::string> lines;
    std::size_t paths = 0;
    for (const auto& p : f.pairs)
        paths += p.paths.size();
    lines.push_back(std::to_string(f.pairs.size()) + (f.pairs.size() == 1 ? " pair" : " pairs") +
                    " from " + std::to_string(paths) + (paths == 1 ? " route" : " routes") +
                    (f.pairs_left_out
                         ? ", and " + std::to_string(f.pairs_left_out) + " more pairs not analysed"
                         : "") +
                    ":");
    for (const auto& p : f.pairs) {
        std::string line = pair_name(p) + ":";
        for (std::size_t i = 0; i < p.paths.size(); ++i) {
            const auto& path = p.paths[i];
            line += (i ? "; path " : " path ") + std::to_string(path.index + 1);
            if (path.index < path_names.size() && !path_names[path.index].empty())
                line += " (" + path_names[path.index] + ")";
            line += gain_words(path.gain);
        }
        if (p.delay_frames)
            line += "; delayed " + seconds(static_cast<double>(p.delay_frames) / f.sample_rate) +
                    " (" + std::to_string(p.delay_frames) + " samples)";
        lines.push_back(line);
    }
    return lines;
}
} // namespace convolver
