// SPDX-License-Identifier: GPL-2.0-or-later
#include "fftsg.hpp"
#include <cmath>
#include <cstdio>
#include <numbers>
#include <vector>

static bool check(int n, int position) {
    std::vector<int> ip(3 + static_cast<int>(std::sqrt(n / 2)));
    std::vector<float> w(n / 2), impulse(n), bins(n);
    impulse[position] = 1;
    // Ooura packs Nyquist into slot 1 and uses a positive sine sign.
    for (int k = 0; k < n / 2; ++k) {
        const double angle = 2 * std::numbers::pi * k * position / n;
        bins[2 * k] = static_cast<float>(std::cos(angle));
        bins[2 * k + 1] = k ? static_cast<float>(std::sin(angle)) : (position % 2 ? -1.f : 1.f);
    }
    bool ok = true;
    for (int sign : {1, -1}) {
        // Start the inverse from the analytic spectrum, even if forward failed.
        auto data = sign == 1 ? impulse : bins;
        const auto& expected = sign == 1 ? bins : impulse;
        convolver::detail::ooura::rdft(n, sign, data.data(), ip.data(), w.data());
        for (int i = 0; i < n; ++i) {
            double actual = sign == 1 ? data[i] : 2.0 * data[i] / n;
            if (!(std::abs(actual - expected[i]) < 1e-5)) {
                std::printf("n=%d impulse=%d %s[%d]=%.8g expected %.8g\n", n, position,
                            sign == 1 ? "forward" : "inverse", i, actual, expected[i]);
                ok = false;
                break;
            }
        }
    }
    return ok;
}

int main() {
    int failed = 0, total = 0;
    for (int n = 4; n <= 32768; n *= 2) {
        for (int j = 0; j < (n <= 32 ? n : 3); ++j) {
            failed += !check(n, n > 32 && j == 2 ? n / 2 - 1 : j);
            ++total;
        }
    }
    std::printf("%d of %d impulse checks failed\n", failed, total);
    return failed != 0;
}
