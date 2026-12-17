// SPDX-License-Identifier: GPL-2.0-or-later
// Scratch (not for main): accumulate() of main's AVX2 kernels (old), plain
// arithmetic without contraction (a) and with it (b), in one program, rounds
// alternating; best of 31.
#include "kernels.hpp"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <vector>
namespace convolver::detail::k_old {
const Kernels& kernel_set() noexcept;
}
namespace convolver::detail::k_a {
const Kernels& kernel_set() noexcept;
}
namespace convolver::detail::k_b {
const Kernels& kernel_set() noexcept;
}
using namespace convolver::detail;
int main() {
    const Kernels* k[3] = {&k_old::kernel_set(), &k_a::kernel_set(), &k_b::kernel_set()};
    std::printf("bins,partitions,old_ns,a_ns,b_ns,a_change,b_change\n");
    const std::size_t cases[][2] = {{129, 64},  {257, 64},  {513, 32},
                                    {1025, 16}, {2049, 16}, {4097, 8}};
    for (const auto& c : cases) {
        const std::size_t bins = c[0], parts = c[1], ring = parts + 3, stride = 2 * bins;
        std::vector<float> history(ring * stride), filters(parts * stride), out(stride);
        std::uint32_t seed = 1;
        for (auto* v : {&history, &filters})
            for (auto& f : *v) {
                seed = 1664525 * seed + 1013904223;
                f = float(seed >> 8) / 16777216.f - .5f;
            }
        const int calls = int(std::max<std::size_t>(4, 4000000 / (bins * parts)));
        double best[3] = {1e30, 1e30, 1e30};
        std::size_t head = 0;
        for (int r = 0; r < 31; ++r)
            for (int q = 0; q < 3; ++q) {
                const int w = (q + r) % 3;
                const auto t0 = std::chrono::steady_clock::now();
                for (int i = 0; i < calls; ++i) {
                    k[w]->accumulate(out.data(), out.data() + bins, history.data(), head, ring,
                                     filters.data(), 0, parts, bins);
                    head = (head + 1) % ring;
                }
                best[w] = std::min(best[w], std::chrono::duration<double, std::nano>(
                                                std::chrono::steady_clock::now() - t0)
                                                    .count() /
                                                calls);
            }
        std::printf("%zu,%zu,%.0f,%.0f,%.0f,%+.1f%%,%+.1f%%\n", bins, parts, best[0], best[1],
                    best[2], 100 * (best[1] / best[0] - 1), 100 * (best[2] / best[0] - 1));
    }
}
