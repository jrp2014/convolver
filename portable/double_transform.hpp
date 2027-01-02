// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// The transform for what is measured of a filter off the audio thread.
// Private to the host library and convolver_analysis.
#include "third_party/ooura/fftsg_double.hpp"
#include <complex>
#include <cstddef>
#include <span>
#include <vector>

namespace convolver::detail {
using Complex = std::complex<double>;
// In double precision, whatever transform the engine uses.
class Transform {
  public:
    explicit Transform(std::size_t points) : table_(points / 2 + 1) {
        for (std::size_t n = 1; n < points; n *= 4)
            order_.resize(order_.size() * 2);
    }
    void forward(std::span<Complex> a) {
        run(a, -1);
    }
    void inverse(std::span<Complex> a) {
        run(a, 1);
    } // Not scaled.

  private:
    void run(std::span<Complex> a, int sign) {
        // std::complex is laid out as two doubles.
        detail::ooura_double::cdft(static_cast<int>(2 * a.size()), sign,
                                   reinterpret_cast<double*>(a.data()), order_.data(),
                                   table_.data());
    }
    std::vector<int> order_ = std::vector<int>(4);
    std::vector<double> table_;
};
} // namespace convolver::detail
