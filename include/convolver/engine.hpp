// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace convolver {
// ROBUST-6: the limits every part of Convolver checks (the engine, the
// configuration and sound-file readers, saved state, the command-line tools
// and the plug-ins' host side), so what one accepts the others accept too.
inline constexpr int max_sample_rate = 768000;
inline constexpr std::size_t max_channel_count = 256;
inline constexpr std::size_t max_block_frames = std::size_t(1) << 20;
inline constexpr std::size_t max_impulse_frames = std::size_t(1) << 26;
// Each channel's delay in a Configuration; .cfg files allow less (2^24 frames).
inline constexpr std::size_t max_engine_delay_frames = std::size_t(1) << 26;
struct Route {
    std::size_t channel = 0;
    float gain = 1;
};
struct FilterPath {
    std::vector<float> impulse;
    std::vector<Route> inputs, outputs;
};
struct Configuration {
    int sample_rate = 0;
    std::size_t input_channels = 0, output_channels = 0;
    std::uint32_t channel_mask = 0;
    std::vector<std::size_t> input_delays, output_delays;
    std::vector<FilterPath> paths;
};

// EDGE-3: a configuration with one input and one output as it plays on each
// of `channels` channels: its paths and delays repeated for each channel, so
// channel c feeds only output c. Throws std::invalid_argument for any other
// configuration, for no channels or for more than max_channel_count.
// Allocates: not for the audio thread.
Configuration on_each_channel(const Configuration&, std::size_t channels);

// Timing and storage an Engine would have for this configuration and block size,
// computed by the same validation used at construction, without FFT planning or
// spectral allocation. Throws as validate_configuration does.
struct ConfigurationAnalysis {
    std::size_t latency_frames = 0; // Engine::latency_frames()
    std::size_t tail_frames = 0;    // Engine::tail_frames()
    // The longest real transform the stages use (twice the largest block),
    // 0 when the direct sum covers every filter.
    std::size_t fft_frames = 0;
    // Prepared float buffers the engine accounts against its storage limit: block
    // and delay lines, routes, filter/input spectra, overlap and backend transform
    // buffers. Excludes FFT plan internals, allocator overhead and file decoding.
    // The budget includes declared zero padding and counts shared histories and
    // shared filter spectra (paths with the same taps) per path.
    std::size_t accounted_buffer_bytes = 0;
    // Each path's partitions, summed over the stages it reaches.
    std::vector<std::size_t> partitions_per_path;
};
ConfigurationAnalysis analyze_configuration(const Configuration&, std::size_t block_frames = 0);
// Validate dimensions, coefficients and prepared-storage limits without FFT planning.
void validate_configuration(const Configuration&, std::size_t block_frames = 0);
// Validate and return FIR/routing support, excluding latency, without FFT planning.
std::size_t configuration_tail_frames(const Configuration&, std::size_t block_frames = 0);

// The largest |output| any input within full scale can produce through `c`
// (AttenuationEstimate::worst_case_peak), without running the convolution:
// its cost follows the number of taps. 0 for silent routing, and for a
// filter whose taps are all below the smallest normal float: taps that small
// count as zero, as processing reads them (ROBUST-11). Allocates the
// longest impulse's length in doubles: not for the audio thread. Throws as
// validate_configuration does (IO-21).
double worst_case_peak(const Configuration&);

// The historical engine's "optimum attenuation": the gain that keeps output
// within full scale (|sample| <= 1) for input within full scale.
struct AttenuationEstimate {
    // The historical method's figure: the largest |output| expected over the
    // response to uniform white noise in [-1, 1) on every input, ten times
    // the longest impulse long (at least 65536 frames), and -20 log10 of it.
    // Found in closed form, from the distribution of the taps and the
    // spectrum of each output, rather than by filtering noise (PLUG-87).
    // Typical programme peaks, not a bound.
    double noise_peak = 0;
    double noise_attenuation_db = 0;
    // The largest |output| any input within full scale can produce: for each
    // output, the sum over inputs of the absolute taps of the combined
    // input-to-output response (route gains included, delays irrelevant),
    // taps below the smallest normal float counting as zero. Applying worst_case_attenuation_db
    // guarantees no clipping.
    double worst_case_peak = 0;
    double worst_case_attenuation_db = 0;
};
// Validates like the Engine. A zero peak (silent routing) gives 0 dB;
// noise_peak is at most worst_case_peak, and 0 below the smallest normal
// float (such output is flushed to silence while processing). Throws
// std::overflow_error when noise_peak is beyond the largest float
// (coefficients too large for single precision), which only a filter whose
// worst_case_peak is beyond it too can reach: the same decision in every
// build. Reads every tap twice and transforms the output responses whole
// or in windowed blocks of at most 65536 points, each half over the last,
// so it costs more than worst_case_peak() and far less than preparing an
// Engine; it allocates: not for the audio thread.
AttenuationEstimate estimate_attenuation(const Configuration&);

// Backend selected when building the library; strings have static lifetime.
const char* fft_backend_name() noexcept;
const char* fft_backend_version() noexcept;
// The multiply-accumulate kernels engines use on this CPU, chosen once when
// first asked: "AVX2+FMA" or "baseline". Static lifetime.
const char* cpu_kernels_name() noexcept;

// FFTW planner rigour, as the historical engine offered: estimate (no timing),
// measure, patient and exhaustive try progressively more algorithms.
enum class FftPlanning { estimate, measure, patient, exhaustive };
struct FftOptions {
    FftPlanning planning = FftPlanning::estimate;
    bool wisdom_only = false; // Fail if the requested plans are not cached.
    // Upper bound in seconds on each plan's search (FFTW returns the best plan
    // found so far); zero means unlimited. The historical "Take 1 minute" choice
    // was patient with 30 s each for the forward and inverse plans.
    double time_limit_seconds = 0;
};
// FFTW wisdom is process-global. These operations are serialized with planning,
// and must run outside audio processing. Other backends reject wisdom operations.
bool fft_supports_wisdom() noexcept;
void import_fft_wisdom(std::string_view wisdom);
std::string export_fft_wisdom();
// Prepare the forward/inverse plans of every transform size the engine uses
// (one per stage block, whatever the latency; block_frames is checked only);
// no audio or filter is needed. Use measure, patient or exhaustive;
// export_fft_wisdom() then saves accumulated plans. The FftOptions form also
// takes a time limit (wisdom_only must be false).
void tune_fft(std::size_t block_frames, FftPlanning = FftPlanning::patient);
void tune_fft(std::size_t block_frames, FftOptions);

class Engine;
namespace detail {
// PERF-55, for HostProcessor: shift the engine's schedule of spread blocks by
// a part of its largest block chosen from `instance`, and reset it. Output
// stays aligned to input and changes only by float rounding; instances with
// different numbers then do their largest work in different callbacks.
// Instance 0 is unshifted. Returns the shift in frames. portable/engine.cpp.
// Not during processing.
std::size_t stagger_schedule(Engine&, std::uint64_t instance) noexcept;
// PERF-7, for HostProcessor: Engine::process on one buffer for each channel,
// without its checks, so the caller makes them: a prepared engine,
// input_channels() input pointers (or none, for silence), each null for a
// silent channel or holding `frames` finite samples, and output_channels()
// output pointers to `frames` samples each, none overlapping any input.
// Output is bit-identical to Engine::process on the same samples
// interleaved. portable/engine.cpp.
void process_checked(Engine&, std::span<const float* const> input, std::span<float* const> output,
                     std::size_t frames) noexcept;
} // namespace detail

// Prepared single-precision non-uniformly partitioned convolution (PERF-2).
// block_frames is the latency in frames, from 0 to max_block_frames: the
// first taps, up to the first block's output time, are summed directly, and
// the rest by stages of uniform blocks that grow from 64 to 16384 frames
// (portable/partitions.hpp; at most 8192 for a filter whose larger stages
// would pass the storage limit, when those fit), whose larger blocks spread
// their work over the following callbacks. Latencies above twice the largest
// block (32768 frames, or 16384 with the smaller blocks) add a plain delay.
// Construction/destruction must be outside processing and are serialized for
// FFTW planning. Each instance has independent processing state. Construction
// and process() flush subnormal floats to zero while they run (x86-64 and
// AArch64) and restore the calling thread's floating-point mode on return.
class Engine {
  public:
    explicit Engine(const Configuration&, std::size_t block_frames = 0, FftOptions = {});
    ~Engine();
    Engine(Engine&&) noexcept;
    Engine& operator=(Engine&&) noexcept;
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;
    std::size_t input_channels() const noexcept;
    std::size_t output_channels() const noexcept;
    std::size_t latency_frames() const noexcept;
    // FIR/routing support after the last input frame; excludes latency.
    std::size_t tail_frames() const noexcept;
    void reset() noexcept;
    // Exact interleaved frame counts; empty input means silence (drain).
    // Nonempty spans must contain at least frames * channels samples.
    // Input and output must not overlap. No allocation/planning in processing.
    // Once silent input (all samples zero, or empty spans) has outlasted
    // everything that can reach the outputs, silent calls write zeros
    // without convolving, with output bit-identical to processing them.
    // Output zeros are always +0, never -0.
    void process(std::span<const float> input, std::span<float> output, std::size_t frames);

  private:
    friend std::size_t detail::stagger_schedule(Engine&, std::uint64_t) noexcept;
    friend void detail::process_checked(Engine&, std::span<const float* const>,
                                        std::span<float* const>, std::size_t) noexcept;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
} // namespace convolver
