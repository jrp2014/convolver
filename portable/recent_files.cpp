// SPDX-License-Identifier: GPL-2.0-or-later
#include "recent_files.hpp"
#include "advice.hpp"
#include "bounded_read.hpp"
#include "host_log.hpp"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <random>
#include <stdexcept>
#include <system_error>

namespace convolver {
namespace {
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
    return true;
}
} // namespace

std::filesystem::path recent_files_path() {
    const auto log = host_log_path();
    return log.empty() ? log : log.parent_path() / "recent-filters.txt";
}

namespace {
std::vector<std::string> read_recent() {
    std::vector<std::string> files;
    const auto path = recent_files_path();
    if (path.empty())
        return files;
    std::error_code error;
    auto in = detail::open_input_file(path, error);
    if (error == std::errc::no_such_file_or_directory)
        return files;
    if (!in)
        throw std::runtime_error("cannot open Recent Filters" + detail::system_detail(error));
    std::string line;
    while (files.size() < recent_files_kept) {
        errno = 0;
        const int ch = std::fgetc(in.get());
        if (ch != EOF && ch != '\n') {
            line.push_back(static_cast<char>(ch));
            continue;
        }
        if (const auto failure = detail::read_status(in.get()))
            throw std::runtime_error("cannot read Recent Filters" + detail::system_detail(failure));
        if (!line.empty() && line.back() == '\r')
            line.pop_back();
        if (!line.empty() && std::find(files.begin(), files.end(), line) == files.end())
            files.push_back(line);
        if (ch == EOF)
            break;
        line.clear();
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
    if (path.empty() || path.find_first_of("\r\n") != std::string::npos)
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
