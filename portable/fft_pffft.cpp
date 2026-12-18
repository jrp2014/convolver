// SPDX-License-Identifier: GPL-2.0-or-later
// FFT backend using PFFFT's real transforms (FFT-2): SSE on x86,
// NEON on 64-bit ARM, portable scalar code elsewhere. PFFFT's SIMD real
// transform takes lengths of at least 32 points; shorter ones, which only
// the tests' tiny partition layouts ask for, use the built-in Ooura transform.
#include "fft.hpp"
#include "convolver/engine.hpp"
#include "fft_ooura_transform.hpp"
#include "fft_setup_cache.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <memory>
#include <new>
#include <optional>
#include <pffft/pffft.h>
#include <stdexcept>

namespace convolver {
const char* fft_backend_name() noexcept {
    return "PFFFT";
}
const char* fft_backend_version() noexcept {
    // The resolved upstream release and the
    // instructions it was compiled for: SSE1, NEON or scalar.
    static const auto text = [] {
        std::array<char, 64> buffer{};
        std::snprintf(buffer.data(), buffer.size(), CONVOLVER_PFFFT_VERSION ", %s",
                      pffft_simd_arch());
        return buffer;
    }();
    return text.data();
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

} // namespace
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
    bool four_wide = false;
    std::optional<OouraTransform> ooura; // Lengths PFFFT does not take.
    void inverse_to(float* output) noexcept;
    explicit Impl(std::size_t length, FftOptions options, FftScratch* scratch) : n(length) {
        check_fft_options(options);
        auto& active = scratch_for(length, scratch, owned);
        time = active.time();
        spectrum = active.spectrum();
        work = active.work();
        if (pffft_takes(length)) {
            setup = shared_fft_setup<make_setup>(length);
            four_wide = pffft_simd_size() == 4;
        } else
            ooura.emplace(length, work);
    }
};
RealFft::RealFft(std::size_t n, FftOptions options, FftScratch* scratch)
    : impl_(std::make_unique<Impl>(n, options, scratch)), time_(impl_->time),
      spectrum_(impl_->spectrum) {}
RealFft::~RealFft() = default;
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
void RealFft::Impl::inverse_to(float* output) noexcept {
    float* in = spectrum;
    if (!setup) {
        ooura->inverse(in, output);
        return;
    }
    // The ordered layout again: Nyquist's real part goes in slot 1, DC's
    // imaginary part, which is zero. frequency() is the caller's scratch,
    // rewritten before every inverse. PFFFT's inverse returns n times the
    // signal, as RealFft's does.
    in[1] = in[n];
    pffft_transform_ordered(setup.get(), in, output, work, PFFFT_BACKWARD);
}
void RealFft::inverse() noexcept {
    impl_->inverse_to(time_);
}
// PFFFT's four-wide unordered real transform returns alternating vectors
// of four real and four imaginary components. The first imaginary lane
// holds Nyquist. Keep the vector order for products, separating DC and
// Nyquist so both are real bins in the normal multiply-add kernel.
void RealFft::forward_split(float* to, float scale) noexcept {
    auto& s = *impl_;
    if (permuted_bins_ && s.four_wide) {
        pffft_transform(s.setup.get(), s.time, s.spectrum, s.work, PFFFT_FORWARD);
        const auto half = s.n / 2;
        float* im = to + half + 1;
        for (std::size_t i = 0; i < half; i += 4) {
            float group[8];
            std::memcpy(group, s.spectrum + 2 * i, sizeof group);
            for (auto& v : group)
                v *= scale;
            std::memcpy(to + i, group, 4 * sizeof(float));
            std::memcpy(im + i, group + 4, 4 * sizeof(float));
        }
        to[half] = im[0];
        im[0] = im[half] = 0;
        return;
    }
    forward();
    split_spectrum(impl_->spectrum, to, impl_->n / 2 + 1, scale);
}
void RealFft::inverse_split(float* re, float* im, float* output) noexcept {
    auto& s = *impl_;
    if (permuted_bins_ && s.four_wide) {
        const auto half = s.n / 2;
        for (std::size_t i = 0; i < half; i += 4) {
            float group[8];
            std::memcpy(group, re + i, 4 * sizeof(float));
            std::memcpy(group + 4, im + i, 4 * sizeof(float));
            std::memcpy(s.spectrum + 2 * i, group, sizeof group);
        }
        s.spectrum[4] = re[half];
        pffft_transform(s.setup.get(), s.spectrum, output, s.work, PFFFT_BACKWARD);
        return;
    }
    join_spectrum(re, im, impl_->spectrum, impl_->n / 2 + 1);
    impl_->inverse_to(output);
}
} // namespace detail
} // namespace convolver
