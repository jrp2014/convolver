// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "convolver/host.hpp"
#include <filesystem>
#include <system_error>

namespace convolver::detail {
// The loader and the background watcher must compare the same observations.
inline HostFileStamp file_stamp(const std::filesystem::path& path) {
    std::error_code error;
    const auto modified = std::filesystem::last_write_time(path, error);
    if (error)
        return {};
    const auto size = std::filesystem::file_size(path, error);
    if (error)
        return {};
    return {static_cast<std::uint64_t>(modified.time_since_epoch().count()), size, true};
}
} // namespace convolver::detail
