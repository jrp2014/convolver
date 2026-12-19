// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "convolver/engine.hpp"
#include <optional>

namespace convolver {
// K-weighted pink noise, relative to the same signal on one channel.
// A silent path through the whole matrix has no level to match.
std::optional<double> pink_level_db(const Configuration&);

struct ComparisonFilter {
    const Configuration& filter; // Needed only through construction of the bank.
    double gain_db = 0;          // Gain already chosen by the host, before matching.
};

// Private wet-only processor. Prepare once off-thread. select() and process()
// run on the same audio thread. The caller splits a block at a selection.
class PreparedComparison {
  public:
    explicit PreparedComparison(std::span<const ComparisonFilter> filters, bool match = false);
    std::optional<double> offset_db(std::size_t slot) const;
    bool select(std::size_t slot) noexcept;
    // Interleaved as for Engine. Short buffers, overlap or nonfinite input
    // return false without writing output or advancing either engine.
    bool process(std::span<const float> in, std::span<float> out, std::size_t frames) noexcept;

  private:
    struct Slot {
        Engine engine;
        std::optional<double> offset;
        double gain;
    };
    std::vector<Slot> slots_;
    std::vector<float> scratch_;
    std::size_t active_ = 0, next_ = 0, requested_ = 0, position_ = 0;
    std::size_t fade_frames_ = 0, warm_remaining_ = 0;
};
} // namespace convolver
