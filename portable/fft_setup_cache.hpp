// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <array>
#include <bit>
#include <cstddef>
#include <mutex>

namespace convolver::detail {
// PERF-43: one immutable setup per power of two up to 2^20, per factory.
// Other lengths get a private setup. Called during preparation only.
template <auto build> auto shared_fft_setup(std::size_t length) {
    constexpr std::size_t max_cached_log2 = 20;
    if (!std::has_single_bit(length) || length > (std::size_t{1} << max_cached_log2))
        return build(length);
    static std::mutex mutex;
    static std::array<decltype(build(length)), max_cached_log2 + 1> entries;
    std::lock_guard lock(mutex);
    auto& slot = entries[static_cast<std::size_t>(std::bit_width(length)) - 1];
    if (!slot)
        slot = build(length);
    return slot;
}
} // namespace convolver::detail
