// SPDX-License-Identifier: GPL-2.0-or-later
#include "advice.hpp"
#include "attenuation.hpp"
#include "bounded_read.hpp"
#include "cli_entry.hpp"
#include "cli_files.hpp"
#include "cli_modes.hpp"
#include "config_parse.hpp"
#include "convolver/engine.hpp"
#include "convolver/io.hpp"
#include "convolver_version.hpp"
#include "decimal_text.hpp"
#include "denormals.hpp"
#include "dither_advice.hpp"
#include "file.hpp"
#include "partitions.hpp"
#include "sound_files.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <locale>
#include <optional>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <sys/stat.h>
#include <utility>
#include <vector>
#ifdef _WIN32
#define NOMINMAX
#include <io.h>
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace {
using convolver::detail::utf8_path;
using convolver::detail::utf8_string;
constexpr auto help = R"(Convolver portable CLI
Usage: convolver --filter FILTER --input FILE --output FILE [options]
       convolver --tune-fft NEW_WISDOM_FILE [--fft-plan MODE] [--fft-time-limit S]
       convolver --inspect FILTER | --validate FILTER [options]  (see --inspect --help)
       convolver --compare OUTPUT EXPECTED  (see --compare --help)
       convolver --combine FILTER FILTER... --output NEW.cfg  (see --combine --help)
FILTER is an IR file (an impulse response in a WAV or other sound file), a .cfg
or a configuration list.
  --block-size N       Engine latency in frames; the output is aligned with the
                      input unless --keep-latency. 0 gives the plug-ins' output
                      at Latency 0 sample for sample. Without it, a file
                      render planned by estimate without wisdom uses 16384
                      for a filter of more than 64 taps (trailing zeros not
                      counted) when it fits in memory: faster, and different
                      from 0 only by float rounding
  --fft-plan MODE      estimate (render default), measure, patient (tune default)
                      or exhaustive
  --fft-time-limit S   Limit each FFTW plan search to S seconds (best plan so
                      far is used); the historical "Take 1 minute" was
                      --fft-plan patient --fft-time-limit 30
  --fft-wisdom FILE    Load FFTW plans; fail if the requested plans are missing
  --tune-fft FILE      Time FFTW plans and save wisdom to a new file, then exit
  --gain-db DB         Output gain in decibels (default 0), or 'auto' for the
                      historical optimum attenuation (peak response to white
                      noise) or 'no-clip' for the filter's worst-case peak
                      bound, lowered for integer output by the room rounding,
                      dither and shaping need, so input within full scale
                      never clips; the chosen gain is reported on stderr
                      exactly, to give again as a number
  --keep-latency       Keep the --block-size latency at the start of the output
  --output-format F   CONTAINER-TYPE. Without it the output's extension picks
                      the container (.wav, .rf64, .w64, .aiff, .caf, .flac,
                      .raw and others), as float, or pcm24 for .flac; other
                      names give wav-float.
                      Containers: wav, rf64,
                      w64, aiff, caf (rf64, w64 and caf have no 4 GiB limit),
                      flac (lossless; pcm8, pcm16, pcm24 only; needs a
                      libsndfile with FLAC) and raw
                      (headerless little-endian; no pcm8). Types: pcm8,
                      pcm16, pcm24, pcm32, float, double. Example: flac-pcm24
  --speaker-map cfg
                      Label WAV or RF64 output channels with the configuration's
                      channel mask (WAVE_FORMAT_EXTENSIBLE). wav- and rf64-
                      formats only.
  --dither D           Integer PCM only: triangular, triangular-highpass or
                      none. Default triangular below 20 significant bits
                      (pcm8, pcm16), none from 20 bits, where it is inaudible
  --dither-seed N      Dither generator seed (default 0); output is reproducible
  --noise-shaping S    Integer PCM only: none (default), simple, third-order or
                      ninth-order (error feedback). Convolver says when another
                      choice is clearly less audible at the sample rate
  --valid-bits N       Integer PCM only: quantize to N significant bits (8 up to
                      the container), stored left-justified, e.g. 20 in wav-pcm24
  --output-channels N  From a configuration list, select the first entry with N
                      output channels (as well as the input rate and channels)
  --raw-input RATE CHANNELS
                      Read headerless samples with explicit metadata
  --raw-format F       Sample type of --raw-input: f32le (default), f64le,
                      s16le, s24le, s32le, or the same ending in be
  --raw-filter-format F
                      Sample type of headerless .pcm/.raw filters in a .cfg:
                      f32le (default, as DRC and BruteFIR write them) or any
                      --raw-format name; they are always mono
  --help, -h          Show this help
  --version           Show Convolver, source, FFT backend, CPU kernel and libsndfile versions
FILE may be '-' for stdin/stdout; standard streams must be raw (--raw-input,
a raw- output format).
Files retain the entire FIR/routing tail. Algorithmic latency is trimmed unless
--keep-latency is used. Sample-rate/channel mismatches are errors; no resampling.
Exit status: 0 success, 1 failure (a file, filter or render problem), 2 invalid usage.
)";
// DIAG-2: an option the command line cannot use, with its cause and fix.
// DIAG-35: a mistake in the command line itself, which exits with status 2.
using convolver::detail::bad_option;
// DIAG-35: a value an option does not take, as a parser shared with other
// code reports it (std::invalid_argument), is a usage mistake.
template <class Parse> auto usage_value(Parse parse) {
    try {
        return parse();
    } catch (const convolver::detail::UsageError&) {
        throw;
    } catch (const std::invalid_argument& e) {
        throw convolver::detail::UsageError(convolver::detail::advice_of(e));
    }
}
// A refusal that depends on the files named, not on the command line alone
// (an output that exists or is an input), which exits with status 1.
[[noreturn]] void refuse(std::string problem, std::string cause, std::string fix) {
    throw convolver::detail::AdvisedError<std::runtime_error>(
        {.problem = std::move(problem), .cause = std::move(cause), .fix = std::move(fix)});
}
// `option` names the value in the problem ("--block-size", "--raw-input's sample
// rate"); `example` is the fix's example, by default `option` followed by 2.
std::size_t count(std::string_view s, std::string_view option, std::string_view example = {},
                  std::size_t least = 1) {
    std::size_t n = 0;
    const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), n);
    if (error != std::errc{} || end != s.data() + s.size() || n < least)
        bad_option(std::string(option) + " " + std::string(s) +
                       " is not a whole number of at least " + std::to_string(least),
                   {},
                   "Write a whole number, such as " +
                       (example.empty() ? std::string(option) + " 2" : std::string(example)) + ".");
    return n;
}
// A decimal number in the C locale, or nothing (std::stod's only message is
// its own name).
std::optional<double> number(const std::string& text) {
    std::istringstream stream(text);
    stream.imbue(std::locale::classic());
    double value = 0;
    if (!(stream >> value) || !stream.eof())
        return std::nullopt;
    return value;
}
// The fewest decimals that number() reads back as the same double, so a
// reported gain can be given to --gain-db exactly.
std::string exact_decimal(double value) {
    std::array<char, 400> buffer{};
    const auto [end, error] = std::to_chars(buffer.data(), buffer.data() + buffer.size(), value,
                                            std::chars_format::fixed);
    if (error == std::errc{}) {
        const auto point = std::find(buffer.data(), end, '.');
        const int places = point == end ? 2 : std::max(2, static_cast<int>(end - point - 1));
        if (places <= 20) {
            auto text = convolver::detail::fixed_text(value, places);
            if (number(text) == value)
                return text;
            // At a power of two the nearer decimal can round to its neighbour;
            // one more digit then restores the value.
            if (places < 20)
                return convolver::detail::fixed_text(value, places + 1);
        }
    }
    return convolver::detail::general_text(value, 17);
}
// GAIN-3: the no-clip gain's allowance for the convolution's float rounding,
// relative to the bound: 2^-16 (0.00013 dB), about 100 times the largest
// overshoot measured at the bound (1.2e-7 of full scale, with 65,536 and
// 262,144 random taps at blocks of 64 to 16,384 frames).
using convolver::detail::no_clip_rounding;
// DIAG-5: after a render, what went beyond full scale, as BruteFIR has
// reported overflows since 0.99. For integer output, `counts` are the samples
// the quantizer clipped (AudioWriter::clipped_samples()); for float output,
// the samples above full scale, which the file keeps but a later conversion
// to integer samples clips. `peaks` are each channel's largest magnitude
// after --gain-db and `frames` the frames written; `no_clip` says the gain
// came from --gain-db no-clip. Measure input overload independently. Empty when nothing went beyond
// full scale, so a clean render prints nothing.
std::string clip_report(const std::string& name, unsigned significant_bits,
                        const convolver::QuantizationOptions& quantization,
                        const std::vector<float>& peaks, const std::vector<std::uint64_t>& counts,
                        std::uint64_t frames, bool no_clip, bool input_over) {
    const bool integer = significant_bits != 0;
    std::uint64_t total = 0;
    std::size_t affected = 0;
    float largest = 0;
    std::ostringstream lines;
    lines.imbue(std::locale::classic());
    for (std::size_t c = 0; c < counts.size() && c < peaks.size(); ++c) {
        if (!counts[c])
            continue;
        total += counts[c];
        ++affected;
        largest = std::max(largest, peaks[c]);
        lines << "\n  channel " << c + 1 << ": " << counts[c] << " of " << frames
              << (frames == 1 ? " sample " : " samples ")
              << (integer ? "clipped" : "above full scale") << ", peak " << std::fixed
              << std::setprecision(2) << std::showpos
              << 20 * std::log10(static_cast<double>(peaks[c])) << std::noshowpos << " dBFS";
    }
    if (!total)
        return {};
    const auto samples = std::to_string(total) + (total == 1 ? " sample" : " samples");
    const auto channels = counts.size() == 1 ? std::string()
                                             : " in " + std::to_string(affected) + " of " +
                                                   std::to_string(counts.size()) + " channels";
    // Whether the samples themselves went beyond full scale, or only
    // rounding, dither and noise shaping took samples within it over (an
    // integer output's largest positive value is one step short of +1.0).
    // With no-clip, float output keeps the bound alone (GAIN-3), so the
    // convolution's float rounding can take full-scale input up to
    // no_clip_rounding over full scale (ROBUST-10: a full-scale DC filter
    // under full-scale DC input reaches about 1.0000001).
    const bool beyond =
        largest > (no_clip && !integer ? static_cast<float>(1 + no_clip_rounding) : 1.f);
    const double loudest = 20 * std::log10(static_cast<double>(largest));
    std::ostringstream peak;
    peak.imbue(std::locale::classic());
    peak << std::fixed << std::setprecision(2) << loudest << " dB";
    // "By more than 0.00 dB" would say nothing.
    const auto lower =
        loudest >= 0.005 ? " by more than the highest peak, " + peak.str() : std::string();
    convolver::Advice a;
    if (integer) {
        a.problem = name + " clipped " + samples + channels + lines.str();
        const auto depth = std::to_string(significant_bits) + "-bit integer samples";
        if (beyond) {
            a.cause = "Those samples went beyond full scale after the filter and --gain-db, and " +
                      depth +
                      " cannot hold them, so each was written as the nearest value they can "
                      "hold, which distorts the sound. " +
                      (no_clip && input_over
                           ? std::string("The input goes beyond full scale.")
                           : std::string("The filter's gain, --gain-db or the input's level "
                                         "is too high."));
        } else {
            const bool dithered = quantization.dither != convolver::Dither::none;
            const bool shaped = quantization.noise_shaping != convolver::NoiseShaping::none;
            a.cause = "Those samples were within full scale, but rounding" +
                      std::string(dithered && shaped ? ", dither and noise shaping"
                                  : dithered         ? " and dither"
                                  : shaped           ? " and noise shaping"
                                                     : "") +
                      " took them just beyond what " + depth +
                      " can hold, so each was written as the nearest value they can hold. +1.0 "
                      "is above the largest representable positive integer sample, so leave "
                      "headroom for quantization.";
        }
    } else {
        a.problem = name + " has " + samples + " above full scale" + channels + lines.str();
        a.cause = "Float samples keep values above full scale, so this output is not clipped, "
                  "but converting it to integer samples later (for a CD, a 24-bit file or a "
                  "playback device) will clip them.";
        if (!beyond)
            a.cause += " They are within the float rounding of the convolution of full "
                       "scale, which no-clip allows for only in integer output, so they need "
                       "not mean that the input went beyond full scale.";
    }
    if (no_clip && beyond && !input_over)
        a.fix = "Lower --gain-db below the no-clip figure reported above" + lower +
                ". The computed output exceeded the filter bound despite input within full scale.";
    else if (no_clip && beyond)
        a.fix = "Lower --gain-db below the no-clip figure reported above" + lower +
                ": no-clip keeps full-scale input within full scale, and this input goes beyond "
                "full scale.";
    else if (no_clip && !integer)
        a.fix = "Lower --gain-db a little below the no-clip figure reported above; 0.001 dB "
                "more attenuation is enough.";
    else if (beyond)
        a.fix = "Render again with --gain-db no-clip, which keeps full-scale input within full "
                "scale" +
                (lower.empty() ? std::string() : ", or lower --gain-db" + lower) + ".";
    else
        a.fix = "Render again with --gain-db no-clip, which leaves room for rounding, dither and "
                "noise shaping, or lower --gain-db a little.";
    if (!integer)
        a.fix =
            "To keep it within full scale: " +
            std::string(1, static_cast<char>(std::tolower(static_cast<unsigned char>(a.fix[0])))) +
            a.fix.substr(1);
    return convolver::detail::cli_message("convolver", integer ? "warning" : "note",
                                          convolver::detail::advice_text(a));
}
constexpr std::pair<std::string_view, convolver::Container> containers[]{
    {"wav", convolver::Container::wav}, {"rf64", convolver::Container::rf64},
    {"w64", convolver::Container::w64}, {"aiff", convolver::Container::aiff},
    {"caf", convolver::Container::caf}, {"flac", convolver::Container::flac},
    {"raw", convolver::Container::raw}};
constexpr std::pair<std::string_view, convolver::SampleType> samples[]{
    {"pcm8", convolver::SampleType::pcm8},     {"pcm16", convolver::SampleType::pcm16},
    {"pcm24", convolver::SampleType::pcm24},   {"pcm32", convolver::SampleType::pcm32},
    {"float", convolver::SampleType::float32}, {"double", convolver::SampleType::float64}};
std::string_view container_text(convolver::Container container) {
    for (const auto& [text, value] : containers)
        if (value == container)
            return text;
    return {};
}
// DIAG-14: the container an output's extension names, if it names one.
std::optional<convolver::Container> named_container(const std::filesystem::path& path) {
    using convolver::Container;
    const auto extension = convolver::detail::ascii_lower(utf8_string(path.extension()));
    constexpr std::pair<std::string_view, Container> extensions[]{
        {".wav", Container::wav},   {".wave", Container::wav}, {".rf64", Container::rf64},
        {".w64", Container::w64},   {".aif", Container::aiff}, {".aiff", Container::aiff},
        {".aifc", Container::aiff}, {".caf", Container::caf},  {".flac", Container::flac},
        {".raw", Container::raw},   {".pcm", Container::raw}};
    for (const auto& [text, value] : extensions)
        if (extension == text)
            return value;
    return std::nullopt;
}
// IO-24: the type an output named for a container gets without
// --output-format: float, as the default wav-float, or 24-bit PCM for FLAC,
// which has no float type.
std::optional<convolver::OutputEncoding> named_format(const std::filesystem::path& path) {
    using convolver::Container;
    const auto named = named_container(path);
    if (!named)
        return std::nullopt;
    return convolver::OutputEncoding{*named, *named == Container::flac
                                                 ? convolver::SampleType::pcm24
                                                 : convolver::SampleType::float32};
}
// CONTAINER-TYPE, as --output-format takes it.
std::string format_text(convolver::OutputEncoding format) {
    std::string type{container_text(format.container)};
    for (const auto& [text, value] : samples)
        if (value == format.sample) {
            type += '-';
            type += text;
        }
    return type;
}
// DIAG-14: --output-format chose another file type than the output's name
// says (wav-pcm24 for out.flac): a warning, as the file is still written. RF64
// is often named .wav, so that is no warning.
std::string named_type_warning(const std::filesystem::path& output,
                               convolver::OutputEncoding format) {
    using convolver::Container;
    const auto named = named_format(output);
    if (!named || named->container == format.container ||
        (named->container == Container::wav && format.container == Container::rf64))
        return {};
    const auto type = format_text(format);
    // As the guides name them: WAV, FLAC; raw stays lower case.
    const auto shown = [](Container c) {
        std::string text{container_text(c)};
        if (c != Container::raw)
            for (auto& ch : text)
                ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
        return text;
    };
    const auto wanted = std::string(container_text(named->container));
    return convolver::detail::cli_message(
        "convolver", "warning",
        convolver::detail::advice_text(
            {.problem = utf8_string(output) + " will be written as " + shown(format.container) +
                        " (" + type + "), not " + shown(named->container) + " as its name says",
             .cause = "--output-format " + type + " chooses the file type, whatever the name.",
             // A build without FLAC would refuse the name's own type.
             .fix = convolver::available(named->container)
                        ? "To write " + shown(named->container) +
                              ", leave out --output-format (the name then gives " +
                              format_text(*named) + ") or give another " + wanted +
                              "- type; otherwise give the output a ." +
                              std::string(container_text(format.container)) + " name."
                        : "This build cannot write " + shown(named->container) +
                              ", so give the output a ." +
                              std::string(container_text(format.container)) + " name."}));
}
// The refusal when this build's libsndfile cannot write FLAC, which
// --output-format or (IO-24) the output's name asks for.
[[noreturn]] void no_flac(const std::string& asked, bool by_name) {
    throw convolver::detail::UsageError(
        {.problem = "this build of Convolver cannot write FLAC, which " + asked + " asks for",
         .cause = "Its libsndfile was built without FLAC support.",
         .fix =
             std::string(by_name ? "Give the output a .wav name, or choose another container with "
                                   "--output-format, such as wav-pcm24"
                                 : "Choose another container, such as --output-format wav-pcm24") +
             ", and convert to FLAC afterwards if you need it (for example with flac)."});
}
// CONTAINER-TYPE, for example wav-pcm24 or flac-pcm16.
std::optional<convolver::OutputEncoding> parse_output_format(std::string_view name) {
    const auto dash = name.find('-');
    if (dash == std::string_view::npos)
        return std::nullopt;
    convolver::OutputEncoding result;
    bool container = false, sample = false;
    for (const auto& [text, value] : containers)
        if (name.substr(0, dash) == text) {
            result.container = value;
            container = true;
        }
    for (const auto& [text, value] : samples)
        if (name.substr(dash + 1) == text) {
            result.sample = value;
            sample = true;
        }
    if (!container || !sample || !convolver::supported(result))
        return std::nullopt;
    return result;
}
#ifndef _WIN32
// Whether two paths, one of them naming a descriptor, lead to the same
// regular file.
bool same_descriptor_file(const std::filesystem::path& a, const std::filesystem::path& b) {
    const auto identity = [](const std::filesystem::path& path, struct stat& info) {
        if (const auto descriptor = convolver::cli::named_descriptor(path))
            return fstat(*descriptor, &info) == 0;
        return stat(path.c_str(), &info) == 0;
    };
    struct stat a_info{}, b_info{};
    // Only a regular file can be overwritten; a terminal or pipe on both is not.
    return (convolver::cli::named_descriptor(a) || convolver::cli::named_descriptor(b)) &&
           identity(a, a_info) && S_ISREG(a_info.st_mode) && identity(b, b_info) &&
           a_info.st_dev == b_info.st_dev && a_info.st_ino == b_info.st_ino;
}
#endif
// Whether writing b would overwrite a. Existing files are compared by
// identity (device and inode, or the Windows file ID), a /dev/stdin or
// /dev/fd/N by the file its descriptor has open. The spelled
// paths are compared only when that cannot decide, such as when the output
// does not exist yet. IO-16: a pipe's /dev/fd/N or /dev/stdin has no
// canonical form (on Linux it links to "pipe:[N]"), so when either path has
// none, both are compared as absolute, lexically normal paths instead of
// stopping the command with an error.
bool same_file(const std::filesystem::path& a, const std::filesystem::path& b) {
    if (a == "-" || b == "-")
        return false;
#ifndef _WIN32
    if (same_descriptor_file(a, b))
        return true;
#endif
    std::error_code ec;
    if (std::filesystem::equivalent(a, b, ec) && !ec)
        return true;
    std::error_code a_error, b_error;
    const auto a_path = std::filesystem::weakly_canonical(a, a_error);
    const auto b_path = std::filesystem::weakly_canonical(b, b_error);
    if (!a_error && !b_error)
        return a_path == b_path;
    const auto plain = [](const std::filesystem::path& p) {
        std::error_code absolute_error;
        const auto absolute = std::filesystem::absolute(p, absolute_error);
        return (absolute_error ? p : absolute).lexically_normal();
    };
    return plain(a) == plain(b);
}
bool same_stdin(const std::filesystem::path& output) {
    if (output == "-")
        return false; // Shell redirection has already opened stdout.
#ifdef _WIN32
    BY_HANDLE_FILE_INFORMATION input_info{}, output_info{};
    const auto input = reinterpret_cast<HANDLE>(_get_osfhandle(0));
    if (!GetFileInformationByHandle(input, &input_info))
        return false;
    const auto target = CreateFileW(output.c_str(), FILE_READ_ATTRIBUTES,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                    OPEN_EXISTING, 0, nullptr);
    if (target == INVALID_HANDLE_VALUE)
        return false;
    const bool valid = GetFileInformationByHandle(target, &output_info) != 0;
    CloseHandle(target);
    return valid && input_info.dwVolumeSerialNumber == output_info.dwVolumeSerialNumber &&
           input_info.nFileIndexHigh == output_info.nFileIndexHigh &&
           input_info.nFileIndexLow == output_info.nFileIndexLow;
#else
    return same_descriptor_file("/dev/stdin", output);
#endif
}
// IO-17: a filter on a pipe is read whole into a temporary file and loaded
// from there, because loading may open it more than once: to tell a sound
// file from a configuration, to decode it, and again for a default routing
// (EDGE-3). The copy keeps the pipe's file name in a private folder, which is
// removed once the filter is loaded.
class PipedFilter {
  public:
    explicit PipedFilter(const std::filesystem::path& path) : original_(path), path_(path) {
#ifndef _WIN32 // Windows has no /dev/fd, and convolver::cli::is_stream() is false there.
        if (convolver::cli::is_stream(path))
            copy();
#endif
    }
    PipedFilter(const PipedFilter&) = delete;
    PipedFilter& operator=(const PipedFilter&) = delete;
    ~PipedFilter() {
        remove();
    }
    // What to load: the copy, or the filter itself when it is a file.
    const std::filesystem::path& path() const noexcept {
        return path_;
    }
    // A loading error about the copy, told about the pipe it came from.
    [[noreturn]] void rethrow(const std::exception& error) const {
        if (folder_.empty())
            throw;
        auto advice = convolver::detail::advice_of(error);
        const auto replace = [](std::string& text, const std::string& from, const std::string& to) {
            for (auto at = text.find(from); at != std::string::npos;
                 at = text.find(from, at + to.size()))
                text.replace(at, from.size(), to);
        };
        const auto copy = utf8_string(path_), folder = utf8_string(folder_);
        for (auto* part : {&advice.problem, &advice.cause, &advice.fix, &advice.note})
            replace(*part, copy, utf8_string(original_));
        // Any other path in the folder came from a relative name in the copy.
        bool relative = false;
        for (const auto* part : {&advice.problem, &advice.cause, &advice.fix, &advice.note})
            relative = relative || part->find(folder) != std::string::npos;
        if (relative) {
            replace(advice.problem, utf8_string(folder_ / ""), ""); // DIAG-7 (utf8.hpp).
            advice.cause = "The filter came from a pipe, so Convolver read it into a temporary "
                           "file to load it, and a relative file name in it is looked for beside "
                           "that copy, not beside the pipe.";
            advice.fix = "Name the files in the filter with full paths, or save the filter to a "
                         "file in the folder that holds them.";
            advice.note.clear();
        }
        throw convolver::detail::AdvisedError<std::runtime_error>(std::move(advice));
    }

  private:
#ifndef _WIN32
    void copy() {
        // A larger file is no filter Convolver loads (max_decoded_samples).
        constexpr std::size_t limit = convolver::detail::max_decoded_samples * sizeof(double) +
                                      convolver::detail::max_text_bytes;
        std::ifstream in(original_, std::ios::binary);
        // PERF-38: each 64 KiB read goes straight to the private temporary
        // file, rather than the whole pipe first into memory, with the same
        // limit; the folder is removed on any failure.
        std::size_t copied = 0;
        try {
            std::error_code ec;
            const auto temporary = std::filesystem::temp_directory_path(ec);
            if (ec)
                throw std::system_error(ec, "there is no temporary folder");
            auto pattern = utf8_string(temporary / "convolver-XXXXXX");
            if (!mkdtemp(pattern.data()))
                throw std::system_error(errno, std::generic_category(),
                                        "cannot make a folder in " + utf8_string(temporary));
            folder_ = utf8_path(pattern);
            const auto name = original_.filename();
            path_ = folder_ / (name.empty() ? std::filesystem::path("filter") : name);
            // The folder is new and private (mkdtemp), so nothing else is in it.
            std::ofstream out(path_, std::ios::binary);
            std::array<char, 65536> buffer{};
            while (in && out && copied <= limit) {
                in.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
                const auto count = static_cast<std::size_t>(in.gcount());
                out.write(buffer.data(), static_cast<std::streamsize>(count));
                copied += count;
            }
            out.close();
            if (!out)
                throw std::system_error(errno, std::generic_category(),
                                        "cannot write " + utf8_string(path_));
        } catch (const std::system_error& error) {
            remove();
            throw convolver::detail::AdvisedError<std::runtime_error>(
                {.problem = "cannot copy the filter from " + utf8_string(original_) +
                            " to a temporary file",
                 .cause =
                     std::string("It is a pipe, so Convolver reads it whole into a temporary file "
                                 "before loading it, and ") +
                     error.what() + ".",
                 .fix = "Check that the temporary folder (TMPDIR, or /tmp) exists, is writable and "
                        "has room for the filter, or save the filter to a file first."});
        }
        if (in.bad() || (!in.eof() && copied <= limit)) {
            remove();
            throw convolver::detail::AdvisedError<std::runtime_error>(
                {.problem = "cannot read the filter from " + utf8_string(original_),
                 .cause = "It is a pipe, and reading it failed.",
                 .fix = "Check the command that writes it, or save the filter to a file first."});
        }
        if (copied > limit) {
            remove();
            throw convolver::detail::AdvisedError<std::runtime_error>(
                {.problem = "the filter from " + utf8_string(original_) + " is too large",
                 .cause = "It is a pipe, so Convolver reads it whole before loading it, and it is "
                          "longer "
                          "than any filter Convolver loads (" +
                          std::to_string(limit / (1024 * 1024)) + " MiB).",
                 .fix = "Check that the command writes the filter you meant."});
        }
    }
#endif
    void remove() noexcept {
        if (folder_.empty())
            return;
        std::error_code ec;
        std::filesystem::remove_all(folder_, ec);
        folder_.clear();
    }
    std::filesystem::path original_, path_, folder_;
};
// The input, opened. IO-17: when a pipe cannot be read, say that the pipe is
// the likely reason: libsndfile reads WAV and AIFF from a pipe, but most
// other formats only from a file it can go back in.
convolver::AudioReader open_input(const std::filesystem::path& input,
                                  std::optional<convolver::RawSpec> raw,
                                  convolver::RawEncoding encoding) {
    try {
        return convolver::AudioReader(convolver::cli::readable_path(input), raw, encoding);
    } catch (const std::exception& error) {
        if (raw || !convolver::cli::is_stream(input))
            throw;
        const auto reported = convolver::detail::advice_of(error);
        convolver::Advice advice{
            .problem = reported.problem,
            .cause =
                "It comes from a pipe, which can be read only once, from the start. libsndfile "
                "reads WAV and AIFF that way, but most other formats, such as FLAC, only from a "
                "file.",
            .fix = "Save the input to a file and give that, or have the command write WAV (FFmpeg: "
                   "-f wav -), or send headerless samples to --input - with --raw-input (see 'RAW "
                   "streams' in the command-line guide).",
            .note = reported.cause.empty() ? std::string{}
                                           : "libsndfile's own reason: " + reported.cause};
        throw convolver::detail::AdvisedError<std::runtime_error>(std::move(advice));
    }
}
std::string read_wisdom(const std::filesystem::path& path) {
    if (path == "-")
        bad_option("--fft-wisdom cannot read standard input", {},
                   "Give the path of a wisdom file that --tune-fft saved.");
    std::error_code read_error;
    const auto file = convolver::detail::open_input_file(path, read_error);
    if (!file) {
        auto failure = convolver::detail::open_failure(path, read_error); // ROBUST-14
        throw convolver::detail::AdvisedError<std::runtime_error>(
            {.problem = "cannot open the FFTW wisdom file " + utf8_string(path),
             .cause = failure ? std::move(failure->cause) : "There is no file at that path.",
             .fix = failure ? std::move(failure->fix)
                            : "Check the path, or save wisdom first with --tune-fft."});
    }
    constexpr std::size_t limit = 1024 * 1024;
    auto text = convolver::detail::bounded_read(file.get(), read_error, limit);
    if (read_error)
        refuse("cannot read the FFTW wisdom file " + utf8_string(path),
               "The system could not read it" + convolver::detail::system_detail(read_error) + ".",
               "Check the file and its disk, or save wisdom again with --tune-fft.");
    if (text.size() > limit)
        refuse("the FFTW wisdom file " + utf8_string(path) + " is too large",
               "It is over 1 MiB, far more than the wisdom --tune-fft saves, so --tune-fft did "
               "not save it.",
               "Give the file that --tune-fft saved.");
    return text;
}
// DIAG-55: FFTW says only that it refused the text, so name what a refused
// wisdom file can be. Text with a NUL in it is refused before FFTW reads it.
void use_wisdom(const std::filesystem::path& path) {
    const auto text = read_wisdom(path);
    try {
        convolver::import_fft_wisdom(text);
    } catch (const std::invalid_argument&) {
        refuse("cannot use the FFTW wisdom file " + utf8_string(path),
               text.empty() ? "It is empty."
                            : "It is not wisdom that --tune-fft saved, or another version or "
                              "build of FFTW saved it.",
               "Save wisdom again with this program (convolver --tune-fft NEW_FILE) and give "
               "that file.");
    }
}
} // namespace
int run(int argc, char** argv) {
    try {
        const std::string_view first = argc > 1 ? argv[1] : "";
        if (first == "--compare")
            return convolver::cli::run_comparison(argc, argv);
        if (first == "--combine")
            return convolver::cli::run_combination(argc, argv);
        if (convolver::cli::is_inspection(argc, argv))
            return convolver::cli::run_inspection(argc, argv);

        std::filesystem::path filter, input, output;
        std::filesystem::path wisdom, tune;
        convolver::FftOptions fft_options;
        bool explicit_plan = false, audio_options = false;
        std::optional<convolver::RawSpec> raw;
        convolver::OutputEncoding format;
        convolver::RawEncoding raw_encoding, raw_filter_encoding;
        std::optional<convolver::Dither> dither;
        std::optional<std::uint64_t> dither_seed;
        std::optional<convolver::NoiseShaping> shaping;
        unsigned valid_bits = 0;
        // --block-size, the latency: 0, the plug-ins' default Latency, gives
        // their output sample for sample (PLUG-2). Without it a file render
        // may use detail::offline_latency instead (PERF-76).
        std::size_t block = 0, output_channels = 0;
        bool block_chosen = false;
        float gain = 1;
        std::optional<std::string> automatic_gain;
        bool keep = false, speaker_map = false, raw_format = false, raw_filter_format = false,
             format_chosen = false;
        for (int i = 1; i < argc; ++i) {
            std::string option = argv[i];
            auto value = [&]() -> std::string {
                if (++i >= argc)
                    bad_option(option + " needs a value", "It is the last argument.",
                               "Write its value after it; convolver --help lists each option.");
                return argv[i];
            };
            if (option == "--help" || option == "-h") {
                std::cout << help;
                return 0;
            }
            if (option == "--version") {
                std::cout << "Convolver portable " << CONVOLVER_VERSION_STRING
                          << "\nFFT backend: " << convolver::fft_backend_name() << " / "
                          << convolver::fft_backend_version()
                          << "\nCPU kernels: " << convolver::cpu_kernels_name() << '\n'
                          << convolver::sndfile_version()
                          << (convolver::available(convolver::Container::flac)
                                  ? " (FLAC output available)\n"
                                  : " (no FLAC output: built without FLAC)\n");
                return 0;
            }
            if (option == "--filter")
                filter = utf8_path(value());
            else if (option == "--input")
                input = utf8_path(value());
            else if (option == "--output")
                output = utf8_path(value());
            else if (option == "--fft-wisdom")
                wisdom = utf8_path(value());
            else if (option == "--tune-fft")
                tune = utf8_path(value());
            else if (option == "--fft-plan") {
                explicit_plan = true;
                const auto mode = value();
                if (mode == "estimate")
                    fft_options.planning = convolver::FftPlanning::estimate;
                else if (mode == "measure")
                    fft_options.planning = convolver::FftPlanning::measure;
                else if (mode == "patient")
                    fft_options.planning = convolver::FftPlanning::patient;
                else if (mode == "exhaustive")
                    fft_options.planning = convolver::FftPlanning::exhaustive;
                else
                    bad_option("--fft-plan " + mode + " is not a planning mode", {},
                               "Use estimate, measure, patient or exhaustive.");
            } else if (option == "--fft-time-limit") {
                const auto text = value();
                const auto seconds = number(text);
                if (!seconds || !(*seconds > 0) || *seconds > 86400)
                    bad_option("--fft-time-limit " + text + " is not a time limit",
                               "It takes a number of seconds above 0 and at most 86400 (a day).",
                               "Write a number of seconds, such as --fft-time-limit 60.");
                fft_options.time_limit_seconds = *seconds;
            } else if (option == "--output-channels") {
                audio_options = true;
                output_channels = count(value(), option);
                if (output_channels > convolver::max_channel_count)
                    bad_option("--output-channels " + std::to_string(output_channels) +
                                   " is too many",
                               "Convolver handles 1 to " +
                                   std::to_string(convolver::max_channel_count) + " channels.",
                               "Ask for at most " + std::to_string(convolver::max_channel_count) +
                                   " channels.");
            } else if (option == "--block-size") {
                block = count(value(), option, "--block-size 256", 0); // 0: zero latency.
                block_chosen = true;
                // DIAG-35: out of range is a usage mistake, as in --inspect.
                if (block > convolver::max_block_frames)
                    bad_option("--block-size " + std::to_string(block) + " is too large",
                               "The latency is 0 to " +
                                   std::to_string(convolver::max_block_frames) + " frames.",
                               "Use a smaller latency, such as --block-size 256.");
            } else if (option == "--keep-latency") {
                keep = true;
                audio_options = true;
            } else if (option == "--raw-input") {
                audio_options = true;
                const auto rate =
                    count(value(), "--raw-input's sample rate", "--raw-input 48000 2");
                const auto channels =
                    count(value(), "--raw-input's channel count", "--raw-input 48000 2");
                if (rate > static_cast<std::size_t>(convolver::max_sample_rate) ||
                    channels > convolver::max_channel_count)
                    bad_option("--raw-input " + std::to_string(rate) + " " +
                                   std::to_string(channels) + " is beyond Convolver's limits",
                               "Convolver handles rates up to " +
                                   std::to_string(convolver::max_sample_rate) + " Hz and up to " +
                                   std::to_string(convolver::max_channel_count) + " channels.",
                               "Check the rate and channel count, such as --raw-input 48000 2.");
                raw = convolver::RawSpec{static_cast<int>(rate), channels};
            } else if (option == "--raw-format" || option == "--raw-filter-format") {
                audio_options = true;
                const bool for_filter = option == "--raw-filter-format";
                const auto name = value();
                const auto parsed = convolver::parse_raw_encoding(name);
                if (!parsed)
                    bad_option((for_filter ? "unsupported raw filter format: "
                                           : "unsupported raw format: ") +
                                   name,
                               {},
                               "Use s16le, s24le, s32le, f32le or f64le, or the same with be for "
                               "big-endian.");
                (for_filter ? raw_filter_encoding : raw_encoding) = *parsed;
                (for_filter ? raw_filter_format : raw_format) = true;
            } else if (option == "--gain-db") {
                audio_options = true;
                auto text = value();
                if (text == "auto" || text == "no-clip") {
                    automatic_gain = text;
                    continue;
                }
                automatic_gain.reset();
                const auto db = number(text);
                if (!db)
                    bad_option("--gain-db " + text + " is not a gain",
                               "--gain-db takes a number of decibels (such as -6), 'no-clip' or "
                               "'auto'.",
                               "Write the gain as a number, such as --gain-db -6, or use "
                               "--gain-db no-clip to keep full-scale input within full scale.");
                const double linear = std::pow(10., *db / 20.);
                if (!std::isfinite(*db) || !std::isfinite(linear) ||
                    linear > std::numeric_limits<float>::max())
                    bad_option("--gain-db " + text + " is too large",
                               "The gain must fit in a 32-bit float, so at most about 770 dB.",
                               "Use a smaller gain, such as --gain-db -6, or --gain-db no-clip.");
                gain = static_cast<float>(linear);
            } else if (option == "--speaker-map") {
                audio_options = true;
                if (const auto map = value(); map != "cfg")
                    bad_option("--speaker-map " + map + " is not a speaker map",
                               "Convolver can only label the output with the speakers in the "
                               "configuration's channel mask.",
                               "Write --speaker-map cfg.");
                speaker_map = true;
            } else if (option == "--output-format") {
                audio_options = true;
                const auto name = value();
                const auto parsed = parse_output_format(name);
                if (!parsed)
                    bad_option("unsupported output format: " + name,
                               "An output format is CONTAINER-TYPE: wav, rf64, w64, aiff, caf or "
                               "raw with pcm16, pcm24, pcm32, float or double (wav, rf64, w64, "
                               "aiff and caf also pcm8), or flac with pcm8, pcm16 or pcm24.",
                               "Use one of those, such as --output-format wav-pcm24.");
                if (!convolver::available(parsed->container))
                    no_flac("--output-format " + name, false);
                format = *parsed;
                format_chosen = true;
            } else if (option == "--dither") {
                audio_options = true;
                dither = usage_value([&] { return convolver::cli::parse_dither(value()); });
            } else if (option == "--noise-shaping") {
                audio_options = true;
                shaping = usage_value([&] { return convolver::cli::parse_noise_shaping(value()); });
            } else if (option == "--valid-bits") {
                audio_options = true;
                const auto bits = count(value(), option);
                if (bits < 8 || bits > 32)
                    bad_option("--valid-bits " + std::to_string(bits) + " is out of range", {},
                               "Use 8 to 32 bits.");
                valid_bits = static_cast<unsigned>(bits);
            } else if (option == "--dither-seed") {
                audio_options = true;
                const auto text = value();
                std::uint64_t seed = 0;
                const auto [end, error] =
                    std::from_chars(text.data(), text.data() + text.size(), seed);
                if (error != std::errc{} || end != text.data() + text.size())
                    bad_option("--dither-seed " + text + " is not a seed", {},
                               "Use a whole number of 0 or more, such as --dither-seed 1.");
                dither_seed = seed;
            } else if (option == "--compare")
                // DIAG-56: it is a mode only as the first argument.
                bad_option("--compare must be the first argument",
                           "A comparison takes two files and nothing else.",
                           "Write convolver --compare OUTPUT EXPECTED.");
            else if (option == "--combine")
                bad_option("--combine must be the first argument",
                           "Combining takes filters and writes one, with no audio.",
                           "Write convolver --combine room.cfg crossover.cfg --output new.cfg.");
            else
                bad_option("unknown option: " + option, {},
                           "Check its spelling; convolver --help lists every option.");
        }
        // IO-24: without --output-format the output's extension picks the type.
        if (!format_chosen && !output.empty() && output != "-")
            if (const auto named = named_format(output)) {
                if (!convolver::available(named->container))
                    no_flac("the output's name " + utf8_string(output.filename()), true);
                format = *named;
            }
        if (speaker_map && format.container != convolver::Container::wav &&
            format.container != convolver::Container::rf64)
            bad_option("--speaker-map needs a wav- or rf64- output format",
                       format.container == convolver::Container::raw
                           ? "Headerless raw output has nowhere to keep speaker labels."
                       : format.container == convolver::Container::caf ||
                               format.container == convolver::Container::aiff
                           ? "CAF and AIFF files label speakers with Apple's layouts, which "
                             "cannot keep WAVE's back and side speakers apart, so the labels "
                             "would change meaning."
                           : "libsndfile, which writes the file, cannot store speaker labels in "
                             "this format.",
                       "Use a wav or rf64 output format, such as --output-format wav-float or "
                       "rf64-float (or give the output a .wav name), or leave out "
                       "--speaker-map.");
        if (raw_format && !raw)
            bad_option("--raw-format needs --raw-input RATE CHANNELS",
                       "--raw-format says how headerless input samples are stored, which only "
                       "applies with --raw-input.",
                       "Add --raw-input with the rate and channel count, such as --raw-input "
                       "48000 2, or leave out --raw-format.");
        const auto bits = convolver::container_bits(format.sample);
        const auto pcm_only = [](const std::string& what) {
            bad_option(what + " applies only to integer PCM output",
                       "Float output keeps every sample exactly, so there is nothing to dither "
                       "or shape.",
                       "Choose an integer output format, such as --output-format wav-pcm16, or "
                       "leave out " +
                           what + ".");
        };
        if (!bits && dither && *dither != convolver::Dither::none)
            pcm_only("--dither");
        if (!bits && shaping && *shaping != convolver::NoiseShaping::none)
            pcm_only("--noise-shaping");
        if (valid_bits && !bits)
            pcm_only("--valid-bits");
        if (valid_bits && valid_bits > bits)
            bad_option(
                "--valid-bits " + std::to_string(valid_bits) + " exceeds the output container's " +
                    std::to_string(bits) + " bits",
                {}, "Use at most " + std::to_string(bits) + " valid bits, or a larger container.");
        if ((!wisdom.empty() || !tune.empty()) && !convolver::fft_supports_wisdom())
            bad_option("tuning and wisdom require the FFTW backend",
                       std::string("This build uses ") + convolver::fft_backend_name() +
                           ", which plans its transforms itself.",
                       "Leave out --tune-fft and --fft-wisdom, or use a build with FFTW "
                       "(convolver --version names the FFT backend).");
        // DIAG-35: found here from the build, not once the files are read.
        if (fft_options.planning != convolver::FftPlanning::estimate &&
            !convolver::fft_supports_wisdom())
            bad_option("measured planning (--fft-plan measure, patient or exhaustive) requires "
                       "the FFTW backend",
                       std::string("This build uses ") + convolver::fft_backend_name() +
                           ", which plans its transforms itself.",
                       "Leave out --fft-plan and --fft-time-limit, or use a build with FFTW "
                       "(convolver --version names the FFT backend).");
        if (fft_options.time_limit_seconds > 0 &&
            fft_options.planning == convolver::FftPlanning::estimate && tune.empty())
            bad_option("--fft-time-limit needs --fft-plan measure, patient or exhaustive",
                       "estimate, the default, takes no time to plan.",
                       "Add --fft-plan measure, or leave out --fft-time-limit.");
        if (!tune.empty()) {
            if (tune == "-" || !filter.empty() || !input.empty() || !output.empty() ||
                !wisdom.empty() || audio_options)
                bad_option("--tune-fft needs a new file path and accepts only --block-size, "
                           "--fft-plan and --fft-time-limit",
                           "It only measures FFT plans and saves them; it filters nothing.",
                           "Run --tune-fft on its own, then pass the file to --fft-wisdom when "
                           "filtering.");
            if (explicit_plan && fft_options.planning == convolver::FftPlanning::estimate)
                bad_option("--tune-fft cannot use --fft-plan estimate",
                           "Estimate planning measures nothing, so there is nothing to save.",
                           "Use --fft-plan measure, patient or exhaustive, or leave it out for "
                           "patient.");
            // Reject existing targets before the potentially lengthy calibration.
            if (convolver::detail::output_exists(tune, false))
                refuse(utf8_string(tune) + " already exists", "--tune-fft never replaces a file.",
                       "Choose a new file name, or remove the old file first.");
            if (!explicit_plan)
                fft_options.planning = convolver::FftPlanning::patient;
            convolver::tune_fft(block, fft_options);
            const auto wisdom_text = convolver::export_fft_wisdom();
            convolver::detail::write_new_file(tune, std::as_bytes(std::span(wisdom_text)));
            std::cout << "Saved FFTW wisdom for every transform size the engine uses, "
                         "which serves every --block-size (forward and inverse plans)\n";
            return 0;
        }
        if (filter.empty() || input.empty() || output.empty())
            bad_option(std::string(filter.empty()  ? "--filter"
                                   : input.empty() ? "--input"
                                                   : "--output") +
                           " is missing",
                       "Filtering needs a filter, an input and an output.",
                       "Give all three, such as: convolver --filter room.cfg --input in.wav "
                       "--output out.wav (convolver --help lists the rest).");
        // DIAG-35: a standard stream without the raw format it needs is a
        // mistake on the command line, found here rather than when it opens.
        if (input == "-" && !raw)
            bad_option("reading audio from standard input ('-') needs --raw-input RATE CHANNELS",
                       "A pipe carries headerless samples (little-endian float32 unless "
                       "--raw-format says otherwise), so the sample rate and channel count must "
                       "be given on the command line.",
                       "Add --raw-input with the rate and channel count, such as --raw-input "
                       "48000 2.");
        if (output == "-" && format.container != convolver::Container::raw)
            bad_option("writing audio to standard output ('-') needs a raw output format",
                       "A file header cannot be completed on a pipe.",
                       "Add a raw output format, such as --output-format raw-float.");
        const bool replaces_filter = same_file(filter, output);
        if (replaces_filter || same_file(input, output) || (input == "-" && same_stdin(output)))
            refuse("the output is the same file as the " +
                       std::string(replaces_filter ? "filter" : "input"),
                   "Convolver writes the output while it still reads the input and filter, "
                   "so writing over either would destroy it.",
                   "Choose another output name.");
        if (!wisdom.empty()) {
            if (same_file(wisdom, output))
                refuse("the output is the same file as the FFTW wisdom file", {},
                       "Choose another output name.");
            use_wisdom(wisdom);
            fft_options.wisdom_only = true;
        }
        auto reader = open_input(input, raw, raw_encoding);
        const auto info = reader.info();
        if (format_chosen && output != "-") // DIAG-14: once the input has opened.
            std::cerr << named_type_warning(output, format);
        std::vector<std::filesystem::path> dependencies, raw_filters;
        auto layout = convolver::detail::FilterLayout::as_is;
        // IO-17: a filter from a pipe is loaded from a copy, removed once loaded.
        const bool piped_filter = convolver::cli::is_stream(filter);
        auto config = [&] {
            const PipedFilter piped(convolver::cli::readable_path(filter));
            try {
                return convolver::detail::load_configuration(
                    piped.path(),
                    convolver::ConfigurationSelection{info.sample_rate, info.channels,
                                                      output_channels, raw_filter_encoding},
                    convolver::detail::libsndfile_files(),
                    {.source_paths = &dependencies,
                     .raw_filters = &raw_filters,
                     .chosen_layout = &layout});
            } catch (const std::exception& error) {
                piped.rethrow(error);
            }
        }();
        // EDGE-3: a default routing is said, as the plug-ins' Status says it.
        if (layout == convolver::detail::FilterLayout::each_channel)
            std::cerr << "convolver: the filter has one input and one output, so it filters "
                         "each of the "
                      << info.channels << " input channels on its own\n";
        else if (layout == convolver::detail::FilterLayout::true_stereo)
            std::cerr << "convolver: the four-channel IR file plays as true stereo: left to "
                         "left, left to right, right to left, right to right\n";
        // ROBUST-11: a filter that plays as silence is used as asked, with a
        // warning; --gain-db auto and no-clip give it no figure (below).
        const bool silent = convolver::detail::plays_silence(config);
        if (silent)
            std::cerr << convolver::detail::cli_message(
                "convolver", "warning",
                convolver::detail::advice_text(
                    {.problem = utf8_string(filter) +
                                " plays as silence: every tap of its IRs is zero or below the "
                                "smallest normal float (about 1.2e-38)",
                     .cause = "Taps below that play as zero, so the output will be silent.",
                     .fix =
                         "Check that the right IR files are named, and how they were exported or "
                         "scaled."}));
        convolver::cli::note_raw_filters(raw_filters, filter, raw_filter_encoding,
                                         config.sample_rate, raw_filter_format, piped_filter);
        if (raw_filter_format && raw_filters.empty())
            std::cerr << "convolver: --raw-filter-format has no effect: the configuration "
                         "has no headerless .pcm or .raw filters\n";
        for (const auto& source : dependencies)
            if (same_file(source, output))
                refuse("the output is the same file as " + utf8_string(source),
                       "The configuration reads that file, so writing over it would destroy "
                       "the filter.",
                       "Choose another output name.");
        // TPDF dither by default below 20 significant bits, and advice on
        // pointless or clearly beaten choices (dither_advice.hpp).
        const auto plan = convolver::cli::plan_quantization(bits, valid_bits,
                                                            static_cast<unsigned>(info.sample_rate),
                                                            dither, shaping, dither_seed);
        for (const auto& note : plan.notes)
            std::cerr << "convolver: " << note << '\n';
        const auto& quantization = plan.options;
        double integer_limit = 0;
        bool input_over = false;
        if (automatic_gain && silent) {
            std::cerr << "convolver: --gain-db " << *automatic_gain
                      << " gives no figure for a filter that plays as silence, so the gain "
                         "stays at 0 dB\n";
        } else if (automatic_gain) {
            const bool safe = *automatic_gain == "no-clip";
            // GAIN-2: no-clip needs only the bound, which takes no convolution
            // (about 0.4 ms rather than 70 ms for 65,536 stereo taps); auto
            // filters noise. A zero peak (silent routing) gives 0 dB.
            double peak = 0, db = 0;
            if (safe) {
                convolver::validate_configuration(config);
                const auto sums = convolver::detail::kernel_sums(config);
                peak = convolver::detail::clip_safe_peak(config, sums);
                if (peak > sums.peak)
                    std::cerr
                        << "convolver: no-clip reserves headroom for routes mixed separately\n";
                // As estimate_attenuation() refuses a noise peak beyond the
                // largest float.
                if (!(peak <= std::numeric_limits<float>::max()))
                    throw convolver::detail::AdvisedError<std::overflow_error>(
                        {.problem =
                             "cannot choose the no-clip gain: the filter's largest possible peak "
                             "is too large for single-precision processing",
                         .cause = "The filter coefficients are far above full scale.",
                         .fix = "Check how the IR files are scaled."});
                db = peak > 0 ? -20 * std::log10(peak) : 0.;
            } else {
                const auto estimate = convolver::estimate_attenuation(config);
                peak = estimate.noise_peak;
                db = estimate.noise_attenuation_db;
                if (db < (peak > 0 ? -20 * std::log10(peak) : 0.))
                    std::cerr << "convolver: auto reserves headroom for routes mixed separately\n";
            }
            // GAIN-3: for integer output, no-clip also leaves room for
            // rounding, dither and noise shaping (H steps, io.hpp) and for the
            // convolution's float rounding, so input within full scale never
            // clips. Float output keeps the bound alone.
            double headroom_db = 0;
            const unsigned significant = quantization.valid_bits ? quantization.valid_bits : bits;
            if (safe && bits) {
                integer_limit = 1 - convolver::quantization_headroom(quantization) /
                                        std::ldexp(1.0, static_cast<int>(significant) - 1);
                headroom_db = -20 * std::log10(integer_limit / (1 + no_clip_rounding));
                db -= headroom_db;
            }
            gain = static_cast<float>(std::pow(10., db / 20.));
            if (!std::isfinite(gain))
                throw convolver::detail::AdvisedError<std::invalid_argument>(
                    {.problem = "the estimated gain is not representable",
                     .cause =
                         "The filter's peak is so small or large that the gain to match it does "
                         "not fit in a 32-bit float.",
                     .fix = "Check the IRs (one may be silent or damaged), or give --gain-db as a "
                            "number."});
            // Printed exactly, so that --gain-db with this figure gives the
            // same gain and the same file.
            std::cerr << "convolver: " << (safe ? "no-clip" : "optimum") << " gain "
                      << exact_decimal(db) << " dB ("
                      << (safe ? "peak bound " : "white-noise peak ")
                      << (peak > 0 && peak < 0.01 ? std::scientific : std::fixed)
                      << std::setprecision(4) << peak << std::fixed;
            if (headroom_db > 0) {
                const bool dithered = quantization.dither != convolver::Dither::none;
                const bool shaped = quantization.noise_shaping != convolver::NoiseShaping::none;
                std::cerr << ", including " << std::setprecision(4) << headroom_db
                          << " dB of headroom for " << significant << "-bit output"
                          << (dithered && shaped ? " with dither and noise shaping"
                              : dithered         ? " with dither"
                              : shaped           ? " with noise shaping"
                                                 : "");
            }
            std::cerr << ")\n";
        }
        // PERF-76: a file render without --block-size runs at the faster
        // offline latency, trimmed, when it plans by estimate without wisdom:
        // measured plans of its larger transforms cost more than they save,
        // tuned wisdom may lack them, and a pipe would wait 16384 frames for
        // its first output: '-', or a path that names one (/dev/stdin, a
        // named pipe, a shell's process substitution).
        const auto piped = [](const std::filesystem::path& path) {
            return path == "-" || convolver::cli::is_stream(path);
        };
        const bool offline = !block_chosen &&
                             fft_options.planning == convolver::FftPlanning::estimate &&
                             wisdom.empty() && !piped(input) && !piped(output);
        convolver::Engine engine(
            config, offline ? convolver::detail::offline_latency(config) : block, fft_options);
        convolver::OutputMetadata metadata;
        if (speaker_map) {
            metadata.channel_mask = config.channel_mask;
            if (!metadata.channel_mask)
                std::cerr << (format.container == convolver::Container::rf64
                                  ? "convolver: the configuration declares no speaker mask; the "
                                    "output gets libsndfile's default RF64 header, which may "
                                    "label the channels\n"
                                  : "convolver: the configuration declares no speaker mask; the "
                                    "output channels stay unlabelled\n");
        }
        // PERF-57: the engine holds its own prepared spectra, so the filter's
        // samples are freed before the output opens and the render starts.
        config = {};
        const auto open_output = [&] {
            try {
                return convolver::AudioWriter(output, {info.sample_rate, engine.output_channels()},
                                              format, quantization, metadata);
            } catch (const std::invalid_argument& e) {
                if (!metadata.channel_mask)
                    throw;
                std::ostringstream text;
                text << "--speaker-map: the configuration's channel mask 0x" << std::hex
                     << metadata.channel_mask << " cannot label this output: " << e.what();
                throw std::invalid_argument(text.str());
            }
        };
        auto writer = open_output();
        // DIAG-1: from here on a failure leaves a partial output, so say so
        // (output safety in the command-line guide).
        try {
            // PERF-15: the whole render (Engine::process, --gain-db and
            // quantization) flushes subnormals to zero, as the plug-ins do.
            const convolver::detail::ScopedFlushDenormals flush;
            constexpr std::size_t chunk = 4096;
            const auto channels = engine.output_channels();
            std::vector<float> in(chunk * engine.input_channels()), out(chunk * channels);
            // --keep-latency keeps only the latency asked for.
            std::size_t skip = engine.latency_frames() - (keep ? block : 0);
            std::uint64_t written = 0; // Output frames so far, for messages.
            // DIAG-5: each channel's peak, and for float output the samples
            // above full scale, for clip_report().
            std::vector<float> peaks(channels);
            std::vector<std::uint64_t> above(channels);
            auto emit = [&](std::size_t frames) {
                const auto drop = std::min(skip, frames);
                skip -= drop;
                auto kept =
                    std::span<float>(out).subspan(drop * channels, (frames - drop) * channels);
                // PERF-46: frame by frame, each sample's channel counted
                // rather than divided out.
                for (std::size_t i = 0, frame = 0; i < kept.size(); ++frame)
                    for (std::size_t c = 0; c < channels; ++c, ++i) {
                        kept[i] *= gain;
                        if (!convolver::detail::finite_sample(kept[i]))
                            throw convolver::detail::AdvisedError<std::runtime_error>(
                                {.problem = "the output overflowed " +
                                            convolver::detail::sample_position(
                                                written + frame, c + 1, info.sample_rate),
                                 .cause = "The sample there is too large for a 32-bit float "
                                          "(infinite, or not a number): the filter's gain, "
                                          "--gain-db or the input's level is too high.",
                                 .fix = "Lower --gain-db, or use '--gain-db no-clip', which keeps "
                                        "full-scale input within full scale."});
                        const auto magnitude = std::abs(kept[i]);
                        // The allowance is empirical. Check the quantizer's actual
                        // precondition before handing over any sample of this chunk.
                        if (integer_limit > 0 && !input_over && magnitude > integer_limit)
                            throw convolver::detail::AdvisedError<std::runtime_error>(
                                {.problem = "no-clip cannot keep the required integer headroom " +
                                            convolver::detail::sample_position(
                                                written + frame, c + 1, info.sample_rate),
                                 .cause = "The computed output exceeded the filter bound despite "
                                          "input within full scale.",
                                 .fix = "Render to wav-float to check the peak, then choose a "
                                        "lower numeric --gain-db."});
                        auto& peak = peaks[c];
                        peak = std::max(peak, magnitude);
                        if (magnitude > 1)
                            ++above[c];
                    }
                written += frames - drop;
                if (!kept.empty())
                    writer.write(kept);
            };
            bool any = false;
            while (const auto frames = reader.read(in)) {
                any = true;
                const auto input_chunk =
                    std::span<const float>(in).first(frames * engine.input_channels());
                if (!input_over && automatic_gain == "no-clip")
                    input_over =
                        std::ranges::any_of(input_chunk, [](float x) { return std::abs(x) > 1; });
                engine.process(input_chunk, out, frames);
                emit(frames);
            }
            if (any) {
                auto remaining = engine.latency_frames() + engine.tail_frames();
                while (remaining) {
                    const auto n = std::min(chunk, remaining);
                    engine.process({}, out, n);
                    emit(n);
                    remaining -= n;
                }
            }
            reader.close();
            writer.close();
            std::cerr << clip_report(
                output == "-" ? std::string("standard output") : utf8_string(output),
                bits ? (quantization.valid_bits ? quantization.valid_bits : bits) : 0, quantization,
                peaks, bits ? writer.clipped_samples() : above, written,
                automatic_gain == "no-clip", input_over);
        } catch (const std::exception& error) {
            auto advice = convolver::detail::advice_of(error);
            const auto incomplete =
                (output == "-" ? std::string("The audio written to standard output")
                               : utf8_string(output)) +
                " is incomplete: it holds only the audio written before this failure, so do not "
                "use it.";
            advice.note = advice.note.empty() ? incomplete : advice.note + " " + incomplete;
            std::cerr << convolver::detail::cli_error("convolver",
                                                      convolver::detail::advice_text(advice));
            return 1;
        }
        return 0;
    } catch (const convolver::detail::UsageError& error) {
        std::cerr << convolver::detail::cli_error("convolver", error.what());
        return 2;
    } catch (const std::exception& error) {
        std::cerr << convolver::detail::cli_error("convolver", error.what());
        return 1;
    }
}
#ifdef _WIN32
int convolver::cli::native_run(int argc, wchar_t** argv) {
    try {
        std::vector<std::string> arguments;
        std::vector<char*> pointers;
        arguments.reserve(static_cast<std::size_t>(argc));
        pointers.reserve(static_cast<std::size_t>(argc));
        for (int i = 0; i < argc; ++i) {
            const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, argv[i], -1,
                                                 nullptr, 0, nullptr, nullptr);
            if (!size)
                throw convolver::detail::UsageError({"invalid Unicode command line"});
            std::string text(static_cast<std::size_t>(size), '\0');
            if (!WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, argv[i], -1, text.data(), size,
                                     nullptr, nullptr))
                throw std::runtime_error("cannot decode command line");
            text.pop_back();
            arguments.push_back(std::move(text));
        }
        for (auto& text : arguments)
            pointers.push_back(text.data());
        return run(argc, pointers.data());
    } catch (const convolver::detail::UsageError& error) {
        std::cerr << convolver::detail::cli_error("convolver", error.what());
        return 2;
    } catch (const std::exception& error) {
        std::cerr << convolver::detail::cli_error("convolver", error.what());
        return 1;
    }
}
#else
int convolver::cli::native_run(int argc, char** argv) {
    return run(argc, argv);
}
#endif
