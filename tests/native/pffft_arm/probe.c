// SPDX-License-Identifier: GPL-2.0-or-later
// Exercise the upstream C library without linking any Convolver code.
#include <math.h>
#include <pffft.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int check(int n, int position) {
    PFFFT_Setup* setup = pffft_new_setup(n, PFFFT_REAL);
    size_t bytes = (size_t)n * sizeof(float);
    float* in = pffft_aligned_malloc(bytes);
    float* out = pffft_aligned_malloc(bytes);
    float* work = pffft_aligned_malloc(bytes);
    float* bins = pffft_aligned_malloc(bytes);
    if (!setup || !in || !out || !work || !bins)
        exit(2);
    memset(in, 0, bytes);
    in[position] = 1;
    for (int k = 0; k < n / 2; ++k) {
        double angle = -6.283185307179586 * k * position / n;
        bins[2 * k] = (float)cos(angle);
        bins[2 * k + 1] = k ? (float)sin(angle) : (position % 2 ? -1.f : 1.f);
    }
    pffft_transform_ordered(setup, in, out, work, PFFFT_FORWARD);
    int f = 0, b = 0;
    for (int i = 0; i < n; ++i)
        if (!(fabs(out[i] - bins[i]) < 1e-5)) {
            if (!f)
                printf(" n=%d impulse=%d forward[%d]=%.7g expected %.7g", n, position, i, out[i],
                       bins[i]);
            ++f;
        }
    // Invert the analytic spectrum, not the result of the forward transform.
    pffft_transform_ordered(setup, bins, out, work, PFFFT_BACKWARD);
    for (int i = 0; i < n; ++i)
        if (!(fabs(out[i] / n - in[i]) < 1e-5)) {
            if (!b)
                printf(" n=%d impulse=%d inverse[%d]=%.7g expected %.7g", n, position, i,
                       out[i] / n, in[i]);
            ++b;
        }
    if (f || b)
        printf(" (%d forward, %d inverse mismatches)\n", f, b);
    pffft_destroy_setup(setup);
    pffft_aligned_free(in);
    pffft_aligned_free(out);
    pffft_aligned_free(work);
    pffft_aligned_free(bins);
    return f || b;
}

int main(void) {
    int failed = 0;
    printf("SIMD %s\n", pffft_simd_arch());
    for (int n = 32; n <= 32768; n *= 2) {
        failed += check(n, 0);
        failed += check(n, 1);
        failed += check(n, n / 2 - 1);
    }
    printf("%d of 33 independent impulse checks failed\n", failed);
    return failed != 0;
}
