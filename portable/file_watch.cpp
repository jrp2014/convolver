// SPDX-License-Identifier: GPL-2.0-or-later
#include "file_stamp.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstring>
#include <iterator>
#include <list>
#include <system_error>
#include <utility>
#ifdef __APPLE__
#include <cerrno>
#include <fcntl.h>
#include <sys/attr.h>
#include <sys/event.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <unistd.h>
#elif defined(_WIN32)
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace convolver::detail {
namespace {
using Path = std::filesystem::path;
using Paths = std::vector<Path>;

HostFileStamp attributes(const Path& path) {
#ifdef __APPLE__
    // One lookup gives both primary fields and the identity. Save ctime
    // as a fallback for volumes without a generation counter.
    struct stat info{};
    if (::stat(path.c_str(), &info) != 0 || !S_ISREG(info.st_mode) || info.st_size < 0)
        return {};
    const auto ticks = [](timespec t) {
        return static_cast<std::uint64_t>(t.tv_sec) * 1000000000ULL +
               static_cast<std::uint64_t>(t.tv_nsec);
    };
    return {ticks(info.st_mtimespec),
            static_cast<std::uint64_t>(info.st_size),
            true,
            static_cast<std::uint64_t>(info.st_dev),
            info.st_ino,
            ticks(info.st_ctimespec)};
#else
    std::error_code error;
    const auto modified = std::filesystem::last_write_time(path, error);
    if (error)
        return {};
    const auto size = std::filesystem::file_size(path, error);
    if (error)
        return {};
    return {static_cast<std::uint64_t>(modified.time_since_epoch().count()), size, true};
#endif
}

HostFileStamp basic_stamp(const Path& path) {
    auto stamp = attributes(path);
    std::error_code error;
    if (stamp.available && std::filesystem::is_symlink(path, error))
        stamp.target = utf8_string(std::filesystem::weakly_canonical(path, error));
    return stamp;
}

void identify(const Path& path, HostFileStamp& stamp) {
    if (!stamp.available)
        return;
#ifdef __APPLE__
    // Check the returned set. Other volumes need not support APFS's counter.
    struct attrlist attrs{};
    attrs.bitmapcount = ATTR_BIT_MAP_COUNT;
    attrs.commonattr = ATTR_CMN_RETURNED_ATTRS | ATTR_CMN_GEN_COUNT;
    struct {
        std::uint32_t length;
        attribute_set_t returned;
        std::uint32_t count;
    } result{};
    if (::getattrlist(path.c_str(), &attrs, &result, sizeof result, FSOPT_ATTR_CMN_EXTENDED) == 0 &&
        (result.returned.commonattr & ATTR_CMN_GEN_COUNT))
        stamp.generation = result.count;
#elif defined(_WIN32)
    const HANDLE h = CreateFileW(path.c_str(), FILE_READ_ATTRIBUTES,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                 OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE)
        return;
    BY_HANDLE_FILE_INFORMATION info{};
    if (GetFileInformationByHandle(h, &info)) {
        stamp.volume = info.dwVolumeSerialNumber;
        stamp.file = (static_cast<std::uint64_t>(info.nFileIndexHigh) << 32) | info.nFileIndexLow;
    }
    FILE_BASIC_INFO basic{};
    if (GetFileInformationByHandleEx(h, FileBasicInfo, &basic, sizeof basic))
        stamp.generation = static_cast<std::uint64_t>(basic.ChangeTime.QuadPart);
    CloseHandle(h);
#else
    (void)path;
#endif
}
} // namespace

HostFileStamp file_stamp(const Path& path) {
    auto stamp = basic_stamp(path);
    identify(path, stamp);
    return stamp;
}

#ifdef __APPLE__
struct FileEvents::Impl {
    // Bound the number of open files per editor, even for large filter lists.
    std::array<int, 128> files{};
    std::size_t used = 0;
    int queue = kqueue();
    bool complete = true;

    explicit Impl(const Paths& paths, const std::atomic<bool>* stopped) {
        struct rlimit limit{};
        const bool limited = getrlimit(RLIMIT_NOFILE, &limit) == 0;
        const auto scarce = [&](int fd) {
            // Keep headroom for the host, including its next project save.
            return limited && static_cast<rlim_t>(fd) + 16 >= limit.rlim_cur;
        };
        if (queue < 0 || scarce(queue)) {
            release();
            complete = false;
            return;
        }
        for (const auto& path : paths) {
            if (stopped && *stopped)
                return;
            if (used == files.size()) {
                complete = false;
                break;
            }
            const int fd = open(path.c_str(), O_EVTONLY | O_CLOEXEC);
            if (fd < 0) {
                complete = false;
                if (errno == EMFILE || errno == ENFILE) {
                    release();
                    return;
                }
                continue;
            }
            if (scarce(fd)) {
                close(fd);
                release();
                complete = false;
                return;
            }
            struct kevent add{};
            EV_SET(&add, fd, EVFILT_VNODE, EV_ADD | EV_CLEAR,
                   NOTE_WRITE | NOTE_DELETE | NOTE_RENAME | NOTE_REVOKE, 0, nullptr);
            if (kevent(queue, &add, 1, nullptr, 0, nullptr) < 0) {
                close(fd);
                complete = false;
            } else {
                files[used++] = fd;
            }
        }
    }
    ~Impl() {
        release();
    }
    void release() noexcept {
        if (queue >= 0)
            close(queue);
        for (std::size_t i = 0; i < used; ++i)
            close(files[i]);
        queue = -1;
        used = 0;
    }
    bool poll(bool& reopen) noexcept {
        if (!used)
            return false;
        struct kevent events[128]{};
        const timespec immediate{};
        const int n = kevent(queue, nullptr, 0, events, 128, &immediate);
        if (n < 0) {
            reopen = true;
            return false;
        }
        // A vnode follows the old object across a rename. Subscribe to
        // the name again even if the forthcoming reload is refused.
        for (int i = 0; i < n; ++i)
            if ((events[i].flags & EV_ERROR) ||
                (events[i].fflags & (NOTE_DELETE | NOTE_RENAME | NOTE_REVOKE)))
                reopen = true;
        return n != 0;
    }
};
#elif defined(_WIN32)
struct FileEvents::Impl {
    // One outstanding operation per directory. Nodes must not move while
    // Windows owns their OVERLAPPED and buffer. Only the worker touches them.
    struct Directory {
        Path folder;
        std::vector<std::wstring> names;
        HANDLE handle = INVALID_HANDLE_VALUE;
        OVERLAPPED operation{};
        alignas(DWORD) std::array<unsigned char, 16384> buffer{};
        bool pending = false;

        explicit Directory(Path path) : folder(std::move(path)) {}
        Directory(const Directory&) = delete;
        Directory& operator=(const Directory&) = delete;
        ~Directory() {
            if (handle == INVALID_HANDLE_VALUE)
                return;
            if (pending) {
                CancelIoEx(handle, &operation);
                DWORD ignored = 0;
                GetOverlappedResult(handle, &operation, &ignored, TRUE);
            }
            CloseHandle(handle);
        }
        bool arm() noexcept {
            operation = {};
            pending = ReadDirectoryChangesW(
                          handle, buffer.data(), static_cast<DWORD>(buffer.size()), FALSE,
                          FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE |
                              FILE_NOTIFY_CHANGE_SIZE,
                          nullptr, &operation, nullptr) != FALSE;
            return pending;
        }
        bool start() noexcept {
            handle = CreateFileW(folder.c_str(), FILE_LIST_DIRECTORY,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                 OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED,
                                 nullptr);
            return handle != INVALID_HANDLE_VALUE && arm();
        }

        // Empty, incomplete or overflowed batch: the names are unknown.
        // Conservatively re-read the filter once it has settled.
        bool affected(DWORD bytes) const noexcept {
            constexpr auto header = offsetof(FILE_NOTIFY_INFORMATION, FileName);
            std::size_t at = 0;
            while (bytes <= buffer.size() && at + header <= bytes) {
                FILE_NOTIFY_INFORMATION info{};
                std::memcpy(&info, buffer.data() + at, header);
                const auto left = bytes - at;
                if (!info.FileNameLength || info.FileNameLength > left - header ||
                    info.FileNameLength % sizeof(wchar_t))
                    return true;
                const auto length = info.FileNameLength / sizeof(wchar_t);
                for (const auto& name : names)
                    if (name.size() == length &&
                        CompareStringOrdinal(
                            name.data(), static_cast<int>(length),
                            reinterpret_cast<const wchar_t*>(buffer.data() + at + header),
                            static_cast<int>(length), TRUE) == CSTR_EQUAL)
                        return true;
                if (!info.NextEntryOffset)
                    return false;
                if (info.NextEntryOffset < header + info.FileNameLength ||
                    info.NextEntryOffset > left || info.NextEntryOffset % sizeof(DWORD))
                    return true;
                at += info.NextEntryOffset;
            }
            return true;
        }
        bool poll(bool& reopen) noexcept {
            bool changed = false;
            // Bound work in busy directories. Re-arm before the next scan.
            for (int batch = 0; pending && batch < 8; ++batch) {
                DWORD bytes = 0;
                const BOOL ok = GetOverlappedResult(handle, &operation, &bytes, FALSE);
                if (!ok && GetLastError() == ERROR_IO_INCOMPLETE)
                    break;
                pending = false;
                if (!ok) {
                    reopen = true;
                    return GetLastError() == ERROR_NOTIFY_ENUM_DIR || changed;
                }
                changed = affected(bytes) || changed;
                if (!arm())
                    reopen = true;
            }
            return changed;
        }
    };

    std::list<Directory> dirs;
    bool complete = true;
    explicit Impl(const Paths& paths, const std::atomic<bool>* stopped) {
        for (const auto& path : paths) {
            if (stopped && *stopped)
                return;
            const auto folder = path.parent_path();
            auto it = std::find_if(dirs.begin(), dirs.end(),
                                   [&](const Directory& d) { return d.folder == folder; });
            if (it == dirs.end()) {
                if (dirs.size() >= 32) {
                    complete = false;
                    continue;
                }
                dirs.emplace_back(folder);
                it = std::prev(dirs.end());
            }
            it->names.push_back(path.filename().native());
        }
        for (auto& d : dirs) {
            if (stopped && *stopped)
                return;
            if (!d.start())
                complete = false;
        }
    }
    bool poll(bool& reopen) noexcept {
        bool changed = false;
        for (auto& d : dirs)
            changed = d.poll(reopen) || changed;
        return changed;
    }
};
#else
struct FileEvents::Impl {
    explicit Impl(const Paths&, const std::atomic<bool>*) {}
    bool complete = true;
    bool poll(bool&) noexcept {
        return false;
    }
};
#endif

FileEvents::FileEvents(const Paths& paths, const std::atomic<bool>* stopped) noexcept
    : stopped_(stopped) {
    subscribe(paths);
}

void FileEvents::subscribe(const Paths& paths) noexcept {
    try {
        impl_ = std::make_unique<Impl>(paths, stopped_);
    } catch (...) {
        // Monitoring is optional. A failed subscription never stops polling.
    }
}
FileEvents::~FileEvents() = default;

bool FileEvents::poll() noexcept {
    bool reopen = false;
    const bool changed = impl_ && impl_->poll(reopen);
    if (reopen) {
        impl_.reset();
        until_check_ = 0;
    }
    return changed;
}
bool FileEvents::covered() const noexcept {
    return impl_ && impl_->complete;
}
FileEvents::Stamps FileEvents::scan(const Paths& paths, std::uint64_t& writes) {
    if (!impl_)
        subscribe(paths);
    Stamps now;
    now.reserve(paths.size());
    for (const auto& path : paths) {
        if (stopped_ && *stopped_)
            return {};
        now.push_back(basic_stamp(path));
    }

    const bool initial = reference_.size() != paths.size();
    basic_ = !initial && !std::equal(now.begin(), now.end(), reference_.begin(), same_basic_stamp);

    // Drain queued events even on an ordinary edit. Retain the sequence
    // through two scans so a write with identical stamps is not forgotten.
    const bool notified = poll();
    if (notified)
        ++writes;
    if (basic_) {
        reference_ = now;
        until_check_ = 0;
        // The normal two-scan comparison already covers this edit. No
        // generation query, even for other dependencies in a long list.
        return now;
    }

    // Close the registration gap, recover lost watches, and occasionally
    // check for silent event loss. No extra file opens on ordinary ticks.
    if (initial || notified || !covered() || !until_check_) {
        for (std::size_t i = 0; i < paths.size(); ++i) {
            if (stopped_ && *stopped_)
                return {};
            identify(paths[i], now[i]);
        }
        reference_ = now;
        until_check_ = 29; // Recheck on the 30th quiet scan.
    } else {
        --until_check_;
        now = reference_;
    }
    return now;
}

} // namespace convolver::detail
