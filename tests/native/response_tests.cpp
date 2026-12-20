// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-2: the response analysis against an independent oracle. The oracle
// sums each pair from the paths itself, evaluates H(f) = sum h[n] e^(-j w n)
// directly in double precision at each cell's frequencies as the design
// defines them (the padded transform's bins inside the cell when there are at
// least four, otherwise four evenly spaced frequencies), forms the same cell
// averages and sums the decay energy directly. Acceptance (the plan's
// "Computing the analysis"): each cell's magnitude within 0.01 dB wherever it
// is within 60 dB of the maximum; a pure delay's group delay within 1e-9 s;
// T30 of an exponential decay of RT60 2.0 s within 2%; first arrival exact to
// the sample; routing sums exact.
#include "require.hpp"
#include "response.hpp"
#include <algorithm>
#include <atomic>
#include <clocale>
#include <cmath>
#include <complex>
#include <cstdio>
#include <exception>
#include <functional>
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
double worst_band_error = 0;      // Seconds, of a slow band's decay time.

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
            require(!p.decay[0].t30_s && !p.decay[0].edt_s, "delayed impulse: no decay time");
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
void decay_times() {
    const int rate = 8000;
    {
        const auto c = mono(rate, decaying_noise(rate, 3.5, 2.0, -400));
        const auto r = convolver::analyse_response(c);
        const auto& p = r.pairs.at(0);
        require(!p.decay[0].noise_floor, "exponential decay: no noise floor");
        require(p.decay[0].t30_s && std::abs(*p.decay[0].t30_s - 2.0) <= 0.04,
                "exponential decay: T30 within 2% of 2.0 s");
        require(p.decay[0].t20_s && std::abs(*p.decay[0].t20_s - 2.0) <= 0.06,
                "exponential decay: T20 within 3% of 2.0 s (fitted over a narrower range)");
        require(p.phase_from_start, "exponential decay: phase from the Start window");
        require(p.decay[0].edt_s && std::abs(*p.decay[0].edt_s - 2.0) <= 0.2,
                "exponential decay: EDT within 10% of 2.0 s (fitted over 10 dB)");
        std::printf("Exponential decay, RT60 2.0 s: T30 %.4f s, T20 %.4f s, EDT %.4f s\n",
                    *p.decay[0].t30_s, *p.decay[0].t20_s, *p.decay[0].edt_s);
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
        for (std::size_t k = 0; k < convolver::decay_curve_points; k += 37) {
            const auto at = k * p.decay[0].limit_frames / (convolver::decay_curve_points - 1);
            if (at >= h.size())
                continue;
            double rest = 0;
            for (auto n = at; n < h.size(); ++n)
                rest += h[n] * h[n];
            const double expected = db(rest / total);
            if (expected > -100)
                require(std::abs(p.decay_db[0][k] - expected) <= 0.01, "decay curve");
        }
        compare(c, p, "exponential decay");
        const auto words = convolver::response_summaries(r).at(0);
        std::array<char, 32> t30{};
        std::snprintf(t30.data(), t30.size(), "broadband T30 %.2f s", *p.decay[0].t30_s);
        require(words.decay.find(t30.data()) != std::string::npos,
                "exponential decay: summary names T30");
    }
    {
        const auto c = mono(rate, decaying_noise(rate, 4.0, 2.0, -80));
        const auto r = convolver::analyse_response(c);
        const auto& d = r.pairs.at(0).decay[0];
        require(d.noise_floor && d.range_db > 70 && d.range_db < 90,
                "noise floor found at about 80 dB");
        require(d.t30_s && std::abs(*d.t30_s - 2.0) <= 0.04,
                "decay over a noise floor: T30 within 2% of 2.0 s");
        std::printf("Over an -80 dB noise floor: T30 %.4f s, range %.1f dB\n", *d.t30_s,
                    d.range_db);
    }
    {
        // A short decay is not measurable, and says why.
        const auto c = mono(rate, decaying_noise(rate, 0.1, 2.0, -400));
        const auto words = convolver::response_summaries(convolver::analyse_response(c)).at(0);
        require(words.decay.find("not measurable (the decay reaches only") != std::string::npos,
                "short decay: not measurable");
    }
}

// EDT, T20 and T30 from each octave band's onset, and each band filter's
// centre. The response sums a decaying cosine at every band's centre: every
// third band decays slowly (RT60 1.0 s), the others fast (0.25 s), so a band
// filter an octave or two off centre would measure a neighbour's decay. The
// fast bands' slow neighbours leak into them about 20 dB down, so only their
// EDT is checked. A noise floor about 90 dB down makes Lundeby's method run.
// With 1,777 frames of silence before it (not a whole number of Lundeby's
// 10 ms intervals) every time stays the same: ISO 3382-1 fits from the onset
// (the review of 10c1f9b found EDT 2.32 s for a 1.0 s decay after 200 ms of
// silence).
void decay_from_onset() {
    const int rate = 48000;
    const double slow = 1.0, fast = 0.25;
    for (std::size_t phase = 0; phase < 3; ++phase) {
        const auto is_slow = [&](std::size_t b) { return (b - 1) % 3 == phase; };
        std::vector<double> decay(static_cast<std::size_t>(2.0 * rate));
        for (std::size_t n = 0; n < decay.size(); ++n) {
            const double t = static_cast<double>(n) / rate;
            for (std::size_t b = 1; b < convolver::decay_bands; ++b)
                decay[n] +=
                    std::cos(2 * std::numbers::pi * convolver::decay_band_centres_hz[b] * t) *
                    std::pow(10.0, -3 * t / (is_slow(b) ? slow : fast));
        }
        std::array<convolver::DecayTimes, convolver::decay_bands> without{};
        for (const std::size_t lead : {std::size_t{0}, std::size_t{1777}}) {
            if (lead > 0 && phase > 0)
                break; // Leading silence is checked once.
            Noise noise(static_cast<unsigned>(13 + lead + phase));
            std::vector<float> taps(lead + decay.size());
            for (std::size_t n = 0; n < taps.size(); ++n)
                taps[n] =
                    static_cast<float>((n >= lead ? decay[n - lead] : 0) + 1e-4 * noise.gaussian());
            const auto r = convolver::analyse_response(mono(rate, taps));
            const auto& p = r.pairs.at(0);
            for (std::size_t b = 0; b < convolver::decay_bands; ++b) {
                const auto& t = p.decay[b];
                require(t.analysed && t.noise_floor, "decay bands: analysed, over a noise floor");
                require(t.edt_s.has_value(), "decay from the onset: EDT measured");
                if (b > 0 && is_slow(b)) {
                    require(t.t20_s && t.t30_s, "decay from the onset: T20 and T30 measured");
                    for (const double time : {*t.edt_s, *t.t20_s, *t.t30_s})
                        worst_band_error = std::max(worst_band_error, std::abs(time - slow));
                    require(std::abs(*t.t30_s - slow) <= 0.01 * slow &&
                                std::abs(*t.t20_s - slow) <= 0.01 * slow &&
                                std::abs(*t.edt_s - slow) <= 0.01 * slow,
                            "decay from the onset: a slow band's times within 1% of 1.0 s");
                } else if (b > 0) {
                    require(std::abs(*t.edt_s - fast) <= 0.2 * fast,
                            "decay from the onset: a fast band's EDT within 20% of 0.25 s");
                }
                if (lead == 0) {
                    without[b] = t;
                    continue;
                }
                const auto same = [](const std::optional<double>& with_lead,
                                     const std::optional<double>& alone) {
                    return with_lead.has_value() == alone.has_value() &&
                           (!alone || std::abs(*with_lead - *alone) <= 0.01 * *alone);
                };
                require(same(t.edt_s, without[b].edt_s) && same(t.t20_s, without[b].t20_s) &&
                            same(t.t30_s, without[b].t30_s),
                        "leading silence leaves the decay times within 1%");
            }
        }
    }
}

// A delay changes no decay measure: a truncated exponential decay (RT60
// 0.15 s, ending 0.1 s in, about 40 dB down, so only T20 applies) and a noise
// decay over a floor give the same times after 1, 240 (5 ms) and 4,801
// frames of silence, in every band
// (jrp's outside review of 1329765 found T20 0.149 s became unmeasurable
// after a 5 ms delay, since the 10 ms intervals started at frame 0).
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
        const auto times = [&](std::size_t lead) {
            Configuration c = mono(rate, *decay);
            c.input_delays = {lead};
            return convolver::analyse_response(c).pairs.at(0).decay;
        };
        const auto alone = times(0);
        require(alone[0].t20_s && std::abs(*alone[0].t20_s - 0.15) < 0.006,
                "decay before a delay: T20 0.15 s");
        require(decay != &floored || alone[0].noise_floor,
                "decay before a delay: Lundeby's method finds the floor");
        for (const std::size_t lead : {std::size_t{1}, std::size_t{240}, std::size_t{4801}}) {
            const auto delayed = times(lead);
            for (std::size_t b = 0; b < convolver::decay_bands; ++b) {
                const auto same = [](const std::optional<double>& x,
                                     const std::optional<double>& y) {
                    return x.has_value() == y.has_value() && (!x || std::abs(*x - *y) <= 1e-9 * *y);
                };
                require(same(delayed[b].edt_s, alone[b].edt_s) &&
                            same(delayed[b].t20_s, alone[b].t20_s) &&
                            same(delayed[b].t30_s, alone[b].t30_s) &&
                            std::abs(delayed[b].range_db - alone[b].range_db) < 1e-9 &&
                            delayed[b].noise_floor == alone[b].noise_floor &&
                            delayed[b].limit_frames == alone[b].limit_frames + lead,
                        "a delay leaves every band's decay times, range and floor the same");
            }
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

// The decay times' fixed acceptance suite: every counterexample the reviews
// of #735 found, each with what the analysis must say. A time is measured,
// then kept only when the decay spans enough above the floor (reliability),
// its samples cover the range (coverage) and lie close to a falling line
// (linearity); otherwise its issue says why. In every case and band, a kept
// time is at most 15 times the response's length: a line through samples
// that cover half of a range cannot be shallower than that.
struct Expect {
    std::optional<double> edt_s, t20_s, t30_s; // Broadband.
    convolver::DecayIssue t20_issue = convolver::DecayIssue::none;
    const char* words = nullptr; // In the broadband decay line.
    double tolerance = 0.05;     // Relative, for the times.
};
void accept(const char* name, int rate, const std::vector<float>& taps, const Expect& expect,
            const std::function<void(const PairResponse&)>& more = {}) {
    const auto r = convolver::analyse_response(mono(rate, taps));
    const auto& p = r.pairs.at(0);
    const double seconds = static_cast<double>(taps.size()) / rate;
    const std::string what = std::string("acceptance: ") + name + ": ";
    for (const auto& band : p.decay)
        for (const auto& time : {band.edt_s, band.t20_s, band.t30_s})
            require(!time || *time <= 15 * seconds, what + "no time beyond 15 times the length");
    const auto& t = p.decay[0];
    const auto near = [&](const std::optional<double>& got, const std::optional<double>& want) {
        return got.has_value() == want.has_value() &&
               (!want || std::abs(*got - *want) <= expect.tolerance * *want);
    };
    const auto shown = [](const std::optional<double>& v) {
        return v ? std::to_string(*v) : std::string("none");
    };
    require(near(t.edt_s, expect.edt_s) && near(t.t20_s, expect.t20_s) &&
                near(t.t30_s, expect.t30_s),
            what + "broadband EDT " + shown(t.edt_s) + ", T20 " + shown(t.t20_s) + ", T30 " +
                shown(t.t30_s));
    require(t.t20_issue == expect.t20_issue,
            what + "T20's issue is " + convolver::decay_issue_name(t.t20_issue));
    if (expect.words) {
        const auto line = convolver::response_summaries(r).at(0).decay;
        require(line.find(expect.words) != std::string::npos, what + line);
    }
    if (more)
        more(p);
}
std::vector<float> impulses(std::size_t frames,
                            std::initializer_list<std::pair<std::size_t, float>> at) {
    std::vector<float> taps(frames, 0);
    for (const auto& [n, v] : at)
        taps[n] = v;
    return taps;
}
void acceptance_suite() {
    using convolver::DecayIssue;
    // Review 1: a 1.0 s noise decay after 200 ms of silence (EDT was 2.32 s).
    {
        const int rate = 8000;
        auto taps = std::vector<float>(1600, 0);
        const auto decay = decaying_noise(rate, 2.5, 1.0, -400);
        taps.insert(taps.end(), decay.begin(), decay.end());
        accept("1.0 s decay after 200 ms of silence", rate, taps, {1.0, 1.0, 1.0});
    }
    // Review 3: a 1 kHz tone decaying with RT60 0.2 s over light noise, and a
    // spike louder than the tone at 0.8 s (the curve read +110 dB, and the
    // 125 Hz and 250 Hz bands gave EDTs of 168 s and 316 s).
    {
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
        accept("late spike", rate, taps, {0.2, {}, {}, DecayIssue::range, "23 dB above the noise"},
               [](const PairResponse& p) {
                   for (const auto& curve : p.decay_db)
                       for (const float level : curve)
                           require(!std::isnan(level) && level < 10,
                                   "acceptance: late spike: the curve stays below +10 dB");
                   require(p.decay[4].t20_s && std::abs(*p.decay[4].t20_s - 0.2) < 0.01,
                           "acceptance: late spike: the tone's 1 kHz band keeps T20 0.2 s");
                   require(!p.decay[1].edt_s && !p.decay[1].t20_s && !p.decay[2].edt_s &&
                               !p.decay[2].t20_s,
                           "acceptance: late spike: no time at 125 Hz and 250 Hz");
               });
    }
    // Review 4: a first arrival 7 dB and 21 dB above a 1.0 s tail (a rule
    // dropped the tail's times). At 7 dB EDT's range is mostly the jump; at
    // 21 dB so is T20's, and T30's samples cover just half of its range.
    for (const double drop_db : {7.0, 21.0}) {
        const int rate = 8000;
        auto taps = decaying_noise(rate, 2.5, 1.0, -400);
        double tail = 0;
        for (std::size_t n = 1; n < taps.size(); ++n)
            tail += static_cast<double>(taps[n]) * taps[n];
        taps[0] = static_cast<float>(std::sqrt(tail * (std::pow(10.0, drop_db / 10) - 1)));
        if (drop_db < 10)
            accept("first arrival 7 dB above the tail", rate, taps, {{}, 1.0, 1.0});
        else
            accept("first arrival 21 dB above the tail", rate, taps,
                   {{}, {}, 1.0, DecayIssue::coverage});
    }
    // jrp, 1329765: a decay truncated 0.1 s in (RT60 0.15 s, about 40 dB down)
    // after a 5 ms delay (T20 0.149 s became unmeasurable).
    {
        const int rate = 48000;
        std::vector<float> taps(240, 0);
        for (std::size_t n = 0; n < static_cast<std::size_t>(0.1 * rate); ++n)
            taps.push_back(
                static_cast<float>(std::pow(10.0, -3 * static_cast<double>(n) / rate / 0.15)));
        accept("truncated 0.15 s decay after 5 ms", rate, taps, {0.15, 0.15, {}});
    }
    // jrp, 1329765 and 4a742bf: a tap and one 60 dB down (it said "reaches
    // only" a range it exceeded).
    accept("two taps 60 dB apart", 48000, impulses(9600, {{0, 1}, {4800, 0.001f}}),
           {{}, {}, {}, DecayIssue::coverage, "jumps across most of its measuring range"});
    // jrp, 4a742bf: four sparse taps in 125 ms (333 s and 2,591 s).
    accept("four taps, 20 dB steps", 48000,
           impulses(6000, {{0, 1}, {2000, 0.1f}, {4000, 0.01f}, {5999, 0.001f}}),
           {{}, {}, {}, DecayIssue::range, "reaches only 10 dB"});
    accept("four taps, uneven", 48000,
           impulses(6000, {{0, 1}, {500, 0.3f}, {3000, 0.03f}, {5900, 0.002f}}),
           {{}, {}, {}, DecayIssue::coverage, "jumps across most of its measuring range"});
    // Review 5: a tap and one 6 dB down 100 ms later (band EDTs of 1.8 s to 77 s).
    accept("two taps 100 ms apart", 48000, impulses(9600, {{0, 1}, {4800, 0.5f}}),
           {{}, {}, {}, DecayIssue::range, "reaches only 6 dB"});
    // Review 5: a direct sound 9 dB above a 1.0 s tail that starts 30 ms
    // later (EDT 2.70 s), and a first sample 10 dB above the tail with no
    // gap (EDT 0.001 s from two samples).
    for (const std::size_t gap : {std::size_t{240}, std::size_t{0}}) {
        const int rate = 8000;
        auto tail = decaying_noise(rate, 2.5, 1.0, -400);
        double energy = 0;
        for (const auto v : tail)
            energy += static_cast<double>(v) * v;
        std::vector<float> taps(gap + 1, 0);
        taps[0] =
            static_cast<float>(std::sqrt(energy * (std::pow(10.0, (gap ? 9 : 10) / 10.0) - 1)));
        taps.insert(taps.end(), tail.begin(), tail.end());
        // The tail's times remain: fitted from 9 or 10 dB down, over less of
        // the noise, so within 10%.
        accept(gap ? "direct 9 dB above a tail 30 ms later" : "first sample 10 dB above the tail",
               rate, taps, {{}, 1.0, 1.0, DecayIssue::none, nullptr, 0.1});
    }
    // jrp, on 4a742bf: a plateau in the range. A tap, 104 ms of noise 120 dB
    // down, then a tap 20 dB down with a quiet tail: the curve sits near -20 dB
    // across T30's range, falling about 0.002 dB across the samples, and a
    // near-perfect line through them gave T30 1,658 s.
    {
        const int rate = 48000;
        Noise noise(23);
        std::vector<float> taps(6000, 0);
        taps[0] = 1;
        for (std::size_t n = 1; n < 5000; ++n)
            taps[n] = static_cast<float>(1e-6 * noise.gaussian());
        taps[5000] = 0.1f;
        for (std::size_t n = 5001; n < taps.size(); ++n) // A quiet, fast tail.
            taps[n] =
                static_cast<float>(1e-3 * std::pow(10.0, -3 * static_cast<double>(n - 5000) / 480));
        accept("plateau at -20 dB", rate, taps,
               {{}, {}, {}, DecayIssue::coverage, "jumps across most of its measuring range"},
               [](const PairResponse& p) {
                   require(
                       p.decay[0].range_db >= 45 && p.decay[0].t30_issue == DecayIssue::coverage,
                       "acceptance: plateau at -20 dB: T30 measured, then refused for coverage");
               });
    }
}

// Jacobsen's limit: a decay too short for the 125 Hz band's bandwidth
// (88 Hz times 50 ms is 4.4, below 16) has no time in that band, while the
// whole band reports one.
void band_limit() {
    const int rate = 16000;
    const auto r = convolver::analyse_response(mono(rate, decaying_noise(rate, 0.3, 0.05, -400)));
    const auto& p = r.pairs.at(0);
    require(p.decay[0].t30_s.has_value(), "short decay: broadband T30 measured");
    require(!p.decay[1].edt_s && !p.decay[1].t20_s && !p.decay[1].t30_s,
            "short decay: no 125 Hz time below Jacobsen's limit");
    require(!p.decay[7].analysed, "16 kHz: the 8 kHz band reaches the Nyquist frequency");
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
                "In 1 to Out 1: first arrival at 2.083 ms, negative; peak at 2.083 ms; falls 60 "
                "dB below the peak by 2.125 ms.",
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
    // The decay line gives the true reason a time is missing: a curve that is
    // not straight, not "the decay reaches only 94 dB" (jrp's outside review
    // of 1329765), and the plain number formatting ignores the locale.
    auto curved = convolver::analyse_response(mono(48000, {1}));
    auto& band = curved.pairs.at(0).decay[0];
    band.range_db = 94;
    band.noise_floor = true;
    band.t20_issue = convolver::DecayIssue::linearity;
    const auto reason = convolver::response_summaries(curved).at(0).decay;
    require(reason == "In 1 to Out 1: reverberation time not measurable (the decay curve is not a "
                      "straight line).",
            "decay summary names the curve's shape: " + reason);
    band.t20_issue = convolver::DecayIssue::range;
    const auto range = convolver::response_summaries(curved).at(0).decay;
    require(range.find("the decay reaches only 94 dB above the noise") != std::string::npos,
            "decay summary names the range: " + range);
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
        decay_times();
        decay_from_onset();
        band_limit();
        acceptance_suite();
        delay_keeps_decay();
        curve_from_onset();
        start_window_phase();
        limits_and_cancellation();
        summaries();
        std::printf("Worst magnitude error against the direct DFT: %.3g dB; worst pure-delay "
                    "group delay error: %.3g s\n",
                    worst_magnitude_error, worst_delay_error);
        std::printf("Worst octave-band decay time error (RT60 1.0 s): %.4f s\n", worst_band_error);
        std::puts("response tests passed");
        return 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "response tests failed: %s\n", e.what());
        return 1;
    }
}
