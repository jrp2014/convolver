// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "convolver/engine.hpp"
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace convolver {
struct AudioInfo {
    int sample_rate = 0;
    std::size_t channels = 0;
};
// RAW streams have no header: the rate and channel count are given explicitly.
using RawSpec = AudioInfo;
// Sample types. 8-bit PCM is unsigned in the WAV family (wav, rf64, w64) and
// signed in the other containers; the other integer types are signed.
enum class SampleType { pcm8, pcm16, pcm24, pcm32, float32, float64 };
// Output containers. rf64, w64 and caf have no 4 GiB size limit; flac is
// lossless compression (8, 16 and 24 bits only); raw is headerless and
// little-endian, with no 8-bit type.
enum class Container { wav, rf64, w64, aiff, caf, flac, raw };
struct OutputEncoding {
    Container container = Container::wav;
    SampleType sample = SampleType::float32;
    friend bool operator==(const OutputEncoding&, const OutputEncoding&) = default;
};
// Whether a container can hold a sample type (for example, flac has no float).
bool supported(OutputEncoding) noexcept;
// Whether the libsndfile this build uses can write a container. Only flac can
// be missing: libsndfile builds without its external libraries leave it out.
bool available(Container) noexcept;
// Whether a file's content is a sound file, whatever the file is called:
// libsndfile recognises it, or it starts with an unmistakable container marker
// (WAV, RF64, BW64, W64, AIFF, CAF, AU, FLAC, Ogg). True also for a header that
// cannot be read (a damaged one, or a codec this build lacks). Only regular
// files are opened, so a named pipe, a directory or a missing file is false.
// A bare MPEG frame sync or an MPC 2000 marker is not enough: sample data
// matches them too often.
bool sound_file_header(const std::filesystem::path&);
// Bits of an integer sample type, or zero for float types.
unsigned container_bits(SampleType) noexcept;
// How the samples of a RAW stream are stored: pcm16, pcm24, pcm32, float32 or
// float64, little- or big-endian. Integers are scaled by 2^-(bits-1).
struct RawEncoding {
    SampleType sample = SampleType::float32;
    bool big_endian = false;
    friend bool operator==(const RawEncoding&, const RawEncoding&) = default;
};
// The names ffmpeg and sox use: s16le, s24le, s32le, f32le, f64le, or the same
// ending in be. parse_raw_encoding returns nothing for any other name.
std::optional<RawEncoding> parse_raw_encoding(std::string_view) noexcept;
// Throws std::invalid_argument for pcm8, which raw streams do not have.
std::string raw_encoding_name(RawEncoding);

// Integer quantization, shared by every integer output format. With B
// significant (valid) bits, samples are scaled by 2^(B-1), offset by the dither
// (in LSBs of B bits) and the noise-shaping feedback, rounded to nearest with
// ties toward +infinity, then clipped to [-2^(B-1), 2^(B-1) - 1].
// - none: plain rounding.
// - rectangular: uniform dither in [-0.5, 0.5) LSB.
// - triangular: independent TPDF dither, sum of two uniforms, in (-1, 1) LSB.
// - triangular_highpass: the historical engine's "Triangular" choice, the
//   per-channel difference of successive uniform values, also in (-1, 1) LSB.
// Dither comes from a seeded generator consumed in interleaved sample order, so
// output depends only on the seed, channel count and sample sequence, not on how
// the stream is split into write calls.
// The command line offers none, triangular and triangular_highpass, with
// triangular by default below 20 significant bits (portable/dither_advice.hpp).
enum class Dither { none, rectangular, triangular, triangular_highpass };
// The historical engine's error-feedback noise shapers. Each subtracts a fixed
// FIR combination of the channel's previous quantization errors, H = sum c_k
// e[n-k], before rounding, so the total error spectrum is E(z)(1 - sum c_k z^-k):
// - simple: c = {1}, first-order high-pass.
// - second_order: c = {1.287, -0.651}.
// - third_order: c = {1.329, -0.735, 0.0646}.
// - ninth_order: nine coefficients from 2.203 (psychoacoustically weighted).
// - sony_sbm: twelve coefficients from 1.47933 ("Pseudo Sony SBM").
// The fed-back error is the rounding error including dither, taken before
// clipping, so it stays bounded and the shaper cannot run away after overload.
// The command line offers none, simple, third_order and ninth_order.
enum class NoiseShaping { none, simple, second_order, third_order, ninth_order, sony_sbm };
struct QuantizationOptions {
    Dither dither = Dither::none;
    std::uint64_t seed = 0;
    NoiseShaping noise_shaping = NoiseShaping::none;
    // Significant bits in each integer sample, 8 up to the container size; zero
    // means the whole container. Fewer bits are stored left-justified, with the
    // low bits zero, in a WAVE_FORMAT_EXTENSIBLE file declaring them as
    // wValidBitsPerSample (for example 20 valid bits in a 24-bit container).
    unsigned valid_bits = 0;
};
// The most, in steps of the B-bit output, that rounding, dither and noise
// shaping can move a sample that does not clip: H = (1 + S)(1/2 + D) + 1/2, with
// D the dither's largest value (0, 1/2 for rectangular, 1 for either
// triangular) and S the sum of the shaper's coefficient magnitudes. Output never
// clips while every sample stays within +-(1 - H / 2^(B-1)); the last half step
// is margin. valid_bits does not affect H. Throws on an unknown dither or shaper.
double quantization_headroom(const QuantizationOptions&);
class Quantizer {
  public:
    // bits: significant bits, 8 to 32. Throws on invalid channels, bits or options.
    // options.valid_bits is the writer's, not the quantizer's: give the
    // valid bits as `bits` here (AudioWriter does).
    Quantizer(std::size_t channels, unsigned bits, QuantizationOptions = {});
    // IO-22: moving takes the storage and leaves the source with no channels,
    // so a Quantizer moved from writes zeros until it is assigned again,
    // rather than indexing storage it no longer has. Moves do not allocate.
    Quantizer(Quantizer&&) noexcept;
    Quantizer& operator=(Quantizer&&) noexcept;
    Quantizer(const Quantizer&) = default;
    Quantizer& operator=(const Quantizer&) = default;
    ~Quantizer() = default;
    // Sizes must match and hold complete frames. Results lie in the B-bit range.
    // NaN quantizes to zero; neither NaN nor infinity disturbs the shaper state.
    void quantize(std::span<const float> interleaved, std::span<std::int32_t> out) noexcept;
    // Back to the state after construction; neither call allocates.
    void reset() noexcept;
    unsigned bits() const noexcept {
        return bits_;
    }
    // DIAG-5: samples of this channel (from 0) that fell outside the B-bit
    // range and were clipped since construction or reset(), counting
    // infinities but not NaN. A sample that rounds to exactly the largest or
    // smallest value is not clipped.
    std::uint64_t clipped(std::size_t channel) const noexcept {
        return channel < clipped_.size() ? clipped_[channel] : 0;
    }

  private:
    float uniform() noexcept;
    float dither() noexcept;
    std::size_t channels_, channel_ = 0;
    unsigned bits_;
    double scale_, low_, high_;
    QuantizationOptions options_;
    std::uint64_t state_;
    std::vector<float> previous_;
    std::vector<double> coefficients_, errors_; // errors_: channels x order, newest first
    std::vector<std::uint64_t> clipped_;        // One count per channel.
};
// Optional container metadata, for the WAV and RF64 containers only.
struct OutputMetadata {
    // WAVE speaker positions (bit 0 front left ... bit 17 top back right), one
    // set bit per channel in channel order. Zero leaves the speakers unspecified
    // and writes the same file as before. A nonzero mask writes
    // WAVE_FORMAT_EXTENSIBLE; it needs WAV or RF64 output, known bits only and
    // as many bits as channels, and is checked before the output is opened.
    std::uint32_t channel_mask = 0;
};
// Speaker bits libsndfile can label in WAVE_FORMAT_EXTENSIBLE (bits 0 to 17).
inline constexpr std::uint32_t known_speaker_bits = 0x3ffff;
class AudioReader {
  public:
    // A RawSpec reads a headerless stream with the given encoding; without
    // one, the file's own header describes it and the encoding is ignored.
    explicit AudioReader(const std::filesystem::path&, std::optional<RawSpec> = {},
                         RawEncoding = {});
    ~AudioReader();
    // After a move the source reports zero rate and channels and no frame count.
    // read() throws std::logic_error until reassigned. close() does nothing.
    AudioReader(AudioReader&&) noexcept;
    AudioReader& operator=(AudioReader&&); // Closes its own file first, which can throw.
    AudioReader(const AudioReader&) = delete;
    AudioReader& operator=(const AudioReader&) = delete;
    AudioInfo info() const noexcept;
    // Frame count the file declares, when known (never for streams). Reading may
    // still fail earlier on a damaged file.
    std::optional<std::size_t> declared_frames() const noexcept;
    std::size_t read(std::span<float> interleaved);
    void close();

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
class AudioWriter {
  public:
    // Every integer sample type is quantized by Quantizer with these options;
    // float types reject dither, noise shaping and valid bits. Valid bits below
    // the container size need the WAV container, speaker masks WAV or RF64.
    AudioWriter(const std::filesystem::path&, AudioInfo, OutputEncoding, QuantizationOptions = {},
                OutputMetadata = {});
    ~AudioWriter();
    // After a move the source reports no clipping counts.
    // write() throws std::logic_error until reassigned. close() does nothing.
    AudioWriter(AudioWriter&&) noexcept;
    AudioWriter& operator=(AudioWriter&&); // Closes its own file first, which can throw.
    AudioWriter(const AudioWriter&) = delete;
    AudioWriter& operator=(const AudioWriter&) = delete;
    void write(std::span<const float> interleaved);
    void close();
    // DIAG-5: for integer sample types, the samples of each channel that
    // Quantizer clipped so far (Quantizer::clipped()); empty for float
    // types, which the writer never clips.
    std::vector<std::uint64_t> clipped_samples() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
// Stream properties a configuration must match; zero means unspecified. The
// historical engine also selected list entries by the output format the
// playback device accepted, which output_channels reproduces.
struct ConfigurationSelection {
    int sample_rate = 0;
    std::size_t input_channels = 0, output_channels = 0;
    // How headerless .pcm and .raw filters in a .cfg are stored. They are always
    // mono at the configuration's rate; the default, little-endian float32, is
    // what DRC and BruteFIR write.
    RawEncoding raw_filter_encoding{};
};

// IR audio file, legacy .cfg, or configuration list. A list selects the first
// entry matching every specified property. A sound file has as many outputs as
// inputs. Only when nothing matches, and inputs are given (2 or more) with
// outputs omitted or as many, the first filter with one input and one output
// is returned laid out on each channel (on_each_channel()), or a four-channel
// IR file on two inputs as true stereo, LL, LR, RL, RR (EDGE-3).
// raw_filters receives the selected configuration's IR files that were read as
// headerless raw filters, with selection.raw_filter_encoding. source_paths
// receives every file the filter names, canonical where it can be: each list
// and configuration and every IR they name, those of entries not chosen
// included (IO-25: after the chosen entry too), so a caller can refuse to
// write over any of them. An entry that is not chosen may be missing.
Configuration load_configuration(const std::filesystem::path&, const ConfigurationSelection&,
                                 std::vector<std::filesystem::path>* source_paths = nullptr,
                                 std::vector<std::filesystem::path>* raw_filters = nullptr);
Configuration load_configuration(const std::filesystem::path&, int expected_rate = 0,
                                 std::size_t expected_inputs = 0,
                                 std::vector<std::filesystem::path>* source_paths = nullptr);
const char* sndfile_version() noexcept;
} // namespace convolver
