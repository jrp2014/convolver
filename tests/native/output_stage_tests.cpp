// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-20: what HostProcessor does with each output's trim, polarity, mute,
// solo and delay, and "Never play unfiltered sound", checked frame by frame
// against a direct double-precision model that shares no code with it, and
// without allocation on the audio thread. The model starts from what a
// processor with nothing adjusted plays, which native.host and
// native.host_settings check against their own oracle.
#include "audio_thread_allocation.hpp"
#include "cases.hpp"
#include "convolver/host.hpp"
#include "require.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iostream>
#include <limits>
#include <map>
#include <numbers>
#include <random>
#include <span>
#include <string>
#include <thread>
#include <type_traits>
#include <vector>

using namespace convolver;
namespace {
using ::convolver::test::require;
template <class T> using Channels = std::vector<std::vector<T>>;
using Plays = std::vector<HostOutputPlay>;
double worst_float = 0, worst_double = 0; // Against the model, full scale 1.

struct Event {
    std::size_t frame;
    std::function<void(HostProcessor&)> run;
};

// Plays `input` in callbacks of `callback` frames, cut where an event falls,
// so that the event is what the control side did before that frame.
template <class T>
Channels<T> play(HostProcessor& host, const Channels<T>& input, std::size_t outputs,
                 std::size_t callback, const std::vector<Event>& events = {},
                 const std::function<void(std::size_t, std::size_t)>& after = {}) {
    const auto frames = input.front().size();
    Channels<T> output(outputs, std::vector<T>(frames));
    std::vector<const T*> in(input.size());
    std::vector<T*> out(outputs);
    auto next = events.begin();
    for (std::size_t at = 0; at < frames;) {
        for (; next != events.end() && next->frame == at; ++next)
            next->run(host);
        auto n = std::min(callback, frames - at);
        if (next != events.end())
            n = std::min(n, next->frame - at);
        for (std::size_t c = 0; c < in.size(); ++c)
            in[c] = input[c].data() + at;
        for (std::size_t c = 0; c < outputs; ++c)
            out[c] = output[c].data() + at;
        audio_thread = true;
        const bool ok = host.process(in, out, n);
        audio_thread = false;
        require(ok, "the processor refused a callback");
        if (after)
            after(at, n);
        at += n;
    }
    return output;
}
Event outputs_at(std::size_t frame, Plays plays) {
    return {frame, [plays](HostProcessor& h) { h.set_outputs(plays); }};
}

template <class T>
Channels<T> noise(std::mt19937& random, std::size_t channels, std::size_t frames, double level) {
    std::uniform_real_distribution<double> sample(-level, level);
    Channels<T> v(channels, std::vector<T>(frames));
    for (auto& channel : v)
        for (auto& x : channel)
            x = static_cast<T>(sample(random));
    return v;
}

// Each output from its own input through a few taps, and a cross path.
Configuration filter(int rate, std::size_t channels, float scale = 1) {
    Configuration c{rate, channels, channels, 0, {}, {}, {}};
    for (std::size_t o = 0; o < channels; ++o) {
        FilterPath p;
        p.impulse = {.5f * scale, .25f * scale, -.125f * scale};
        p.inputs = {{o, 1}};
        p.outputs = {{o, 1.f - .1f * static_cast<float>(o)}};
        c.paths.push_back(p);
    }
    FilterPath cross;
    cross.impulse = {0, .0625f};
    cross.inputs = {{channels - 1, 1}};
    cross.outputs = {{0, 1}};
    c.paths.push_back(cross);
    return c;
}

std::size_t frames_for(int rate, int at_48k) {
    return static_cast<std::size_t>(std::floor(static_cast<double>(rate) * at_48k / 48000 + .5));
}

// The model of one output, from the whole of what it plays unadjusted: each
// frame's factor and delay from the design's words, not from the stage's
// state. `events` hold frame and what the output is set to; the first is what
// it starts with.
struct Setting {
    std::size_t frame;
    HostOutputPlay play;
};
template <class T>
std::vector<double> model(const std::vector<T>& today, const std::vector<Setting>& settings,
                          int rate) {
    const auto ramp = frames_for(rate, 64), fade = frames_for(rate, 256);
    std::vector<double> gain(today.size()), result(today.size());
    // The factor: a straight line from the value at the change. Setting the
    // same factor again is no change, so a line in progress goes on.
    double value = settings.front().play.gain, from = value, to = value;
    std::size_t changed = 0;
    for (std::size_t t = 0, i = 0; t < today.size(); ++t) {
        for (; i < settings.size() && settings[i].frame == t; ++i)
            if (settings[i].play.gain != to) {
                from = value;
                to = settings[i].play.gain;
                changed = t;
            }
        const double along = static_cast<double>(t - changed + 1) / static_cast<double>(ramp);
        value = gain[t] = from + (to - from) * std::min(1., along);
    }
    // The delay: one crossfade at a time, each to the newest value.
    const auto delayed = [&](std::size_t t, std::size_t delay) {
        return t < delay                            ? 0.
               : delay && !std::is_same_v<T, float> ? static_cast<float>(today[t - delay])
                                                    : static_cast<double>(today[t - delay]);
    };
    const auto wanted = [&](std::size_t t) {
        std::size_t delay = 0;
        for (const auto& s : settings)
            if (s.frame <= t)
                delay = s.play.delay;
        return delay;
    };
    std::size_t now = settings.front().play.delay;
    for (std::size_t t = 0; t < today.size();) {
        const auto next = wanted(t);
        if (next == now) {
            result[t] = delayed(t, now);
            ++t;
            continue;
        }
        for (std::size_t k = 1; k <= fade && t < today.size(); ++k, ++t) {
            const double share = static_cast<double>(k) / static_cast<double>(fade);
            result[t] = delayed(t, now) * (1 - share) + delayed(t, next) * share;
        }
        now = next;
    }
    for (std::size_t t = 0; t < today.size(); ++t)
        result[t] *= gain[t];
    return result;
}

template <class T>
void compare(const std::vector<T>& played, const std::vector<double>& expected,
             const std::string& what) {
    // Rounding alone: each type to its own precision (the model reads a delayed
    // double as the float the delay line holds).
    constexpr double bound = std::is_same_v<T, float> ? 6e-8 : 1e-15;
    auto& worst = std::is_same_v<T, float> ? worst_float : worst_double;
    for (std::size_t t = 0; t < played.size(); ++t) {
        const double error = std::abs(played[t] - expected[t]);
        worst = std::max(worst, error);
        require(error <= bound, what + ": frame " + std::to_string(t) + " played " +
                                    std::to_string(played[t]) + ", expected " +
                                    std::to_string(expected[t]));
    }
}

template <class T>
void same_bits(const std::vector<T>& a, const std::vector<T>& b, const std::string& what) {
    using Bits = std::conditional_t<sizeof(T) == 4, std::uint32_t, std::uint64_t>;
    for (std::size_t t = 0; t < a.size(); ++t)
        require(std::bit_cast<Bits>(a[t]) == std::bit_cast<Bits>(b[t]),
                what + ": frame " + std::to_string(t) + " differs");
}

// Nothing adjusted, or everything put back to neutral before any audio, is
// today's output bit for bit: through bypass, a replacement and Mix.
template <class T> void neutral_case() {
    std::mt19937 random(0xed6e20);
    const auto input = noise<T>(random, 2, 6000, .9);
    const auto run = [&](const std::vector<Plays>& sets) {
        HostSettings s;
        s.mix = .7;
        s.gain_db = -3;
        HostProcessor host(filter_playback(filter(48000, 2)), 512, s);
        for (const auto& plays : sets)
            host.set_outputs(plays);
        return play<T>(
            host, input, 2, 300,
            {{1000, [](HostProcessor& h) { h.set_bypass(true); }},
             {2000, [](HostProcessor& h) { h.set_bypass(false); }},
             {3000, [](HostProcessor& h) { h.replace(filter_playback(filter(48000, 2, .5f))); }}});
    };
    const auto plain = run({}), set = run({Plays(2)}), back = run({{{-.5, 40}, {0, 9}}, {}});
    for (std::size_t c = 0; c < 2; ++c) {
        same_bits(plain[c], set[c], "neutral settings");
        same_bits(plain[c], back[c], "settings put back to neutral");
    }
}
void neutral_is_untouched() {
    neutral_case<float>();
    neutral_case<double>();
}

// Each setting from the first frame, at every rate and callback size.
template <class T> void settings_case(int rate, std::size_t callback) {
    std::mt19937 random(static_cast<unsigned>(rate) + static_cast<unsigned>(callback));
    const auto most = HostProcessor::max_output_delay_frames(rate);
    require(most == frames_for(rate, 2400), "the longest delay is not 50 ms");
    const Plays plays{{std::pow(10., -3. / 20), 0}, {-1, 1}, {.25, most}, {0, 7}, {1, most - 1}};
    const auto input = noise<T>(random, 5, std::max<std::size_t>(most + 1500, 2 * callback), .9);
    HostProcessor plain(filter_playback(filter(rate, 5)), callback),
        host(filter_playback(filter(rate, 5)), callback);
    host.set_outputs(plays);
    const auto today = play<T>(plain, input, 5, callback),
               played = play<T>(host, input, 5, callback);
    for (std::size_t c = 0; c < 5; ++c)
        compare(played[c], model(today[c], {{0, plays[c]}}, rate),
                std::to_string(rate) + " Hz, callbacks of " + std::to_string(callback) +
                    ", output " + std::to_string(c + 1));
}
void settings_against_model() {
    for (const int rate : {44100, 48000, 96000, 192000})
        for (const std::size_t callback : {1u, 64u, 333u, 1024u, 4096u}) {
            if (callback == 1 && rate > 48000)
                continue; // One frame at a time is the same loop at any rate.
            settings_case<float>(rate, callback);
            settings_case<double>(rate, callback);
        }
}

// Changes at random moments, many of them inside the ramp or crossfade of the
// one before, while the filter, Gain and bypass change too; and the callback
// size never shows in the result.
template <class T> void changes_case(unsigned seed, int rate) {
    std::mt19937 random(seed);
    const std::size_t frames = 24000;
    const auto most = HostProcessor::max_output_delay_frames(rate);
    const auto input = noise<T>(random, 3, frames, .9);
    std::uniform_real_distribution<double> gain(-1, 1);
    const auto any = [&] {
        Plays plays(3);
        for (auto& p : plays) {
            const auto kind = random() % 4;
            p.gain = kind == 0 ? 0 : kind == 1 ? 1 : gain(random);
            p.delay = random() % 3 ? random() % (most + 1) : 0;
        }
        return plays;
    };
    std::vector<Event> plain_events{
        {5000, [](HostProcessor& h) { h.set_gain_db(-9); }},
        {9000, [=](HostProcessor& h) { h.replace(filter_playback(filter(rate, 3, .5f))); }},
        {15000, [](HostProcessor& h) { h.set_bypass(true); }}};
    std::array<std::vector<Setting>, 3> settings;
    auto events = plain_events;
    std::map<std::size_t, Plays> sets{{0, any()}, {5000, any()}, {9100, any()}, {15010, any()}};
    for (std::size_t at = 1; at < frames; at += 1 + random() % (random() % 2 ? 90 : 1500))
        sets.emplace(at, any());
    for (const auto& [frame, plays] : sets) {
        events.push_back(outputs_at(frame, plays));
        for (std::size_t c = 0; c < 3; ++c)
            settings[c].push_back({frame, plays[c]});
    }
    std::ranges::sort(events, {}, &Event::frame); // Order within a frame changes nothing.
    HostProcessor plain(filter_playback(filter(rate, 3)), 4096);
    const auto today = play<T>(plain, input, 3, 512, plain_events);
    Channels<T> first;
    for (const std::size_t callback : {512u, 77u, 4096u}) {
        HostProcessor host(filter_playback(filter(rate, 3)), 4096);
        const auto played = play<T>(host, input, 3, callback, events);
        for (std::size_t c = 0; c < 3; ++c) {
            compare(played[c], model(today[c], settings[c], rate),
                    "changes at " + std::to_string(rate) + " Hz, seed " + std::to_string(seed) +
                        ", output " + std::to_string(c + 1));
            if (!first.empty())
                same_bits(first[c], played[c], "another callback size");
        }
        if (first.empty())
            first = played;
    }
}
void changes_against_model() {
    for (unsigned seed = 1; seed <= 3; ++seed) {
        changes_case<float>(seed, 48000);
        changes_case<double>(seed + 100, seed % 2 ? 44100 : 96000);
    }
}

// The first setting while audio plays: the factor ramps at once, and a delay
// starts when the stage has kept that much audio, so nothing is missing.
void first_setting_while_playing() {
    std::mt19937 random(0xf125);
    const auto input = noise<float>(random, 2, 12000, .9);
    for (const std::size_t callback : {100u, 1024u}) {
        HostProcessor plain(filter_playback(filter(48000, 2)), 1024),
            host(filter_playback(filter(48000, 2)), 1024);
        const auto today = play<float>(plain, input, 2, callback);
        const auto played = play<float>(
            host, input, 2, callback,
            {outputs_at(3000, {{-.5, 2400}, {1, 7}}), outputs_at(8000, {{-.5, 2000}, {.5, 2400}})});
        const std::vector<Setting> first{
            {0, {}}, {3000, {-.5, 0}}, {5400, {-.5, 2400}}, {8000, {-.5, 2000}}},
            second{{0, {}}, {3007, {1, 7}}, {8000, {.5, 2400}}};
        compare(played[0], model(today[0], first, 48000), "a first delay of 50 ms");
        compare(played[1], model(today[1], second, 48000), "a first delay of 7 frames");
    }
}

// Full scale through every pair of factors and delays, cut short by a third
// setting mid-ramp: never louder than the louder of the settings it joins,
// and no step between frames larger than the ramp's own slope.
void no_transition_is_louder_or_clicks() {
    const std::vector<double> gains{1, -1, 0, .5, -.25, .063};
    const std::vector<std::size_t> delays{0, 1, 700, 2400};
    Configuration identity{48000, 1, 1, 0, {}, {}, {}};
    identity.paths = {{{1.f}, {{0, 1}}, {{0, 1}}}};
    for (const bool alternating : {false, true}) {
        Channels<float> input(1, std::vector<float>(6000, 1.f));
        if (alternating)
            for (std::size_t t = 1; t < input[0].size(); t += 2)
                input[0][t] = -1.f;
        for (const double a : gains)
            for (const double b : gains)
                for (const auto d : delays) {
                    HostProcessor host(filter_playback(identity), 512);
                    host.set_outputs(Plays{{a, d}});
                    const double c = -a / 2;
                    const auto e = delays[(d + 1) % delays.size()];
                    const auto played =
                        play<float>(host, input, 1, 128,
                                    {outputs_at(3000, {{b, e}}), outputs_at(3030, {{c, d}})});
                    const double most = std::max({std::abs(a), std::abs(b), std::abs(c)});
                    // The change at 3000 runs 64 frames at most, the one at
                    // 3030 starts from where it was.
                    const double slope =
                        std::max(std::abs(b - a), std::abs(c - a) + std::abs(b - a)) / 64;
                    for (std::size_t t = 2990; t < 6000; ++t) {
                        const double now = played[0][t], before = played[0][t - 1];
                        require(std::abs(now) <= most * (1 + 1e-7), "a transition was louder");
                        if (!alternating)
                            require(std::abs(now - before) <= slope + 1e-7, "a transition clicked");
                    }
                }
    }
}

// A two-way crossover for one speaker pair as 4 in, 4 out: the tweeters on
// outputs 1 and 2 take nothing below the crossover. `never` is the box.
Configuration tweeters_first(std::size_t inputs = 4) {
    // A difference filter: nothing at 0 Hz, which stands for the bass.
    Configuration c{48000, inputs, 4, 0, {}, {}, {}};
    for (std::size_t o = 0; o < 4; ++o)
        c.paths.push_back({o < 2 ? std::vector<float>{.5f, -.5f} : std::vector<float>{.5f, .5f},
                           {{o % 2, 1}},
                           {{o, 1}}});
    return c;
}
double loudest(const std::vector<float>& v, std::size_t from, std::size_t to) {
    double most = 0;
    for (auto t = from; t < to; ++t)
        most = std::isfinite(v[t]) ? std::max(most, std::abs(static_cast<double>(v[t])))
                                   : std::numeric_limits<double>::infinity();
    return most;
}
void nothing_unfiltered_reaches_a_tweeter() {
    const Channels<float> bass(4, std::vector<float>(12000, .5f));
    // As the processor is told by a filter Convolver takes for a correction.
    auto playback = filter_playback(tweeters_first());
    playback.dry = true;
    for (const bool never : {false, true}) {
        HostProcessor host(playback, 512);
        host.set_never_unfiltered(never);
        const auto played = play<float>(host, bass, 4, 100,
                                        {{2000, [](HostProcessor& h) { h.set_bypass(true); }},
                                         {4000, [](HostProcessor& h) { h.set_bypass(false); }},
                                         {6000, [](HostProcessor& h) { h.set_mix(.25); }},
                                         {8000, [&](HostProcessor& h) { h.replace(playback); }},
                                         {10000, [](HostProcessor& h) { h.set_bypass(true); }}});
        for (std::size_t c = 0; c < 2; ++c)
            if (never)
                // Frame 0 and the filter fading in at 8000 play the
                // filter's own response to a signal that starts there.
                require(loudest(played[c], 1, 8000) == 0 && loudest(played[c], 8001, 12000) == 0,
                        "the bass reached a tweeter");
            else
                require(loudest(played[c], 2100, 4000) == .5, "the control case has no bass");
        if (never) {
            require(loudest(played[2], 2100, 4000) == 0, "bypass still played a woofer");
            // Mix is ignored, as for any filter without a dry signal.
            require(played[2][7900] == .5f, "Mix changed the filtered signal");
        }
    }
    // Ticked and unticked under bypass: a ramp to silence and back.
    HostProcessor host(playback, 512);
    host.set_bypass(true);
    const auto played =
        play<float>(host, bass, 4, 100,
                    {{3000, [](HostProcessor& h) { h.set_never_unfiltered(true); }},
                     {5000, [](HostProcessor& h) { h.set_never_unfiltered(false); }}});
    for (std::size_t t = 0; t < 12000; ++t) {
        const double expected = t < 3000 ? .5
                                : t < 5000
                                    ? .5 * std::max(0., 1 - (static_cast<double>(t) - 2999) / 64)
                                    : .5 * std::min(1., (static_cast<double>(t) - 4999) / 64);
        require(std::abs(played[0][t] - expected) < 1e-7, "the box did not ramp");
    }
    // Ticked before anything plays, as in a project that reopens with Bypass
    // on or Mix below 100%, and after a reset: silent from the first frame.
    for (const bool bypass : {true, false}) {
        HostSettings s;
        s.mix = bypass ? 1 : .25;
        HostProcessor reopened(playback, 512, s);
        reopened.set_never_unfiltered(true);
        reopened.set_bypass(bypass);
        for (int start = 0; start < 2; ++start) {
            const auto first = play<float>(reopened, bass, 4, 100);
            // With Mix, frame 0 is the filter's own response to a start.
            require(loudest(first[0], bypass ? 0 : 1, 12000) == 0 && std::abs(first[0][0]) <= .25f,
                    "a start with the box ticked let the bass through");
            reopened.reset();
        }
    }
    // Mute, solo (the others at 0) and polarity over bypass, a filter with
    // another routing, and a reset: a silenced tweeter stays silent.
    HostProcessor muted(playback, 512);
    muted.set_outputs(Plays{{0, 0}, {-1, 100}, {1, 0}, {1, 0}});
    const auto output = play<float>(
        muted, bass, 4, 100,
        {{1000, [](HostProcessor& h) { h.set_bypass(true); }},
         {3000, [](HostProcessor& h) { h.set_bypass(false); }},
         {4000, [](HostProcessor& h) { h.replace(filter_playback(tweeters_first(2))); }},
         {7000, [](HostProcessor& h) { h.reset(); }},
         {7000, [](HostProcessor& h) { h.set_bypass(true); }}});
    require(loudest(output[0], 0, 12000) == 0, "a muted output played");
    require(output[1][2500] == -.5f, "polarity does not apply under bypass");
}

// A setting on one output leaves the others bit for bit as they were, in
// every Gain mode.
void one_output_never_moves_another() {
    std::mt19937 random(0x0119);
    const auto input = noise<float>(random, 3, 4000, .9);
    for (const auto mode : {GainMode::set, GainMode::estimate, GainMode::no_clipping}) {
        auto playback = filter_playback(filter(48000, 3));
        playback.gains = filter_gains(filter(48000, 3));
        HostSettings s;
        s.gain_mode = mode;
        HostProcessor plain(playback, 512, s), host(playback, 512, s);
        const auto today = play<float>(plain, input, 3, 256);
        const auto played = play<float>(host, input, 3, 256,
                                        {outputs_at(500, {{1, 0}, {-.1, 900}, {1, 0}}),
                                         outputs_at(2000, {{1, 0}, {0, 0}, {1, 0}})});
        same_bits(today[0], played[0], "the output before the one adjusted");
        same_bits(today[2], played[2], "the output after the one adjusted");
        require(played[1] != today[1], "the adjusted output did not change");
    }
}

// The meters, the count over full scale and the silence flag describe what
// the host receives, not what came into the stage.
void meters_show_what_leaves() {
    Configuration loud{48000, 1, 3, 0, {}, {}, {}};
    loud.paths = {{{2.f}, {{0, 1}}, {{0, 1}, {1, 1}, {2, 1}}}};
    HostProcessor host(filter_playback(loud), 512);
    host.set_outputs(Plays{{.25, 0}, {0, 0}, {-1, 1000}});
    Channels<float> input(1, std::vector<float>(2000, 0.f));
    std::fill_n(input[0].begin(), 200, 1.f);
    std::vector<std::uint64_t> flags;
    play<float>(host, input, 3, 100, {},
                [&](std::size_t, std::size_t) { flags.push_back(host.silent_outputs()); });
    const auto m = host.meters();
    require(m.outputs[0].peak == .5f && m.outputs[0].overs == 0, "a trimmed output's meter");
    require(m.outputs[1].peak == 0 && m.outputs[1].level == 0, "a muted output's meter");
    require(m.outputs[2].peak == 2 && m.outputs[2].overs == 200, "a delayed output's meter");
    for (std::size_t i = 0; i < flags.size(); ++i) {
        const std::uint64_t expected = (i < 2 ? 0u : 1u) | 2u | (i == 10 || i == 11 ? 0u : 4u);
        require(flags[i] == expected, "the silence flags of callback " + std::to_string(i));
    }
}

// A callback longer than the processor's own chunk of 1024 frames is silent
// only if every chunk was: sound that starts, or arrives late, in the second.
void silence_flag_across_chunks() {
    Configuration identity{48000, 1, 2, 0, {}, {}, {}};
    identity.paths = {{{1.f}, {{0, 1}}, {{0, 1}, {1, 1}}}};
    std::vector<float> in(4096), a(4096), b(4096);
    const auto call = [&](const Plays& plays, std::size_t at) {
        HostProcessor host(filter_playback(identity), 4096);
        host.set_outputs(plays);
        std::ranges::fill(in, 0.f);
        in[at] = 1;
        const std::vector<const float*> from{in.data()};
        const std::vector<float*> to{a.data(), b.data()};
        require(host.process(from, to, 4096), "a long callback was refused");
        return host.silent_outputs();
    };
    require(call({}, 1500) == 0, "sound in the second chunk was flagged as silence");
    require(call({}, 10) == 0, "sound in the first chunk was flagged as silence");
    require(call({{0, 0}, {1, 1500}}, 10) == 1, "a delayed or a muted output's flag");
    require(call({{1, 1500}, {1, 1500}}, 3000) == 3, "sound still in the delay was flagged");
}

// Every output is given the same settings each time while audio plays, so if
// they ever differ in a call, the audio thread read part of a set.
void a_set_arrives_whole() {
    constexpr std::size_t outputs = 8, frames = 32;
    Configuration identity{48000, 1, outputs, 0, {}, {}, {}};
    identity.paths = {{{1.f}, {{0, 1}}, {}}};
    for (std::size_t c = 0; c < outputs; ++c)
        identity.paths[0].outputs.push_back({c, 1});
    HostProcessor host(filter_playback(identity), frames);
    std::atomic<bool> stop{false}, torn{false};
    std::atomic<std::size_t> calls{0};
    std::thread audio([&] {
        std::vector<float> in(frames, .5f);
        Channels<float> out(outputs, std::vector<float>(frames));
        const std::vector<const float*> from{in.data()};
        std::vector<float*> to;
        for (auto& channel : out)
            to.push_back(channel.data());
        audio_thread = true;
        while (!stop.load(std::memory_order_relaxed)) {
            host.process(from, to, frames);
            for (std::size_t c = 1; c < outputs; ++c)
                if (out[c] != out[0])
                    torn.store(true, std::memory_order_relaxed);
            calls.fetch_add(1, std::memory_order_relaxed);
        }
        audio_thread = false;
    });
    std::mt19937 random(0x3e7);
    std::uniform_real_distribution<double> gain(-1, 1);
    Plays plays(outputs);
    // Sets as fast as they can be made, for as long as the audio thread needs
    // to have met many of them half written if it could.
    while (calls.load(std::memory_order_relaxed) < 20000 && !torn.load(std::memory_order_relaxed)) {
        std::ranges::fill(plays, HostOutputPlay{gain(random), random() % 2401});
        host.set_outputs(plays);
    }
    stop.store(true, std::memory_order_relaxed);
    audio.join();
    require(!torn.load(), "a call played part of one set and part of another");
}

void tail_and_reset() {
    HostProcessor host(filter_playback(filter(48000, 2)), 512);
    const auto alone = host.tail_frames();
    host.set_outputs(Plays{{.5, 0}, {0, 0}});
    require(host.tail_frames() == alone, "a trim lengthened the tail");
    host.set_outputs(Plays{{1, 3}});
    require(host.tail_frames() == alone + 2400, "one delay is not 50 ms of tail");
    host.set_outputs({});
    require(host.tail_frames() == alone + 2400, "the tail shrank while a delay faded out");
    // After a reset nothing of the time before comes out of the delay, and
    // the newest settings play from the first frame.
    const Channels<float> ones(2, std::vector<float>(3000, .5f));
    host.set_outputs(Plays{{1, 2400}, {1, 0}});
    play<float>(host, ones, 2, 512);
    host.set_outputs(Plays{{1, 1000}, {.5, 0}});
    host.reset();
    HostProcessor fresh(filter_playback(filter(48000, 2)), 512);
    fresh.set_outputs(Plays{{1, 1000}, {.5, 0}});
    const auto a = play<float>(host, ones, 2, 512), b = play<float>(fresh, ones, 2, 512);
    for (std::size_t c = 0; c < 2; ++c)
        same_bits(a[c], b[c], "after a reset");
}

// Values the control side should never send are brought within range, an
// output without a buffer is passed over and counts as silent, and settings
// for outputs the filter lacks do nothing.
void values_out_of_range() {
    const auto nan = std::numeric_limits<double>::quiet_NaN();
    const Channels<float> ones(2, std::vector<float>(9000, .5f));
    Configuration identity{48000, 2, 2, 0, {}, {}, {}};
    for (std::size_t c = 0; c < 2; ++c)
        identity.paths.push_back({{1.f}, {{c, 1}}, {{c, 1}}});
    HostProcessor host(filter_playback(identity), 512);
    host.set_outputs(Plays{{nan, 0}, {-7, 1u << 30}, {.5, 5}, {.5, 5}});
    const auto played = play<float>(host, ones, 2, 512);
    require(loudest(played[0], 0, 9000) == 0, "a factor that is not a number played");
    require(played[1][2399] == 0 && played[1][2400] == -.5f, "a factor or delay out of range");
    host.set_outputs(Plays{{.5, 10}, {.5, 0}});
    std::vector<float> second(512);
    const std::vector<const float*> in{ones[0].data(), ones[1].data()};
    const std::vector<float*> out{nullptr, second.data()};
    for (int i = 0; i < 4; ++i)
        require(host.process(in, out, 512), "a missing buffer was refused");
    require(second[511] == .25f && host.meters().outputs[0].level < .5f, "a missing buffer");
}

// An output the host gives no buffer for a while: what it would have played
// then is silence in its delay, and a ramp started meanwhile has ended.
void a_buffer_missing_for_a_while() {
    std::mt19937 random(0xb0f);
    const auto input = noise<float>(random, 1, 6000, .9);
    Configuration identity{48000, 1, 1, 0, {}, {}, {}};
    identity.paths = {{{1.f}, {{0, 1}}, {{0, 1}}}};
    const std::vector<std::array<std::size_t, 2>> delays{{0, 0}, {500, 900}};
    for (const auto& [first, second] : delays) {
        HostProcessor host(filter_playback(identity), 100);
        host.set_outputs(Plays{{1, first}});
        std::vector<float> played(6000);
        for (std::size_t at = 0; at < 6000; at += 100) {
            const bool missing = at >= 1000 && at < 3000;
            if (at == 2000)
                host.set_outputs(Plays{{-.5, second}});
            const std::vector<const float*> in{input[0].data() + at};
            const std::vector<float*> out{missing ? nullptr : played.data() + at};
            require(host.process(in, out, 100), "a missing buffer was refused");
        }
        auto today = input[0];
        std::fill(today.begin() + 1000, today.begin() + 3000, 0.f);
        auto expected = model(today, {{0, {1, first}}, {2000, {-.5, second}}}, 48000);
        std::fill(expected.begin() + 1000, expected.begin() + 3000, 0.);
        compare(played, expected, "a buffer missing for a while");
    }
}
} // namespace

int main(int argc, char** argv) {
    const auto failed = convolver::test::run_selected(
        {
            {"neutral_is_untouched", neutral_is_untouched},
            {"settings_against_model", settings_against_model},
            {"changes_against_model", changes_against_model},
            {"first_setting_while_playing", first_setting_while_playing},
            {"no_transition_is_louder_or_clicks", no_transition_is_louder_or_clicks},
            {"nothing_unfiltered_reaches_a_tweeter", nothing_unfiltered_reaches_a_tweeter},
            {"one_output_never_moves_another", one_output_never_moves_another},
            {"meters_show_what_leaves", meters_show_what_leaves},
            {"silence_flag_across_chunks", silence_flag_across_chunks},
            {"a_set_arrives_whole", a_set_arrives_whole},
            {"tail_and_reset", tail_and_reset},
            {"values_out_of_range", values_out_of_range},
            {"a_buffer_missing_for_a_while", a_buffer_missing_for_a_while},
        },
        argc, argv, [] { audio_thread = false; });
    std::cout << "worst error against the model, full scale 1: float " << worst_float << ", double "
              << worst_double << '\n';
    if (failed)
        return 1;
    std::cout << "output stage passed\n";
}
