// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "convolver/host.hpp"
#include "utf8.hpp"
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
    HostFileStamp stamp{static_cast<std::uint64_t>(modified.time_since_epoch().count()), size,
                        true};
    if (std::filesystem::is_symlink(path, error))
        stamp.target = utf8_string(std::filesystem::weakly_canonical(path, error));
    return stamp;
}
} // namespace convolver::detail
