// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-2: what a filter does from each input to each output, for
// `convolver --inspect --response` and, later, the plug-in windows' display.
// Private (convolver_analysis), not part of the installed library.
// Design: docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md,
// "Computing the analysis".
#pragma once
#include "convolver/engine.hpp"
#include <array>
#include <atomic>
#include <cstddef>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace convolver {
struct ResponseOptions {
    std::size_t max_pairs = 64; // Pairs beyond this are counted, not analysed.
};
// The decay curves and times: the whole band first, then the octave bands.
inline constexpr std::size_t decay_bands = 8;
inline constexpr std::array<double, decay_bands> decay_band_centres_hz{0,    125,  250,  500,
                                                                       1000, 2000, 4000, 8000};
inline constexpr std::size_t decay_curve_points = 400;
inline constexpr std::size_t envelope_columns = 1000;

// ISO 3382-1 decay times from Schroeder's backward integral, integrated to
// where the response meets its noise floor (Lundeby's method) or, with no
// noise floor, to its end. Each time is measured by a least-squares line
// through the curve between its two levels, then kept only when the data
// support it; otherwise it is absent and its issue says why.
enum class DecayIssue : unsigned char {
    none,      // Measured and kept.
    range,     // Reliability: the decay spans too little above the floor or before the
               // end (EDT 20 dB, T20 35 dB, T30 45 dB), or the band is silent.
    end,       // The curve does not fall to the lower level before its limit.
    coverage,  // Coverage: the fitted samples fill fewer than half of ten equal steps of the
               // range (the curve jumps across it, or sits on a plateau in it).
    linearity, // Linearity: the samples are not close to a straight, falling line (r^2
               // below 0.98).
    band,      // Reliability: an octave band's bandwidth times the time is below 16
               // (Jacobsen's limit, below which the band filter's own ringing is measured).
};
// "range", "end", "coverage", "linearity" or "band"; empty for none.
const char* decay_issue_name(DecayIssue);
struct DecayTimes {
    std::optional<double> edt_s, t20_s, t30_s;
    DecayIssue edt_issue = DecayIssue::none, t20_issue = DecayIssue::none,
               t30_issue = DecayIssue::none;
    double range_db = 0;          // How far the decay falls before the floor or the end.
    bool noise_floor = false;     // False: integrated to the end.
    bool analysed = false;        // False: the band lies above the Nyquist frequency.
    double depth_db = 0;          // How far the curve falls from the onset to its last frame.
    std::size_t limit_frames = 0; // The integration limit; the curve covers [0, limit).
};
struct PathResponse {
    std::size_t index = 0; // In Configuration::paths.
    double gain = 0;       // Input route gain times output route gain, sign included.
    // Per cell, -inf where the path is silent; empty when the pair has one path.
    std::vector<float> magnitude_db;
};
// One input to one output: the sum of every path between them with its
// route gains and signs, delayed by the input's and the output's delays.
struct PairResponse {
    std::size_t input = 0, output = 0; // 0-based, as routes number channels.
    std::size_t delay_frames = 0;      // The input's delay plus the output's.
    std::size_t frames = 0;            // Length of the summed response.
    std::size_t transform_frames = 0;  // The padded transform's length.
    bool silent = true;                // Every sample is zero.
    // Per cell. Magnitude is -inf where the response is silent; phase and
    // group delay are NaN where undefined, and group delay is NaN where the
    // magnitude is more than 40 dB below its maximum. Group delay is kept in
    // double precision, to the nanosecond for a long delay.
    std::vector<float> magnitude_db, phase_deg;
    std::vector<double> group_delay_ms;
    // True when the decay lasts longer than 0.5 s after the first arrival:
    // phase and group delay then come from the Start window only, since a
    // diffuse tail's phase is noise-like.
    bool phase_from_start = false;
    // The Impulse view: from 5 ms before the first arrival to 50 ms after it
    // (within the response), and the whole response's envelope in dB below
    // its peak, one column per `envelope_frames_per_column` frames.
    std::size_t start_frame = 0;
    std::vector<float> start;
    double envelope_frames_per_column = 0;
    std::vector<float> envelope_db;
    // The first sample within 20 dB of the peak (ISO 3382-1's onset), the
    // peak, and the end of the last sample within 60 dB of it.
    std::size_t first_arrival_frame = 0, peak_frame = 0, end_60_db_frame = 0;
    double peak = 0; // Signed.
    // Decay curves in dB relative to each band's energy from its onset (its
    // first sample within 20 dB of its peak before the integration limit),
    // decay_curve_points each, evenly over [0, limit_frames) of the band's
    // DecayTimes.
    std::array<std::vector<float>, decay_bands> decay_db;
    std::array<DecayTimes, decay_bands> decay;
    std::vector<PathResponse> paths; // Every path that makes the pair.
};
struct FilterResponse {
    int sample_rate = 0;
    std::vector<double> cell_edges_hz; // 1/48-octave cells from 10 Hz to the Nyquist frequency.
    std::vector<PairResponse> pairs;   // By input, then output.
    std::size_t pairs_left_out = 0;    // Beyond max_pairs.
};
struct ResponseCancelled : std::runtime_error {
    ResponseCancelled() : std::runtime_error("response analysis cancelled") {}
};
// Analyse every pair that a path connects. Checks `cancel` between pairs and
// transforms and throws ResponseCancelled when it is set. Allocates and takes
// time: never on the audio thread. Throws std::invalid_argument for a
// configuration whose routes name channels it does not have.
[[nodiscard]] FilterResponse analyse_response(const Configuration&, const ResponseOptions& = {},
                                              const std::atomic<bool>* cancel = nullptr);

// The Measured line of each view, in plain words. `path_names` describes
// each path (as "hall.wav channel 1") where the caller knows its source.
struct ResponseSummary {
    std::size_t pair = 0; // In FilterResponse::pairs.
    std::string impulse, frequency, phase, decay;
};
[[nodiscard]] std::vector<ResponseSummary> response_summaries(const FilterResponse&);
[[nodiscard]] std::vector<std::string>
routing_summary(const FilterResponse&, std::span<const std::string> path_names = {});
// A pair's name in the summaries: "In 1 to Out 2" (channels numbered from 1).
[[nodiscard]] std::string pair_name(const PairResponse&);
} // namespace convolver
