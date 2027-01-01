// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-10: HostProcessor's settings (gain and mix), checked against the
// direct double-precision oracle, sample by sample through their ramps, and
// without allocation on the audio thread.
#include "audio_thread_allocation.hpp"
#include "cases.hpp"
#include "comma_locale.hpp"
#include "convolver/host.hpp"
#include "host_activation.hpp"
#include "host_log.hpp"
#include "oracle.hpp"
#include "require.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <new>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

using namespace convolver;
namespace {
using ::convolver::test::require;
double worst_relative = 0; // The worst oracle error, relative to the case's output peak.
std::string worst_case;
double worst_mode_relative = 0; // The same for the Estimated and Clip-safe cases.

// A random filter with cross paths and route gains, as the PERF-5 test uses.
Configuration random_filter(std::mt19937& random, std::size_t inputs, std::size_t outputs,
                            std::size_t taps) {
    std::uniform_real_distribution<float> sample(-.5f, .5f);
    Configuration c{48000, inputs, outputs, 0, {}, {}, {}};
    for (std::size_t o = 0; o < outputs; ++o) {
        FilterPath p;
        p.impulse.resize(taps + random() % 17);
        for (auto& x : p.impulse)
            x = sample(random);
        p.inputs = {{o % inputs, 1}};
        p.outputs = {{o, .5f + sample(random)}};
        c.paths.push_back(std::move(p));
    }
    // One cross path, so channels are not independent.
    FilterPath cross;
    cross.impulse = {.25f, -.125f, .0625f};
    cross.inputs = {{inputs - 1, 1}};
    cross.outputs = {{0, 1}};
    c.paths.push_back(cross);
    return c;
}

// Plays `input` (interleaved) through `host` in callbacks of `callback`
// frames and returns the interleaved output.
std::vector<float> play(HostProcessor& host, const std::vector<float>& input, std::size_t inputs,
                        std::size_t outputs, std::size_t callback) {
    const auto frames = input.size() / inputs;
    const bool mono_sample = inputs == 1 && outputs == 1 && callback == 1;
    std::vector<float> output(frames * outputs);
    std::vector<float> in_block(inputs * callback), out_block(outputs * callback);
    std::vector<const float*> in(inputs);
    std::vector<float*> out(outputs);
    for (std::size_t c = 0; c < inputs; ++c)
        in[c] = in_block.data() + c * callback;
    for (std::size_t c = 0; c < outputs; ++c)
        out[c] = out_block.data() + c * callback;
    for (std::size_t done = 0; done < frames; done += callback) {
        const auto n = std::min(callback, frames - done);
        for (std::size_t t = 0; t < n; ++t)
            for (std::size_t c = 0; c < inputs; ++c)
                in_block[c * callback + t] = input[(done + t) * inputs + c];
        if (mono_sample)
            out_block[0] = 0; // Start each per-sample call with a fresh result.
        audio_thread = true;
        const bool ok = host.process(in, out, n);
        audio_thread = false;
        require(ok, mono_sample ? "per-sample call refused" : "the host refused a callback");
        for (std::size_t t = 0; t < n; ++t)
            for (std::size_t c = 0; c < outputs; ++c)
                output[(done + t) * outputs + c] = out_block[c * callback + t];
    }
    return output;
}

std::vector<float> noise(std::mt19937& random, std::size_t samples) {
    std::uniform_real_distribution<float> sample(-.5f, .5f);
    std::vector<float> v(samples);
    for (auto& x : v)
        x = sample(random);
    return v;
}

// The defaults leave every output sample exactly as before the settings
// existed: the processor built without settings and the one built with the
// default settings agree bit for bit, also through bypass and a replacement.
void defaults_unchanged() {
    std::mt19937 random(0x5e771);
    const auto first = random_filter(random, 2, 2, 300), second = random_filter(random, 2, 2, 200);
    HostProcessor plain(filter_playback(first), 100, default_host_latency);
    HostProcessor set(filter_playback(first), 100, HostSettings{});
    require(set.latency_frames() == default_host_latency, "default latency");
    // Braces mean the default settings, not a latency of 0 (PLUG-60's review).
    require(HostProcessor(filter_playback(first), 100, {}).latency_frames() == default_host_latency,
            "HostProcessor(playback, frames, {}) did not take the default settings");
    const auto input = noise(random, 2 * 3000);
    const std::vector<float> part1(input.begin(), input.begin() + 2000),
        part2(input.begin() + 2000, input.end());
    auto a = play(plain, part1, 2, 2, 100), b = play(set, part1, 2, 2, 100);
    plain.set_bypass(true);
    set.set_bypass(true);
    plain.replace(filter_playback(second));
    set.replace(filter_playback(second));
    auto c = play(plain, part2, 2, 2, 37), d = play(set, part2, 2, 2, 37);
    a.insert(a.end(), c.begin(), c.end());
    b.insert(b.end(), d.begin(), d.end());
    for (std::size_t i = 0; i < a.size(); ++i)
        require(std::bit_cast<std::uint32_t>(a[i]) == std::bit_cast<std::uint32_t>(b[i]),
                "default settings changed sample " + std::to_string(i));
}

// Gain and mix from the first frame, at each latency the plug-ins offer (the
// block size), against the oracle: output c is
// gain * mix * filtered + (1 - mix) * input c delayed by the block size.
void gain_and_mix_against_oracle() {
    std::mt19937 random(0x6a1);
    struct Case {
        std::size_t block, callback;
        double gain_db, mix;
    };
    for (const auto& k : {Case{256, 256, -6, .3}, Case{64, 100, 12, 1}, Case{1024, 333, -40, .75},
                          Case{128, 1, 24, 0}, Case{4096, 4096, -100, .5}, Case{512, 480, -3, .6},
                          Case{2048, 1000, 0, 1}}) {
        const auto c = random_filter(random, 2, 2, 3 * k.block / 2 + 5);
        HostSettings s;
        s.gain_db = k.gain_db;
        s.mix = k.mix;
        s.latency = k.block;
        HostProcessor host(filter_playback(c), k.callback, s);
        require(host.latency_frames() == k.block, "block size not used");
        const auto input = noise(random, 2 * (4 * k.block + 700));
        const auto output = play(host, input, 2, 2, k.callback);
        const auto wet = test::oracle(c, input, k.block);
        const double gain = std::pow(10.0, k.gain_db / 20);
        double peak = 0, error = 0;
        const auto frames = input.size() / 2;
        for (std::size_t t = 0; t < frames; ++t)
            for (std::size_t ch = 0; ch < 2; ++ch) {
                const double dry = t >= k.block ? input[(t - k.block) * 2 + ch] : 0;
                const double expected = k.mix * gain * wet[t * 2 + ch] + (1 - k.mix) * dry;
                peak = std::max(peak, std::abs(expected));
                error = std::max(error, std::abs(output[t * 2 + ch] - expected));
            }
        const double relative = error / std::max(peak, 1e-30);
        char label[96];
        std::snprintf(label, sizeof label, "block %zu, callback %zu, gain %g dB, mix %g", k.block,
                      k.callback, k.gain_db, k.mix);
        if (relative > worst_relative) {
            worst_relative = relative;
            worst_case = label;
        }
        require(relative < 2e-6, std::string("gain and mix differ from the oracle: ") + label +
                                     ", relative error " + std::to_string(relative));
    }
}

// jrp's change-scope rule (docs/develop/plugin-contract.md#scope-of-each-change):
// a Gain or Mix change while a long filter plays ramps on the playing filter
// and keeps its history. Once the ramp is over, the output is the new gain
// and mix applied to the filter's whole response to the uninterrupted input,
// and the latency and tail are as before. A change that replaced or reset
// the engine would lose the response to the input before it, which a filter
// four latencies long still sounds.
void settings_keep_history() {
    std::mt19937 random(0x5c0e);
    for (const std::size_t block : {std::size_t(0), std::size_t(256)}) {
        const std::size_t callback = 100, taps = 3000;
        const auto c = random_filter(random, 2, 2, taps);
        HostSettings s;
        s.latency = block;
        HostProcessor host(filter_playback(c), callback, s);
        const auto latency = host.latency_frames();
        const auto tail = host.tail_frames();
        const auto input = noise(random, 2 * 9000);
        const std::size_t at = 4000; // A whole number of callbacks.
        const std::vector<float> first(input.begin(), input.begin() + 2 * at),
            second(input.begin() + 2 * at, input.end());
        auto output = play(host, first, 2, 2, callback);
        host.set_gain_db(-6);
        host.set_mix(.5);
        const auto rest = play(host, second, 2, 2, callback);
        output.insert(output.end(), rest.begin(), rest.end());
        require(host.latency_frames() == latency && host.tail_frames() == tail,
                "a Gain or Mix change altered the latency or tail");
        const auto wet = test::oracle(c, input, block);
        const double gain = std::pow(10.0, -6.0 / 20);
        // The ramp lasts 64 frames at 48 kHz and may end one frame late (PLUG-19).
        const std::size_t settled = at + 64 + 1;
        double peak = 0, error = 0;
        for (std::size_t t = 0; t < input.size() / 2; ++t) {
            if (t >= at && t < settled)
                continue;
            for (std::size_t ch = 0; ch < 2; ++ch) {
                const double dry = t >= latency ? input[(t - latency) * 2 + ch] : 0;
                const double expected =
                    t < at ? wet[t * 2 + ch] : .5 * gain * wet[t * 2 + ch] + .5 * dry;
                peak = std::max(peak, std::abs(expected));
                error = std::max(error, std::abs(output[t * 2 + ch] - expected));
            }
        }
        const double relative = error / std::max(peak, 1e-30);
        const std::string label = "history after a change, latency " + std::to_string(block);
        if (relative > worst_relative) {
            worst_relative = relative;
            worst_case = label;
        }
        require(relative < 2e-6, "a Gain or Mix change lost the filter's history (" + label +
                                     "): relative error " + std::to_string(relative));
    }
}

// A single tap of `tap` on a mono path: output = tap * gain * input after the latency.
Configuration tap_filter(float tap, int rate = 48000) {
    return {rate, 1, 1, 0, {}, {}, {{{tap}, {{0, 1}}, {{0, 1}}}}};
}

// The output for constant input 1 through a one-tap filter, one call per
// sample, so that each frame shows the gain applied to it.
std::vector<float> per_sample(HostProcessor& host, std::size_t frames) {
    return play(host, std::vector<float>(frames, 1.f), 1, 1, 1);
}

// A change of gain or mix ramps linearly over 64 frames, never in one step.
void ramps() {
    HostProcessor host(filter_playback(tap_filter(1)), 1, HostSettings{0, 1, 64});
    per_sample(host, 200); // Past the latency: output 1.
    host.set_gain_db(-20);
    auto out = per_sample(host, 100);
    require(std::abs(out[0] - (1 - .9f / 64)) < 1e-6, "gain ramp does not start at once");
    for (std::size_t t = 1; t < 64; ++t)
        require(std::abs((out[t - 1] - out[t]) - .9f / 64) < 1e-5,
                "gain ramp not linear at frame " + std::to_string(t));
    for (std::size_t t = 63; t < out.size(); ++t)
        require(std::abs(out[t] - std::pow(10.0, -1.0)) < 1e-6, "gain not reached after 64 frames");
    // Mix: constant input, so wet and the delayed dry signal are both 0.1 and 1.
    host.set_mix(0);
    out = per_sample(host, 100);
    for (std::size_t t = 1; t < 64; ++t)
        require(out[t] > out[t - 1] && out[t] - out[t - 1] < .9f / 64 + 1e-5,
                "mix ramp not gradual at frame " + std::to_string(t));
    require(std::abs(out[99] - 1) < 1e-6, "mix 0 should play the dry input");
    // Out-of-range values are clamped.
    host.set_mix(1);
    host.set_gain_db(1000);
    out = per_sample(host, 100);
    require(std::abs(out[99] - std::pow(10.0, 24.0 / 20)) < 1e-4, "gain above +24 dB not clamped");
    host.set_gain_db(std::numeric_limits<double>::quiet_NaN());
    out = per_sample(host, 100);
    require(std::abs(out[99] - 1) < 1e-6, "a gain that is not a number should play 0 dB");
    // After a reset the stream starts again: a new gain applies at once.
    host.set_gain_db(-20);
    host.reset();
    out = per_sample(host, 200);
    require(out[63] == 0 && std::abs(out[64] - std::pow(10.0, -1.0)) < 1e-6,
            "gain after a reset should apply without a ramp");
}

// PLUG-17: the ramps and the crossfade last the same time at every rate:
// 64 and 256 frames at 48 kHz, so 59 and 235 at 44.1 kHz and 128 and 512 at
// 96 kHz. Each ramp's last step reaches its target, and none before.
void ramps_follow_time() {
    struct Rate {
        int hz;
        std::size_t ramp, crossfade;
    };
    for (const auto r : {Rate{44100, 59, 235}, Rate{48000, 64, 256}, Rate{96000, 128, 512}}) {
        const auto at = " at " + std::to_string(r.hz) + " Hz";
        // A gain ramp: the output falls each frame until frame ramp - 1.
        HostProcessor host(filter_playback(tap_filter(1, r.hz)), 1, HostSettings{0, 1, 64});
        per_sample(host, 200);
        host.set_gain_db(-20);
        auto out = per_sample(host, r.ramp + 10);
        for (std::size_t t = 1; t + 1 < r.ramp; ++t)
            require(out[t] < out[t - 1] && out[t] > .1f + 1e-6f,
                    "gain ramp ended early" + at + ", frame " + std::to_string(t));
        require(std::abs(out[r.ramp - 1] - .1f) < 1e-6, "gain ramp not done after its length" + at);
        // Bypass: the output moves from the wet 0.1 to the dry input 1 over
        // the same length (a step a frame, so to within a frame of rounding).
        host.set_bypass(true);
        out = per_sample(host, r.ramp + 10);
        require(out[r.ramp - 3] < 1 - 1e-4f && std::abs(out[r.ramp] - 1) < 1e-5,
                "bypass ramp length" + at);
        host.set_bypass(false);
        per_sample(host, r.ramp + 10);
        // A replacement plays the old filter for one Latency block (64), then
        // crossfades for the rate's crossfade length.
        host.set_gain_db(0);
        per_sample(host, 200);
        host.replace(filter_playback(tap_filter(.5f, r.hz)));
        out = per_sample(host, 64 + r.crossfade + 10);
        require(std::abs(out[63] - 1) < 1e-6,
                "the old filter did not play for the Latency block" + at);
        require(out[64 + r.crossfade - 2] > .5f + 1e-6f &&
                    std::abs(out[64 + r.crossfade - 1] - .5f) < 1e-6,
                "crossfade length" + at);
        host.collect();
    }
}

// PLUG-18, PLUG-19: bypass and mute end exactly at silence or the dry
// signal, at every rate and when a ramp is reversed midway, and do not end
// early. From the external review of 0.8.13: at 176.4 kHz a summed float step
// left about 2.4e-6 of unit input (-112 dB) for one frame after the ramp's 235
// frames. jrp (5 November 2026): that frame is inaudible, so the endpoint may
// come one frame after the ramp's last; reported latency and channel
// alignment have no such allowance.
void ramp_endpoints() {
    for (const int hz : {8000, 44100, 48000, 96000, 176400, 192000, 352800, 768000}) {
        const auto at = " at " + std::to_string(hz) + " Hz";
        const std::size_t ramp = (static_cast<std::size_t>(hz) * 64 + 24000) / 48000;
        // Output 1 of a one-input, two-output filter for constant input 1.
        const auto split = [&](HostProcessor& host, std::size_t frames) {
            std::vector<float> out(frames);
            for (std::size_t t = 0; t < frames; ++t) {
                float in = 1, a = 0, b = 0;
                const float* ins[] = {&in};
                float* outs[] = {&a, &b};
                audio_thread = true;
                const bool ok = host.process(ins, outs, 1);
                audio_thread = false;
                require(ok, "per-sample call refused" + at);
                out[t] = a;
            }
            return out;
        };
        // A ramp of `frames` frames, starting at out[0]: still moving on
        // its last frame but one, and exactly at `target` from one frame
        // after its last.
        const auto ends = [&](const std::vector<float>& out, std::size_t frames, float target,
                              const std::string& what) {
            require(out[frames - 2] != target, what + " ended early" + at);
            for (std::size_t t = frames; t < out.size(); ++t)
                require(out[t] == target, what + " not exactly at its end at frame " +
                                              std::to_string(t) + " of " + std::to_string(frames) +
                                              at);
        };
        // Unequal counts: bypass is silence (no dry signal).
        const Configuration unequal{hz, 1, 2, 0, {}, {}, {{{1}, {{0, 1}}, {{0, 1}, {1, 1}}}}};
        HostProcessor host(filter_playback(unequal), 1, HostSettings{0, 1, 64});
        split(host, 200);
        host.set_bypass(true);
        ends(split(host, ramp + 10), ramp, 0, "unequal bypass");
        // Reversed after a third, then bypassed again: back to silence after
        // as many frames as it came out.
        const auto third = ramp / 3; // At least 3 (8 kHz: 11 frames).
        host.set_bypass(false);
        require(split(host, third).back() != 0, "bypass did not reverse" + at);
        host.set_bypass(true);
        ends(split(host, third + 10), third, 0, "reversed bypass");
        // Equal counts: bypass ends at the dry input, also when reversed.
        HostProcessor equal(filter_playback(tap_filter(.5f, hz)), 1, HostSettings{0, 1, 64});
        per_sample(equal, 200);
        equal.set_bypass(true);
        ends(per_sample(equal, ramp + 10), ramp, 1, "bypass");
        equal.set_bypass(false);
        per_sample(equal, third);
        equal.set_bypass(true);
        ends(per_sample(equal, third + 10), third, 1, "reversed bypass");
        // Mute: the filter ramps to silence.
        equal.set_bypass(false);
        per_sample(equal, ramp + 10);
        audio_thread = true;
        equal.mute();
        audio_thread = false;
        ends(per_sample(equal, ramp + 10), ramp, 0, "mute");
    }
}

// With unequal counts there is no dry signal, so the mix stays 100% wet.
void unequal_mix() {
    Configuration c{48000, 1, 2, 0, {}, {}, {{{1}, {{0, 1}}, {{0, 1}, {1, 1}}}}};
    HostSettings s;
    s.mix = 0;
    s.latency = 64;
    HostProcessor host(filter_playback(c), 1, s);
    for (int t = 0; t < 200; ++t) {
        float in = .5f, a = 0, b = 0;
        const float* ins[] = {&in};
        float* outs[] = {&a, &b};
        audio_thread = true;
        host.process(ins, outs, 1);
        audio_thread = false;
        if (t >= 64)
            require(std::abs(a - .5f) < 1e-6 && std::abs(b - .5f) < 1e-6,
                    "mix applied with unequal counts");
    }
}

// PLUG-10: the latency is one of the block sizes the plug-ins offer; any
// other is refused, so an adapter cannot build a processor it does not list.
void latency_choices() {
    for (const auto frames : host_latencies) {
        HostSettings s;
        s.latency = frames;
        HostProcessor host(filter_playback(tap_filter(1)), 512, s);
        require(host.latency_frames() == frames, "latency " + std::to_string(frames) + " not used");
    }
    for (const std::size_t frames :
         {std::size_t{1}, std::size_t{32}, std::size_t{100}, std::size_t{8192}}) {
        HostSettings s;
        s.latency = frames;
        bool refused = false;
        try {
            HostProcessor host(filter_playback(tap_filter(1)), 512, s);
        } catch (const std::invalid_argument& e) {
            refused = std::string(e.what()).find("64 to 4096") != std::string::npos;
        }
        require(refused, "latency " + std::to_string(frames) + " not refused with a reason");
    }
}

void settings_text() {
    require(settings_words(HostSettings{}, HostDrySignal::present) ==
                "gain 0 dB, mix 100% wet, latency 0 frames",
            "settings words: " + settings_words(HostSettings{}, HostDrySignal::present));
    HostSettings s{-6, .5, 1024};
    require(settings_words(s, HostDrySignal::present) ==
                "gain -6 dB, mix 50% wet, latency 1024 frames",
            "settings words: " + settings_words(s, HostDrySignal::present));
    require(settings_words(s, HostDrySignal::host_counts) ==
                "gain -6 dB, mix 100% wet (inputs and outputs differ, so there is no dry "
                "signal), latency 1024 frames",
            "settings words for unequal counts: " + settings_words(s, HostDrySignal::host_counts));
    // ROBUST-14: a host's NaN (an LV2 control port or an Audio Unit
    // parameter) plays as 0 dB and fully wet, and the log says so.
    const double nan = std::numeric_limits<double>::quiet_NaN();
    require(settings_words(HostSettings{nan, nan, 0}, HostDrySignal::present) ==
                "gain 0 dB, mix 100% wet, latency 0 frames",
            "settings words for NaN: " +
                settings_words(HostSettings{nan, nan, 0}, HostDrySignal::present));
    // PLUG-10: the Gain mode's words, with the figure each filter plays;
    // PLUG-50: the Gain row's box (gain_played) and the note under it.
    {
        HostSettings mode{-6, 1, 0, GainMode::estimate};
        const FilterGains both{-12.34, -6.02, false}, none{std::nullopt, std::nullopt, true};
        for (const auto& [gains, words, box, note] :
             {std::tuple{&both, "gain -12.3 dB (Estimated)", "-12.3", ""},
              std::tuple{
                  &none,
                  "gain by Estimated: no filtered sound, as this mode cannot work out a gain "
                  "from this filter's IR values",
                  "",
                  "No filtered sound: this mode cannot work out a gain from this filter's IR "
                  "values."}}) {
            require(gain_words(mode, gains) == words, "gain words: " + gain_words(mode, gains));
            require(gain_played(mode, *gains, true) == box && gain_note(mode, *gains, true) == note,
                    "gain box and note: " + gain_played(mode, *gains, true) + " | " +
                        gain_note(mode, *gains, true));
        }
        require(gain_words(mode, nullptr) == "gain by Estimated" &&
                    gain_note(mode, both, false) ==
                        "Each filter gets its own gain when it loads." &&
                    gain_played(mode, both, false).empty(),
                "gain words without a filter");
        mode.gain_mode = GainMode::no_clipping;
        require(settings_words(mode, HostDrySignal::present, &both) ==
                    "gain -6 dB (Clip-safe), mix 100% wet, latency 0 frames",
                "settings words in Clip-safe: " +
                    settings_words(mode, HostDrySignal::present, &both));
        require(gain_mode_line(mode, both, true) ==
                    "Gain mode set to Clip-safe: gain -6 dB (Clip-safe).",
                "gain mode line: " + gain_mode_line(mode, both, true));
        // DIAG-31 (a user's 7 s cathedral reverb, 7 December 2026): a long reverb's
        // bound is far above what music makes through it, so Clip-safe plays
        // it far too quietly; the note under the Gain row and the log say so.
        require(bound_far_above_music(64, 1) && !bound_far_above_music(10, 1) &&
                    !bound_far_above_music(64, 0),
                "far bound threshold");
        FilterGains reverb{std::nullopt, -37.9, false, true};
        require(gain_played(mode, reverb, true) == "-37.9" &&
                    gain_note(mode, reverb, true) ==
                        "Plays far quieter than music needs: try Auto (Estimated).",
                "Clip-safe note for a far bound: " + gain_note(mode, reverb, true));
        const std::string far_line =
            "Gain mode set to Clip-safe: gain -37.9 dB (Clip-safe). That rules out clipping for "
            "any input up to full scale, but this filter's worst case is far above what music "
            "makes through it, so it plays far quieter than music needs; for music, choose "
            "Auto (Estimated)";
        require(gain_mode_line(mode, reverb, true) == far_line + ".",
                "Clip-safe line for a far bound: " + gain_mode_line(mode, reverb, true));
        reverb.estimate_db = -2.6;
        require(gain_note(mode, reverb, true) ==
                        "Plays far quieter than music needs: Auto (Estimated) plays -2.6 dB." &&
                    gain_mode_line(mode, reverb, true) == far_line + ", which plays -2.6 dB.",
                "Clip-safe words with the estimate known: " + gain_note(mode, reverb, true) +
                    " | " + gain_mode_line(mode, reverb, true));
        // Estimated and Manual play suitably for such a filter: nothing added.
        const HostSettings estimated{-6, 1, 0, GainMode::estimate};
        require(gain_note(estimated, reverb, true).empty() &&
                    gain_mode_line(estimated, reverb, true) ==
                        "Gain mode set to Estimated: gain -2.6 dB (Estimated).",
                "Estimated words for a far bound: " + gain_mode_line(estimated, reverb, true));
        mode.gain_mode = GainMode::set;
        require(gain_note(mode, reverb, true).empty() &&
                    gain_mode_line(mode, reverb, true) ==
                        "Gain mode set to Manual: gain -6 dB, the Gain setting.",
                "Manual words for a far bound: " + gain_mode_line(mode, reverb, true));
        require(gain_note(mode, both, true).empty() && gain_played(mode, both, true).empty() &&
                    gain_mode_line(mode, both, true) ==
                        "Gain mode set to Manual: gain -6 dB, the Gain setting.",
                "Manual mode words: " + gain_mode_line(mode, both, true));
    }
    // GarageBand's sliders give values like these (jrp's run of AU-6).
    for (const auto& [settings, words] :
         {std::pair{HostSettings{-75.967, .561413}, "gain -76 dB, mix 56.1% wet"},
          std::pair{HostSettings{-12.04, .508}, "gain -12 dB, mix 50.8% wet"},
          std::pair{HostSettings{-.01, .9996}, "gain -0.01 dB, mix 99.96% wet"},
          std::pair{HostSettings{-99.99, .99999}, "gain -99.99 dB, mix 99.999% wet"},
          std::pair{HostSettings{-.04, .0004}, "gain -0.04 dB, mix 0.04% wet"}})
        require(settings_words(settings, HostDrySignal::present) ==
                    std::string(words) + ", latency 0 frames",
                "settings words: " + settings_words(settings, HostDrySignal::present));
    // The window's slider text: never an exponent, never a range end it is not.
    for (const auto& [value, text] :
         {std::pair{23.97, "23.97"}, std::pair{24.0, "24"}, std::pair{-1e-9, "0"},
          std::pair{1e-5, "0.00001"}, std::pair{-.0, "0"}, std::pair{-12.04, "-12"}})
        require(setting_text(value, min_gain_db, max_gain_db) == text,
                "setting text: " + setting_text(value, min_gain_db, max_gain_db));
    HostFilter filter;
    const auto line = started_line(filter, {48000, 2, 2}, 512, &s, false);
    require(line.find("Settings: gain -6 dB, mix 50% wet, latency 1024 frames.") !=
                std::string::npos,
            "started line without settings: " + line);
}

// jrp's review of 0.5.5: Status and the start line said "audio passes
// unchanged" with no filter at Gain -20 dB (the output was a tenth of the
// input), and "Silent" after a refused first load at Mix 50% (the dry half
// played). Each case plays a steady 0.5 through what the instance plays and
// checks the words against the level heard.
// PLUG-33: with no filter, Status names choosing a filter first where the
// plug-in has a window that chooses files, and only the preset otherwise,
// in every no-filter case, within the Status parameter's length.
void no_filter_names_choosing() {
    HostFilter empty;
    const HostLayout mono{48000, 1, 1}, split{48000, 1, 2};
    struct Case {
        std::optional<HostLayout> host;
        HostSettings settings;
        const char* start;
    };
    const std::vector<Case> cases{
        {std::nullopt, {}, "No filter loaded."},
        {split, {}, "No filter: silent, as inputs and outputs differ."},
        {mono, {-100, 1}, "No filter: audio passes at -100.0 dB (Gain and Mix)."},
        {mono, {}, "No filter: audio passes unchanged."},
    };
    for (const auto& c : cases) {
        const auto window = host_status(empty, c.host, true, c.settings, false, true).text;
        const auto none = host_status(empty, c.host, true, c.settings, false, false).text;
        require(window == std::string(c.start) + " Choose a filter or load a Convolver preset.",
                "with a window: " + window);
        require(none == std::string(c.start) + " Load a Convolver preset.",
                "without a window: " + none);
        require(window.size() <= max_status_text, "too long for Status: " + window);
    }
}
void diagnostics_follow_settings() {
    const auto contains = [](const std::string& text, const std::string& part) {
        return text.find(part) != std::string::npos;
    };
    struct Case {
        const char* what;
        HostLayout host;
        bool refused_first_load, filter_loaded;
        HostSettings settings;
        float heard;                  // The steady output for an input of 0.5.
        const char *status, *started; // Parts of the Status line and of started_line().
        HostStatus value;
    };
    const HostLayout mono{48000, 1, 1}, split{48000, 1, 2};
    const std::vector<Case> cases{
        {"no filter, defaults",
         mono,
         false,
         false,
         {},
         .5f,
         "No filter: audio passes unchanged.",
         "No filter. Audio passes unchanged.",
         HostStatus::no_filter},
        {"no filter, gain -20 dB",
         mono,
         false,
         false,
         {-20, 1},
         .05f,
         "No filter: audio passes at -20.0 dB (Gain and Mix).",
         "No filter. Audio passes at -20.0 dB, set by Gain and Mix.",
         HostStatus::no_filter},
        {"no filter, gain -20 dB, mix 50%",
         mono,
         false,
         false,
         {-20, .5},
         .275f,
         "audio passes at -5.2 dB",
         "Audio passes at -5.2 dB",
         HostStatus::no_filter},
        {"no filter, gain -0.01 dB",
         mono,
         false,
         false,
         {-.01, 1},
         static_cast<float>(.5 * std::pow(10.0, -.01 / 20)),
         "audio passes at -0.01 dB",
         "Audio passes at -0.01 dB",
         HostStatus::no_filter},
        {"no filter, gain -20 dB, mix 0%",
         mono,
         false,
         false,
         {-20, 0},
         .5f,
         "audio passes unchanged",
         "Audio passes unchanged",
         HostStatus::no_filter},
        {"no filter, 1 in 2 out, mix 50%",
         split,
         false,
         false,
         {-20, .5},
         0,
         "No filter: silent, as inputs and outputs differ.",
         "Convolver plays silence.",
         HostStatus::no_filter},
        {"refused first load, defaults",
         mono,
         true,
         false,
         {},
         0,
         "Silent: the filter is for 44100 Hz",
         "Convolver plays silence. The filter is for 44100 Hz",
         HostStatus::load_failed},
        // No dry signal after a failed load with no filter kept, with one
        // input and one output too (jrp, 7 November 2026).
        {"refused first load, mix 50%",
         mono,
         true,
         false,
         {0, .5},
         0,
         "Silent: the filter is for 44100 Hz",
         "Convolver plays silence. The filter is for 44100 Hz",
         HostStatus::load_failed},
        {"refused first load, gain +24 dB, mix 0%",
         mono,
         true,
         false,
         {24, 0},
         0,
         "Silent: the filter is for 44100 Hz",
         "Convolver plays silence.",
         HostStatus::load_failed},
        {"refused first load, 2 in 2 out, mix 0%",
         {48000, 2, 2},
         true,
         false,
         {0, 0},
         0,
         "Silent: the filter is for 44100 Hz",
         "Convolver plays silence.",
         HostStatus::load_failed},
        {"refused first load, 1 in 2 out, mix 50%",
         split,
         true,
         false,
         {0, .5},
         0,
         "Silent: ",
         "Convolver plays silence.",
         HostStatus::load_failed},
        {"filter, mix 0%",
         mono,
         false,
         true,
         {-20, 0},
         .5f,
         "Filter loaded: 48000 Hz, 1 in, 1 out. Mix 0%: only the dry signal plays.",
         "Playing ",
         HostStatus::active},
        {"filter, mix 50%",
         mono,
         false,
         true,
         {0, .5},
         .5f * (.5f * .25f + .5f),
         "Filter loaded: 48000 Hz, 1 in, 1 out.",
         "Playing ",
         HostStatus::active},
    };
    for (const auto& c : cases) {
        HostFilter filter;
        if (c.refused_first_load) {
            Configuration wrong_rate{44100, c.host.inputs, c.host.outputs, 0, {}, {}, {}};
            for (std::size_t o = 0; o < c.host.outputs; ++o)
                wrong_rate.paths.push_back({{1}, {{0, 1}}, {{o, 1}}});
            try {
                filter.load(HostState{wrong_rate}, c.host);
            } catch (const std::invalid_argument&) {
            }
            require(filter.failed(), std::string(c.what) + ": the first load was not refused");
        }
        if (c.filter_loaded)
            filter.load(
                HostState{Configuration{48000, 1, 1, 0, {}, {}, {{{.25f}, {{0, 1}}, {{0, 1}}}}}},
                c.host);
        auto settings = c.settings;
        settings.latency = 64;
        HostProcessor host(test::started(filter, c.host), 64, settings);
        const auto output = play(host, std::vector<float>(2048 * c.host.inputs, .5f), c.host.inputs,
                                 c.host.outputs, 64);
        for (std::size_t i = output.size() - 64 * c.host.outputs; i < output.size(); ++i)
            require(std::abs(output[i] - c.heard) < 1e-5f,
                    std::string(c.what) + ": heard " + std::to_string(output[i]) + ", expected " +
                        std::to_string(c.heard));
        const auto line = host_status(filter, c.host, true, c.settings);
        require(line.status == c.value && contains(line.text, c.status) &&
                    line.text.size() <= max_status_text,
                std::string(c.what) + ": Status " + line.text);
        const auto started = started_line(filter, c.host, 64, &c.settings, false);
        require(contains(started, c.started), std::string(c.what) + ": started line " + started);
        // The audible words never contradict the level heard.
        require(c.heard == 0 || (!contains(line.text, "Silent") &&
                                 (!contains(started, "plays silence") ||
                                  contains(started, "only the dry signal plays"))),
                std::string(c.what) + ": says silent, but " + std::to_string(c.heard) +
                    " is heard");
        require(c.heard == .5f || c.filter_loaded || !contains(line.text, "unchanged"),
                std::string(c.what) + ": says unchanged, but the level changed");
    }
    // A filter the adapter could not start has no processor: nothing plays,
    // whatever Mix says (the independent review).
    HostFilter unstarted;
    unstarted.load(HostState{Configuration{48000, 1, 1, 0, {}, {}, {{{1}, {{0, 1}}, {{0, 1}}}}}},
                   mono);
    unstarted.fail_activation(nullptr);
    const auto failed_start = host_status(unstarted, mono, true, HostSettings{0, .5});
    require(contains(failed_start.text, "Silent: the plug-in could not start the filter."),
            "activation failure at Mix 50%: " + failed_start.text);
    // Before the host is known, a refused first load already knows that no
    // dry signal will play (jrp, 7 November 2026).
    HostFilter unknown;
    try {
        unknown.load(HostState{Configuration{44100, 1, 1, 0, {}, {}, {{{1}, {{0, 1}}, {{0, 1}}}}}},
                     mono);
    } catch (const std::invalid_argument&) {
    }
    const auto line = host_status(unknown, std::nullopt, true, HostSettings{0, .5});
    require(contains(line.text, "Silent: the filter is for 44100 Hz."),
            "unknown host, mix 50%: " + line.text);
    require(contains(host_status(unknown, std::nullopt).text, "Silent: "),
            "unknown host, defaults: " + host_status(unknown, std::nullopt).text);
}

// ROBUST-77: the same small response, however the cancelling terms are
// routed. The expected answer follows directly from the surviving tap.
void cancelling_gain() {
    constexpr float quiet = 6e-8f;
    for (const std::size_t tap : {0u, 64u, 513u}) {
        for (const auto large : {1.f, 0x1p60f}) {
            for (int side = 0; side != 3; ++side) {
                Configuration c{48000, 2, 2, 0, {2, 0}, {0, 3}, {}};
                std::vector<float> h(tap + 1);
                h.back() = 1;
                if (side == 0) {
                    for (float g : {large, quiet, -large})
                        c.paths.push_back({h, {{0, 1}}, {{1, g}}});
                } else {
                    c.paths.push_back({h, {{0, 1}}, {{1, 1}}});
                    auto& p = c.paths.front();
                    auto& routes = side == 1 ? p.inputs : p.outputs;
                    const auto ch = routes.front().channel;
                    routes = {{ch, large}, {ch, quiet}, {ch, -large}};
                }
                for (int order = 0; order != 2; ++order) {
                    require(worst_case_peak(c) == quiet, "lost the residual in the peak");
                    HostSettings s;
                    s.gain_mode = GainMode::no_clipping;
                    for (std::size_t latency : {0u, 128u}) {
                        s.latency = latency;
                        HostFilter f;
                        f.load(HostState{c}, HostLayout{48000, 2, 2}, [&](const HostPlayback& p) {
                            HostProcessor host(p, 61, s);
                            std::vector<float> in(2048);
                            in[0] = 1;
                            in[2] = -.375f;
                            const auto out = play(host, in, 2, 2, 61);
                            const auto at = (latency + tap + 5) * 2 + 1;
                            for (std::size_t i = 0; i < out.size(); ++i)
                                require(std::abs(out[i] - (i == at       ? 1.f
                                                           : i == at + 2 ? -.375f
                                                                         : 0.f)) < 1e-5f,
                                        "Clip-safe amplified path rounding");
                        });
                    }
                    if (side == 0)
                        std::swap(c.paths[1], c.paths[2]);
                    else {
                        auto& p = c.paths.front();
                        auto& routes = side == 1 ? p.inputs : p.outputs;
                        std::swap(routes[1], routes[2]);
                    }
                }
            }
        }
    }
    // A product can contain more significant bits than a double. The
    // binomial expansion leaves exactly u cubed after cancellation.
    constexpr float u = 0x1p-23f;
    Configuration triple{48000,
                         1,
                         1,
                         0,
                         {},
                         {},
                         {{{1 + u}, {{0, 1 + u}}, {{0, 1 + u}}},
                          {{-1}, {{0, 1}}, {{0, 1}}},
                          {{-3 * u}, {{0, 1}}, {{0, 1}}},
                          {{-3 * u * u}, {{0, 1}}, {{0, 1}}}}};
    const auto tap_of = [](const FilterPath& p) { return p.impulse[0]; };
    std::ranges::sort(triple.paths, {}, tap_of);
    do {
        require(worst_case_peak(triple) == u * u * u, "lost the low bits of a routed product");
    } while (std::ranges::next_permutation(triple.paths, {}, tap_of).found);

    // Just past the halfway point between adjacent doubles. Rounding the
    // two smaller terms together first would round the result down to one.
    const Configuration halfway{
        48000, 1, 1, 0, {}, {}, {{{1}, {{0, 1}, {0, 0x1p-53f}, {0, 0x1p-110f}}, {{0, 1}}}}};
    require(worst_case_peak(halfway) == std::nextafter(1., 2.), "rounded a residual twice");

    // The retained parts can be only one bit wide. A limit obtained by
    // dividing the exponent range by 53 can run out of room.
    std::mt19937 rng(77);
    const auto factor = [&]() {
        const auto bits = static_cast<float>(1 + rng() % 0xffffffu);
        const auto shift = static_cast<int>(rng() % 200) - 124;
        return std::ldexp(bits, shift) * (rng() % 2 ? -1.f : 1.f);
    };
    for (int trial = 0; trial < 32; ++trial) {
        Configuration spread{48000, 1, 1, 0, {}, {}, {}};
        for (int n = 0; n < 12; ++n) {
            FilterPath pair{{factor()},
                            {{0, factor()}, {0, factor()}, {0, factor()}},
                            {{0, factor()}, {0, factor()}, {0, factor()}}};
            spread.paths.push_back(pair);
            pair.impulse.front() *= -1;
            spread.paths.push_back(pair);
        }
        spread.paths.push_back({{quiet}, {{0, 1}}, {{0, 1}}});
        std::shuffle(spread.paths.begin(), spread.paths.end(), rng);
        require(worst_case_peak(spread) == quiet, "lost a widely separated route contribution");
    }

    // The one-tap example through both automatic modes. Auto uses a
    // statistical estimate, so compare it with the ideal one-tap response.
    Configuration cancels{48000, 1, 1, 0, {}, {}, {}};
    for (const float g : {1.f, quiet, -1.f})
        cancels.paths.push_back({{1}, {{0, 1}}, {{0, g}}});
    const auto gains = filter_gains(cancels);
    for (const auto mode : {GainMode::estimate, GainMode::no_clipping}) {
        HostSettings s;
        s.gain_mode = mode;
        HostProcessor p(HostPlayback{std::make_shared<const Configuration>(cancels), true, gains},
                        64, s);
        std::vector<float> input(512);
        input[0] = 1;
        const auto out = play(p, input, 1, 1, 64);
        const double expected = quiet * std::pow(10., *applied_gain_db(s, gains) / 20);
        require(std::abs(out[0] - expected) < 1e-6 && std::abs(out[0] - 1.f) < 2e-5f,
                "wrong automatic gain on a near null");
    }
    // Like-signed routes can also lose a whole float step per addition.
    Configuration many{48000, 1, 1, 0, {}, {}, {{{1}, {{0, 1}}, {{0, 1}}}}};
    many.paths.front().outputs.resize(4096, {0, quiet});
    HostSettings settings;
    settings.gain_mode = GainMode::no_clipping;
    HostProcessor host(
        HostPlayback{std::make_shared<const Configuration>(many), true, filter_gains(many)}, 64,
        settings);
    require(std::abs(play(host, {1}, 1, 1, 1).front() - 1.f) < 1e-6f, "lost small positive routes");

    // Neither 200 additions nor a 49:1 ratio alone crosses the limit.
    // Together they amplify the accumulated rounding above full scale.
    auto& routes = many.paths.front().outputs;
    routes.resize(201);
    routes.push_back({0, -.96f});
    HostProcessor partial(
        HostPlayback{std::make_shared<const Configuration>(many), true, filter_gains(many)}, 64,
        settings);
    require(std::abs(play(partial, {1}, 1, 1, 1).front() - 1.f) < 1e-6f,
            "partial cancellation amplified a long sum");

    // One path represents four pairs. Expanding the matrix would exceed
    // the admitted path count. Reserve all magnitudes in both the report
    // and the actual gain. Preserve the ideal peak and Auto’s relative level.
    Configuration wide{48000,
                       2,
                       2,
                       0,
                       {},
                       {},
                       {{{1}, {{0, 1}, {0, quiet}, {0, -1}, {1, quiet}}, {{0, 1}, {1, -1}}}}};
    const auto bound = 2 + 2 * static_cast<double>(quiet);
    HostFilter filter;
    filter.load(HostState{wide}, HostLayout{48000, 2, 2});
    const auto estimate = estimate_attenuation(wide);
    require(estimate.worst_case_peak == 2 * quiet && filter.filter_peak() == bound &&
                filter.gains().no_clipping_db == estimate.worst_case_attenuation_db &&
                filter.gains().estimate_db == estimate.noise_attenuation_db &&
                estimate.noise_attenuation_db < 0 && !filter.gains().bound_far_above_music &&
                std::abs(estimate.noise_attenuation_db - estimate.worst_case_attenuation_db +
                         20 * std::log10(estimate.noise_peak / estimate.worst_case_peak)) < 1e-10 &&
                std::abs(estimate.worst_case_attenuation_db + 20 * std::log10(bound)) < 1e-10 &&
                estimate.noise_peak <= estimate.worst_case_peak,
            "factored matrix lost Clip-safe headroom");
}

// PLUG-10: Estimated and Clip-safe play the filter's own figures, as the
// CLI's --gain-db auto and no-clip choose them, and leave the Gain setting
// alone; each filter of a replacement plays at its own figure.
void gain_modes() {
    cancelling_gain();
    // The figures are estimate_attenuation()'s.
    std::mt19937 random(0x9a1e);
    const auto c = random_filter(random, 2, 2, 700);
    const auto figures = estimate_attenuation(c);
    const auto gains = filter_gains(c);
    require(gains.estimate_db == figures.noise_attenuation_db &&
                gains.no_clipping_db == figures.worst_case_attenuation_db && !gains.estimate_failed,
            "filter_gains differs from estimate_attenuation");
    // Against the oracle: the filter times its figure, whatever Gain holds.
    for (const auto mode : {GainMode::estimate, GainMode::no_clipping}) {
        HostSettings s;
        s.gain_db = -30; // Kept as the Manual value, not played.
        s.mix = .4;
        s.latency = 128;
        s.gain_mode = mode;
        HostProcessor host(HostPlayback{std::make_shared<const Configuration>(c), true, gains}, 100,
                           s);
        const auto input = noise(random, 2 * 2000);
        const auto output = play(host, input, 2, 2, 100);
        const auto wet = test::oracle(c, input, s.latency);
        const double gain = std::pow(10.0, *applied_gain_db(s, gains) / 20);
        double peak = 0, error = 0;
        for (std::size_t t = 0; t < input.size() / 2; ++t)
            for (std::size_t ch = 0; ch < 2; ++ch) {
                const double dry = t >= s.latency ? input[(t - s.latency) * 2 + ch] : 0;
                const double expected = s.mix * gain * wet[t * 2 + ch] + (1 - s.mix) * dry;
                peak = std::max(peak, std::abs(expected));
                error = std::max(error, std::abs(output[t * 2 + ch] - expected));
            }
        const double relative = error / peak;
        const std::string label = std::string(gain_mode_name(mode)) + ", mix 0.4";
        if (relative > worst_relative) {
            worst_relative = relative;
            worst_case = label;
        }
        worst_mode_relative = std::max(worst_mode_relative, relative);
        require(relative < 2e-6, "gain mode differs from the oracle: " + label +
                                     ", relative error " + std::to_string(relative));
    }
    // A one-tap filter of 0.5: Clip-safe gain it at +6.02 dB, so constant
    // input 1 comes out at 1; back in Manual mode, the Gain setting ramps in.
    const auto half = tap_filter(.5f);
    const auto half_gains = filter_gains(half);
    HostSettings s{-20, 1, 64};
    s.gain_mode = GainMode::no_clipping;
    HostProcessor host(HostPlayback{std::make_shared<const Configuration>(half), true, half_gains},
                       1, s);
    auto out = per_sample(host, 200);
    require(out[63] == 0 && std::abs(out[64] - 1) < 1e-6 && std::abs(out[199] - 1) < 1e-6,
            "Clip-safe should play the one-tap filter at its bound");
    host.set_gain_mode(GainMode::set);
    out = per_sample(host, 100);
    require(out[0] < 1 && out[0] > .05f && std::abs(out[63] - .05) < 1e-6 &&
                std::abs(out[99] - .05) < 1e-6,
            "a change of mode should ramp to the Gain setting");
    // Each filter of a replacement at its own figure: 0.5 then 0.25, both
    // normalised to 1, so the output never moves while they crossfade.
    host.set_gain_mode(GainMode::no_clipping);
    per_sample(host, 100);
    const auto quarter = tap_filter(.25f);
    host.replace(
        HostPlayback{std::make_shared<const Configuration>(quarter), true, filter_gains(quarter)});
    out = per_sample(host, 600);
    for (std::size_t t = 0; t < out.size(); ++t)
        require(std::abs(out[t] - 1) < 1e-5,
                "the replacement changed the level at frame " + std::to_string(t));
    // A mode change during a replacement (as a host's restore makes, which
    // sets the mode after publishing the filter): each filter ramps to its
    // own new gain, so no sample jumps. At 0 dB, Manual plays 0.5 and then
    // 0.125, where Clip-safe played both at 1.
    for (const std::size_t into : {std::size_t{0}, std::size_t{70}}) {
        HostSettings at_zero{0, 1, 64};
        at_zero.gain_mode = GainMode::no_clipping;
        HostProcessor changing(
            HostPlayback{std::make_shared<const Configuration>(half), true, half_gains}, 1,
            at_zero);
        per_sample(changing, 200);
        const auto eighth = tap_filter(.125f);
        changing.replace(HostPlayback{std::make_shared<const Configuration>(eighth), true,
                                      filter_gains(eighth)});
        auto heard = per_sample(changing, into);
        changing.set_gain_mode(GainMode::set);
        const auto rest = per_sample(changing, 600);
        heard.insert(heard.end(), rest.begin(), rest.end());
        float last = 1;
        for (std::size_t t = 0; t < heard.size(); ++t) {
            require(std::abs(heard[t] - last) < .03f,
                    "Manual " + std::to_string(into) + " frames into a replacement jumped from " +
                        std::to_string(last) + " to " + std::to_string(heard[t]) + " at frame " +
                        std::to_string(t));
            last = heard[t];
        }
        require(std::abs(heard.back() - .125f) < 1e-6,
                "Manual should end at the new filter's tap: " + std::to_string(heard.back()));
    }
    // ROBUST-24 (the overnight soak of 21 December 2026): a filter adopted
    // while Manual's gain still ramps down from the outgoing filter's
    // Clip-safe figure starts at Manual's gain, not at that figure. Clip-safe
    // plays a tap of 0.01 at +40 dB; Manual at 0 dB ramps that down over 64
    // frames (128 at 96 kHz), and a tap of 3 adopted a frame later used to
    // fade in on the ramp, peaking at 18.8 (48 kHz) and 4.9 (96 kHz) where
    // it can make at most 3. At no
    // latency the new filter is heard at once; at 96 kHz the ramp outlasts
    // a 64-frame Latency block.
    for (const auto& [rate, latency] :
         {std::pair{48000, std::size_t{0}}, std::pair{96000, std::size_t{64}}}) {
        HostSettings clip_safe{0, 1, latency};
        clip_safe.gain_mode = GainMode::no_clipping;
        const auto quiet = tap_filter(.01f, rate);
        HostProcessor switching(
            HostPlayback{std::make_shared<const Configuration>(quiet), true, filter_gains(quiet)},
            1, clip_safe);
        per_sample(switching, 300);
        switching.set_gain_mode(GainMode::set);
        per_sample(switching, 1);
        const auto loud = tap_filter(3.f, rate);
        switching.replace(
            HostPlayback{std::make_shared<const Configuration>(loud), true, filter_gains(loud)});
        const auto heard = per_sample(switching, 1200);
        const std::string at =
            " at " + std::to_string(rate) + " Hz, latency " + std::to_string(latency);
        for (std::size_t t = 0; t < heard.size(); ++t)
            require(heard[t] <= 3 + 1e-5f, "a filter adopted during Manual's ramp played " +
                                               std::to_string(heard[t]) + " at frame " +
                                               std::to_string(t) + at);
        require(std::abs(heard.back() - 3) < 1e-5,
                "Manual should end at the new filter's tap: " + std::to_string(heard.back()) + at);
    }
    // Estimated plays the filter's estimate: one tap's is its bound, but
    // for a peak once in 65,537 samples, 1 - 1/65,537 of it; where both
    // figures are absent, silence.
    host.set_gain_mode(GainMode::estimate);
    out = per_sample(host, 100);
    require(std::abs(out[99] - 65537.0 / 65536) < 1e-5,
            "Estimated should play the one-tap filter's estimate: " + std::to_string(out[99]));
    host.replace(HostPlayback{std::make_shared<const Configuration>(half), true,
                              FilterGains{std::nullopt, std::nullopt, true}});
    out = per_sample(host, 600);
    require(out[599] == 0, "a filter without figures should be silent in Estimated");
    host.set_gain_mode(GainMode::set);
    out = per_sample(host, 100);
    require(std::abs(out[99] - .05) < 1e-6,
            "Manual should still play the filter at the Gain setting");
    // The text and figures for no filter: 0 dB in both modes.
    HostSettings estimate;
    estimate.gain_db = -20;
    estimate.gain_mode = GainMode::estimate;
    require(applied_gain_db(estimate, FilterGains{}) == 0.0 && unfiltered_sound(estimate).unchanged,
            "without a filter Estimated plays 0 dB");
    estimate.gain_mode = GainMode::set;
    require(applied_gain_db(estimate, FilterGains{}) == -20.0, "Manual plays the Gain setting");
}

// PLUG-10: choosing Estimated while a filter plays changes its gain in place.
// jrp's review: replacing the processor's filter to carry the estimate lost
// the engine's history, so a filter with a quarter-second delay fell silent
// for about 245 ms. Here a 64-tap average delayed by 0.25 s plays a steady 1
// at its bound (0 dB: its taps sum to 1) in Clip-safe; its estimate is about
// +10 dB, so Estimated must ramp up to it without any gap. A figure that
// never reached the processor would stay at 1; a replacement would fall to 0.
void estimate_keeps_history() {
    Configuration c{48000, 1, 1, 0, {}, {}, {}};
    std::vector<float> delayed(12000, 0.f); // 0.25 s at 48 kHz.
    delayed.resize(12064, 1.f / 64);
    c.paths.push_back({delayed, {{0, 1}}, {{0, 1}}});
    HostFilter filter;
    std::optional<HostPlayback> installed;
    filter.load(HostState{c}, HostLayout{48000, 1, 1},
                [&](const HostPlayback& p) { installed = p; });
    require(installed && installed->gains.estimate_db && installed->gains.no_clipping_db &&
                std::abs(*installed->gains.no_clipping_db) < 1e-6,
            "the delayed average did not load with its estimate and a 0 dB bound");
    HostSettings s{0, 1, 0, GainMode::no_clipping};
    HostProcessor host(*installed, 64, s);
    const auto steady = play(host, std::vector<float>(13000, 1.f), 1, 1, 64);
    require(std::abs(steady.back() - 1) < 1e-5,
            "the bound should play the delayed average at 1: " + std::to_string(steady.back()));
    // PLUG-64: through the change every format makes for a new Gain mode.
    s.gain_mode = GainMode::estimate;
    const auto change = change_gain_mode(filter, s);
    require(!change.problem && change.line.starts_with("Gain mode set to Estimated: gain ") &&
                change.line.ends_with(" dB (Estimated)."),
            "Estimated should name the delayed filter's estimate: " + change.line);
    const auto estimate_db = *filter.gains().estimate_db;
    require(estimate_db > 6, "the average's estimate should be well above its bound: " +
                                 std::to_string(estimate_db) + " dB");
    audio_thread = true;
    host.set_gain_mode(GainMode::estimate); // As each format applies it, per block.
    audio_thread = false;
    const float target = std::pow(10.f, static_cast<float>(estimate_db) / 20);
    const auto after = play(host, std::vector<float>(4000, 1.f), 1, 1, 64);
    for (std::size_t t = 0; t < after.size(); ++t)
        require(after[t] >= 1 - 1e-5f && after[t] <= target + 1e-4f,
                "choosing Estimated interrupted the filter: " + std::to_string(after[t]) +
                    " at frame " + std::to_string(t) + " (1 to " + std::to_string(target) +
                    " expected)");
    require(std::abs(after.back() - target) < 1e-4f,
            "Estimated should end at the filter's estimate: " + std::to_string(after.back()) +
                ", not " + std::to_string(target));
    // A filter published but not yet playing gets new figures too: the
    // newest publication is the one update_gains() changes.
    auto unity = *installed;
    unity.gains.estimate_db = 0.0;
    HostProcessor fresh(unity, 64, HostSettings{0, 1, 0, GainMode::estimate});
    play(fresh, std::vector<float>(640, 1.f), 1, 1, 64);
    fresh.replace(unity); // 0 dB, adopted at the next call.
    fresh.update_gains(filter.gains());
    const auto replaced = play(fresh, std::vector<float>(13000, 1.f), 1, 1, 64);
    require(std::abs(replaced.back() - target) < 1e-4f,
            "a pending filter should play the figures given before it was adopted: " +
                std::to_string(replaced.back()));
}

// PLUG-38: restored state holding the filter already playing, with Estimated
// chosen where Manual played, keeps the filter and its history and plays the
// estimate HostFilter found as it loaded: HostProcessor::keep() passes the
// figures on. A replacement would go silent for the filter's 0.25 s delay.
void restore_keeps_history_with_estimate() {
    Configuration c{48000, 1, 1, 0, {}, {}, {}};
    std::vector<float> delayed(12000, 0.f);
    delayed.resize(12064, 1.f / 64);
    c.paths.push_back({delayed, {{0, 1}}, {{0, 1}}});
    const HostLayout layout{48000, 1, 1};
    HostFilter filter;
    std::optional<HostPlayback> installed;
    filter.load(HostState{c}, layout, [&](const HostPlayback& p) { installed = p; });
    require(installed && installed->gains.estimate_db, "the load found no estimate");
    HostProcessor host(*installed, 64, HostSettings{});
    const auto steady = play(host, std::vector<float>(13000, 1.f), 1, 1, 64);
    require(std::abs(steady.back() - 1) < 1e-5, "the delayed average should play at 1");
    bool kept = false;
    HostState restored{c};
    restored.settings = HostSettings{0, 1, 0, GainMode::estimate}; // Restored state with Estimated.
    const auto change = filter.load(restored, layout, [&](const HostPlayback& p) {
        kept = host.keep(p);
        if (!kept)
            host.replace(p);
    });
    require(kept && filter.gains().estimate_db, "the same filter with Estimated was not kept");
    require(change.settings && change.settings->gain_mode == GainMode::estimate,
            "the restored settings were not handed back to apply");
    audio_thread = true;
    host.set_gain_mode(GainMode::estimate); // The restored mode, applied per block.
    audio_thread = false;
    const float target = std::pow(10.f, static_cast<float>(*filter.gains().estimate_db) / 20);
    const auto after = play(host, std::vector<float>(4000, 1.f), 1, 1, 64);
    for (std::size_t t = 0; t < after.size(); ++t)
        require(after[t] >= 1 - 1e-5f && after[t] <= target + 1e-4f,
                "restoring the same filter with Estimated interrupted it: " +
                    std::to_string(after[t]) + " at frame " + std::to_string(t));
    require(std::abs(after.back() - target) < 1e-4f,
            "the kept filter should play its estimate: " + std::to_string(after.back()) + ", not " +
                std::to_string(target));
}

// PLUG-10, PLUG-87: HostFilter finds the noise estimate with the other
// figures as it accepts a filter, whatever the Gain mode, so choosing
// Estimated later plays it at once.
void filter_estimates() {
    std::mt19937 random(0xe57);
    const auto c = random_filter(random, 2, 2, 400);
    const HostLayout layout{48000, 2, 2};
    HostFilter filter;
    std::optional<HostPlayback> installed;
    filter.load(HostState{c}, layout, [&](const HostPlayback& p) { installed = p; });
    require(installed && installed->gains == filter_gains(c) &&
                filter.gains() == installed->gains && installed->gains.estimate_db,
            "a load in Manual mode should find every figure");
    // PLUG-64: the adapters' change never throws (they call it from noexcept
    // functions).
    static_assert(noexcept(change_gain_mode(filter, HostSettings{})));
    const auto chosen = change_gain_mode(filter, HostSettings{0, 1, 0, GainMode::estimate});
    require(!chosen.problem && chosen.line.ends_with(" dB (Estimated)."),
            "choosing Estimated: " + chosen.line);
    // Coefficients so large that the noise overflows: the estimate fails,
    // and the bound is beyond the largest float, so both are absent.
    Configuration huge{48000, 1, 1, 0, {}, {}, {}};
    for (int i = 0; i < 2; ++i)
        huge.paths.push_back({{3e38f}, {{0, 1}}, {{0, 1}}});
    const auto none = filter_gains(huge);
    require(!none.estimate_db && none.estimate_failed && !none.no_clipping_db,
            "an overflowing filter has no figures");
    // FFT-5: a filter whose bound has a figure has an estimate too, in every
    // build, however close to the largest float (one 3e38 tap had none in
    // one build and had one in others).
    for (const float tap : {3e38f, std::numeric_limits<float>::max()}) {
        Configuration loud{48000, 1, 1, 0, {}, {}, {{{tap}, {{0, 1}}, {{0, 1}}}}};
        const auto g = filter_gains(loud);
        require(g.no_clipping_db && g.estimate_db && !g.estimate_failed &&
                    *g.estimate_db >= *g.no_clipping_db,
                "a filter with a bound has an estimate, never louder than the bound");
    }
    // PERF-27: HostFilter hands the estimate the bound it found at the load.
    // A one-tap filter's noise peaks near its bound, which caps it, so the
    // figure is exactly filter_gains()'s only with the right bound, also for
    // a request for the same filter that brings Estimated.
    const Configuration dirac{48000, 1, 1, 0, {}, {}, {{{.5f}, {{0, 1}}, {{0, 1}}}}};
    const auto expected = filter_gains(dirac).estimate_db;
    require(expected.has_value(), "a one-tap filter has an estimate");
    const HostLayout mono{48000, 1, 1};
    HostFilter restored;
    restored.load(HostState{dirac}, mono);
    require(restored.gains().estimate_db == expected,
            "a load should give filter_gains()'s estimate");
    HostState same{dirac};
    same.settings = HostSettings{0, 1, 0, GainMode::estimate};
    restored.load(same, mono);
    require(restored.gains().estimate_db == expected,
            "the same filter with Estimated should give filter_gains()'s estimate");
}
// DIAG-10: Status says what the window's report says about the settings, in
// short: a Latency chosen but not in use yet and a filter with no gain
// figure (silence).
void status_names_settings() {
    const auto contains = [](const std::string& text, const std::string& part) {
        return text.find(part) != std::string::npos;
    };
    const HostLayout layout{48000, 1, 1};
    HostFilter filter;
    filter.load(HostState{Configuration{48000, 1, 1, 0, {}, {}, {{{.5f}, {{0, 1}}, {{0, 1}}}}}},
                layout);
    HostSettings chosen;
    chosen.latency = 256;
    auto line = host_status(filter, layout, true, chosen, false, false, 256);
    require(line.status == HostStatus::active && !contains(line.text, "Latency"),
            "Latency in use: " + line.text);
    line = host_status(filter, layout, true, chosen, false, false, 0);
    require(line.status == HostStatus::active &&
                contains(line.text, " Latency 256 frames not in use yet."),
            "Latency waiting: " + line.text);
    require(!contains(host_status(filter, layout, true, chosen).text, "Latency"),
            "no latency in use given");
    // Bypassed and an empty instance say it too; the latency plays there as well.
    require(contains(host_status(filter, layout, true, chosen, true, false, 0).text,
                     "Latency 256 frames not in use yet."),
            "bypassed: Latency waiting");
    HostFilter empty;
    require(contains(host_status(empty, layout, true, chosen, false, false, 0).text,
                     "Latency 256 frames not in use yet."),
            "no filter: Latency waiting");
    // A failure says more than this, and keeps its pointer to the log.
    HostFilter refused;
    try {
        refused.load(HostState{Configuration{44100, 1, 1, 0, {}, {}, {{{1}, {{0, 1}}, {{0, 1}}}}}},
                     layout);
    } catch (const std::invalid_argument&) {
    }
    line = host_status(refused, layout, true, chosen, false, false, 0);
    require(line.status == HostStatus::load_failed && !contains(line.text, "Latency"),
            "load failed: " + line.text);

    // Estimated chosen: the filter's figure plays, which Status names.
    HostSettings estimate;
    estimate.gain_mode = GainMode::estimate;
    require(contains(host_status(filter, layout, true, estimate).text, "Estimated gain "),
            "Estimated: " + host_status(filter, layout, true, estimate).text);
    require(!contains(host_status(filter, layout, true, HostSettings{}).text, "stimate"),
            "Manual mode says nothing about the estimate");

    // FFT-5: the noise peak is never above the bound, so a filter loud
    // enough to fail its estimate has no bound either: "Too loud to
    // estimate" with Clip-safe's gain playing cannot happen, and Status
    // has no words for it. One tap of 3e38 has both figures.
    Configuration loud{48000, 1, 1, 0, {}, {}, {{{3e38f}, {{0, 1}}, {{0, 1}}}}};
    HostFilter loud_filter;
    loud_filter.load(HostState{loud}, layout);
    require(!contains(host_status(loud_filter, layout, true, estimate).text, "estimate"),
            "loud filter's estimate: " + host_status(loud_filter, layout, true, estimate).text);
    // No figure at all: silence, whichever mode needs one.
    Configuration huge{48000, 1, 1, 0, {}, {}, {}};
    for (int i = 0; i < 2; ++i)
        huge.paths.push_back({{3e38f}, {{0, 1}}, {{0, 1}}});
    HostFilter no_figure;
    no_figure.load(HostState{huge}, layout);
    HostSettings no_clipping;
    no_clipping.gain_mode = GainMode::no_clipping;
    line = host_status(no_figure, layout, true, no_clipping);
    require(contains(line.text, " Silent: the Gain mode has no gain for this filter."),
            "no figure: " + line.text);
    // Mix's dry share still plays: not "Silent", and at Mix 0% only Mix's
    // own note.
    no_clipping.mix = .5;
    line = host_status(no_figure, layout, true, no_clipping);
    require(contains(line.text,
                     " The Gain mode has no gain for this filter: only the dry signal plays.") &&
                !contains(line.text, "Silent"),
            "no figure, Mix 50%: " + line.text);
    no_clipping.mix = 0;
    line = host_status(no_figure, layout, true, no_clipping);
    require(contains(line.text, " Mix 0%: only the dry signal plays.") &&
                !contains(line.text, "has no gain") && !contains(line.text, "Silent"),
            "no figure, Mix 0%: " + line.text);
}
} // namespace

int main() {
    const auto failed = convolver::test::run_cases(
        {
            {"defaults_unchanged", defaults_unchanged},
            {"settings_keep_history", settings_keep_history},
            {"gain_and_mix_against_oracle", gain_and_mix_against_oracle},
            {"ramps", ramps},
            {"ramps_follow_time", ramps_follow_time},
            {"ramp_endpoints", ramp_endpoints},
            {"unequal_mix", unequal_mix},
            {"latency_choices", latency_choices},
            {"settings_text", settings_text},
            {"settings_text_in_comma_locale",
             [] { convolver::test::in_comma_locale("settings text", settings_text); }},
            {"diagnostics_follow_settings", diagnostics_follow_settings},
            {"no_filter_names_choosing", no_filter_names_choosing},
            {"gain_modes", gain_modes},
            {"filter_estimates", filter_estimates},
            {"status_names_settings", status_names_settings},
            {"estimate_keeps_history", estimate_keeps_history},
            {"restore_keeps_history_with_estimate", restore_keeps_history_with_estimate},
        },
        [] { audio_thread = false; });
    std::printf("worst Estimated and Clip-safe oracle error %.3g of the output peak\n",
                worst_mode_relative);
    std::printf("worst gain and mix oracle error %.3g of the output peak (%s)\n", worst_relative,
                worst_case.c_str());
    if (failed)
        return 1;
    std::cout << "host settings passed\n";
}
