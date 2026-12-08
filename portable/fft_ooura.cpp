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
namespace detail {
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
void RealFft::forward_split(float* to, float scale) noexcept {
    impl_->transform->forward_split(impl_->time, to, scale);
}
void RealFft::inverse_split(float* re, float* im) noexcept {
    impl_->transform->inverse_split(re, im, impl_->time);
}
} // namespace detail
} // namespace convolver
