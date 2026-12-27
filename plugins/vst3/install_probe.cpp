// SPDX-License-Identifier: GPL-2.0-or-later
// REL-55: the Windows installer's check, before an upgrade removes anything,
// that Windows will let it remove every file it is about to remove.
//
//   convolver-install-probe [--whole <path>]... [--movable <path>]... [<path>]...
//
// Each <path> is a file, or a folder whose files are all checked, relative
// to the working folder or absolute; a path that does not exist is passed
// over. A file there must be one that Windows would delete or overwrite now:
// no other program has it open without sharing deletion and writing, and no
// program is running it or has loaded it as a library. Opening it for
// deletion and writing, without changing it, asks exactly that and leaves the
// file as it was. This is stricter than deletion alone needs (a program that
// shares deletion but not writing would let it go), since only write access
// notices a running program. A read-only file, which Windows opens for
// writing to nobody, is asked only about deletion: the installer clears the
// attribute before it removes one. Such a file that a program is running
// would pass, but the installer writes none read-only.
//
// A folder after --whole is removed whole (the plug-in bundle), so its
// folders, itself included, must also be ones Windows would delete now: no
// program has one open, as a program whose working folder it is does. A
// file after --movable need only be one that Windows would rename now (the
// previous uninstaller, which the installer moves aside when Windows still
// runs it, REL-54). A link is asked about as a link, not about what it names.
//
// A file another program holds can be one a virus scanner has open for a
// moment, so each is tried for up to 2 s. Status 0: everything passed.
// Status 1: the first that did not, as an absolute path, on standard output
// in the ANSI code page, as the installer reads it. Status 2: a path could
// not be examined or a folder listed, or the command line is wrong.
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

// What removal will ask of an entry.
enum class Need {
    rename,     // A file Windows may still be running (--movable).
    replace,    // A file, deleted or overwritten.
    remove_dir, // A folder, deleted (inside --whole).
};

// Whether the entry at path can be opened as removing it would open it.
bool free_now(const std::filesystem::path& path, Need need, bool link) {
#ifdef _WIN32
    // Write access fails while the file is mapped as a running program or a
    // loaded library, which delete access alone does not notice.
    DWORD access = need == Need::replace && !link ? DELETE | FILE_WRITE_DATA : DELETE;
    // The entry itself, not what a link names; a folder needs backup
    // semantics to be opened at all.
    const DWORD flags = FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS;
    for (;;) {
        HANDLE entry = CreateFileW(path.c_str(), access,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                   OPEN_EXISTING, flags, nullptr);
        if (entry != INVALID_HANDLE_VALUE) {
            CloseHandle(entry);
            return true;
        }
        const DWORD error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) {
            return true; // Gone since it was listed: nothing holds it.
        }
        const DWORD attributes = GetFileAttributesW(path.c_str());
        if (error == ERROR_ACCESS_DENIED && (access & FILE_WRITE_DATA) != 0 &&
            attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_READONLY) != 0) {
            access = DELETE;
            continue;
        }
        return false;
    }
#else
    // Only Windows refuses to remove an entry in use.
    (void)path;
    (void)need;
    (void)link;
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

struct Entry {
    std::filesystem::path path;
    Need need;
    bool link;
};

bool free_soon(const Entry& entry) {
    for (int attempt = 0;; ++attempt) {
        if (free_now(entry.path, entry.need, entry.link)) {
            return true;
        }
        if (attempt == 8) {
            return false;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }
}

// Status for one path, printing the first entry held. file_need is what its
// files must allow; whole asks the same of its folders as removing it does.
int check(const std::filesystem::path& path, Need file_need, bool whole) {
    std::error_code error;
    std::filesystem::file_status status;
    for (int attempt = 0;; ++attempt) {
        status = std::filesystem::symlink_status(path, error);
        if (status.type() == std::filesystem::file_type::not_found) {
            return 0; // First: some libraries set `error` for a missing path too.
        }
        if (!error) {
            break;
        }
        if (attempt == 8) {
            return 2;
        }
        // It may be one that is just being deleted.
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
    }
    std::vector<Entry> entries;
    if (std::filesystem::is_directory(status)) {
        if (whole) {
            entries.push_back({path, Need::remove_dir, false});
        }
        // A link to a folder is listed, not followed.
        std::filesystem::recursive_directory_iterator walk(path, error);
        for (const std::filesystem::recursive_directory_iterator end; !error && walk != end;
             walk.increment(error)) {
            const auto kind = walk->symlink_status(error);
            if (error) {
                break;
            }
            if (std::filesystem::is_symlink(kind)) {
                entries.push_back({walk->path(), file_need, true});
            } else if (!std::filesystem::is_directory(kind)) {
                entries.push_back({walk->path(), file_need, false});
            } else if (whole) {
                entries.push_back({walk->path(), Need::remove_dir, false});
            }
        }
        if (error) {
            return 2;
        }
    } else {
        entries.push_back({path, file_need, std::filesystem::is_symlink(status)});
    }
    for (const auto& entry : entries) {
        if (!free_soon(entry)) {
            const auto full = std::filesystem::absolute(entry.path, error);
            print(error ? entry.path : full);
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
    const std::wstring whole = L"--whole";
#else
int main(int argc, char** argv) {
    const std::string movable = "--movable";
    const std::string whole = "--whole";
#endif
    try {
        for (int i = 1; i < argc; ++i) {
            const bool rename_only = argv[i] == movable;
            const bool removed_whole = argv[i] == whole;
            if ((rename_only || removed_whole) && ++i == argc) {
                std::cerr << "usage: convolver-install-probe [--whole <path>]... "
                             "[--movable <path>]... [<path>]...\n";
                return 2;
            }
            if (const int status = check(std::filesystem::path(argv[i]),
                                         rename_only ? Need::rename : Need::replace, removed_whole);
                status != 0) {
                return status;
            }
        }
        return 0;
    } catch (const std::exception&) {
        return 2;
    }
}
