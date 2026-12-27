// SPDX-License-Identifier: GPL-2.0-or-later
#include "compare_cli.hpp"
#include "advice.hpp"
#include "cli_files.hpp"
#include "convolver/io.hpp"
#include "decimal_text.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <functional>
#include <iostream>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace convolver::cli {
namespace {
constexpr auto usage = R"(Usage: convolver --compare OUTPUT EXPECTED
Compare a rendered sound file with the file it should match, sample for
sample, for example a host's render of input.wav with a first-use example's
expected.wav. The files must have the same sample rate and channel count.
They match when no sample differs by more than 0.0001 times the expected
file's peak (-80 dB), or by two 16-bit steps (0.000061) if that is larger,
which allows for rounding and 16-bit dither. When they differ, Convolver says
whether the output is silent, shifted in time, shorter, louder or quieter, or
inverted.
Exit status: 0 the files match, 1 mismatch or read/write failure, 2 invalid usage.
)";
// 64 Mi samples (256 MiB) per file: over ten minutes of 48 kHz stereo. The
// first pass reads both files a block at a time (PERF-39); only the
// diagnosis of files that differ, and a stream that cannot be read twice,
// hold both in memory, so this bounds those at about 512 MiB.
constexpr std::size_t max_samples = std::size_t{1} << 26;
constexpr std::size_t block_frames = 65536;
constexpr auto limit_words = "0.0001 of the expected peak, -80 dB, or two 16-bit steps";
struct TooLong : std::runtime_error {
    using std::runtime_error::runtime_error;
};

// The largest difference that still matches: 0.0001 of the expected file's
// peak (-80 dB), and never less than two 16-bit steps (2^-14), so rounding
// and 16-bit dither pass even for a quiet expected file. A wrong filter,
// route, gain or alignment differs by far more.
double compare_limit(double expected_peak) {
    return std::max(1e-4 * expected_peak, 1.0 / 16384);
}

struct Difference {
    double largest = 0;      // Largest absolute sample difference.
    std::size_t channel = 0; // Where it is, counted from 0.
    std::size_t frame = 0;
};
struct Sound {
    AudioInfo info{};
    std::vector<float> samples;
    [[nodiscard]] std::size_t frames() const {
        return samples.size() / info.channels;
    }
};

// Numbers as printf's "%.2f" and "%.3g" write them in the C locale.
using detail::fixed_text;
using detail::general_text;
using detail::utf8_path;
using detail::utf8_string;
std::string channels_text(std::size_t n) {
    return std::to_string(n) + (n == 1 ? " channel" : " channels");
}
std::string milliseconds(std::size_t frames, int rate) {
    return fixed_text(1000.0 * static_cast<double>(frames) / rate, 2) + " ms";
}

std::unique_ptr<AudioReader> open(const std::filesystem::path& path) {
    if (path == "-")
        detail::bad_option("--compare needs two files, not standard input ('-')", {},
                           "Name both files; on macOS and Linux a pipe can be named by its "
                           "path, such as /dev/stdin.");
    // IO-23: /dev/stdin or /dev/fd/N open on a file reads as the file, as
    // rendering does (IO-17); on macOS the descriptor's shared position
    // otherwise made a valid WAV read as an unknown format.
    return std::make_unique<AudioReader>(readable_path(path));
}
// The rest of the file, whole.
Sound read(AudioReader& reader, const std::filesystem::path& path) {
    Sound sound{reader.info(), {}};
    if (const auto frames = reader.declared_frames())
        // Capped before multiplying: a declared length can be anything.
        sound.samples.reserve(std::min(*frames, max_samples / sound.info.channels) *
                              sound.info.channels);
    std::vector<float> block(block_frames * sound.info.channels);
    while (const auto frames = reader.read(block)) {
        const auto count = frames * sound.info.channels;
        if (sound.samples.size() + count > max_samples)
            throw TooLong(utf8_string(path) + ": too long to compare (more than " +
                          std::to_string(max_samples) + " samples)");
        sound.samples.insert(sound.samples.end(), block.begin(),
                             block.begin() + static_cast<std::ptrdiff_t>(count));
    }
    return sound;
}

// PERF-39: what one pass over both files finds, a block of each at a time:
// their lengths and peaks, and the largest difference. Missing frames count
// as silence and ties keep the first location in file order.
struct Pass {
    std::size_t output_frames = 0, expected_frames = 0;
    double output_peak = 0, expected_peak = 0;
    Difference found;
};
// Fills `into` with frames, returning how many; 0 at the end.
using Source = std::function<std::size_t(std::span<float> into)>;
Pass first_pass(const Source& output, const Source& expected, std::size_t channels) {
    std::vector<float> out(block_frames * channels), want(block_frames * channels);
    bool out_ended = false, want_ended = false;
    // A whole block from each, so that both blocks hold the same frames;
    // past a file's end the block holds silence.
    const auto fill = [&](const Source& source, std::vector<float>& block, bool& ended) {
        std::size_t frames = 0;
        while (!ended && frames < block_frames)
            if (const auto got = source(std::span(block).subspan(frames * channels)))
                frames += got;
            else
                ended = true;
        std::fill(block.begin() + static_cast<std::ptrdiff_t>(frames * channels), block.end(), 0.f);
        return frames;
    };
    Pass pass;
    for (std::size_t first = 0;; first += block_frames) {
        const auto out_frames = fill(output, out, out_ended);
        const auto want_frames = fill(expected, want, want_ended);
        if (out_frames == 0 && want_frames == 0)
            return pass;
        pass.output_frames += out_frames;
        pass.expected_frames += want_frames;
        const auto frames = std::max(out_frames, want_frames);
        for (std::size_t i = 0; i < frames; ++i)
            for (std::size_t c = 0; c < channels; ++c) {
                const double o = out[i * channels + c], e = want[i * channels + c];
                pass.output_peak = std::max(pass.output_peak, std::fabs(o));
                pass.expected_peak = std::max(pass.expected_peak, std::fabs(e));
                if (const auto d = std::fabs(o - e); d > pass.found.largest)
                    pass.found = {d, c, first + i};
            }
    }
}
Source from(AudioReader& reader) {
    return [&reader](std::span<float> into) { return reader.read(into); };
}
Source from(const Sound& sound) {
    return [&sound, at = std::size_t{0}](std::span<float> into) mutable {
        const auto count = std::min(into.size(), sound.samples.size() - at);
        std::copy_n(sound.samples.begin() + static_cast<std::ptrdiff_t>(at), count, into.begin());
        at += count;
        return count / sound.info.channels;
    };
}

std::string decibels(double ratio) {
    return fixed_text(20 * std::log10(ratio), 2) + " dB";
}
std::optional<std::size_t> onset(std::span<const float> samples, std::size_t channels,
                                 double level) {
    for (std::size_t i = 0; i < samples.size(); ++i)
        if (std::fabs(samples[i]) > level)
            return i / channels;
    return std::nullopt;
}

} // namespace

bool is_comparison(int argc, char** argv) {
    return argc > 1 && std::string_view(argv[1]) == "--compare";
}

int run_comparison(int argc, char** argv) {
    for (int i = 2; i < argc; ++i)
        if (std::string_view(argv[i]) == "--help" || std::string_view(argv[i]) == "-h") {
            std::cout << usage;
            return 0;
        }
    try {
        // DIAG-56: a mistake on the command line is reported as rendering
        // reports one, naming what is wrong, without the usage text.
        const int files = argc - 2;
        if (files != 2) {
            const auto form = "Name the rendered file and then the file it should match: "
                              "convolver --compare OUTPUT EXPECTED";
            for (int i = 2; i < argc; ++i)
                if (const std::string_view a = argv[i]; a.size() > 2 && a.starts_with("--"))
                    detail::bad_option("unknown option: " + std::string(a),
                                       "--compare takes two files and no options.",
                                       std::string(form) + ".");
            if (files < 2)
                detail::bad_option(files ? "--compare needs two files, and one is given"
                                         : "--compare needs two files",
                                   {}, std::string(form) + ".");
            detail::bad_option(
                "--compare takes two files, and " + std::to_string(files) + " are given", {},
                std::string(form) + ", with quotes round a name that has spaces.");
        }
        const auto output_path = utf8_path(argv[2]);
        const auto expected_path = utf8_path(argv[3]);
        // A pipe cannot be read again for the diagnosis, and a second pipe
        // may not open until the first has been read (one program writing
        // both in turn), so when either file is a pipe or device each is
        // opened and read whole before the next, as before PERF-39. A
        // missing path, a directory or "-" is not one: opening it fails at
        // once, before the other file is read.
        const bool streams =
            is_stream(readable_path(output_path)) || is_stream(readable_path(expected_path));
        std::unique_ptr<AudioReader> output_reader, expected_reader;
        std::optional<Sound> output_held, expected_held;
        if (streams) {
            output_held = read(*open(output_path), output_path);
            expected_held = read(*open(expected_path), expected_path);
        } else {
            output_reader = open(output_path);
            expected_reader = open(expected_path);
        }
        const auto output_info = streams ? output_held->info : output_reader->info();
        const auto expected_info = streams ? expected_held->info : expected_reader->info();
        const auto describe = [](AudioInfo info, std::optional<std::size_t> frames) {
            return std::to_string(info.sample_rate) + " Hz, " + channels_text(info.channels) +
                   (frames ? ", " + std::to_string(*frames) + " frames (" +
                                 milliseconds(*frames, info.sample_rate) + ")"
                           : std::string());
        };
        const auto print_files = [&](std::optional<std::size_t> output_frames,
                                     std::optional<std::size_t> expected_frames) {
            std::cout << "Output:   " << utf8_string(output_path) << ": "
                      << describe(output_info, output_frames) << '\n'
                      << "Expected: " << utf8_string(expected_path) << ": "
                      << describe(expected_info, expected_frames) << '\n';
        };
        // PERF-39: for regular files the headers alone decide a rate or
        // channel mismatch, before anything is decoded; the lengths shown
        // are those the files declare (none for a file whose header gives no
        // length).
        const auto frames_known = [](const std::optional<Sound>& held,
                                     const std::unique_ptr<AudioReader>& reader) {
            return held ? std::optional(held->frames()) : reader->declared_frames();
        };
        if (output_info.sample_rate != expected_info.sample_rate ||
            output_info.channels != expected_info.channels)
            print_files(frames_known(output_held, output_reader),
                        frames_known(expected_held, expected_reader));
        if (output_info.sample_rate != expected_info.sample_rate) {
            std::cout << "Different: the output is at " << output_info.sample_rate
                      << " Hz and the expected file at " << expected_info.sample_rate
                      << " Hz. Render at the expected file's rate; Convolver never resamples.\n";
            return 1;
        }
        if (output_info.channels != expected_info.channels) {
            std::cout << "Different: the output has " << channels_text(output_info.channels)
                      << " and the expected file " << channels_text(expected_info.channels)
                      << ". Render the same channels as the expected file.\n";
            return 1;
        }
        const auto channels = expected_info.channels;
        const auto rate = expected_info.sample_rate;
        const auto pass = streams
                              ? first_pass(from(*output_held), from(*expected_held), channels)
                              : first_pass(from(*output_reader), from(*expected_reader), channels);
        print_files(pass.output_frames, pass.expected_frames);
        const double expected_peak = pass.expected_peak;
        const double output_peak = pass.output_peak;
        const double limit = compare_limit(expected_peak);
        const auto& found = pass.found;
        const bool within_tolerance = found.largest <= limit;
        std::cout << "Largest difference: " << general_text(found.largest, 3);
        if (found.largest > 0 && expected_peak > 0)
            std::cout << " (" << decibels(found.largest / expected_peak)
                      << " relative to the expected peak of " << general_text(expected_peak, 3)
                      << ")";
        if (found.largest > 0)
            std::cout << ", channel " << found.channel + 1 << ", frame " << found.frame << " ("
                      << milliseconds(found.frame, rate) << ")";
        // DIAG-20: a difference that still matches is measured and said to be
        // within the limit, so nothing before the verdict contradicts it.
        if (within_tolerance && found.largest > 0)
            std::cout << ", within the limit";
        // Use the kernel-divergence tests' -120 dB bounds relative to both full
        // scale and the reference peak for this narrower playback judgment.
        if (within_tolerance && found.largest > 0 &&
            found.largest <= 1e-6 * std::min(1.0, expected_peak))
            std::cout << ". This difference is expected to be inaudible at normal playback levels.";
        std::cout << '\n';
        if (within_tolerance) {
            std::cout << "Match: no sample differs by more than the limit (" << limit_words
                      << ").\n";
            return 0;
        }
        std::cout << "Different: samples differ by more than the limit (" << limit_words << ").\n";
        // Explain the usual causes, most specific first.
        if (output_peak == 0) {
            std::cout << (pass.output_frames == 0 ? "The output is empty. "
                                                  : "The output is silent. ")
                      << "Check that the render includes the track, and that the filter "
                         "loaded: a plug-in plays silence when its filter is for another rate "
                         "or channel count.\n";
            return 1;
        }
        // The diagnosis below looks at both files whole: read them again,
        // unless the first pass has shown one is too long to hold.
        if (!streams) {
            try {
                if (std::max(pass.output_frames, pass.expected_frames) > max_samples / channels)
                    throw TooLong("");
                // A replacement between passes can give the samples a different
                // stride. Never index the new data with the old channel count.
                const auto reread = [&](const auto& path, std::size_t frames) {
                    auto reader = open(path);
                    const auto changed = [&] {
                        throw std::runtime_error(utf8_string(path) + " changed during comparison");
                    };
                    if (reader->info().channels != channels || reader->info().sample_rate != rate)
                        changed();
                    auto sound = read(*reader, path);
                    if (sound.frames() != frames)
                        changed();
                    return sound;
                };
                output_held = reread(output_path, pass.output_frames);
                expected_held = reread(expected_path, pass.expected_frames);
            } catch (const TooLong&) {
                std::cout << "Convolver cannot say why: it holds at most " << max_samples
                          << " samples of each file to look for a cause. Compare a shorter "
                             "excerpt of both files to find it.\n";
                return 1;
            }
        }
        const Sound& output = *output_held;
        const Sound& expected = *expected_held;
        // The frames the output covers of the expected file, when moved `shift`
        // frames earlier: what is missing beyond them is a short render.
        const auto covered = [&](std::ptrdiff_t shift) {
            const auto frames = static_cast<std::ptrdiff_t>(output.frames()) - shift;
            return static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(
                frames, 0, static_cast<std::ptrdiff_t>(expected.frames())));
        };
        const auto matches = [&](std::ptrdiff_t shift, double gain) {
            // Expected sample j lines up with output sample j + offset.
            // Check leading silence but leave any missing tail to short_words().
            const auto offset = shift * static_cast<std::ptrdiff_t>(channels);
            const auto end = static_cast<std::ptrdiff_t>(expected.samples.size());
            const auto tolerance = limit * std::fabs(gain);
            for (auto i = std::min<std::ptrdiff_t>(0, offset);
                 std::cmp_less(i, output.samples.size()); ++i) {
                const auto j = i - offset;
                const double o = i < 0 ? 0 : output.samples[static_cast<std::size_t>(i)];
                const double e =
                    j >= 0 && j < end ? gain * expected.samples[static_cast<std::size_t>(j)] : 0;
                if (std::fabs(o - e) > tolerance)
                    return false;
            }
            return true;
        };
        const auto short_words = [&](std::ptrdiff_t shift) {
            const auto missing = expected.frames() - covered(shift);
            return missing == 0 ? std::string()
                                : " It also ends " + std::to_string(missing) + " frames (" +
                                      milliseconds(missing, rate) +
                                      ") too soon: render a longer tail after the input ends.";
        };
        // DIAG-18: whether the expected file goes on audibly where the output
        // has ended: the level and polarity verdicts compare only the frames
        // both hold, so they add short_words() when it does.
        const auto audible_after = [&](std::ptrdiff_t shift) {
            for (std::size_t i = covered(shift) * channels; i < expected.samples.size(); ++i)
                if (std::fabs(expected.samples[i]) > limit)
                    return true;
            return false;
        };
        const auto out_start = onset(output.samples, channels, 1e-3 * output_peak);
        const auto expected_start = onset(expected.samples, channels, 1e-3 * expected_peak);
        if (out_start && expected_start && *out_start != *expected_start) {
            const auto shift = static_cast<std::ptrdiff_t>(*out_start) -
                               static_cast<std::ptrdiff_t>(*expected_start);
            if (matches(shift, 1)) {
                const auto frames = static_cast<std::size_t>(std::abs(shift));
                std::cout << "The output would match if it started " << frames << " frames ("
                          << milliseconds(frames, rate) << ") " << (shift > 0 ? "earlier" : "later")
                          << ". "
                          << (shift > 0 ? "A host that does not make up for a plug-in's latency "
                                          "delays its output this way: turn on the host's delay "
                                          "(latency) compensation, or render from the start of the "
                                          "input."
                                        : "Check that the render starts where the input does.")
                          << (audible_after(shift) ? short_words(shift) : std::string()) << '\n';
                return 1;
            }
        }
        if (output.frames() < expected.frames() && matches(0, 1)) {
            const auto missing = expected.frames() - output.frames();
            std::cout << "The output matches as far as it goes, but ends " << missing << " frames ("
                      << milliseconds(missing, rate)
                      << ") too soon: it lacks the end of the filter's tail. Render a longer tail "
                         "after the input ends.\n";
            return 1;
        }
        // A level or polarity difference: the best gain for the output.
        double cross = 0, energy = 0;
        const auto common = std::min(output.samples.size(), expected.samples.size());
        for (std::size_t i = 0; i < common; ++i) {
            cross += static_cast<double>(output.samples[i]) * expected.samples[i];
            energy += static_cast<double>(expected.samples[i]) * expected.samples[i];
        }
        if (energy > 0 && cross != 0 && matches(0, cross / energy)) {
            const double gain = cross / energy;
            const auto also_short = audible_after(0) ? short_words(0) : std::string();
            if (gain < 0)
                std::cout << "The output would match if inverted: its polarity is reversed"
                          << (std::fabs(std::fabs(gain) - 1) > 1e-3
                                  ? " and it is " + decibels(-gain) +
                                        " relative to the expected file"
                                  : std::string())
                          << ". Check the track's and the host's polarity (phase) settings."
                          << also_short << '\n';
            else
                std::cout << "The output would match at a different level: it is " << decibels(gain)
                          << " relative to the expected file. Check the track's volume, pan and "
                             "gain settings."
                          << also_short << '\n';
            return 1;
        }
        std::cout << "Check that the output was rendered from the example's input.wav with its "
                     "filter, and that nothing else on the track changed the sound.\n";
        return 1;
    } catch (const detail::UsageError& error) {
        std::cerr << detail::cli_error("convolver", error.what());
        return 2;
    } catch (const std::exception& error) {
        std::cerr << detail::cli_error("convolver", error.what());
        return 1;
    }
}
} // namespace convolver::cli
