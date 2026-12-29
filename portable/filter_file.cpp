// SPDX-License-Identifier: GPL-2.0-or-later
#include "filter_file.hpp"
#include "advice.hpp"
#include "config_parse.hpp"
#include "file_pair.hpp"
#include "host_common.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <cstddef>
#include <exception>
#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace convolver {
namespace {
// DIAG-2: the reader's message, always naming the chosen file by its full
// path, so that the log says which folder's file was refused (the window
// shows only the file name; host_report.cpp).
Advice refusal(const std::string& path, const std::exception& e) {
    auto a = detail::advice_of(e);
    if (a.problem.find(path) == std::string::npos)
        a.problem = path + ": " + a.problem;
    return a;
}
// PLUG-27, EDGE-1: whether `path` is a configuration list, read as text
// alone (no sound file is decoded), or a folder read as one (EDGE-19).
// Anything that cannot be read or parsed is not: the read that follows
// explains it.
bool configuration_list(const std::string& path, const detail::SoundFiles& reader) noexcept {
    try {
        const auto file = detail::utf8_path(path);
        if (reader.entries && reader.entries(file))
            return true;
        // PERF-46: a sound file is known for one at its first piece.
        const auto text = detail::read_configuration_text(file, true);
        return !detail::not_configuration_text(text) &&
               detail::parse_configuration_text(text, file).kind ==
                   detail::ParsedDocument::Kind::list;
    } catch (...) {
        return false;
    }
}
} // namespace

HostState filter_file_state(const std::filesystem::path& path,
                            const ConfigurationSelection& selection,
                            const detail::SoundFiles& reader, const detail::LoadOptions& load) {
    HostState state;
    state.configuration = detail::load_configuration(path, selection, reader, load);
    return state;
}

namespace {
// PLUG-91: each kept entry's label, the window's List entry. The file name
// alone, unless another entry's file has the same name, as each folder's
// filter.cfg in examples/first-use/formats/formats.txt does: then as many of
// its folders as tell it from those, outermost first ("stereo/filter.cfg"),
// or the file name alone where that would pass max_list_label_bytes.
// Entries that name the same file keep the same label; their positions tell
// them apart. EDGE-19: a left and a right file have their name as a pair.
std::vector<std::string> entry_labels(const std::vector<std::filesystem::path>& paths) {
    std::vector<std::string> labels;
    labels.reserve(paths.size());
    for (auto& names : detail::distinguishing_names(paths)) {
        names[0] = detail::chosen_name(names[0]);
        std::string label;
        for (std::size_t k = names.size(); k-- > 0;)
            label += names[k] + (k ? "/" : "");
        // Too long to save: the file name alone, as before PLUG-91.
        if (label.size() > max_list_label_bytes)
            label = names[0];
        labels.push_back(std::move(label));
    }
    return labels;
}
// Publish the whole list only after every path has converted.
void report_sources(std::vector<std::string>* files,
                    const std::vector<std::filesystem::path>& sources) {
    if (!files)
        return;
    std::vector<std::string> named;
    named.reserve(sources.size());
    for (const auto& source : sources)
        named.push_back(detail::utf8_string(source));
    *files = std::move(named);
}
void report_raw(std::vector<RawFilter>* all, const std::vector<std::filesystem::path>& files,
                int sample_rate) {
    if (!all)
        return;
    for (const auto& file : files)
        if (const RawFilter raw{file, sample_rate}; std::ranges::find(*all, raw) == all->end())
            all->push_back(raw);
}
// EDGE-1 (jrp, 6 December 2026): a configuration list is kept whole, each
// entry a host could play read now, so that every host start chooses its
// entry (HostFilter) with the original files gone. One entry kept is kept as
// a filter read on its own would be, true stereo for a host with two
// channels.
std::optional<HostState> read_list(const std::string& path, const std::optional<HostLayout>& known,
                                   const detail::SoundFiles& reader, FilterFileFailure& failure,
                                   std::vector<std::string>* files, std::size_t list_channels,
                                   std::vector<RawFilter>* raw_filters) {
    try {
        std::vector<std::filesystem::path> sources;
        auto entries = detail::import_configuration_list(detail::utf8_path(path), reader,
                                                         list_channels, &sources);
        if (entries.size() > max_list_entries)
            throw detail::AdvisedError<std::invalid_argument>(
                {.problem = path + ": the list keeps " + std::to_string(entries.size()) +
                            " entries, more than a plug-in saves",
                 .cause =
                     "A plug-in keeps every entry that some sample rate the list names and 1 to " +
                     std::to_string(list_channels) +
                     " inputs and outputs would play, and saves at most " +
                     std::to_string(max_list_entries) + " of them with the project.",
                 .fix = "Split the list into smaller lists, for fewer sample rates or channel "
                        "counts."});
        for (const auto& e : entries)
            report_raw(raw_filters, e.raw_filters, e.filter.sample_rate);
        HostState state;
        if (entries.size() == 1) {
            auto& e = entries.front();
            if (e.sound_file && !e.ambisonic && known && known->inputs == 2 &&
                known->outputs == 2 && e.filter.input_channels == 4 &&
                e.filter.output_channels == 4)
                e.filter =
                    detail::laid_out(std::move(e.filter), detail::FilterLayout::true_stereo, 2);
            state.configuration = std::move(e.filter);
        } else {
            std::vector<std::filesystem::path> paths;
            paths.reserve(entries.size());
            for (const auto& e : entries)
                paths.push_back(e.path);
            const auto labels = entry_labels(paths);
            HostList list;
            list.reserve(entries.size());
            for (std::size_t i = 0; i < entries.size(); ++i) {
                auto& e = entries[i];
                list.push_back({e.position, e.sound_file, e.ambisonic, list_label(labels[i]),
                                std::make_shared<const Configuration>(std::move(e.filter))});
            }
            state.list = std::make_shared<const HostList>(std::move(list));
        }
        report_sources(files, sources);
        return state;
    } catch (const detail::NoMatch& e) {
        failure.kind = HostFailureKind::channels;
        failure.message = refusal(path, e);
    } catch (const std::exception& e) {
        failure.message = refusal(path, e);
    }
    return std::nullopt;
}

// DIAG-41: the settings of `host` a selection's refusal names
// (FilterFileFailure::host), the others 0; none when it names none.
std::optional<HostLayout> named_settings(const HostLayout& host, detail::NamedSettings named) {
    if (!named.rate && !named.channels)
        return std::nullopt;
    return detail::named_settings(host, named.rate, named.channels);
}

std::optional<HostState> read_for(const std::string& path, const std::optional<HostLayout>& known,
                                  const detail::SoundFiles& reader, FilterFileFailure& failure,
                                  std::vector<std::string>* files, bool settled,
                                  std::size_t list_channels, std::vector<RawFilter>* raw_filters) {
    failure.kind = HostFailureKind::filter_file;
    failure.carried.reset();
    failure.host.reset();
    if (files)
        files->clear();
    if (raw_filters)
        raw_filters->clear();
    if (configuration_list(path, reader))
        return read_list(path, known, reader, failure, files, list_channels, raw_filters);
    // PLUG-27: while the host is not playing, a single filter is read as it
    // is, to be kept and checked when the host starts.
    if (!known || !settled) {
        try {
            std::vector<std::filesystem::path> sources, raw;
            // EDGE-3: a four-channel IR file plays as true stereo only when
            // read for two channels, so with the channels the host last
            // started with, a file is read for them where they fit, the rate
            // left open; otherwise as it is, as before.
            std::optional<HostState> fitted;
            if (known)
                try {
                    fitted = filter_file_state(detail::utf8_path(path),
                                               {0, known->inputs, known->outputs}, reader,
                                               {.chosen_paths = &sources, .plugin = true});
                } catch (const detail::NoMatch& e) {
                    // A B-format file on two channels is refused with its
                    // reason, not kept as four channels to wait for a start
                    // (jrp's review of a404df0).
                    if (std::any_of(
                            e.candidates->begin(), e.candidates->end(),
                            [](const detail::SelectionCandidate& c) { return c.ambisonic; })) {
                        failure.kind = HostFailureKind::channels;
                        failure.host = named_settings(*known, e.named);
                        throw;
                    }
                    sources.clear();
                }
            auto state = fitted
                             ? std::move(*fitted)
                             : filter_file_state(
                                   detail::utf8_path(path), {}, reader,
                                   {.raw_filters = &raw, .chosen_paths = &sources, .plugin = true});
            if (state.configuration)
                report_raw(raw_filters, raw, state.configuration->sample_rate);
            report_sources(files, sources);
            return state;
        } catch (const std::exception& e) {
            failure.message = refusal(path, e);
        }
        return std::nullopt;
    }
    const auto& host = *known;
    try {
        // Explained in the host's terms, not the command line's (jrp's
        // GarageBand run: the window advised omitting --output-channels).
        // EDGE-3, PLUG-33, PERF-63: an exact match, then fewer inputs (not
        // at a fractional rate), then the default routings, in one read, so a
        // mono or four-channel IR file on a stereo track, or a mono one on a
        // 2-in, 1-out bus, is opened once.
        std::vector<std::filesystem::path> sources;
        auto state = filter_file_state(detail::utf8_path(path),
                                       {host.sample_rate, host.inputs, host.outputs}, reader,
                                       {.chosen_paths = &sources,
                                        .plugin = true,
                                        .default_layouts = false,
                                        .fewer_inputs = host.fractional_rate == 0});
        // VST3-9: the selection used the whole part of a fractional rate;
        // a filter made for that whole part does not suit it either.
        if (host.fractional_rate != 0 && state.configuration) {
            const auto& c = *state.configuration;
            failure.kind = HostFailureKind::sample_rate;
            Configuration only;
            only.sample_rate = c.sample_rate;
            only.input_channels = c.input_channels;
            only.output_channels = c.output_channels;
            failure.carried = std::move(only);
            failure.host = HostLayout{host.sample_rate, 0, 0}; // DIAG-41: the rate alone.
            failure.host->fractional_rate = host.fractional_rate;
            failure.message =
                detail::fractional_rate_advice(path + ": the filter", c.sample_rate, host);
            return std::nullopt;
        }
        report_sources(files, sources);
        return state;
    } catch (const detail::NoMatch& e) {
        // Readable, but made for another rate or other channels.
        failure.host = named_settings(host, e.named);
        const auto& checked = *e.candidates;
        if (!checked.empty())
            failure.kind =
                host.fractional_rate == 0 && checked.front().sample_rate == host.sample_rate
                    ? HostFailureKind::channels
                    : HostFailureKind::sample_rate;
        // A B-format file refused on two channels carries none, so PLUG-42
        // does not keep it as four channels (jrp's review of a404df0).
        if (checked.size() == 1 && !checked.front().ambisonic) {
            Configuration only;
            only.sample_rate = checked.front().sample_rate;
            only.input_channels = checked.front().input_channels;
            only.output_channels = checked.front().output_channels;
            failure.carried = std::move(only);
        }
        failure.message = refusal(path, e);
        // VST3-9: the selection looked for the whole part of a fractional
        // rate, which no filter can match; say so instead.
        if (host.fractional_rate != 0 && !checked.empty()) {
            failure.message = detail::fractional_rate_advice(path + ": the filter",
                                                             checked.front().sample_rate, host);
            failure.host = HostLayout{host.sample_rate, 0, 0};
            failure.host->fractional_rate = host.fractional_rate;
        }
    } catch (const std::exception& e) {
        failure.message = refusal(path, e);
    }
    return std::nullopt;
}
} // namespace

std::optional<HostState>
read_filter_file(const std::string& path, const std::optional<HostLayout>& known,
                 const detail::SoundFiles& reader, FilterFileFailure& failure,
                 std::vector<std::string>* files, bool settled, bool keep_unsuited,
                 std::size_t list_channels, std::vector<RawFilter>* raw_filters) {
    auto state = read_for(path, known, reader, failure, files, settled, list_channels, raw_filters);
    // PLUG-42: a single filter refused only for the host's rate or channels
    // (`carried` holds its own) is read as it is, for HostFilter::load() to
    // keep until a start suits it.
    if (state || !keep_unsuited || !settled || !failure.carried)
        return state;
    return read_for(path, known, reader, failure, files, false, list_channels, raw_filters);
}
} // namespace convolver
