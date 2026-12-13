// SPDX-License-Identifier: GPL-2.0-or-later
#include "file_stamp.hpp"
#include "utf8.hpp"
#include <system_error>
#ifdef _WIN32
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <sys/stat.h>
#endif

namespace convolver::detail {
namespace {
// PLUG-96: the file's identity and its change time. A replacement gets a new
// identity; any write or rename moves the change time, which an editor
// cannot set back as it can the modification time, so an edit that keeps
// the size and time is still seen. Left at 0 where the system gives none.
void identify(const std::filesystem::path& path, HostFileStamp& stamp) noexcept {
#ifdef _WIN32
    // Attribute access alone: it never blocks another program's sharing.
    const HANDLE file = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                    OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;
    BY_HANDLE_FILE_INFORMATION info{};
    if (GetFileInformationByHandle(file, &info)) {
        stamp.volume = info.dwVolumeSerialNumber;
        stamp.file = (static_cast<std::uint64_t>(info.nFileIndexHigh) << 32) | info.nFileIndexLow;
    }
    FILE_BASIC_INFO basic{};
    if (GetFileInformationByHandleEx(file, FileBasicInfo, &basic, sizeof basic))
        stamp.changed = static_cast<std::uint64_t>(basic.ChangeTime.QuadPart);
    CloseHandle(file);
#else
    struct stat info{};
    if (::stat(path.c_str(), &info) != 0)
        return;
#ifdef __APPLE__
    const timespec changed = info.st_ctimespec;
#else
    const timespec changed = info.st_ctim;
#endif
    stamp.volume = static_cast<std::uint64_t>(info.st_dev);
    stamp.file = static_cast<std::uint64_t>(info.st_ino);
    stamp.changed = static_cast<std::uint64_t>(changed.tv_sec) * 1000000000U +
                    static_cast<std::uint64_t>(changed.tv_nsec);
#endif
}
} // namespace

HostFileStamp file_stamp(const std::filesystem::path& path) {
    std::error_code error;
    const auto modified = std::filesystem::last_write_time(path, error);
    if (error)
        return {};
    const auto size = std::filesystem::file_size(path, error);
    if (error)
        return {};
    HostFileStamp stamp;
    stamp.modified = static_cast<std::uint64_t>(modified.time_since_epoch().count());
    stamp.size = size;
    stamp.available = true;
    identify(path, stamp);
    if (std::filesystem::is_symlink(path, error))
        stamp.target = utf8_string(std::filesystem::weakly_canonical(path, error));
    return stamp;
}
} // namespace convolver::detail
