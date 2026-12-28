// SPDX-License-Identifier: GPL-2.0-or-later
#include "cli_files.hpp"
#include "advice.hpp"
#include "utf8.hpp"
#include <charconv>
#include <iostream>
#include <string>
#include <string_view>
#include <system_error>
#ifndef _WIN32
#include <climits>
#include <fcntl.h>
#include <sys/stat.h>
#endif

namespace convolver::cli {
std::size_t count(std::string_view s, std::size_t limit, std::string_view option,
                  std::string_view example, std::size_t least) {
    std::size_t n = 0;
    const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), n);
    if (error != std::errc{} || end != s.data() + s.size() || n < least || n > limit)
        detail::bad_option(std::string(option) + " " + std::string(s) +
                               " is not a whole number from " + std::to_string(least) + " to " +
                               std::to_string(limit),
                           {},
                           "Write a whole number in that range, such as " + std::string(option) +
                               " " + std::string(example) + ".");
    return n;
}
bool is_stream(const std::filesystem::path& path) {
#ifdef _WIN32
    (void)path;
    return false; // Windows has no /dev/fd; a console is a character device.
#else
    if (path == "-")
        return false;
    std::error_code ec;
    const auto type = std::filesystem::status(path, ec).type();
    return !ec && (type == std::filesystem::file_type::fifo ||
                   type == std::filesystem::file_type::socket ||
                   type == std::filesystem::file_type::character);
#endif
}
#ifndef _WIN32
// IO-16: on macOS, comparing such a path with std::filesystem::equivalent did
// not find the file the descriptor has open (CI, /dev/stdin redirected from
// the output), so callers compare the descriptor itself, with fstat().
std::optional<int> named_descriptor(const std::filesystem::path& path) {
    const std::string_view text = path.native();
    if (text == "/dev/stdin")
        return 0;
    if (text == "/dev/stdout")
        return 1;
    if (text == "/dev/stderr")
        return 2;
    constexpr std::string_view prefix = "/dev/fd/";
    if (!text.starts_with(prefix) || text.size() == prefix.size())
        return std::nullopt;
    const auto digits = text.substr(prefix.size());
    int descriptor = -1;
    const auto [end, error] =
        std::from_chars(digits.data(), digits.data() + digits.size(), descriptor);
    if (error != std::errc{} || end != digits.data() + digits.size())
        return std::nullopt;
    return descriptor;
}
#endif
// IO-17: on macOS, opening /dev/stdin or /dev/fd/N shares the descriptor's
// read position, so a regular file read through it twice (the WAV check,
// then libsndfile) is read the second time from where the first stopped; the
// file's own path starts afresh. On Linux the descriptor's path is a link,
// which a configuration's relative IR names were resolved beside (/dev), not
// beside the file. The file's own path is used only when it still leads to
// the file the descriptor has open.
std::filesystem::path readable_path(const std::filesystem::path& path) {
#ifndef _WIN32
    const auto descriptor = named_descriptor(path);
    struct stat opened{};
    if (!descriptor || fstat(*descriptor, &opened) != 0 || !S_ISREG(opened.st_mode))
        return path;
    std::filesystem::path real;
#ifdef __APPLE__
    char buffer[PATH_MAX]{};
    if (fcntl(*descriptor, F_GETPATH, buffer) == -1)
        return path;
    real = buffer;
#else
    std::error_code ec;
    real = std::filesystem::read_symlink("/proc/self/fd/" + std::to_string(*descriptor), ec);
    if (ec)
        return path;
#endif
    struct stat named{};
    if (stat(real.c_str(), &named) == 0 && named.st_dev == opened.st_dev &&
        named.st_ino == opened.st_ino)
        return real;
#endif
    return path;
}
void note_raw_filters(const std::vector<std::filesystem::path>& raw_filters,
                      const std::filesystem::path& filter, RawEncoding encoding, int sample_rate,
                      bool chosen, bool from_pipe) {
    for (const auto& raw_filter : raw_filters) {
        std::error_code ec;
        auto shown = std::filesystem::relative(
            raw_filter,
            filter.parent_path().empty() ? std::filesystem::path(".") : filter.parent_path(), ec);
        // A configuration from a pipe names raw filters by full path.
        if (ec || shown.empty() || from_pipe)
            shown = raw_filter;
        std::cerr << "convolver: raw filter '" << detail::utf8_generic_string(shown)
                  << "' read as mono " << raw_encoding_name(encoding) << " at " << sample_rate
                  << " Hz"
                  << (chosen ? "" : " (choose another sample type with --raw-filter-format)")
                  << '\n';
    }
}
} // namespace convolver::cli
