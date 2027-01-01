// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-13: the one delay of a linear-phase filter (filter_delay()).
#include "attenuation.hpp"
#include "convolver/host.hpp"
#include "routed_kernels.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <vector>

namespace convolver {
namespace {
// How large the part of a response that does not mirror about its middle may
// be, against the whole, in energy: -40 dB. A 16-bit file with dither is at
// about -43 dB, a minimum-phase filter at -18 dB or more.
constexpr double largest_uneven_share = 1e-4;
// Pairs of taps middle_of() compares for all the routes of a filter before it
// tries only the likeliest few for each.
constexpr std::ptrdiff_t most_work = std::ptrdiff_t{1} << 27;
// The middle of taps in half samples, if they mirror about it: tap i is near
// tap middle - i, one past either end counting as zero. Of several such, as a
// low-pass has, the one about which they mirror best. before[i] is the energy
// of the taps before i, and before[n] that of all n; `likely` is a middle to
// try first, and `work` counts the pairs compared.
template <class Tap>
std::optional<std::ptrdiff_t> middle_of(const Tap& tap, const std::vector<double>& before,
                                        const std::optional<std::ptrdiff_t>& likely,
                                        std::ptrdiff_t& work) {
    const auto size = static_cast<std::ptrdiff_t>(before.size()) - 1;
    const double energy = before.back();
    // Where the middle can be. A response is an even part and an odd part with
    // at most largest_uneven_share of the energy, so the roots of the energies
    // up to tap t and from tap middle - t on, its mirror, differ by at most
    // twice the root of that share. So a few t leave no middle for most
    // reverbs and few for a linear phase, wherever quiet taps beside it are.
    const double apart = 2.01 * std::sqrt(largest_uneven_share);
    std::ptrdiff_t first = 0, last = 2 * (size - 1);
    // And where the energies from each such tap on would be equal.
    std::vector<std::ptrdiff_t> about;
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
        const auto rest = energy - before[static_cast<std::size_t>(t + 1)];
        about.push_back(t + (std::ranges::lower_bound(before, rest) - before.begin()));
    }
    // Only the taps from the first to the last that is not zero: many files are
    // padded.
    const auto low_end = std::ranges::upper_bound(before, 0.) - before.begin() - 1,
               high_end = std::ranges::lower_bound(before, energy) - before.begin() - 1;
    // Every pair of taps counts twice below, and so does the energy of an odd
    // part of half the difference: four times in all.
    double least = 4 * largest_uneven_share * energy;
    std::optional<std::ptrdiff_t> best;
    const auto try_middle = [&](std::ptrdiff_t middle) {
        if (middle < first || middle > last)
            return;
        // Those taps whose mirror is past an end: for the empty place too.
        const auto low = std::max(middle - high_end, low_end),
                   high = std::min(middle - low_end, high_end);
        if (low > high)
            return;
        double uneven = 2 * (before[static_cast<std::size_t>(low)] + energy -
                             before[static_cast<std::size_t>(high) + 1]);
        auto i = low;
        for (; 2 * i < middle && uneven <= least; ++i) {
            const double difference =
                static_cast<double>(tap(static_cast<std::size_t>(i))) -
                static_cast<double>(tap(static_cast<std::size_t>(middle - i)));
            uneven += 2 * difference * difference;
        }
        work += i - low;
        if (uneven < least || (!best && uneven <= least)) {
            least = uneven;
            best = middle;
        }
    };
    // From the likeliest outwards, after the one found for the route before,
    // which is most often the same. That is soonest the best, and the others
    // are given up at the first taps that differ more. most_work ends the
    // search in a long response that hardly changes from one tap to the next,
    // but not before the first few, so that no route goes without.
    std::ranges::sort(about);
    const auto from = std::clamp(about[about.size() / 2], first, std::max(first, last));
    if (likely)
        try_middle(*likely);
    for (std::ptrdiff_t n = 0;
         n <= 2 * (last - first) + 1 && (!best || least > 0) && (n < 3 || work < most_work); ++n)
        try_middle(n % 2 != 0 ? from + (n + 1) / 2 : from - n / 2);
    return best;
}
} // namespace

FilterDelay filter_delay(const Configuration& c) {
    using Kind = FilterDelay::Kind;
    struct Feed {
        std::size_t output;
        double energy;
        std::optional<std::size_t> middle; // In half samples, delays included.
    };
    std::vector<Feed> routes;
    std::vector<double> heard(c.output_channels); // Each output's energy.
    FilterDelay found;
    double loudest = 0;
    std::ptrdiff_t work = 0;
    std::optional<std::ptrdiff_t> likely;
    std::vector<double> before;
    detail::visit_kernels(c, [&](std::size_t o, std::size_t i, std::size_t n, const auto& tap) {
        double energy = 0, largest = 0;
        before.assign(1, 0);
        before.reserve(n + 1);
        std::size_t at = 0;
        for (std::size_t t = 0; t < n; ++t) {
            const double size = std::abs(tap(t)), power = size * size;
            energy += power;
            before.push_back(energy);
            if (size > largest) {
                largest = size;
                at = t;
            }
        }
        if (energy == 0)
            return;
        const auto late = (c.input_delays.empty() ? 0 : c.input_delays[i]) +
                          (c.output_delays.empty() ? 0 : c.output_delays[o]);
        if (largest > loudest) {
            loudest = largest;
            found.loudest = late + at;
        }
        heard[o] += energy;
        Feed route{o, energy, std::nullopt};
        if (const auto middle = middle_of(tap, before, likely, work)) {
            likely = middle;
            route.middle = 2 * late + static_cast<std::size_t>(*middle);
        }
        routes.push_back(route);
    });
    // A route too quiet to be a feed (own_input_share), such as the dither in
    // an unused cell of a crossover's matrix, does not count.
    std::erase_if(routes, [&](const Feed& r) {
        return r.energy <= detail::own_input_share * heard[r.output];
    });
    if (routes.empty()) {
        found.kind = Kind::silent;
        return found;
    }
    if (std::ranges::any_of(routes, [](const Feed& r) { return !r.middle; })) {
        found.kind = Kind::uneven;
        return found;
    }
    const auto middle = *routes.front().middle;
    if (std::ranges::any_of(routes, [&](const Feed& r) { return *r.middle != middle; })) {
        found.kind = Kind::routes_differ;
        return found;
    }
    if (static_cast<double>(middle) / 2 > max_slot_delay_ms * c.sample_rate / 1000) {
        found.kind = Kind::too_long;
        return found;
    }
    found.kind = Kind::shared;
    found.frames = middle / 2;
    return found;
}
} // namespace convolver
