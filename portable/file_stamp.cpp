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
// One observation of a regular file: its size, modification time and
// identity (volume and file number), from one system call where the system
// allows. A file replaced by another of the same size and time, as a copy
// that keeps the original's time does, has a new identity. The change time
// is left out on purpose: permissions, tags, other extended attributes and
// hard links move it too, and each would reload the same filter.
HostFileStamp observe(const std::filesystem::path& path) noexcept {
    HostFileStamp stamp;
#ifdef _WIN32
    const auto ticks = [](FILETIME t) {
        return (static_cast<std::uint64_t>(t.dwHighDateTime) << 32) | t.dwLowDateTime;
    };
    // Attribute access alone: it never blocks another program's sharing.
    const HANDLE file = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES,
                                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                    OPEN_EXISTING, 0, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        BY_HANDLE_FILE_INFORMATION info{};
        const bool read = GetFileInformationByHandle(file, &info) != 0;
        CloseHandle(file);
        if (read && !(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            stamp.modified = ticks(info.ftLastWriteTime);
            stamp.size = (static_cast<std::uint64_t>(info.nFileSizeHigh) << 32) | info.nFileSizeLow;
            stamp.volume = info.dwVolumeSerialNumber;
            stamp.file =
                (static_cast<std::uint64_t>(info.nFileIndexHigh) << 32) | info.nFileIndexLow;
            stamp.available = true;
        }
        return stamp;
    }
    // A file this account may list but not open: size and time alone. Not
    // a link (ROBUST-22): GetFileAttributesExW describes the link itself, so
    // a link whose file has gone would otherwise count as there.
    WIN32_FILE_ATTRIBUTE_DATA data{};
    if (GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &data) &&
        !(data.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) {
        stamp.modified = ticks(data.ftLastWriteTime);
        stamp.size = (static_cast<std::uint64_t>(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
        stamp.available = true;
    }
#else
    struct stat info {};
    if (::stat(path.c_str(), &info) != 0 || !S_ISREG(info.st_mode))
        return stamp;
#ifdef __APPLE__
    const timespec modified = info.st_mtimespec;
#else
    const timespec modified = info.st_mtim;
#endif
    stamp.modified = modified.tv_sec < 0
                         ? 0
                         : static_cast<std::uint64_t>(modified.tv_sec) * 1000000000U +
                               static_cast<std::uint64_t>(modified.tv_nsec);
    stamp.size = static_cast<std::uint64_t>(info.st_size);
    stamp.volume = static_cast<std::uint64_t>(info.st_dev);
    stamp.file = static_cast<std::uint64_t>(info.st_ino);
    stamp.available = true;
#endif
    return stamp;
}
} // namespace

HostFileStamp file_stamp(const std::filesystem::path& path) {
    auto stamp = observe(path);
    if (!stamp.available)
        return stamp;
    // ROBUST-22: where a link leads cannot be read at all, so the file is
    // not there as far as a check can tell, rather than a link with no
    // destination, which would count as a link pointed elsewhere.
    // A drive that cannot resolve whole paths (some virtual and network
    // drives) still gives the link's own text, which a change of
    // destination changes too.
    std::error_code error;
    const bool link = std::filesystem::is_symlink(path, error);
    if (!error && link) {
        auto target = std::filesystem::weakly_canonical(path, error);
        if (error)
            target = std::filesystem::read_symlink(path, error);
        if (!error)
            stamp.target = utf8_string(target);
    }
    return error ? HostFileStamp{} : stamp;
}

std::int64_t modified_seconds(const HostFileStamp& stamp) noexcept {
    if (!stamp.available)
        return 0;
#ifdef _WIN32
    // Tenths of a microsecond since 1601.
    return static_cast<std::int64_t>(stamp.modified / 10000000U) - 11644473600;
#else
    return static_cast<std::int64_t>(stamp.modified / 1000000000U);
#endif
}
} // namespace convolver::detail
