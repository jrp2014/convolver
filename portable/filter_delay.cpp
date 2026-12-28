// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-13: the one delay of a linear-phase filter (filter_delay()).
#include "attenuation.hpp"
#include "convolver/host.hpp"
#include "routed_kernels.hpp"
#include <algorithm>
#include <array>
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
// The middle of `n` taps in half samples, if they mirror about it: tap i is
// near tap middle - i, one past either end counting as zero. `energy` is their
// sum of squares, `centroid` the taps' middle by energy, and `loudest` the
// largest one, near one of which the middle is.
template <class Tap>
std::optional<std::ptrdiff_t> middle_of(std::size_t n, const Tap& tap, double energy,
                                        double centroid, std::size_t loudest) {
    const auto near = static_cast<std::ptrdiff_t>(std::llround(2 * centroid));
    const std::array candidates{near, near - 1, near + 1, static_cast<std::ptrdiff_t>(2 * loudest)};
    const auto size = static_cast<std::ptrdiff_t>(n);
    // Each pair counts twice below, and so does the energy of an odd part of
    // half the difference: four times in all.
    const double most = 4 * largest_uneven_share * energy;
    for (const auto middle : candidates) {
        double uneven = 0;
        for (std::ptrdiff_t i = 0; i < size && uneven <= most; ++i) {
            const auto mirror = middle - i;
            const double own = tap(static_cast<std::size_t>(i));
            if (mirror < 0 || mirror >= size) {
                uneven += 2 * own * own; // For the empty place too.
                continue;
            }
            const double difference = own - tap(static_cast<std::size_t>(mirror));
            uneven += difference * difference;
        }
        if (uneven <= most)
            return middle;
    }
    return std::nullopt;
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
    detail::visit_kernels(c, [&](std::size_t o, std::size_t i, std::size_t n, const auto& tap) {
        double energy = 0, moment = 0, largest = 0;
        std::size_t at = 0;
        for (std::size_t t = 0; t < n; ++t) {
            const double size = std::abs(tap(t)), power = size * size;
            energy += power;
            moment += power * static_cast<double>(t);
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
        if (const auto middle = middle_of(n, tap, energy, moment / energy, at))
            route.middle = 2 * late + static_cast<std::size_t>(*middle);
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
