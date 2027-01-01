// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-13: the one delay of a linear-phase filter (filter_delay()).
#include "attenuation.hpp"
#include "convolver/host.hpp"
#include "double_transform.hpp"
#include "routed_kernels.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <vector>

namespace convolver {
namespace {
// How large the part of a response that does not mirror about its middle may
// be, against the whole, in energy: -40 dB. A 16-bit file with dither is at
// about -43 dB, a minimum-phase filter at -18 dB or more.
constexpr double largest_uneven_share = 1e-4;
// Shares this close are equal. Rounding, and so how the same filter is written,
// changes them by less (at most 3e-16 was seen), and half a sample by more
// even in the slowest responses of 2 s.
constexpr double same_share = 1e-14;
constexpr double no_middle = std::numeric_limits<double>::infinity();
// About which middles, in half samples, a response mirrors, and how well: the
// share of its energy that does not mirror about `first` + i, or no_middle if
// that is more than largest_uneven_share.
struct Middles {
    std::ptrdiff_t first = 0;
    std::vector<double> uneven;
};
// Tap i is near tap middle - i, one past either end counting as zero.
// Measure every possible middle (ROBUST-75). before[i] holds the energy
// of the taps before i. Its first element stays zero between routes.
template <class Tap>
Middles middles_of(const Tap& tap, std::size_t n, std::vector<double>& before) {
    before.resize(n + 1);
    double energy = 0;
    for (std::size_t t = 0; t < n; ++t) {
        const double v = tap(t);
        energy += v * v;
        before[t + 1] = energy;
    }
    const auto size = static_cast<std::ptrdiff_t>(n);
    // Where the middle can be. A response is an even part and an odd part with
    // at most largest_uneven_share of the energy, so the roots of the energies
    // up to tap t and from tap middle - t on, its mirror, differ by at most
    // twice the root of that share. So a few t leave no middle for most
    // reverbs and few for a linear phase, wherever quiet taps beside it are.
    const double apart = 2.01 * std::sqrt(largest_uneven_share);
    std::ptrdiff_t first = 0, last = 2 * (size - 1);
    const auto narrow = [&](std::ptrdiff_t t) { // -1 for before the first tap.
        const double root = std::sqrt(before[static_cast<std::size_t>(t + 1)] / energy);
        const double least = energy * (1 - std::pow(root - apart, 2)),
                     most = energy * (1 - std::pow(root + apart, 2));
        if (root > apart)
            last =
                std::min(last, t + (std::ranges::upper_bound(before, least) - before.begin()) - 1);
        if (most > 0)
            first = std::max(first, t + (std::ranges::lower_bound(before, most) - before.begin()));
    };
    constexpr int parts = 16;
    for (int part = 1; part < parts && first <= last; ++part) {
        // The tap with which that part of the energy is reached, and the one
        // before it: a single tap may hold most of it.
        const auto t = std::max<std::ptrdiff_t>(
            std::ranges::lower_bound(before, energy * part / parts) - before.begin() - 1, 0);
        narrow(t);
        narrow(t - 1);
    }
    if (first > last)
        return {};
    // What does not mirror about a middle is half of what the products of the
    // taps with their mirrors leave of the energy. Those sums, for all the
    // middles, are a convolution of the taps with themselves, a block of them
    // at a time.
    const auto count = static_cast<std::size_t>(last - first) + 1;
    const auto points =
        std::bit_ceil(std::max<std::size_t>(std::min(4 * count, count + before.size()), 1024));
    const auto block = static_cast<std::ptrdiff_t>(points - count + 1);
    detail::Transform transform(points);
    std::vector<detail::Complex> data(points), sum(points);
    for (std::ptrdiff_t from = 0; from < size; from += block) {
        // Tap from + i is the real part of i, and tap first - from - block + 1 + i
        // the other: their products for the middle first + m come to
        // block - 1 + m.
        const auto start = first - from - block + 1;
        const auto low = std::max<std::ptrdiff_t>(start, 0),
                   high = std::min(start + static_cast<std::ptrdiff_t>(points), size);
        if (low >= high)
            continue;
        std::ranges::fill(data, detail::Complex{});
        for (auto i = from; i < std::min(size, from + block); ++i)
            data[static_cast<std::size_t>(i - from)].real(
                static_cast<double>(tap(static_cast<std::size_t>(i))));
        for (auto i = low; i < high; ++i)
            data[static_cast<std::size_t>(i - start)].imag(
                static_cast<double>(tap(static_cast<std::size_t>(i))));
        transform.forward(data);
        // The square of the sum of both is z * z, and its imaginary part twice
        // their product.
        for (std::size_t k = 0; k < points; ++k) {
            const double a = data[k].real(), b = data[k].imag();
            sum[k] += detail::Complex{a * a - b * b, 2 * a * b};
        }
    }
    transform.inverse(sum);
    Middles found{first, std::vector<double>(count)};
    for (std::size_t m = 0; m < count; ++m) {
        const double mirrored =
            sum[static_cast<std::size_t>(block) - 1 + m].imag() / (2 * static_cast<double>(points));
        const double share = (1 - mirrored / energy) / 2;
        found.uneven[m] = share <= largest_uneven_share ? share : no_middle;
    }
    return found;
}
bool any(const Middles& m) {
    return std::ranges::any_of(m.uneven, [](double share) { return share != no_middle; });
}
// Leaves in `all` the middles that are also in `other`, each with the larger
// share of the two.
void keep_common(Middles& all, const Middles& other) {
    const auto end = [](const Middles& m) {
        return m.first + static_cast<std::ptrdiff_t>(m.uneven.size());
    };
    const auto from = std::max(all.first, other.first), to = std::min(end(all), end(other));
    Middles common{from, {}};
    for (auto m = from; m < to; ++m)
        common.uneven.push_back(std::max(all.uneven[static_cast<std::size_t>(m - all.first)],
                                         other.uneven[static_cast<std::size_t>(m - other.first)]));
    all = std::move(common);
}
} // namespace

// ROBUST-75: one middle for all the routes that count, and not the best of each
// compared, as a response that changes slowly mirrors about several nearly as
// well. So neither the order of the routes or channels nor how the same filter
// is written decides it, and a route that does not count changes nothing.
FilterDelay filter_delay(const Configuration& c) {
    using Kind = FilterDelay::Kind;
    const auto delay_of = [&](std::size_t o, std::size_t i) {
        return (c.input_delays.empty() ? 0 : c.input_delays[i]) +
               (c.output_delays.empty() ? 0 : c.output_delays[o]);
    };
    const detail::Routing routes(c);
    detail::OutputFeeds feeds;
    std::vector<double> kernel, before; // Reused across routes.
    FilterDelay found;
    double loudest = 0;
    std::optional<Middles> all;
    bool uneven = false;
    for (std::size_t o = 0; o < c.output_channels; ++o) {
        feeds.clear();
        for (std::size_t i = 0; i < c.input_channels; ++i) {
            if (!routes.connects(o, i))
                continue;
            detail::visit_kernel(c, o, i, kernel, [&](std::size_t n, const auto& tap) {
                double energy = 0, largest = 0;
                std::size_t at = 0;
                for (std::size_t t = 0; t < n; ++t) {
                    const double size = std::abs(tap(t));
                    energy += size * size;
                    if (size > largest) {
                        largest = size;
                        at = t;
                    }
                }
                feeds.add(i, energy);
                const auto when = delay_of(o, i) + at;
                if (largest > loudest ||
                    (largest == loudest && largest > 0 && when < found.loudest)) {
                    loudest = largest;
                    found.loudest = when;
                }
            });
        }
        for (const auto& feed : feeds.significant()) {
            if (uneven)
                break;
            detail::visit_kernel(c, o, feed.input, kernel, [&](std::size_t n, const auto& tap) {
                auto own = middles_of(tap, n, before);
                if (!any(own)) {
                    uneven = true;
                    return;
                }
                own.first += 2 * static_cast<std::ptrdiff_t>(delay_of(o, feed.input));
                if (all)
                    keep_common(*all, own);
                else
                    all = std::move(own);
            });
        }
    }
    if (uneven) {
        found.kind = Kind::uneven;
        return found;
    }
    if (!all) {
        found.kind = Kind::silent;
        return found;
    }
    if (!any(*all)) {
        found.kind = Kind::routes_differ;
        return found;
    }
    // The one about which the route that mirrors worst mirrors best, and the
    // earliest of several as good.
    const double least = std::ranges::min(all->uneven);
    const auto best = std::ranges::find_if(
        all->uneven, [&](double share) { return share <= least + same_share; });
    const auto middle = static_cast<std::size_t>(all->first + (best - all->uneven.begin()));
    if (static_cast<double>(middle) / 2 > max_slot_delay_ms * c.sample_rate / 1000) {
        found.kind = Kind::too_long;
        return found;
    }
    found.kind = Kind::shared;
    found.frames = middle / 2;
    return found;
}
} // namespace convolver
