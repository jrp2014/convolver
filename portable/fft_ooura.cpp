// SPDX-License-Identifier: GPL-2.0-or-later
// Dependency-free FFT backend using Ooura's split-radix real DFT.
#include "convolver/engine.hpp"
#include "fft.hpp"
#include "fft_ooura_transform.hpp"
#include <optional>
#include <stdexcept>

namespace convolver {
const char* fft_backend_name() noexcept {
    return "Ooura";
}
const char* fft_backend_version() noexcept {
    return "fftsg (built in)";
}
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
std::size_t fft_storage(std::size_t n) noexcept {
    // time, shared spectrum (frequency/sum) and work; tables are shared (PERF-43).
    return n ? 2 * n + (n + 2) : 0;
}
FftScratch::FftScratch(std::size_t max_length)
    : max_length_(max_length), time_(max_length), spectrum_(max_length ? max_length + 2 : 0),
      work_(max_length) {}

struct RealFft::Impl {
    FftScratch owned;
    float* time = nullptr;
    float* spectrum = nullptr;
    std::optional<OouraTransform> transform;
    explicit Impl(std::size_t length, FftOptions options, FftScratch* scratch) {
        check_fft_options(options);
        FftScratch* active = scratch;
        if (!active) {
            owned = FftScratch(length);
            active = &owned;
        }
        if (active->capacity() < length)
            throw std::invalid_argument("FFT scratch is smaller than transform length");
        time = active->time();
        spectrum = active->spectrum();
        transform.emplace(length, active->work());
    }
};
RealFft::RealFft(std::size_t n, FftOptions options, FftScratch* scratch)
    : impl_(std::make_unique<Impl>(n, options, scratch)) {}
RealFft::~RealFft() = default;
float* RealFft::time() noexcept {
    return impl_->time;
}
float* RealFft::frequency() noexcept {
    return impl_->spectrum;
}
float* RealFft::sum() noexcept {
    return impl_->spectrum;
}
void RealFft::forward() noexcept {
    impl_->transform->forward(impl_->time, impl_->spectrum);
}
void RealFft::inverse() noexcept {
    impl_->transform->inverse(impl_->spectrum, impl_->time);
}
} // namespace detail
} // namespace convolver
