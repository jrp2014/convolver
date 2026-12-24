// SPDX-License-Identifier: GPL-2.0-or-later
// REL-55: the Windows installer's check, before an upgrade removes anything,
// that Windows will let it remove every file it is about to remove.
//
//   convolver-install-probe [--movable <path>]... [<path>]...
//
// Each <path> is a file, or a folder whose files are all checked, relative
// to the working folder or absolute; a path that does not exist is passed
// over. A file there must be one that Windows would
// delete now: no other program has it open without sharing deletion and
// writing, and no program is running it or has loaded it as a library.
// A file after --movable need only be one that Windows would rename now (the
// previous uninstaller, which the installer moves aside when Windows still
// runs it, REL-54). Opening a file for deletion and writing, without
// changing it, asks exactly that, and leaves the file as it was.
//
// A file another program holds can be one a virus scanner has open for a
// moment, so each is tried for up to 2 s. Status 0: every file passed.
// Status 1: the first that did not, as an absolute path, on standard output
// in the ANSI code page, as the installer reads it. Status 2: a folder could not be listed,
// or the command line is wrong.
#include <chrono>
#include <filesystem>
#include <iostream>
#include <string>
#include <system_error>
#include <thread>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace {

// Whether the file at path can be opened as deleting it (or, with
// write_too, also as replacing its contents) would open it.
bool free_now(const std::filesystem::path& path, bool write_too) {
#ifdef _WIN32
    // Write access fails while the file is mapped as a running program or a
    // loaded library, which delete access alone does not notice.
    const DWORD access = write_too ? DELETE | FILE_WRITE_DATA : DELETE;
    HANDLE file =
        CreateFileW(path.c_str(), access, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                    nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        // Gone since it was listed: nothing holds it.
        const DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }
    CloseHandle(file);
    return true;
#else
    // Only Windows refuses to remove a file in use.
    (void)path;
    (void)write_too;
    return true;
#endif
}

void print(const std::filesystem::path& path) {
#ifdef _WIN32
    const std::wstring& wide = path.native();
    const int size = WideCharToMultiByte(CP_ACP, 0, wide.c_str(), static_cast<int>(wide.size()),
                                         nullptr, 0, nullptr, nullptr);
    std::string narrow(static_cast<std::size_t>(size > 0 ? size : 0), '\0');
    if (size > 0) {
        WideCharToMultiByte(CP_ACP, 0, wide.c_str(), static_cast<int>(wide.size()), narrow.data(),
                            size, nullptr, nullptr);
    }
    std::cout << narrow;
#else
    std::cout << path.string();
#endif
}

bool free_soon(const std::filesystem::path& path, bool write_too) {
    for (int attempt = 0;; ++attempt) {
        if (free_now(path, write_too)) {
            return true;
        }
        if (attempt == 8) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }
}

// Status for one path, printing the first file held.
int check(const std::filesystem::path& path, bool write_too) {
    std::error_code error;
    const auto status = std::filesystem::symlink_status(path, error);
    if (error || !std::filesystem::exists(status)) {
        return 0;
    }
    std::vector<std::filesystem::path> files;
    if (std::filesystem::is_directory(status)) {
        std::filesystem::recursive_directory_iterator walk(path, error);
        for (const std::filesystem::recursive_directory_iterator end; !error && walk != end;
             walk.increment(error)) {
            if (!walk->is_directory(error)) {
                files.push_back(walk->path());
            }
        }
        if (error) {
            return 2;
        }
    } else {
        files.push_back(path);
    }
    for (const auto& file : files) {
        if (!free_soon(file, write_too)) {
            print(std::filesystem::absolute(file, error));
            return 1;
        }
    }
    return 0;
}

} // namespace

// The wide entry point on Windows, so a path outside the ANSI code page
// arrives intact.
#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
    const std::wstring movable = L"--movable";
#else
int main(int argc, char** argv) {
    const std::string movable = "--movable";
#endif
    try {
        for (int i = 1; i < argc; ++i) {
            const bool rename_only = argv[i] == movable;
            if (rename_only && ++i == argc) {
                std::cerr << "usage: convolver-install-probe [--movable <path>]... [<path>]...\n";
                return 2;
            }
            if (const int status = check(std::filesystem::path(argv[i]), !rename_only);
                status != 0) {
                return status;
            }
        }
        return 0;
    } catch (const std::exception&) {
        return 2;
    }
}
