// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "convolver/host.hpp"
#include <filesystem>

namespace convolver::detail {
// The loader and the background watcher must compare the same observations:
// size, modification time and identity (file_stamp.cpp).
HostFileStamp file_stamp(const std::filesystem::path& path);
// When it was modified, in seconds since 1970; 0 for one not available.
std::int64_t modified_seconds(const HostFileStamp&) noexcept;
} // namespace convolver::detail
