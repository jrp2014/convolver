// SPDX-License-Identifier: GPL-2.0-or-later
#include "convolver/io.hpp"
#include "advice.hpp"
#include "audio_output.hpp"
#include "bytes.hpp"
#include "denormals.hpp"
#include "immortal.hpp"
#include "sound_files.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <sndfile.h>
#include <stdexcept>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <system_error>
#include <utility>
#include <vector>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#else
#include <unistd.h>
#endif

namespace convolver {
namespace {
// DIAG-29: a sound file that failed after it opened, with libsndfile's or
// the system's words in the cause.
detail::AdvisedError<std::runtime_error> read_error(const std::filesystem::path& path,
                                                    std::string_view reason, bool closing = false) {
    return detail::AdvisedError<std::runtime_error>(detail::read_failure(path, reason, closing));
}
// Standard output goes to another program (a pipe or socket), not a file
// or device.
bool stdout_is_pipe() noexcept {
#ifdef _WIN32
    struct _stat64 status{};
    return _fstat64(1, &status) == 0 && (status.st_mode & _S_IFMT) == _S_IFIFO;
#else
    struct stat status{};
    return fstat(1, &status) == 0 && (S_ISFIFO(status.st_mode) || S_ISSOCK(status.st_mode));
#endif
}
detail::AdvisedError<std::runtime_error>
write_error(const std::filesystem::path& path, std::string_view reason, bool closing = false) {
    const auto system = detail::system_words(reason);
    if (path == "-" && !stdout_is_pipe())
        return detail::AdvisedError<std::runtime_error>(
            {.problem = closing
                            ? "cannot finish writing the audio to standard output"
                            : "cannot write the audio to standard output: writing stopped part way",
             .cause = "The system reported a fault while writing it" + system + ".",
             .fix =
                 "Check that the disk or device that standard output is sent to has room and still "
                 "accepts data, then run the command again."});
    if (path == "-")
        return detail::AdvisedError<std::runtime_error>(
            {.problem = closing
                            ? "cannot finish writing the audio to standard output"
                            : "cannot write the audio to standard output: writing stopped part way",
             .cause = "The system reported a fault while writing it" + system +
                      ", most often because the program reading it stopped.",
             .fix =
                 "Check that the next program in the command is still running and reads all of the "
                 "audio, then run the command again."});
    const auto name = detail::utf8_string(path);
    return detail::AdvisedError<std::runtime_error>(
        {.problem = closing ? "cannot finish writing audio output " + name
                            : "cannot write audio output " + name + ": writing stopped part way",
         .cause = (closing ? "The system reported a fault as the file was finished"
                           : "The system reported a fault while writing it") +
                  system + ".",
         .fix = "Check that the disk has room and the folder is still writable and connected, "
                "then run the command again."});
}
// WAVE speaker bit -> libsndfile channel-map value. The enumerations differ in
// order (front left is SF_CHANNEL_MAP_LEFT, not SF_CHANNEL_MAP_FRONT_LEFT).
constexpr std::array<int, 18> speaker_map{SF_CHANNEL_MAP_LEFT,
                                          SF_CHANNEL_MAP_RIGHT,
                                          SF_CHANNEL_MAP_CENTER,
                                          SF_CHANNEL_MAP_LFE,
                                          SF_CHANNEL_MAP_REAR_LEFT,
                                          SF_CHANNEL_MAP_REAR_RIGHT,
                                          SF_CHANNEL_MAP_FRONT_LEFT_OF_CENTER,
                                          SF_CHANNEL_MAP_FRONT_RIGHT_OF_CENTER,
                                          SF_CHANNEL_MAP_REAR_CENTER,
                                          SF_CHANNEL_MAP_SIDE_LEFT,
                                          SF_CHANNEL_MAP_SIDE_RIGHT,
                                          SF_CHANNEL_MAP_TOP_CENTER,
                                          SF_CHANNEL_MAP_TOP_FRONT_LEFT,
                                          SF_CHANNEL_MAP_TOP_FRONT_CENTER,
                                          SF_CHANNEL_MAP_TOP_FRONT_RIGHT,
                                          SF_CHANNEL_MAP_TOP_REAR_LEFT,
                                          SF_CHANNEL_MAP_TOP_REAR_CENTER,
                                          SF_CHANNEL_MAP_TOP_REAR_RIGHT};
static_assert(known_speaker_bits == (1u << speaker_map.size()) - 1);
void validate_speakers(std::uint32_t mask, std::size_t channels, Container container) {
    if (!mask)
        return;
    if (container == Container::raw)
        throw std::invalid_argument("a speaker map needs WAV or RF64 output; RAW has no header");
    // IO-5: libsndfile writes no labels in W64 or FLAC, and in CAF and AIFF only
    // Apple layouts whose surround speakers are neither WAVE's back nor side
    // ones (FFmpeg reads 0x3F written there as 5.1 with side speakers), so
    // those refuse a map rather than change its meaning.
    if (container != Container::wav && container != Container::rf64)
        throw std::invalid_argument(
            "a speaker map needs WAV or RF64 output; libsndfile cannot write speaker labels in "
            "W64 or FLAC, and CAF and AIFF layouts cannot keep WAVE's back and side speakers "
            "apart");
    if (mask & ~known_speaker_bits)
        throw std::invalid_argument("speaker mask has unknown speaker bits (only 0x3ffff are "
                                    "defined): 0x" +
                                    [&] {
                                        char text[9];
                                        std::snprintf(text, sizeof text, "%x", mask);
                                        return std::string(text);
                                    }());
    if (std::cmp_not_equal(std::popcount(mask), channels))
        throw std::invalid_argument("speaker mask names " + std::to_string(std::popcount(mask)) +
                                    " speakers for " + std::to_string(channels) +
                                    " output channels");
}
// libsndfile always declares every container bit valid, and labels speakers by
// channel count when given no map. Record fewer bits and the requested mask.
void write_extensible(const std::filesystem::path& path, unsigned bits, std::uint32_t mask) {
    const auto format = detail::declared_extensible(path);
    if (!format)
        throw std::runtime_error("audio output " + detail::utf8_string(path) +
                                 " has no WAVE_FORMAT_EXTENSIBLE header for its valid bits");
    std::fstream file(path, std::ios::binary | std::ios::in | std::ios::out);
    file.seekp(static_cast<std::streamoff>(format->valid_bits_offset));
    // wValidBitsPerSample, then dwChannelMask.
    std::array<char, 6> value{};
    value[0] = static_cast<char>(bits & 255);
    value[1] = static_cast<char>(bits >> 8);
    for (unsigned i = 0; i < 4; ++i)
        value[2 + i] = static_cast<char>((mask >> (8 * i)) & 255);
    file.write(value.data(), value.size());
    file.close();
    if (!file)
        throw std::runtime_error("cannot record valid bits in " + detail::utf8_string(path));
}
void validate_raw_stdin(std::size_t frame_bytes) {
    // On a seekable descriptor libsndfile reports a whole-frame count, which
    // can conceal trailing bytes if a read ends exactly at that frame count.
#ifdef _WIN32
    struct _stat64 status{};
    if (_fstat64(0, &status) != 0 || (status.st_mode & _S_IFMT) != _S_IFREG)
        return;
    const auto position = _lseeki64(0, 0, SEEK_CUR);
#else
    struct stat status{};
    if (fstat(0, &status) != 0 || !S_ISREG(status.st_mode))
        return;
    const auto position = lseek(0, 0, SEEK_CUR);
#endif
    if (position < 0 || status.st_size < position ||
        static_cast<std::uint64_t>(status.st_size - position) % frame_bytes)
        throw detail::AdvisedError<std::runtime_error>(detail::raw_incomplete_frame());
}
SNDFILE* open(const std::filesystem::path& path, int mode, SF_INFO& info) {
    if (path == "-") {
        if ((info.format & SF_FORMAT_TYPEMASK) != SF_FORMAT_RAW)
            throw std::invalid_argument(
                mode == SFM_READ
                    ? "reading audio from standard input ('-') needs --raw-input RATE CHANNELS: "
                      "a pipe carries headerless samples (little-endian float32 unless "
                      "--raw-format says otherwise), so the sample rate and channel count "
                      "must be given on the command line"
                    : "writing audio to standard output ('-') needs a raw output format such "
                      "as --output-format raw-float: a file header cannot be completed on a "
                      "pipe");
        const int fd = mode == SFM_READ ? 0 : 1;
#ifdef _WIN32
        if (_setmode(fd, _O_BINARY) == -1)
            throw std::runtime_error("cannot set standard stream to binary mode");
#endif
        return sf_open_fd(fd, mode, &info, SF_FALSE);
    }
#ifdef _WIN32
    return sf_wchar_open(path.c_str(), mode, &info);
#else
    return sf_open(path.c_str(), mode, &info);
#endif
}
// libsndfile writes the last open failure, and some of its open steps, to
// globals, so opens are serialized together with reading that failure:
// LV2 instances load filter files on several worker threads at once. Other
// code in the same process that uses libsndfile is beyond this lock.
// ROBUST-21: never destroyed, as a filter may load on a host's thread while
// the process exits.
std::mutex& opening() {
    static detail::Immortal<std::mutex> lock;
    return lock.get();
}
SNDFILE* open_or_throw(const std::filesystem::path& path, int mode, SF_INFO& info,
                       const std::string& action) {
    const std::lock_guard lock(opening());
    SNDFILE* file = open(path, mode, info);
    if (!file) {
        // DIAG-2: the problem, then why and what to do, in place of
        // libsndfile's own words ("System error : No such file or
        // directory."), which the cause keeps only when nothing better is
        // known. sf_error() gives libsndfile's detailed codes, which include
        // the public ones.
        const int code = sf_error(nullptr);
        const std::string library = sf_strerror(nullptr);
        detail::Advice a{.problem = action + " " + detail::utf8_string(path)};
        std::error_code ec;
        const auto folder =
            path.has_parent_path() ? path.parent_path() : std::filesystem::path(".");
        if (path == "-") {
            a.cause = "libsndfile could not use the standard stream: " + library;
            a.fix = "Check the command the stream comes from or goes to.";
        } else if (mode == SFM_WRITE && !detail::windows_path_length_problem(path).empty()) {
            // IO-13: first, as such a path's folder may exist yet be out of
            // reach too.
            a.cause = detail::windows_path_length_problem(path);
            a.fix = detail::windows_path_length_fix;
        } else if (mode == SFM_WRITE && !std::filesystem::is_directory(folder, ec) &&
                   ec == std::errc::no_such_file_or_directory) {
            a.cause = "Its folder " + detail::utf8_string(folder) + " does not exist.";
            a.fix = "Create the folder, or choose an output in an existing folder.";
        } else if (mode == SFM_WRITE) {
            a.cause = "The system refused to create it" + detail::system_words(library) + ".";
            a.fix = "Check that the folder is writable and that the file is not open in "
                    "another program, or choose another place.";
        } else if (auto failure = detail::open_failure(path);
                   failure && !std::filesystem::exists(path, ec)) {
            // ROBUST-14: beneath a folder that may not be searched, whether
            // the file is there cannot be told.
            a.cause = std::move(failure->cause);
            a.fix = std::move(failure->fix);
        } else if (!std::filesystem::exists(path, ec)) {
            a.cause = "There is no file at that path.";
            a.fix = "Check the name and folder.";
            a.note = "Letter case counts on Linux and on case-sensitive macOS volumes.";
        } else if (code == SF_ERR_SYSTEM) {
            a.cause = "The file is there, but the system refused to open it (" + library + ").";
            a.fix = "Check the file's permissions, and that it is a file, not a folder.";
        } else if (code == SF_ERR_UNSUPPORTED_ENCODING) {
            a.cause = "libsndfile reads this kind of file, but not the encoding inside it (" +
                      library + ").";
            a.fix = "Convert it to WAV (PCM or float), for example with SoX or FFmpeg.";
        } else {
            // DIAG-1: the content was refused, so say what to do.
            a.cause = "The file is damaged or incomplete, or is not a sound file (libsndfile: " +
                      library + ").";
            a.fix = "Export it again from the program that made it.";
        }
        throw detail::AdvisedError<std::runtime_error>(a);
    }
    return file;
}
struct Handle {
    SNDFILE* file = nullptr;
    ~Handle() {
        if (file)
            sf_close(file);
    }
    // `path` and `writing` say what the message names.
    void close(const std::filesystem::path& path, bool writing) {
        if (auto* f = std::exchange(file, nullptr)) {
            const int prior = sf_error(f);
            const std::string prior_message = prior ? sf_strerror(f) : "";
            const int code = sf_close(f);
            if (prior || code) {
                const std::string reason = prior ? prior_message : sf_error_number(code);
                throw writing ? write_error(path, reason, true) : read_error(path, reason, true);
            }
        }
    }
};
sf_count_t frames(std::size_t samples, std::size_t channels) {
    if (samples % channels)
        throw std::invalid_argument("audio buffer must contain complete frames");
    const auto n = samples / channels;
    if (!std::in_range<sf_count_t>(n))
        throw std::length_error("audio buffer too large");
    return static_cast<sf_count_t>(n);
}
} // namespace
bool supported(OutputEncoding e) noexcept {
    switch (e.container) {
    case Container::flac:
        return e.sample == SampleType::pcm8 || e.sample == SampleType::pcm16 ||
               e.sample == SampleType::pcm24;
    case Container::raw:
        return e.sample != SampleType::pcm8;
    default:
        return true;
    }
}
namespace {
// The codec of a FLAC or Ogg file, judged by its first bytes, or null.
const char* compressed_codec(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    char magic[4]{};
    if (!file.read(magic, sizeof magic))
        return nullptr;
    const std::string_view head(magic, sizeof magic);
    if (head == "fLaC")
        return "a FLAC file";
    if (head == "OggS")
        return "an Ogg file";
    return nullptr;
}
} // namespace
bool sound_file_header(const std::filesystem::path& path) {
    switch (detail::header_marker(path)) {
    case detail::HeaderMarker::container:
        return true;
    case detail::HeaderMarker::sample_like:
        return false;
    case detail::HeaderMarker::none:
        break;
    }
    std::error_code ec;
    if (path == "-" || !std::filesystem::is_regular_file(path, ec))
        return false;
    SF_INFO info{};
    const std::lock_guard lock(opening());
    if (SNDFILE* file = open(path, SFM_READ, info)) {
        sf_close(file);
        return true;
    }
    // Any other failure (a damaged header, a codec this libsndfile lacks)
    // means it recognised a format: the file is a sound file it cannot read.
    // A system error (no permission, for example) says nothing about the content.
    const int code = sf_error(nullptr);
    return code != SF_ERR_UNRECOGNISED_FORMAT && code != SF_ERR_SYSTEM;
}
bool available(Container container) noexcept {
    // libsndfile lists only the containers it was built with; a build without
    // its external libraries has no FLAC, although sf_format_check accepts it.
    if (container != Container::flac)
        return true;
    int count = 0;
    sf_command(nullptr, SFC_GET_FORMAT_MAJOR_COUNT, &count, sizeof count);
    for (int i = 0; i < count; ++i) {
        SF_FORMAT_INFO info{};
        info.format = i;
        if (sf_command(nullptr, SFC_GET_FORMAT_MAJOR, &info, sizeof info) == 0 &&
            (info.format & SF_FORMAT_TYPEMASK) == SF_FORMAT_FLAC)
            return true;
    }
    return false;
}
unsigned container_bits(SampleType sample) noexcept {
    switch (sample) {
    case SampleType::pcm8:
        return 8;
    case SampleType::pcm16:
        return 16;
    case SampleType::pcm24:
        return 24;
    case SampleType::pcm32:
        return 32;
    default:
        return 0;
    }
}
namespace {
// Error-feedback coefficients of the historical noise shapers (dither.h),
// newest error first.
std::vector<double> shaping_coefficients(NoiseShaping shaping) {
    switch (shaping) {
    case NoiseShaping::none:
        return {};
    case NoiseShaping::simple:
        return {1};
    case NoiseShaping::second_order:
        return {1.287, -0.651};
    case NoiseShaping::third_order:
        return {1.329, -0.735, 0.0646};
    case NoiseShaping::ninth_order:
        return {2.203, -3.210, 3.970, -4.404, 3.668, -2.656, 1.644, -0.767, 0.118};
    case NoiseShaping::sony_sbm:
        return {1.47933,   -1.59032,  1.64436,    -1.36613,   0.926704,    -0.557931,
                -0.267859, -0.106726, -0.0285161, 0.00123066, -0.00616555, 0.003067};
    }
    throw std::invalid_argument("unknown noise shaping");
}
} // namespace
double quantization_headroom(const QuantizationOptions& options) {
    double largest = 0;
    switch (options.dither) {
    case Dither::none:
        break;
    case Dither::rectangular:
        largest = 0.5;
        break;
    case Dither::triangular:
    case Dither::triangular_highpass:
        largest = 1;
        break;
    default:
        throw std::invalid_argument("unknown dither");
    }
    double sum = 0;
    for (const double c : shaping_coefficients(options.noise_shaping))
        sum += std::abs(c);
    return (1 + sum) * (0.5 + largest) + 0.5;
}
Quantizer::Quantizer(std::size_t channels, unsigned bits, QuantizationOptions options)
    : channels_(channels), bits_(bits), options_(options), state_(options.seed) {
    if (channels == 0 || channels > max_channel_count)
        throw std::invalid_argument("quantizer channels must be 1.." +
                                    std::to_string(max_channel_count));
    if (bits < 8 || bits > 32)
        throw std::invalid_argument("quantizer bits must be 8..32");
    switch (options.dither) {
    case Dither::none:
    case Dither::rectangular:
    case Dither::triangular:
    case Dither::triangular_highpass:
        break;
    default:
        throw std::invalid_argument("unknown dither");
    }
    coefficients_ = shaping_coefficients(options.noise_shaping);
    scale_ = std::ldexp(1.0, static_cast<int>(bits) - 1);
    low_ = -scale_;
    high_ = scale_ - 1;
    // All storage is allocated here, where failure can throw; reset() only refills it.
    previous_.resize(options.dither == Dither::triangular_highpass ? channels : 0);
    errors_.resize(channels * coefficients_.size());
    clipped_.resize(channels);
    reset();
}
Quantizer::Quantizer(Quantizer&& other) noexcept
    : channels_(std::exchange(other.channels_, 0)), channel_(std::exchange(other.channel_, 0)),
      bits_(other.bits_), scale_(other.scale_), low_(other.low_), high_(other.high_),
      options_(other.options_), state_(other.state_), previous_(std::move(other.previous_)),
      coefficients_(std::move(other.coefficients_)), errors_(std::move(other.errors_)),
      clipped_(std::move(other.clipped_)) {}
Quantizer& Quantizer::operator=(Quantizer&& other) noexcept {
    if (this == &other)
        return *this;
    channels_ = std::exchange(other.channels_, 0);
    channel_ = std::exchange(other.channel_, 0);
    bits_ = other.bits_;
    scale_ = other.scale_;
    low_ = other.low_;
    high_ = other.high_;
    options_ = other.options_;
    state_ = other.state_;
    previous_ = std::move(other.previous_);
    coefficients_ = std::move(other.coefficients_);
    errors_ = std::move(other.errors_);
    clipped_ = std::move(other.clipped_);
    // A moved-from vector is valid but its size unspecified: make it empty,
    // matching no channels.
    other.previous_.clear();
    other.coefficients_.clear();
    other.errors_.clear();
    other.clipped_.clear();
    return *this;
}
float Quantizer::uniform() noexcept {
    // 24 random bits give exactly representable floats in [0, 1).
    return static_cast<float>(detail::splitmix64(state_) >> 40) * 0x1p-24f;
}
float Quantizer::dither() noexcept {
    switch (options_.dither) {
    case Dither::none:
        break;
    case Dither::rectangular:
        return uniform() - 0.5f;
    case Dither::triangular: {
        // Sequence RNG draws explicitly: subtraction operands are unordered.
        const float first = uniform();
        const float second = uniform();
        return first - second;
    }
    case Dither::triangular_highpass: {
        const float u = uniform();
        const float d = u - previous_[channel_];
        previous_[channel_] = u;
        return d;
    }
    }
    return 0;
}
void Quantizer::reset() noexcept {
    state_ = options_.seed;
    channel_ = 0;
    for (auto& v : previous_)
        v = uniform();
    std::ranges::fill(errors_, 0.0);
    std::ranges::fill(clipped_, 0);
}
void Quantizer::quantize(std::span<const float> in, std::span<std::int32_t> out) noexcept {
    const auto count = std::min(in.size(), out.size());
    if (channels_ == 0) { // Moved from (IO-22).
        std::fill_n(out.begin(), count, 0);
        return;
    }
    const auto order = coefficients_.size();
    for (std::size_t i = 0; i < count; ++i) {
        const double d = dither();
        double* const e = errors_.data() + channel_ * order;
        std::uint64_t& clips = clipped_[channel_];
        double feedback = 0;
        for (std::size_t k = 0; k < order; ++k)
            feedback += coefficients_[k] * e[k];
        if (++channel_ == channels_)
            channel_ = 0;
        // Double keeps the scaled float sample and dither exact before rounding
        // (for up to 24 significant bits without shaping).
        const double target = static_cast<double>(in[i]) * scale_ - feedback;
        const double x = std::floor(target + d + 0.5);
        if (order) {
            // Rounding error including dither, before clipping; zero for NaN or
            // infinity so a bad sample cannot poison later ones.
            const double error = std::isfinite(x) ? x - target : 0.0;
            for (std::size_t k = order - 1; k > 0; --k)
                e[k] = e[k - 1];
            e[0] = error;
        }
        if (std::isnan(x))
            out[i] = 0;
        else {
            // DIAG-5: only a value beyond the range is clipped.
            if (x > high_ || x < low_)
                ++clips;
            out[i] = x >= high_  ? static_cast<std::int32_t>(high_)
                     : x <= low_ ? static_cast<std::int32_t>(low_)
                                 : static_cast<std::int32_t>(x);
        }
    }
}
namespace {
// One file or stream read with libsndfile: AudioReader's, and the
// loader's LibsndfileFile's, which passes the header it inspected (PERF-40).
struct Reading {
    Handle handle;
    AudioInfo info{};
    std::optional<std::size_t> frames;
    bool raw = false, raw_stdin = false;
    RawEncoding encoding;
    std::size_t sample_bytes = 4;
    std::vector<std::byte> bytes;
    std::filesystem::path path;
    std::uint64_t position = 0; // Frames read so far, for messages.
    // IO-12: samples Convolver decodes itself, where libsndfile would decode
    // them wrongly (detail::HeaderInspection::stored).
    std::unique_ptr<detail::SoundFile> stored;
};
// `header`: what inspect_header() found, when the caller already looked;
// otherwise a file read through its header is inspected here.
void open_reading(Reading& r, const std::filesystem::path& path, std::optional<RawSpec> raw,
                  RawEncoding encoding, const detail::HeaderInspection* header) {
    r.path = path;
    SF_INFO sf{};
    if (raw) {
        r.raw = true;
        detail::validate_audio_info(*raw);
        r.encoding = encoding;
        r.sample_bytes = detail::raw_sample_bytes(encoding.sample);
        const auto frame_bytes = r.sample_bytes * raw->channels;
        // libsndfile only opens the stream; read() decodes the bytes itself.
        // Open it as one channel of bytes: with a wider declared sample,
        // libsndfile counts frames in that width and stops reading early when
        // the byte size is not a multiple of it (for example s16 mono).
        sf.samplerate = raw->sample_rate;
        sf.channels = 1;
        sf.format = SF_FORMAT_RAW | SF_FORMAT_PCM_S8;
        if (path == "-")
            validate_raw_stdin(frame_bytes);
        if (path != "-") {
            // ROBUST-14: a size that cannot be read (a folder that may not be
            // read) is left to the open below, which explains it.
            std::error_code error;
            const bool regular = std::filesystem::is_regular_file(path, error);
            const auto bytes = regular ? std::filesystem::file_size(path, error) : 0;
            if (regular && !error && bytes % frame_bytes)
                throw detail::AdvisedError<std::runtime_error>(detail::raw_incomplete_frame());
        }
    } else {
        std::optional<detail::HeaderInspection> inspected;
        if (!header)
            header = &inspected.emplace(detail::inspect_header(path));
        header->check(); // libsndfile reads an unsized WAV to its end.
        if (const auto& stored = header->stored) {
            r.stored = detail::open_stored_samples(path, *stored, false);
            r.info = stored->info;
            r.frames = detail::declared_count(stored->frames);
            return;
        }
    }
#ifdef _WIN32
    // libsndfile 1.2.2's ReadFile path treats ERROR_BROKEN_PIPE (normal pipe
    // EOF) as an error. Use the CRT's EOF-aware byte reader for borrowed RAW
    // stdin; file decoding and all output still use libsndfile.
    if (raw && path == "-") {
        if (_setmode(0, _O_BINARY) == -1)
            throw std::runtime_error("cannot set stdin to binary mode");
        r.raw_stdin = true;
        r.info = *raw;
        return;
    }
#endif
    try {
        r.handle.file = open_or_throw(path, SFM_READ, sf, "cannot open sound file");
    } catch (const std::runtime_error& e) {
        // A libsndfile without its codec libraries only says the format is
        // unimplemented; say which codec is missing and what to do instead.
        // Only regular files are sniffed: reopening a named pipe would block.
        std::error_code regular_error;
        if (!raw && path != "-" && std::filesystem::is_regular_file(path, regular_error) &&
            !available(Container::flac))
            if (const auto codec = compressed_codec(path))
                throw detail::AdvisedError<std::runtime_error>(
                    {.problem = detail::advice_of(e).problem,
                     .cause = std::string("This is ") + codec +
                              ", but this Convolver's libsndfile was built without FLAC and Ogg.",
                     .fix = std::string("Convert it to WAV first, for example with ") +
                            (std::string_view(codec) == "a FLAC file"
                                 ? "'flac --decode', SoX or FFmpeg"
                                 : "oggdec, SoX or FFmpeg") +
                            ".",
                     // DIAG-25: plug-in users meet it too, so no build advice.
                     .note = "Convolver's packages are built without them; a build from source can "
                             "include them."});
        throw;
    }
    if (raw) {
        r.info = *raw;
        if (path != "-" && sf.frames >= 0 && sf.frames != SF_COUNT_MAX)
            // In 64 bits, then the frames: a 32-bit build would cut the
            // byte count of a RAW file over 4 GiB first (ROBUST-21).
            r.frames = detail::declared_count(static_cast<std::uint64_t>(sf.frames) /
                                              (r.sample_bytes * raw->channels));
        return;
    }
    // IO-12: from a named pipe, an extensible Wave64 file's format chunk
    // cannot be read beforehand, and libsndfile reports the float, A-law and
    // µ-law samples of such a file as integer PCM. Only that report is
    // ambiguous: a Wave64 file it reports as float, A-law or µ-law is what
    // it says. Standard input ("-") carries only RAW samples and never
    // reaches here; it is named for symmetry with inspect_header().
    std::error_code regular_error;
    const auto subtype = sf.format & SF_FORMAT_SUBMASK;
    const bool integer_pcm = subtype == SF_FORMAT_PCM_U8 || subtype == SF_FORMAT_PCM_S8 ||
                             subtype == SF_FORMAT_PCM_16 || subtype == SF_FORMAT_PCM_24 ||
                             subtype == SF_FORMAT_PCM_32;
    if ((sf.format & SF_FORMAT_TYPEMASK) == SF_FORMAT_W64 && integer_pcm &&
        (path == "-" || !std::filesystem::is_regular_file(path, regular_error)))
        throw detail::AdvisedError<std::runtime_error>(
            {.problem = "cannot read sound file " + detail::utf8_string(path) +
                        ": a Wave64 file with PCM samples is not read from a pipe",
             .cause =
                 "Through a pipe this program cannot look at the header first, and if it uses the "
                 "extended format, samples that are really float, A-law or µ-law would be read as "
                 "integers (libsndfile 1.2.2).",
             .fix = "Save it to a file and give that file, or send WAV or RAW audio through the "
                    "pipe."});
    r.info = {sf.samplerate, static_cast<std::size_t>(sf.channels)};
    detail::validate_file_info(path, r.info);
    if (path != "-" && sf.frames >= 0 && sf.frames != SF_COUNT_MAX)
        r.frames = detail::declared_count(static_cast<std::uint64_t>(sf.frames));
}
std::size_t read_frames(Reading& r, std::span<float> data) {
    if (r.stored)
        return r.stored->read(data);
    auto* file = r.handle.file;
    if (!file && !r.raw_stdin)
        throw std::logic_error("audio reader is closed");
    const auto count = frames(data.size(), r.info.channels);
    if (!count)
        return 0;
    sf_count_t got;
    if (r.raw) {
        static_assert(sizeof(float) == 4 && std::numeric_limits<float>::is_iec559);
        const auto width = r.sample_bytes;
        if (data.size() > static_cast<std::size_t>(std::numeric_limits<sf_count_t>::max()) / 8)
            throw std::length_error("RAW buffer too large");
        const auto wanted = static_cast<sf_count_t>(data.size() * width);
        r.bytes.resize(data.size() * width);
        auto* buffer = r.bytes.data();
        // Reading bytes preserves incomplete frames on nonseekable inputs;
        // sf_readf_float silently drops their trailing samples/bytes.
        sf_count_t bytes = 0;
#ifdef _WIN32
        if (r.raw_stdin) {
            while (bytes < wanted) {
                const auto chunk =
                    static_cast<unsigned>(std::min<sf_count_t>(wanted - bytes, INT_MAX));
                const auto n = _read(0, reinterpret_cast<char*>(buffer) + bytes, chunk);
                if (n < 0) {
                    if (errno == EINTR)
                        continue;
                    throw read_error("-",
                                     std::error_code(errno, std::generic_category()).message());
                }
                if (n == 0)
                    break;
                bytes += n;
            }
        } else
#endif
        {
            bytes = sf_read_raw(file, buffer, wanted);
            if (bytes < 0 || sf_error(file))
                throw read_error(r.path, sf_strerror(file));
        }
        const auto frame_bytes = static_cast<sf_count_t>(width * r.info.channels);
        if (bytes % frame_bytes)
            throw detail::AdvisedError<std::runtime_error>(detail::raw_incomplete_frame());
        detail::decode_raw_samples(buffer, static_cast<std::size_t>(bytes) / width, r.encoding,
                                   width, data.data());
        got = bytes / frame_bytes;
    } else {
        got = sf_readf_float(file, data.data(), count);
    }
    if (got < 0 || (file && sf_error(file)))
        throw read_error(r.path, sf_strerror(file));
    const auto channels = r.info.channels;
    for (std::size_t i = 0; i < static_cast<std::size_t>(got) * channels; ++i)
        if (!detail::finite_sample(data[i]))
            throw detail::AdvisedError<std::runtime_error>(detail::invalid_sample_message(
                r.path, r.position + i / channels, i % channels + 1, r.info.sample_rate,
                r.raw ? std::optional(r.encoding) : std::nullopt));
    r.position += static_cast<std::uint64_t>(got);
    return static_cast<std::size_t>(got);
}
void close_reading(Reading& r) {
    if (r.stored)
        r.stored->close();
    r.raw_stdin = false;
    r.handle.close(r.path, false);
}
} // namespace
struct AudioReader::Impl : Reading {};
AudioReader::AudioReader(const std::filesystem::path& path, std::optional<RawSpec> raw,
                         RawEncoding encoding)
    : impl_(std::make_unique<Impl>()) {
    open_reading(*impl_, path, raw, encoding, nullptr);
}
AudioReader::~AudioReader() = default;
AudioReader::AudioReader(AudioReader&&) noexcept = default;
AudioReader& AudioReader::operator=(AudioReader&& other) {
    if (this != &other) {
        close();
        impl_ = std::move(other.impl_);
    }
    return *this;
}
AudioInfo AudioReader::info() const noexcept {
    return impl_ ? impl_->info : AudioInfo{};
}
std::optional<std::size_t> AudioReader::declared_frames() const noexcept {
    return impl_ ? impl_->frames : std::nullopt;
}
std::size_t AudioReader::read(std::span<float> data) {
    if (!impl_)
        throw std::logic_error("audio reader is closed");
    return read_frames(*impl_, data);
}
void AudioReader::close() {
    if (!impl_)
        return;
    close_reading(*impl_);
}
struct AudioWriter::Impl {
    Handle handle;
    AudioInfo info{};
    std::filesystem::path path;
    std::uint32_t speakers = 0;
    unsigned valid_bits = 0, container_bits = 0;
    bool raw = false, limited = false;
    std::size_t frame_bytes = 0;
    std::optional<Quantizer> quantizer;
    std::vector<std::int32_t> buffer;
    // Reserve ample room for the WAV headers written by this wrapper.
    std::uint64_t wav_remaining = std::uint64_t(UINT32_MAX) - 4096;
};
namespace {
int sndfile_format(OutputEncoding e) {
    if (!supported(e))
        throw std::invalid_argument("unsupported audio output format");
    int container = 0;
    switch (e.container) {
    case Container::wav:
        container = SF_FORMAT_WAV;
        break;
    case Container::rf64:
        container = SF_FORMAT_RF64;
        break;
    case Container::w64:
        container = SF_FORMAT_W64;
        break;
    case Container::aiff:
        container = SF_FORMAT_AIFF;
        break;
    case Container::caf:
        container = SF_FORMAT_CAF;
        break;
    case Container::flac:
        container = SF_FORMAT_FLAC;
        break;
    case Container::raw:
        container = SF_FORMAT_RAW | SF_ENDIAN_LITTLE;
        break;
    default:
        throw std::invalid_argument("unknown audio output container");
    }
    const bool wav_family = e.container == Container::wav || e.container == Container::rf64 ||
                            e.container == Container::w64;
    switch (e.sample) {
    case SampleType::pcm8:
        return container | (wav_family ? SF_FORMAT_PCM_U8 : SF_FORMAT_PCM_S8);
    case SampleType::pcm16:
        return container | SF_FORMAT_PCM_16;
    case SampleType::pcm24:
        return container | SF_FORMAT_PCM_24;
    case SampleType::pcm32:
        return container | SF_FORMAT_PCM_32;
    case SampleType::float32:
        return container | SF_FORMAT_FLOAT;
    case SampleType::float64:
        return container | SF_FORMAT_DOUBLE;
    }
    throw std::invalid_argument("unknown audio sample type");
}
} // namespace
SNDFILE* detail::open_audio_output(const std::filesystem::path& path, SF_INFO info,
                                   std::span<int> map) {
    const auto set_map = [&](SNDFILE* file) {
        if (sf_command(file, SFC_SET_CHANNEL_MAP_INFO, map.data(),
                       static_cast<int>(map.size_bytes())) != SF_TRUE)
            throw std::runtime_error(std::string(sf_version_string()) +
                                     " cannot write this speaker map to " + utf8_string(path));
    };
    if (!map.empty()) {
        // libsndfile only accepts the channel-map command on an open handle.
        // Give its header writer a seekable sink before it can truncate the
        // destination. Only the virtual length and position need storage.
        struct Sink {
            sf_count_t position = 0, size = 0;
        } sink;
        SF_VIRTUAL_IO io{
            [](void* data) { return static_cast<Sink*>(data)->size; },
            [](sf_count_t offset, int origin, void* data) {
                auto& s = *static_cast<Sink*>(data);
                const auto base = origin == SEEK_CUR ? s.position : origin == SEEK_END ? s.size : 0;
                return s.position = base + offset;
            },
            [](void*, sf_count_t, void*) { return sf_count_t{0}; },
            [](const void*, sf_count_t count, void* data) {
                auto& s = *static_cast<Sink*>(data);
                s.position += count;
                s.size = std::max(s.size, s.position);
                return count;
            },
            [](void* data) { return static_cast<Sink*>(data)->position; }};
        auto probe_info = info;
        Handle probe;
        {
            const std::lock_guard lock(opening());
            probe.file = sf_open_virtual(&io, SFM_WRITE, &probe_info, &sink);
            if (!probe.file)
                throw std::runtime_error(std::string("cannot check the speaker map: ") +
                                         sf_strerror(nullptr));
        }
        set_map(probe.file);
    }
    Handle output{open_or_throw(path, SFM_WRITE, info, "cannot open audio output")};
    sf_command(output.file, SFC_SET_CLIPPING, nullptr, SF_TRUE);
    if (!map.empty())
        set_map(output.file);
    return std::exchange(output.file, nullptr);
}
AudioWriter::AudioWriter(const std::filesystem::path& path, AudioInfo info, OutputEncoding encoding,
                         QuantizationOptions quantization, OutputMetadata metadata)
    : impl_(std::make_unique<Impl>()) {
    detail::validate_audio_info(info);
    if (supported(encoding) && !available(encoding.container))
        throw detail::AdvisedError<std::runtime_error>(
            {.problem = "this build of Convolver cannot write FLAC",
             .cause = "Its libsndfile was built without FLAC support.",
             .fix =
                 "Choose another container, such as wav or rf64, or use a build whose libsndfile "
                 "includes FLAC."});
    validate_speakers(metadata.channel_mask, info.channels, encoding.container);
    SF_INFO sf{};
    sf.samplerate = info.sample_rate;
    sf.channels = static_cast<int>(info.channels);
    sf.format = sndfile_format(encoding);
    const auto bits = container_bits(encoding.sample);
    if (!bits && (quantization.dither != Dither::none ||
                  quantization.noise_shaping != NoiseShaping::none || quantization.valid_bits))
        throw std::invalid_argument(
            "dither, noise shaping and valid bits apply only to integer PCM output");
    if (quantization.valid_bits && (quantization.valid_bits < 8 || quantization.valid_bits > bits))
        throw std::invalid_argument("valid bits must be between 8 and the container's " +
                                    std::to_string(bits) + " bits");
    impl_->container_bits = bits;
    impl_->valid_bits = quantization.valid_bits ? quantization.valid_bits : bits;
    if (bits)
        impl_->quantizer.emplace(info.channels, impl_->valid_bits, quantization);
    impl_->info = info;
    impl_->path = path;
    impl_->speakers = metadata.channel_mask;
    impl_->raw = encoding.container == Container::raw;
    if (impl_->valid_bits != bits && encoding.container != Container::wav)
        throw std::invalid_argument("valid bits below the container size need WAV output");
    // RIFF/WAVE and AIFF chunk sizes are 32-bit; the other containers have no
    // such limit (FLAC frames are counted in 36 bits).
    impl_->limited = encoding.container == Container::wav || encoding.container == Container::aiff;
    impl_->frame_bytes = info.channels * (bits                                     ? bits / 8
                                          : encoding.sample == SampleType::float64 ? 8
                                                                                   : 4);
    // Speaker labels and reduced valid bits both need WAVE_FORMAT_EXTENSIBLE,
    // which RF64 writes by itself once given a speaker map.
    if (encoding.container == Container::wav && (impl_->speakers || impl_->valid_bits != bits))
        sf.format = (sf.format & ~SF_FORMAT_TYPEMASK) | SF_FORMAT_WAVEX;
    if (!sf_format_check(&sf))
        throw std::invalid_argument("unsupported audio output format");
    // Channels take the set bits in increasing order, as WAVE requires.
    std::array<int, speaker_map.size()> map{};
    std::size_t count = 0;
    for (std::size_t bit = 0; bit < speaker_map.size(); ++bit)
        if (impl_->speakers & (1u << bit))
            map[count++] = speaker_map[bit];
    impl_->handle.file = detail::open_audio_output(path, sf, std::span(map).first(count));
}
AudioWriter::~AudioWriter() = default;
AudioWriter::AudioWriter(AudioWriter&&) noexcept = default;
AudioWriter& AudioWriter::operator=(AudioWriter&& other) {
    if (this != &other) {
        close();
        impl_ = std::move(other.impl_);
    }
    return *this;
}
void AudioWriter::write(std::span<const float> data) {
    auto* file = impl_ ? impl_->handle.file : nullptr;
    if (!file)
        throw std::logic_error("audio writer is closed");
    const auto count = frames(data.size(), impl_->info.channels);
    for (const auto sample : data)
        if (!detail::finite_sample(sample))
            throw std::runtime_error("nonfinite audio sample");
    if (!count)
        return;
    if (impl_->limited &&
        static_cast<std::uint64_t>(count) > impl_->wav_remaining / impl_->frame_bytes)
        throw std::length_error("WAV or AIFF output exceeds the 4 GiB container limit; select "
                                "an rf64, w64, caf, flac or raw output format for a larger "
                                "stream");
    sf_count_t written;
    if (impl_->quantizer) {
        // Bound scratch memory; the quantizer carries its state across calls.
        // libsndfile's int samples are left-justified 32-bit values: it keeps
        // the container's top bits, so B valid bits land left-justified.
        constexpr std::size_t chunk_frames = 4096;
        const auto channels = impl_->info.channels;
        const auto shift = 32 - impl_->valid_bits;
        impl_->buffer.resize(std::min(data.size(), chunk_frames * channels));
        written = 0;
        for (std::size_t offset = 0; offset < data.size();) {
            const auto n = std::min(data.size() - offset, impl_->buffer.size());
            const auto part = std::span<std::int32_t>(impl_->buffer).first(n);
            impl_->quantizer->quantize(data.subspan(offset, n), part);
            for (auto& v : part)
                v = static_cast<std::int32_t>(static_cast<std::uint32_t>(v) << shift);
            const auto frames_here = static_cast<sf_count_t>(n / channels);
            const auto got = sf_writef_int(file, part.data(), frames_here);
            written += got;
            if (got != frames_here)
                break;
            offset += n;
        }
    } else
        written = sf_writef_float(file, data.data(), count);
    if (written != count || sf_error(file))
        throw write_error(impl_->path, sf_strerror(file));
    if (impl_->limited)
        impl_->wav_remaining -= static_cast<std::uint64_t>(count) * impl_->frame_bytes;
}
std::vector<std::uint64_t> AudioWriter::clipped_samples() const {
    std::vector<std::uint64_t> counts;
    if (impl_ && impl_->quantizer)
        for (std::size_t c = 0; c < impl_->info.channels; ++c)
            counts.push_back(impl_->quantizer->clipped(c));
    return counts;
}
void AudioWriter::close() {
    if (!impl_)
        return;
    // Some libsndfile versions discard a container-header error during
    // sf_close. Finalize the WAV header while its error state is inspectable.
    if (impl_->handle.file && !impl_->raw)
        sf_command(impl_->handle.file, SFC_UPDATE_HEADER_NOW, nullptr, 0);
    const bool finishing = impl_->handle.file != nullptr;
    impl_->handle.close(impl_->path, true);
    if (!finishing)
        return;
    const bool reduced = impl_->container_bits && impl_->valid_bits != impl_->container_bits;
    if (reduced)
        write_extensible(impl_->path, impl_->valid_bits, impl_->speakers);
    if (!impl_->speakers && !reduced)
        return;
    // Confirm the finished header carries the requested labels and valid bits.
    const auto declared = detail::declared_extensible(impl_->path);
    if (!declared || declared->channel_mask != impl_->speakers)
        throw std::runtime_error("audio output " + detail::utf8_string(impl_->path) +
                                 " was written without the requested speaker mask");
    if (impl_->container_bits && declared->valid_bits != impl_->valid_bits)
        throw std::runtime_error("audio output " + detail::utf8_string(impl_->path) +
                                 " was written without the requested valid bits");
}
namespace detail {
namespace {
// libsndfile's AudioReader, as the loader's SoundFile.
class LibsndfileFile final : public SoundFile {
  public:
    // PERF-40: the header is inspected once, here, and libsndfile opens the
    // file a second time to decode it.
    explicit LibsndfileFile(const std::filesystem::path& path) {
        const auto header = inspect_header(path);
        ambisonic_ = header.ambisonic;
        open_reading(reading_, path, std::nullopt, {}, &header);
    }
    LibsndfileFile(const std::filesystem::path& path, RawSpec spec, RawEncoding encoding) {
        open_reading(reading_, path, spec, encoding, nullptr);
    }
    AudioInfo info() const noexcept override {
        return reading_.info;
    }
    std::optional<std::size_t> declared_frames() const noexcept override {
        return reading_.frames;
    }
    bool ambisonic() const noexcept override {
        return ambisonic_;
    }
    std::size_t read(std::span<float> interleaved) override {
        return read_frames(reading_, interleaved);
    }
    void close() override {
        close_reading(reading_);
    }

  private:
    Reading reading_;
    bool ambisonic_ = false; // A headerless file has no marking.
};
} // namespace
const SoundFiles& libsndfile_files() {
    static const SoundFiles files{
        [](const std::filesystem::path& path) -> std::unique_ptr<SoundFile> {
            return std::make_unique<LibsndfileFile>(path);
        },
        [](const std::filesystem::path& path, RawSpec spec,
           RawEncoding encoding) -> std::unique_ptr<SoundFile> {
            return std::make_unique<LibsndfileFile>(path, spec, encoding);
        },
        sound_file_header};
    return files;
}
} // namespace detail
// The tools read filter files with libsndfile.
Configuration load_configuration(const std::filesystem::path& path, int expected_rate,
                                 std::size_t expected_inputs,
                                 std::vector<std::filesystem::path>* source_paths) {
    return load_configuration(path, ConfigurationSelection{expected_rate, expected_inputs, 0},
                              source_paths);
}
Configuration load_configuration(const std::filesystem::path& path,
                                 const ConfigurationSelection& selection,
                                 std::vector<std::filesystem::path>* source_paths,
                                 std::vector<std::filesystem::path>* raw_filters) {
    return detail::load_configuration(path, selection, detail::libsndfile_files(),
                                      {.source_paths = source_paths, .raw_filters = raw_filters});
}
const char* sndfile_version() noexcept {
    return sf_version_string();
}
} // namespace convolver
