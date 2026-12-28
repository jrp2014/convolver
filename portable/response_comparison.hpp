// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// EDGE-4 with EDGE-2: how two filters differ at one speaker, in figures and
// plain words, for the window's Response workspace (response_view.cpp).
// Control thread only.
#include "response.hpp"
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace convolver::view {

// The two, always in the same order, so that a switch between them changes
// neither the words nor the sign of a difference: `name` is what the words
// are about ("Now"), `against` what it is measured from ("Before").
struct ComparedNames {
    std::string name, against;
};

// How much louder the first is than the second in each frequency cell.
struct LevelDifference {
    // In dB; NaN where neither has a level to compare: both are silent, or
    // more than 40 dB below the highest level of the two.
    std::vector<double> db;
    // The cell where it matters most: levels more than 20 dB below the
    // highest count as 20 dB below, so the foot of a crossover's slope, where
    // little is heard, never outweighs a change where the speaker plays.
    // Empty when the two are equal, or have no level to compare.
    std::optional<std::size_t> largest;
    // How far apart they are there, counted so: what the plot makes room for.
    double weight = 0;
};
// From each one's level in each of `cells`, by cell; both vectors as long.
LevelDifference level_difference(const std::vector<double>& level,
                                 const std::vector<double>& against,
                                 const std::vector<std::size_t>& cells);

// "Now is 1.8 dB louder than Before at 63 Hz, and within 0.3 dB of it above
// 200 Hz."
std::string level_words(const ComparedNames&, const LevelDifference&,
                        const std::vector<double>& centres_hz,
                        const std::vector<std::size_t>& cells);
// "Now arrives 0.21 ms later than Before."
std::string arrival_words(const ComparedNames&, const PairResponse& of, const PairResponse& against,
                          int sample_rate);
// "Now delays 50 Hz by 3.1 ms more than Before, their arrivals apart."
std::string group_delay_words(const ComparedNames&, const PairResponse& of,
                              const PairResponse& against, const std::vector<double>& centres_hz,
                              const std::vector<std::size_t>& cells, int sample_rate);

// Whether two pairs sound different by their routes: the response itself, a
// route's gain or the delay.
bool routed_differently(const PairResponse&, const PairResponse&);
} // namespace convolver::view
