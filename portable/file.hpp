// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "advice.hpp"
#include "utf8.hpp"
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <system_error>
#include <utility>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <fcntl.h>
#include <io.h>
#include <windows.h>
#endif

namespace convolver::detail {
// An inaccessible parent, for example a link loop, says nothing about whether
// the destination exists. Creation below still enforces exclusivity.
inline bool output_exists(const std::filesystem::path& path, bool folder) {
    std::error_code ec;
    const auto status = std::filesystem::symlink_status(path, ec);
    if (ec && ec != std::errc::no_such_file_or_directory &&
        windows_path_length_problem(path, folder).empty())
        throw AdvisedError<std::runtime_error>(
            {.problem = "cannot check " + utf8_string(path),
             .cause = "The system could not check the destination" + system_detail(ec) + ".",
             .fix = "Check the folders and links in the path, or choose another destination."});
    return status.type() != std::filesystem::file_type::not_found && !ec;
}

// Keep the operation and the system reason separate. Capture the latter
// before closing a handle, checking another path or removing a partial file.
[[noreturn]] inline void output_failure(const std::filesystem::path& path, bool folder,
                                        const std::string& problem, const std::error_code& error,
                                        std::string note = {}) {
    Advice a{.problem = problem + " " + utf8_string(path),
             .fix = "Check the folder and free space, or choose another destination.",
             .note = std::move(note)};
    if (auto too_long = windows_path_length_problem(path, folder); !too_long.empty()) {
        a.cause = std::move(too_long);
        a.fix = windows_path_length_fix;
    } else if (error == std::errc::file_too_large) {
        a.cause = "The output exceeds the file size limit.";
        a.fix = "Check the file size limit for this program and the destination drive.";
    } else if (error == std::errc::no_space_on_device) {
        a.cause = "The destination is out of space.";
    } else if (error == std::errc::no_such_file_or_directory) {
        a.cause = "Its folder does not exist.";
        a.fix = "Create the folder first, or choose an existing folder.";
    } else if (error == std::errc::file_exists) {
        a.cause = "The destination already exists.";
        a.fix = "Choose a new name.";
    } else if (access_refused(error)) {
        a.cause = "The system denied write access.";
        a.fix = "Choose a folder you can write to.";
    } else {
        a.cause = "The system could not complete the operation.";
    }
    if (error)
        a.note +=
            (a.note.empty() ? "System detail" : " System detail") + system_detail(error) + ".";
    throw AdvisedError<std::runtime_error>(std::move(a));
}
inline void create_new_folder(const std::filesystem::path& path) {
    std::error_code error;
    if (!std::filesystem::create_directory(path, error)) {
        if (!error)
            error = std::make_error_code(std::errc::file_exists);
        output_failure(path, true, "cannot create folder", error);
    }
}
[[noreturn]] inline void unfinished(const std::filesystem::path& path, const std::string& problem,
                                    const std::error_code& original) {
    std::error_code error;
    std::filesystem::remove(path, error);
    output_failure(path, false, problem, original,
                   error ? "Remove the incomplete file before retrying. Cleanup failed" +
                               system_detail(error) + "."
                         : "The incomplete file was removed.");
}
// Writes `data` to a new file at `path`. It never replaces an existing entry,
// and when it cannot finish the file it removes it (unfinished()).
inline void write_new_file(const std::filesystem::path& path, std::span<const std::byte> data) {
    // Never replace exclusive creation with an exists-then-open check.
#ifdef _WIN32
    // _wfopen("wbx") follows dangling symlinks on Windows. Open the entry
    // itself so CREATE_NEW rejects all existing entries, including those links.
    const auto handle =
        CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                    CREATE_NEW, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        const std::error_code error(static_cast<int>(GetLastError()), std::system_category());
        output_failure(path, false, "cannot create output file", error);
    }
    const int fd = _open_osfhandle(reinterpret_cast<std::intptr_t>(handle), _O_WRONLY | _O_BINARY);
    if (fd < 0) {
        const auto error = file_error();
        CloseHandle(handle);
        unfinished(path, "cannot open output descriptor", error);
    }
    // On success the descriptor owns the handle; then the stream owns both.
    auto* opened = _fdopen(fd, "wb");
    if (!opened) {
        const auto error = file_error();
        _close(fd);
        unfinished(path, "cannot open output stream", error);
    }
#else
    auto* opened = std::fopen(path.c_str(), "wbx");
    if (!opened) {
        // Read errno before building the message, which may allocate.
        const auto error = file_error();
        output_failure(path, false, "cannot create output file", error);
    }
#endif
    // A deleter type rather than decltype(&std::fclose), whose attributes
    // GCC drops from the template argument with a warning.
    struct Close {
        void operator()(std::FILE* stream) const noexcept {
            std::fclose(stream);
        }
    };
    std::unique_ptr<std::FILE, Close> file(opened);
    errno = 0;
    const bool written =
        data.empty() || std::fwrite(data.data(), 1, data.size(), file.get()) == data.size();
    const auto write_error = file_error();
    errno = 0;
    // Closing flushes buffered writes and can fail even after fwrite succeeds.
    const bool closed = std::fclose(file.release()) == 0;
    const auto close_error = file_error();
    if (!written || !closed)
        unfinished(path, "cannot finish writing the output file",
                   written ? close_error : write_error);
}
} // namespace convolver::detail
