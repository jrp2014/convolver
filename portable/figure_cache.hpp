// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// PERF-47: the figures HostFilter finds for each accepted filter, kept for the
// whole process, so a filter accepted again finds them at once: Audacity's
// fresh plug-in pair at every Play, a second instance of the same filter, a
// project reopened: the peak and noise gain, the gain figures, the tail and
// whether it plays silence, which read every tap of a long filter more than
// once. The figures depend on the filter alone, so a cached figure is the
// one finding it again gives, bit for bit, in every usual case; a thread
// whose flush-to-zero mode differs for subnormal sums could differ by float
// rounding, as finding them twice could before. Control side only: the audio
// thread never reaches it. Private to Convolver::host.
#include "convolver/host.hpp"
#include <cstddef>
#include <cstdint>
#include <optional>

namespace convolver::detail {
// Which filter a set of figures belongs to: configuration_identity() and a
// second hash of the same values, keyed by a number chosen at random once per
// process. The identity alone is FNV-1a, whose collisions can be made on
// purpose; the keyed hash makes a file made to take another's figures
// impractical, as its key cannot be known ahead of time. It is not a
// cryptographic hash. Unlike HostFilter's same-filter test (PLUG-38), which
// compares every value, the cache keeps no copy of the filter to compare.
struct FilterKey {
    std::uint64_t identity = 0, keyed = 0;
    bool operator==(const FilterKey&) const = default;
};
// Both hashes in one pass over the filter; `identity` equals
// configuration_identity(c). PERF-61: `nonfinite_path`, when given, is set
// to the first path holding a nonfinite tap, or c.paths.size() for none, for
// detail::configuration_size(), which then reads no taps.
FilterKey filter_key(const Configuration& c, std::size_t* nonfinite_path = nullptr) noexcept;

struct FilterFigures {
    double peak = 0;         // Clip-safe bound for this routing
    std::size_t tail = 0;    // configuration_size
    std::uint64_t bytes = 0; // The same.
    bool silent = false;     // plays_silence
    bool dry = false;        // own_dry
    FilterGains gains;       // filter_gains()
    FilterDelay delay;       // filter_delay()
};
// The figures cached for `key`, if any. Does not throw.
std::optional<FilterFigures> cached_figures(const FilterKey& key) noexcept;
// Keeps `figures` for `key`. The cache holds the last few filters (figure_cache_size); a new one
// replaces the one used longest ago. Allocates nothing and does not throw.
void cache_figures(const FilterKey& key, const FilterFigures& figures) noexcept;
// PERF-54: 64, from 8, so that a host that makes fresh instances at every
// Play (Audacity) finds the figures of a project with more than eight
// different filters; each entry holds only a few figures.
inline constexpr std::size_t figure_cache_size = 64;

// Tests only: lookups that found figures and that did not since the last
// clear; clear_figure_cache() empties the cache and zeroes both.
struct FigureCacheCounts {
    std::uint64_t found = 0, missed = 0;
};
FigureCacheCounts figure_cache_counts() noexcept;
void clear_figure_cache() noexcept;
} // namespace convolver::detail
