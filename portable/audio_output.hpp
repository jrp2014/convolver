// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <filesystem>
#include <sndfile.h>
#include <span>

namespace convolver::detail {
// Open the writer and apply its libsndfile channel map. The caller owns the handle.
SNDFILE* open_audio_output(const std::filesystem::path&, SF_INFO, std::span<int> channel_map);
} // namespace convolver::detail
