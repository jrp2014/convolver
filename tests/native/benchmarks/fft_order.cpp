// SPDX-License-Identifier: GPL-2.0-or-later
// FFT-10: one forward_split and inverse_split pair in frequency order and
// with the backend's own bin order (RealFft::allow_permuted_bins), for each
// engine transform length. The two transforms take turns in one process,
// and each column is the best of 41 rounds, in nanoseconds per pair.
#include "fft.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

using convolver::detail::RealFft;
using Clock = std::chrono::steady_clock;

int main() {
    std::printf("points,ordered_ns,permuted_ns,change\n");
    for (std::size_t n = 128; n <= 32768; n *= 2) {
        RealFft ordered(n), permuted(n);
        permuted.allow_permuted_bins();
        const std::size_t bins = n / 2 + 1;
        std::vector<float> spectrum(2 * bins), signal(n);
        for (std::size_t i = 0; i < n; ++i)
            signal[i] = static_cast<float>(std::sin(static_cast<double>(i) * .37));
        const auto pair = [&](RealFft& fft) {
            std::copy(signal.begin(), signal.end(), fft.time());
            fft.forward_split(spectrum.data(), 1.f / static_cast<float>(n));
            fft.inverse_split(spectrum.data(), spectrum.data() + bins);
        };
        const std::size_t reps = std::max<std::size_t>(200, 4'000'000 / n);
        double best[2] = {1e300, 1e300};
        for (int round = 0; round < 41; ++round)
            for (int k = 0; k < 2; ++k) {
                const int which = round % 2 ? 1 - k : k;
                RealFft& fft = which ? permuted : ordered;
                const auto t0 = Clock::now();
                for (std::size_t i = 0; i < reps; ++i)
                    pair(fft);
                const auto ns =
                    std::chrono::duration<double, std::nano>(Clock::now() - t0).count() /
                    static_cast<double>(reps);
                best[which] = std::min(best[which], ns);
            }
        std::printf("%zu,%.1f,%.1f,%+.1f%%\n", n, best[0], best[1], 100 * (best[1] / best[0] - 1));
    }
}
