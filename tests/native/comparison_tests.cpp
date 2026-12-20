// SPDX-License-Identifier: GPL-2.0-or-later
#include "audio_thread_allocation.hpp"
#include "cases.hpp"
#include "comparison.hpp"
#include "require.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <span>
#include <utility>

using namespace convolver;
namespace {
using test::require;
Configuration mono(float value) {
    return {48000, 1, 1, 0, {}, {}, {{{value}, {{0, 1}}, {{0, 1}}}}};
}
void loudness() {
    auto c = mono(.5f);
    c.paths.push_back(c.paths[0]);
    require(std::abs(*pink_level_db(c)) < 1e-9, "paths on the same pair must sum");
    c.paths[1].outputs[0].gain = -1;
    require(!pink_level_db(c), "opposite routes did not cancel");
    c.input_channels = 2;
    c.paths[1].inputs[0].channel = 1;
    require(std::abs(*pink_level_db(c) + 10 * std::log10(2.)) < 1e-8, "independent inputs");
    c.output_channels = 2;
    c.paths[1].outputs[0].channel = 1;
    require(std::abs(*pink_level_db(c) + 10 * std::log10(2.)) < 1e-8, "equally weighted outputs");
    require(!pink_level_db(mono(.000001f)), "silent level");
}
double k_power(double omega) {
    const auto power = [&](double a, double b, double d) {
        return std::pow(b + (a + d) * std::cos(omega), 2) + std::pow((a - d) * std::sin(omega), 2);
    };
    return power(1.53512485958697, -2.69169618940638, 1.19839281085285) /
           power(1, -1.69065929318241, .73248077421585) * power(1, -2, 1) /
           power(1, -1.99004745483398, .99007225036621);
}
void direct() {
    // Independently integrate a two-tap comb at 0.1 Hz by its closed
    // form, with the two K sections evaluated as real power ratios.
    auto c = mono(1);
    c.paths[0].impulse.resize(49);
    c.paths[0].impulse.back() = -1;
    double ref = 0, wet = 0;
    for (int i = 200; i <= 200000; ++i) {
        double omega = 2 * std::numbers::pi * (i * .1) / 48000;
        double w = k_power(omega) / i;
        ref += w;
        wet += w * (2 - 2 * std::cos(48 * omega));
    }
    const auto expected = 10 * std::log10(wet / ref);
    for (int rate : {48000, 96000}) {
        c.sample_rate = rate;
        c.paths[0].impulse.assign(static_cast<std::size_t>(rate / 1000) + 1, 0);
        c.paths[0].impulse.front() = 1;
        c.paths[0].impulse.back() = -1;
        const double error = std::abs(*pink_level_db(c) - expected);
        std::cout << rate << " Hz, level error " << error << " dB\n";
        require(error < .01, "pink-noise oracle");
    }
}
void long_matching() {
    // A 1 ms comb and the same comb at twice the level at the very
    // end of a 30 s reverb. Delay changes phase only. Losing the end
    // makes the second filter silent. Ignoring interference between
    // its taps changes the measured power.
    auto a = mono(.25f), b = mono(0);
    a.paths.front().impulse.resize(49);
    a.paths.front().impulse.back() = -.25f;
    auto& taps = b.paths.front().impulse;
    taps.resize(30 * 48000);
    taps[taps.size() - 49] = .5f;
    taps.back() = -.5f;
    std::array<ComparisonFilter, 2> filters{{{a}, {b}}};
    PreparedComparison bank(filters, true);
    require(bank.offset_db(0) == 0 && bank.offset_db(1).has_value(), "lost the long filter");
    // As in direct(), the short and long grids approximate the same integral.
    const double error = std::abs(*bank.offset_db(1) + 20 * std::log10(2.));
    std::cout << "30 s delayed comb, matching error " << error << " dB\n";
    require(error < .01, "30 s matching changed the comb level");
}
void folded_comb() {
    // The taps are one FFT buffer apart. Folding without the phase
    // rotation would cancel them. For the 2^23-point grid their exact
    // power repeats 0, 2, 4, 2. Sum those bins independently.
    auto c = mono(1);
    auto& h = c.paths.front().impulse;
    h.resize(30 * 96000);
    c.sample_rate = 96000;
    h[1u << 21] = -1;
    const auto level = pink_level_db(c);
    require(level.has_value(), "folded long comb cancelled");
    constexpr double spacing = 96000. / (1u << 23);
    constexpr double powers[] = {0, 2, 4, 2};
    double reference = 0, wet = 0;
    for (unsigned i = 1; i * spacing <= 20000; ++i) {
        const double hz = i * spacing;
        if (hz < 20)
            continue;
        const double weight = k_power(2 * std::numbers::pi * hz / 48000) / hz;
        reference += weight;
        wet += weight * powers[i % 4];
    }
    const double error = std::abs(*level - 10 * std::log10(wet / reference));
    std::cout << "96 kHz folded comb, level error " << error << " dB\n";
    require(error < 1e-8, "long comb lost spectral power");
}
void rotation_direction() {
    // Taps a quarter of an FFT buffer apart: the power 2 + 2 cos(2 pi b / 16)
    // differs between bins 4k + r and 4k - r, so a rotation the wrong way, or
    // a mirrored bin mapping, puts the weights on the wrong bins.
    auto c = mono(1);
    auto& h = c.paths.front().impulse;
    h.resize(30 * 96000);
    c.sample_rate = 96000;
    h[1u << 19] = 1;
    const auto level = pink_level_db(c);
    require(level.has_value(), "quarter-spaced long comb cancelled");
    constexpr double spacing = 96000. / (1u << 23);
    double reference = 0, wet = 0;
    for (unsigned i = 1; i * spacing <= 20000; ++i) {
        const double hz = i * spacing;
        if (hz < 20)
            continue;
        const double weight = k_power(2 * std::numbers::pi * hz / 48000) / hz;
        reference += weight;
        wet += weight * (2 + 2 * std::cos(2 * std::numbers::pi * (i % 16) / 16));
    }
    const double error = std::abs(*level - 10 * std::log10(wet / reference));
    std::cout << "96 kHz quarter-spaced comb, level error " << error << " dB\n";
    require(error < 1e-8, "long comb's bins rotated the wrong way");
}
void matching() {
    auto a = mono(.25f), b = mono(.5f), silent = mono(0);
    std::array<ComparisonFilter, 3> filters{{{a}, {b}, {silent}}};
    PreparedComparison bank(filters, true);
    require(bank.offset_db(0) == 0 && !bank.offset_db(2), "quietest or silent adjustment");
    require(std::abs(*bank.offset_db(1) + 20 * std::log10(2.)) < 1e-8, "loud filter");
    std::array<float, 513> in{}, out{};
    in.fill(1);
    require(bank.select(1) && !bank.select(3), "selection");
    require(bank.process(in, out, in.size()), "matched render");
    for (auto sample : out)
        require(sample == .25f, "matched fade changed level");
    filters[1].gain_db = -12;
    PreparedComparison cut(filters, true);
    require(cut.offset_db(1) == 0 && *cut.offset_db(0) < -5.97, "effective gain ignored");
    PreparedComparison off(filters);
    require(!off.offset_db(0) && !off.offset_db(1), "matching should start off");
    require(!off.process(in, out, in.size() + 1), "short buffers");
    b.sample_rate = 44100;
    try {
        PreparedComparison invalid(filters);
    } catch (const std::invalid_argument&) {
        return;
    }
    require(false, "accepted different rates");
}
void switching() {
    auto a = mono(.25f), b = mono(-.5f);
    std::array<ComparisonFilter, 2> filters{{{a}, {b}}};
    for (std::size_t block : {1u, 77u, 600u}) {
        PreparedComparison bank(filters, true);
        std::array<float, 540> in{}, out{};
        in.fill(1);
        audio_thread = true;
        bool ok = bank.select(1) && bank.process(in, out, 1) && bank.select(0);
        for (std::size_t i = 1; i < in.size(); i += block)
            ok = ok && bank.process(std::span(in).subspan(i), std::span(out).subspan(i),
                                    std::min(block, in.size() - i));
        audio_thread = false;
        require(ok, "switch during fade");
        for (std::size_t i = 0; i < out.size(); ++i) {
            auto n = std::min(i + 1, std::size_t{512});
            const auto expected = .25 - .5 * static_cast<double>(std::min(n, 512 - n)) / 256;
            require(out[i] == expected, "wrong switch sample");
        }
    }
}
// Renders `in` in blocks of `block` frames under the allocation guard,
// selecting each slot at its frame, in order.
template <std::size_t N>
bool render(PreparedComparison& bank, const std::array<float, N>& in, std::array<float, N>& out,
            std::size_t block, std::span<const std::pair<std::size_t, std::size_t>> selections) {
    std::size_t at = 0;
    const auto play = [&](std::size_t end) {
        while (at < end) {
            const auto frames = std::min(block, end - at);
            if (!bank.process(std::span(in).subspan(at), std::span(out).subspan(at), frames))
                return false;
            at += frames;
        }
        return true;
    };
    audio_thread = true;
    bool ok = true;
    for (const auto& [frame, slot] : selections)
        ok = ok && play(frame) && bank.select(slot);
    ok = ok && play(N);
    audio_thread = false;
    return ok;
}
// One tap of -0.25 whose whole tail, 4,800 frames, is input and output delay.
Configuration late() {
    auto b = mono(-.25f);
    b.input_delays = {101};
    b.output_delays = {4699};
    return b;
}
// Symmetric FIR with early energy and a late echo. Starting the fade at the
// centre tap would still lose the echo.
Configuration linear_phase() {
    auto a = mono(.125f);
    a.paths[0].impulse.resize(2049);
    a.paths[0].impulse[1024] = .5f;
    a.paths[0].impulse.back() = .125f;
    return a;
}
// Each side needs samples from before the selection, even on a return.
// A cold start, a reset on selection or a wait for the tail all fail here.
void continuous() {
    auto a = mono(.25f), b = late(), c = mono(1);
    a.input_delays = {1024};
    std::array<ComparisonFilter, 3> filters{{{a}, {b}, {c}}};
    std::array<float, 7000> in{}, out{};
    for (std::size_t i = 0; i < in.size(); ++i)
        in[i] = static_cast<float>(i % 29 + 1) / 32;
    const std::array<std::pair<std::size_t, std::size_t>, 2> selections{{{5001, 1}, {6001, 0}}};
    for (std::size_t size : {2u, 3u})
        for (std::size_t block : {1u, 77u, 600u}) {
            PreparedComparison bank(std::span{filters}.first(size), true);
            require(render(bank, in, out, block, selections), "continuous comparison failed");
            for (std::size_t i = 0; i < in.size(); ++i) {
                const double x = i < 1024 ? 0 : .25 * in[i - 1024];
                const double y = i < 4800 ? 0 : -.25 * in[i - 4800];
                const double mix = i < 5001   ? 0
                                   : i < 5257 ? static_cast<double>(i - 5000) / 256
                                   : i < 6001 ? 1
                                   : i < 6257 ? static_cast<double>(6256 - i) / 256
                                              : 0;
                require(out[i] == x * (1 - mix) + y * mix, "pair lost history or delayed a fade");
            }
        }
}
void long_tail() {
    // One impulse before the switch. The partner alone has echoes at
    // the end of a ten-second response, one per output, 17 frames apart.
    auto a = mono(1), b = mono(0);
    a.output_channels = b.output_channels = 2;
    b.paths.front().impulse.resize(480000);
    b.paths.front().impulse.back() = .5f;
    b.paths.push_back({{-.25f}, {{0, 1}}, {{1, 1}}});
    b.output_delays = {0, 479982};
    std::array<ComparisonFilter, 2> filters{{{a}, {b}}};
    PreparedComparison bank(filters);
    std::array<float, 1> impulse{1};
    std::array<float, 2> first{};
    std::vector<float> tail(2 * 480000);
    audio_thread = true;
    const bool ok = bank.process(impulse, first, 1) && bank.select(1) &&
                    bank.process({}, tail, 1) && !bank.compare_with(1) &&
                    bank.process({}, std::span(tail).subspan(2), 479999);
    audio_thread = false;
    require(ok, "failed to drain comparison pair");
    // Allow FFT roundoff within 2e-5 of the peak. The pure delay is exact.
    require(std::abs(tail[2 * 479998] - .5f) < 1e-5f && tail[2 * 479981 + 1] == -.25f,
            "lost a delayed channel or the end of a reverb");
}
void delayed() {
    // From the fade's first frame a request waits for the fade to end, the
    // newest winning: a return to A asked for on that frame waits, and C
    // replaces it, whether asked for one frame later or on the fade's last
    // frame.
    auto a = mono(.25f), b = late(), c = mono(.5f);
    std::array<ComparisonFilter, 3> filters{{{a}, {b}, {c}}};
    for (std::size_t request : {4801u, 5055u})
        for (std::size_t block : {1u, 77u, 600u}) {
            PreparedComparison bank(filters, false, 2);
            std::array<float, 5400> in{}, out{};
            in.fill(1);
            const std::array<std::pair<std::size_t, std::size_t>, 3> selections{
                {{0, 1}, {4800, 0}, {request, 2}}};
            require(render(bank, in, out, block, selections), "rapid delayed selections");
            for (std::size_t i = 0; i < out.size(); ++i) {
                const double expected = i < 4800   ? .25
                                        : i < 5056 ? .25 - .5 * static_cast<double>(i - 4799) / 256
                                        : i < 5312
                                            ? -.25 + .75 * static_cast<double>(i - 5055) / 256
                                            : .5;
                require(out[i] == expected, "delayed switch lost audio or moved a fade");
            }
        }
}
void cancelled() {
    // Returning to the playing slot during B's warm-up, as late as its last
    // warm-up frame, cancels the switch: the output is the playing engine's,
    // bit for bit, as if B had never been selected.
    auto a = linear_phase(), b = late();
    std::array<ComparisonFilter, 3> filters{{{a}, {b}, {a}}};
    std::array<float, 6400> in{}, reference{}, out{};
    for (std::size_t i = 0; i < in.size(); ++i)
        in[i] = static_cast<float>(i % 31) / 32;
    Engine(a).process(in, reference, in.size());
    for (std::size_t request : {1001u, 5799u})
        for (std::size_t block : {1u, 77u, 600u}) {
            PreparedComparison bank(filters, false, 2);
            const std::array<std::pair<std::size_t, std::size_t>, 2> selections{
                {{1000, 1}, {request, 0}}};
            require(render(bank, in, out, block, selections), "cancelled switch");
            require(out == reference, "a cancelled switch changed the output");
        }
}
void replaced() {
    // Selecting C during B's warm-up, as late as its last warm-up frame,
    // starts C's warm-up there. B is never heard and A plays at full level
    // until C's 2,000-frame warm-up ends.
    auto a = mono(.25f), b = late(), c = mono(.5f);
    c.input_delays = {50};
    c.output_delays = {1950};
    std::array<ComparisonFilter, 3> filters{{{a}, {b}, {c}}};
    for (std::size_t request : {1000u, 4799u})
        for (std::size_t block : {1u, 77u, 600u}) {
            PreparedComparison bank(filters, false, 2);
            std::array<float, 7400> in{}, out{};
            in.fill(1);
            const std::array<std::pair<std::size_t, std::size_t>, 2> selections{
                {{0, 1}, {request, 2}}};
            require(render(bank, in, out, block, selections), "replaced switch");
            const auto fade = request + 2000;
            for (std::size_t i = 0; i < out.size(); ++i) {
                const double expected = i < fade ? .25
                                        : i < fade + 256
                                            ? .25 + .25 * static_cast<double>(i - fade + 1) / 256
                                            : .5;
                require(out[i] == expected, "replaced switch played B or moved C's fade");
            }
        }
}
void candidate() {
    auto a = mono(.25f), b = mono(.5f), c = late();
    std::array<ComparisonFilter, 3> filters{{{a}, {b}, {c}}};
    for (std::size_t invalid : {0u, 3u}) {
        try {
            PreparedComparison bank(filters, false, invalid);
        } catch (const std::invalid_argument&) {
            continue;
        }
        require(false, "accepted a missing or already playing initial partner");
    }
    for (std::size_t play : {2000u, 6000u})
        for (std::size_t block : {1u, 77u, 600u}) {
            PreparedComparison bank(filters);
            std::array<float, 7000> in{}, out{};
            in.fill(1);
            audio_thread = true;
            bool ok = bank.process(in, out, 100) && !bank.compare_with(0) &&
                      !bank.compare_with(3) && bank.compare_with(2);
            audio_thread = false;
            require(ok, "choose a candidate without playing it");
            // Relative to the choice. Play before ready waits only for the
            // remaining history. Play afterwards must fade immediately.
            const std::array<std::pair<std::size_t, std::size_t>, 1> selections{{{play, 2}}};
            require(render(bank, in, out, block, selections), "play the chosen candidate");
            const auto fade = std::max<std::size_t>(4800, play);
            for (std::size_t i = 0; i < out.size(); ++i) {
                const double expected = i < fade ? .25
                                        : i < fade + 256
                                            ? .25 - .5 * static_cast<double>(i - fade + 1) / 256
                                            : -.25;
                require(out[i] == expected, "candidate played by itself or lost its history");
            }
        }
}
void identical() {
    auto a = linear_phase();
    std::array<ComparisonFilter, 2> filters{{{a}, {a}}};
    std::array<float, 6000> in{}, reference{}, out{};
    for (std::size_t i = 0; i < in.size(); ++i)
        in[i] = static_cast<float>(i % 31) / 32;
    Engine(a).process(in, reference, in.size());
    for (std::size_t block : {1u, 77u, 600u}) {
        PreparedComparison bank(filters);
        std::size_t at = 0;
        for (std::size_t end : {2501u, 6000u}) {
            while (at < end) {
                const auto n = std::min(block, end - at);
                require(bank.process(std::span(in).subspan(at), std::span(out).subspan(at), n),
                        "linear-phase render");
                at += n;
            }
            if (at == 2501) {
                require(std::equal(out.begin(), out.begin() + 2501, reference.begin()),
                        "unmatched unity slot changed engine output");
                require(bank.select(1), "identical slot refused");
            }
        }
        require(out == reference, "identical switch changed the uninterrupted signal");
    }
}
void reset_limit() {
    auto a = mono(1);
    a.output_channels = 32;
    a.paths.front().impulse.resize(131072);
    a.paths.front().impulse.back() = 1;
    // No reset can occur with just the continuous pair.
    std::array<ComparisonFilter, 3> filters{{{a}, {a}, {a}}};
    PreparedComparison pair(std::span{filters}.first(2), false);
    try {
        PreparedComparison bank(filters);
    } catch (const std::length_error&) {
        return;
    }
    require(false, "admitted a multi-megabyte output ring reset");
}
void invalid_buffers() {
    auto a = mono(.25f), b = mono(-.25f);
    std::array<ComparisonFilter, 2> filters{{{a}, {b}}};
    PreparedComparison bank(filters);
    std::array<float, 601> in{}, out{};
    in.fill(1);
    out.fill(7);
    in[511] = std::numeric_limits<float>::quiet_NaN();
    audio_thread = true;
    bool ok = bank.select(1) && !bank.process(in, out, 600);
    in[511] = std::numeric_limits<float>::infinity();
    ok = ok && !bank.process(in, out, 600);
    in[511] = 1;
    // Overlap only across chunks must also be refused before writing.
    ok = ok && !bank.process(in, std::span(in).subspan(300), 301) && !bank.process(in, in, 1);
    audio_thread = false;
    require(ok && out.front() == 7 && in[300] == 1, "invalid input partially processed");
    require(bank.process(in, out, 1) && out.front() == .25f - .5f / 256,
            "invalid call advanced the switch");
}
} // namespace
int main() {
    return test::run_cases({{"routing", loudness},
                            {"direct", direct},
                            {"matching", matching},
                            {"long_matching", long_matching},
                            {"folded_comb", folded_comb},
                            {"rotation_direction", rotation_direction},
                            {"switching", switching},
                            {"continuous", continuous},
                            {"candidate", candidate},
                            {"long_tail", long_tail},
                            {"delayed", delayed},
                            {"cancelled", cancelled},
                            {"replaced", replaced},
                            {"identical", identical},
                            {"reset_limit", reset_limit},
                            {"invalid_buffers", invalid_buffers}},
                           [] { audio_thread = false; })
               ? 1
               : 0;
}
