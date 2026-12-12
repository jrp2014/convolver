// SPDX-License-Identifier: GPL-2.0-or-later
#include "figure_cache.hpp"
#include "denormals.hpp"
#include "immortal.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <mutex>
#include <random>

namespace convolver::detail {
namespace {
// A number chosen once per process for the keyed hash, so its collisions
// cannot be found ahead of time. std::random_device may throw (no entropy
// source); the clock and an address then stand in, which still differ from
// run to run.
std::uint64_t process_key() noexcept {
    static const std::uint64_t key = [] {
        std::uint64_t k = 0;
        try {
            std::random_device device;
            k = (static_cast<std::uint64_t>(device()) << 32) ^ device();
        } catch (...) {
        }
        static const int anchor = 0;
        k ^= static_cast<std::uint64_t>(
                 std::chrono::steady_clock::now().time_since_epoch().count()) ^
             std::bit_cast<std::uintptr_t>(&anchor);
        return k | 1; // Never zero.
    }();
    return key;
}
struct Entry {
    FilterKey key;
    FilterFigures figures;
    std::uint64_t used = 0; // When last found or stored; 0 for an empty slot.
};
struct Cache {
    std::mutex mutex;
    std::array<Entry, figure_cache_size> entries{};
    std::uint64_t clock = 0;
    FigureCacheCounts counts;
};
// ROBUST-21: never destroyed, as a filter may load on a host's thread while
// the process exits; it holds no memory of its own, so nothing leaks.
Cache& cache() noexcept {
    static Immortal<Cache> c;
    return c.get();
}
constexpr std::uint64_t fnv_prime = 1099511628211ULL;
constexpr std::uint64_t keyed_multiplier = 0x9E3779B97F4A7C15ULL;
// x * k modulo 2^64 from 32-bit halves: the low product needs one widening
// multiplication of the low halves, and the two cross products only their
// low 32 bits. PERF-61: a 32-bit build otherwise multiplies 64-bit numbers
// with a library call (MSVC's _allmul) or a longer sequence.
constexpr std::uint64_t times_by_halves(std::uint64_t x, std::uint64_t k) noexcept {
    const auto x_low = static_cast<std::uint32_t>(x), x_high = static_cast<std::uint32_t>(x >> 32);
    const auto k_low = static_cast<std::uint32_t>(k), k_high = static_cast<std::uint32_t>(k >> 32);
    const std::uint32_t cross = x_high * k_low + x_low * k_high;
    return static_cast<std::uint64_t>(x_low) * k_low + (static_cast<std::uint64_t>(cross) << 32);
}
// Checked in every build, so a 64-bit build checks what a 32-bit one uses.
static_assert(times_by_halves(~0ULL, fnv_prime) == ~0ULL * fnv_prime &&
              times_by_halves(14695981039346656037ULL, fnv_prime) ==
                  14695981039346656037ULL * fnv_prime &&
              times_by_halves(0x8000000080000001ULL, keyed_multiplier) ==
                  0x8000000080000001ULL * keyed_multiplier &&
              times_by_halves(~0ULL, keyed_multiplier) == ~0ULL * keyed_multiplier);
constexpr std::uint64_t times(std::uint64_t x, std::uint64_t k) noexcept {
    if constexpr (sizeof(void*) >= 8)
        return x * k;
    else
        return times_by_halves(x, k);
}
} // namespace

FilterKey filter_key(const Configuration& c, std::size_t* nonfinite_path) noexcept {
    // FNV-1a over 32-bit words (configuration_identity()), and beside it a
    // multiply-rotate hash seeded with the process key; one pass, the two
    // chains independent, so the second costs little beside the first.
    std::uint64_t fnv = 14695981039346656037ULL;
    const std::uint64_t seed = process_key();
    std::uint64_t keyed = seed;
    const auto add = [&](std::uint32_t word) {
        fnv ^= word;
        fnv = times(fnv, fnv_prime);
        keyed = times(std::rotl(keyed ^ (word + seed), 23), keyed_multiplier);
    };
    const auto add64 = [&](std::uint64_t value) {
        add(static_cast<std::uint32_t>(value));
        add(static_cast<std::uint32_t>(value >> 32));
    };
    const auto add_float = [&](float value) { add(std::bit_cast<std::uint32_t>(value)); };
    add64(static_cast<std::uint64_t>(static_cast<std::int64_t>(c.sample_rate)));
    add64(c.input_channels);
    add64(c.output_channels);
    add(c.channel_mask);
    for (const auto* delays : {&c.input_delays, &c.output_delays}) {
        add64(delays->size());
        for (const auto d : *delays)
            add64(static_cast<std::uint64_t>(d));
    }
    add64(c.paths.size());
    std::size_t first_nonfinite = c.paths.size();
    for (std::size_t index = 0; index < c.paths.size(); ++index) {
        const auto& path = c.paths[index];
        add64(path.impulse.size());
        // PERF-61: whether each tap is finite, from the bits being hashed,
        // so validation need not read them again.
        std::uint32_t nonfinite = 0;
        for (const auto sample : path.impulse) {
            add_float(sample);
            nonfinite |= static_cast<std::uint32_t>(!finite_sample(sample));
        }
        if (nonfinite && first_nonfinite == c.paths.size())
            first_nonfinite = index;
        for (const auto* routes : {&path.inputs, &path.outputs}) {
            add64(routes->size());
            for (const auto& route : *routes) {
                add64(route.channel);
                add_float(route.gain);
            }
        }
    }
    if (nonfinite_path)
        *nonfinite_path = first_nonfinite;
    keyed ^= keyed >> 31;
    keyed *= 0xBF58476D1CE4E5B9ULL;
    keyed ^= keyed >> 29;
    return {fnv, keyed};
}

std::optional<FilterFigures> cached_figures(const FilterKey& key) noexcept {
    auto& c = cache();
    try {
        const std::lock_guard lock(c.mutex);
        for (auto& e : c.entries)
            if (e.used && e.key == key) {
                e.used = ++c.clock;
                ++c.counts.found;
                return e.figures;
            }
        ++c.counts.missed;
    } catch (...) { // The lock failed: find the figures again.
    }
    return std::nullopt;
}

void cache_figures(const FilterKey& key, const FilterFigures& figures) noexcept {
    auto& c = cache();
    try {
        const std::lock_guard lock(c.mutex);
        Entry* slot = nullptr;
        for (auto& e : c.entries)
            if (e.used && e.key == key) {
                slot = &e;
                break;
            }
        // The same filter has the same figures, so one already cached stays.
        if (!slot) {
            slot = &c.entries.front();
            for (auto& e : c.entries)
                if (e.used < slot->used)
                    slot = &e;
            slot->key = key;
            slot->figures = figures;
        }
        slot->used = ++c.clock;
    } catch (...) { // The lock failed: nothing is kept, which costs only time.
    }
}

FigureCacheCounts figure_cache_counts() noexcept {
    auto& c = cache();
    try {
        const std::lock_guard lock(c.mutex);
        return c.counts;
    } catch (...) {
        return {};
    }
}

void clear_figure_cache() noexcept {
    auto& c = cache();
    try {
        const std::lock_guard lock(c.mutex);
        c.entries = {};
        c.clock = 0;
        c.counts = {};
    } catch (...) {
    }
}
} // namespace convolver::detail
