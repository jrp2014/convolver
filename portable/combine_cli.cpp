// SPDX-License-Identifier: GPL-2.0-or-later
#include "combine_cli.hpp"
#include "advice.hpp"
#include "cli_files.hpp"
#include "combine.hpp"
#include "config_parse.hpp"
#include "convolver/engine.hpp"
#include "convolver/io.hpp"
#include "file.hpp"
#include "sound_files.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <cctype>
#include <cstddef>
#include <filesystem>
#include <iostream>
#include <locale>
#include <span>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace convolver::cli {
namespace {
constexpr auto usage = R"(Usage: convolver --combine FILTER FILTER... --output NEW.cfg [options]
Write one filter that does the work of two or more in series, such as a room
correction and then a crossover. Name the filters in the order the sound goes
through them. Each is an IR file, a .cfg or a configuration list; all must be
for one sample rate, and each must have as many inputs as the one before it
has outputs.
  --output NEW.cfg         The new filter. Its IR file is written beside it with
                           the same name, ending in .wav. Neither may exist yet
  --sample-rate HZ         Choose the entry for this rate from a configuration
                           list (default: the first filter's first entry)
  --input-channels N       Choose the first filter's entry with N inputs, or use
                           a first filter with one input and one output on each
                           of N channels, or a four-channel IR file as true
                           stereo with N = 2
  --raw-filter-format F    Sample type of headerless .pcm/.raw filters (default
                           f32le; any --raw-format name)
Exit status: 0 both files written, 1 a filter or file problem, 2 invalid usage.
)";
using detail::AdvisedError;
using detail::bad_option;
using detail::utf8_path;
using detail::utf8_string;

struct Request {
    std::vector<std::filesystem::path> filters;
    std::filesystem::path output;
    ConfigurationSelection selection;
    bool raw_format = false;
};
Request parse(int argc, char** argv) {
    constexpr auto example = "convolver --combine room.cfg crossover.cfg --output combined.cfg";
    Request request;
    for (int i = 2; i < argc; ++i) {
        const std::string option = argv[i];
        const auto value = [&]() -> std::string {
            if (++i >= argc)
                bad_option(option + " needs a value", "It is the last argument.",
                           "Write its value after it; convolver --combine --help lists each "
                           "option.");
            return argv[i];
        };
        if (option == "--output")
            request.output = utf8_path(value());
        else if (option == "--sample-rate")
            request.selection.sample_rate =
                static_cast<int>(count(value(), max_sample_rate, option, "48000"));
        else if (option == "--input-channels")
            request.selection.input_channels = count(value(), max_channel_count, option, "2");
        else if (option == "--raw-filter-format") {
            const auto name = value();
            const auto encoding = parse_raw_encoding(name);
            if (!encoding)
                bad_option("unsupported raw filter format: " + name, {},
                           "Use s16le, s24le, s32le, f32le or f64le, or the same with be for "
                           "big-endian.");
            request.selection.raw_filter_encoding = *encoding;
            request.raw_format = true;
        } else if (option.starts_with('-'))
            bad_option("--combine does not take " + option,
                       "Combining reads filter files and writes one filter, with no audio.",
                       "Leave it out, or write ./" + option +
                           " for a file whose name starts with -. convolver --combine --help "
                           "lists the options.");
        else
            request.filters.push_back(utf8_path(option));
    }
    if (request.filters.size() < 2)
        bad_option(request.filters.empty()
                       ? "--combine needs two filters or more"
                       : "--combine needs two filters or more, and one is given",
                   {},
                   "Name them in the order the sound goes through them, such as " +
                       std::string(example) + ".");
    if (request.output.empty())
        bad_option("--output is missing", "Combining writes a new .cfg.",
                   "Name it, such as " + std::string(example) + ".");
    auto extension = utf8_string(request.output.extension());
    std::ranges::transform(extension, extension.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (extension != ".cfg")
        bad_option("--output " + utf8_string(request.output) + " is not a .cfg name",
                   "--combine writes a .cfg, and beside it a .wav of the same name with the "
                   "samples.",
                   "Give a name that ends in .cfg, such as --output combined.cfg.");
    for (const auto& filter : request.filters)
        if (is_stream(filter))
            bad_option("--combine needs filter files, and " + utf8_string(filter) + " is a pipe",
                       {}, "Save the filter to a file and name that file.");
    return request;
}

std::string channels(std::size_t n, std::string_view kind) {
    return std::to_string(n) + ' ' + std::string(kind) + (n == 1 ? "" : "s");
}
// The filters as they play in the series, in order.
struct Series {
    std::vector<std::filesystem::path> paths;
    std::vector<detail::FilterLayout> layouts;
    std::vector<Configuration> filters;
};
// Whether --input-channels 2 would read the first filter as true stereo, which
// no file marked as B-format is.
bool plays_true_stereo(const std::filesystem::path& path, ConfigurationSelection selection) {
    selection.input_channels = 2;
    try {
        auto layout = detail::FilterLayout::as_is;
        detail::load_configuration(readable_path(path), selection, detail::libsndfile_files(),
                                   {.chosen_layout = &layout, .from_options = true});
        return layout == detail::FilterLayout::true_stereo;
    } catch (const std::exception&) {
        return false;
    }
}
// Why no filter in the file fits the one before it, with what to change.
Advice cannot_follow(const detail::NoMatch& mismatch, const std::filesystem::path& path,
                     const Series& series, const ConfigurationSelection& asked) {
    const auto& before = series.filters.back();
    const auto rate = before.sample_rate;
    const auto outputs = before.output_channels;
    const bool first = series.filters.size() == 1;
    const auto& candidates = *mismatch.candidates;
    if (candidates.empty() ||
        std::ranges::any_of(candidates, &detail::SelectionCandidate::ambisonic))
        return mismatch.advice();
    const auto name = utf8_string(path), earlier = utf8_string(series.paths.back());
    Advice a;
    a.problem = name + " cannot follow " + earlier;
    a.cause = earlier + " gives " + channels(outputs, "channel") + " at " + std::to_string(rate) +
              " Hz, so the filter after it must take " + channels(outputs, "input") +
              " at that rate. " + name + (mismatch.list ? " lists filters for " : " is for ");
    constexpr std::size_t shown = 10;
    for (std::size_t i = 0; i < candidates.size() && i < shown; ++i)
        a.cause += (i ? "; " : "") + std::to_string(candidates[i].sample_rate) + " Hz with " +
                   channels(candidates[i].input_channels, "input");
    if (candidates.size() > shown)
        a.cause += "; and " + std::to_string(candidates.size() - shown) + " more";
    a.cause += '.';
    const auto at_rate =
        std::ranges::find(candidates, rate, &detail::SelectionCandidate::sample_rate);
    if (at_rate == candidates.end())
        a.fix = "Use filters made for one sample rate; Convolver never resamples. --sample-rate "
                "chooses the entry for a rate from a configuration list.";
    else if (const auto wanted = at_rate->input_channels;
             first && before.input_channels == 1 && outputs == 1)
        a.fix = "To use " + earlier + " on each of " + std::to_string(wanted) +
                " channels, add --input-channels " + std::to_string(wanted) + ".";
    else if (first && before.input_channels == 4 && outputs == 4 && wanted == 2 &&
             plays_true_stereo(series.paths.back(), asked))
        a.fix = "To use " + earlier +
                " as a true-stereo IR file, add --input-channels 2; otherwise use a filter with 2 "
                "outputs before " +
                name + ".";
    else
        a.fix = "Name the filters in the order the sound goes through them, each with as many "
                "inputs as the one before it has outputs.";
    return a;
}
Series load(const Request& request) {
    Series series;
    auto selection = request.selection;
    bool raw = false;
    for (const auto& path : request.filters) {
        auto layout = detail::FilterLayout::as_is;
        std::vector<std::filesystem::path> raw_filters;
        auto filter = [&] {
            try {
                return detail::load_configuration(
                    readable_path(path), selection, detail::libsndfile_files(),
                    {.raw_filters = &raw_filters, .chosen_layout = &layout, .from_options = true});
            } catch (const detail::NoMatch& mismatch) {
                if (series.filters.empty())
                    throw;
                throw AdvisedError<std::runtime_error>(
                    cannot_follow(mismatch, path, series, request.selection));
            }
        }();
        // Chosen by options, a one-channel filter is left as it is, for a preset.
        if (layout == detail::FilterLayout::each_channel)
            filter = detail::laid_out(std::move(filter), layout, selection.input_channels);
        note_raw_filters(raw_filters, path, selection.raw_filter_encoding, filter.sample_rate,
                         request.raw_format);
        raw = raw || !raw_filters.empty();
        selection.sample_rate = filter.sample_rate;
        selection.input_channels = filter.output_channels;
        series.paths.push_back(path);
        series.layouts.push_back(layout);
        series.filters.push_back(std::move(filter));
    }
    if (request.raw_format && !raw)
        std::cerr << "convolver: --raw-filter-format has no effect: the filters have no headerless "
                     ".pcm or .raw files\n";
    return series;
}

// The combined filter's IR file: each path's taps once, however many paths
// play them, as the .cfg numbers them.
struct Channels {
    std::vector<std::span<const float>> taps;
    std::vector<std::size_t> of_path;
};
Channels distinct(const Configuration& c) {
    Channels result;
    for (const auto& path : c.paths) {
        const auto same = [&](std::span<const float> taps) {
            return std::ranges::equal(taps, path.impulse);
        };
        const auto found = std::ranges::find_if(result.taps, same);
        result.of_path.push_back(static_cast<std::size_t>(found - result.taps.begin()));
        if (found == result.taps.end())
            result.taps.emplace_back(path.impulse);
        if (result.taps.size() > max_channel_count)
            break; // Refused below, before thousands more are compared.
    }
    const auto frames = c.paths.front().impulse.size(), count = result.taps.size();
    if (count > max_channel_count ||
        frames > detail::max_decoded_samples / (count * c.paths.size()))
        throw AdvisedError<std::runtime_error>(
            {.problem = "the combined filter would be too large",
             .cause = "It has " + channels(c.paths.size(), "path") + " through an IR file of " +
                      (count > max_channel_count ? "at least " : "") + channels(count, "channel") +
                      " and " + std::to_string(frames) +
                      " frames. Convolver loads an IR file of at most " +
                      std::to_string(max_channel_count) + " channels, and at most " +
                      std::to_string(detail::max_decoded_samples) +
                      " samples, counting the file once for each path.",
             .fix = "Use shorter IR files (trim their silent ends), or combine fewer channels at "
                    "a time."});
    return result;
}
// The .cfg's text. It holds no comments, no input delays and no gains, which
// some players that read .cfg files leave out.
std::string cfg_text(const Configuration& c, const std::vector<std::size_t>& of_path,
                     const std::filesystem::path& output, const std::string& ir_name) {
    std::ostringstream text;
    text.imbue(std::locale::classic());
    text << c.sample_rate << ' ' << c.input_channels << ' ' << c.output_channels << ' ' << std::hex
         << std::uppercase << c.channel_mask << std::dec << '\n';
    for (std::size_t i = 0; i < c.input_channels; ++i)
        text << (i ? " " : "") << '0';
    text << '\n';
    for (std::size_t o = 0; o < c.output_channels; ++o) {
        const auto delay = detail::delay_token(c.output_delays[o], c.sample_rate);
        if (delay.empty())
            throw AdvisedError<std::runtime_error>(
                {.problem = "a .cfg cannot hold the delay of output " + std::to_string(o) + ", " +
                            std::to_string(c.output_delays[o]) + " frames",
                 .cause = "A .cfg writes a delay in milliseconds, in single precision.",
                 .fix = "Use a shorter delay in the last filter."});
        text << (o ? " " : "") << delay;
    }
    text << '\n';
    for (std::size_t p = 0; p < c.paths.size(); ++p)
        text << ir_name << '\n'
             << of_path[p] << '\n'
             << c.paths[p].inputs.front().channel << '\n'
             << c.paths[p].outputs.front().channel << '\n';
    auto result = std::move(text).str();
    const auto readable = [&] {
        try {
            const auto read = detail::parse_configuration_text(result, output);
            const auto& ir = read.configuration.paths.front().ir;
            return ir.spelling == ir_name && ir_name.find('\\') == std::string::npos &&
                   detail::resolve_from(output, ir) == output.parent_path() / utf8_path(ir_name);
        } catch (const detail::ConfigurationError&) {
            return false;
        }
    };
    if (!readable())
        throw AdvisedError<std::runtime_error>(
            {.problem = "a .cfg cannot name the file " + detail::utf8_escaped(ir_name),
             .cause = "A name in a .cfg is one line of text. It cannot start with a space, or "
                      "with a letter and a colon, which mean a Windows drive, and a \\ in it "
                      "separates folders.",
             .fix = "Give --output a plain name, such as combined.cfg."});
    return result;
}
void refuse_existing(const std::filesystem::path& path) {
    if (detail::output_exists(path, false))
        throw AdvisedError<std::runtime_error>(
            {.problem = utf8_string(path) + " already exists",
             .cause = "--combine writes a new .cfg and a .wav of the same name beside it, and "
                      "never replaces a file.",
             .fix = "Choose another name for --output, or remove the old file first."});
}
void write_impulses(const std::filesystem::path& path, int rate, const Channels& ir) {
    AudioWriter writer(path, {rate, ir.taps.size()}, {Container::wav, SampleType::float32});
    constexpr std::size_t block = 4096;
    const auto frames = ir.taps.front().size();
    std::vector<float> samples;
    for (std::size_t from = 0; from < frames; from += block) {
        samples.clear();
        for (auto n = from; n < std::min(frames, from + block); ++n)
            for (const auto taps : ir.taps)
                samples.push_back(taps[n]);
        writer.write(samples);
    }
    writer.close();
}
void report(const Series& series, const Configuration& result, const std::filesystem::path& output,
            const std::filesystem::path& ir) {
    std::cout << "Combined at " << result.sample_rate << " Hz, in this order:\n";
    const auto counts = [](const Configuration& c) {
        return channels(c.input_channels, "input") + ", " + channels(c.output_channels, "output");
    };
    for (std::size_t k = 0; k < series.filters.size(); ++k)
        std::cout << "  " << k + 1 << ". " << utf8_string(series.paths[k]) << ": "
                  << counts(series.filters[k])
                  << (series.layouts[k] == detail::FilterLayout::each_channel
                          ? " (its one response on each channel)"
                      : series.layouts[k] == detail::FilterLayout::true_stereo
                          ? " (a four-channel IR file as true stereo)"
                          : "")
                  << '\n';
    std::cout << "Created " << utf8_string(output) << " and " << utf8_string(ir) << ": "
              << counts(result) << ", " << channels(result.paths.size(), "path") << " of "
              << channels(result.paths.front().impulse.size(), "tap") << ".\n";
}
} // namespace

bool is_combination(int argc, char** argv) {
    return argc > 1 && std::string_view(argv[1]) == "--combine";
}

int run_combination(int argc, char** argv) {
    for (int i = 2; i < argc; ++i)
        if (std::string_view(argv[i]) == "--help" || std::string_view(argv[i]) == "-h") {
            std::cout << usage;
            return 0;
        }
    try {
        const auto request = parse(argc, argv);
        const auto& output = request.output;
        auto ir = output;
        ir.replace_extension(".wav");
        refuse_existing(output);
        refuse_existing(ir);
        const auto series = load(request);
        const auto result = detail::combine(series.filters);
        validate_configuration(result); // What the engine would refuse to play.
        const auto impulses = distinct(result);
        const auto text = cfg_text(result, impulses.of_path, output, utf8_string(ir.filename()));
        // The IR file first, so that a .cfg never names one that is not there.
        // Creating it empty claims the name, which AudioWriter would replace.
        detail::write_new_file(ir, {});
        try {
            write_impulses(ir, result.sample_rate, impulses);
            detail::write_new_file(output, std::as_bytes(std::span(text)));
        } catch (const std::exception& error) {
            auto advice = detail::advice_of(error);
            std::error_code kept;
            std::filesystem::remove(ir, kept);
            detail::append(advice.note, kept ? "Remove the unfinished " + utf8_string(ir) +
                                                   " before trying again."
                                             : std::string("Nothing was kept."));
            throw AdvisedError<std::runtime_error>(std::move(advice));
        }
        report(series, result, output, ir);
        return 0;
    } catch (const detail::UsageError& error) {
        std::cerr << detail::cli_error("convolver", error.what());
        return 2;
    } catch (const std::exception& error) {
        std::cerr << detail::cli_error("convolver", error.what());
        return 1;
    }
}
} // namespace convolver::cli
