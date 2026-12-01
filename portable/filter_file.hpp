// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// PLUG-9: the one way from a filter file (a .cfg, a configuration list or a
// sound file) to the state a plug-in saves. convolver-preset and the
// plug-ins share it, so a file loaded in a plug-in's window gives the same
// saved state as the preset the tool writes for the same rate and channels
// (docs/archive/plans/2026-10-24-plugin-editor.md#how-the-window-connects).
// Reads files: control or worker thread only, never audio processing.
#include "convolver/host.hpp"
#include "convolver/io.hpp"
#include "sound_files.hpp"
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace convolver {
// The filter `path` holds, chosen from a list by `selection` as the CLI
// chooses, with its coefficients embedded, its sound files read by `reader`
// (detail::libsndfile_files() or, in the Audio Unit, audio_toolbox_files()).
// `raw_filters` receives the raw filters (.pcm, .raw) it read. `plugin`: a
// refusal is explained in a plug-in host's terms; `options`: in terms of
// command-line options alone (convolver-preset). `sources` receives what
// the chosen filter was read from: the file, each list and configuration
// visited, and the chosen configuration's IRs, not those of list entries
// passed over (detail::Resolver::chosen_sources()). `default_layouts` and
// `fewer_inputs` as for load_configuration(). Throws as load_configuration() does.
HostState filter_file_state(const std::filesystem::path& path,
                            const ConfigurationSelection& selection,
                            const detail::SoundFiles& reader,
                            std::vector<std::filesystem::path>* raw_filters = nullptr,
                            bool plugin = false, bool options = false,
                            std::vector<std::filesystem::path>* sources = nullptr,
                            bool default_layouts = true, bool fewer_inputs = false);

// Why a chosen filter file could not be used, for HostFilter::reject().
struct FilterFileFailure {
    HostFailureKind kind = HostFailureKind::filter_file;
    Advice message;
    // For a single filter (not a list) made for another rate or other
    // channels: its rate and counts, without paths or IRs, to pass to
    // HostFilter::reject().
    std::optional<Configuration> carried;
    const Configuration* filter() const noexcept {
        return carried ? &*carried : nullptr;
    }
};
// For a plug-in: the filter in `path` (UTF-8) for `host`'s rate and channels, or none
// with `failure` filled in. PLUG-27: `settled` false (the host is not
// playing audio through the plug-in, so a file that does not suit it is kept
// and checked when it starts: HostFilter::load() with
// HostLoadCheck::keep_until_suited) reads a single filter (an IR file or a
// .cfg) as it is, whatever `host` says, and a configuration list for `host`,
// the configuration the host last started with, or, without one, refuses
// the list: choosing its entry needs the host's rate and channels. As for a preset (PLUG-23), a
// filter needs the host's outputs exactly and at least its inputs: an exact match comes first, and
// otherwise the filter, or a list's entry, with the most inputs below the host's is chosen
// (PLUG-33). A readable file made for another rate or other channels is classified as such (a list
// by rate only when no entry has the host's rate); the message names the file and explains.
// `files`, when given, receives every file the accepted filter was read from (the file, then for a
// .cfg or list as filter_file_state()'s `sources`), for HostRequest::files; it is emptied when the
// file is refused. `wider_entry`, when given, receives the entry a list's wider-bus choice read
// (UTF-8), for HostRequest::wider_entry, or is emptied when there was no such choice.
// PLUG-42: `keep_unsuited` (settled, but no filter that suits the host plays, so
// HostFilter::load() keeps one that does not suit rather than refusing it) reads a
// single filter that does not suit `host` as it is, as `settled` false does, rather
// than refusing it; a list still needs an entry for `host`.
// EDGE-3: the default routings come after the exact match and PLUG-33. A
// one-input, one-output filter is read as it is (HostFilter plays it on
// each channel), and a four-channel IR file for a host with two inputs and
// two outputs is read as true stereo. Where `host` is not binding (unsettled
// or kept), the file is first read for its counts, then as it is, so a
// four-channel file chosen on a stereo host is still true stereo.
std::optional<HostState>
read_filter_file(const std::string& path, const std::optional<HostLayout>& host,
                 const detail::SoundFiles& reader, FilterFileFailure& failure,
                 std::vector<std::string>* files = nullptr, std::string* wider_entry = nullptr,
                 bool settled = true, bool keep_unsuited = false);
} // namespace convolver
