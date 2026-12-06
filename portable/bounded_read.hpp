// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <algorithm>
#include <cstddef>
#include <istream>
#include <string>
#include <string_view>

namespace convolver::detail {
// Read at most limit + 1 bytes, so the caller can distinguish an oversized
// input from one exactly at its limit. The caller supplies its own badbit
// diagnostic. A configuration probe may stop as soon as a chunk proves binary.
inline std::string bounded_read(std::istream& in, std::size_t limit, std::size_t chunk = 64 * 1024,
                                bool (*stop)(std::string_view) = nullptr, bool grow = false) {
    std::string text;
    while (text.size() <= limit) {
        const auto start = text.size();
        const auto wanted = std::min(chunk, limit + 1 - start);
        text.resize(start + wanted);
        in.read(text.data() + start, static_cast<std::streamsize>(wanted));
        text.resize(start + static_cast<std::size_t>(in.gcount()));
        if (!in || (stop && stop(std::string_view(text).substr(start))))
            break;
        if (grow)
            chunk = text.size();
    }
    return text;
}
} // namespace convolver::detail
