// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// The small per-user text files the windows keep (Recent Filters, the
// Response view's choices). Control thread only.
#include "advice.hpp"
#include <cerrno>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>

namespace convolver::detail {
// Puts `text` in `path` whole, through a file beside it renamed over it, so
// a reader never sees part of it. That file's name is this save's own: hosts
// that save at once never write to each other's. Creates the folder; throws,
// with `what` in the message and nothing left behind, if it cannot save.
inline void replace_text_file(const std::filesystem::path& path, std::string_view text,
                              const std::string& what) {
    std::error_code ec;
    if (path.has_parent_path())
        std::filesystem::create_directories(path.parent_path(), ec);
    if (ec)
        throw std::system_error(ec, "cannot create " + what + " folder");
    auto temporary = path;
    // ROBUST-14: std::random_device may throw (no entropy source); the clock
    // then stands in, as in figure_cache.cpp, rather than the file going
    // unsaved.
    std::uint64_t number = 0;
    try {
        number = std::random_device{}();
    } catch (...) {
    }
    number ^=
        static_cast<std::uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count());
    temporary += ".";
    temporary += std::to_string(number);
    temporary += ".tmp";
    {
        errno = 0;
        std::ofstream out(temporary, std::ios::binary | std::ios::trunc);
        if (!out)
            throw std::system_error(file_error(), "cannot open temporary " + what + " file");
        out << text;
        const auto error = out ? std::error_code{} : file_error();
        out.close();
        if (!out) {
            const auto code = error ? error : file_error();
            std::filesystem::remove(temporary, ec);
            throw std::runtime_error("cannot write " + what + system_detail(code));
        }
    }
    std::filesystem::rename(temporary, path, ec);
#ifdef _WIN32
    // PLUG-129: Windows replaces no file that another program has open
    // without sharing deletion, as another host reading it or a virus scan
    // does for a moment: try for up to 0.1 s.
    for (int attempt = 0; attempt < 5 && ec == std::errc::permission_denied; ++attempt) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        std::filesystem::rename(temporary, path, ec);
    }
#endif
    if (ec) {
        const auto code = ec;
        std::filesystem::remove(temporary, ec);
        throw std::system_error(code, "cannot replace " + what);
    }
}
} // namespace convolver::detail
