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
// with read_chosen_request() for `check`: the chosen file's request (with the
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
} // namespace convolver
