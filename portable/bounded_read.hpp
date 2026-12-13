// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cerrno>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>

namespace convolver::detail {
// std::filebuf can present a failed read as EOF (notably on libc++).
// Keep the system reason and check ferror even on a partial last chunk.
struct CloseInput {
    void operator()(std::FILE* file) const noexcept {
        std::fclose(file);
    }
};
using InputFile = std::unique_ptr<std::FILE, CloseInput>;
inline InputFile open_input_file(const std::filesystem::path& path, std::error_code& error) {
    error.clear();
#ifdef _WIN32
    std::FILE* file = nullptr;
    if (const auto code = _wfopen_s(&file, path.c_str(), L"rb"))
        error = {code, std::generic_category()};
#else
    auto* file = std::fopen(path.c_str(), "rb");
    if (!file)
        error = {errno, std::generic_category()};
#endif
    return InputFile(file);
}
inline std::error_code read_status(std::FILE* file) {
    const int code = errno;
    if (!std::ferror(file))
        return {};
    return code ? std::error_code(code, std::generic_category())
                : std::make_error_code(std::errc::io_error);
}
// Read at most limit + 1 bytes, so the caller can distinguish an oversized
// input from one exactly at its limit. The caller supplies its own read
// diagnostic. A configuration probe may stop as soon as a chunk proves binary.
// A checked prefix in text counts towards the same limit on the same stream.
inline std::string bounded_read(std::FILE* in, std::error_code& error, std::size_t limit,
                                std::size_t chunk = 64 * 1024,
                                bool (*stop)(std::string_view) = nullptr, bool grow = false,
                                std::string text = {}) {
    while (text.size() <= limit) {
        const auto start = text.size();
        const auto wanted = std::min(chunk, limit + 1 - start);
        text.resize(start + wanted);
        errno = 0;
        const auto count = std::fread(text.data() + start, 1, wanted, in);
        error = read_status(in);
        text.resize(start + count);
        if (error || count != wanted || (stop && stop(std::string_view(text).substr(start))))
            break;
        if (grow)
            chunk = text.size();
    }
    return text;
}
} // namespace convolver::detail
