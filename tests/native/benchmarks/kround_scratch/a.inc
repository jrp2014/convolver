// SPDX-License-Identifier: GPL-2.0-or-later
// Kernel bodies, compiled once per instruction set (see kernels.hpp). This file
// must not use inline functions from headers: an out-of-line copy compiled for
// a newer instruction set could be chosen by the linker for every caller.
// Include kernels.hpp and define CONVOLVER_KERNEL_NAMESPACE and
// CONVOLVER_KERNEL_NAME (a string literal) before including it. Define
// CONVOLVER_KERNEL_FMA as well for the AVX2 set, which then multiplies with
// explicit fused multiply-add intrinsics (immintrin.h's are compiler built-ins).
// In x86-64 builds with the AVX2 kernels nothing is contracted implicitly,
// whatever -march flags are added: the baseline set rounds every product, and
// the FMA set fuses exactly the operations written below, so each set's results
// do not depend on the compiler. GCC gets -ffp-contract=off from CMakeLists.txt.
// Other builds (arm64, or CONVOLVER_AVX2_KERNELS off) have only the baseline set
// and keep the compiler's default contraction, as the engine did before PERF-4.
#if defined(CONVOLVER_AVX2_KERNELS) && (defined(__x86_64__) || defined(_M_X64)) && !defined(_M_ARM64EC)
#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#elif defined(_MSC_VER)
#pragma fp_contract(off)
#endif
#endif
namespace convolver::detail::CONVOLVER_KERNEL_NAMESPACE {
#if defined(_MSC_VER)
#define CONVOLVER_RESTRICT __restrict
#else
#define CONVOLVER_RESTRICT __restrict__
#endif
// Prepared spectra are stored split per partition: bins real parts, then bins
// imaginary parts. Split storage lets the multiply-accumulate vectorize with plain
// loads on SSE/AVX and NEON instead of shuffling interleaved complex pairs.
void deinterleave(const float* CONVOLVER_RESTRICT from, float* CONVOLVER_RESTRICT to,
                  std::size_t bins, float scale) noexcept {
    for (std::size_t j = 0; j < bins; ++j) {
        to[j] = from[2 * j] * scale;
        to[bins + j] = from[2 * j + 1] * scale;
    }
}
void interleave(const float* CONVOLVER_RESTRICT re, const float* CONVOLVER_RESTRICT im,
                float* CONVOLVER_RESTRICT to, std::size_t bins) noexcept {
    for (std::size_t j = 0; j < bins; ++j) {
        to[2 * j] = re[j];
        to[2 * j + 1] = im[j];
    }
}
void multiply(float* CONVOLVER_RESTRICT re, float* CONVOLVER_RESTRICT im,
              const float* CONVOLVER_RESTRICT x, const float* CONVOLVER_RESTRICT h,
              std::size_t bins) noexcept {
    const float *xr = x, *xi = x + bins, *hr = h, *hi = h + bins;
    for (std::size_t j = 0; j < bins; ++j) {
        re[j] = xr[j] * hr[j] - xi[j] * hi[j];
        im[j] = xr[j] * hi[j] + xi[j] * hr[j];
    }
}
void multiply_accumulate(float* CONVOLVER_RESTRICT re, float* CONVOLVER_RESTRICT im,
                         const float* CONVOLVER_RESTRICT x, const float* CONVOLVER_RESTRICT h,
                         std::size_t bins) noexcept {
    const float *xr = x, *xi = x + bins, *hr = h, *hi = h + bins;
    for (std::size_t j = 0; j < bins; ++j) {
        re[j] += xr[j] * hr[j] - xi[j] * hi[j];
        im[j] += xr[j] * hi[j] + xi[j] * hr[j];
    }
}
// Part of one path's spectrum for this block: the sum over partitions p in
// [from, to) of input spectrum (head - p) times filter partition p, in
// increasing p, assigned to re and im when from is 0 and added to them
// otherwise. So any split of [0, P) into ranges, taken in order, gives the
// whole sum bit for bit (PERF-60). history is a ring of ring_size spectra;
// each spectrum and filter partition is 2 * bins floats, and filters points at
// partition 0.
void accumulate(float* CONVOLVER_RESTRICT re, float* CONVOLVER_RESTRICT im,
                const float* CONVOLVER_RESTRICT history, std::size_t head, std::size_t ring_size,
                const float* CONVOLVER_RESTRICT filters, std::size_t from, std::size_t to,
                std::size_t bins) noexcept {
    const std::size_t stride = 2 * bins;
    std::size_t slot = (head + ring_size - from % ring_size) % ring_size;
    for (std::size_t p = from; p < to; ++p) {
        const float* x = history + slot * stride;
        if (p == 0)
            multiply(re, im, x, filters, bins);
        else
            multiply_accumulate(re, im, x, filters + p * stride, bins);
        slot = slot == 0 ? ring_size - 1 : slot - 1;
    }
}
#if defined(CONVOLVER_KERNEL_FMA)
// PERF-81: direct() below for a full 64-frame chunk. The eight AVX vectors
// of partial sums fit in registers, so the compiler need not reload and
// store the output for every tap. The same loop with a fixed count: the
// same order and rounding, so the same bits. Never inlined, so that the
// array's stack frame is not set up for chunks of other lengths.
#if defined(_MSC_VER) && !defined(__clang__)
__declspec(noinline)
#else
__attribute__((noinline))
#endif
static void direct_64(float* CONVOLVER_RESTRICT out, const float* CONVOLVER_RESTRICT x,
                      const float* CONVOLVER_RESTRICT h, std::size_t taps) noexcept {
    alignas(32) float partial[64];
    for (std::size_t t = 0; t < 64; ++t)
        partial[t] = h[0] * x[t];
    for (std::size_t j = 1; j < taps; ++j) {
        const float tap = h[j];
        const float* CONVOLVER_RESTRICT from = x - j;
        for (std::size_t t = 0; t < 64; ++t)
            partial[t] += tap * from[t];
    }
    for (std::size_t t = 0; t < 64; ++t)
        out[t] = partial[t];
}
#endif
// PERF-2: the direct sum of a filter's first taps, out[t] = sum over j of
// h[j] x[t - j] for t < frames, where x points at the chunk's first frame and
// the taps - 1 frames before it are readable. A tap at a time over the chunk,
// in increasing j, so the loop over t vectorizes and both sets round alike.
void direct(float* CONVOLVER_RESTRICT out, const float* CONVOLVER_RESTRICT x,
            const float* CONVOLVER_RESTRICT h, std::size_t taps, std::size_t frames) noexcept {
#if defined(CONVOLVER_KERNEL_FMA)
    if (frames == 64) {
        direct_64(out, x, h, taps);
        return;
    }
#endif
    for (std::size_t t = 0; t < frames; ++t)
        out[t] = h[0] * x[t];
    for (std::size_t j = 1; j < taps; ++j) {
        const float tap = h[j];
        const float* CONVOLVER_RESTRICT from = x - j;
        for (std::size_t t = 0; t < frames; ++t)
            out[t] += tap * from[t];
    }
}
#undef CONVOLVER_RESTRICT
// The set, for kernels.cpp. Declaring the functions there instead would not link
// with MSVC, which puts __restrict into their mangled names.
const Kernels& kernel_set() noexcept {
    static constexpr Kernels set{deinterleave, interleave, multiply, multiply_accumulate, accumulate,
                                 direct, CONVOLVER_KERNEL_NAME};
    return set;
}
} // namespace convolver::detail::CONVOLVER_KERNEL_NAMESPACE
