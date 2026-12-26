// SPDX-License-Identifier: GPL-2.0-or-later
#include "comparison.hpp"
#include "denormals.hpp"
#include "engine_access.hpp"
#include "routed_kernels.hpp"
#include <bit>
#include <complex>
#include <functional>
#include <numbers>
#include <stdexcept>

namespace convolver {
namespace {
using Complex = std::complex<double>;
// The two 48 kHz sections from tests/native/benchmarks/auto_gain.py,
// evaluated at the same physical frequencies for every input rate.
double pink_weight(double hz) {
    const auto z = std::polar(1., -2 * std::numbers::pi * hz / 48000.);
    const auto shelf = (1.53512485958697 - 2.69169618940638 * z + 1.19839281085285 * z * z) /
                       (1. - 1.69065929318241 * z + 0.73248077421585 * z * z);
    const auto high =
        (1. - 2. * z + z * z) / (1. - 1.99004745483398 * z + 0.99007225036621 * z * z);
    return std::norm(shelf * high) / hz;
}
// Control-side radix-2 transform. Keep the analysis in double precision
// even when the engine uses a platform's single-precision FFT.
void spectrum(std::span<Complex> a) {
    for (std::size_t i = 1, j = 0; i < a.size(); ++i) {
        auto bit = a.size() / 2;
        while (j & bit) {
            j ^= bit;
            bit >>= 1;
        }
        j ^= bit;
        if (i < j)
            std::swap(a[i], a[j]);
    }
    for (std::size_t half = 1; half < a.size(); half *= 2) {
        const auto step = std::polar(1., -std::numbers::pi / static_cast<double>(half));
        for (std::size_t i = 0; i < a.size(); i += 2 * half) {
            Complex phase = 1;
            for (std::size_t k = i; k < i + half; ++k) {
                auto odd = a[k + half] * phase;
                a[k + half] = a[k] - odd;
                a[k] += odd;
                phase *= step;
            }
        }
    }
}
constexpr std::size_t chunk = 256;
// Provisional, independent of the bank's total prepared memory. Includes
// output rings and recent inputs, even on a switch back to a used slot.
constexpr std::size_t max_reset_bytes = 1u << 20;
} // namespace

std::optional<double> pink_level_db(const Configuration& c) {
    validate_configuration(c);
    if (c.sample_rate <= 40)
        throw std::invalid_argument("No usable band above 20 Hz");
    // At most 1 Hz spacing for short filters. Use a common grid so a
    // channel's weight is independent of its impulse length.
    auto length = static_cast<std::size_t>(c.sample_rate);
    for (const auto& p : c.paths)
        length = std::max(length, p.impulse.size() * 2);
    const auto n = std::bit_ceil(length);
    // Keep the original N-point grid and bound the FFT and weights
    // together to 40 MiB plus one double. For long responses evaluate
    // interleaved groups of bins, without cutting the impulse into
    // independent windows (which would lose interference between taps).
    const auto size = std::min<std::size_t>(n, 1u << 21);
    const auto groups = n / size;
    std::vector<Complex> data(size);
    std::vector<double> weights(size / 2 + 1);
    double reference = 0, power = 0;
    for (std::size_t r = 0; r < groups; ++r) {
        // Only group zero includes Nyquist. Other groups start above DC.
        const auto bins = size / 2 + (r == 0 ? 1u : 0u);
        for (std::size_t k = 0; k < bins; ++k) {
            const auto bin = k * groups + r;
            const double hz = static_cast<double>(bin) * c.sample_rate / static_cast<double>(n);
            weights[k] = hz >= 20 && hz <= 20000 ? pink_weight(hz) : 0.;
            reference += weights[k];
        }
        // X[r + groups*k] is bin k of the size-point transform after
        // rotating tap i by -2 pi r i / N and summing indices modulo size.
        const double angle =
            -2 * std::numbers::pi * static_cast<double>(r) / static_cast<double>(n);
        const auto step = std::polar(1., angle);
        detail::visit_kernels(c, [&](std::size_t, std::size_t, std::size_t count, const auto& tap) {
            if (r == 0 && count <= size) {
                for (std::size_t i = 0; i < count; ++i)
                    data[i] = tap(i);
                std::fill(data.begin() + static_cast<std::ptrdiff_t>(count), data.end(), Complex{});
            } else {
                std::fill(data.begin(), data.end(), Complex{});
                Complex phase = 1;
                for (std::size_t i = 0; i < count; ++i) {
                    // Restart periodically to bound phase drift on long filters.
                    if (i % 2048 == 0)
                        phase = std::polar(1., angle * static_cast<double>(i));
                    data[i & (size - 1)] += phase * tap(i);
                    phase *= step;
                }
            }
            spectrum(data);
            // Coherent sum within a pair, independent inputs and equally
            // weighted outputs across pairs. Channel delays affect only phase.
            for (std::size_t k = 0; k < bins; ++k)
                power += weights[k] * std::norm(data[k]);
        });
    }
    if (power < reference * 1e-10)
        return std::nullopt;
    return 10 * std::log10(power / reference);
}

PreparedComparison::PreparedComparison(std::span<const ComparisonFilter> filters, bool match,
                                       std::size_t partner)
    : partner_(partner) {
    if (filters.size() < 2 || filters.size() > 8)
        throw std::invalid_argument("Comparison needs two to eight filters");
    if (!partner || partner >= filters.size())
        throw std::invalid_argument("Invalid comparison partner");
    const auto& first = filters.front().filter;
    std::size_t budget = 256u << 20;
    for (const auto& [c, gain] : filters) {
        if (c.sample_rate != first.sample_rate || c.input_channels != first.input_channels ||
            c.output_channels != first.output_channels || c.channel_mask != first.channel_mask ||
            !std::isfinite(gain))
            throw std::invalid_argument("Incompatible comparison filter");
        const auto bytes = analyze_configuration(c).accounted_buffer_bytes;
        if (bytes > budget)
            throw std::length_error("Comparison exceeds the prepared buffer budget");
        budget -= bytes;
    }
    fade_frames_ = std::max<std::size_t>(
        1, (static_cast<std::size_t>(first.sample_rate) * 256 + 24000) / 48000);
    scratch_.resize(chunk * first.output_channels);
    double quietest = std::numeric_limits<double>::infinity();
    for (const auto& [c, gain] : filters) {
        auto level = match ? pink_level_db(c) : std::nullopt;
        if (level) {
            *level += gain;
            quietest = std::min(quietest, *level);
        }
        slots_.push_back({Engine(c), level, gain});
        // A bank of two never resets an engine on the audio thread.
        if (filters.size() > 2 &&
            detail::EngineAccess::reset_bytes(slots_.back().engine) > max_reset_bytes)
            throw std::length_error("Comparison exceeds the switch reset budget");
    }
    for (auto& slot : slots_) {
        if (slot.offset)
            slot.offset = quietest - *slot.offset;
        slot.gain = std::pow(10., (slot.gain + slot.offset.value_or(0)) / 20);
        if (!std::isfinite(slot.gain) || slot.gain > std::numeric_limits<float>::max())
            throw std::invalid_argument("Gain outside the comparison range");
    }
}
std::optional<double> PreparedComparison::offset_db(std::size_t slot) const {
    return slots_.at(slot).offset;
}
bool PreparedComparison::compare_with(std::size_t slot) noexcept {
    if (slot >= slots_.size() || slot == active_ || fading_)
        return false;
    requested_ = slot;
    play_requested_ = false;
    return true;
}
bool PreparedComparison::select(std::size_t slot) noexcept {
    if (slot >= slots_.size())
        return false;
    requested_ = slot;
    play_requested_ = true;
    return true;
}
bool PreparedComparison::process(std::span<const float> in, std::span<float> out,
                                 std::size_t frames) noexcept {
    const auto inputs = slots_[0].engine.input_channels(),
               outputs = slots_[0].engine.output_channels();
    if ((!in.empty() && frames > in.size() / inputs) || frames > out.size() / outputs)
        return false;
    if (frames && !in.empty()) {
        // Check the whole request first. A write in one chunk could
        // overwrite the input of a later chunk.
        const auto src = in.first(frames * inputs);
        const auto dst = out.first(frames * outputs);
        const std::less<const float*> before;
        if ((before(src.data(), dst.data() + dst.size()) &&
             before(dst.data(), src.data() + src.size())) ||
            !std::ranges::all_of(src, detail::finite_sample))
            return false;
    }
    while (frames) {
        // Only replacing the partner loses history. Coalesce requests
        // before touching either engine, and never interrupt a fade.
        if (!fading_ && requested_ != active_) {
            if (requested_ != partner_) {
                partner_ = requested_;
                auto& incoming = slots_[partner_].engine;
                incoming.reset();
                warm_remaining_ = incoming.tail_frames();
            }
            fading_ = play_requested_ && !warm_remaining_;
        }
        auto count = std::min(frames, chunk);
        if (warm_remaining_)
            count = std::min(count, warm_remaining_);
        else if (fading_)
            count = std::min(count, fade_frames_ - position_);
        auto src = in.empty() ? in : in.first(count * inputs);
        auto dst = out.first(count * outputs);
        auto& a = slots_[active_];
        auto& b = slots_[partner_];
        detail::EngineAccess::process_interleaved_checked(a.engine, src, dst, count);
        detail::EngineAccess::process_interleaved_checked(b.engine, src, scratch_, count);
        for (std::size_t f = 0; f < count; ++f) {
            const double mix =
                fading_ ? static_cast<double>(++position_) / static_cast<double>(fade_frames_) : 0.;
            for (std::size_t ch = 0; ch < outputs; ++ch) {
                auto i = f * outputs + ch;
                double value = dst[i] * a.gain;
                if (fading_)
                    value = std::lerp(value, scratch_[i] * b.gain, mix);
                dst[i] = static_cast<float>(value);
            }
        }
        if (warm_remaining_) {
            warm_remaining_ -= count;
            // Commit at the exact boundary, including when the next
            // callback brings a request on the first frame of the fade.
            fading_ = !warm_remaining_ && play_requested_ && requested_ == partner_;
        } else if (position_ == fade_frames_) {
            std::swap(active_, partner_);
            position_ = 0;
            fading_ = false;
        }
        if (!in.empty())
            in = in.subspan(src.size());
        out = out.subspan(dst.size());
        frames -= count;
    }
    return true;
}
} // namespace convolver
