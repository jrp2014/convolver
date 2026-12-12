// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "immortal.hpp"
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
    // ROBUST-21: the lock is never destroyed; the setups are freed at exit
    // or unload, so a library loaded many times does not leak them.
    static Immortal<std::mutex> mutex;
    static std::array<decltype(build(length)), max_cached_log2 + 1> entries;
    std::lock_guard lock(mutex.get());
    auto& slot = entries[std::bit_width(length) - 1];
    if (!slot)
        slot = build(length);
    return slot;
}
} // namespace convolver::detail
