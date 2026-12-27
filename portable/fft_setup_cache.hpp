// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "immortal.hpp"
#include <array>
#include <bit>
#include <cstddef>
#include <mutex>

namespace convolver::detail {
template <class Setup> struct FftSetupCache {
    static constexpr std::size_t max_log2 = 20;
    std::mutex mutex;
    std::array<Setup, max_log2 + 1> entries;
    // Drops the cached setups at exit or unload, where a static cache's
    // destructor would run, so a library loaded many times leaks none. A
    // transform keeps its own setup, and one prepared later (a host's
    // thread, or a later exit handler) builds its setup again. Never waits:
    // at exit Windows has ended the other threads, one perhaps holding the lock.
    struct Closer {
        FftSetupCache& cache;
        ~Closer() {
            const std::unique_lock lock(cache.mutex, std::try_to_lock);
            if (lock.owns_lock())
                cache.entries = {};
        }
    };
};
// PERF-43: one immutable setup per power of two up to 2^20, per factory.
// Other lengths get a private setup. Called during preparation only.
// VST3-41: the cache itself is never destroyed (immortal.hpp).
template <auto build> auto shared_fft_setup(std::size_t length) {
    using Cache = FftSetupCache<decltype(build(length))>;
    if (!std::has_single_bit(length) || length > (std::size_t{1} << Cache::max_log2))
        return build(length);
    static Immortal<Cache> storage;
    auto& cache = storage.get();
    static const typename Cache::Closer closer{cache};
    std::lock_guard lock(cache.mutex);
    auto& slot = cache.entries[static_cast<std::size_t>(std::bit_width(length)) - 1];
    if (!slot)
        slot = build(length);
    return slot;
}
} // namespace convolver::detail
