// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-4: what native.replacement and native.pair share: playing a
// HostProcessor in callbacks with events between them, and what it should
// play, made of processors that were never interrupted, one for each filter.
// Nothing allocates on the audio thread.
#pragma once
#include "audio_thread_allocation.hpp"
#include "convolver/host.hpp"
#include "require.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <functional>
#include <limits>
#include <optional>
#include <random>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace convolver::test {
constexpr int rate = 8000; // The longest wait is then 24,000 frames.
constexpr std::size_t fade = 43, ramp = 11, longest = 3 * rate;
inline double worst = 0;

struct Event {
    std::size_t frame;
    std::function<void(HostProcessor&)> run;
};
constexpr std::array<std::size_t, 6> divisions{1, 61, 64, 512, 4096, 0};
template <std::size_t channels>
auto play_channels(HostProcessor& host, const std::array<std::span<const float>, channels>& input,
                   std::size_t callback, const std::vector<Event>& events) {
    const auto frames = input.front().size();
    std::array<std::vector<float>, channels> output;
    for (auto& channel : output)
        channel.resize(frames);
    // Zero chooses an irregular sequence, including both sides of the
    // processor's scratch boundary. Only events split a scheduled callback.
    constexpr std::array<std::size_t, 8> irregular{17, 1023, 1, 1025, 61, 4096, 3, 128};
    std::size_t call = 0;
    auto next = events.begin();
    for (std::size_t at = 0; at < frames;) {
        for (; next != events.end() && next->frame == at; ++next)
            next->run(host);
        const auto block = callback ? callback : irregular[call++ % irregular.size()];
        auto n = std::min(block, frames - at);
        if (next != events.end())
            n = std::min(n, next->frame - at);
        std::array<const float*, channels> in;
        std::array<float*, channels> out;
        for (std::size_t c = 0; c < channels; ++c) {
            in[c] = input[c].data() + at;
            out[c] = output[c].data() + at;
        }
        audio_thread = true;
        const bool ok = host.process(in, out, n);
        audio_thread = false;
        require(ok, "the processor refused a callback");
        for (std::size_t c = 0; c < channels; ++c) {
            const bool quiet = std::all_of(out[c], out[c] + n, [](float v) { return v == 0; });
            if (quiet != bool(host.silent_outputs() & (1ULL << c)))
                throw std::runtime_error("wrong silence flag at frame " + std::to_string(at) +
                                         ", channel " + std::to_string(c));
        }
        at += n;
    }
    require(next == events.end(), "unplayed event");
    return output;
}
inline std::vector<float> play(HostProcessor& host, const std::vector<float>& input,
                               std::size_t callback, const std::vector<Event>& events = {}) {
    return std::move(play_channels<1>(host, {input}, callback, events).front());
}
inline std::vector<float> noise(std::size_t frames, unsigned seed = 1) {
    std::mt19937 random(seed);
    std::uniform_real_distribution<float> sample(-.5f, .5f);
    std::vector<float> v(frames);
    for (auto& x : v)
        x = sample(random);
    return v;
}
inline Configuration mono(std::vector<float> impulse) {
    return {rate, 1, 1, 0, {}, {}, {{std::move(impulse), {{0, 1}}, {{0, 1}}}}};
}
// A decay of `taps` frames, its first and last taps never zero.
inline Configuration decay(std::size_t taps, unsigned seed) {
    auto h = noise(taps, seed);
    for (std::size_t i = 0; i < taps; ++i)
        h[i] *= .2f * std::exp(-4.f * static_cast<float>(i) / static_cast<float>(taps));
    h.front() = .5f;
    h.back() = .01f;
    return mono(std::move(h));
}
inline HostPlayback playback(const Configuration& c, std::optional<HostSettings> settings = {}) {
    auto p = filter_playback(c);
    p.settings = settings;
    return p;
}
inline Event replaced(std::size_t frame, const Configuration& c,
                      std::optional<HostSettings> settings = {}) {
    return {frame, [c, settings](HostProcessor& h) { h.replace(playback(c, settings)); }};
}
struct Side {
    Configuration filter;
    HostSettings settings{};
};
inline std::vector<float> uninterrupted(const Side& s, const std::vector<float>& input,
                                        std::size_t callback = 64) {
    HostProcessor host(filter_playback(s.filter), callback, s.settings);
    return play(host, input, callback);
}
// `before` until `heard`, the crossfade, then `after`.
inline std::vector<double> joined(const std::vector<float>& before, const std::vector<float>& after,
                                  std::size_t heard) {
    std::vector<double> v(before.size());
    for (std::size_t t = 0; t < v.size(); ++t) {
        const double blend =
            t < heard ? 0 : static_cast<double>(std::min(t - heard + 1, fade)) / fade;
        v[t] = (1 - blend) * before[t] + blend * after[t];
    }
    return v;
}
inline void close(const std::vector<float>& output, const std::vector<double>& expected,
                  const std::string& what, std::size_t from = 0) {
    for (std::size_t t = from; t < output.size(); ++t) {
        const double error = std::abs(output[t] - expected[t]);
        worst = std::max(worst, std::isfinite(error) ? error : 1);
        if (!(error < 2e-6))
            throw std::runtime_error(what + ": frame " + std::to_string(t) + " is " +
                                     std::to_string(output[t]) + ", expected " +
                                     std::to_string(expected[t]));
    }
}
// ROBUST-74: same input, frame numbers and reference at every division.
// Rebuild the processor too, so its scratch size varies with the host.
inline void replay(const Side& start, const std::vector<float>& input,
                   const std::vector<Event>& events, const std::vector<double>& expected,
                   const std::string& what, std::size_t slot = 0) {
    require(expected.size() == input.size(), "incomplete reference");
    for (const auto size : divisions) {
        const auto name = what + ", callback " + (size ? std::to_string(size) : "irregular");
        HostProcessor host(filter_playback(start.filter), size ? size : 4096, start.settings);
        close(play(host, input, size, events), expected, name);
        require(!host.faults_since_clear() && host.playing_slot() == slot && !host.waiting_frames(),
                name + ": fault, wrong slot or still waiting");
    }
}
inline HostSettings with(double gain_db, double mix = 1, std::size_t latency = 0,
                         GainMode mode = GainMode::set) {
    return {gain_db, mix, latency, mode};
}
} // namespace convolver::test
