// SPDX-License-Identifier: GPL-2.0-or-later
#include "chosen_file.hpp"
#include "advice.hpp"
#include "file_stamp.hpp"
#include "filter_set.hpp"
#include "presets.hpp"
#include "utf8.hpp"
#include <exception>
#include <filesystem>
#include <map>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace convolver {
namespace {
constexpr const char* use_instead =
    "Choose a .vstpreset that a VST3 host saved from Convolver or that convolver-preset made, "
    "or choose the filter itself (an IR file, .cfg or configuration list).";
// As read_filter_file(), and for a .vstpreset (by its name's ending, in any
// letter case): its filter, with the Gain, Mix and Latency it holds in
// HostState::settings for the adapter to apply when the filter is accepted
// (none in a preset from convolver-preset or, until PLUG-35, one saved at
// the default settings, so the current ones stay). Its bypass flag is
// cleared: the host's Bypass stays as it is. `host`, `settled` and
// `keep_unsuited` as for read_filter_file() (PLUG-27, PLUG-42). The preset is not checked
// against `host` here: the adapter's HostFilter::load() checks it as for a
// preset from the host's menu. `files` receives the preset alone. A
// preset that cannot be read, belongs to another plug-in, is damaged or
// holds no filter is refused with `failure` saying what to do. PLUG-53:
// the preset's own name stays in HostState::preset_name, and `filter_name`
// receives the filter file's name its controller state keeps (empty when it
// keeps none, and for any file that is not a .vstpreset), for the window to
// show beside the preset's name.
std::optional<HostState> read_chosen_file(const std::string& path,
                                          const std::optional<HostLayout>& host,
                                          const detail::SoundFiles& reader,
                                          FilterFileFailure& failure,
                                          std::vector<std::string>& files, bool settled,
                                          bool keep_unsuited, std::string& filter_name) {
    filter_name.clear();
    std::filesystem::path file;
    try {
        file = detail::utf8_path(path);
    } catch (const std::exception&) {
        // Not a name this system can use (a damaged Recent entry):
        // read_filter_file() refuses it with its explanation.
        return read_filter_file(path, host, reader, failure, &files, settled, keep_unsuited);
    }
    if (presets::format_for(file) != presets::Format::vst3)
        return read_filter_file(path, host, reader, failure, &files, settled, keep_unsuited);
    files.clear();
    failure = {};
    HostState state;
    std::string kept_name;
    try {
        if (reader.before_read)
            reader.before_read(file);
        auto read = presets::read_vst3_preset_file(file);
        state = std::move(read.state);
        kept_name = std::move(read.filter_name);
    } catch (const NewerHostState& e) {
        failure.kind = HostFailureKind::state_newer;
        failure.message = detail::advice_of(e);
        failure.message.problem = path + ": " + failure.message.problem;
        return std::nullopt;
    } catch (const std::invalid_argument& e) {
        // Another plug-in's preset, or a damaged one: the reader's own
        // cause where it knows one (DIAG-29: cut short).
        auto read = detail::advice_of(e);
        failure.kind = HostFailureKind::state_unreadable;
        failure.message = {
            .problem = path + ": " + read.problem,
            .cause = read.cause.empty()
                         ? "The preset is damaged, or was not saved from Convolver: only a "
                           ".vstpreset that holds a Convolver filter can be loaded here."
                         : std::move(read.cause),
            .fix = read.fix.empty() ? use_instead : std::move(read.fix),
            .note = std::move(read.note)};
        return std::nullopt;
    } catch (const std::exception& e) { // Cannot be opened, too large, or out of memory.
        failure.kind = HostFailureKind::filter_file;
        failure.message = detail::advice_of(e);
        // Too large, or out of memory: name the file and say what to do.
        if (failure.message.fix.empty()) {
            if (failure.message.problem.find(path) == std::string::npos)
                failure.message.problem = path + ": " + failure.message.problem;
            failure.message.fix = use_instead;
        }
        return std::nullopt;
    }
    if (!state.configuration && !state.list && !state.bank) {
        failure.kind = HostFailureKind::state_unreadable;
        failure.message = {.problem = path + " holds no filter",
                           .cause =
                               "It was saved from Convolver while no filter was loaded, or after a "
                               "load had failed.",
                           .fix = use_instead};
        return std::nullopt;
    }
    state.bypass = false;
    files.push_back(detail::utf8_string(file));
    filter_name = std::move(kept_name);
    return state;
}
} // namespace

ChosenFileCheck chosen_file_check(const HostFilter& filter, HostLoadCheck check,
                                  std::optional<HostLayout> host) noexcept {
    ChosenFileCheck c;
    c.host = host;
    c.settled = check != HostLoadCheck::keep_until_suited;
    c.keep_unsuited = c.settled && !filter.plays_suiting();
    return c;
}

HostRequest chosen_file_request(const std::string& path) {
    HostRequest request{HostFilterSource::file, path, 0};
    request.kind = HostRequestKind::chosen_file;
    return request;
}

ChosenFile read_chosen_request(const std::string& path, const ChosenFileCheck& check,
                               const detail::SoundFiles& reader) {
    ChosenFile chosen{chosen_file_request(path), std::nullopt, {}};
    auto& r = chosen.request;
    // The files it was read from, so the window can reload it (VST3-11).
    // A list can visit a source more than once. Keep its first observation
    // so an edit between passes cannot become the baseline by accident.
    std::map<std::string, HostFileStamp> first;
    auto observed = chosen_reader(reader, path);
    const auto observe = [&](const std::filesystem::path& file) {
        auto [entry, inserted] = first.try_emplace(detail::utf8_string(file));
        if (inserted)
            entry->second = detail::file_stamp(file);
    };
    observed.before_read = [&](const std::filesystem::path& file) {
        const auto pair = observed.joined ? observed.joined(file) : std::nullopt;
        if (!pair)
            return observe(file);
        observe(detail::utf8_path(pair->left));
        observe(detail::utf8_path(pair->right));
    };
    chosen.state = read_chosen_file(path, check.host, observed, chosen.failure, r.files,
                                    check.settled, check.keep_unsuited, r.name);
    if (chosen.state) {
        // EDGE-19: the files themselves are watched, not a pair's path nor
        // the folder they were found in.
        std::vector<std::string> files;
        for (auto& file : r.files) {
            const auto as_path = detail::utf8_path(file);
            std::error_code ec;
            if (const auto pair = observed.joined ? observed.joined(as_path) : std::nullopt) {
                files.insert(files.end(), {pair->left, pair->right});
            } else if (!observed.entries || !std::filesystem::is_directory(as_path, ec)) {
                files.push_back(std::move(file));
            }
        }
        r.files = std::move(files);
        r.stamps.reserve(r.files.size());
        for (const auto& file : r.files) {
            const auto found = first.find(file);
            r.stamps.push_back(found != first.end() ? found->second : HostFileStamp{});
            r.changed = std::max(r.changed, detail::modified_seconds(r.stamps.back()));
        }
        r.is_folder = static_cast<bool>(observed.entries);
        r.folder_hidden = !r.is_folder && folder_hidden(path);
    } else if (observed.entries) {
        try {
            static_cast<void>(observed.entries(detail::utf8_path(path)));
        } catch (const SeveralFilters&) {
            chosen.failure.kind = HostFailureKind::several_filters;
        } catch (const std::exception&) {
            // Refused for another reason, which the failure has.
        }
    }
    return chosen;
}

} // namespace convolver
