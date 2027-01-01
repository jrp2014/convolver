// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-4: a filter that replaces another during playback waits until it has
// heard what it depends on, while the one before plays on. Each case compares
// the output with processors that were never interrupted, one for each filter,
// joined by the crossfade where the design puts it, so a hole, an early start
// or a change to what plays shows. Nothing allocates on the audio thread.
#include "cases.hpp"
#include "convolver/host.hpp"
#include "uninterrupted.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <functional>
#include <iostream>
#include <limits>
#include <optional>
#include <random>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

using namespace convolver;
using namespace convolver::test;
namespace {
// The new filter is first heard after the Latency and its declared tail, or
// 3 seconds of it, at every callback size, and from then on it plays as if it
// had always played (all of it that 3 seconds hold).
void waits_for_its_tail() {
    const auto a = decay(700, 2);
    for (const std::size_t latency : {std::size_t{0}, std::size_t{64}, std::size_t{256}})
        for (const std::size_t taps : {std::size_t{1}, std::size_t{2}, std::size_t{900}})
            for (const std::size_t callback :
                 {std::size_t{1}, std::size_t{61}, std::size_t{4096}}) {
                const auto b = decay(taps, 3);
                const auto input = noise(3000);
                const std::size_t at = 1111;
                HostProcessor host(filter_playback(a), callback, with(0, 1, latency));
                const auto output = play(host, input, callback, {replaced(at, b)});
                close(output,
                      joined(uninterrupted({a, with(0, 1, latency)}, input),
                             uninterrupted({b, with(0, 1, latency)}, input),
                             at + latency + taps - 1),
                      "latency " + std::to_string(latency) + ", " + std::to_string(taps) +
                          " taps, callback " + std::to_string(callback));
            }
    // One frame each side of the longest wait, and well past it. The filter
    // is a first tap and a last, so what it has not heard is exact.
    for (const std::size_t tail : {longest - 1, longest, longest + 1, longest + 4000}) {
        std::vector<float> h{.5f};
        h.resize(tail);
        h.push_back(.25f);
        const auto b = mono(h);
        const auto input = noise(2 * longest + 6000);
        const std::size_t at = 100, heard = at + std::min(tail, longest);
        HostProcessor host(filter_playback(a), 512);
        const auto output = play(host, input, 512, {replaced(at, b)});
        auto b_plays = uninterrupted({b}, input, 512);
        for (std::size_t t = heard; t < std::min(at + tail, input.size()); ++t)
            b_plays[t] = .5f * input[t]; // Its echo is of what it never heard.
        close(output, joined(uninterrupted({a}, input, 512), b_plays, heard),
              "a tail of " + std::to_string(tail));
    }
}
// jrp's rule: a wait is acceptable, a gap in the music is not. A filter
// replaced by itself changes nothing, also a linear-phase one, silent for half
// its length.
void no_hole() {
    std::vector<float> centred(8001);
    centred[4000] = 1;
    for (const auto& filter : {decay(12000, 5), mono(centred)}) {
        const auto input = noise(30000);
        HostProcessor host(filter_playback(filter), 128);
        const auto output = play(host, input, 128, {replaced(13000, filter)});
        const auto same = uninterrupted({filter}, input, 128);
        close(output, {same.begin(), same.end()}, "a filter replaced by itself");
    }
}
// Another filter during the wait takes its place and waits in turn; one during
// the crossfade follows it. Those replaced are freed and never heard.
void newest_wins() {
    const auto a = decay(300, 2), b = decay(2000, 3), c = decay(1000, 4), d = decay(500, 6);
    const auto input = noise(6000);
    const std::size_t c_heard = 1700 + 999, d_heard = c_heard + fade + 499;
    const std::vector<Event> events{replaced(1000, b), replaced(1500, d), replaced(1700, c),
                                    replaced(c_heard + 5, d)};
    const auto c_plays = uninterrupted({c}, input), d_plays = uninterrupted({d}, input);
    auto expected = joined(uninterrupted({a}, input), c_plays, c_heard);
    const auto later = joined(c_plays, d_plays, d_heard);
    std::copy(later.begin() + c_heard + fade, later.end(), expected.begin() + c_heard + fade);
    replay({a}, input, events, expected, "replacements during a wait and a crossfade");
    HostProcessor host(filter_playback(a), 64);
    play(host, input, 64, events);
    const auto start = std::chrono::steady_clock::now();
    while (host.has_retired() && std::chrono::steady_clock::now() - start < std::chrono::seconds(5))
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    require(!host.has_retired(), "a filter replaced while it waited was not freed");
}
// Bursts of requests straddling both ends of a fade. One-tap filters
// let us predict every sample without using another processor as the oracle.
void bursts() {
    for (unsigned seed = 1; seed <= 8; ++seed) {
        std::mt19937 random(seed);
        const auto input = noise(5000, seed);
        std::vector<Event> events;
        std::vector<double> expected;
        double from = .25, to = from;
        std::optional<double> queued;
        std::size_t next = 100, free = 0;
        for (std::size_t t = 0; t < input.size(); ++t) {
            if (t == next && t + 2 * fade < input.size()) {
                const float tap = (static_cast<float>(random() % 15) - 7) * .125f;
                queued = tap;
                events.push_back(replaced(t, mono({tap})));
                next += 1 + random() % (2 * fade);
            }
            if (queued && t >= free) {
                from = to;
                to = *queued;
                queued.reset();
                free = t + fade;
            }
            const double old = t < free ? static_cast<double>(free - t - 1) / fade : 0;
            expected.push_back(input[t] * (old * from + (1 - old) * to));
        }
        replay({mono({.25f})}, input, events, expected, "burst seed " + std::to_string(seed));
    }
}
// Combine automation, a pause, replacement and a transport restart.
// The one-frame run gives the reference for interactions between controls.
// The last sound on *either* input determines the wait, checked separately.
void stereo_timeline() {
    const auto stereo = [](float gain) {
        return Configuration{
            rate, 2, 2, 0, {}, {}, {{{gain}, {{0, 1}}, {{0, 1}}}, {{-gain}, {{1, 1}}, {{1, 1}}}}};
    };
    auto echo = stereo(.25f);
    echo.paths[0].impulse.resize(801);
    echo.paths[0].impulse.back() = .5f;
    auto left = noise(12000, 7), right = noise(12000, 8);
    std::fill(left.begin() + 1300, left.begin() + 1800, -0.f);
    std::fill(right.begin() + 1500, right.begin() + 1800, 0.f);
    const std::vector<Event> events{
        {200,
         [](HostProcessor& h) {
             h.set_outputs(std::array{HostOutputPlay{1, 37}, HostOutputPlay{.8, 400}});
         }},
        replaced(1800, echo),
        {1800, [](HostProcessor& h) { require(h.waiting_frames() == 500U, "the later channel"); }},
        {2297,
         [](HostProcessor& h) {
             h.set_gain_db(-6);
             h.set_mix(.25);
             h.set_width(0);
         }},
        {2301,
         [](HostProcessor& h) {
             h.set_gain_db(-2);
             h.set_mix(.75);
             h.set_width(1.5);
         }},
        replaced(2310, stereo(-.5f)),
        {2320, [](HostProcessor& h) { h.set_bypass(true); }},
        {2345, [](HostProcessor& h) { h.set_bypass(false); }},
        {2900, [](HostProcessor& h) { h.pause(rate / 2); }},
        replaced(2900, echo),
        {7200, [](HostProcessor& h) { h.reset(); }},
        replaced(7900, stereo(.75f))};
    for (const bool swap : {false, true}) {
        if (swap)
            left.swap(right);
        std::array<std::vector<double>, 2> reference;
        for (const auto size : divisions) {
            HostProcessor host(filter_playback(stereo(.5f)), size ? size : 4096);
            const auto output = play_channels<2>(host, {left, right}, size, events);
            require(!host.faults_since_clear() && !host.waiting_frames(), "stereo playback");
            for (std::size_t c = 0; c < output.size(); ++c) {
                if (size == 1)
                    reference[c].assign(output[c].begin(), output[c].end());
                else
                    close(output[c], reference[c],
                          "stereo channel " + std::to_string(c) + ", callback " +
                              std::to_string(size));
            }
        }
    }
}
// No wait but the Latency: for a project being opened, and while what plays is
// silent.
void at_once() {
    const auto a = decay(300, 2), b = decay(2000, 3);
    const auto input = noise(3000);
    const std::size_t at = 1000, latency = 64;
    auto late = input; // What a filter that has heard nothing before `at` plays.
    std::fill_n(late.begin(), at, 0.f);
    const auto a_plays = uninterrupted({a, with(0, 1, latency)}, input);
    const auto b_plays = uninterrupted({b, with(0, 1, latency)}, late);
    HostProcessor opened(filter_playback(a), 64, with(0, 1, latency));
    close(play(opened, input, 64,
               {{at,
                 [&](HostProcessor& h) {
                     auto p = filter_playback(b);
                     p.at_once = true;
                     h.replace(p);
                     h.replace(p);
                 }}}),
          joined(a_plays, b_plays, at + latency), "a project being opened");
    HostProcessor waiting(filter_playback(a), 64, with(0, 1, latency));
    close(play(waiting, input, 64,
               {replaced(at - 100, b),
                {at,
                 [&](HostProcessor& h) {
                     auto p = filter_playback(b);
                     p.at_once = true;
                     h.replace(p);
                 }}}),
          joined(a_plays, b_plays, at + latency), "a project opened during a wait");
    for (const std::size_t later : {std::size_t{0}, std::size_t{32}}) {
        // A file on top of the project's own filter, before that is heard:
        // what the project before played does not go on for it.
        auto from = input;
        std::fill_n(from.begin(), at + later, 0.f);
        HostProcessor project(filter_playback(a), 64, with(0, 1, latency));
        close(play(project, input, 32,
                   {{at,
                     [&](HostProcessor& h) {
                         auto p = filter_playback(decay(900, 5));
                         p.at_once = true;
                         h.replace(p);
                     }},
                    replaced(at + later, b)}),
              joined(a_plays, uninterrupted({b, with(0, 1, latency)}, from, 32),
                     at + later + latency),
              "a file " + std::to_string(later) + " frames after a project's filter");
    }
    // Silence just before counts as heard: the filter waits for the rest of
    // its tail only.
    for (const std::size_t pause : {std::size_t{600}, std::size_t{3000}}) {
        const auto long_input = noise(8000);
        auto paused = long_input;
        const std::size_t loaded = 4000,
                          heard = loaded + latency + (pause < 1999 ? 1999 - pause : 0);
        std::fill(paused.begin() + static_cast<std::ptrdiff_t>(loaded - pause),
                  paused.begin() + loaded, 0.f);
        const auto settings = with(0, 1, latency);
        // No event marks the start of silence. It can fall inside a callback.
        replay({a, settings}, paused,
               {replaced(loaded, b),
                {loaded,
                 [&](HostProcessor& h) {
                     require(h.waiting_frames() == heard - loaded, "the wait said in silence");
                 }}},
               joined(uninterrupted({a, settings}, paused), uninterrupted({b, settings}, paused),
                      heard),
               "a filter loaded after " + std::to_string(pause) + " silent frames");
    }
    {
        // With no gain in this mode but Mix below 1, the dry signal plays on.
        auto none = filter_playback(a);
        none.gains = {std::nullopt, std::nullopt};
        HostProcessor host(none, 64, with(0, .5, latency, GainMode::estimate));
        std::optional<std::size_t> said;
        play(host, input, 64,
             {replaced(at, b), {at, [&](HostProcessor& h) { said = h.waiting_frames(); }}});
        require(said == latency + 1999, "the dry signal of a filter with no gain was cut short");
    }
    {
        // Nor does the input of an instance with no filter that may not play it.
        auto empty = filter_playback(mono({1}));
        empty.unfiltered = true;
        HostProcessor host(empty, 64, with(0, 1, latency));
        host.set_never_unfiltered(true);
        const auto output = play(host, input, 64, {replaced(at, b)});
        close(output, joined(std::vector<float>(input.size()), b_plays, at + latency),
              "a first filter where unfiltered sound may not play");
    }
    // Nothing plays while muted, or with no gain in this mode, whatever comes in.
    for (const bool mute : {true, false}) {
        auto none = filter_playback(a);
        none.gains = {std::nullopt, std::nullopt};
        HostProcessor host(none, 64,
                           with(0, 1, latency, mute ? GainMode::set : GainMode::estimate));
        std::optional<std::size_t> said;
        const auto output = play(host, input, 64,
                                 {{at,
                                   [&](HostProcessor& h) {
                                       if (mute)
                                           h.silence();
                                       auto p = filter_playback(b);
                                       p.gains = {0, 0};
                                       h.replace(p);
                                   }},
                                  {at + 1, [&](HostProcessor& h) { said = h.waiting_frames(); }}});
        close(output, joined(std::vector<float>(input.size()), b_plays, at + latency),
              mute ? "a filter loaded while muted" : "a filter loaded over one with no gain",
              at + ramp);
        require(said == latency - 1, "the wait said with nothing to play on");
    }
}
// Settings that came with the filter that waits are for it alone, whenever the
// adapter gives them; a change of the user's applies to what plays at once,
// but a change of Gain mode never makes it louder.
void settings_during_the_wait() {
    const auto a = decay(300, 2), b = decay(1500, 3);
    const auto input = noise(4000);
    const std::size_t at = 1000, heard = at + 1499;
    const auto apply = [](const HostSettings& s) {
        return [s](HostProcessor& h) {
            h.set_gain_mode(s.gain_mode);
            h.set_gain_db(s.gain_db);
            h.set_mix(s.mix);
        };
    };
    const auto own = with(-3, .75), preset = with(-20, .5);
    const auto expected =
        joined(uninterrupted({a, own}, input), uninterrupted({b, preset}, input), heard);
    for (const std::size_t late : {std::size_t{0}, std::size_t{1}, std::size_t{200}}) {
        HostProcessor host(filter_playback(a), 64, own);
        close(play(host, input, 64, {replaced(at, b, preset), {at + late, apply(preset)}}),
              expected, "a preset's settings " + std::to_string(late) + " frames later");
    }
    {
        // A second preset during the wait: the first filter still keeps its own.
        const auto second = with(-9, .25);
        HostProcessor host(filter_playback(a), 64, own);
        close(play(host, input, 64,
                   {replaced(at - 200, decay(2000, 9), preset),
                    {at - 200, apply(preset)},
                    replaced(at, b, second),
                    {at + 1, apply(second)}}),
              joined(uninterrupted({a, own}, input), uninterrupted({b, second}, input), heard),
              "a second preset during the wait");
    }
    {
        // The user turns Gain down and Mix up during the wait.
        HostProcessor host(filter_playback(a), 64, own);
        const auto now = with(-30, 1);
        const auto output =
            play(host, input, 64,
                 {replaced(at, b, preset), {at, apply(preset)}, {at + 500, apply(now)}});
        const auto before = uninterrupted({a, own}, input), after = uninterrupted({a, now}, input);
        close({output.begin(), output.begin() + at + 500}, {before.begin(), before.end()},
              "before the user's change");
        close(output, joined(after, uninterrupted({b, now}, input), heard),
              "the user's change during the wait", at + 500 + ramp);
    }
    // One setting alone is as much the user's, also once it is turned to what
    // the preset asks for.
    auto measured_a = filter_playback(a), measured_b = playback(b, preset);
    measured_a.gains = {-12, -12};
    measured_b.gains = {-6, -6};
    for (const auto& [now, plays, name] :
         {std::tuple{with(-30, .5), with(-30, .5), "Gain alone"},
          std::tuple{with(-20, 1), with(-20, 1), "Mix alone"},
          std::tuple{with(-20, .5, 0, GainMode::estimate), with(-12, .5), "Gain mode alone"}}) {
        HostProcessor host(measured_a, 64, own);
        const auto output = play(host, input, 64,
                                 {{at, [&](HostProcessor& h) { h.replace(measured_b); }},
                                  {at, apply(preset)},
                                  {at + 500, apply(now)},
                                  {at + 1000, apply(preset)}});
        const auto first = uninterrupted({a, plays}, input),
                   then = uninterrupted({a, preset}, input);
        close({output.begin(), output.begin() + at + 1000}, {first.begin(), first.end()},
              std::string(name) + " during the wait", at + 500 + ramp);
        close({output.begin(), output.begin() + heard}, {then.begin(), then.end()},
              std::string(name) + ", then the preset's value", at + 1000 + ramp);
    }
    {
        // Gain and Mix still ramping when the filter arrives ramp on.
        const std::vector<Event> turned{{at - 5, apply(with(-12, .25))}};
        HostProcessor alone(filter_playback(a), 64, own), host(filter_playback(a), 64, own);
        const auto expected_a = play(alone, input, 64, turned);
        const auto output = play(host, input, 64, {turned[0], replaced(at, b)});
        close({output.begin(), output.begin() + heard}, {expected_a.begin(), expected_a.end()},
              "settings ramping as a filter arrives");
    }
    {
        // The user changes the preset's settings once its filter plays, a file
        // with no settings replaces it, and they go back to the preset's.
        const auto short_b = decay(300, 8);
        const std::size_t again = at + 800;
        HostProcessor host(filter_playback(a), 64, own);
        const auto output = play(host, input, 64,
                                 {replaced(at, short_b, preset),
                                  {at, apply(preset)},
                                  {again - 100, apply(own)},
                                  replaced(again, b),
                                  {again + 200, apply(preset)}});
        const auto plays = uninterrupted({short_b, preset}, input);
        close({output.begin(), output.begin() + again + 1499}, {plays.begin(), plays.end()},
              "back to an earlier preset's settings", again + 200 + ramp);
    }
    {
        // A host that keeps values as a share of the range in single precision.
        const auto fine = with(-3.1, .3);
        auto echo = fine;
        echo.gain_db =
            min_gain_db + (max_gain_db - min_gain_db) * double(float((fine.gain_db - min_gain_db) /
                                                                     (max_gain_db - min_gain_db)));
        echo.mix = fine.mix + 1e-7;
        require(echo.gain_db != fine.gain_db, "the value did not change");
        HostProcessor host(filter_playback(a), 64, own);
        close(play(host, input, 64,
                   {replaced(at, b, fine), {at, apply(fine)}, {at + 300, apply(echo)}}),
              joined(uninterrupted({a, own}, input), uninterrupted({b, echo}, input), heard),
              "a preset's settings handed back rounded");
    }
    {
        // The filter that waits comes again with settings (undo, or a preset):
        // it waits again, and what plays keeps its own. A file alone changes
        // nothing.
        auto again = playback(b, with(-1, 1));
        again.held = 0;
        auto unchanged_b = playback(b);
        unchanged_b.held = 0;
        HostProcessor host(filter_playback(a), 64, own);
        const auto output =
            play(host, input, 64,
                 {replaced(at - 300, b, preset),
                  {at - 300, apply(preset)},
                  {at - 200,
                   [&](HostProcessor& h) { require(h.keep(unchanged_b), "nothing to wait for"); }},
                  {at,
                   [&](HostProcessor& h) {
                       require(!h.keep(again), "kept while other settings came");
                       h.play(again);
                   }},
                  {at, apply(with(-1, 1))}});
        close(output,
              joined(uninterrupted({a, own}, input), uninterrupted({b, with(-1, 1)}, input), heard),
              "the waiting filter with other settings");
    }
    {
        // A preset that arrives during a crossfade: what fades in keeps its
        // settings until the preset's filter is heard.
        const auto short_b = decay(300, 8);
        const std::size_t again = at + 299 + 5;
        HostProcessor host(filter_playback(a), 64, own);
        const auto output =
            play(host, input, 1,
                 {replaced(at, short_b), replaced(again, b, preset), {again, apply(preset)}});
        const auto plays = uninterrupted({short_b, own}, input);
        close({output.begin(), output.begin() + at + 299 + fade + 1499},
              {plays.begin(), plays.end()}, "a preset during a crossfade", at + 299 + fade);
    }
    for (const bool fading : {false, true}) {
        // A preset, then a file before the audio thread has taken the preset's
        // filter, between two callbacks or during a crossfade: what plays
        // keeps its own settings although the file brings none.
        const auto short_b = decay(300, 8), loud = decay(200, 9);
        const auto far = with(20, .5);
        const std::size_t from = fading ? at - 299 - 5 : at,
                          taken = fading ? from + 299 + fade : at;
        HostProcessor host(filter_playback(fading ? short_b : a), 64, own);
        std::vector<Event> events{
            replaced(at, loud, far), {at, apply(far)}, replaced(at, loud), replaced(at, b)};
        if (fading)
            events.insert(events.begin(), replaced(from, a));
        close(play(host, input, 1, events),
              joined(uninterrupted({a, own}, input), uninterrupted({b, far}, input), taken + 1499),
              fading ? "a preset, then files, during a crossfade" : "a preset, then files",
              fading ? taken : 0);
    }
    {
        // The same preset again after the user turned Gain down during the wait.
        auto again = playback(b, preset);
        again.held = 0;
        const auto down = with(-30, .75);
        HostProcessor host(filter_playback(a), 64, own);
        const auto output = play(host, input, 64,
                                 {replaced(at - 300, b, preset),
                                  {at - 300, apply(preset)},
                                  {at - 200, apply(down)},
                                  {at, [&](HostProcessor& h) { h.play(again); }},
                                  {at, apply(preset)}});
        close(output,
              joined(uninterrupted({a, down}, input), uninterrupted({b, preset}, input), heard),
              "the same preset again", at - 200 + ramp);
        // Once it plays, it is kept, with settings apart too, but not while it
        // waits.
        auto apart = playback(b);
        apart.held = 0;
        apart.unknown_settings = true;
        require(host.keep(again) && host.keep(apart), "a filter that plays was not kept");
        host.replace(playback(b));
        require(!host.keep(apart), "kept with nothing to limit what plays");
    }
    // Settings a host restores apart from the filter (LV2): what plays may
    // get quieter with them, never louder.
    // It keeps its Mix. The same while another filter fades in, and when a file
    // takes the restored filter's place at once.
    const auto short_a = decay(300, 8);
    for (const auto& [fading, file] :
         {std::pair{false, false}, std::pair{true, false}, std::pair{false, true}})
        for (const double gain : {-1., -20.}) {
            auto restored = filter_playback(b);
            restored.unknown_settings = true;
            HostProcessor host(filter_playback(fading ? short_a : a), 64, with(-3, .75));
            std::vector<Event> events{{at, [&](HostProcessor& h) { h.replace(restored); }},
                                      {at + 1, apply(with(gain, .25))}};
            if (fading)
                events.insert(events.begin(), replaced(at - 304, a));
            if (file)
                events.insert(events.begin() + 1, replaced(at, b));
            const auto output = play(host, input, 1, events);
            const auto wait_from = fading ? at - 5 + fade : at;
            close(output,
                  joined(uninterrupted({a, with(std::min(gain, -3.), .75)}, input),
                         uninterrupted({b, with(gain, .25)}, input), wait_from + 1499),
                  "settings restored apart from the filter", wait_from + 1 + ramp);
        }
    {
        // The Mix it kept is kept no longer once the next filter waits.
        auto restored = filter_playback(short_a);
        restored.unknown_settings = true;
        HostProcessor host(filter_playback(a), 64, own);
        const std::size_t again = at + 800;
        const auto output = play(host, input, 64,
                                 {{at, [&](HostProcessor& h) { h.replace(restored); }},
                                  replaced(again, b),
                                  {again + 200, apply(with(-3, .25))}});
        const auto plays = uninterrupted({short_a, with(-3, .25)}, input);
        close({output.begin(), output.begin() + again + 1499}, {plays.begin(), plays.end()},
              "Mix after a restore", again + 200 + ramp);
    }
    // Clip-safe of the first filter is far louder than what plays, and of the
    // second far quieter.
    auto loud = filter_playback(a), quiet = filter_playback(b);
    loud.gains = {20, 20};
    quiet.gains = {-40, -40};
    const auto measured = [&](HostSettings start, const std::vector<Event>& events) {
        HostProcessor host(loud, 64, start);
        return play(host, input, 64, events);
    };
    const Event quiet_waits{at, [&](HostProcessor& h) { h.replace(quiet); }};
    const auto still = uninterrupted({a, with(-3)}, input);
    const auto unchanged = [&](const std::vector<float>& output, const char* what) {
        close({output.begin(), output.begin() + heard}, {still.begin(), still.end()}, what);
    };
    unchanged(
        measured(with(-3), {quiet_waits, {at + 300, apply(with(-3, 1, 0, GainMode::no_clipping))}}),
        "a louder Gain mode during the wait");
    // PLUG-119: the mode a file far too loud brings.
    unchanged(measured(with(-3), {{at,
                                   [&](HostProcessor& h) {
                                       auto r = h.prepare(quiet);
                                       h.bring_gain_mode(GainMode::estimate);
                                       h.publish(std::move(r));
                                   }},
                                  {at + 1, apply(with(-3, 1, 0, GainMode::estimate))}}),
              "the Gain mode a loud file brings");
    // It leaves what plays alone also where that would be quieter in the mode.
    {
        auto tame = filter_playback(a);
        tame.gains = {-40, -40};
        HostProcessor host(tame, 64, with(-3));
        unchanged(play(host, input, 64,
                       {{at,
                         [&](HostProcessor& h) {
                             auto r = h.prepare(quiet);
                             h.bring_gain_mode(GainMode::estimate);
                             h.publish(std::move(r));
                         }},
                        {at + 1, apply(with(-3, 1, 0, GainMode::estimate))}}),
                  "a loud file's mode, quieter for what plays");
    }
    // Then Manual, with a Gain worked out for the filter that waits.
    unchanged(measured(with(-3), {{at,
                                   [&](HostProcessor& h) {
                                       auto r = h.prepare(quiet);
                                       h.bring_gain_mode(GainMode::estimate);
                                       h.publish(std::move(r));
                                   }},
                                  {at + 1, apply(with(-3, 1, 0, GainMode::estimate))},
                                  {at + 300, apply(with(24))}}),
              "Manual at the waiting filter's gain");
    // A preset's louder mode, once a change of the user's reaches what plays.
    unchanged(measured(with(-3), {{at,
                                   [&](HostProcessor& h) {
                                       auto p = quiet;
                                       p.settings = with(-3, 1, 0, GainMode::estimate);
                                       h.replace(p);
                                   }},
                                  {at + 1, apply(with(-3, 1, 0, GainMode::estimate))},
                                  {at + 300, apply(with(0, 1, 0, GainMode::estimate))}}),
              "a preset's louder Gain mode");
    // The limit on what plays ends with it: the next filter to go out plays at
    // its own gain.
    {
        auto next = filter_playback(decay(400, 7));
        next.gains = {6, 6};
        const auto louder = with(-3, 1, 0, GainMode::estimate);
        const std::size_t again = at + 700;
        const auto output =
            measured(with(-3), {{at, [&](HostProcessor& h) { h.replace(next); }},
                                {at + 100, apply(louder)},
                                {again, [&](HostProcessor& h) { h.replace(quiet); }}});
        const auto next_plays = uninterrupted({decay(400, 7), with(6)}, input);
        close({output.begin(), output.begin() + again + 1499},
              {next_plays.begin(), next_plays.end()}, "the filter after a limited one",
              at + 399 + fade);
    }
    // A quieter mode acts at once.
    auto tame = filter_playback(a);
    tame.gains = {-40, -40};
    HostProcessor host(tame, 64, with(-3));
    const auto output = play(
        host, input, 64, {quiet_waits, {at + 300, apply(with(-3, 1, 0, GainMode::no_clipping))}});
    const auto down = uninterrupted({a, with(-40)}, input);
    close({output.begin(), output.begin() + heard}, {down.begin(), down.end()},
          "a quieter Gain mode during the wait", at + 300 + ramp);
}
// EDGE-20: a mute that the filter before needs, lifted by what comes with the
// next one, stays until that one is heard alone, also when it comes twice.
void mute_lifted_with_its_filter() {
    const auto a = decay(300, 2), b = decay(1500, 3);
    const auto input = noise(4000);
    const std::size_t at = 1000, heard = at + 1499;
    const std::vector<HostOutputPlay> muted{{0, 0}}, open{{1, 0}};
    for (const std::size_t callback : {std::size_t{1}, std::size_t{37}, std::size_t{512}}) {
        HostProcessor host(filter_playback(a), callback);
        host.set_outputs(muted);
        const auto lift = [&](HostProcessor& h) {
            h.set_outputs(open, h.publications() + 1);
            h.replace(filter_playback(b));
        };
        const auto output =
            play(host, input, callback,
                 {{at - 500, lift}, {at, lift}, {at + 700, [&](HostProcessor& h) {
                                                     h.set_outputs(open, h.publications());
                                                 }}});
        const auto plays = uninterrupted({b}, input);
        close({output.begin(), output.begin() + heard + fade}, std::vector<double>(output.size()),
              "a mute lifted during the wait");
        close(output, {plays.begin(), plays.end()}, "after the mute was lifted",
              heard + fade + ramp);
    }
}
// Bypass and mute act on what is heard; a reset ends the wait.
void stopped_during_the_wait() {
    const auto a = decay(300, 2), b = decay(1500, 3);
    const auto input = noise(4000);
    const std::size_t at = 1000, stop = 1300;
    {
        HostProcessor host(filter_playback(a), 64);
        const auto output =
            play(host, input, 64,
                 {replaced(at, b), {stop, [](HostProcessor& h) { h.set_bypass(true); }}});
        close(output, {input.begin(), input.end()}, "Bypass during the wait", stop + ramp);
    }
    {
        HostProcessor host(filter_playback(a), 64);
        const auto output =
            play(host, input, 64, {replaced(at, b), {stop, [](HostProcessor& h) { h.silence(); }}});
        close(output, std::vector<double>(input.size()), "silence() during the wait", stop + ramp);
        require(output[stop - 1] != 0, "silent before silence()");
    }
    {
        // What played before is silenced, and the later filter is not.
        HostProcessor host(filter_playback(a), 64);
        const auto output = play(host, input, 64,
                                 {replaced(at, b), {stop, [](HostProcessor& h) { h.silence(0); }}});
        const auto b_plays = uninterrupted({b}, input);
        close(output, joined(std::vector<float>(input.size()), b_plays, at + 1499),
              "silence() for what played before", stop + ramp);
    }
    {
        HostProcessor host(filter_playback(a), 64);
        const auto output =
            play(host, input, 64, {replaced(at, b), {stop, [](HostProcessor& h) { h.reset(); }}});
        auto late = input;
        std::fill_n(late.begin(), stop, 0.f);
        const auto fresh = uninterrupted({b}, late);
        close(output, {fresh.begin(), fresh.end()}, "a reset during the wait", stop);
        require(!host.waiting_frames(), "still waiting after a reset");
    }
    {
        // The peaks a load asked to start again leave out the filter before,
        // which plays on until the reset.
        auto quiet = b;
        for (auto& tap : quiet.paths[0].impulse)
            tap *= .001f;
        HostProcessor host(filter_playback(a), 64);
        play(host, input, 64,
             {{at,
               [&](HostProcessor& h) {
                   h.replace(filter_playback(quiet));
                   h.reset_meters();
               }},
              {stop, [](HostProcessor& h) { h.reset(); }}});
        const auto m = host.meters();
        require(m.outputs[0].peak < .01 && m.frames == input.size() - stop,
                "after a reset the meters show the filter that played before the wait");
    }
}
// The adapter read Manual before a loud file brought Estimated. It
// cannot give the new mode until the next host call. A pause can hide
// the entire wait and fade, across several internal chunks of that call.
void paused_gain_mode() {
    std::vector<float> taps(1501, 0.f);
    taps.front() = 99;
    taps.back() = 1;
    auto loud = filter_playback(mono(taps));
    loud.gains = {-40, -40};
    HostProcessor host(filter_playback(mono({1.f})), 4096);
    const std::vector<float> input(4096, .25f);
    (void)play(host, input, 4096);
    host.pause(rate / 2);
    auto ready = host.prepare(loud);
    host.bring_gain_mode(GainMode::estimate);
    host.publish(std::move(ready));
    const auto output = play(host, input, 4096);
    require(std::abs(output.back() - .25f) < 1e-6f,
            "after the pause, expected 0.25 with Estimated, got " + std::to_string(output.back()));
}

// A filter at zero Mix may not disturb the dry signal even when it overflows.
void dry_overflow() {
    HostProcessor host(filter_playback(mono({8.f})), 128);
    std::vector<float> input(128, .125f);
    input[ramp - 1] = input.back() = std::numeric_limits<float>::max() / 4;
    (void)play(host, {.125f}, 128);
    host.set_mix(0);
    const auto output = play(host, input, 128);
    require(output[ramp - 1] == input[ramp - 1] && output.back() == input.back() &&
                !host.faults().output_overflow,
            "a filter at zero Mix spoiled the dry signal");
}

// An outgoing filter with no share left cannot spoil a valid sample or
// reset the replacement, even on the very last frame of the fade.
void finished_filter() {
    constexpr std::size_t at = 64;
    for (const auto callback : {1u, 512u}) {
        HostProcessor host(filter_playback(mono({8.f})), callback);
        std::vector<float> input(512, .125f);
        input[at + fade - 1] = input[at + fade + 1] = std::numeric_limits<float>::max() / 4;
        const auto output = play(host, input, callback, {replaced(at, mono({.25f}))});
        for (auto t = at + fade - 1; t < input.size(); ++t)
            require(output[t] == input[t] * .25f,
                    "outgoing filter spoiled frame " + std::to_string(t));
        require(!host.faults().output_overflow, "an inaudible filter caused a reset");
    }
}
// What nobody hears yet cannot stop what plays, and shows as a fault once
// it is heard.
void broken_filter_waits() {
    const auto a = decay(300, 2);
    auto b = decay(1500, 3);
    b.paths[0].impulse[0] = std::numeric_limits<float>::max();
    b.paths[0].inputs[0].gain = 100;
    const auto input = noise(4000);
    const std::size_t at = 1000, heard = at + 1499;
    HostProcessor host(filter_playback(a), 64);
    std::uint64_t while_waiting = 1;
    const auto output = play(host, input, 64, {replaced(at, b), {heard, [&](HostProcessor& h) {
                                                                     while_waiting =
                                                                         h.faults().output_overflow;
                                                                 }}});
    const auto a_plays = uninterrupted({a}, input);
    close({output.begin(), output.begin() + heard}, {a_plays.begin(), a_plays.end()},
          "beside a filter that overflows");
    require(!while_waiting && host.faults().output_overflow,
            "an overflow counted at the wrong time");
}
// What the control side reads: how long the wait still is, and meters that
// start again with the filter a load asked them for.
void reported() {
    const auto a = decay(300, 2), b = decay(1500, 3);
    auto input = noise(4000);
    const std::size_t at = 1024;
    HostProcessor host(filter_playback(a), 64);
    require(!host.waiting_frames(), "waiting before any audio");
    using Wait = std::optional<std::size_t>;
    Wait published, soon, last, gone;
    std::uint64_t frames = 0;
    play(host, input, 64,
         {{at,
           [&](HostProcessor& h) {
               require(!h.waiting_frames(), "waiting with nothing published");
               h.replace(filter_playback(b));
               h.reset_meters();
               published = h.waiting_frames();
           }},
          {at + 10, [&](HostProcessor& h) { soon = h.waiting_frames(); }},
          {at + 1498, [&](HostProcessor& h) { last = h.waiting_frames(); }},
          {at + 1499, [&](HostProcessor& h) { gone = h.waiting_frames(); }},
          {at + 1600, [&](HostProcessor& h) { frames = h.meters().frames; }}});
    require(published == Wait(1499) && soon == Wait(1489) && last == Wait(1), "the wait reported");
    require(!gone || *gone == 0, "a wait reported once it is over");
    require(!host.waiting_frames(), "waiting for a filter that plays");
    require(frames == 101,
            "the meters did not start with the new filter: " + std::to_string(frames) + " frames");
    // Without a request the meters carry on, as convolver-stream's do.
    HostProcessor carried(filter_playback(a), 64);
    play(carried, input, 64, {replaced(at, b)});
    require(carried.meters().frames == input.size(), "a replacement alone reset the meters");
}
} // namespace

int main(int argc, char** argv) {
    const auto failed = convolver::test::run_selected(
        {
            {"waits_for_its_tail", waits_for_its_tail},
            {"no_hole", no_hole},
            {"newest_wins", newest_wins},
            {"bursts", bursts},
            {"stereo_timeline", stereo_timeline},
            {"at_once", at_once},
            {"settings_during_the_wait", settings_during_the_wait},
            {"mute_lifted_with_its_filter", mute_lifted_with_its_filter},
            {"stopped_during_the_wait", stopped_during_the_wait},
            {"paused_gain_mode", paused_gain_mode},
            {"dry_overflow", dry_overflow},
            {"finished_filter", finished_filter},
            {"broken_filter_waits", broken_filter_waits},
            {"reported", reported},
        },
        argc, argv, [] { audio_thread = false; });
    std::cout << "worst error against uninterrupted processors, full scale 1: " << worst << '\n';
    if (failed)
        return 1;
    std::cout << "replacements passed\n";
}
