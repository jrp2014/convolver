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
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <filesystem>
#include <functional>
#include <future>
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

// A pause between two listening rounds: whatever is asked for with it, the
// output is the same until the silence, which hides every change, and then what
// was asked for plays with its whole history.
void paused() {
    constexpr std::size_t at = 2003, silent = rate / 2;
    const auto a = decay(700, 2), b = decay(2500, 3);
    const auto input = noise(20000);
    const auto pa = uninterrupted({a}, input), pb = uninterrupted({b}, input);
    const auto expected = [&](const std::vector<float>& before, const std::vector<float>& after,
                              std::size_t length) {
        std::vector<double> v(before.begin(), before.end());
        for (std::size_t t = at; t < v.size(); ++t) {
            const auto since = t - at + 1;
            const auto up = since > ramp + length ? std::min(since - ramp - length, ramp) : 0;
            v[t] = since < ramp ? v[t] * static_cast<double>(ramp - since) / ramp
                                : after[t] * static_cast<double>(up) / ramp;
        }
        return v;
    };
    const Event pause{at, [](HostProcessor& h) { h.pause(silent); }};
    for (const auto callback : callbacks) {
        const auto what = ", callback " + std::to_string(callback);
        const auto run = [&](std::vector<Event> events) {
            HostProcessor host(filter_playback(a), callback);
            host.replace(playback(b), 1);
            events.insert(events.begin(), pause);
            return play(host, input, callback, events);
        };
        close(run({}), expected(pa, pa, silent), "a pause alone" + what);
        close(run({selected(at, 1)}), expected(pa, pb, silent), "the other after it" + what);
        close(run({selected(at + 10, 1)}), expected(pa, pb, silent),
              "one asked for on the way to it" + what);
        close(run({selected(at, 1), selected(at + 300, 0)}), expected(pa, pa, silent),
              "the first again" + what);
        // One that must hear its tail first prolongs the silence.
        const auto late = run({filled(at, decay(9000, 4), 0)});
        const auto pc = heard_from({decay(9000, 4)}, input, at);
        std::size_t back = at + ramp;
        while (back < late.size() && late[back] == 0)
            ++back;
        require(back > at + 8000 && back < at + 9000 + 2 * 4096 + fade,
                "a long wait: back at " + std::to_string(back) + what);
        close(std::vector<float>(late.end() - 500, late.end()),
              std::vector<double>(pc.end() - 500, pc.end()), "after a long wait" + what);
        // Before any audio it starts at once, and a reset ends it.
        HostProcessor host(filter_playback(a), callback);
        host.pause(silent);
        require(play(host, noise(100), callback, {}) == std::vector<float>(100),
                "a pause at the start");
        host.reset();
        require(play(host, input, callback, {}) == pa, "a pause outlived a reset");
        host.reset();
        host.pause(silent);
        host.pause(0);
        require(play(host, input, callback, {}) == pa, "a withdrawn pause faded in" + what);
    }
}

// A listener must not be able to tell the draw by timing the silence,
// or hear the outgoing filter still in the speaker delay on the way back.
void blind_return() {
    constexpr std::size_t loaded = 1000, at = loaded + 256, tail = 6000;
    const auto a = mono({.25f});
    std::vector<float> taps(tail + 1);
    taps.front() = -.5f;
    taps.back() = -.25f;
    const auto b = mono(taps);
    const std::vector<float> input(9000, 1);
    for (const auto delay : std::array<std::size_t, 3>{0, 80, 400}) {
        const Event outputs{
            0, [delay](HostProcessor& h) { h.set_outputs(std::array{HostOutputPlay{1, delay}}); }};
        const Event pause{at, [](HostProcessor& h) { h.pause(rate / 2); }};
        for (const auto draw : std::array<std::size_t, 2>{0, 1}) {
            const auto back = loaded + tail + fade + delay;
            std::vector<double> expected(input.size());
            for (std::size_t t = delay; t < at + ramp; ++t)
                expected[t] = .25 * static_cast<double>(at + ramp - 1 - std::max(t, at - 1)) / ramp;
            for (std::size_t t = back; t < input.size(); ++t)
                expected[t] =
                    (draw ? -.75 : .25) * static_cast<double>(std::min(ramp, t - back + 1)) / ramp;
            const auto what = "draw " + std::to_string(draw) + ", delay " + std::to_string(delay);
            replay({a}, input, {outputs, filled(loaded, b), pause, selected(at, draw)}, expected,
                   what, draw);
            // Selecting A while B waits cancels B's turn. It is still the
            // other possible draw, even though A is also the outgoing filter.
            replay({a}, input,
                   {outputs, filled(loaded, b), selected(loaded, 1), pause, selected(at, draw)},
                   expected, "already waiting, " + what, draw);
        }
    }
}

// A round that installs both filters (for example when matching timing)
// must not apply the ordinary three-second replacement limit to the draw.
void blind_new_pair() {
    const auto a = mono({.25f});
    std::vector<float> taps(longest + 1001);
    taps.front() = -.5f;
    taps.back() = -.25f;
    const auto b = mono(taps);
    for (const auto draw : std::array<std::size_t, 2>{0, 1}) {
        HostProcessor host(filter_playback(a), 4096);
        play(host, std::vector<float>(512, 1), 4096);
        host.pause(rate / 2);
        require(host.publish(host.prepare(playback(a), 0), host.prepare(playback(b), 1), draw),
                "publish the new pair");
        const auto back = ramp + taps.size() - 1 + fade;
        const auto output = play(host, std::vector<float>(back + ramp, 1), 4096);
        const auto sound =
            std::find_if(output.begin() + ramp, output.end(), [](float v) { return v != 0; });
        require(sound == output.end() - ramp &&
                    std::abs(output.back() - (draw ? -.75 : .25)) < 2e-6,
                "draw " + std::to_string(draw) + " resumed at " +
                    std::to_string(sound - output.begin()) + ", expected " + std::to_string(back));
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
            "an empty slot was chosen, or the only filter removed");
    require(!host.select(1), "an empty slot was chosen");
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
        same.held = same.slot = plays ^ 1;
        auto beside = playback(plays ? d : c);
        beside.held = beside.slot = plays;
        same.partner = std::make_shared<const HostPlayback>(beside);
        require(host.keep(same), "a running pair was not kept");
        same.held = 2;
        require(!host.keep(same), "a filter was kept that is not held");
    }
    HostProcessor host(filter_playback(a), 61);
    require(!host.publish(host.prepare(playback(c), 0), host.prepare(playback(d), 0), 0) &&
                !host.publish(host.prepare(playback(c), 0), host.prepare(playback(d), 1), 2),
            "two filters for one slot were taken");
    // Before any audio the chosen one plays from the first frame.
    require(host.publish(host.prepare(playback(c), 0), host.prepare(playback(d), 1), 1), "refused");
    require(play(host, input, 61) == uninterrupted({d}, input), "a pair before any audio");
    // A reset during a crossfade, with another request, plays that one.
    HostProcessor crossed(filter_playback(c), 16);
    crossed.replace(playback(d), 1);
    play(crossed, noise(48), 16, {{0, [](HostProcessor&) {}}, selected(16, 1), selected(32, 0)});
    crossed.reset();
    play(crossed, noise(16), 16);
    require(crossed.playing_slot() == 0, "the slot said after a reset");
    // And after a reset both start afresh.
    host.reset();
    close(play(host, input, 61, {selected(100, 0)}),
          in_turn(uninterrupted({d}, input), {{100, uninterrupted({c}, input)}}), "after a reset");
}

// Only what replaces the filter that plays, or a restored pair, is heard
// before its whole tail; and what is said of a wait before it is taken.
void waits_at_most() {
    const std::size_t at = 1000, taps = longest + 3000;
    const auto a = decay(300, 2), b = decay(200, 3), c = decay(taps, 4), d = decay(taps, 5);
    const auto input = noise(at + taps + 2000);
    const auto pa = uninterrupted({a}, input);
    {
        HostProcessor host(filter_playback(a), 61);
        host.replace(playback(b), 1);
        const auto both = [&](HostProcessor& h) {
            require(h.publish(h.prepare(playback(d), 0), h.prepare(playback(c), 1), 1), "refused");
        };
        close(play(host, input, 61, {{at, both}}),
              in_turn(pa, {{at + longest, heard_from({c}, input, at)}}),
              "a restored pair that plays the other slot");
    }
    {
        // The filter waiting beside the one that plays is replaced.
        HostProcessor host(filter_playback(a), 61);
        close(play(host, input, 61, {filled(500, c), selected(500, 1), filled(at, d)}),
              in_turn(pa, {{at + taps - 1, heard_from({d}, input, at)}}),
              "another filter beside the one that plays");
    }
    HostProcessor host(filter_playback(a), 61);
    std::array<std::optional<std::size_t>, 4> said;
    std::array<std::size_t, 2> playing{};
    play(host, input, 61,
         {{500,
           [&](HostProcessor& h) {
               h.replace(playback(c), 0);
               h.replace(playback(b), 1);
               said[0] = h.waiting_frames();
           }},
          {600,
           [&](HostProcessor& h) {
               said[1] = h.waiting_frames();
               h.replace(playback(d), 1);
               said[2] = h.waiting_frames();
           }},
          {700,
           [&](HostProcessor& h) {
               h.select(1);
               said[3] = h.waiting_frames();
               playing[0] = h.playing_slot();
           }},
          {800, [&](HostProcessor& h) { playing[1] = h.playing_slot(); }}});
    // The filter left when the one that plays is removed waits for its tail.
    HostProcessor remaining(filter_playback(a), 61);
    std::array<std::optional<std::size_t>, 2> wait;
    play(remaining, input, 61,
         {{500,
           [&](HostProcessor& h) {
               h.replace(playback(c), 1);
               h.remove(0);
               wait[0] = h.waiting_frames();
           }},
          {600, [&](HostProcessor& h) { wait[1] = h.waiting_frames(); }}});
    require(wait[0] == taps - 1 && wait[1] == taps - 1 - 100, "the wait said after a removal");
    require(said[0] == longest && said[1] == longest - 100 && said[2] == said[1] &&
                said[3] == taps - 1 - 100 && playing[0] == 0 && playing[1] == 0,
            "the wait or the slot said");
}

// What reaches the processor between two callbacks is all in place at the
// next, in whatever order it came.
void before_it_is_taken() {
    const auto a = decay(300, 2), b = decay(400, 3), c = decay(500, 4), d = decay(600, 5),
               e = decay(200, 6);
    const auto input = noise(3000);
    using Change = std::function<void(HostProcessor&)>;
    const auto plays = [&](const Change& change, const Configuration& expected, std::size_t taps,
                           const char* what) {
        HostProcessor host(filter_playback(a), 61);
        host.replace(playback(b), 1);
        close(play(host, input, 61, {{1000, change}}),
              in_turn(uninterrupted({a}, input),
                      {{1000 + taps - 1, heard_from({expected}, input, 1000)}}),
              what);
    };
    const auto both = [&](HostProcessor& h, std::size_t which) {
        require(h.publish(h.prepare(playback(c), 0), h.prepare(playback(d), 1), which), "refused");
    };
    plays([&](HostProcessor& h) { both(h, 1), h.replace(playback(e), 0); }, d, 600,
          "the other filter of a pair replaced");
    plays([&](HostProcessor& h) { both(h, 1), h.replace(playback(e), 1); }, e, 200,
          "the chosen filter of a pair replaced");
    plays([&](HostProcessor& h) { both(h, 1), h.select(0); }, c, 500, "a slot after the pair");
    plays(
        [&](HostProcessor& h) {
            h.select(0);
            both(h, 1);
        },
        d, 600, "a pair after a slot");
    plays([&](HostProcessor& h) { both(h, 0), h.remove(1); }, c, 500, "the other removed");
    plays([&](HostProcessor& h) { both(h, 0), h.remove(0); }, d, 600, "the chosen removed");
    // Before any audio too.
    HostProcessor fresh(filter_playback(a), 61);
    both(fresh, 1);
    fresh.select(0);
    require(play(fresh, input, 61) == uninterrupted({c}, input),
            "a slot after a pair at the start");
    // Settings that came with the filter that does not play are not the
    // other's: the change is heard at once.
    HostProcessor host(filter_playback(a), 61);
    const auto change = [&](HostProcessor& h) {
        h.replace(playback(b, with(-20)), 1);
        h.replace(playback(a), 0);
        h.set_gain_db(-20);
    };
    const auto output = play(host, input, 61, {{1000, change}});
    const auto low = uninterrupted({a, with(-20)}, input);
    for (std::size_t t = 1000 + ramp; t < input.size(); ++t)
        require(std::abs(output[t] - low[t]) < 1e-6f, "a change of Gain waited for a filter");
}

// A filter removed before the audio thread takes it leaves nothing waiting
// for it, whichever slot it was for.
void removed_before_it_is_taken() {
    const auto a = decay(300, 2), b = decay(400, 3), c = decay(2000, 4);
    const auto input = noise(6000);
    // The slot, whether it plays, and whether it was empty before.
    struct Removal {
        std::size_t slot;
        bool plays, empty;
    };
    const std::vector<Removal> removals{
        {0, false, false}, {0, true, false}, {1, false, false}, {1, true, false}, {1, false, true}};
    for (const auto& removal : removals) {
        const auto slot = removal.slot;
        const bool plays = removal.plays, empty = removal.empty;
        const auto& stays = slot ? a : b;
        // Any setting that came with it, or was to start with it.
        for (const int what : {0, 1, 2, 3}) {
            auto first = playback(a), second = playback(b);
            first.gains = second.gains = {0, -20};
            HostProcessor host(first, 61);
            if (!empty)
                host.replace(second, 1);
            host.select(plays ? slot : slot ^ 1);
            if (what == 2) // A mute, to be lifted.
                host.set_outputs(std::vector<HostOutputPlay>{{0, 0}}, 0);
            std::optional<std::size_t> said = 1;
            const auto change = [&](HostProcessor& h) {
                auto p = playback(c, what == 0 ? std::optional(with(-20)) : std::nullopt);
                p.at_once = what == 3;
                if (what == 1)
                    h.bring_gain_mode(GainMode::no_clipping);
                h.replace(p, slot);
                require(h.remove(slot) && !h.select(slot), "not removed");
                if (what == 0)
                    h.set_gain_db(-20);
                if (what == 1)
                    h.set_gain_mode(GainMode::no_clipping);
                if (what == 2)
                    h.set_outputs(std::vector<HostOutputPlay>{{.1, 0}}, h.publications());
                require(!h.waiting_frames().value_or(0), "waits for a filter that is gone");
            };
            const auto output =
                play(host, input, 61,
                     {{1000, change},
                      {1200, [&](HostProcessor& h) { said = h.waiting_frames(); }},
                      {3000, [&](HostProcessor& h) { h.replace(playback(c), slot ^ 1); }}});
            require(!said, "waits for a filter that is gone, once audio plays");
            const auto before = uninterrupted({stays}, input);
            const float factor = what == 3 ? 1.f : .1f;
            for (std::size_t t = 1100; t < 4999; ++t)
                require(std::abs(output[t] - before[t] * factor) < 1e-6f,
                        "a change waited for a filter that is gone, or the next file did not wait");
        }
    }
}

#ifdef __linux__
// The thread that frees filters ends once there is nothing more to free,
// whatever was dropped or removed.
std::size_t threads() {
    std::size_t n = 0;
    for ([[maybe_unused]] const auto& thread :
         std::filesystem::directory_iterator("/proc/self/task"))
        ++n;
    return n;
}
const std::size_t threads_at_start = threads(); // A sanitizer can have its own.
void freeing_thread_ends() {
    const auto input = noise(500);
    HostProcessor host(filter_playback(decay(10, 1)), 61);
    const auto ends = [&](const char* after) {
        play(host, input, 61);
        const auto from = std::chrono::steady_clock::now();
        while (threads() > threads_at_start) {
            if (std::chrono::steady_clock::now() - from > std::chrono::seconds(10))
                throw std::runtime_error(std::string("the freeing thread runs on after ") + after);
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
    };
    play(host, input, 61);
    ends("nothing");
    host.replace(playback(decay(10, 2)), 1);
    ends("a second filter");
    host.replace(playback(decay(10, 3)), 1);
    host.replace(playback(decay(10, 4)), 1);
    ends("a filter never taken");
    host.replace(playback(decay(10, 5)), 0);
    host.remove(0);
    ends("a filter removed before it was taken");
    host.replace(playback(decay(10, 6)), 0);
    host.remove(1);
    ends("a removal");
}
#endif

// Ask for a pause while the callback finishes an ordinary fade. The
// negative filter must never get ahead of the pause, even when the request
// races the last frame of the fade or arrives after the callback.
void pause_during_fade() {
    for (const bool publish : {false, true}) {
        const auto tap = [](float gain) {
            auto c = mono({gain});
            c.sample_rate = 192000;
            return playback(c);
        };
        // One-frame scratch makes the progress inside a callback observable.
        HostProcessor host(tap(.25f), 1);
        require(host.set_max_frames(2048), "long callback refused");
        host.replace(tap(-.5f), 1);
        play(host, {1.f}, 1);
        host.replace(tap(.5f), 0);
        play(host, {1.f}, 1);
        auto next = host.prepare(tap(-.25f));
        const auto before = host.meters().frames;
        auto audio = std::async(std::launch::async,
                                [&] { return play(host, std::vector<float>(2048, 1), 2048); });
        while (host.meters().frames == before &&
               audio.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            std::this_thread::yield();
        host.pause(4096);
        if (publish)
            host.publish(std::move(next));
        else
            require(host.select(1), "the partner is missing");
        const auto output = audio.get();
        require(std::ranges::all_of(output, [](float v) { return v >= 0; }),
                "a change overtook the pause");
        require(play(host, std::vector<float>(6000, 1), 2048).back() == (publish ? -.25f : -.5f),
                "the change did not play after the pause");
    }
}

// A live audio thread that never pauses: whatever it is doing when a filter
// is filled, chosen, replaced or removed, the newest request is what plays.
void newest_request_wins_live() {
    const auto tap = [](float gain) { return filter_playback(mono({gain})); };
    HostProcessor host(tap(.5f), 16);
    std::atomic<bool> stop{false};
    std::atomic<unsigned> calls{0};
    std::atomic<float> heard{0};
    std::thread audio([&] {
        std::array<float, 16> in{}, out{};
        in.fill(1);
        const std::array<const float*, 1> inputs{in.data()};
        const std::array<float*, 1> outputs{out.data()};
        while (!stop) {
            audio_thread = true;
            host.process(inputs, outputs, 16);
            audio_thread = false;
            heard = out.back();
            ++calls;
        }
    });
    const auto settle = [&] {
        for (const auto from = calls.load(); calls - from < 12;)
            std::this_thread::yield();
    };
    std::string wrong;
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    for (unsigned round = 0; wrong.empty() && std::chrono::steady_clock::now() < until; ++round) {
        host.select(0);
        host.remove(1);
        host.replace(tap(.5f), 0);
        settle();
        const auto kind = round % 4;
        auto b = host.prepare(tap(.25f), 1), next = host.prepare(tap(.125f), kind == 1 ? 0 : 1),
             first = host.prepare(tap(.0625f), 0);
        float expected = .125f;
        if (kind == 2) {
            host.publish(std::move(first), std::move(b), 1);
        } else {
            host.publish(std::move(b));
            if (kind == 3)
                host.remove(0);
            else
                host.select(1);
        }
        if (kind == 3)
            host.publish(std::move(first));
        else
            host.publish(std::move(next));
        if (kind == 1 || kind == 3)
            expected = .25f;
        settle();
        if (host.playing_slot() != 1 || heard != expected)
            wrong = "round " + std::to_string(round) + ": slot " +
                    std::to_string(host.playing_slot()) + " plays at " + std::to_string(heard);
    }
    stop = true;
    audio.join();
    require(wrong.empty(), wrong);
}

// A cancelled switch leaves the ramps, the mute and the gain of the filter
// that plays as they would have been.
void cancelled_in_a_change() {
    const auto a = decay(300, 2), b = decay(2000, 3);
    const auto input = noise(4000);
    const auto quieter = [](HostProcessor& h) { h.set_gain_db(-20), h.set_mix(.3); };
    const auto fixed = [](HostProcessor& h) { h.set_gain_mode(GainMode::no_clipping); };
    const auto silenced = [](HostProcessor& h) { h.silence(); };
    // After silence() there is nothing to wait for, so only a request before.
    const std::vector<std::pair<Event, int>> changes{
        {{1100, quieter}, 1105}, {{1100, fixed}, 1105}, {{1100, silenced}, 1095}};
    for (const auto& [change, last] : changes)
        for (const int asked : {1095, 1100, 1105}) {
            if (asked > last)
                continue;
            std::array<std::vector<float>, 2> outputs;
            for (const bool ask : {false, true}) {
                auto p = filter_playback(a);
                p.gains = {-6, -9};
                HostProcessor host(p, 1, with(-3, .8));
                std::vector<Event> events{filled(1000, b), change};
                if (ask) {
                    const auto from = static_cast<std::size_t>(asked);
                    events.insert(from < change.frame ? events.end() - 1 : events.end(),
                                  selected(from, 1));
                    events.push_back(selected(1106, 0));
                }
                outputs[ask] = play(host, input, 1, events);
            }
            require(outputs[0] == outputs[1], "a cancelled switch changed what plays");
        }
    // Silenced before the other filter came, it stays so.
    HostProcessor host(filter_playback(a), 1, with(0, 1, 64));
    const auto output = play(host, input, 1,
                             {{1000,
                               [&](HostProcessor& h) {
                                   h.silence();
                                   h.replace(playback(b), 1);
                               }},
                              selected(1000, 1),
                              selected(1001, 0)});
    for (std::size_t t = 1000 + ramp; t < output.size(); ++t)
        require(output[t] == 0, "a cancelled switch lifted a mute");
    // The settings of a preset the switch was for reach the one that plays.
    const auto preset = [&](HostProcessor& h) {
        h.replace(playback(b, with(-20, .3)), 1);
        quieter(h);
    };
    HostProcessor waits(filter_playback(a), 1, with(-3, .8)),
        direct(filter_playback(a), 1, with(-3, .8));
    require(play(waits, input, 1,
                 {filled(1000, b), selected(1000, 1), {1100, preset}, selected(1200, 0)}) ==
                play(direct, input, 1, {{1200, quieter}}),
            "the settings of a cancelled preset");
}

// Match levels turned on while a switch waits is heard at once.
void matched_during_a_wait() {
    const auto of = [](float gain, std::size_t taps) {
        std::vector<float> h(taps);
        h[0] = gain;
        auto p = filter_playback(mono(std::move(h)));
        p.level_db = 20 * std::log10(double(gain));
        return p;
    };
    const std::vector<float> input(3000, .5f);
    const auto on = [](HostProcessor& h) { h.set_match_levels(true); };
    const auto off = [](HostProcessor& h) { h.set_match_levels(false); };
    HostProcessor host(of(.5f, 1), 61);
    host.set_match_levels(true);
    const auto output = play(host, input, 61,
                             {{500, [&](HostProcessor& h) { h.replace(of(.25f, 1500), 1); }},
                              selected(600, 1),
                              {800, off},
                              {1200, on}});
    const auto is = [&](std::size_t from, std::size_t to, float level) {
        for (std::size_t t = from; t < to; ++t)
            require(output[t] == level, "matching during a wait");
    };
    is(0, 500, .25f), is(500 + ramp, 800, .125f), is(800 + ramp, 1200, .25f);
    is(1200 + ramp, input.size(), .125f);
    // The one that plays keeps the match it had while a preset waits.
    HostProcessor held(of(.5f, 1), 61);
    held.set_match_levels(true);
    held.replace(of(.25f, 1500), 1);
    auto preset = of(.125f, 1500);
    preset.settings = HostSettings{};
    const auto kept = play(held, input, 61,
                           {{100, [&](HostProcessor& h) { h.replace(of(.25f, 1500), 1); }},
                            selected(100, 1),
                            {1000, [&](HostProcessor& h) { h.replace(preset, 1); }}});
    for (std::size_t t = 1000; t < 2499; ++t)
        require(kept[t] == .125f, "a waiting preset changed the match of what plays");
    require(kept.back() == .0625f, "a preset's own match");
    // Matching turned off is off for it too.
    held.select(0);
    require(play(held, input, 61).back() == .0625f, "matched to the preset");
    auto louder = of(.5f, 1500);
    louder.settings = HostSettings{};
    const auto freed =
        play(held, input, 61, {{100, [&](HostProcessor& h) { h.replace(louder, 0); }}, {500, off}});
    for (std::size_t t = 500 + ramp; t < 1599; ++t)
        require(freed[t] == .25f, "matching turned off");
}

// Silence before a filter arrives is taken off its wait beside another too.
void after_silence() {
    const auto a = decay(300, 2), b = decay(2000, 3);
    auto input = noise(6000);
    std::fill(input.begin() + 1000, input.begin() + 3500, 0.f);
    HostProcessor host(filter_playback(a), 61);
    close(play(host, input, 61, {filled(3400, b), selected(3600, 1)}),
          in_turn(uninterrupted({a}, input), {{3600, uninterrupted({b}, input)}}),
          "silence counted in the wait");
    // What a session brought is still at once if two files follow it before it is heard.
    HostProcessor opened(filter_playback(a), 61);
    const auto three = [&](HostProcessor& h) {
        auto session = playback(b);
        session.at_once = true;
        h.replace(session);
        h.replace(playback(decay(1500, 4)));
        h.replace(playback(decay(1500, 5)));
    };
    close(play(opened, input, 61, {{500, three}}),
          in_turn(uninterrupted({a}, input), {{500, heard_from({decay(1500, 5)}, input, 500)}}),
          "files after a session");
}

// While nothing plays that could be heard, the other filter comes in after
// the Latency block alone.
void nothing_plays() {
    const auto b = decay(2000, 3);
    const auto input = noise(4000);
    for (const std::size_t latency : {std::size_t{0}, std::size_t{64}}) {
        auto none = filter_playback(mono({1.f}));
        none.plain = none.unfiltered = true;
        HostProcessor host(none, 61, with(0, 1, latency));
        host.set_never_unfiltered(true);
        const auto output = play(host, input, 61, {filled(1000, b), selected(1200, 1)});
        const auto pb = heard_from({b, with(0, 1, latency)}, input, 1000);
        for (std::size_t t = 1200 + latency + fade; t < input.size(); ++t)
            require(std::abs(output[t] - pb[t]) < 1e-6f, "waited although nothing plays");
        for (std::size_t t = 0; t < 1200; ++t)
            require(output[t] == 0, "unfiltered sound played");
        // What is to start with a filter that then does not play starts.
        const auto allowed = [&](HostProcessor& h) {
            h.replace(playback(b), 1);
            h.set_never_unfiltered(false, h.publications());
        };
        HostProcessor lifted(none, 61, with(0, 1, latency));
        lifted.set_never_unfiltered(true);
        require(std::abs(play(lifted, input, 61, {{1000, allowed}}).back() -
                         input[input.size() - 1 - latency]) < 1e-6f,
                "a setting waited for a filter that does not play");
    }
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
        // Nor is there anything to match once the slot filled last is empty.
        host.set_match_levels(true);
        settled(host, 0, .25f, "matched");
        require(host.remove(1), "not removed");
        settled(host, 0, .5f, "beside a removed filter");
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
        host.replace(playback(decay(10, 5)), 1);
        host.replace(playback(decay(10, 6)), 0);
        require(host.tail_frames() == 1899, "a tail that shrank");
        // Match timing's delay is added to the filter's own.
        delayed.output_delays = {30};
        auto both = playback(delayed);
        both.delay_frames = 370;
        delayed.output_delays = {400};
        require(play(*std::make_unique<HostProcessor>(both, 61), input, 61) ==
                    uninterrupted({delayed}, input),
                "a delay beside the filter's own");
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
constexpr unsigned rounds = 60;
struct Voice {
    std::vector<float> out;
    std::size_t tail = 0, ready = 0;
};
void any_order() {
    std::mt19937 random(4);
    const auto below = [&](std::size_t n) {
        return std::uniform_int_distribution<std::size_t>(0, n - 1)(random);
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
            const auto n = std::min(callback, input.size() - t);
            for (std::size_t i = 0; i < n; ++i) {
                const auto at = t + i;
                // Pending loads and removals take effect as soon as the
                // fade ends, even between two samples of one callback.
                const bool fading = changing && at >= slots[slot]->ready;
                if (!fading) {
                    bool given = false;
                    for (std::size_t place = 0; place < 2; ++place) {
                        if (std::exchange(gone[place], false))
                            slots[place].reset();
                        if (pending[place]) {
                            slots[place] = voice(*pending[place], at);
                            given = given || place == asked;
                            pending[place].reset();
                        }
                    }
                    turn(asked, given);
                }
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
            if (!changing && asked == slot && !pending[0] && !pending[1])
                require(host.playing_slot() == slot && !host.waiting_frames(), "the slot said");
            output.insert(output.end(), played.begin(), played.end());
            t += n;
        }
        close(output, expected, "round " + std::to_string(round));
    }
}
} // namespace
int main(int argc, char** argv) {
    const std::vector<test::Case> cases = {
        {"switches_at_once", switches_at_once},
        {"paused", paused},
        {"blind_return", blind_return},
        {"blind_new_pair", blind_new_pair},
        {"beside_what_plays", beside_what_plays},
        {"waits_for_the_rest", waits_for_the_rest},
        {"cancelled", cancelled},
        {"during_a_crossfade", during_a_crossfade},
        {"replaced_beside_another", replaced_beside_another},
        {"pair_restored", pair_restored},
        {"waits_at_most", waits_at_most},
        {"before_it_is_taken", before_it_is_taken},
        {"removed_before_it_is_taken", removed_before_it_is_taken},
#ifdef __linux__
        {"freeing_thread_ends", freeing_thread_ends},
#endif
        {"pause_during_fade", pause_during_fade},
        {"newest_request_wins_live", newest_request_wins_live},
        {"after_silence", after_silence},
        {"cancelled_in_a_change", cancelled_in_a_change},
        {"matched_during_a_wait", matched_during_a_wait},
        {"nothing_plays", nothing_plays},
        {"matched_levels", matched_levels},
        {"matched_by_loudness", matched_by_loudness},
        {"after_the_music", after_the_music},
        {"no_filter", no_filter},
        {"with_the_rest", with_the_rest},
        {"any_order", any_order},
    };
    const auto failed = test::run_selected(cases, argc, argv, [] { audio_thread = false; });
    std::cout << "worst error against uninterrupted processors, full scale 1: " << worst << '\n';
    if (failed)
        return 1;
    std::cout << "pairs passed\n";
}
