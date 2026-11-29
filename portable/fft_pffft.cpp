// SPDX-License-Identifier: GPL-2.0-or-later
// FFT backend using PFFFT's ordered real transforms (FFT-2): SSE on x86,
// NEON on 64-bit ARM, portable scalar code elsewhere. PFFFT's SIMD real
// transform takes lengths of at least 32 points; shorter ones, which only
// the tests' tiny partition layouts ask for, use the built-in Ooura transform.
#include "fft.hpp"
#include "convolver/engine.hpp"
#include "fft_ooura_transform.hpp"
#include "third_party/pffft/include/pffft/pffft.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cstdio>
#include <memory>
#include <mutex>
#include <new>
#include <optional>
#include <stdexcept>

namespace convolver {
const char* fft_backend_name() noexcept {
    return "PFFFT";
}
const char* fft_backend_version() noexcept {
    // The vendored release (portable/third_party/pffft/README.md) and the
    // instructions it was compiled for: SSE1, NEON or scalar.
    static const auto text = [] {
        std::array<char, 64> buffer{};
        std::snprintf(buffer.data(), buffer.size(), "1.3.1, %s", pffft_simd_arch());
        return buffer;
    }();
    return text.data();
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
struct SetupFree {
    void operator()(PFFFT_Setup* p) const noexcept {
        if (p)
            pffft_destroy_setup(p);
    }
};
using SharedSetup = std::shared_ptr<PFFFT_Setup>;

bool pffft_takes(std::size_t n) noexcept {
    return n >= static_cast<std::size_t>(pffft_min_fft_size(PFFFT_REAL)) &&
           pffft_is_valid_size(static_cast<int>(n), PFFFT_REAL) != 0;
}

SharedSetup make_setup(std::size_t length) {
    PFFFT_Setup* raw = pffft_new_setup(static_cast<int>(length), PFFFT_REAL);
    if (!raw)
        throw std::bad_alloc();
    return SharedSetup(raw, SetupFree{});
}

// PERF-43: PFFFT_Setup contains only read-only twiddle data and is thread-safe
// to share across engines (pffft.h).
SharedSetup shared_setup(std::size_t length) {
    constexpr std::size_t max_cached_log2 = 20;
    if (!std::has_single_bit(length))
        return make_setup(length);
    const auto log2 = static_cast<std::size_t>(std::bit_width(length) - 1);
    if (log2 > max_cached_log2)
        return make_setup(length);
    struct Cache {
        std::mutex mutex;
        std::array<SharedSetup, max_cached_log2 + 1> entries;
    };
    static Cache cache;
    std::lock_guard lock(cache.mutex);
    auto& slot = cache.entries[log2];
    if (!slot)
        slot = make_setup(length);
    return slot;
}
} // namespace
void check_fft_options(const FftOptions& options) {
    if (options.planning != FftPlanning::estimate || options.wisdom_only ||
        options.time_limit_seconds != 0)
        throw std::invalid_argument("measured planning and wisdom require the FFTW backend");
}
std::size_t fft_storage(std::size_t n) noexcept {
    // time, shared spectrum (frequency/sum) and work; setup tables are shared (PERF-43).
    return n ? n + 2 * (n + 2) : 0;
}
FftScratch::FftScratch(std::size_t max_length)
    : max_length_(max_length), time_(max_length), spectrum_(max_length ? max_length + 2 : 0),
      work_(max_length ? max_length + 2 : 0) {}

struct RealFft::Impl {
    std::size_t n;
    FftScratch owned;
    float* time = nullptr;
    float* spectrum = nullptr;
    float* work = nullptr;
    SharedSetup setup;
    std::optional<OouraTransform> ooura; // Lengths PFFFT does not take.
    explicit Impl(std::size_t length, FftOptions options, FftScratch* scratch) : n(length) {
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
        work = active->work();
        if (pffft_takes(length))
            setup = shared_setup(length);
        else
            ooura.emplace(length, work);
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
    float* f = s.spectrum;
    if (!s.setup) {
        s.ooura->forward(s.time, f);
        return;
    }
    // PFFFT's ordered real spectrum: DC, Nyquist, then the real and
    // imaginary parts of bins 1 to n/2 - 1, unscaled, with the DFT's sign.
    pffft_transform_ordered(s.setup.get(), s.time, f, s.work, PFFFT_FORWARD);
    const float nyquist = f[1];
    f[1] = 0;
    f[s.n] = nyquist;
    f[s.n + 1] = 0;
}
void RealFft::inverse() noexcept {
    auto& s = *impl_;
    float* in = s.spectrum;
    if (!s.setup) {
        s.ooura->inverse(in, s.time);
        return;
    }
    // The ordered layout again: Nyquist's real part goes in slot 1, DC's
    // imaginary part, which is zero. sum() is the caller's scratch,
    // rewritten before every inverse. PFFFT's inverse returns n times the
    // signal, as RealFft's does.
    in[1] = in[s.n];
    pffft_transform_ordered(s.setup.get(), in, s.time, s.work, PFFFT_BACKWARD);
}
} // namespace detail
} // namespace convolver
