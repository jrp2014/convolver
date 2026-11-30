// SPDX-License-Identifier: GPL-2.0-or-later
// Planning options shared by Accelerate, Ooura and PFFFT.
#include "fft.hpp"
#include <stdexcept>

namespace convolver {
bool fft_supports_wisdom() noexcept {
    return false;
}
void import_fft_wisdom(std::string_view) {
    throw std::invalid_argument("wisdom requires the FFTW backend");
}
std::string export_fft_wisdom() {
    throw std::invalid_argument("wisdom requires the FFTW backend");
}
namespace detail {
void check_fft_options(const FftOptions& options) {
    if (options.planning != FftPlanning::estimate || options.wisdom_only ||
        options.time_limit_seconds != 0)
        throw std::invalid_argument("measured planning and wisdom require the FFTW backend");
}
} // namespace detail
} // namespace convolver
