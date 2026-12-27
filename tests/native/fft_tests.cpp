// SPDX-License-Identifier: GPL-2.0-or-later
#include "fft.hpp"
#include "kernels.hpp"
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

void near(float actual, double expected) {
    if (!std::isfinite(actual) || std::abs(actual - expected) > 2e-5 * (1 + std::abs(expected)))
        throw std::runtime_error("FFT oracle mismatch");
}
void check_round_trip(convolver::detail::RealFft& fft, const std::vector<float>& input) {
    const auto n = input.size();
    fft.inverse();
    for (std::size_t i = 0; i < n; ++i)
        if (!(std::abs(fft.time()[i] / float(n) - input[i]) <= 1e-5))
            throw std::runtime_error("FFT round trip mismatch at sample " + std::to_string(i) +
                                     " of " + std::to_string(n));
}
// FFT-10: multiplying in the backend's own bin order must give exactly
// the canonical convolution, including DC and Nyquist. Use two different
// signals with both alternating and constant components.
void check_product_order(std::size_t n, const convolver::detail::Kernels& kernels) {
    convolver::detail::RealFft fft(n);
    const auto bins = n / 2 + 1;
    std::vector<float> x(2 * bins), h(2 * bins);
    convolver::detail::AlignedFloats sum(2 * bins);
    const auto render = [&](bool early) {
        for (std::size_t i = 0; i < n; ++i)
            fft.time()[i] = float(std::sin(double(i) * .19)) + (i % 2 ? .25f : -.125f);
        fft.forward_split(x.data(), 1.f);
        for (std::size_t i = 0; i < n; ++i)
            fft.time()[i] = float(std::cos(double(i) * .07)) + (i % 2 ? -.125f : .5f);
        fft.forward_split(h.data(), 1.f / float(n));
        auto* re = sum.data();
        auto* im = re + bins;
        kernels.multiply(re, im, x.data(), h.data(), bins);
        kernels.multiply_accumulate(re, im, x.data(), x.data(), bins);
        auto* output = early ? re : fft.time();
        fft.inverse_split(re, im, output);
        return std::vector<float>(output, output + n);
    };
    const auto ordered = render(false);
    fft.allow_permuted_bins();
    const auto permuted = render(false);
    // PERF-68: an early inverse must also honour the destination in FFT-10 order.
    const auto saved = render(true);
    if (std::memcmp(ordered.data(), saved.data(), n * sizeof(float)))
        throw std::runtime_error("saved product differs at length " + std::to_string(n));
    if (std::memcmp(ordered.data(), permuted.data(), n * sizeof(float)))
        throw std::runtime_error("spectrum order changed convolution at length " +
                                 std::to_string(n));
}

// VST3-41: a host's object built before the first transform and destroyed
// after static destruction has closed the setup cache (an exit handler that
// releases its plug-ins late, or prepares a filter): a transform made before
// still runs, and a new one of a length the cache had held is built again.
struct LateTransforms {
    std::unique_ptr<convolver::detail::RealFft> kept;
    LateTransforms() = default;
    LateTransforms(const LateTransforms&) = delete;
    LateTransforms& operator=(const LateTransforms&) = delete;
    ~LateTransforms() {
        if (!kept)
            return;
        try {
            round_trip(*kept, kept_length);
            convolver::detail::RealFft again(cached_length);
            round_trip(again, cached_length);
        } catch (const std::exception& e) {
            std::cerr << "after static destruction: " << e.what() << '\n';
            std::_Exit(1);
        }
    }
    static constexpr std::size_t kept_length = 256, cached_length = 1024;
    static void round_trip(convolver::detail::RealFft& fft, std::size_t n) {
        std::vector<float> input(n);
        for (std::size_t i = 0; i < n; ++i)
            input[i] = float(std::sin(double(i) * .13));
        std::copy(input.begin(), input.end(), fft.time());
        fft.forward();
        check_round_trip(fft, input);
    }
};
LateTransforms late_transforms; // NOLINT(cert-err58-cpp): built before main, on purpose.

int main() {
    try {
        // FFT-11: a unit impulse halfway through the block has the exact
        // real spectrum +1, -1, +1, ... . Test the inverse independently
        // of the forward transform at both affected Ooura lengths.
        for (std::size_t n : {16U, 32U}) {
            convolver::detail::RealFft fft(n);
            for (std::size_t k = 0; k <= n / 2; ++k) {
                fft.frequency()[2 * k] = k % 2 ? -1.f : 1.f;
                fft.frequency()[2 * k + 1] = 0;
            }
            fft.inverse();
            for (std::size_t i = 0; i < n; ++i)
                if (!(std::abs(fft.time()[i] / float(n) - (i == n / 2 ? 1.f : 0.f)) <= 1e-5f))
                    throw std::runtime_error("Delayed impulse inverse mismatch at sample " +
                                             std::to_string(i) + " of " + std::to_string(n));
        }
        // RealFft receives the transform length, not a block size. Each
        // length needs just one pass per distinct planning option.
        const auto check_dft = [](std::size_t n, convolver::FftOptions options) {
            convolver::detail::RealFft fft(n, options);
            for (int kind = 0; kind < 4; ++kind) {
                std::vector<float> input(n);
                for (std::size_t i = 0; i < n; ++i)
                    input[i] =
                        kind == 0   ? 1.f
                        : kind == 1 ? (i % 2 ? -1.f : 1.f)
                        : kind == 2
                            ? (i == 0 ? 1.f : 0.f)
                            : float(std::sin(double(i) * .37) + .25 * std::cos(double(i) * .21));
                std::copy(input.begin(), input.end(), fft.time());
                fft.forward();
                for (std::size_t k = 0; k <= n / 2; ++k) {
                    double re = 0, im = 0;
                    for (std::size_t i = 0; i < n; ++i) {
                        const double angle =
                            -2 * std::numbers::pi * double(k) * double(i) / double(n);
                        re += input[i] * std::cos(angle);
                        im += input[i] * std::sin(angle);
                    }
                    near(fft.frequency()[2 * k], re);
                    near(fft.frequency()[2 * k + 1], im);
                }
                fft.inverse();
                for (std::size_t i = 0; i < n; ++i)
                    near(fft.time()[i] / float(n), input[i]);
            }
        };
        for (std::size_t n : {4U, 8U, 16U, 32U, 64U, 128U, 256U}) {
            if (!convolver::fft_supports_wisdom()) {
                check_dft(n, {});
                continue;
            }
            // FFTW with and without a time limit. Unlimited exhaustive
            // planning is covered by native.engine's smallest layout.
            for (auto mode : {convolver::FftPlanning::estimate, convolver::FftPlanning::measure,
                              convolver::FftPlanning::patient}) {
                if (n != 128)
                    check_dft(n, {mode, false, 0.05});
                if (n == 4 || n == 16 || n == 32 || n == 128)
                    check_dft(n, {mode, false});
            }
            check_dft(n, {convolver::FftPlanning::exhaustive, false, 0.05});
        }
        // Larger transforms take other code paths (Ooura recurses above 512 points).
        // Check a spread of bins against the direct DFT and the full round trip,
        // up to the offline engine's 131,072-point transforms.
        for (std::size_t n : {1024U, 2048U, 8192U, 32768U, 131072U}) {
            convolver::detail::RealFft fft(n);
            std::vector<float> input(n);
            for (std::size_t i = 0; i < n; ++i)
                input[i] = float(std::sin(double(i) * .0137) + .5 * std::cos(double(i * i % 977)));
            std::copy(input.begin(), input.end(), fft.time());
            fft.forward();
            const auto tolerance = 1e-4 * std::sqrt(double(n));
            for (std::size_t k = 0; k <= n / 2; k += 1 + n / 97) {
                double re = 0, im = 0;
                for (std::size_t i = 0; i < n; ++i) {
                    const double angle = -2 * std::numbers::pi * double((k * i) % n) / double(n);
                    re += input[i] * std::cos(angle);
                    im += input[i] * std::sin(angle);
                }
                if (!(std::abs(fft.frequency()[2 * k] - re) <= tolerance &&
                      std::abs(fft.frequency()[2 * k + 1] - im) <= tolerance))
                    throw std::runtime_error("large FFT oracle mismatch");
            }
            check_round_trip(fft, input);
        }
        // PERF-51: multiple RealFft sizes sharing one FftScratch produce the
        // same round-trip result as standalone transforms.
        {
            const std::vector<std::size_t> lengths{4, 8, 16, 32, 128, 512, 2048, 8192, 16384};
            convolver::detail::FftScratch scratch(lengths.back());
            std::vector<std::unique_ptr<convolver::detail::RealFft>> ffts;
            for (const auto n : lengths) {
                ffts.push_back(std::make_unique<convolver::detail::RealFft>(
                    n, convolver::FftOptions{}, &scratch));
                if (ffts.back()->time() != scratch.time() ||
                    ffts.back()->frequency() != scratch.spectrum())
                    throw std::runtime_error("RealFft did not borrow shared FftScratch");
            }
            for (std::size_t idx = 0; idx < lengths.size(); ++idx) {
                const auto n = lengths[idx];
                auto& fft = *ffts[idx];
                std::vector<float> input(n);
                for (std::size_t i = 0; i < n; ++i)
                    input[i] = float(std::sin(double(i) * .17 + double(idx)));
                std::copy(input.begin(), input.end(), fft.time());
                fft.forward();
                check_round_trip(fft, input);
            }
        }
        // PERF-43: concurrent table cache initialization and shared read-only
        // setup use across threads.
        {
            std::vector<std::thread> workers;
            std::atomic<bool> failed{false};
            for (int t = 0; t < 4; ++t)
                workers.emplace_back([t, &failed] {
                    try {
                        for (std::size_t n : {std::size_t(8), std::size_t(128), std::size_t(1024),
                                              std::size_t(16384)}) {
                            convolver::detail::RealFft fft(n);
                            std::vector<float> input(n);
                            for (std::size_t i = 0; i < n; ++i)
                                input[i] =
                                    float(std::cos(double(i + static_cast<std::size_t>(t)) * .09));
                            std::copy(input.begin(), input.end(), fft.time());
                            fft.forward();
                            check_round_trip(fft, input);
                        }
                    } catch (...) {
                        failed = true;
                    }
                });
            for (auto& w : workers)
                w.join();
            if (failed.load())
                throw std::runtime_error("concurrent shared-table FFT mismatch");
        }
        // PERF-8: the split entry points give the same bits as forward() then
        // deinterleave, and as interleave then inverse(), at every length the
        // engine and the tests' layouts use, with the engine's two scales
        // (1 for input, 1/n for filter spectra).
        {
            const auto& k = convolver::detail::kernels();
            const auto same = [](const std::vector<float>& a, const std::vector<float>& b) {
                return a.size() == b.size() &&
                       std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
            };
            for (std::size_t n : {std::size_t(4), std::size_t(8), std::size_t(16), std::size_t(32),
                                  std::size_t(128), std::size_t(2048), std::size_t(32768)}) {
                convolver::detail::RealFft fft(n);
                const auto bins = n / 2 + 1;
                std::vector<float> input(n);
                for (std::size_t i = 0; i < n; ++i)
                    input[i] = float(std::sin(double(i) * .29) * std::exp(-double(i) / double(n)));
                for (const float scale : {1.f, 1.f / float(n)}) {
                    std::vector<float> expected(2 * bins), got(2 * bins);
                    std::copy(input.begin(), input.end(), fft.time());
                    fft.forward();
                    k.deinterleave(fft.frequency(), expected.data(), bins, scale);
                    std::copy(input.begin(), input.end(), fft.time());
                    fft.forward_split(got.data(), scale);
                    if (!same(got, expected))
                        throw std::runtime_error("forward_split differs from forward()");
                    const auto split = expected.begin() + static_cast<std::ptrdiff_t>(bins);
                    std::vector<float> re(expected.begin(), split), im(split, expected.end());
                    k.interleave(re.data(), im.data(), fft.frequency(), bins);
                    fft.inverse();
                    const std::vector<float> back(fft.time(), fft.time() + n);
                    fft.inverse_split(re.data(), im.data());
                    if (!same(std::vector<float>(fft.time(), fft.time() + n), back))
                        throw std::runtime_error("inverse_split differs from inverse()");

                    // An early inverse must survive reuse of the shared FFT scratch.
                    convolver::detail::AlignedFloats sum(2 * bins);
                    std::copy(expected.begin(), expected.end(), sum.data());
                    fft.inverse_split(sum.data(), sum.data() + bins, sum.data());
                    std::fill_n(fft.time(), n, 0.f);
                    fft.forward();
                    if (std::memcmp(sum.data(), back.data(), n * sizeof(float)) != 0)
                        throw std::runtime_error("saved inverse differs from inverse()");
                }
            }
        }
        for (std::size_t n = 4; n <= 131072; n *= 2) {
            check_product_order(n, convolver::detail::kernels());
            if (&convolver::detail::kernels() != &convolver::detail::baseline_kernels())
                check_product_order(n, convolver::detail::baseline_kernels());
        }
        late_transforms.kept =
            std::make_unique<convolver::detail::RealFft>(LateTransforms::kept_length);
        const convolver::detail::RealFft cached(LateTransforms::cached_length);
        std::cout << "FFT layout, DC/Nyquist, direct DFT and normalization passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
