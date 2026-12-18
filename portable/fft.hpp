// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "convolver/engine.hpp"
#include <algorithm>
#include <cstddef>
#include <memory>
#include <new>
#include <stdexcept>
#include <utility>

namespace convolver::detail {
// Internal callers validate the transform length before this size calculation.
// Float buffer elements owned by one FftScratch of length `n` (shared across
// an engine's stages, PERF-51).
std::size_t fft_storage(std::size_t n) noexcept;
// Throws std::invalid_argument for options this backend cannot honour, as
// RealFft would. The engine checks them even when a filter needs no
// transform (a filter short enough for the direct sum alone).
void check_fft_options(const FftOptions&);

// 64-byte-aligned float array (satisfies SIMD alignment for PFFFT, FFTW and
// deterministic vDSP paths across macOS/Linux/Windows).
class AlignedFloats {
  public:
    AlignedFloats() = default;
    explicit AlignedFloats(std::size_t count) : count_(count) {
        if (!count)
            return;
        data_ = static_cast<float*>(::operator new(count * sizeof(float), alignment));
        std::fill_n(data_, count, 0.f);
    }
    ~AlignedFloats() {
        reset();
    }
    AlignedFloats(AlignedFloats&& other) noexcept
        : data_(std::exchange(other.data_, nullptr)), count_(std::exchange(other.count_, 0)) {}
    AlignedFloats& operator=(AlignedFloats&& other) noexcept {
        if (this != &other) {
            reset();
            data_ = std::exchange(other.data_, nullptr);
            count_ = std::exchange(other.count_, 0);
        }
        return *this;
    }
    AlignedFloats(const AlignedFloats&) = delete;
    AlignedFloats& operator=(const AlignedFloats&) = delete;
    float* data() noexcept {
        return data_;
    }
    const float* data() const noexcept {
        return data_;
    }
    std::size_t size() const noexcept {
        return count_;
    }

  private:
    static constexpr std::align_val_t alignment{64};
    void reset() noexcept {
        if (data_) {
            ::operator delete(data_, alignment);
            data_ = nullptr;
            count_ = 0;
        }
    }
    float* data_ = nullptr;
    std::size_t count_ = 0;
};

// PERF-51: transient FFT buffers shared across all stages of one Engine (only
// one stage transforms at a time). Must outlive every RealFft that borrows it.
class FftScratch {
  public:
    FftScratch() = default;
    explicit FftScratch(std::size_t max_length);
    ~FftScratch() = default;
    FftScratch(FftScratch&&) noexcept = default;
    FftScratch& operator=(FftScratch&&) noexcept = default;
    FftScratch(const FftScratch&) = delete;
    FftScratch& operator=(const FftScratch&) = delete;
    std::size_t capacity() const noexcept {
        return max_length_;
    }
    float* time() noexcept {
        return time_.data();
    }
    float* spectrum() noexcept {
        return spectrum_.data();
    }
    float* work() noexcept {
        return work_.data();
    }

  private:
    std::size_t max_length_ = 0;
    AlignedFloats time_, spectrum_, work_;
};

// The scratch a transform of `length` uses: `borrowed`, or else `owned`,
// made to fit.
inline FftScratch& scratch_for(std::size_t length, FftScratch* borrowed, FftScratch& owned) {
    if (!borrowed) {
        owned = FftScratch(length);
        borrowed = &owned;
    }
    if (borrowed->capacity() < length)
        throw std::invalid_argument("FFT scratch is smaller than transform length");
    return *borrowed;
}

// PERF-8: an interleaved spectrum of `bins` bins split into real parts then
// imaginary parts, each times `scale`, and the reverse: the arithmetic of
// kernels' deinterleave and interleave (one rounding per value in every
// kernel set), for the backends whose transforms keep an interleaved
// spectrum.
inline void split_spectrum(const float* from, float* to, std::size_t bins, float scale) noexcept {
    for (std::size_t j = 0; j < bins; ++j) {
        to[j] = from[2 * j] * scale;
        to[bins + j] = from[2 * j + 1] * scale;
    }
}
inline void join_spectrum(const float* re, const float* im, float* to, std::size_t bins) noexcept {
    for (std::size_t j = 0; j < bins; ++j) {
        to[2 * j] = re[j];
        to[2 * j + 1] = im[j];
    }
}

// Canonical bins 0..N/2, interleaved real/imaginary; separate DC and Nyquist.
// Forward is the mathematical DFT; inverse returns N times the real signal.
// Read-only transform tables are cached across engines (PERF-43); scratch
// buffers are either owned or borrowed from a caller-owned FftScratch (PERF-51)
// and never allocated during execution. forward() writes frequency() and
// inverse() reads it, one spectrum for both; inverse() may overwrite it, so
// callers refill it every time.
class RealFft {
  public:
    explicit RealFft(std::size_t n, FftOptions = {}, FftScratch* scratch = nullptr);
    ~RealFft();
    RealFft(const RealFft&) = delete;
    RealFft& operator=(const RealFft&) = delete;
    float* time() noexcept {
        return time_;
    }
    float* frequency() noexcept {
        return spectrum_;
    }
    void forward() noexcept;
    void inverse() noexcept;
    // Pointwise products need matching bin order only. Opt in for all
    // filter, history and sum transforms of one stage before first use.
    // Only the split methods may then permute interior bins. DC and
    // Nyquist stay at the ends. forward() and inverse() never change.
    void allow_permuted_bins() noexcept {
        permuted_bins_ = true;
    }
    // PERF-8: the engine's split form, so a backend that transforms in
    // split form (Accelerate) or in place (Ooura) skips the interleaved
    // spectrum. By default forward_split is forward() then deinterleave into
    // `to` (the real parts of bins 0 to n/2, then their imaginary parts,
    // each times `scale`), bit for bit; it may overwrite time(), which the
    // caller fills before every transform. inverse_split is interleaving
    // re and im (bins 0 to n/2 each) into frequency() then inverse(), bit for
    // bit; it may overwrite re and im, which the caller refills.
    void forward_split(float* to, float scale) noexcept;
    void inverse_split(float* re, float* im) noexcept {
        inverse_split(re, im, time_);
    }
    // PERF-68: output is time() or the start of a 64-byte-aligned split
    // sum (output == re, im == re + n/2 + 1). Consume both halves before
    // writing the n time samples so the result can outlive shared scratch.
    void inverse_split(float* re, float* im, float* output) noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    float* time_;
    float* spectrum_;
    bool permuted_bins_ = false;
};
} // namespace convolver::detail
