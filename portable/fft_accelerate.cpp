// SPDX-License-Identifier: GPL-2.0-or-later
#include "convolver/engine.hpp"
#include "fft.hpp"
#include "fft_setup_cache.hpp"
#include <Accelerate/Accelerate.h>
#include <algorithm>
#include <bit>
#include <cstddef>
#include <memory>
#include <stdexcept>

namespace convolver {
const char* fft_backend_name() noexcept {
    return "Accelerate";
}
const char* fft_backend_version() noexcept {
    return "vDSP (system framework)";
}
namespace detail {
namespace {
struct SetupDestroy {
    void operator()(FFTSetup setup) const noexcept {
        if (setup)
            vDSP_destroy_fftsetup(setup);
    }
};
using SharedSetup = std::shared_ptr<std::remove_pointer_t<FFTSetup>>;

SharedSetup make_setup(std::size_t length) {
    FFTSetup raw = vDSP_create_fftsetup(std::bit_width(length) - 1, kFFTRadix2);
    if (!raw)
        throw std::runtime_error("Accelerate FFT setup creation failed");
    return SharedSetup(raw, SetupDestroy{});
}

// Offset of `imag` inside `work` so both `real` and `imag` stay 64-byte
// aligned even for small test lengths (n < 32).
std::size_t imag_offset(std::size_t half) noexcept {
    return std::max<std::size_t>(half, 16);
}
std::size_t work_floats(std::size_t n) noexcept {
    if (!n)
        return 0;
    const auto half = n / 2;
    return imag_offset(half) + half;
}
} // namespace
std::size_t fft_storage(std::size_t n) noexcept {
    return n ? n + (n + 2) + work_floats(n) : 0;
}
FftScratch::FftScratch(std::size_t max_length)
    : max_length_(max_length), time_(max_length), spectrum_(max_length ? max_length + 2 : 0),
      work_(work_floats(max_length)) {}

struct RealFft::Impl {
    std::size_t n, half, imag_at;
    vDSP_Length log2;
    FftScratch owned;
    float* time = nullptr;
    float* spectrum = nullptr;
    float* real = nullptr;
    float* imag = nullptr;
    SharedSetup setup;
    explicit Impl(std::size_t length, FftOptions options, FftScratch* scratch)
        : n(length), half(n / 2), imag_at(imag_offset(half)), log2(std::bit_width(n) - 1) {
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
        real = active->work();
        imag = active->work() + imag_at;
        setup = shared_fft_setup<make_setup>(length);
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
    auto& s = *impl_;
    DSPSplitComplex z{s.real, s.imag};
    vDSP_ctoz(reinterpret_cast<const DSPComplex*>(s.time), 2, &z, 1, s.half);
    vDSP_fft_zrip(s.setup.get(), &z, 1, s.log2, FFT_FORWARD);
    // vDSP's real forward FFT returns 2*DFT; DC and Nyquist share slot zero.
    s.spectrum[0] = .5f * s.real[0];
    s.spectrum[1] = 0;
    for (std::size_t k = 1; k < s.half; ++k) {
        s.spectrum[2 * k] = .5f * s.real[k];
        s.spectrum[2 * k + 1] = .5f * s.imag[k];
    }
    s.spectrum[s.n] = .5f * s.imag[0];
    s.spectrum[s.n + 1] = 0;
}
void RealFft::inverse() noexcept {
    auto& s = *impl_;
    s.real[0] = s.spectrum[0];
    s.imag[0] = s.spectrum[s.n];
    for (std::size_t k = 1; k < s.half; ++k) {
        s.real[k] = s.spectrum[2 * k];
        s.imag[k] = s.spectrum[2 * k + 1];
    }
    DSPSplitComplex z{s.real, s.imag};
    vDSP_fft_zrip(s.setup.get(), &z, 1, s.log2, FFT_INVERSE);
    // The inverse is N*IDFT, matching FFTW; Engine normalizes IRs by 1/N.
    vDSP_ztoc(&z, 1, reinterpret_cast<DSPComplex*>(s.time), 2, s.half);
}
// PERF-8: vDSP transforms in split form, so the engine's split spectrum is
// read and written straight from the aligned work halves, with the same
// arithmetic as forward() then kernels' deinterleave (each value halved,
// then scaled), and as interleaving into sum() then inverse().
void RealFft::forward_split(float* to, float scale) noexcept {
    auto& s = *impl_;
    DSPSplitComplex z{s.real, s.imag};
    vDSP_ctoz(reinterpret_cast<const DSPComplex*>(s.time), 2, &z, 1, s.half);
    vDSP_fft_zrip(s.setup.get(), &z, 1, s.log2, FFT_FORWARD);
    const auto bins = s.half + 1;
    const float zero = 0;
    to[0] = (.5f * s.real[0]) * scale;
    to[bins] = zero * scale;
    for (std::size_t k = 1; k < s.half; ++k) {
        to[k] = (.5f * s.real[k]) * scale;
        to[bins + k] = (.5f * s.imag[k]) * scale;
    }
    to[s.half] = (.5f * s.imag[0]) * scale;
    to[bins + s.half] = zero * scale;
}
void RealFft::inverse_split(float* re, float* im) noexcept {
    auto& s = *impl_;
    s.real[0] = re[0];
    s.imag[0] = re[s.half];
    std::copy_n(re + 1, s.half - 1, s.real + 1);
    std::copy_n(im + 1, s.half - 1, s.imag + 1);
    DSPSplitComplex z{s.real, s.imag};
    vDSP_fft_zrip(s.setup.get(), &z, 1, s.log2, FFT_INVERSE);
    vDSP_ztoc(&z, 1, reinterpret_cast<DSPComplex*>(s.time), 2, s.half);
}
} // namespace detail
} // namespace convolver
