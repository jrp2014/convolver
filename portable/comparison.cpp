// SPDX-License-Identifier: GPL-2.0-or-later
#include "comparison.hpp"
#include "routed_kernels.hpp"
#include "third_party/ooura/fftsg_double.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <complex>
#include <numbers>
#include <span>
#include <stdexcept>
#include <vector>

namespace convolver {
namespace {
using Complex = std::complex<double>;
// In double precision, whatever transform the engine uses.
class Transform {
  public:
    explicit Transform(std::size_t points) : table_(points / 2 + 1) {
        for (std::size_t n = 1; n < points; n *= 4)
            order_.resize(order_.size() * 2);
    }
    void forward(std::span<Complex> a) {
        run(a, -1);
    }
    void inverse(std::span<Complex> a) {
        run(a, 1);
    } // Not scaled.

  private:
    void run(std::span<Complex> a, int sign) {
        // std::complex is laid out as two doubles.
        detail::ooura_double::cdft(static_cast<int>(2 * a.size()), sign,
                                   reinterpret_cast<double*>(a.data()), order_.data(),
                                   table_.data());
    }
    std::vector<int> order_ = std::vector<int>(4);
    std::vector<double> table_;
};
// cos and sin of `angle` times 0, 1, 2 and so on, by rotation, exact again
// every 1,024 steps.
class Phasor {
  public:
    explicit Phasor(double angle) : angle_(angle), step_(std::polar(1., angle)) {}
    Complex next() {
        const auto z = now_;
        if (++count_ % 1024 == 0)
            now_ = std::polar(1., angle_ * static_cast<double>(count_));
        else // Written out: a std::complex product checks for infinities.
            now_ = {z.real() * step_.real() - z.imag() * step_.imag(),
                    z.real() * step_.imag() + z.imag() * step_.real()};
        return z;
    }

  private:
    double angle_;
    Complex step_, now_ = 1;
    std::size_t count_ = 0;
};
constexpr double low_hz = 20, high_hz = 20000;
// BS.1770's K weighting as a power: its two 48 kHz sections at the same
// physical frequencies for every input rate, from the cosine there.
constexpr double k_omega = 2 * std::numbers::pi / 48000;
double k_power(double c) {
    // |b0 + b1/z + b2/z^2|^2 on the unit circle.
    const auto power = [c](double b0, double b1, double b2) {
        const double even = b1 + (b0 + b2) * c, odd = b0 - b2;
        return even * even + odd * odd * (1 - c * c);
    };
    return power(1.53512485958697, -2.69169618940638, 1.19839281085285) /
           power(1, -1.69065929318241, 0.73248077421585) * power(1, -2, 1) /
           power(1, -1.99004745483398, 0.99007225036621);
}
} // namespace

std::optional<double> pink_level_db(const Configuration& c, bool validated) {
    if (!validated)
        validate_configuration(c);
    if (c.sample_rate <= 40)
        throw std::invalid_argument("No usable band above 20 Hz");
    // The power of each response at spacings of at most 1 Hz, in frames of a
    // second or more, so that its cost grows with the length alone. The frames
    // overlap by a quarter, where the squares of their tapers sum to one: a
    // response of up to half a frame is measured whole, and in a longer one
    // only the interference between taps a good part of a frame apart is lost.
    // Its ripples are so close together that the weights take them in equally,
    // but for a pure tone of seconds within 1 Hz of the band's edge, which is
    // counted partly in.
    const auto size = std::bit_ceil(static_cast<std::size_t>(c.sample_rate));
    const auto taper = size / 4, step = size - taper;
    std::vector<double> rise(taper);
    for (std::size_t i = 0; i < taper; ++i)
        rise[i] = std::sin(std::numbers::pi / 2 * (static_cast<double>(i) + .5) /
                           static_cast<double>(taper));
    // Bin k, and its mirror at the negative frequency.
    const double spacing = static_cast<double>(c.sample_rate) / static_cast<double>(size);
    std::vector<double> weights(size);
    double reference = 0;
    Phasor at(k_omega * spacing);
    for (std::size_t k = 0; k <= size / 2; ++k) {
        const double cosine = at.next().real(), hz = static_cast<double>(k) * spacing;
        if (hz < low_hz || hz > high_hz)
            continue;
        weights[k] = weights[(size - k) % size] = k_power(cosine) / hz;
        reference += weights[k] * (2 * k == size ? 1 : 2);
    }
    // Two frames at a time, as the parts of a complex one: over the whole
    // circle, whose weights are the same at f and -f, the power of the sum is
    // the sum of the powers.
    Transform transform(size);
    std::vector<Complex> data(size);
    double power = 0;
    bool second = false;
    const auto add_power = [&] {
        transform.forward(data);
        for (std::size_t k = 0; k < size; ++k)
            power += weights[k] * std::norm(data[k]);
        std::ranges::fill(data, Complex{});
    };
    // Coherent sum within a pair, independent inputs and equally weighted
    // outputs across pairs. Channel delays affect only phase.
    detail::visit_kernels(c, [&](std::size_t, std::size_t, std::size_t count, const auto& tap) {
        // Tap i is at i + taper of the first frame, after its rise.
        for (std::size_t start = 0; start < count + taper; start += step) {
            const auto part = [&](std::size_t from, std::size_t to, const auto& gain) {
                // std::complex is laid out as two doubles.
                double* out = reinterpret_cast<double*>(data.data()) + second;
                from = std::max(from, start < taper ? taper - start : 0);
                to = std::min(to, count + taper - start);
                for (std::size_t n = from; n < to; ++n)
                    out[2 * n] = tap(start + n - taper) * gain(n);
            };
            part(0, taper, [&](std::size_t n) { return rise[n]; });
            part(taper, step, [](std::size_t) { return 1.; });
            part(step, size, [&](std::size_t n) { return rise[size - 1 - n]; });
            if (second)
                add_power();
            second = !second;
        }
    });
    if (second)
        add_power();
    if (power < reference * 1e-10)
        return std::nullopt;
    return 10 * std::log10(power / reference);
}

std::optional<std::ptrdiff_t> lag_frames(const Configuration& first, const Configuration& other) {
    validate_configuration(first);
    validate_configuration(other);
    if (first.sample_rate != other.sample_rate || first.input_channels != other.input_channels ||
        first.output_channels != other.output_channels)
        throw std::invalid_argument("Filters at different rates or for different channels");
    const auto delay = [](const Configuration& c, std::size_t o, std::size_t i) {
        return (c.input_delays.empty() ? 0 : c.input_delays[i]) +
               (c.output_delays.empty() ? 0 : c.output_delays[o]);
    };
    // Where each has its largest sample, over the routes they share. The two
    // can belong to different drivers or echoes, so this only places the
    // window that is searched, a second either way.
    std::vector<double> kernel, others;
    struct Peak {
        double size = 0;
        std::size_t at = 0, length = 0;
    } a, b;
    const auto each_route = [&](auto&& use) {
        for (std::size_t o = 0; o < first.output_channels; ++o)
            for (std::size_t i = 0; i < first.input_channels; ++i)
                detail::visit_kernel(first, o, i, kernel, [&](std::size_t n, const auto& x) {
                    detail::visit_kernel(other, o, i, others, [&](std::size_t m, const auto& y) {
                        use(delay(first, o, i), n, x, delay(other, o, i), m, y);
                    });
                });
    };
    const auto look = [](Peak& peak, std::size_t late, std::size_t n, const auto& tap) {
        for (std::size_t i = 0; i < n; ++i)
            if (const double size = std::abs(tap(i)); size > peak.size)
                peak = {size, late + i, peak.length};
        peak.length = std::max(peak.length, late + n);
    };
    each_route([&](std::size_t da, std::size_t n, const auto& x, std::size_t db, std::size_t m,
                   const auto& y) {
        look(a, da, n, x);
        look(b, db, m, y);
    });
    if (a.size == 0 || b.size == 0)
        return std::nullopt;
    const auto rate = static_cast<std::size_t>(first.sample_rate);
    const auto reach = std::clamp(a.length + b.length, rate / 8 + 1, rate);
    const auto centre = static_cast<std::ptrdiff_t>(b.at) - static_cast<std::ptrdiff_t>(a.at);
    // A block of the first against the part of the other that is at most
    // `reach` from the centre lag. Every block's products are for the same
    // lags, so they add up before the one transform back.
    const auto size = std::bit_ceil(4 * reach), block = size - 2 * reach;
    Transform transform(size);
    std::vector<Complex> data(size), sum(size);
    each_route([&](std::size_t da, std::size_t n, const auto& x, std::size_t db, std::size_t m,
                   const auto& y) {
        for (std::size_t from = 0; from < n; from += block) {
            std::ranges::fill(data, Complex{});
            // As one complex transform, x the real part and y the other.
            const auto to = std::min(n, from + block);
            for (auto i = from; i < to; ++i)
                data[i - from].real(x(i));
            // y's tap at data[0]: `reach` before the centre lag.
            const auto start = static_cast<std::ptrdiff_t>(from + da) + centre -
                               static_cast<std::ptrdiff_t>(reach + db);
            const auto end =
                std::min(static_cast<std::ptrdiff_t>(m), start + static_cast<std::ptrdiff_t>(size));
            if (end <= std::max<std::ptrdiff_t>(start, 0))
                continue;
            for (auto i = std::max<std::ptrdiff_t>(start, 0); i < end; ++i)
                data[static_cast<std::size_t>(i - start)].imag(y(static_cast<std::size_t>(i)));
            transform.forward(data);
            // The other half of the circle holds the same, conjugate, and is
            // left out: only the real part of what comes back is used.
            for (std::size_t k = 0; k < size / 2; ++k) {
                const auto z = data[k], w = std::conj(data[(size - k) & (size - 1)]);
                const auto xk = z + w, yk = Complex{(z - w).imag(), -(z - w).real()};
                sum[k] += Complex{xk.real() * yk.real() + xk.imag() * yk.imag(),
                                  xk.real() * yk.imag() - xk.imag() * yk.real()};
            }
        }
    });
    const double spacing = static_cast<double>(rate) / static_cast<double>(size);
    Phasor at(k_omega * spacing);
    for (std::size_t k = 0; k < size / 2; ++k) {
        const double hz = static_cast<double>(k) * spacing, cosine = at.next().real();
        sum[k] *= hz >= low_hz && hz <= high_hz ? k_power(cosine) : 0;
    }
    transform.inverse(sum);
    // The lag of largest size, the one nearest none of several as large.
    double best = 0;
    std::ptrdiff_t lag = 0;
    for (std::size_t i = 0; i <= 2 * reach; ++i) {
        const auto candidate =
            centre + static_cast<std::ptrdiff_t>(i) - static_cast<std::ptrdiff_t>(reach);
        const double value = std::abs(sum[i].real());
        if (value > best * (1 + 1e-9) ||
            (value > best * (1 - 1e-9) && std::abs(candidate) < std::abs(lag))) {
            best = std::max(best, value);
            lag = candidate;
        }
    }
    return lag;
}
} // namespace convolver
