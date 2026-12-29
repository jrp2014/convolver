// SPDX-License-Identifier: GPL-2.0-or-later
#include "combine.hpp"
#include "advice.hpp"
#include "attenuation.hpp"
#include "config_parse.hpp"
#include "routed_kernels.hpp"
#include "third_party/ooura/fftsg_double.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace convolver::detail {
namespace {
// What one input adds to one output: silence for `start` frames, then taps.
struct Response {
    std::size_t input = 0, output = 0, start = 0;
    std::vector<double> taps;
    [[nodiscard]] std::size_t frames() const {
        return start + taps.size();
    }
};
[[noreturn]] void too_large(const std::string& what, const std::string& limit) {
    throw AdvisedError<std::runtime_error>(
        {.problem = "the combined filter would be too large",
         .cause = "It would have " + what + ", and Convolver loads at most " + limit + ".",
         .fix = "Use shorter IR files (trim their silent ends), or combine fewer channels at a "
                "time."});
}
[[noreturn]] void too_many_taps(std::size_t paths, std::size_t taps) {
    too_large(std::to_string(paths) + (paths == 1 ? " path" : " paths") + " of up to " +
                  std::to_string(taps) + " taps",
              std::to_string(max_decoded_samples) + " taps in all");
}
// The response of each input at each output that `c` joins it to.
std::vector<Response> responses(const Configuration& c, bool last) {
    const auto delay = [](const std::vector<std::size_t>& delays, std::size_t channel) {
        return delays.empty() ? 0 : delays[channel];
    };
    std::vector<Response> result;
    std::size_t total = 0;
    visit_kernels(c, [&](std::size_t o, std::size_t i, std::size_t length, const auto& tap) {
        // One path may join every input to every output.
        total += length;
        if (total > max_decoded_samples)
            too_many_taps(result.size() + 1, length);
        Response r{i, o, delay(c.input_delays, i) + (last ? 0 : delay(c.output_delays, o)), {}};
        r.taps.reserve(length);
        for (std::size_t n = 0; n < length; ++n)
            r.taps.push_back(tap(n));
        result.push_back(std::move(r));
    });
    return result;
}

// Convolutions in double precision: a direct sum where one side has few taps
// that are not zero (a gain, a delay, a short filter), which keeps an exact
// zero exact, and otherwise one transform of both sides whole.
class Convolver {
  public:
    // Adds a * b to `to`, which has room for all a.size() + b.size() - 1.
    void add(std::span<const double> a, std::span<const double> b, std::span<double> to) {
        // Silence at either end stays silence, and is not worth transforming.
        to = to.subspan(trim(a) + trim(b));
        if (a.empty() || b.empty())
            return;
        const auto taps = [](std::span<const double> h) {
            return h.size() - static_cast<std::size_t>(std::ranges::count(h, 0.0));
        };
        auto few = taps(a);
        if (const auto other = taps(b); other < few) {
            few = other;
            std::swap(a, b);
        }
        const auto length = a.size() + b.size() - 1;
        const auto n = std::max<std::size_t>(4, std::bit_ceil(length));
        // About where the direct sum stops being the faster of the two.
        if (few * b.size() <= 4 * n * static_cast<std::size_t>(std::bit_width(n))) {
            for (std::size_t i = 0; i < a.size(); ++i)
                if (a[i] != 0)
                    for (std::size_t k = 0; k < b.size(); ++k)
                        to[i + k] += a[i] * b[k];
            return;
        }
        auto x = transformed(a, n);
        const auto y = transformed(b, n);
        x[0] *= y[0];
        x[1] *= y[1];
        for (std::size_t k = 2; k < n; k += 2) {
            const double re = x[k] * y[k] - x[k + 1] * y[k + 1];
            x[k + 1] = x[k] * y[k + 1] + x[k + 1] * y[k];
            x[k] = re;
        }
        transform(x, -1);
        const double scale = 2 / static_cast<double>(n);
        for (std::size_t k = 0; k < length; ++k)
            to[k] += x[k] * scale;
    }

  private:
    // Drops the zeros at both ends, and returns how many were at the start.
    static std::size_t trim(std::span<const double>& h) {
        const auto sounds = [](double v) { return v != 0; };
        const auto first = std::ranges::find_if(h, sounds);
        const auto last = std::find_if(h.rbegin(), h.rend(), sounds).base();
        const auto start = static_cast<std::size_t>(first - h.begin());
        h = first < last ? h.subspan(start, static_cast<std::size_t>(last - first))
                         : std::span<const double>{};
        return h.empty() ? 0 : start;
    }
    std::vector<double> transformed(std::span<const double> h, std::size_t n) {
        std::vector<double> data(n);
        std::ranges::copy(h, data.begin());
        transform(data, 1);
        return data;
    }
    void transform(std::vector<double>& data, int direction) {
        const auto n = data.size();
        if (twiddles_.size() != n / 2) {
            twiddles_.assign(n / 2, 0);
            bits_.assign(
                3 + static_cast<std::size_t>(std::ceil(std::sqrt(static_cast<double>(n) / 2))), 0);
        }
        ooura_double::rdft(static_cast<int>(n), direction, data.data(), bits_.data(),
                           twiddles_.data());
    }
    std::vector<double> twiddles_;
    std::vector<int> bits_;
};

// `first` followed by `second`, response by response.
std::vector<Response> follow(const std::vector<Response>& first,
                             const std::vector<Response>& second, Convolver& convolver) {
    using Term = std::pair<const Response*, const Response*>;
    std::map<std::pair<std::size_t, std::size_t>, std::vector<Term>> pairs; // By output, input.
    for (const auto& b : second)
        for (const auto& a : first)
            if (a.output == b.input) {
                pairs[{b.output, a.input}].emplace_back(&a, &b);
                if (pairs.size() > max_filter_paths)
                    too_large("more than " + std::to_string(max_filter_paths) +
                                  " paths from an input to an output",
                              std::to_string(max_filter_paths));
            }
    // Before any of them is worked out: the longest, for every pair.
    std::vector<Response> result;
    std::size_t longest = 0;
    for (const auto& [ends, terms] : pairs) {
        Response r{ends.second, ends.first, std::numeric_limits<std::size_t>::max(), {}};
        std::size_t end = 0;
        for (const auto& [a, b] : terms) {
            r.start = std::min(r.start, a->start + b->start);
            end = std::max(end, a->frames() + b->frames() - 1);
        }
        longest = std::max(longest, end);
        if (longest > max_decoded_samples / pairs.size())
            too_many_taps(pairs.size(), longest);
        r.taps.resize(end - r.start);
        result.push_back(std::move(r));
    }
    auto at = result.begin();
    for (const auto& [ends, terms] : pairs) {
        for (const auto& [a, b] : terms)
            convolver.add(a->taps, b->taps,
                          std::span(at->taps).subspan(a->start + b->start - at->start));
        ++at;
    }
    return result;
}
float rounded(double tap) {
    if (!(std::abs(tap) <= std::numeric_limits<float>::max()))
        throw AdvisedError<std::runtime_error>(
            {.problem = "the combined filter has a tap too large for a 32-bit float",
             .cause = "The filters' gains multiply, and here they pass about 770 dB.",
             .fix = "Check how the IR files are scaled."});
    return static_cast<float>(tap);
}
} // namespace

Configuration combine(std::span<const Configuration> filters) {
    if (filters.size() < 2)
        throw std::invalid_argument("combine() needs two filters or more");
    for (const auto& f : filters)
        validate_configuration(f);
    for (std::size_t k = 1; k < filters.size(); ++k)
        if (filters[k].sample_rate != filters[0].sample_rate ||
            filters[k].input_channels != filters[k - 1].output_channels)
            throw std::invalid_argument("combine() needs filters that fit one another");
    Convolver convolver;
    auto series = responses(filters[0], false);
    for (std::size_t k = 1; k < filters.size(); ++k)
        series = follow(series, responses(filters[k], k + 1 == filters.size()), convolver);

    const auto& last = filters.back();
    Configuration result;
    result.sample_rate = last.sample_rate;
    result.input_channels = filters.front().input_channels;
    result.output_channels = last.output_channels;
    result.channel_mask = last.channel_mask;
    result.input_delays.resize(result.input_channels);
    result.output_delays = last.output_delays;
    result.output_delays.resize(result.output_channels);
    std::size_t frames = 0;
    for (const auto& r : series)
        frames = std::max(frames, r.frames());
    for (const auto& r : series) {
        FilterPath path{std::vector<float>(frames), {{r.input, 1}}, {{r.output, 1}}};
        std::ranges::transform(r.taps, path.impulse.begin() + static_cast<std::ptrdiff_t>(r.start),
                               rounded);
        result.paths.push_back(std::move(path));
    }
    if (plays_silence(result))
        throw AdvisedError<std::runtime_error>(
            {.problem = "the combined filter would be silent",
             .cause = "No sound gets through all of them: one plays only on outputs that the "
                      "next does not use as inputs, or an IR file is silent.",
             .fix = "Check the order of the filters and their routes (convolver --inspect shows "
                    "both)."});
    return result;
}
} // namespace convolver::detail
