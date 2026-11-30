// SPDX-License-Identifier: GPL-2.0-or-later
// Ooura's split-radix real DFT (third_party/ooura) with the conventions of
// RealFft: the OOURA backend's transform, and the PFFFT backend's for the
// lengths PFFFT's SIMD real transform does not take.
#pragma once
#include "third_party/ooura/fftsg.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <memory>
#include <mutex>
#include <vector>

namespace convolver::detail {
class OouraTransform {
  public:
    // A power-of-two length of at least 4. Read-only twiddle and bit-reversal
    // tables are cached across engines (PERF-43); if `external_work` is given
    // (at least `length` floats), it is used as scratch instead of allocating
    // a per-transform work buffer (PERF-51).
    explicit OouraTransform(std::size_t length, float* external_work = nullptr)
        : n_(static_cast<int>(length)), tables_(shared_tables(length)),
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
    static std::shared_ptr<const Tables> shared_tables(std::size_t length) {
        constexpr std::size_t max_cached_log2 = 20;
        if (!std::has_single_bit(length))
            return build_tables(length);
        const auto log2 = static_cast<std::size_t>(std::bit_width(length) - 1);
        if (log2 > max_cached_log2)
            return build_tables(length);
        struct Cache {
            std::mutex mutex;
            std::array<std::shared_ptr<const Tables>, max_cached_log2 + 1> entries;
        };
        static Cache cache;
        std::lock_guard lock(cache.mutex);
        auto& slot = cache.entries[log2];
        if (!slot)
            slot = build_tables(length);
        return slot;
    }
    int n_;
    std::shared_ptr<const Tables> tables_;
    std::vector<float> owned_work_;
    float* work_ = nullptr;
};
} // namespace convolver::detail
