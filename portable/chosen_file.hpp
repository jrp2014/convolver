// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// PLUG-26: a file chosen in a plug-in window (Choose File… or a drop): a
// Convolver .vstpreset through the reader convolver-preset uses
// (presets::read_vst3_preset_file), anything else through read_filter_file().
// For the VST3 plug-in and the Audio Unit, whose windows choose files; LV2,
// which has no window, keeps read_filter_file() alone. Reads files: control
// or worker thread only, never audio processing.
#include "filter_file.hpp"
#include <optional>
#include <string>
#include <vector>

namespace convolver {
// As read_filter_file(), and for a .vstpreset (by its name's ending, in any
// letter case): its filter, with the Gain, Mix and Latency it holds in
// HostState::settings for the adapter to apply when the filter is accepted
// (none in a preset from convolver-preset or, until PLUG-35, one saved at
// the default settings, so the current ones stay). Its bypass flag is
// cleared: the host's Bypass stays as it is. `host`, `settled` and
// `keep_unsuited` as for read_filter_file() (PLUG-27, PLUG-42). The preset is not checked
// against `host` here: the adapter's HostFilter::load() checks it as for a
// preset from the host's menu. `files` receives the preset alone and `wider_entry` is emptied. A
// preset that cannot be read, belongs to another plug-in, is damaged or
// holds no filter is refused with `failure` saying what to do. PLUG-53:
// the preset's own name stays in HostState::preset_name, and `filter_name`
// receives the filter file's name its controller state keeps (empty when it
// keeps none, and for any file that is not a .vstpreset), for the window to
// show beside the preset's name.
std::optional<HostState>
read_chosen_file(const std::string& path, const std::optional<HostLayout>& host,
                 const detail::SoundFiles& reader, FilterFileFailure& failure,
                 std::vector<std::string>* files = nullptr, std::string* wider_entry = nullptr,
                 bool settled = true, bool keep_unsuited = false,
                 std::string* filter_name = nullptr);
// PLUG-71: what reading a chosen file needs from the instance, taken under
// its control lock: the host's configuration as last known, whether it is
// settled (`check`, the adapter's HostLoadCheck for a chosen file, is not
// keep_until_suited: PLUG-27), and whether a single filter that does not
// suit is kept rather than refused, because nothing suiting plays
// (HostFilter::plays_suiting(), PLUG-42).
struct ChosenFileCheck {
    std::optional<HostLayout> host;
    bool settled = false, keep_unsuited = false;
};
ChosenFileCheck chosen_file_check(const HostFilter&, HostLoadCheck check,
                                  std::optional<HostLayout> host) noexcept;
// PLUG-71: a file chosen in the window, as VST3 and the Audio Unit read it
// with read_chosen_file() for `check`: the chosen file's request (with the
// files read, a wider bus's entry and a preset's filter file name, PLUG-53),
// and the state to load, or none with `failure` saying why, for
// HostFilter::reject(). May throw std::bad_alloc.
struct ChosenFile {
    HostRequest request;
    std::optional<HostState> state;
    FilterFileFailure failure;
};
// The request alone, for a refusal before the file is read.
HostRequest chosen_file_request(const std::string& path);
ChosenFile read_chosen_request(const std::string& path, const ChosenFileCheck& check,
                               const detail::SoundFiles& reader);
// PLUG-40, PLUG-71: the configuration list a window reads again, as if
// chosen, once the host plays audio through the plug-in (`playing`,
// HostSettling::playing()): HostFilter::take_unsettled_list(), or empty when
// there is none or memory ran out (the refusal's advice then stays).
std::string retaken_list(HostFilter&, bool playing) noexcept;
} // namespace convolver
