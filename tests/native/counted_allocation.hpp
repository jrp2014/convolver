// SPDX-License-Identifier: GPL-2.0-or-later
// PERF-53: keep the number of measured bytes with the allocation, so the
// replacement delete can subtract them even when only some allocations count.
#pragma once
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
namespace convolver::test {
constexpr std::size_t allocation_prefix = 16; // Preserve operator new's alignment.
inline void* allocate_counted(std::size_t bytes, std::size_t counted) {
    if (bytes > std::numeric_limits<std::size_t>::max() - allocation_prefix)
        throw std::bad_alloc();
    auto* base = static_cast<unsigned char*>(std::malloc(bytes + allocation_prefix));
    if (!base)
        throw std::bad_alloc();
    std::memcpy(base, &counted, sizeof counted);
    return base + allocation_prefix;
}
inline std::size_t free_counted(void* pointer) noexcept {
    if (!pointer)
        return 0;
    auto* base = static_cast<unsigned char*>(pointer) - allocation_prefix;
    std::size_t counted;
    std::memcpy(&counted, base, sizeof counted);
    std::free(base);
    return counted;
}
} // namespace convolver::test
