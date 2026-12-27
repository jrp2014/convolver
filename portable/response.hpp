// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-2: what a filter does from each input to each output, for
// `convolver --inspect --response` and the plug-in windows' display.
// Private (convolver_analysis), not part of the installed library.
// Design: docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md,
// "Computing the analysis".
#pragma once
#include "convolver/engine.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace convolver {
struct ResponseOptions {
    std::size_t max_pairs = 64; // Pairs beyond this are counted, not analysed.
};
// The decay curves: the whole band first, then the octave bands.
inline constexpr std::size_t decay_bands = 8;
inline constexpr std::array<double, decay_bands> decay_band_centres_hz{0,    125,  250,  500,
                                                                       1000, 2000, 4000, 8000};
inline constexpr std::size_t decay_curve_points = 400;
// The frame a decay curve's point k of `points` is taken at: the points are
// spread evenly over [0, limit) and the last is the frame before the limit.
constexpr std::size_t decay_curve_frame(std::size_t k, std::size_t limit,
                                        std::size_t points = decay_curve_points) noexcept {
    if (limit == 0 || points < 2)
        return 0;
    return std::min(limit - 1,
                    static_cast<std::size_t>(static_cast<std::uint64_t>(k) * limit / (points - 1)));
}
inline constexpr std::size_t envelope_columns = 1000;

// Schroeder's backward integral of a band's energy, integrated to where the
// response meets an established noise floor (Lundeby's method) or otherwise to
// its end.
enum class NoiseFloor {
    none,          // Still decaying by more than 3 dB at its last sound.
    found,         // Lundeby's method found where the decay meets the noise.
    indeterminate, // The tail is neither clearly decaying nor an established floor.
};
// EDGE-27: a decay time is measured first, then given only when the curve
// supports it. The measurement is the least-squares line through every
// sample of the curve from the first at or below the interval's upper level
// to the last at or above its lower level; the time is how long that line
// takes to fall 60 dB. Three independent checks decide whether to trust it:
// - reliability: the decay range reaches 10 dB below the lower level
//   (ISO 3382-1), the end margin is at least decay_end_margin_db, and in an
//   octave band the bandwidth times the time is at least 16 (Jacobsen);
// - coverage: the curve reaches the lower level, and no step in level
//   without a sample is larger than decay_largest_step of the interval;
// - linearity: the line falls, and ISO 3382-2 Annex B's non-linearity,
//   1000 (1 - r^2), is at most decay_most_nonlinearity.
// The research behind the rule and its thresholds:
// docs/archive/test-results/2026-12-20-edge-27-decay-times/README.md.
inline constexpr double decay_end_margin_db = 10;
inline constexpr double decay_largest_step = 0.1;
inline constexpr double decay_most_nonlinearity = 10; // Per mille.
inline constexpr double decay_least_bandwidth_time = 16;
// Why a time is not given: the first check that fails, in this order.
enum class DecayIssue {
    none,       // The time is given.
    silent,     // The band has no energy.
    range,      // Reliability: the decay range is under the interval's range_db.
    incomplete, // Coverage: the curve ends before it falls to the lower level.
    coverage,   // Coverage: a step in level without a sample is too large.
    end,        // Reliability: the end margin is too small.
    linearity,  // Linearity: the line does not fall, or the curve is not straight.
    band,       // Reliability: the time is too short for the octave band's filter.
};
// The line fitted for one decay time and the evidence the checks use.
struct DecayFit {
    double seconds = 0;               // The line's fall of 60 dB; infinity when it does not fall.
    std::size_t samples = 0;          // Fitted samples, one a frame.
    double first_db = 0, last_db = 0; // The first and the last fitted sample.
    // The largest step in level that no sample falls in: between successive
    // samples, from the upper level to the first, and from the last to the
    // lower level.
    double step_db = 0;
    double nonlinearity = 0; // 1000 (1 - r^2), per mille.
    // How far the curve at the last fitted sample is above the energy that
    // the response's last tenth, at its mean level, would hold from there to
    // the integration limit: were that tenth a steady noise floor, or the
    // level a cut-off decay stopped at, it could not have moved the curve
    // within the fit by more than about 0.4 dB at 10 dB. Infinity when the
    // last tenth is silent.
    double end_margin_db = 0;
};
struct DecayTime {
    std::optional<double> seconds; // Set only when issue is none.
    DecayIssue issue = DecayIssue::silent;
    // Whenever a line was fitted, trusted or not: the curve reaches the
    // lower level with at least two samples in the interval.
    std::optional<DecayFit> fit;
};
inline constexpr std::size_t decay_times = 3; // EDT, T20, T30.
struct DecayInterval {
    const char* name;
    double upper_db, lower_db; // The levels the line is fitted between.
    double range_db;           // The decay range the time needs: 10 dB below the lower level.
};
inline constexpr std::array<DecayInterval, decay_times> decay_intervals{
    {{"EDT", 0, -10, 20}, {"T20", -5, -25, 35}, {"T30", -5, -35, 45}}};
struct DecayCurve {
    // From the loudest 10 ms to the noise floor (found) or to the last sounding
    // 10 ms (none); empty when the floor is indeterminate.
    std::optional<double> range_db;
    NoiseFloor noise_floor = NoiseFloor::none;
    bool analysed = false;        // False: the band lies above the Nyquist frequency.
    std::size_t limit_frames = 0; // The integration limit; the curve covers [0, limit).
    // Where the decay meets the floor; set only when the floor was found.
    std::optional<std::size_t> floor_frames;
    std::array<DecayTime, decay_times> times; // As decay_intervals.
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
    double peak = 0;          // Signed.
    double first_arrival = 0; // Signed: the sample at first_arrival_frame.
    // Decay curves in dB relative to each band's energy from its onset (its
    // first sample within 20 dB of its peak before the integration limit),
    // decay_curve_points each, evenly over [0, limit_frames) of the band's
    // DecayCurve.
    std::array<std::vector<float>, decay_bands> decay_db;
    std::array<DecayCurve, decay_bands> decay;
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
    std::string impulse, frequency, phase, decay;
};
// The smoothing the Frequency line reads its levels at: a power average over
// `half` cells each side (power_smoothed()), named at the end of the line.
// The command line keeps 1/6 octave, the standard; the plug-in window reads
// at the smoothing its plot shows, so that the words and the plot agree
// (PLUG-122).
struct SummarySmoothing {
    std::ptrdiff_t half = 4;
    std::string name = "1/6-octave smoothing";
};
[[nodiscard]] std::vector<ResponseSummary> response_summaries(const FilterResponse&,
                                                              const SummarySmoothing& = {});
// One pair's Frequency line, as response_summaries() gives it.
[[nodiscard]] std::string frequency_summary(const FilterResponse&, std::size_t pair,
                                            const SummarySmoothing& = {});
[[nodiscard]] std::vector<std::string>
routing_summary(const FilterResponse&, std::span<const std::string> path_names = {});
// A decay time's issue as one word ("coverage"; "" when the time is given),
// and why the time is not given in plain words with the figures that decided
// it ("" when it is given). `time` is decay_intervals' index; `centre_hz`
// is the band's (0 for the whole band).
[[nodiscard]] const char* decay_issue_name(DecayIssue);
[[nodiscard]] std::string decay_time_reason(const DecayCurve&, std::size_t time, double centre_hz);
// A pair's name in the summaries: "In 1 to Out 2" (channels numbered from 1).
[[nodiscard]] std::string pair_name(const PairResponse&);
// EDGE-2 step 7: the summaries' figures, for the windows' axes, readouts
// and findings, so a figure reads the same in the plot and in the text:
// "63.0 Hz", "1.6 kHz"; "2.08 ms", "1.84 s"; "+4.2 dB", "0.0 dB". In the C
// locale's digits whatever locale a host runs with.
[[nodiscard]] std::string hertz_text(double hz);
[[nodiscard]] std::string seconds_text(double s);
[[nodiscard]] std::string level_text(double db);
// The centre of each cell between `edges` (FilterResponse::cell_edges_hz),
// the geometric mean of its two edges.
[[nodiscard]] std::vector<double> cell_centres(const std::vector<double>& edges);
// Smoothing in dB by power average over `half` cells each side of each
// cell (1/48 octave each; 4 is the summaries' 1/6 octave), so the windows
// smooth as the summaries do; none when `half` is 0.
[[nodiscard]] std::vector<double> power_smoothed(const std::vector<float>& magnitude_db,
                                                 std::ptrdiff_t half);
} // namespace convolver
