// SPDX-License-Identifier: GPL-2.0-or-later
// Ooura's split-radix real DFT (third_party/ooura) with the conventions of
// RealFft: the OOURA backend's transform, and the PFFFT backend's for the
// lengths PFFFT's SIMD real transform does not take.
#pragma once
#include "fft_setup_cache.hpp"
#include "third_party/ooura/fftsg.hpp"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <memory>
#include <vector>

namespace convolver::detail {
class OouraTransform {
  public:
    // A power-of-two length of at least 4. Read-only twiddle and bit-reversal
    // tables are cached across engines (PERF-43); if `external_work` is given
    // (at least `length` floats), it is used as scratch instead of allocating
    // a per-transform work buffer (PERF-51).
    explicit OouraTransform(std::size_t length, float* external_work = nullptr)
        : n_(static_cast<int>(length)), tables_(shared_fft_setup<build_tables>(length)),
          owned_work_(external_work ? 0 : length),
          work_(external_work ? external_work : owned_work_.data()) {}
    // n time samples to canonical bins 0..n/2 (n + 2 floats).
    void forward(const float* time, float* frequency) noexcept {
        const auto n = static_cast<std::size_t>(n_);
        std::copy_n(time, n, work_);
        // Tables are initialized once before publication and never mutated here.
        ooura::rdft(n_, 1, work_, const_cast<int*>(tables_->bit_reversal.data()),
                    const_cast<float*>(tables_->twiddles.data()));
        // Ooura packs R[N/2] into slot one and uses sin(+), the conjugate of the DFT.
        frequency[0] = work_[0];
        frequency[1] = 0;
        for (std::size_t k = 1; k < n / 2; ++k) {
            frequency[2 * k] = work_[2 * k];
            frequency[2 * k + 1] = -work_[2 * k + 1];
        }
        frequency[n] = work_[1];
        frequency[n + 1] = 0;
    }
    // PERF-8: forward() then kernels' deinterleave into `to` (n/2 + 1 real
    // parts, then as many imaginary parts, each times `scale`), bit for
    // bit, transformed in place in `time`, so neither the copy into the
    // work buffer nor the interleaved spectrum is needed.
    void forward_split(float* time, float* to, float scale) noexcept {
        const auto n = static_cast<std::size_t>(n_);
        const auto bins = n / 2 + 1;
        ooura::rdft(n_, 1, time, const_cast<int*>(tables_->bit_reversal.data()),
                    const_cast<float*>(tables_->twiddles.data()));
        const float nyquist = time[1], zero = 0;
        to[0] = time[0] * scale;
        to[bins] = zero * scale;
        for (std::size_t k = 1; k < n / 2; ++k) {
            to[k] = time[2 * k] * scale;
            to[bins + k] = -time[2 * k + 1] * scale;
        }
        to[n / 2] = nyquist * scale;
        to[bins + n / 2] = zero * scale;
    }
    // PERF-8: inverse() of the split spectrum re, im (n/2 + 1 bins each),
    // bit for bit, without the interleaved spectrum.
    void inverse_split(const float* re, const float* im, float* time) noexcept {
        const auto n = static_cast<std::size_t>(n_);
        time[0] = 2 * re[0];
        time[1] = 2 * re[n / 2];
        for (std::size_t k = 1; k < n / 2; ++k) {
            time[2 * k] = 2 * re[k];
            time[2 * k + 1] = -2 * im[k];
        }
        ooura::rdft(n_, -1, time, const_cast<int*>(tables_->bit_reversal.data()),
                    const_cast<float*>(tables_->twiddles.data()));
    }
    // Canonical bins to n times the n time samples, transformed in place in
    // `time`; `spectrum` is left as it was.
    void inverse(const float* spectrum, float* time) noexcept {
        const auto n = static_cast<std::size_t>(n_);
        // Ooura's unscaled inverse returns N/2 times the signal; doubling the input
        // gives the N-times convention the other backends use.
        time[0] = 2 * spectrum[0];
        time[1] = 2 * spectrum[n];
        for (std::size_t k = 1; k < n / 2; ++k) {
            time[2 * k] = 2 * spectrum[2 * k];
            time[2 * k + 1] = -2 * spectrum[2 * k + 1];
        }
        ooura::rdft(n_, -1, time, const_cast<int*>(tables_->bit_reversal.data()),
                    const_cast<float*>(tables_->twiddles.data()));
    }

  private:
    struct Tables {
        std::vector<float> twiddles;
        std::vector<int> bit_reversal;
    };
    static std::shared_ptr<const Tables> build_tables(std::size_t length) {
        auto tables = std::make_shared<Tables>();
        tables->twiddles.resize(length / 2);
        tables->bit_reversal.resize(
            2 + static_cast<std::size_t>(std::sqrt(static_cast<double>(length / 2))) + 1);
        tables->bit_reversal[0] = 0;
        std::vector<float> dummy(length);
        ooura::rdft(static_cast<int>(length), 1, dummy.data(), tables->bit_reversal.data(),
                    tables->twiddles.data());
        return tables;
    }
    int n_;
    std::shared_ptr<const Tables> tables_;
    std::vector<float> owned_work_;
    float* work_ = nullptr;
};
} // namespace convolver::detail
