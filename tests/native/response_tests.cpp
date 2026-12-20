// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-2: the response analysis against an independent oracle. The oracle
// sums each pair from the paths itself, evaluates H(f) = sum h[n] e^(-j w n)
// directly in double precision at each cell's frequencies as the design
// defines them (the padded transform's bins inside the cell when there are at
// least four, otherwise four evenly spaced frequencies), forms the same cell
// averages and sums the decay energy directly. Acceptance (the plan's
// "Computing the analysis"): each cell's magnitude within 0.01 dB wherever it
// is within 60 dB of the maximum; a pure delay's group delay within 1e-9 s;
// first arrival exact to the sample; routing sums exact. This file also holds
// the decay curve to within 0.01 dB of a direct backward sum.
#include "require.hpp"
#include "response.hpp"
#include <algorithm>
#include <atomic>
#include <clocale>
#include <cmath>
#include <complex>
#include <cstdio>
#include <exception>
#include <limits>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

using convolver::Configuration;
using convolver::FilterPath;
using convolver::FilterResponse;
using convolver::PairResponse;
using convolver::Route;
using convolver::test::require;

namespace {
using cplx = std::complex<double>;
double worst_magnitude_error = 0; // dB, over every compared cell.
double worst_delay_error = 0;     // Seconds.
double worst_band_error = 0;      // dB, of a slow band's curve at 0.5 s.

// Noise that is the same on every platform: std::mt19937's output is fixed
// by the standard, but its distributions are not, so libstdc++, libc++ and
// MSVC's library would each draw different noise.
class Noise {
  public:
    explicit Noise(unsigned seed) : engine_(seed) {}
    double uniform() { // In (0, 1).
        return (static_cast<double>(engine_()) + 0.5) / 4294967296.0;
    }
    double gaussian() { // Box and Muller.
        const double r = std::sqrt(-2 * std::log(uniform()));
        return r * std::cos(2 * std::numbers::pi * uniform());
    }

  private:
    std::mt19937 engine_;
};

Configuration mono(int rate, std::vector<float> taps) {
    Configuration c;
    c.sample_rate = rate;
    c.input_channels = c.output_channels = 1;
    c.paths.push_back({std::move(taps), {{0, 1}}, {{0, 1}}});
    return c;
}

// --- The oracle ---------------------------------------------------------------

std::vector<double> oracle_pair(const Configuration& c, std::size_t in, std::size_t out) {
    const auto delay = (c.input_delays.empty() ? 0 : c.input_delays[in]) +
                       (c.output_delays.empty() ? 0 : c.output_delays[out]);
    std::vector<double> h;
    for (const auto& p : c.paths)
        for (const auto& i : p.inputs)
            for (const auto& o : p.outputs) {
                if (i.channel != in || o.channel != out)
                    continue;
                if (h.size() < delay + p.impulse.size())
                    h.resize(delay + p.impulse.size(), 0);
                for (std::size_t n = 0; n < p.impulse.size(); ++n)
                    h[delay + n] += static_cast<double>(i.gain) * static_cast<double>(o.gain) *
                                    static_cast<double>(p.impulse[n]);
            }
    return h;
}
std::size_t oracle_transform(std::size_t frames, int rate) {
    const double wanted = std::max(static_cast<double>(frames),
                                   std::min(8.0 * static_cast<double>(frames), rate / 0.145));
    std::size_t n = 1;
    while (static_cast<double>(n) < wanted)
        n <<= 1;
    return n;
}
// H and the transform of n h[n] at f cycles per sample; exact angles for bins.
struct Value {
    cplx h, g;
};
Value dft_at(const std::vector<double>& h, double cycles) {
    Value v;
    for (std::size_t n = 0; n < h.size(); ++n) {
        const double turns = cycles * static_cast<double>(n);
        const cplx e = std::polar(1.0, -2 * std::numbers::pi * (turns - std::floor(turns)));
        v.h += h[n] * e;
        v.g += static_cast<double>(n) * h[n] * e;
    }
    return v;
}
// At bin k of a size-point grid, from a table of the size roots of unity, so
// each angle is exact: 2 pi ((k n) mod size) / size.
struct Roots {
    std::size_t size = 0;
    std::vector<cplx> table;
};
Value dft_bin(const std::vector<double>& h, std::size_t k, Roots& roots, std::size_t size) {
    if (roots.size != size) {
        roots.size = size;
        roots.table.resize(size);
        for (std::size_t m = 0; m < size; ++m)
            roots.table[m] = std::polar(1.0, -2 * std::numbers::pi * static_cast<double>(m) /
                                                 static_cast<double>(size));
    }
    Value v;
    std::size_t m = 0;
    for (std::size_t n = 0; n < h.size(); ++n) {
        const cplx e = roots.table[m];
        v.h += h[n] * e;
        v.g += static_cast<double>(n) * h[n] * e;
        m = (m + k) % size;
    }
    return v;
}
struct OracleCell {
    double power = 0, delay_frames = std::numeric_limits<double>::quiet_NaN();
    cplx rotated;
};
// Cells evaluated from bins are checked every `stride` cells: the direct DFT
// costs the length for every bin. Every cell evaluated at four frequencies is checked.
std::vector<OracleCell> oracle_cells(const std::vector<double>& h, int rate, std::size_t arrival,
                                     std::size_t stride = 1) {
    Roots roots;
    std::vector<double> edges;
    for (int k = 0; 10 * std::pow(2.0, k / 48.0) < rate / 2.0; ++k)
        edges.push_back(10 * std::pow(2.0, k / 48.0));
    edges.push_back(rate / 2.0);
    const auto size = oracle_transform(h.size(), rate);
    std::vector<OracleCell> cells;
    for (std::size_t c = 0; c + 1 < edges.size(); ++c) {
        const bool top = c + 2 == edges.size();
        std::vector<std::size_t> bins;
        for (std::size_t k = 0; k <= size / 2; ++k) {
            const double f = static_cast<double>(k) * rate / static_cast<double>(size);
            if (f >= edges[c] && (f < edges[c + 1] || (top && f <= edges[c + 1])))
                bins.push_back(k);
        }
        std::vector<std::pair<Value, double>> values; // With cycles per sample.
        if (bins.size() >= 4 && c % stride != 0) {
            cells.push_back({0, std::numeric_limits<double>::quiet_NaN(), {}}); // Not checked.
            continue;
        }
        if (bins.size() >= 4)
            for (const auto k : bins)
                values.emplace_back(dft_bin(h, k, roots, size),
                                    static_cast<double>(k) / static_cast<double>(size));
        else
            for (int j = 0; j < 4; ++j) {
                const double f = edges[c] + (j + 0.5) * (edges[c + 1] - edges[c]) / 4;
                values.emplace_back(dft_at(h, f / rate), f / rate);
            }
        OracleCell cell;
        double numerator = 0;
        for (const auto& [v, cycles] : values) {
            cell.power += std::norm(v.h);
            numerator += (v.g * std::conj(v.h)).real();
            cell.rotated +=
                v.h * std::polar(1.0, 2 * std::numbers::pi * cycles * static_cast<double>(arrival));
        }
        if (cell.power > 0)
            cell.delay_frames = numerator / cell.power;
        cell.power /= static_cast<double>(values.size());
        cells.push_back(cell);
    }
    return cells;
}
double db(double power) {
    return 10 * std::log10(power);
}

// Compare a pair with the oracle: summed response, first arrival, every cell's
// magnitude within 60 dB of the maximum, and the phase and group delay where
// the analysis took them from the whole response.
void compare(const Configuration& c, const PairResponse& p, const char* name) {
    const auto h = oracle_pair(c, p.input, p.output);
    require(h.size() == p.frames, std::string(name) + ": length");
    require(p.transform_frames == oracle_transform(h.size(), c.sample_rate),
            std::string(name) + ": transform size");
    double top = 0;
    for (const auto v : h)
        top = std::max(top, std::abs(v));
    require(p.silent == (top == 0), std::string(name) + ": silence");
    if (top == 0) {
        for (const auto m : p.magnitude_db)
            require(std::isinf(m) && m < 0, std::string(name) + ": silent magnitude");
        return;
    }
    std::size_t arrival = 0;
    while (std::abs(h[arrival]) < 0.1 * top)
        ++arrival;
    require(p.first_arrival_frame == arrival, std::string(name) + ": first arrival");
    for (std::size_t n = 0; n < p.start.size(); ++n)
        require(p.start[n] == static_cast<float>(h[p.start_frame + n]),
                std::string(name) + ": routing sum");
    const std::size_t stride = h.size() > 4096 ? 23 : 1;
    const auto cells = oracle_cells(h, c.sample_rate, arrival, stride);
    require(cells.size() == p.magnitude_db.size(), std::string(name) + ": cell count");
    // With a stride, the maximum is the analysis's own, which the checked cells bound.
    const auto unchecked = [&](std::size_t k) {
        return cells[k].power == 0 && std::isnan(cells[k].delay_frames) && stride > 1;
    };
    double loudest = -std::numeric_limits<double>::infinity();
    for (std::size_t k = 0; k < cells.size(); ++k)
        loudest = std::max(loudest, unchecked(k) ? static_cast<double>(p.magnitude_db[k])
                                                 : db(cells[k].power));
    for (std::size_t k = 0; k < cells.size(); ++k) {
        if (unchecked(k))
            continue;
        const double expected = db(cells[k].power);
        if (expected < loudest - 60)
            continue;
        const double error = std::abs(p.magnitude_db[k] - expected);
        worst_magnitude_error = std::max(worst_magnitude_error, error);
        if (error > 0.01) {
            std::fprintf(stderr, "%s: cell %zu: %.6f dB, oracle %.6f dB\n", name, k,
                         static_cast<double>(p.magnitude_db[k]), expected);
            require(false, std::string(name) + ": magnitude");
        }
        if (p.phase_from_start)
            continue;
        if (expected >= loudest - 40) {
            const double expected_ms = cells[k].delay_frames * 1000 / c.sample_rate;
            require(std::abs(p.group_delay_ms[k] - expected_ms) <=
                        1e-6 + 1e-4 * std::abs(expected_ms),
                    std::string(name) + ": group delay");
        }
        const double phase = std::arg(cells[k].rotated) * 180 / std::numbers::pi;
        double difference = std::abs(p.phase_deg[k] - phase);
        difference = std::min(difference, 360 - difference);
        require(difference < 0.05, std::string(name) + ": phase");
    }
}

// --- Cases ----------------------------------------------------------------------

void delayed_impulse() {
    for (const int rate : {8000, 44100, 48000}) {
        for (const std::size_t delay : {std::size_t{0}, std::size_t{37}, std::size_t{480}}) {
            std::vector<float> taps(delay + 64, 0);
            taps[delay] = 1;
            const auto c = mono(rate, taps);
            const auto r = convolver::analyse_response(c);
            require(r.pairs.size() == 1, "delayed impulse: one pair");
            const auto& p = r.pairs[0];
            compare(c, p, "delayed impulse");
            require(p.peak_frame == delay && p.peak == 1, "delayed impulse: peak");
            for (std::size_t k = 0; k < p.magnitude_db.size(); ++k) {
                require(std::abs(p.magnitude_db[k]) < 1e-9, "delayed impulse: flat at 0 dB");
                const double error =
                    std::abs(p.group_delay_ms[k] / 1000 - static_cast<double>(delay) / rate);
                worst_delay_error = std::max(worst_delay_error, error);
                require(error <= 1e-9, "delayed impulse: group delay within 1e-9 s");
                require(std::abs(p.phase_deg[k]) < 1e-6, "delayed impulse: no phase after arrival");
            }
        }
    }
}

// The same delay applied by the configuration's input and output delays.
void routed_delays() {
    auto c = mono(48000, {0, 1, 0.5f});
    c.input_delays = {20};
    c.output_delays = {5};
    const auto r = convolver::analyse_response(c);
    const auto& p = r.pairs.at(0);
    require(p.delay_frames == 25 && p.first_arrival_frame == 26, "routed delays: arrival");
    compare(c, p, "routed delays");
}

void opposite_taps() {
    const auto c = mono(48000, {1, -1});
    const auto r = convolver::analyse_response(c);
    compare(c, r.pairs.at(0), "opposite taps");
    // A null at 0 Hz: the 10 Hz cell is far below the top.
    require(r.pairs[0].magnitude_db.front() < r.pairs[0].magnitude_db.back() - 60,
            "opposite taps: null at low frequencies");
}

// Zeros on the unit circle at 1 kHz and, with [1, 1], at the Nyquist frequency.
void spectral_nulls() {
    const int rate = 48000;
    const double w = 2 * std::numbers::pi * 1000 / rate;
    for (const auto& taps : {std::vector<float>{1, static_cast<float>(-2 * std::cos(w)), 1},
                             std::vector<float>{1, 1}, std::vector<float>{0.5f, 0, 0, -0.5f}}) {
        const auto c = mono(rate, taps);
        const auto r = convolver::analyse_response(c);
        compare(c, r.pairs.at(0), "spectral null");
    }
}

void silence() {
    auto c = mono(48000, std::vector<float>(100, 0));
    const auto r = convolver::analyse_response(c);
    compare(c, r.pairs.at(0), "silence");
    const auto words = convolver::response_summaries(r);
    require(words.at(0).frequency.find("silent") != std::string::npos, "silence: summary");
    // Two paths that cancel are silent too.
    Configuration twice = mono(48000, {0.25f, -0.5f});
    twice.paths.push_back({{0.25f, -0.5f}, {{0, -1}}, {{0, 1}}});
    const auto cancelled = convolver::analyse_response(twice);
    require(cancelled.pairs.at(0).silent && cancelled.pairs[0].paths.size() == 2,
            "cancelling paths: silent, both paths listed");
    // Each still has its own response (jrp's outside review of 1329765 found
    // both null): the same magnitude, the oracle's.
    const auto& pair = cancelled.pairs[0];
    const auto alone = oracle_pair(mono(48000, {0.25f, -0.5f}), 0, 0);
    const auto cells = oracle_cells(alone, 48000, 0);
    for (const auto& path : pair.paths) {
        require(path.magnitude_db.size() == cells.size(), "cancelling paths: each path's curve");
        for (std::size_t k = 0; k < cells.size(); ++k)
            require(std::abs(path.magnitude_db[k] - db(cells[k].power)) <= 0.01,
                    "cancelling paths: each path's magnitude, the oracle's");
    }
}

// A routed stereo response: true-stereo paths with gains, a signed zero route
// (channel 0 with gain -1), two paths summed into one pair and delays.
void routed_stereo() {
    Noise noise(7);
    const auto taps = [&](std::size_t n) {
        std::vector<float> t(n);
        for (auto& v : t)
            v = static_cast<float>(0.1 * noise.gaussian());
        t[3] = 1;
        return t;
    };
    Configuration c;
    c.sample_rate = 44100;
    c.input_channels = c.output_channels = 2;
    c.input_delays = {0, 3};
    c.output_delays = {11, 0};
    c.paths.push_back({taps(300), {{0, 1}}, {{0, 1}}});
    c.paths.push_back({taps(200), {{0, -1}}, {{1, 0.5f}}}); // "-0": channel 0, inverted.
    c.paths.push_back({taps(250), {{1, 0.75f}}, {{0, 1}}});
    c.paths.push_back({taps(310), {{1, 1}}, {{1, 1}, {0, -0.25f}}}); // Also into In 2 to Out 1.
    const auto r = convolver::analyse_response(c);
    require(r.pairs.size() == 4 && r.pairs_left_out == 0, "routed stereo: four pairs");
    for (const auto& p : r.pairs)
        compare(c, p, "routed stereo");
    const auto& summed = r.pairs[2]; // In 2 to Out 1: paths 3 and 4.
    require(summed.input == 1 && summed.output == 0 && summed.paths.size() == 2 &&
                summed.paths[0].index == 2 && summed.paths[0].gain == 0.75 &&
                summed.paths[1].index == 3 && summed.paths[1].gain == -0.25 &&
                summed.delay_frames == 14,
            "routed stereo: In 2 to Out 1 sums paths 3 and 4");
    // Each path's own magnitude against the oracle.
    for (std::size_t i = 0; i < 2; ++i) {
        Configuration alone = c;
        alone.paths = {c.paths[summed.paths[i].index]};
        if (i == 1)
            alone.paths[0].outputs = {{0, -0.25f}};
        const auto h = oracle_pair(alone, 1, 0);
        std::vector<double> padded(summed.frames, 0);
        std::copy(h.begin(), h.end(), padded.begin());
        const auto cells = oracle_cells(padded, c.sample_rate, 0);
        double loudest = -1e300;
        for (const auto& cell : cells)
            loudest = std::max(loudest, db(cell.power));
        for (std::size_t k = 0; k < cells.size(); ++k)
            if (db(cells[k].power) >= loudest - 60)
                require(std::abs(summed.paths[i].magnitude_db[k] - db(cells[k].power)) <= 0.01,
                        "routed stereo: a path's magnitude");
    }
    require(r.pairs[0].paths.size() == 1 && r.pairs[0].paths[0].magnitude_db.empty(),
            "routed stereo: one path, no path curve");
    const auto routing = convolver::routing_summary(r, std::vector<std::string>{"a.wav channel 1"});
    require(routing.at(0) == "4 pairs from 5 routes:" &&
                routing.at(1) == "In 1 to Out 1: path 1 (a.wav channel 1); delayed 0.249 ms (11 "
                                 "samples)" &&
                routing.at(3) == "In 2 to Out 1: path 3, -2.5 dB; path 4, -12.0 dB, inverted; "
                                 "delayed 0.317 ms (14 samples)",
            "routing summary");
}

// Exponentially decaying noise with RT60 2.0 s, ending in exact zeros
// (no noise floor) or in steady noise 80 dB below its start (Lundeby).
std::vector<float> decaying_noise(int rate, double seconds, double rt60, double floor_db) {
    Noise noise(11);
    std::vector<float> taps(static_cast<std::size_t>(seconds * rate));
    const double floor = std::pow(10.0, floor_db / 20);
    for (std::size_t n = 0; n < taps.size(); ++n) {
        const double t = static_cast<double>(n) / rate;
        taps[n] = static_cast<float>(noise.gaussian() * (std::pow(10.0, -3 * t / rt60)) +
                                     (floor > 0 ? floor * noise.gaussian() : 0));
    }
    return taps;
}
void decay_curves() {
    const int rate = 8000;
    {
        const auto c = mono(rate, decaying_noise(rate, 3.5, 2.0, -400));
        const auto r = convolver::analyse_response(c);
        const auto& p = r.pairs.at(0);
        require(p.decay[0].noise_floor == convolver::NoiseFloor::none && !p.decay[0].floor_frames,
                "exponential decay: no noise floor");
        require(p.phase_from_start, "exponential decay: phase from the Start window");
        // The broadband curve against the energy summed directly to the end,
        // relative to the energy from the onset (the first sample within
        // 20 dB of the peak).
        const auto h = oracle_pair(c, 0, 0);
        double top = 0;
        for (std::size_t n = 0; n < p.decay[0].limit_frames; ++n)
            top = std::max(top, std::abs(h[n]));
        std::size_t onset = 0;
        while (std::abs(h[onset]) < 0.1 * top)
            ++onset;
        double total = 0;
        for (auto n = onset; n < h.size(); ++n)
            total += h[n] * h[n];
        double worst = 0;
        for (std::size_t k = 0; k < convolver::decay_curve_points; k += 37) {
            const auto at = k * p.decay[0].limit_frames / (convolver::decay_curve_points - 1);
            if (at >= h.size())
                continue;
            double rest = 0;
            for (auto n = at; n < h.size(); ++n)
                rest += h[n] * h[n];
            const double expected = db(rest / total);
            if (expected > -100) {
                worst = std::max(worst, std::abs(p.decay_db[0][k] - expected));
                require(std::abs(p.decay_db[0][k] - expected) <= 0.01, "decay curve");
            }
        }
        std::printf("Decay curve against the direct sum: worst error %.2g dB\n", worst);
        compare(c, p, "exponential decay");
        const auto words = convolver::response_summaries(r).at(0);
        require(words.decay.find("the energy decays ") != std::string::npos &&
                    words.decay.find(" before the response ends at 3.50 s") != std::string::npos,
                "exponential decay: summary: " + words.decay);
    }
    {
        const auto c = mono(rate, decaying_noise(rate, 4.0, 2.0, -80));
        const auto r = convolver::analyse_response(c);
        const auto& d = r.pairs.at(0).decay[0];
        require(d.noise_floor == convolver::NoiseFloor::found && d.range_db > 70 &&
                    d.range_db < 90 && d.floor_frames == d.limit_frames,
                "noise floor found at about 80 dB");
        // A 2.0 s decay meets a floor 80 dB down after about 2.7 s.
        require(std::abs(static_cast<double>(d.limit_frames) / rate - 2.67) < 0.2,
                "noise floor: the curve stops where the decay meets it");
        std::printf("Over an -80 dB noise floor: range %.1f dB, to %.2f s\n", *d.range_db,
                    static_cast<double>(d.limit_frames) / rate);
        const auto words = convolver::response_summaries(r).at(0);
        require(words.decay.find("to the noise floor, which it meets at 2.") != std::string::npos,
                "noise floor: summary: " + words.decay);
    }
}

// Each octave band's curve, and each band filter's centre. The response sums
// a decaying cosine at every band's centre: every third band decays slowly
// (RT60 1.0 s), the others fast (0.25 s). A slow band's curve is 30 dB down
// 0.5 s after its onset; a band filter off centre would take in a fast
// neighbour and fall further. A noise floor about 90 dB down makes Lundeby's
// method run in every band.
void band_curves() {
    const int rate = 48000;
    const double slow = 1.0, fast = 0.25;
    for (std::size_t phase = 0; phase < 3; ++phase) {
        const auto is_slow = [&](std::size_t b) { return (b - 1) % 3 == phase; };
        Noise noise(static_cast<unsigned>(13 + phase));
        std::vector<float> taps(static_cast<std::size_t>(3.0 * rate));
        for (std::size_t n = 0; n < taps.size(); ++n) {
            const double t = static_cast<double>(n) / rate;
            double v = 1e-4 * noise.gaussian();
            for (std::size_t b = 1; b < convolver::decay_bands; ++b)
                v += std::cos(2 * std::numbers::pi * convolver::decay_band_centres_hz[b] * t) *
                     std::pow(10.0, -3 * t / (is_slow(b) ? slow : fast));
            taps[n] = static_cast<float>(v);
        }
        const auto r = convolver::analyse_response(mono(rate, taps));
        const auto& p = r.pairs.at(0);
        for (std::size_t b = 1; b < convolver::decay_bands; ++b) {
            const auto& d = p.decay[b];
            require(d.analysed && d.noise_floor == convolver::NoiseFloor::found,
                    "band curves: analysed, over a noise floor");
            // The curve's point nearest 0.5 s after the onset (frame 0).
            const auto k = static_cast<std::size_t>(
                std::lround(0.5 * rate * (convolver::decay_curve_points - 1) /
                            static_cast<double>(d.limit_frames)));
            const double level = p.decay_db[b].at(k);
            if (is_slow(b)) {
                worst_band_error = std::max(worst_band_error, std::abs(level + 30));
                require(std::abs(level + 30) < 1, "band curves: a slow band 30 dB down at 0.5 s");
            } else {
                require(level < -40, "band curves: a fast band more than 40 dB down at 0.5 s");
            }
        }
    }
}

// A delay changes no decay measure: a truncated exponential decay (RT60
// 0.15 s, ending 0.1 s in, about 40 dB down) and a noise decay over a floor
// keep their range, floor and integration limit after 1, 240 (5 ms) and
// 4,801 frames of silence, in every band (jrp's outside review of 1329765
// found a 5 ms delay cost 1 dB of range, since the 10 ms intervals started
// at frame 0).
void delay_keeps_decay() {
    const int rate = 48000;
    std::vector<float> truncated(static_cast<std::size_t>(0.1 * rate));
    for (std::size_t n = 0; n < truncated.size(); ++n)
        truncated[n] =
            static_cast<float>(std::pow(10.0, -3 * static_cast<double>(n) / rate / 0.15));
    // And a noise decay over a floor 60 dB down, which Lundeby's method finds.
    const std::vector<float> floored = decaying_noise(rate, 0.6, 0.15, -60);
    const std::vector<float>& plain = truncated;
    for (const auto* decay : {&plain, &floored}) {
        const auto curves = [&](std::size_t lead) {
            Configuration c = mono(rate, *decay);
            c.input_delays = {lead};
            return convolver::analyse_response(c).pairs.at(0).decay;
        };
        const auto alone = curves(0);
        // The truncated decay drops only 2 dB across its last tenth, so its end
        // is indeterminate; the floored one reaches an established floor.
        require(decay == &floored
                    ? alone[0].noise_floor == convolver::NoiseFloor::found && alone[0].range_db > 30
                    : alone[0].noise_floor == convolver::NoiseFloor::indeterminate &&
                          !alone[0].range_db,
                "decay before a delay: the floor found, or the cut-off end indeterminate");
        for (const std::size_t lead : {std::size_t{1}, std::size_t{240}, std::size_t{4801}}) {
            const auto delayed = curves(lead);
            for (std::size_t b = 0; b < convolver::decay_bands; ++b)
                require(
                    delayed[b].range_db.has_value() == alone[b].range_db.has_value() &&
                        std::abs(delayed[b].range_db.value_or(0) - alone[b].range_db.value_or(0)) <
                            1e-9 &&
                        delayed[b].noise_floor == alone[b].noise_floor &&
                        delayed[b].limit_frames == alone[b].limit_frames + lead &&
                        delayed[b].floor_frames.has_value() == alone[b].floor_frames.has_value(),
                    "a delay leaves every band's range, floor and limit the same");
        }
    }
}

// The curve's 0 dB is the energy from the onset: quiet sound before a click
// (below the 20 dB onset rule) puts the curve's first point above 0 dB, by
// the ratio of the whole energy to the energy from the onset.
void curve_from_onset() {
    const int rate = 48000;
    Noise noise(19);
    std::vector<float> taps(3000, 0);
    for (std::size_t n = 0; n < 1000; ++n)
        taps[n] = static_cast<float>(0.05 * (2 * noise.uniform() - 1));
    for (std::size_t n = 1000; n < taps.size(); ++n)
        taps[n] = static_cast<float>(std::pow(10.0, -3 * static_cast<double>(n - 1000) / 480));
    double whole = 0, from_onset = 0;
    for (std::size_t n = 0; n < taps.size(); ++n) {
        const double e = static_cast<double>(taps[n]) * taps[n];
        whole += e;
        if (n >= 1000)
            from_onset += e;
    }
    const auto r = convolver::analyse_response(mono(rate, taps));
    const auto& p = r.pairs.at(0);
    require(p.first_arrival_frame == 1000, "curve from the onset: the click is the onset");
    require(
        std::abs(p.decay_db[0].at(0) - db(whole / from_onset)) < 0.01,
        "curve from the onset: the first point is the whole energy over the energy from the onset");
}

// A decaying 1 kHz tone over light noise with a spike louder than the tone
// at 0.8 s, which Lundeby's method leaves out with the noise: every curve
// keeps its 0 dB at an onset before its limit (the review of c3640d8 found
// one turned upside down, up to +110 dB).
void late_spike() {
    const int rate = 48000;
    Noise noise(17);
    std::vector<float> taps(2 * static_cast<std::size_t>(rate));
    for (std::size_t n = 0; n < taps.size(); ++n) {
        const double t = static_cast<double>(n) / rate;
        taps[n] = static_cast<float>(0.05 * std::sin(2 * std::numbers::pi * 1000 * t) *
                                         std::pow(10.0, -3 * t / 0.2) +
                                     5.7e-5 * noise.gaussian());
    }
    taps[static_cast<std::size_t>(0.8 * rate)] = 0.6f;
    const auto r = convolver::analyse_response(mono(rate, taps));
    for (const auto& curve : r.pairs.at(0).decay_db)
        for (const float level : curve)
            require(!std::isnan(level) && level < 10, "late spike: the curve stays below +10 dB");
}

// At 16 kHz the 8 kHz band reaches the Nyquist frequency and is not
// analysed; the 4 kHz band is.
void bands_below_nyquist() {
    const int rate = 16000;
    const auto r = convolver::analyse_response(mono(rate, decaying_noise(rate, 0.3, 0.05, -400)));
    const auto& p = r.pairs.at(0);
    require(p.decay[6].analysed && !p.decay[7].analysed && p.decay_db[7].empty(),
            "16 kHz: the 8 kHz band reaches the Nyquist frequency");
}

// A decay longer than 0.5 s: phase and group delay from the Start window. An
// impulse at frame 1000 with a quiet tail starting 60 ms later, outside the
// window: every audible cell's group delay is the impulse's delay and its
// phase is zero.
void start_window_phase() {
    const int rate = 48000;
    std::vector<float> taps(1000 + 2 * rate, 0);
    taps[1000] = 1;
    Noise noise(5);
    for (std::size_t n = 1000 + 60 * 48; n < taps.size(); ++n)
        taps[n] = static_cast<float>(0.0015 * (2 * noise.uniform() - 1));
    const auto r = convolver::analyse_response(mono(rate, taps));
    const auto& p = r.pairs.at(0);
    require(p.phase_from_start && p.first_arrival_frame == 1000, "long decay: Start window");
    std::size_t compared = 0;
    for (std::size_t k = 0; k < p.group_delay_ms.size(); ++k) {
        if (std::isnan(p.group_delay_ms[k]))
            continue;
        ++compared;
        const double error = std::abs(p.group_delay_ms[k] / 1000 - 1000.0 / rate);
        worst_delay_error = std::max(worst_delay_error, error);
        require(error <= 1e-9, "Start window: group delay within 1e-9 s");
        require(std::abs(p.phase_deg[k]) < 1e-6, "Start window: no phase after the arrival");
    }
    require(compared + 10 > p.group_delay_ms.size(),
            "Start window: all but the lowest cells compared");
}

void limits_and_cancellation() {
    Configuration c;
    c.sample_rate = 48000;
    c.input_channels = c.output_channels = 3;
    for (std::size_t i = 0; i < 3; ++i)
        for (std::size_t o = 0; o < 3; ++o)
            c.paths.push_back({{1, 0.5f}, {{i, 1}}, {{o, 1}}});
    const auto r = convolver::analyse_response(c, {.max_pairs = 4});
    require(r.pairs.size() == 4 && r.pairs_left_out == 5, "max_pairs counts the rest");
    std::atomic<bool> cancel{true};
    bool cancelled = false;
    try {
        (void)convolver::analyse_response(c, {}, &cancel);
    } catch (const convolver::ResponseCancelled&) {
        cancelled = true;
    }
    require(cancelled, "cancellation");
    c.paths[0].outputs[0].channel = 3;
    bool refused = false;
    try {
        (void)convolver::analyse_response(c);
    } catch (const std::invalid_argument&) {
        refused = true;
    }
    require(refused, "a route to a missing output is refused");
    // Values the analysis cannot use are refused, not analysed.
    const auto refuses = [](const Configuration& bad) {
        try {
            (void)convolver::analyse_response(bad);
        } catch (const std::invalid_argument&) {
            return true;
        }
        return false;
    };
    auto nan_tap = mono(48000, {1, std::numeric_limits<float>::quiet_NaN()});
    require(refuses(nan_tap), "a sample that is not finite is refused");
    auto infinite_gain = mono(48000, {1});
    infinite_gain.paths[0].inputs[0].gain = std::numeric_limits<float>::infinity();
    require(refuses(infinite_gain), "a route gain that is not finite is refused");
    auto too_long = mono(48000, {1});
    too_long.input_delays = {std::size_t{1} << 29};
    require(refuses(too_long), "a response longer than 2^29 frames is refused");
    // Delays whose sum wraps around are refused too.
    auto wrapping = mono(48000, {1});
    wrapping.input_channels = wrapping.output_channels = 2;
    wrapping.input_delays = {std::numeric_limits<std::size_t>::max() - 10, 0};
    wrapping.output_delays = {20, 0};
    require(refuses(wrapping), "delays whose sum would wrap are refused");
}

void summaries() {
    std::vector<float> taps(200, 0);
    taps[100] = -1;
    taps[101] = 0.5f;
    const auto r = convolver::analyse_response(mono(48000, taps));
    const auto words = convolver::response_summaries(r).at(0);
    require(words.impulse ==
                "In 1 to Out 1: first arrival at 2.083 ms, negative; peak at 2.083 ms, negative; "
                "falls 60 dB below the peak by 2.125 ms.",
            "impulse summary: " + words.impulse);
    require(words.phase.find("group delay") != std::string::npos &&
                words.phase.find("including the first arrival at 2.083 ms") != std::string::npos,
            "phase summary: " + words.phase);
    require(words.frequency.find("between 20 Hz and 20 kHz") != std::string::npos,
            "frequency summary: " + words.frequency);
    const auto flat = convolver::response_summaries(convolver::analyse_response(mono(48000, {1})));
    require(flat.at(0).frequency ==
                "In 1 to Out 1: flat at 0.0 dB between 20 Hz and 20 kHz (1/6-octave smoothing).",
            "flat summary: " + flat.at(0).frequency);
    // The decay line: how far the energy decays, to the floor or the end.
    auto decayed = convolver::analyse_response(mono(48000, {1}));
    auto& band = decayed.pairs.at(0).decay[0];
    band.range_db = 94;
    band.limit_frames = 96000;
    band.floor_frames = 96000;
    band.noise_floor = convolver::NoiseFloor::found;
    require(convolver::response_summaries(decayed).at(0).decay ==
                "In 1 to Out 1: the energy decays 94 dB to the noise floor, which it meets at "
                "2.00 s.",
            "decay summary over a floor: " + convolver::response_summaries(decayed).at(0).decay);
    band.floor_frames.reset();
    band.noise_floor = convolver::NoiseFloor::none;
    require(convolver::response_summaries(decayed).at(0).decay ==
                "In 1 to Out 1: the energy decays 94 dB before the response ends at 2.00 s.",
            "decay summary to the end: " + convolver::response_summaries(decayed).at(0).decay);
    // Under a locale with decimal commas, as some hosts run, the summaries
    // keep their points. Machines without such a locale skip this.
    for (const char* name : {"de_DE.UTF-8", "de_DE.utf8", "de_DE", "German_Germany.1252"}) {
        if (std::setlocale(LC_NUMERIC, name) == nullptr)
            continue;
        const auto local = convolver::response_summaries(r).at(0).impulse;
        std::setlocale(LC_NUMERIC, "C");
        require(local == words.impulse, "summaries ignore the locale: " + local);
        std::printf("Summaries checked under the %s locale\n", name);
        break;
    }
}
} // namespace

int main() {
    try {
        delayed_impulse();
        routed_delays();
        opposite_taps();
        spectral_nulls();
        silence();
        routed_stereo();
        decay_curves();
        band_curves();
        bands_below_nyquist();
        late_spike();
        delay_keeps_decay();
        curve_from_onset();
        start_window_phase();
        limits_and_cancellation();
        summaries();
        std::printf("Worst magnitude error against the direct DFT: %.3g dB; worst pure-delay "
                    "group delay error: %.3g s\n",
                    worst_magnitude_error, worst_delay_error);
        std::printf("Worst octave-band curve error (30 dB at 0.5 s): %.2f dB\n", worst_band_error);
        std::puts("response tests passed");
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "response tests failed: %s\n", e.what());
        return 1;
    }
}
