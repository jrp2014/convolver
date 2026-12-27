// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-4: two filters in one HostProcessor, both hearing everything while one
// plays. Each case compares the output with processors that were never
// interrupted, one for each filter, joined by a crossfade where a switch
// belongs, at several callback sizes. Nothing allocates on the audio thread.
#include "cases.hpp"
#include "comparison.hpp"
#include "convolver/host.hpp"
#include "uninterrupted.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <memory>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using namespace convolver;
using namespace convolver::test;
namespace {
constexpr std::array<std::size_t, 3> callbacks{1, 61, 4096};

Event selected(std::size_t frame, std::size_t slot) {
    return {frame, [slot](HostProcessor& h) { require(h.select(slot), "a slot was refused"); }};
}
Event filled(std::size_t frame, const Configuration& c, std::size_t slot = 1) {
    return {frame, [c, slot](HostProcessor& h) { h.replace(playback(c), slot); }};
}
Event removed(std::size_t frame, std::size_t slot) {
    return {frame, [slot](HostProcessor& h) { require(h.remove(slot), "a slot was not removed"); }};
}
// What a filter plays that hears nothing before frame `from`.
std::vector<float> heard_from(const Side& s, std::vector<float> input, std::size_t from) {
    std::fill_n(input.begin(), from, 0.f);
    return uninterrupted(s, input);
}
// `sides` in turn, each taking over at its frame.
std::vector<double> in_turn(const std::vector<float>& first,
                            const std::vector<std::pair<std::size_t, std::vector<float>>>& sides) {
    std::vector<double> v(first.begin(), first.end());
    for (const auto& [at, side] : sides)
        for (std::size_t t = at; t < v.size(); ++t) {
            const double blend = static_cast<double>(std::min(t - at + 1, fade)) / fade;
            v[t] = (1 - blend) * v[t] + blend * side[t];
        }
    return v;
}

// Loaded together, either filter is there at once, each time, with its whole
// history: a hole, a wait or a cold start shows.
void switches_at_once() {
    const auto a = decay(700, 2), b = decay(2500, 3);
    const auto input = noise(9000);
    for (const std::size_t latency : {std::size_t{0}, std::size_t{256}})
        for (const auto callback : callbacks) {
            const auto s = with(-3, 1, latency);
            HostProcessor host(filter_playback(a), callback, s);
            host.replace(playback(b), 1);
            const auto output = play(host, input, callback,
                                     {selected(1001, 1), selected(5003, 0), selected(6007, 1)});
            const auto pa = uninterrupted({a, s}, input), pb = uninterrupted({b, s}, input);
            close(output, in_turn(pa, {{1001, pb}, {5003, pa}, {6007, pb}}),
                  "latency " + std::to_string(latency) + ", callback " + std::to_string(callback));
            require(host.playing_slot() == 1 && !host.waiting_frames(), "the slot that plays");
        }
}

// Adding, replacing and removing the filter that does not play leaves the one
// that plays as it was, bit for bit.
void beside_what_plays() {
    const auto a = decay(700, 2);
    const auto input = noise(9000);
    const auto alone = uninterrupted({a}, input);
    HostProcessor host(filter_playback(a), 64);
    require(!host.remove(0) && !host.remove(1) && !host.remove(2) && !host.select(2),
            "an empty slot or the only filter was removed");
    const auto output =
        play(host, input, 64,
             {filled(1000, decay(900, 3)),
              filled(1500, decay(1200, 4)),
              {1500, [](HostProcessor& h) { require(!h.waiting_frames(), "nothing is to play"); }},
              removed(3001, 1),
              filled(4000, decay(300, 5)),
              filled(4000, decay(400, 6)),
              filled(4100, decay(500, 7)),
              removed(4100, 1)});
    require(output == alone, "a filter beside the one that plays changed it");
}

// Selected during its wait, the filter is heard once it has heard its whole
// tail, later than three seconds too; afterwards at once.
void waits_for_the_rest() {
    const auto a = decay(300, 2);
    const std::size_t at = 1000;
    for (const std::size_t taps : {std::size_t{2000}, longest + 3000}) {
        const auto b = decay(taps, 3);
        const auto input = noise(taps + 6000);
        const auto pa = uninterrupted({a}, input), pb = heard_from({b}, input, at);
        for (const std::size_t asked : {at, at + 700, at + taps - 2, at + taps + 500}) {
            const auto from = std::max(asked, at + taps - 1);
            HostProcessor host(filter_playback(a), 61);
            std::optional<std::size_t> said;
            close(play(host, input, 61,
                       {filled(at, b),
                        selected(asked, 1),
                        {asked + 1, [&](HostProcessor& h) { said = h.waiting_frames(); }}}),
                  in_turn(pa, {{from, pb}}), "asked for at frame " + std::to_string(asked));
            require(said.value_or(0) == (from > asked ? from - asked - 1 : 0), "the wait said");
        }
    }
}

// Asking for the filter that plays, as late as the last frame of the wait,
// cancels the switch: the output is as if nothing had been asked.
void cancelled() {
    const auto a = decay(300, 2), b = decay(2000, 3);
    const auto input = noise(5000);
    const auto alone = uninterrupted({a, with(-3, .5)}, input);
    for (const auto callback : callbacks)
        for (const std::size_t again : {std::size_t{1200}, std::size_t{2998}}) {
            HostProcessor host(filter_playback(a), callback, with(-3, .5));
            require(play(host, input, callback,
                         {filled(1000, b), selected(1100, 1), selected(again, 0)}) == alone,
                    "a cancelled switch changed the output");
        }
}

// A request during a crossfade starts at the frame after it, whatever the
// callback size, and the newest wins.
void during_a_crossfade() {
    const auto a = decay(300, 2), b = decay(800, 3);
    const auto input = noise(4000);
    const std::size_t at = 2000;
    const auto pa = uninterrupted({a}, input), pb = uninterrupted({b}, input);
    for (const auto callback : callbacks)
        for (const std::size_t again : {at + 1, at + fade - 1}) {
            HostProcessor host(filter_playback(a), callback);
            host.replace(playback(b), 1);
            close(play(host, input, callback, {selected(at, 1), selected(again, 0)}),
                  in_turn(pa, {{at, pb}, {at + fade, pa}}), "back during the crossfade");
            HostProcessor twice(filter_playback(a), callback);
            twice.replace(playback(b), 1);
            close(play(twice, input, callback,
                       {selected(at, 1), selected(at + 1, 0), selected(again, 1)}),
                  in_turn(pa, {{at, pb}}), "back and forth during the crossfade");
        }
}

// Replacing the filter that plays goes on as with one filter, the other beside
// it; asked for meanwhile, the other plays at once.
void replaced_beside_another() {
    const auto a = decay(700, 2), b = decay(500, 3), c = decay(1500, 4);
    const auto input = noise(7000);
    const std::size_t at = 2000, heard = at + 1499;
    const auto pa = uninterrupted({a}, input), pb = uninterrupted({b}, input),
               pc = heard_from({c}, input, at);
    const auto host_of = [&] {
        auto host = std::make_unique<HostProcessor>(filter_playback(a), 61);
        host->replace(playback(b), 1);
        return host;
    };
    close(play(*host_of(), input, 61, {filled(at, c, 0), selected(5000, 1), selected(6000, 0)}),
          in_turn(pa, {{heard, pc}, {5000, pb}, {6000, pc}}), "replaced, then compared");
    close(play(*host_of(), input, 61, {filled(at, c, 0), selected(at + 300, 1), selected(4000, 0)}),
          in_turn(pa, {{at + 300, pb}, {4000, pc}}), "the other during the wait");
    // Removing the filter that plays, or the one that waits to.
    close(play(*host_of(), input, 61, {removed(at, 0)}), in_turn(pa, {{at, pb}}),
          "the filter that plays removed");
    close(play(*host_of(), input, 61, {filled(at, c, 0), removed(at + 100, 0)}),
          in_turn(pa, {{at + 100, pb}}), "the filter that waits removed");
    HostProcessor host(filter_playback(a), 61);
    require(play(host, input, 61, {filled(at, c), selected(at, 1), removed(at + 100, 1)}) == pa,
            "a filter asked for and removed was heard");
    // Everything replaced has been freed or is handed over to be.
    const auto start = std::chrono::steady_clock::now();
    while (host.has_retired() && std::chrono::steady_clock::now() - start < std::chrono::seconds(5))
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    require(!host.has_retired(), "a removed filter was not freed");
}

// A project or preset with a pair: both arrive together, the chosen one waits
// as any replacement does, and the other is there once it has heard its tail.
void pair_restored() {
    const auto a = decay(300, 2), b = decay(900, 3), c = decay(1500, 4), d = decay(1000, 5);
    const auto input = noise(7000);
    const std::size_t at = 2000;
    const auto pa = uninterrupted({a}, input), pc = heard_from({c}, input, at),
               pd = heard_from({d}, input, at);
    for (const std::size_t plays : {std::size_t{0}, std::size_t{1}}) {
        HostProcessor host(filter_playback(a), 61);
        host.replace(playback(b), 1);
        const auto both = [&](HostProcessor& h) {
            require(h.publish(h.prepare(playback(c), 0), h.prepare(playback(d), 1), plays),
                    "a pair was refused");
        };
        const auto output =
            play(host, input, 61, {{at, both}, {at + 1, both}, selected(5000, plays ^ 1)});
        const auto from_next = heard_from({plays ? d : c}, input, at + 1),
                   other = heard_from({plays ? c : d}, input, at + 1);
        close(output, in_turn(pa, {{at + 1 + (plays ? 999 : 1499), from_next}, {5000, other}}),
              "a restored pair");
        require(host.playing_slot() == (plays ^ 1), "the slot after a restore");
        // The same pair again plays on with its history.
        auto same = playback(plays ? c : d);
        same.playing = true;
        require(host.keep(same, plays ^ 1) && !host.keep(same, 2), "a running filter was not kept");
    }
    HostProcessor host(filter_playback(a), 61);
    require(!host.publish(host.prepare(playback(c), 0), host.prepare(playback(d), 0), 0) &&
                !host.publish(host.prepare(playback(c), 0), host.prepare(playback(d), 1), 2),
            "two filters for one slot were taken");
    // Before any audio the chosen one plays from the first frame.
    require(host.publish(host.prepare(playback(c), 0), host.prepare(playback(d), 1), 1), "refused");
    require(play(host, input, 61) == uninterrupted({d}, input), "a pair before any audio");
    // And after a reset both start afresh.
    host.reset();
    close(play(host, input, 61, {selected(3000, 0)}),
          in_turn(uninterrupted({d}, input), {{3000, uninterrupted({c}, input)}}), "after a reset");
}

// Match levels turns the louder filter down to the quieter, whatever gain each
// plays at, and nothing is heard of the difference in a switch.
void matched_levels() {
    const auto tap = [](float gain) { return mono({gain}); };
    const std::vector<float> input(3000, .5f);
    const auto level = [](float gain) { return 20 * std::log10(double(gain)); };
    const auto of = [&](float gain, std::optional<double> own = {}) {
        auto p = filter_playback(tap(gain));
        p.level_db = level(gain);
        p.offset_db = own.value_or(0);
        p.gains = {level(.3f / gain), level(.2f)};
        return p;
    };
    const auto settled = [&](HostProcessor& host, std::size_t slot, float expected,
                             const std::string& what) {
        host.select(slot);
        const auto output = play(host, std::vector<float>(400, .5f), 61);
        if (std::abs(output.back() - .5f * expected) > 1e-6f)
            throw std::runtime_error(what + ": " + std::to_string(output.back() * 2) +
                                     ", expected " + std::to_string(expected));
    };
    {
        HostProcessor host(of(.25f), 61);
        host.set_match_levels(true);
        host.replace(of(.5f), 1);
        for (const float v : play(host, input, 61, {selected(500, 1), selected(1500, 0)}))
            require(v == .125f, "a switch between matched filters was heard");
        // On its own a filter plays as it is.
        require(host.remove(0), "not removed");
        settled(host, 1, .5f, "alone");
    }
    {
        // Added to a louder one, the match ramps in; off, it ramps out.
        HostProcessor host(of(.5f), 61);
        host.set_match_levels(true);
        const auto output = play(host, input, 61,
                                 {{500, [&](HostProcessor& h) { h.replace(of(.25f), 1); }},
                                  {1500, [](HostProcessor& h) { h.set_match_levels(false); }}});
        for (std::size_t t = 0; t < output.size(); ++t) {
            const float expected = t < 500 || t >= 1500 + ramp   ? .25f
                                   : t >= 500 + ramp && t < 1500 ? .125f
                                                                 : output[t];
            require(output[t] == expected && output[t] <= .25f && output[t] >= .125f,
                    "the match did not ramp to its level");
        }
        settled(host, 1, .25f, "matching off");
    }
    HostProcessor host(of(.25f), 61, with(-6));
    host.set_match_levels(true);
    host.replace(of(.5f, -12), 1);
    const float db6 = std::pow(10.f, -.3f), db12 = std::pow(10.f, -.6f);
    // B is louder by 6 dB but has 12 dB of its own.
    settled(host, 0, .5f * db6 * db12, "an own offset");
    settled(host, 1, .5f * db6 * db12, "an own offset, the other side");
    host.update_level(level(.5f), 0, 1);
    settled(host, 1, .25f * db6, "the own offset cleared");
    // Estimated plays both at 0.3 of the input, Clip-safe at a fifth of each.
    host.set_gain_mode(GainMode::estimate);
    settled(host, 0, .3f, "Estimated");
    settled(host, 1, .3f, "Estimated, the other side");
    host.set_gain_mode(GainMode::no_clipping);
    settled(host, 1, .05f, "Clip-safe");
    host.set_gain_mode(GainMode::set);
    // A filter with no level, or silent in this mode, is not matched.
    auto unknown = of(.125f);
    unknown.level_db.reset();
    unknown.gains = {std::nullopt, std::nullopt};
    host.replace(unknown, 0);
    settled(host, 0, .125f * db6, "no level");
    settled(host, 1, .5f * db6, "beside no level");
    host.update_level(level(.125f), 0, 0);
    settled(host, 1, .125f * db6, "a level found later");
    host.set_gain_mode(GainMode::estimate);
    settled(host, 1, .3f, "beside a filter without a gain");
}

// By the loudness worked out from the filters, a mono filter, a stereo or
// wider one and No filter are heard equally loud on 1, 2 and 6 channels. The
// taps are single, so the power that comes out is the loudness.
void matched_by_loudness() {
    for (const std::size_t n : {std::size_t{1}, std::size_t{2}, std::size_t{6}}) {
        Configuration one = mono({.5f}), each = mono({}), none = mono({1.f});
        each.input_channels = each.output_channels = n;
        each.paths.clear();
        for (std::size_t i = 0; i < n; ++i)
            each.paths.push_back(
                {{0.f, .9f / static_cast<float>(i + 1)}, {{i, 1}}, {{n - 1 - i, 1}}});
        std::array<HostPlayback, 3> sides{filter_playback(one), filter_playback(each),
                                          filter_playback(none)};
        for (const std::size_t mono_side : {0u, 2u})
            sides[mono_side].each_channel = n;
        sides[0].level_db = *pink_level_db(one) + channels_level_db(n);
        sides[1].level_db = pink_level_db(each);
        sides[2].level_db = channels_level_db(n);
        sides[2].plain = sides[2].unfiltered = true;
        const auto power = [&](HostProcessor& host, std::size_t slot) {
            host.select(slot);
            std::vector<float> in(4096 * n, .5f), out(4096 * n);
            std::vector<const float*> inputs;
            std::vector<float*> outputs;
            for (std::size_t i = 0; i < n; ++i) {
                inputs.push_back(in.data() + i * 4096);
                outputs.push_back(out.data() + i * 4096);
            }
            require(host.process(inputs, outputs, 4096), "refused");
            double sum = 0;
            for (const auto* channel : outputs)
                sum += std::pow(double(channel[4095]), 2);
            return sum;
        };
        for (std::size_t a = 0; a < 3; ++a)
            for (std::size_t b = 0; b < 3; ++b) {
                HostProcessor host(sides[a], 4096);
                const double before = power(host, 0);
                host.set_match_levels(true);
                host.replace(sides[b], 1);
                const double first = power(host, 0), second = power(host, 1);
                require(std::abs(10 * std::log10(first / second)) < 1e-4 &&
                            first <= before * (1 + 1e-6),
                        "filters with different channels are not matched");
            }
    }
}

// Nothing is played any more, and the switch still brings the other filter's
// tail, on the output it belongs to; the end of a longer one is heard too.
void after_the_music() {
    const auto a = decay(300, 2);
    auto b = decay(5000, 3);
    b.output_delays = {1000};
    auto input = noise(12000);
    std::fill(input.begin() + 2000, input.end(), 0.f);
    const auto pa = uninterrupted({a}, input), pb = uninterrupted({b}, input);
    for (const auto callback : callbacks)
        for (const std::size_t at : {std::size_t{2100}, std::size_t{4000}, std::size_t{7900}}) {
            HostProcessor host(filter_playback(a), callback);
            host.replace(playback(b), 1);
            close(play(host, input, callback, {selected(at, 1)}), in_turn(pa, {{at, pb}}),
                  "a switch in the tail");
        }
}

// No filter as a side: Gain, Gain mode and Mix leave it alone, matching does
// not, and "Never play unfiltered sound" silences it.
void no_filter() {
    auto none = filter_playback(mono({1.f}));
    none.plain = none.unfiltered = true;
    none.level_db = 0;
    auto filter = filter_playback(mono({.5f}));
    filter.level_db = -6.0206;
    HostProcessor host(filter, 61, with(-20, .3));
    host.replace(none, 1);
    host.select(1);
    const std::vector<float> input(400, .5f);
    require(play(host, input, 61).back() == .5f, "Gain or Mix changed No filter");
    host.set_gain_mode(GainMode::estimate);
    require(play(host, input, 61).back() == .5f, "Gain mode changed No filter");
    host.set_gain_mode(GainMode::set);
    host.set_mix(1);
    host.set_match_levels(true);
    const auto matched = play(host, input, 61).back();
    host.select(0);
    require(std::abs(matched - .025f) < 1e-6f &&
                std::abs(play(host, input, 61).back() - matched) < 1e-6f,
            "No filter was not matched");
    host.select(1);
    host.set_never_unfiltered(true);
    require(play(host, input, 61).back() == 0, "unfiltered sound played");
}

// A preset for the filter that plays brings settings, and the other filter is
// asked for while it waits; a muted instance; a delay for Match timing.
void with_the_rest() {
    const auto a = decay(300, 2), b = decay(700, 3), c = decay(1500, 4);
    const auto input = noise(6000);
    const auto own = with(-3), preset = with(-20);
    const auto pb = uninterrupted({b, own}, input);
    {
        HostProcessor host(filter_playback(a), 61, own);
        host.replace(playback(b), 1);
        const auto output = play(host, input, 61,
                                 {selected(500, 1),
                                  {2000,
                                   [&](HostProcessor& h) {
                                       h.replace(playback(c, preset), 1);
                                       h.set_gain_db(-20);
                                   }},
                                  selected(5000, 0)});
        close(output,
              in_turn(uninterrupted({a, own}, input), {{500, pb},
                                                       {3499, heard_from({c, preset}, input, 2000)},
                                                       {5000, uninterrupted({a, preset}, input)}}),
              "a preset for one of the two");
    }
    {
        auto late = playback(a);
        late.delay_frames = 400;
        auto delayed = a;
        delayed.output_delays = {400};
        HostProcessor host(filter_playback(b), 61);
        const auto tail = host.tail_frames();
        host.replace(late, 1);
        require(tail == 699 && host.tail_frames() == 699, "the longer tail");
        host.replace(playback(c), 0);
        require(host.tail_frames() == 1499, "the longer tail of the pair");
        host.select(1);
        require(play(host, input, 61) == uninterrupted({delayed}, input), "a delayed filter");
        late.delay_frames = 1600;
        host.replace(late, 1);
        require(host.tail_frames() == 1899, "a tail with a delay");
    }
    {
        HostProcessor host(filter_playback(a), 61);
        host.replace(playback(b), 1);
        host.silence();
        for (const float v : play(host, input, 61, {selected(1000, 1)}))
            require(v == 0, "a muted pair was heard");
        host.replace(playback(c), 0);
        host.select(0);
        require(play(host, input, 61).back() != 0, "a filter published after mute() is silent");
    }
}

// Random orders of every change, against a small model of the rules.
unsigned rounds = 60;
void any_order() {
    std::mt19937 random(4);
    const auto below = [&](std::size_t n) {
        return std::uniform_int_distribution<std::size_t>(0, n - 1)(random);
    };
    struct Voice {
        std::vector<float> out;
        std::size_t tail = 0, ready = 0;
    };
    for (unsigned round = 0; round < rounds; ++round) {
        const std::size_t callback = std::array<std::size_t, 4>{1, 7, 61, 300}[below(4)];
        const std::size_t latency = below(2) * 64;
        const auto input = noise(6000, round + 10);
        const auto settings = with(-3, .5, latency);
        const auto voice = [&](const Configuration& c, std::size_t from) {
            const auto tail = c.paths[0].impulse.size() - 1;
            return Voice{heard_from({c, settings}, input, from), tail,
                         from ? from + latency + tail : 0};
        };
        auto first = decay(1 + below(1200), round + 100);
        HostProcessor host(filter_playback(first), callback, settings);
        std::array<std::optional<Voice>, 2> slots{voice(first, 0), std::nullopt};
        std::array<std::optional<Configuration>, 2> pending;
        std::array<bool, 2> there{true, false}, gone{};
        // The slot asked for; what is heard, and what takes over (or both the
        // same) with how far it has faded in.
        std::size_t asked = 0, slot = 0;
        Voice heard = *slots[0];
        bool changing = false;
        std::size_t faded = 0;
        std::vector<double> expected;
        std::vector<float> output;
        const auto turn = [&](std::size_t to, bool given) {
            if (!slots[to])
                return;
            if (to == slot && !given)
                return;
            // Back to what is still heard: it stays, if its slot has it yet.
            if (changing && !given && slots[to]->out == heard.out) {
                changing = false;
            } else {
                changing = true;
                faded = 0;
            }
            slot = to;
        };
        for (std::size_t t = 0; t < input.size();) {
            if (t && !below(4)) {
                const auto which = below(2);
                switch (below(4)) {
                case 0:
                    there[which] = true;
                    pending[which] = decay(1 + below(1200), unsigned(t));
                    host.replace(playback(*pending[which]), which);
                    break;
                case 1:
                    if (there[which]) {
                        asked = which;
                        host.select(which);
                    }
                    break;
                case 2:
                    require(host.remove(which) == (there[0] && there[1]), "a removal");
                    if (there[0] && there[1]) {
                        there[which] = false;
                        gone[which] = true;
                        pending[which].reset();
                        if (asked == which)
                            asked ^= 1;
                    }
                    break;
                default:
                    break;
                }
            }
            const bool fading = changing && t >= slots[slot]->ready;
            if (!fading) {
                bool given = false;
                for (std::size_t i = 0; i < 2; ++i) {
                    if (std::exchange(gone[i], false))
                        slots[i].reset();
                    if (pending[i]) {
                        slots[i] = voice(*pending[i], t);
                        given = given || i == asked;
                        pending[i].reset();
                    }
                }
                turn(asked, given);
            }
            const auto n = std::min(callback, input.size() - t);
            for (std::size_t i = 0; i < n; ++i) {
                const auto at = t + i;
                if (!changing)
                    turn(asked, false);
                double v = heard.out[at];
                if (changing && at >= slots[slot]->ready) {
                    const double blend = double(++faded) / fade;
                    v = (1 - blend) * v + blend * slots[slot]->out[at];
                    if (faded == fade) {
                        heard = *slots[slot];
                        changing = false;
                    }
                }
                expected.push_back(v);
            }
            const std::vector<float> piece(input.begin() + std::ptrdiff_t(t),
                                           input.begin() + std::ptrdiff_t(t + n));
            const auto played = play(host, piece, callback);
            output.insert(output.end(), played.begin(), played.end());
            t += n;
        }
        close(output, expected, "round " + std::to_string(round));
    }
}
} // namespace
int main(int argc, char** argv) {
    if (argc > 1)
        rounds = static_cast<unsigned>(std::stoul(argv[1]));
    const auto failed = test::run_cases({{"switches_at_once", switches_at_once},
                                         {"beside_what_plays", beside_what_plays},
                                         {"waits_for_the_rest", waits_for_the_rest},
                                         {"cancelled", cancelled},
                                         {"during_a_crossfade", during_a_crossfade},
                                         {"replaced_beside_another", replaced_beside_another},
                                         {"pair_restored", pair_restored},
                                         {"matched_levels", matched_levels},
                                         {"matched_by_loudness", matched_by_loudness},
                                         {"after_the_music", after_the_music},
                                         {"no_filter", no_filter},
                                         {"with_the_rest", with_the_rest},
                                         {"any_order", any_order}},
                                        [] { audio_thread = false; });
    std::cout << "worst error against uninterrupted processors, full scale 1: " << worst << '\n';
    if (!failed)
        std::cout << "pairs passed\n";
    return failed ? 1 : 0;
}
