// SPDX-License-Identifier: GPL-2.0-or-later
#include "convolver/engine.hpp"
#include "fft.hpp"
#include <Accelerate/Accelerate.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <memory>
#include <mutex>
#include <stdexcept>

namespace convolver {
const char* fft_backend_name() noexcept {
    return "Accelerate";
}
const char* fft_backend_version() noexcept {
    return "vDSP (system framework)";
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
namespace {
struct SetupDestroy {
    void operator()(FFTSetup setup) const noexcept {
        if (setup)
            vDSP_destroy_fftsetup(setup);
    }
};
using SharedSetup = std::shared_ptr<std::remove_pointer_t<FFTSetup>>;

SharedSetup make_setup(vDSP_Length log2) {
    FFTSetup raw = vDSP_create_fftsetup(log2, kFFTRadix2);
    if (!raw)
        throw std::runtime_error("Accelerate FFT setup creation failed");
    return SharedSetup(raw, SetupDestroy{});
}

// PERF-43: vDSP's FFTSetup is read-only once built; share one per size up to
// 2^20 across engines and threads.
SharedSetup shared_setup(vDSP_Length log2) {
    constexpr std::size_t max_cached_log2 = 20;
    if (log2 > max_cached_log2)
        return make_setup(log2);
    struct Cache {
        std::mutex mutex;
        std::array<SharedSetup, max_cached_log2 + 1> entries;
    };
    static Cache cache;
    std::lock_guard lock(cache.mutex);
    auto& slot = cache.entries[log2];
    if (!slot)
        slot = make_setup(log2);
    return slot;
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
void check_fft_options(const FftOptions& options) {
    if (options.planning != FftPlanning::estimate || options.wisdom_only ||
        options.time_limit_seconds != 0)
        throw std::invalid_argument("measured planning and wisdom require the FFTW backend");
}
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
        setup = shared_setup(log2);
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
} // namespace detail
} // namespace convolver
