// SPDX-License-Identifier: GPL-2.0-or-later
#include "recent_files.hpp"
#include "advice.hpp"
#include "bounded_read.hpp"
#include "host_log.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <random>
#include <stdexcept>
#include <system_error>

namespace convolver {
namespace {
constexpr const char* list_name = "recent-filters.txt";
// More than ten Windows paths of 32767 UTF-16 units even at three bytes
// per unit. Bound bytes too: duplicate and blank lines count no entries.
constexpr std::size_t max_list_bytes = 1024 * 1024;
bool valid_entry(const std::string& path) {
    return !path.empty() && path.size() < max_list_bytes / recent_files_kept &&
           path.find_first_of("\r\n\0", 0, 3) == std::string::npos && detail::valid_utf8(path);
}

// PLUG-29: the list's file from 1.2 and earlier is removed once the list has
// been saved where it now belongs, so it is read only once. A file that
// cannot be removed is left: the saved list is read first from now on.
void forget_earlier_list() noexcept {
    try {
        if (const auto earlier = earlier_recent_files_path(); !earlier.empty()) {
            std::error_code ignored;
            std::filesystem::remove(earlier, ignored);
        }
    } catch (...) {
    }
}

// Writes `files` as the whole list, through a file beside it renamed over it.
bool save(const std::vector<std::string>& files) {
    const auto path = recent_files_path();
    if (path.empty())
        return false;
    std::error_code ec;
    if (path.has_parent_path())
        std::filesystem::create_directories(path.parent_path(), ec);
    if (ec)
        throw std::system_error(ec, "cannot create Recent Filters folder");
    auto temporary = path;
    // ROBUST-14: std::random_device may throw (no entropy source); the clock
    // then stands in, as in figure_cache.cpp, rather than the list going
    // unsaved.
    std::uint64_t number = 0;
    try {
        number = std::random_device{}();
    } catch (...) {
    }
    number ^=
        static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    const auto nonce = std::to_string(number);
    temporary += "." + nonce + ".tmp";
    {
        errno = 0;
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        if (!out)
            throw std::system_error(detail::file_error(),
                                    "cannot open temporary Recent Filters file");
        for (const auto& file : files) {
            if (!(out << file << '\n'))
                break;
        }
        const auto error = out ? std::error_code{} : detail::file_error();
        out.close();
        if (!out) {
            const auto code = error ? error : detail::file_error();
            std::filesystem::remove(temporary, ec);
            throw std::runtime_error("cannot write Recent Filters" + detail::system_detail(code));
        }
    }
    std::filesystem::rename(temporary, path, ec);
    if (ec) {
        const auto code = ec;
        std::filesystem::remove(temporary, ec);
        throw std::system_error(code, "cannot replace Recent Filters");
    }
    forget_earlier_list();
    return true;
}

// The list's file beside the Convolver log: where CONVOLVER_LOG puts it, and
// where 1.2 and earlier kept it.
std::filesystem::path beside_log() {
    const auto log = host_log_path();
    return log.empty() ? log : log.parent_path() / list_name;
}
} // namespace

std::filesystem::path recent_files_path() {
#ifdef __APPLE__
    if (!std::getenv("CONVOLVER_LOG")) {
        const char* home = std::getenv("HOME");
        return home && *home ? std::filesystem::path(home) / "Library" / "Application Support" /
                                   "Convolver" / list_name
                             : std::filesystem::path();
    }
#endif
    return beside_log();
}

std::filesystem::path earlier_recent_files_path() {
    auto earlier = beside_log();
    if (earlier.empty() || earlier == recent_files_path())
        return {};
    return earlier;
}

namespace {
std::vector<std::string> read_list(const std::filesystem::path& path, std::error_code& error) {
    std::vector<std::string> files;
    error.clear();
    auto in = detail::open_input_file(path, error);
    if (error == std::errc::no_such_file_or_directory)
        return files;
    if (!in)
        throw std::runtime_error("cannot open Recent Filters" + detail::system_detail(error));
    std::string line;
    std::size_t bytes = 0;
    while (files.size() < recent_files_kept) {
        errno = 0;
        const int ch = std::fgetc(in.get());
        if (ch != EOF && ++bytes > max_list_bytes)
            throw std::runtime_error("cannot read Recent Filters: more than 1 MiB of text");
        if (ch != EOF && ch != '\n') {
            line.push_back(static_cast<char>(ch));
            continue;
        }
        if (const auto failure = detail::read_status(in.get()))
            throw std::runtime_error("cannot read Recent Filters" + detail::system_detail(failure));
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (valid_entry(line) && std::find(files.begin(), files.end(), line) == files.end())
            files.push_back(line);
        if (ch == EOF)
            break;
        line.clear();
    }
    return files;
}

std::vector<std::string> read_recent() {
    const auto path = recent_files_path();
    if (path.empty())
        return {};
    std::error_code missing;
    auto files = read_list(path, missing);
    if (missing != std::errc::no_such_file_or_directory)
        return files;
    // PLUG-29: no list yet where it now belongs; take 1.2's once, saving it
    // there. If that save fails, the earlier file is still read next time.
    // Two windows moving it at once save the same list, and a 1.2 plug-in
    // still running in another host writes beside the log after the move;
    // either way at most that host's newest entries are left out, which the
    // next load in a 1.3 window adds back.
    const auto earlier = earlier_recent_files_path();
    if (earlier.empty())
        return files;
    try {
        files = read_list(earlier, missing);
    } catch (const std::exception& error) {
        // An unreadable old list must not keep the new one from starting: the
        // next save removes it.
        host_log("Editor", std::string("Recent Filters from ") + earlier.string() +
                               " not read; the list starts empty. " + error.what());
        return {};
    }
    if (missing != std::errc::no_such_file_or_directory) {
        try {
            save(files);
        } catch (const std::exception& error) {
            // The list still shows; the next read tries again.
            host_log("Editor", std::string("Recent Filters not moved from ") + earlier.string() +
                                   ". " + error.what());
        }
    }
    return files;
}
void recent_error(const std::exception& error) noexcept {
    try {
        host_log("Editor", std::string("Recent Filters unchanged. ") + error.what());
    } catch (...) {
        // Logging is best effort even when the list failed for lack of memory.
    }
}
} // namespace
std::vector<std::string> recent_files() noexcept {
    try {
        return read_recent();
    } catch (const std::exception& error) {
        recent_error(error);
        return {};
    } catch (...) { // Out of memory, or a path that cannot be formed.
        return {};
    }
}

bool remember_recent_file(const std::string& path) noexcept {
    if (!valid_entry(path))
        return false;
    try {
        auto files = read_recent();
        files.erase(std::remove(files.begin(), files.end(), path), files.end());
        files.insert(files.begin(), path);
        if (files.size() > recent_files_kept)
            files.resize(recent_files_kept);
        return save(files);
    } catch (const std::exception& error) {
        recent_error(error);
        return false;
    } catch (...) {
        return false;
    }
}

bool forget_recent_files() noexcept {
    try {
        return save({});
    } catch (const std::exception& error) {
        recent_error(error);
        return false;
    } catch (...) {
        return false;
    }
}
} // namespace convolver
