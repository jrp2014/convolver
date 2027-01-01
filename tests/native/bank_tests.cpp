// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-4: a bank of three to eight filters, of which two run: switching to one
// that does not run, the host's own control of it, and what the log, the saved
// state and the report say afterwards. Nothing allocates on the audio thread.
#include "cases.hpp"
#include "comparison_edit.hpp"
#include "convolver/host.hpp"
#include "engine_access.hpp"
#include "host_log.hpp"
#include "host_report.hpp"
#include "pair_instance.hpp"
#include "partitions.hpp"
#include "uninterrupted.hpp"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <iostream>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <utility>
#include <vector>

using namespace convolver;
using namespace convolver::test;
namespace {
namespace pairs = convolver::test::pairs;
constexpr std::array<std::size_t, 3> callbacks{1, 61, 4096};
constexpr std::size_t eight = max_bank_slots;

// `filters` in slots 0 and up: the first plays beside the second.
HostPlayback bank_of(const std::vector<Configuration>& filters) {
    std::vector<HostPlayback> each;
    for (const auto& c : filters) {
        each.push_back(playback(c));
        each.back().slot = each.size() - 1;
        each.back().offered = true;
    }
    auto plays = std::move(each.at(0));
    plays.partner = std::make_shared<const HostPlayback>(std::move(each.at(1)));
    plays.idle.assign(std::make_move_iterator(each.begin() + 2),
                      std::make_move_iterator(each.end()));
    return plays;
}
Event selected(std::size_t frame, std::size_t slot) {
    return {frame, [slot](HostProcessor& h) { require(h.select(slot), "a slot was refused"); }};
}
// How long an idle filter of `taps` hears before it is heard.
constexpr std::size_t wait_of(std::size_t taps, std::size_t latency) {
    return (taps - 1 + latency + 15) / 16;
}

// Every idle slot in turn: what plays goes on at its full level while the one
// chosen hears the input before, which then plays as if it had always run, at
// the same frame in every callback size.
void idle_switches() {
    std::vector<Configuration> filters;
    std::vector<std::size_t> taps;
    for (std::size_t i = 0; i < eight; ++i) {
        taps.push_back(300 + 211 * i);
        filters.push_back(decay(taps.back(), static_cast<unsigned>(i) + 2));
    }
    const auto input = noise(14000);
    for (const std::size_t latency : {std::size_t{0}, std::size_t{64}}) {
        const auto settings = with(-3, .5, latency);
        std::vector<std::vector<float>> alone;
        for (const auto& c : filters)
            alone.push_back(uninterrupted({c, settings}, input));
        std::vector<float> first;
        for (const auto callback : callbacks) {
            HostProcessor host(bank_of(filters), callback, settings);
            std::vector<Event> events;
            std::vector<double> expected(alone[0].begin(), alone[0].end());
            for (std::size_t to = 2; to < eight; ++to) {
                const auto at = 2500 + 1500 * (to - 2);
                events.push_back(selected(at, to));
                const auto from = at + wait_of(taps[to], latency);
                const auto next = joined(alone[to - 1], alone[to], from);
                const auto start = to == 2 ? joined(alone[0], alone[2], from) : next;
                for (std::size_t t = at; t < start.size(); ++t)
                    expected[t] = start[t];
            }
            const auto output = play(host, input, callback, events);
            close(output, expected, "an idle filter in callbacks of " + std::to_string(callback));
            if (first.empty())
                first = output;
            require(output == first, "a switch depends on the callback size");
            require(host.slots() == HostProcessor::Slots{eight - 1, eight - 2},
                    "the one that played is not beside the one that plays");
        }
    }
}

using Access = detail::EngineAccess;
std::size_t replay_work(const Engine& e) {
    return Access::work_per_frame(e, Access::Work::replay_budget);
}

// PERF-87: 64 direct taps per path and one partition. Each transform
// costs 2,240 per block, the products 520 per path. The inputs are shared.
void work_per_frame() {
    auto c = decay(65, 5);
    require(Access::work_per_frame(Engine(c, 0)) == 207,
            "one path: 128 + (2 * 2240 + 520) / 64 rounded up");
    c.paths.resize(2, c.paths.front());
    require(Access::work_per_frame(Engine(c, 0)) == 378,
            "only one spare history slot: separate inverses");
    c.paths.resize(3, c.paths.front());
    require(replay_work(Engine(c, 0)) == 549, "the replay budget still allows for three inverses");
    require(Access::work_per_frame(Engine(c, 0)) == 485,
            "one input, one output: 384 + (2 * 2240 + 3 * 520 + 390) / 64 rounded up");
    c.output_channels = 2;
    c.paths.back().outputs.front().channel = 1;
    require(Access::work_per_frame(Engine(c, 0)) == 518,
            "one input, two outputs: 384 + (3 * 2240 + 3 * 520 + 260) / 64 rounded up");

    // PERF-89: spending the savings on more replay would double the rate
    // for this matrix, undoing the reduction in work per callback.
    Configuration matrix{48000, 8, 8, 0, {}, {}, {}};
    const auto taps = decay(49152, 42).paths.front().impulse;
    for (std::size_t i = 0; i < 8; ++i)
        for (std::size_t o = 0; o < 8; ++o)
            matrix.paths.push_back({taps, {{i, 1}}, {{o, 1}}});
    Engine engine(matrix);
    require(65536 / Access::work_per_frame(engine) == 2 && 65536 / replay_work(engine) == 1,
            "dense matrix replay headroom");
}

// A filter whose engine works harder for each frame catches up slower, and one
// past half the budget runs at its own speed (PERF-87): the host may still
// switch to it in a short callback, and it is heard whole all the same.
void many_paths() {
    std::size_t slowest = 16;
    for (const std::size_t paths : {std::size_t{64}, std::size_t{128}}) {
        auto many = decay(900, 5);
        many.paths.resize(paths, many.paths[0]);
        for (auto& path : many.paths)
            for (auto& tap : path.impulse)
                tap /= static_cast<float>(4 * paths);
        const auto work = replay_work(Engine(many, 0));
        const auto pace = std::clamp<std::size_t>(65536 / work, 1, 16);
        require(pace < slowest, "no slower with " + std::to_string(paths) + " paths");
        slowest = pace;
        const std::vector<Configuration> filters{decay(300, 2), decay(300, 3), many};
        const auto input = noise(6000);
        const auto before = uninterrupted({filters[0], {}}, input),
                   after = uninterrupted({many, {}}, input);
        for (const auto callback : callbacks) {
            HostProcessor host(bank_of(filters), callback);
            const auto output = play(host, input, callback, {selected(2500, 2)});
            close(output, joined(before, after, 2500 + (899 + pace - 1) / pace),
                  "a filter of " + std::to_string(paths) + " paths in callbacks of " +
                      std::to_string(callback));
        }
    }
    require(slowest == 1, "none ran at its own speed");
}

// What the window asks for when it compares two others: slot `plays` beside
// `beside`, keeping the bank except for any replacements.
HostPlayback two_of(const std::vector<Configuration>& filters, std::size_t plays,
                    std::size_t beside, std::initializer_list<std::size_t> replaced = {}) {
    std::vector<HostPlayback> each;
    for (std::size_t slot = 0; slot < filters.size(); ++slot) {
        each.push_back(playback(filters[slot]));
        each.back().slot = slot;
        if (std::ranges::find(replaced, slot) == replaced.end())
            each.back().held = slot;
        each.back().offered = true;
    }
    auto p = each[plays];
    p.partner = std::make_shared<const HostPlayback>(each[beside]);
    for (std::size_t slot = 0; slot < filters.size(); ++slot)
        if (slot != plays && slot != beside)
            p.idle.push_back(each[slot]);
    return p;
}
Event compared(std::size_t frame, const std::vector<Configuration>& filters, std::size_t plays,
               std::size_t beside) {
    return {frame, [p = two_of(filters, plays, beside)](HostProcessor& h) {
                require(h.keep(p), "a pair held was not kept");
            }};
}

// PERF-88: two idle filters asked for together take turns. The second starts
// when the first has faded in, from the input kept until then, and each is
// heard at the same frame in every callback size as if it had always run.
void take_turns() {
    const std::vector<Configuration> filters{decay(300, 2), decay(400, 3), decay(4001, 4),
                                             decay(6001, 5)};
    const auto input = noise(20000);
    std::vector<std::vector<float>> alone;
    for (const auto& c : filters)
        alone.push_back(uninterrupted({c, {}}, input));
    constexpr std::size_t at = 9000, c_heard = at + 250, d_starts = c_heard + fade,
                          d_ready = d_starts + 375; // 4,000 and 6,000 frames, 16 at a time.
    struct Try {
        std::string what;
        std::vector<Event> first;
        std::size_t asked, heard; // When D is asked for and heard.
        bool c_plays = true;
    };
    const std::vector<Event> together{compared(at, filters, 2, 3)};
    // D was asked for before, beside A, and had begun to catch up.
    const std::vector<Event> begun{compared(at - 100, filters, 0, 3), together[0]};
    // A longer filter is added while C waits, which needs more of the input kept:
    // that starts empty, so not before D has read what it needs.
    const std::vector<Event> longer{
        together[0], {at + 10, [](HostProcessor& h) { h.replace(playback(decay(9000, 6)), 4); }}};
    std::vector<Try> tries{
        {"while C waits", together, at + 100, at + 100 + 375, false},
        {"as C fades in", together, c_heard + 20, d_ready},
        {"as D starts", together, d_starts, d_ready},
        {"as D catches up", together, d_starts + 200, d_ready},
        {"once D is ready", together, d_ready, d_ready},
        {"long after", together, d_ready + 3000, d_ready + 3000},
        {"D begun, as C fades in", begun, c_heard + 20, d_ready},
        {"D begun, as D catches up", begun, d_starts + 200, d_ready},
        {"a longer one added", longer, d_starts + 200, d_ready},
    };
    for (const auto& one : tries) {
        const auto then = one.c_plays ? joined(alone[0], alone[2], c_heard)
                                      : std::vector<double>(alone[0].begin(), alone[0].end());
        const auto into = joined(std::vector<float>(input.size(), 1), // Only the crossfade.
                                 std::vector<float>(input.size()), one.heard);
        std::vector<double> expected;
        for (std::size_t t = 0; t < input.size(); ++t)
            expected.push_back(into[t] * then[t] + (1 - into[t]) * alone[3][t]);
        std::vector<float> first;
        for (const auto callback : callbacks) {
            HostProcessor host(bank_of(filters), callback);
            auto events = one.first;
            events.push_back(selected(one.asked, 3));
            std::optional<std::size_t> said;
            events.push_back({one.asked + 1, [&](HostProcessor& h) { said = h.waiting_frames(); }});
            const auto output = play(host, input, callback, events);
            const auto what = one.what + ", in callbacks of " + std::to_string(callback);
            close(output, expected, what);
            const bool fading = one.c_plays && one.asked < d_starts; // Not taken yet.
            require(fading || said.value_or(0) == one.heard - std::min(one.heard, one.asked + 1),
                    what + ": the wait said is " + std::to_string(said.value_or(0)));
            if (first.empty())
                first = output;
            require(output == first, what + ": depends on the callback size");
        }
    }
}

// PERF-88: a longer filter, added while one catches up, needs more of the input
// kept. That starts again at the frame after the last that was read, so how long
// the next filter asked for waits depends on no callback's size.
void longer_added_meanwhile() {
    const std::vector<Configuration> filters{decay(300, 2), mono({1.f}), decay(4001, 4),
                                             decay(300, 5)};
    const auto input = noise(11000);
    const auto after = uninterrupted({filters[3], {}}, input);
    for (const bool interrupt : {false, true}) {
        // The last reader stops either by cancellation or by catching up.
        const std::size_t stopped = interrupt ? 9100 : 9250;
        const auto before = uninterrupted({filters[interrupt ? 1 : 2], {}}, input);
        // Either side of the point where the processing budget, rather than
        // the input available, determines when D can be heard.
        for (const std::size_t gap : {257u, 279u, 280u, 281u}) {
            const auto asked = stopped + gap;
            // The first frame with all 299 inputs available and time to
            // have processed them, including those arriving during the wait.
            auto heard = asked;
            while (heard - stopped < 299 || 16 * (heard - asked) < 299)
                ++heard;
            const auto expected = joined(before, after, heard);
            for (const auto callback : callbacks) {
                HostProcessor host(bank_of(filters), callback);
                std::vector<Event> events{
                    selected(9000, 2),
                    {9010, [](HostProcessor& h) { h.replace(playback(decay(9000, 6)), 4); }}};
                if (interrupt)
                    events.push_back(selected(stopped, 1));
                events.push_back(selected(asked, 3));
                std::optional<std::size_t> said;
                events.push_back({asked + 1, [&](HostProcessor& h) { said = h.waiting_frames(); }});
                const auto output = play(host, input, callback, events);
                const auto what = "history from " + std::to_string(stopped) + ", asked at " +
                                  std::to_string(asked) + ", callback " + std::to_string(callback);
                require(said == heard - asked - 1,
                        what + ": wait " + std::to_string(said.value_or(0)));
                close(output, expected, what, asked);
            }
        }
    }
}

// PERF-88: while two are to catch up, the engines' work is that of one within its
// budget and of the one that plays.
void work_in_turns() {
    static double done; // The cost weights of every engine's partitions.
    detail::probe_stage_work([](const detail::StageWork& w) noexcept { done += w.cost; });
    std::vector<Configuration> filters;
    for (unsigned i = 0; i < 4; ++i) {
        auto c = decay(9000, 2 + i);
        c.paths.resize(32, c.paths[0]);
        filters.push_back(std::move(c));
    }
    const auto work =
        static_cast<double>(detail::EngineAccess::work_per_frame(Engine(filters[0], 0)));
    HostProcessor host(bank_of(filters), 64);
    const auto input = noise(64 * 400);
    play(host, input, 64, {compared(input.size() - 64, filters, 2, 3)});
    const auto before = done;
    std::size_t frames = 0;
    do {
        play(host, noise(64), 64);
        frames += 64;
    } while (host.waiting_frames());
    require(frames > 1000, "no wait to measure: " + std::to_string(frames));
    const auto each = (done - before) / static_cast<double>(frames);
    detail::probe_stage_work(nullptr);
    // One of these may run at four times its speed, beside the one that plays.
    require(each > 2 * work && each < 5 * work,
            "operations for each frame: " + std::to_string(each) + ", one filter " +
                std::to_string(work));
}

// PERF-88: a blind pause covers both turns, and as long for either draw: soon
// after the start, when the second may hear more than the first could; with one
// of the pair, or the whole pair, asked for before, so that one draw changes
// nothing; and where the filter before it plays nothing.
void blind_turns() {
    const std::vector<Configuration> filters{decay(300, 2), decay(400, 3), decay(4001, 4),
                                             decay(7001, 5)};
    struct Begun {
        std::string what;
        std::optional<std::pair<std::size_t, std::size_t>> pair;
        std::size_t before = 0, late = 0;
    };
    const std::vector<Begun> tries{{"none begun", {}},
                                   {"one begun", {{0, 2}}, 60},
                                   {"both asked for", {{2, 3}}, 60},
                                   {"draw arrives later", {{2, 3}}, 60, 10},
                                   {"as C fades in", {{2, 3}}, 260},
                                   {"D its turn", {{2, 3}}, 400},
                                   {"both ready", {{2, 3}}, 900}};
    for (const std::size_t at : {std::size_t{1000}, std::size_t{3000}, std::size_t{12000}})
        for (const bool silent : {false, true}) // What plays before.
            for (const auto& begun : tries) {
                std::array<std::size_t, 2 * callbacks.size()> back{};
                for (std::size_t n = 0; n < back.size(); ++n) {
                    const auto draw = n % 2, callback = callbacks[n / 2];
                    auto bank = bank_of(filters);
                    if (silent)
                        bank.gains.estimate_db.reset();
                    HostProcessor host(bank, callback, with(0, 1, 0, GainMode::estimate));
                    std::vector<Event> events;
                    if (begun.pair)
                        events.push_back(compared(at - begun.before, filters, begun.pair->first,
                                                  begun.pair->second));
                    events.push_back({at, [](HostProcessor& h) { h.pause(fade + 1); }});
                    events.push_back({at + ramp + begun.late, [&, draw](HostProcessor& h) {
                                          auto p = two_of(filters, 2 + draw, 3 - draw);
                                          p.blind_round = true; // Kept during a wait too.
                                          require(h.keep(p), "the draw was not kept");
                                      }});
                    const std::vector<float> ones(at + 3000, 1.f);
                    const auto output = play(host, ones, callback, events);
                    const auto from = output.begin() + static_cast<std::ptrdiff_t>(at + ramp);
                    back[n] = static_cast<std::size_t>(
                        std::find_if(from, output.end(), [](float v) { return v != 0; }) - from);
                    require(host.playing_slot() == 2 + draw, "the draw does not play");
                }
                require(std::ranges::count(back, back[0]) == std::ssize(back) && back[0] < 2000,
                        begun.what + (silent ? ", after silence" : "") +
                            ": the draws resume after " + std::to_string(back[0]) + ", " +
                            std::to_string(back[1]) + " to " + std::to_string(back.back()) +
                            " frames, asked at " + std::to_string(at));
                require(at < 12000 || begun.pair || back[0] >= 250 + fade + 438,
                        "a pause of " + std::to_string(back[0]) + " frames covers no two turns");
            }
}

// A blind draw can reach the audio thread after the pause has fallen silent.
// Match timing may replace just one side without changing either slot.
void late_draw() {
    const std::vector<Configuration> filters{decay(300, 2), decay(400, 3)};
    const std::vector<float> input(20000, 1.f);
    constexpr std::size_t at = 9000, delivered = at + 512, tail = 6000;
    for (const auto callback : callbacks)
        for (const std::size_t draw : {0u, 1u}) {
            HostProcessor host(bank_of(filters), callback);
            auto pair = two_of({filters[0], decay(tail + 1, 4)}, draw, 1 - draw, {1});
            pair.blind_round = true;
            const auto output = play(host, input, callback,
                                     {{at, [](HostProcessor& h) { h.pause(4000); }},
                                      {delivered, [&](HostProcessor& h) { h.play(pair); }}});
            const auto from = output.begin() + static_cast<std::ptrdiff_t>(at + ramp);
            const auto back = std::find_if(from, output.end(), [](float v) { return v != 0; });
            const auto heard = static_cast<std::size_t>(back - output.begin());
            require(heard == delivered + tail + fade && host.playing_slot() == draw,
                    "late draw " + std::to_string(draw) + " resumed at " + std::to_string(heard));
        }
}

// Preparation can finish either side of the scheduled end of silence.
// Both warm filters must resume at the same frame, with no outgoing sample
// left in the speaker delay. A failed preparation releases the pause too.
void slow_draw() {
    const std::vector<Configuration> filters{mono({.25f}), mono({-.5f})};
    constexpr std::size_t at = 1000, quiet = at + ramp, delay = 80;
    const std::vector<float> input(6500, 1.f);
    for (const auto size : divisions)
        for (const std::size_t elapsed : {3999u, 4000u, 4200u})
            for (const std::size_t draw : {0u, 1u, 2u}) {
                HostProcessor host(bank_of(filters), size ? size : 4096);
                host.set_outputs(std::array{HostOutputPlay{1, 1}});
                std::optional<HostProcessor::BlindPause> preparing;
                const bool cancelled = draw == 2;
                const auto delivered = quiet + elapsed;
                const auto output =
                    play(host, input, size,
                         {{at, [&](HostProcessor& h) { preparing.emplace(&h); }},
                          {delivered, [&](HostProcessor& h) {
                               if (!cancelled) {
                                   auto pair = two_of(filters, draw, 1 - draw);
                                   pair.blind_round = true;
                                   h.set_outputs(std::array{HostOutputPlay{1, delay}});
                                   h.play(pair);
                               }
                               preparing.reset();
                           }}});
                const auto back = delivered + (cancelled ? 1 : fade + delay);
                for (std::size_t t = quiet; t < back + ramp; ++t) {
                    const auto level = draw == 1 ? -.5 : .25;
                    const auto expected =
                        t < back ? 0. : level * static_cast<double>(t - back + 1) / ramp;
                    require(std::abs(output[t] - expected) < 2e-6,
                            "slow draw " + std::to_string(draw) + " after " +
                                std::to_string(elapsed) + " frames, callback " +
                                std::to_string(size) + ", sample " + std::to_string(t));
                }
            }
}

// PLUG-140: the host resets the stream while the control thread is
// preparing a blind round. Neither the old filter nor the duration of
// either idle filter's catch-up may identify the draw.
void reset_during_draw() {
    constexpr std::size_t at = 1000, restart = at + 2000, delivered = at + 9000;
    const auto delayed = [](std::size_t tail, float level) {
        std::vector<float> taps(tail + 1);
        taps.front() = taps.back() = level;
        return mono(std::move(taps));
    };
    const std::vector<Configuration> filters{mono({.25f}), mono({.5f}), delayed(4000, .25f),
                                             delayed(7000, -.25f)};
    // Both tails fit since the reset. Each catches up at 16x.
    constexpr auto back = delivered + wait_of(4001, 0) + fade + wait_of(7001, 0) + fade;
    const std::vector<float> input(back + ramp, 1);
    const auto reset = [](HostProcessor& h) { h.reset(); };
    for (const auto callback : divisions)
        for (const std::size_t draw : {2u, 3u})
            for (const bool again : {false, true}) {
                HostProcessor host(bank_of(filters), callback ? callback : 4096);
                std::optional<HostProcessor::BlindPause> preparing;
                std::vector<Event> events{{at, [&](HostProcessor& h) { preparing.emplace(&h); }},
                                          {restart, reset},
                                          {delivered, [&](HostProcessor& h) {
                                               auto p = two_of(filters, draw, 5 - draw);
                                               p.blind_round = true;
                                               require(h.keep(p), "draw after reset refused");
                                               preparing.reset();
                                           }}};
                // One order is on its second turn, the other still on
                // its first. A reset drops the delayed tap in both.
                if (again)
                    events.push_back({delivered + 350, reset});
                const auto output = play(host, input, callback, events);
                const auto first = std::find_if(output.begin() + at + ramp, output.end(),
                                                [](float v) { return v != 0; });
                const auto level = (draw == 2 ? 1 : -1) * (again ? .25f : .5f);
                require(first == output.begin() + back && host.playing_slot() == draw &&
                            std::abs(output.back() - level) < 2e-6f,
                        "draw " + std::to_string(draw) +
                            (again ? " after two resets" : " after reset") + ", callback " +
                            std::to_string(callback) + ", audible at " +
                            std::to_string(first - output.begin()) + ", expected " +
                            std::to_string(back));
            }
}

// PLUG-140: a reset may precede the first callback, interrupt the ramp,
// or follow the publication before the next callback. The minimum pause
// counts only silent frames. Cancelling a draw must let sound return.
void reset_blind_pause() {
    constexpr std::size_t at = 100, minimum = rate / 2;
    for (const auto callback : divisions)
        for (const std::size_t elapsed : {0u, 5u, 2000u})
            for (const bool cancel : {false, true}) {
                const auto restart = at + elapsed;
                const auto back = at + std::min(elapsed, ramp) + minimum;
                const std::vector<Configuration> filters{mono({.25f}), mono({-.5f})};
                HostProcessor host(bank_of(filters), callback ? callback : 4096);
                std::optional<HostProcessor::BlindPause> preparing;
                const auto output = play(host, std::vector<float>(back + ramp, 1), callback,
                                         {{at, [&](HostProcessor& h) { preparing.emplace(&h); }},
                                          {restart, [](HostProcessor& h) { h.reset(); }},
                                          {restart + 100, [&](HostProcessor& h) {
                                               if (!cancel) {
                                                   auto p = two_of(filters, 1, 0);
                                                   p.blind_round = true;
                                                   h.play(p);
                                               }
                                               preparing.reset();
                                               h.reset();
                                           }}});
                const auto first =
                    std::find_if(output.begin() + static_cast<std::ptrdiff_t>(restart),
                                 output.end(), [](float v) { return v != 0; });
                require(first == output.begin() + static_cast<std::ptrdiff_t>(back) &&
                            output.back() == (cancel ? .25f : -.5f),
                        "reset after " + std::to_string(elapsed) + " frames, audible at " +
                            std::to_string(first - output.begin()) + ", expected " +
                            std::to_string(back));
                host.reset();
                require(play(host, {1.f}, callback).front() == output.back(),
                        "a finished blind pause returned after reset");
            }
}

// A longer ordinary pause can overlap a blind round. Only the blind
// minimum survives reset, rounded up to a whole frame at odd rates.
void overlapping_pauses() {
    auto filter = mono({.25f});
    filter.sample_rate = 11025;
    constexpr std::size_t minimum = 5513;
    for (const auto extra : {0u, 2000u}) {
        HostProcessor host(playback(filter), 64);
        host.pause(minimum + extra);
        {
            HostProcessor::BlindPause preparing(&host);
        }
        if (!extra)
            host.pause(0); // Withdraw only the ordinary request.
        const auto silent = play(host, std::vector<float>(minimum, 1), 64);
        require(std::ranges::all_of(silent, [](float v) { return v == 0; }),
                "blind minimum rounded down");
        host.reset();
        require(play(host, {1.f}, 64).front() == .25f,
                "an overlapping ordinary pause outlived a reset");
    }
}

// A filter started after silence can have more of the Latency block left
// than a restart would take. Either draw must cover that remaining wait.
void draw_after_silence() {
    const std::vector<Configuration> filters{mono({.1f}), mono({.2f}), mono({.3f}), mono({.4f})};
    constexpr std::size_t latency = 4096, begun = 940, at = 1000;
    const std::vector<float> input(9600, 1.f);
    for (const auto callback : callbacks)
        for (const std::size_t draw : {2u, 3u}) {
            auto bank = bank_of(filters);
            bank.gains.estimate_db.reset();
            HostProcessor host(bank, callback, with(0, 1, latency, GainMode::estimate));
            const auto output = play(host, input, callback,
                                     {selected(begun, 2),
                                      {at,
                                       [](HostProcessor& h) {
                                           require(h.waiting_frames() == latency - (at - begun),
                                                   "C did not start from silence");
                                           h.pause(4000);
                                       }},
                                      {at + ramp, [&](HostProcessor& h) {
                                           auto pair = two_of(filters, draw, 5 - draw);
                                           pair.blind_round = true;
                                           require(h.keep(pair), "draw refused");
                                       }}});
            const auto from = output.begin() + at + ramp;
            const auto back = std::find_if(from, output.end(), [](float v) { return v != 0; });
            const auto heard = static_cast<std::size_t>(back - output.begin());
            require(heard == begun + latency + fade + (latency + 15) / 16 + fade,
                    "draw after silence " + std::to_string(draw) + " resumed at " +
                        std::to_string(heard));
        }
}

// A request may reach the processor during the final frame of a committed
// fade. It is covered only after the fade, when the processor can act on it.
void draw_at_fade_end() {
    std::vector<float> taps(6001);
    taps.front() = -.5f;
    taps.back() = -.25f;
    const std::vector<Configuration> filters{mono({.25f}), mono(taps)};
    constexpr std::size_t loaded = 9000, faded = loaded + 6000 + fade;
    const std::vector<float> input(17000, 1.f);
    for (const auto callback : callbacks)
        for (const std::size_t draw : {0u, 1u}) {
            HostProcessor host(bank_of({filters[0], mono({.2f})}), callback);
            auto pair = two_of(filters, draw, 1 - draw);
            pair.blind_round = true;
            std::optional<HostProcessor::BlindPause> preparing;
            const auto output =
                play(host, input, callback,
                     {{loaded, [&](HostProcessor& h) { h.replace(playback(filters[1]), 1); }},
                      selected(loaded, 1),
                      {loaded + 100, [&](HostProcessor& h) { preparing.emplace(&h); }},
                      {faded - 1, [&](HostProcessor& h) {
                           h.play(pair);
                           preparing.reset();
                       }}});
            const auto back = faded + fade;
            require(std::all_of(output.begin() + loaded + 100 + ramp, output.begin() + back,
                                [](float v) { return v == 0; }) &&
                        std::abs(output[back] - (draw ? -.75f : .25f) / ramp) < 2e-6,
                    "draw at the end of a fade: " + std::to_string(draw) + ", callback " +
                        std::to_string(callback));
        }
}

// The draw can also bring a longer history. D starts afresh, C has heard
// everything kept since E was added and still lacks some of its tail.
// Drawing D reserves that history for C. Drawing C can release it at once.
void draw_with_history() {
    constexpr std::size_t at = 9000, tail = 6000;
    const std::vector<Configuration> filters{decay(300, 2), decay(400, 3), decay(tail + 1, 4),
                                             decay(200, 5), decay(400, 6)};
    auto next = filters;
    next[4] = decay(9001, 7);
    const std::vector<float> input(18000, 1.f);
    for (const auto callback : callbacks)
        for (const std::size_t draw : {2u, 3u}) {
            HostProcessor host(bank_of(filters), callback);
            auto pair = two_of(next, draw, 5 - draw, {3, 4});
            pair.blind_round = true;
            const auto output =
                play(host, input, callback,
                     {{at, [](HostProcessor& h) { h.replace(playback(decay(7001, 6)), 4); }},
                      selected(at + 250, 2),
                      {at + 500, [](HostProcessor& h) { h.pause(4000); }},
                      {at + 500 + ramp, [&](HostProcessor& h) { h.play(pair); }}});
            // C has to hear the whole tail from 'at', then a fade.
            const auto from = output.begin() + static_cast<std::ptrdiff_t>(at + 500 + ramp);
            const auto back = std::find_if(from, output.end(), [](float v) { return v != 0; });
            const auto heard = static_cast<std::size_t>(back - output.begin());
            require(heard == at + tail + fade && host.playing_slot() == draw,
                    "draw with history " + std::to_string(draw) + " resumed at " +
                        std::to_string(heard));
        }
}

// PERF-88: the second of two starts when the first is heard. If that one plays
// nothing, the second still hears its whole tail before it is said to be ready.
void after_a_silent_turn() {
    const std::vector<Configuration> filters{decay(300, 2), decay(400, 3), decay(4001, 4),
                                             decay(6001, 5)};
    const auto input = noise(16000);
    const auto settings = with(0, 1, 0, GainMode::estimate);
    const auto after = uninterrupted({filters[3], settings}, input);
    auto bank = bank_of(filters);
    bank.idle[0].gains.estimate_db.reset();
    auto both = two_of(filters, 2, 3);
    both.gains.estimate_db.reset();
    for (const auto callback : callbacks)
        for (const std::size_t later : {300u, 400u, 700u, 3000u}) {
            HostProcessor host(bank, callback, settings);
            std::size_t ready = 0;
            const auto asked = 9000 + later;
            const auto output =
                play(host, input, callback,
                     {{9000, [&](HostProcessor& h) { require(h.keep(both), "not kept"); }},
                      {asked, [&](HostProcessor& h) { require(h.select(3), "refused"); }},
                      {asked + 1, [&](HostProcessor& h) {
                           ready = asked + 1 + h.waiting_frames().value_or(0) + fade;
                       }}});
            require(output[9000 + 250 + fade] == 0, "the first turn was audible");
            close(output, {after.begin(), after.end()},
                  "after a silent filter, asked for " + std::to_string(later) + " later", ready);
        }
}

// PERF-87: a model of the switching, independent of the processor's own (from
// jrp's review of it): frame by frame, how much of the input each filter has
// heard and which of them plays, for requests that interrupt each other's waits
// and fades. The output is worked out from three taps. Only how fast each
// catches up is taken from the engines.
void as_modelled() {
    struct Request {
        std::size_t at, slot;
        std::optional<std::size_t> beside;
    };
    constexpr std::array<std::size_t, 5> lengths{267, 717, 1215, 1811, 957};
    constexpr std::size_t frames = 9500, asked = 2200;
    std::mt19937 random(42);
    for (const bool dense : {false, true})
        for (const std::size_t latency : {0u, 64u}) {
            std::vector<Configuration> filters;
            std::array<std::size_t, 5> speed{}, need{};
            for (std::size_t i = 0; i < 5; ++i) {
                // The last two slower: many paths that add up to the same.
                const std::size_t paths = !dense || i < 3 ? 1 : i == 3 ? 128 : 32;
                const auto share = 1 / static_cast<float>(paths);
                std::vector<float> h(lengths[i]);
                h.front() = static_cast<float>(i + 1) * .1f * share;
                h[lengths[i] / 3] = -.013f * share;
                h.back() = .125f * share;
                filters.push_back(mono(std::move(h)));
                filters.back().paths.resize(paths, filters.back().paths.front());
                need[i] = lengths[i] - 1 + latency;
                speed[i] = std::clamp<std::size_t>(65536 / replay_work(Engine(filters[i], latency)),
                                                   1, 16);
            }
            require(!dense || speed[3] < speed[4], "no filter is slower");
            for (unsigned seed = 0; seed < (dense ? 5U : 15U); ++seed) {
                const auto input = noise(frames, seed);
                // Two asked for together, then another at a moment of the
                // second's turn: its first frame, the next, half way, the last.
                std::vector<Request> requests{{asked, 2, 3}};
                const auto second = asked + (need[2] + speed[2] - 1) / speed[2] + fade;
                const auto turn = (need[3] + speed[3] - 1) / speed[3];
                const auto at =
                    second + std::array<std::size_t, 5>{0, 1, turn / 2, turn - 1, turn}[seed % 5];
                requests.push_back({at, seed % 3 ? 4u : 3u, {}});
                requests.push_back({at + 1 + seed % 7, 3, {}});
                for (auto t = at + 28; t < 6800; t += 1 + random() % 140)
                    requests.push_back({t, random() % 5, {}});

                std::array<std::size_t, 5> heard{frames, frames};
                std::size_t plays = 0, wanted = 0, beside = 1, faded = 0, next = 0;
                std::optional<Request> newest;
                std::vector<double> expected;
                for (std::size_t t = 0; t < frames; ++t) {
                    if (next < requests.size() && requests[next].at == t)
                        newest = requests[next++];
                    // A fade that began runs to its end before the next request.
                    if (newest && !faded && (plays == wanted || heard[wanted] < need[wanted])) {
                        if (newest->beside)
                            beside = *newest->beside;
                        else if (newest->slot != plays)
                            beside = plays;
                        else if (plays != wanted)
                            beside = wanted;
                        wanted = newest->slot;
                        newest.reset();
                    }
                    const auto sample = [&](std::size_t i) {
                        const auto before = [&](std::size_t by) {
                            return t < latency + by ? 0. : double{input[t - latency - by]};
                        };
                        return .1 * static_cast<double>(i + 1) * before(0) -
                               .013 * before(lengths[i] / 3) + .125 * before(lengths[i] - 1);
                    };
                    auto y = sample(plays);
                    if (plays != wanted && heard[wanted] >= need[wanted])
                        y += (sample(wanted) - y) * static_cast<double>(++faded) / fade;
                    expected.push_back(y);
                    for (std::size_t i = 0; i < 5; ++i) {
                        const bool runs =
                            i == plays || i == wanted || (i == beside && plays == wanted);
                        heard[i] = runs ? heard[i] + speed[i] : 0;
                    }
                    if (faded == fade) {
                        plays = wanted;
                        faded = 0;
                    }
                }
                std::vector<Event> events;
                for (const auto& r : requests)
                    events.push_back(r.beside ? compared(r.at, filters, r.slot, *r.beside)
                                              : selected(r.at, r.slot));
                for (const std::size_t callback : {1u, 61u, 4096u}) {
                    HostProcessor host(bank_of(filters), callback, with(0, 1, latency));
                    close(play(host, input, callback, events), expected,
                          "modelled, requests " + std::to_string(seed) + ", latency " +
                              std::to_string(latency) + (dense ? ", slower" : "") + ", callback " +
                              std::to_string(callback));
                    require(host.playing_slot() == plays && !host.waiting_frames(),
                            "another filter than modelled plays, or one waits");
                }
            }
        }
}

// Any requests, during a wait or a crossfade or both, give the same output at
// every callback size, end at the newest one, and never leave the span of the
// filters: each is a gain, so every sample says what was heard.
void rapid_requests() {
    std::mt19937 random(7);
    const auto below = [&](std::size_t n) {
        return std::uniform_int_distribution<std::size_t>(0, n - 1)(random);
    };
    const std::vector<float> ones(9000, 1.f);
    for (int round = 0; round < 40; ++round) {
        std::vector<Configuration> filters;
        std::vector<float> level;
        for (std::size_t i = 0; i < 3 + below(6); ++i) {
            // A direct sound and a late one, which only a whole warm-up has.
            std::vector<float> h(2 + below(900));
            h.front() = .1f * static_cast<float>(i + 1);
            h.back() += .05f;
            level.push_back(h.front() + .05f);
            filters.push_back(mono(std::move(h)));
        }
        std::vector<Event> events;
        std::size_t last = 0;
        for (std::size_t at = 1000; at < 6000; at += 1 + below(round % 2 ? 30 : 400))
            if (last = below(filters.size()); round % 4 < 2) {
                events.push_back(selected(at, last));
            } else { // With another beside it, which may have to catch up too.
                const auto with = (last + 1 + below(filters.size() - 1)) % filters.size();
                events.push_back({at, [p = two_of(filters, last, with)](HostProcessor& h) {
                                      if (!h.keep(p))
                                          h.select(p.slot);
                                  }});
            }
        std::vector<float> first;
        for (const auto callback : callbacks) {
            HostProcessor host(bank_of(filters), callback);
            const auto output = play(host, ones, callback, events);
            if (first.empty())
                first = output;
            require(output == first, "requests depend on the callback size");
            require(std::abs(output.back() - level[last]) < 1e-6f, "not the newest request");
            for (std::size_t t = 1000; t < output.size(); ++t) {
                require(output[t] > .149f && output[t] < level.back() + 1e-5f,
                        "a filter was heard before its whole tail");
                require(std::abs(output[t] - output[t - 1]) < .04f, "a request clicked");
            }
        }
    }
}

// A host renders on for the longest tail of all, whichever plays when it asks.
void longest_tail() {
    const auto late = decay(5000, 9);
    const std::vector<Configuration> filters{decay(200, 2), decay(300, 3), late, decay(40, 4)};
    HostProcessor host(bank_of(filters), 64);
    const auto tail = host.tail_frames();
    require(tail == HostProcessor(filter_playback(late), 64).tail_frames(),
            "the longest tail of the bank is not reported");
    auto input = noise(4000);
    input.resize(4000 + tail);
    const auto output = play(host, input, 64, {selected(3000, 2)});
    require(host.tail_frames() == tail, "a switch changed the tail");
    const auto before = uninterrupted({filters[0], {}}, input),
               after = uninterrupted({late, {}}, input);
    close(output, joined(before, after, 3000 + 200), "the longest tail");
}

// A filter added beside what plays and chosen at once hears its whole tail, as it
// does when it is chosen later.
void added_and_chosen() {
    const std::vector<float> ones(256, 1.f);
    const auto late = decay(5 * longest / 3, 6);
    std::array<std::size_t, 2> waits{};
    for (const bool later : {false, true}) {
        HostProcessor host(filter_playback(mono({.1f})), 64);
        play(host, ones, 64);
        auto next = bank_of({mono({.1f}), late});
        next.held = 0;
        host.play(next);
        if (later)
            play(host, ones, 64);
        require(host.select(1), "the filter added was refused");
        play(host, ones, 64);
        waits[later] = host.waiting_frames().value_or(0) + (later ? ones.size() : 0);
    }
    require(waits[0] > longest && waits[0] == waits[1],
            "the wait: " + std::to_string(waits[0]) + " and " + std::to_string(waits[1]));
}

// A bank restored whose settings come some other way, as LV2's do, keeps the
// filter that plays. Left for another slot while the rest is prepared, that one
// still plays no louder before it goes.
void unknown_settings_kept() {
    std::vector<float> late(4000);
    late.front() = .1f;
    const std::vector<float> ones(8000, 1.f);
    HostProcessor host(bank_of({mono({.1f}), mono({.2f}), mono(late)}), 64);
    play(host, ones, 64);
    auto next = bank_of({mono({.1f}), mono({.3f}), mono(late)});
    next.unknown_settings = true;
    next.held = 0;
    next.idle[0].held = 2;
    next.asked = host.requests();
    auto ready = host.prepare(next);
    require(host.host_select(2), "a slot was refused");
    play(host, std::vector<float>(64, 1.f), 64);
    require(host.waiting_frames().has_value(), "the slot chosen does not wait");
    host.publish(std::move(ready));
    host.set_gain_db(12);
    const auto output = play(host, std::vector<float>(64, 1.f), 64);
    require(host.waiting_frames().has_value(), "the slot chosen is heard too soon");
    require(std::ranges::all_of(output, [](float v) { return v <= .1001f; }),
            "what plays before the slot chosen got louder: " +
                std::to_string(std::ranges::max(output)));
}

// A bank loaded while music plays has kept only what came since: a filter chosen
// then waits until all it did not hear has left its tail.
void loaded_in_the_music() {
    std::vector<float> late(2000);
    late.front() = .5f;
    late[1900] = .25f;
    const std::vector<Configuration> filters{mono({.1f}), mono({.2f}), mono(late)};
    const std::vector<float> ones(8000, 1.f);
    for (const std::size_t loaded : {std::size_t{900}, std::size_t{5000}})
        for (const std::size_t kept : {std::size_t{0}, std::size_t{300}, std::size_t{1000}}) {
            HostProcessor host(filter_playback(filters[0]), 64);
            const auto output = play(host, ones, 64,
                                     {{loaded, [&](HostProcessor& h) { h.play(bank_of(filters)); }},
                                      selected(loaded + kept, 2)});
            // It had either .1 or, once whole, .75: never .5 in between.
            for (std::size_t t = loaded; t < output.size(); ++t)
                require(std::abs(output[t] - output[t - 1]) < .02f,
                        "a filter was heard without its whole tail, loaded at " +
                            std::to_string(loaded) + " and chosen after " + std::to_string(kept));
            require(std::abs(output.back() - .75f) < 1e-6f,
                    "the filter chosen was not heard: " + std::to_string(output.back()));
        }
}

// One longer than any before, chosen as soon as it is added, also while another
// still catches up from the shorter input kept until then, plays as if it had
// always run.
void longer_than_kept() {
    const std::vector<Configuration> filters{decay(300, 2), decay(400, 3), decay(3000, 4)};
    const auto late = decay(8000, 5);
    const auto input = noise(24000);
    const auto before = uninterrupted({filters[0], {}}, input),
               after = uninterrupted({late, {}}, input);
    for (const bool alone : {true, false})
        for (const auto callback : callbacks)
            for (std::size_t at = 9000; at < 9004; ++at) {
                HostProcessor host(bank_of(filters), callback);
                std::size_t heard = 0;
                const auto added = [&](HostProcessor& h) {
                    if (alone)
                        return h.replace(playback(late), 2);
                    auto next = bank_of({filters[0], filters[1], filters[2], late});
                    auto partner = *next.partner;
                    next.held = 0;
                    partner.held = 1;
                    next.partner = std::make_shared<const HostPlayback>(std::move(partner));
                    next.idle[0].held = 2;
                    h.play(next);
                };
                std::vector<Event> events;
                if (!alone)
                    events.push_back(selected(at - 60, 2));
                events.push_back({at, added});
                events.push_back(selected(at + 1, alone ? 2 : 3));
                events.push_back({at + 2, [&](HostProcessor& h) {
                                      heard = at + 2 + h.waiting_frames().value_or(0);
                                  }});
                const auto output = play(host, input, callback, events);
                require(heard > at + 2 && heard < 20000, "no wait: " + std::to_string(heard));
                close(output, joined(before, after, heard),
                      std::string(alone ? "a longer filter" : "a longer filter meanwhile") +
                          " in callbacks of " + std::to_string(callback));
            }
    // Added long before, it has as much of the input as it needs.
    HostProcessor host(bank_of(filters), 64);
    const auto output =
        play(host, input, 64,
             {{3000, [&](HostProcessor& h) { h.replace(playback(late), 2); }}, selected(14000, 2)});
    close(output, joined(before, after, 14000 + wait_of(8000, 0)), "a longer filter added before");
}

// The input kept for idle filters goes with the last of them, and one added
// later starts it again.
void bank_shrinks() {
    const std::vector<Configuration> filters{decay(300, 2), decay(400, 3), decay(500, 4)};
    const auto input = noise(12000);
    HostProcessor host(bank_of(filters), 64);
    const auto two = [&] {
        auto b = bank_of({filters[0], filters[1]});
        b.held = 0;
        const_cast<HostPlayback&>(*b.partner).held = 1;
        return b;
    };
    const auto output =
        play(host, input, 64,
             {{2000, [](HostProcessor& h) { require(h.remove(2), "C was not removed"); }},
              selected(3000, 1),
              {5000, [&](HostProcessor& h) { h.play(bank_of(filters)); }},
              selected(7000, 2),
              {9000, [&](HostProcessor& h) { h.play(two()); }}});
    require(std::ranges::all_of(output, [](float v) { return std::abs(v) < 2; }), "a level");
    std::vector<std::vector<float>> alone;
    for (const auto& c : filters)
        alone.push_back(uninterrupted({c, {}}, input));
    close({output.begin(), output.begin() + 5000},
          joined({alone[0].begin(), alone[0].begin() + 5000},
                 {alone[1].begin(), alone[1].begin() + 5000}, 3000),
          "a bank that shrank");
}

// The input kept takes as long as the longest tail, so it goes once fewer than
// three filters can play: one removed, or one that suits no longer.
void input_kept() {
#ifndef CONVOLVER_ALLOCATION_TSAN
    const std::vector<float> ones(256, 1.f);
    const auto late = [] {
        std::vector<float> h(400000);
        h.back() = .5f;
        return mono(std::move(h));
    }();
    const auto bank = bank_of({mono({.1f}), mono({.2f}), late});
    for (const bool removed : {true, false}) {
        HostProcessor host(bank_of({mono({.1f}), mono({.2f})}), 64);
        play(host, ones, 64);
        watched_bytes = 400000 * sizeof(float);
        auto next = host.prepare(bank);
        const auto prepared = watched_now();
        host.publish(std::move(next));
        play(host, ones, 64);
        if (removed) {
            require(host.remove(2), "C was not removed");
        } else {
            auto without = bank;
            without.idle[0].unprepared = true;
            without.idle[0].offered = false;
            host.publish(host.prepare(without));
        }
        play(host, ones, 64);
        host.collect();
        const auto left = watched_now();
        watched_bytes = 0;
        require(prepared > 0 && left == 0,
                "the input kept stays with two filters: " + std::to_string(left));
    }
#endif
}

// What the host may choose, and what it may not.
void host_choices() {
    auto bank = bank_of({mono({.5f}), mono({.25f}), mono({.125f}), mono({1.f})});
    bank.idle[1].offered = false;
    HostProcessor host(bank, 64);
    const std::vector<float> ones(2000, 1.f);
    require(host.host_select(2) && host.chosen_slot() == 2 && !host.host_select(3) &&
                !host.host_select(4) && !host.host_select(100) && host.chosen_slot() == 2,
            "what the host may choose");
    require(play(host, ones, 64).back() == .125f, "the host's choice");
    require(host.select(3) && play(host, ones, 64).back() == 1, "the window's choice");
    // What is not prepared takes part in nothing but Match levels.
    bank.idle[1].unprepared = true;
    HostProcessor other(bank, 64);
    require(!other.select(3), "a filter was chosen that is not prepared");
}

// A bank prepared while the host chooses: its choice stands if the new bank has
// it for the host, whether its filters are held already or all new.
void choice_while_prepared() {
    const std::vector<float> ones(2000, 1.f);
    const auto level = [](std::size_t slot, bool fresh) {
        return .1f * static_cast<float>(slot + 1) + (fresh ? .05f : 0.f);
    };
    // A bank of the slots `letters`, the first of which plays.
    const auto bank = [&](const std::vector<std::size_t>& letters, bool fresh) {
        std::vector<Configuration> filters;
        for (const auto letter : letters)
            filters.push_back(mono({level(letter, fresh)}));
        auto b = bank_of(filters);
        auto partner = *b.partner;
        std::vector<HostPlayback*> each{&b, &partner};
        for (auto& p : b.idle)
            each.push_back(&p);
        for (std::size_t i = 0; i < each.size(); ++i) {
            each[i]->slot = letters[i];
            if (!fresh)
                each[i]->held = letters[i];
        }
        b.partner = std::make_shared<const HostPlayback>(std::move(partner));
        return b;
    };
    for (const bool fresh : {false, true})
        for (const std::size_t chosen : {std::size_t{1}, std::size_t{2}}) {
            HostProcessor host(bank_of({mono({level(0, false)}), mono({level(1, false)}),
                                        mono({level(2, false)}), mono({level(3, false)})}),
                               64);
            play(host, ones, 64);
            auto next = bank({3, 0, 1}, fresh); // Without C.
            next.asked = host.requests();
            require(host.host_select(chosen), "the host's choice was refused");
            if (!host.keep(next)) // As the adapters do.
                host.publish(host.prepare(next));
            const std::size_t plays = chosen == 1 ? 1 : 3;
            require(host.slots().plays == plays &&
                        std::abs(play(host, ones, 64).back() - level(plays, fresh)) < 1e-6f,
                    "what plays after a choice while a bank was prepared");
        }
    // No filter chosen just before the load says that it may never play.
    for (const bool fresh : {false, true}) {
        auto before = bank_of({mono({.1f}), mono({1.f}), mono({.3f})});
        auto none = *before.partner;
        none.guarded = true;
        before.partner = std::make_shared<const HostPlayback>(none);
        HostProcessor host(before, 64);
        play(host, ones, 64);
        auto next = before;
        next.asked = host.requests();
        if (!fresh) {
            next.held = 0;
            none.held = 1;
            next.partner = std::make_shared<const HostPlayback>(none);
            next.idle[0].held = 2;
        }
        require(host.host_select(1), "No filter was refused while it may play");
        next.never_unfiltered = true;
        if (!host.keep(next))
            host.publish(host.prepare(next));
        play(host, ones, 64);
        require(host.slots().plays == 0 && !host.host_select(1) && host.host_select(2),
                "No filter plays on after a load that forbids it");
    }
}

// Moving a filter between slots keeps the engine in place. All eight
// letters and the host's permission to choose them move together.
void remap_slots() {
    constexpr auto last = eight - 1;
    std::vector<Configuration> filters;
    for (std::size_t i = 0; i < eight; ++i)
        filters.push_back(mono({static_cast<float>(i + 1) / 8}));
    const std::vector<float> ones(1024, 1.f);
    auto next = bank_of(filters);
    HostProcessor host(next, 64);
    play(host, ones, 64);
    auto partner = *next.partner;
    next.held = 0;
    partner.held = 1;
    next.partner = std::make_shared<const HostPlayback>(partner);
    for (std::size_t i = 2; i < eight; ++i)
        next.idle[i - 2].held = i;

    const auto before = host.requests();
    auto invalid = filter_playback(filters.front());
    invalid.slot = eight;
    try {
        HostProcessor past_h(invalid, 64);
        require(false, "a slot past H was treated as A");
    } catch (const std::invalid_argument&) {
    }
    invalid = next;
    invalid.idle.back().slot = 0;
    require(!host.keep(invalid), "two held filters were given the same slot");
    invalid = next;
    invalid.held = eight;
    require(!host.keep(invalid), "a missing filter was kept as A");
    require(host.requests() == before && host.slots() == HostProcessor::Slots{0, 1},
            "refusing a bank changed what plays");

    next.slot = last;
    partner.slot = 0;
    next.partner = std::make_shared<const HostPlayback>(partner);
    for (auto& p : next.idle)
        --p.slot;
    next.idle.back().guarded = true;
    require(host.keep(next) && host.slots() == HostProcessor::Slots{last, 0},
            "the pair did not move with the filters");
    host.withhold_unfiltered(true);
    require(!host.host_select(last - 1) && host.host_select(last),
            "protection followed the old slot");
    host.withhold_unfiltered(false);
    for (std::size_t i = 0; i < eight; ++i) {
        const auto slot = (i + last) % eight;
        require(host.host_select(slot) && host.chosen_slot() == slot &&
                    play(host, ones, 64).back() == static_cast<float>(i + 1) / 8 &&
                    host.playing_slot() == slot,
                "wrong filter after moving slot " + std::to_string(i));
    }
    require(host.remove(0) && !host.host_select(0) && !host.select(0) && host.host_select(last),
            "removing a moved slot");
}

// A load that changes which slots the host may choose asks again for what plays,
// so that a choice in the same moment is ordered against it, and a filter the
// host chose while it was prepared waits as long as one the load chooses.
void asked_anew() {
    const auto at_8khz = [](std::vector<float> taps) {
        auto c = mono(std::move(taps));
        c.sample_rate = 8000;
        return c;
    };
    std::vector<float> five_seconds(40000);
    five_seconds.front() = .5f;
    five_seconds.back() = .25f;
    const std::vector<Configuration> filters{at_8khz({.1f}), at_8khz(five_seconds), at_8khz({.3f})};
    const std::vector<float> ones(640, 1.f);
    HostProcessor host(bank_of(filters), 64);
    play(host, ones, 64);
    auto same = bank_of(filters);
    auto partner = *same.partner;
    same.held = 0;
    partner.held = 1;
    same.partner = std::make_shared<const HostPlayback>(std::move(partner));
    same.idle[0].held = 2;
    auto before = host.requests();
    require(host.keep(same) && host.requests() == before, "nothing changed, and it was asked for");
    same.idle[0].offered = false;
    require(host.keep(same) && host.requests() > before && !host.host_select(2),
            "a slot withdrawn from the host");
    std::array<std::size_t, 2> waits{};
    for (const bool added : {false, true}) {
        HostProcessor two(bank_of({filters[0], filters[1]}), 64);
        play(two, ones, 64);
        auto again = five_seconds;
        again.front() = .4f;
        // The host chooses the slot that the load chooses too.
        auto next = bank_of(added ? std::vector{at_8khz(again), filters[0], filters[2]}
                                  : std::vector{at_8khz(again), filters[0]});
        auto first = *next.partner;
        next.slot = 1;
        first.slot = 0;
        next.partner = std::make_shared<const HostPlayback>(std::move(first));
        next.asked = two.requests();
        require(two.host_select(1), "the host's choice was refused");
        before = two.requests();
        two.publish(two.prepare(next));
        require(!added || two.requests() > before, "a slot added unasked");
        play(two, ones, 64);
        waits[added] = two.waiting_frames().value_or(0);
    }
    require(waits[0] > longest - 2000 && waits[0] <= longest + 64 && waits[0] == waits[1],
            "the wait depends on the other slots: " + std::to_string(waits[0]) + " and " +
                std::to_string(waits[1]));
    // Of a project the host opens, nothing from before goes on, whichever slot the
    // host chooses, and whether before or after the bank is published.
    for (const bool after : {false, true}) {
        HostProcessor two(bank_of({filters[0], filters[2]}), 64);
        play(two, ones, 64);
        auto next = bank_of({at_8khz({.4f}), at_8khz({.6f}), at_8khz(five_seconds)});
        next.at_once = true;
        next.asked = two.requests();
        auto ready = two.prepare(next);
        if (!after)
            require(two.host_select(1), "the host's choice was refused");
        two.publish(std::move(ready));
        if (after)
            require(two.host_select(1), "the host's choice was refused");
        require(std::abs(play(two, ones, 64).back() - .6f) < 1e-6f, "the project's B");
        HostProcessor late(bank_of(filters), 64);
        play(late, ones, 64);
        next.asked = late.requests();
        ready = late.prepare(next);
        if (!after)
            require(late.host_select(2), "the host's choice was refused");
        late.publish(std::move(ready));
        if (after)
            require(late.host_select(2), "the host's choice was refused");
        const auto said = late.waiting_frames().value_or(0);
        const auto heard = play(late, ones, 64);
        require(std::abs(heard.back() - .5f) < 1e-6f && said <= 128,
                "the project before plays on: " + std::to_string(heard.back()) + ", " +
                    std::to_string(said));
    }
}

HostBank bank_of_levels(std::initializer_list<float> gains, bool match = false) {
    HostBank b;
    b.playing = 0;
    b.partner = 1;
    b.match_levels = match;
    std::uint32_t letter = 0;
    for (const auto gain : gains) {
        b.slots.push_back(pairs::slot(letter, pairs::level(gain),
                                      std::string(1, static_cast<char>('a' + letter)) + ".cfg"));
        ++letter;
    }
    return b;
}
// As the adapters do on the audio thread.
void ask(pairs::Instance& i, std::uint32_t slot) {
    i.core.host_slot(i.playing(), slot);
}
void look(pairs::Instance& i) {
    const HostInstance::Locked lock(i.core);
}
HostReport report(pairs::Instance& i) {
    HostReportFacts facts;
    facts.host = i.host;
    facts.running = true;
    return host_report(i.filter(), facts);
}
std::string note(pairs::Instance& i) {
    return report(i).note;
}
// As the window does, whose edits name the filters it shows.
HostInstance::Compared edit(pairs::Instance& i, ComparisonEdit e) {
    e.filters = report(i).comparison.filters;
    auto done = i.core.edit_comparison(e, i.settings, false, i.host);
    if (done.installed && done.installed->change.settings)
        i.give(*done.installed->change.settings);
    return done;
}

// A project keeps the whole bank and which filter plays; another that asks for
// another of the same filters switches to it without starting anything again.
void bank_restored() {
    pairs::Instance i;
    auto saved = bank_of_levels({.5f, .25f, 1.f, .125f, .75f, .0625f, .3f, .9f});
    i.load(pairs::state(saved, "Eight"));
    require(i.settled() == .5f, "the slot saved plays");
    require(i.core.asked_slot() == 0u, "the host's control is not at what plays");
    for (const std::uint32_t slot : {5u, 2u, 7u, 1u}) {
        ask(i, slot);
        require(pairs::near_db(i.settled(), *saved.slots[slot].filter->paths[0].impulse.begin()),
                "slot " + std::to_string(slot));
        look(i);
        const auto kept = i.bank();
        require(kept.playing == slot && kept.slots.size() == 8 &&
                    kept.slots[slot].source == saved.slots[slot].source,
                "what is saved does not follow the host");
        pairs::require_text(i.log(), slot_letter(slot));
    }
    require(i.bank().partner == 7u, "the one that played last is beside it");
    const auto before = i.playing().publications();
    saved.playing = 3;
    i.load(pairs::state(saved, "Eight"));
    require(i.core.asked_slot() == 3u && i.settled() == .125f, "a preset does not choose its slot");
    require(i.playing().publications() == before || i.playing().slots().plays == 3,
            "the slot restored");
    // One filter alone is at the host's first value again.
    i.load(pairs::state(pairs::level(.7f)));
    require(i.core.asked_slot() == 0u && pairs::near_db(i.settled(), .7), "one filter alone");
}

// A slot the host may not choose leaves what plays, says why once, and says so
// no more when the host chooses what it may.
void bank_refused() {
    pairs::Instance i;
    auto saved = bank_of_levels({.5f, .25f, 1.f});
    saved.slots.push_back(pairs::slot(pairs::F, pairs::level(.1f, 96000), "fast.cfg"));
    i.load(pairs::state(saved));
    i.settled();
    i.log();
    const auto stays = [&](std::uint32_t slot, const std::string& why) {
        ask(i, slot);
        require(i.settled() == .5f, "a refused slot plays");
        look(i);
        require(i.filter().refused_slot() == slot, "the refusal is not kept");
        pairs::require_text(i.log(), why);
        pairs::require_text(note(i), why);
        look(i);
        require(i.log().empty(), "a refusal is logged twice");
        require(i.bank().playing == 0, "a refused slot is saved");
    };
    stays(4, "Filter Slot chose E, which is empty; A plays");
    stays(pairs::F, "Filter Slot chose F, which does not suit the host; A plays");
    ask(i, 2);
    require(i.settled() == 1, "a slot after a refusal");
    look(i);
    require(!i.filter().refused_slot() && note(i).find("Filter Slot") == std::string::npos,
            "a refusal stays after a choice");
    // Another processor, as for a new Latency, starts where the host is.
    i.start(pairs::stereo);
    require(i.settled() == 1, "a restart lost the host's choice");
    // One filter alone has nothing to switch.
    i.load(pairs::state(pairs::level(.5f)));
    ask(i, 1);
    require(i.settled() == .5f, "a filter alone was switched");
    look(i);
    pairs::require_text(note(i), "Filter Slot chose B, which is empty; A plays");
}

// A project or preset opened while nothing plays has its own slot, whatever the
// host chose before it.
void restored_while_stopped() {
    for (const std::uint32_t chosen : {2u, 4u}) {
        pairs::Instance i;
        i.load(pairs::state(bank_of_levels({.1f, .2f, .3f})));
        i.settled();
        ask(i, chosen); // E is empty.
        i.settled();
        look(i);
        i.core.stop(true);
        i.load(pairs::state(bank_of_levels({.5f, .6f, .7f, .8f, .9f})), HostRequestKind::session);
        require(i.core.asked_slot() == 0u && i.bank().playing == 0 && !i.filter().refused_slot(),
                "the slot asked for before is that of the project opened");
        look(i);
        require(i.core.start(i.host, 512, i.settings, false), "a start");
        require(i.heard() == .5f && i.settled() == .5f, "another slot than the project's plays");
    }
}

pairs::Instance* loading = nullptr;
std::uint32_t asked_then = 0;
bool in_a_call = false;
// What the host chooses while another bank is prepared: what that bank has is
// heard, and anything else leaves the slot that was saved.
void chosen_while_loading() {
    struct Try {
        std::uint32_t chosen, saved;
        float heard;
    };
    // To A to D, D or B saved, from A, B, C and H.
    for (const auto& [chosen, saved, heard] :
         {Try{7, 3, .8f}, Try{7, 1, .6f}, Try{2, 1, .7f}, Try{3, 1, .8f}, Try{0, 3, .5f}})
        for (const bool in_call : {true, false}) {
            pairs::Instance i;
            auto before = bank_of_levels({.1f, .2f, .3f});
            before.slots.push_back(pairs::slot(7, pairs::level(.4f), "h.cfg"));
            i.load(pairs::state(before));
            i.settled();
            loading = &i;
            asked_then = chosen;
            in_a_call = in_call;
            preparing_filter_for_tests = [] {
                if (auto* const now = std::exchange(loading, nullptr)) {
                    if (in_a_call)
                        ask(*now, asked_then);
                    else
                        now->core.ask_slot(asked_then);
                    now->heard(64);
                }
            };
            auto next = bank_of_levels({.5f, .6f, .7f, .8f});
            next.playing = saved;
            next.partner = 2;
            i.load(pairs::state(next));
            preparing_filter_for_tests = nullptr;
            const auto what = slot_letter(chosen) + " chosen while a bank saved on " +
                              slot_letter(saved) + " was prepared: ";
            i.core.take_slot(i.playing());
            require(i.settled() == heard, what + "heard");
            look(i);
            require(i.bank().playing == (chosen < 4 ? chosen : saved), what + "saved");
            require(i.core.asked_slot() == chosen &&
                        i.filter().refused_slot().has_value() == (chosen > 3),
                    what + "the host's control");
        }
}

// No filter, while Never play unfiltered sound is on, is refused to the host as
// the window refuses it: restored so, set so, stopped, or chosen during a load.
void no_filter_refused() {
    const std::string why = "Filter Slot chose B, but Never play unfiltered sound is on; ";
    const auto saved = [](float scale, bool never) {
        auto bank = bank_of_levels({scale, 1.f, .5f * scale});
        HostSlot none;
        none.letter = 1;
        none.kind = HostSlotHead::Kind::no_filter;
        bank.slots[1] = none;
        auto s = pairs::state(bank);
        s.never_unfiltered = never;
        return s;
    };
    pairs::Instance i;
    const auto stays = [&](std::uint32_t slot, float heard) {
        i.log();
        ask(i, 1);
        require(i.settled() == heard, "what played before does not play on");
        look(i);
        require(i.filter().refused_slot() == 1u && i.bank().playing == slot, "not refused");
        pairs::require_text(i.log(), why + slot_letter(slot) + " plays");
        pairs::require_text(note(i), why + slot_letter(slot) + " plays");
    };
    const auto box = [&](bool on) {
        require(i.core.set_never_unfiltered(on).empty(), "the box was refused");
    };
    i.load(saved(.5f, true));
    require(i.settled() == .5f, "the project's own slot");
    stays(0, .5f);
    box(false);
    // Unticked, it starts no sound by itself, nor after a restart.
    const auto left = [&](std::uint32_t slot) {
        look(i);
        require(i.core.asked_slot() == slot && !i.filter().refused_slot(),
                "Filter Slot stays at what it was refused");
    };
    left(0);
    i.start(pairs::stereo);
    require(i.settled() == .5f, "a restart plays the slot refused before");
    ask(i, 1);
    require(i.settled() == 1, "refused to the host with the box off");
    look(i);
    require(i.bank().playing == 1, "the host's choice is not saved");
    box(true);
    require(i.settled() == 0, "unfiltered sound that may not play");
    ask(i, 2);
    require(i.settled() == .25f, "a filter after silence");
    stays(2, .25f);
    // Chosen while a load is prepared: what the load says of the box decides.
    for (const bool never : {true, false})
        for (const bool in_call : {true, false}) {
            i.load(saved(.5f, !never));
            i.settled();
            loading = &i;
            in_a_call = in_call;
            preparing_filter_for_tests = [] {
                if (auto* const now = std::exchange(loading, nullptr)) {
                    if (in_a_call)
                        ask(*now, 1);
                    else
                        now->core.ask_slot(1);
                    now->heard(64);
                }
            };
            i.load(saved(.8f, never));
            preparing_filter_for_tests = nullptr;
            i.core.take_slot(i.playing());
            const auto what = std::string("chosen while a project with the box ") +
                              (never ? "on" : "off") + " was loaded";
            const auto heard = i.settled();
            require(heard == (never ? .8f : 1.f), what + ": heard " + std::to_string(heard));
            look(i);
            require(i.bank().playing == (never ? 0U : 1U), what + ", as it is saved");
            require(i.filter().refused_slot().has_value() == never, what + ": refused, or not");
        }
    // A load that fails leaves what it would have changed.
    for (const bool never : {true, false}) {
        i.load(saved(.5f, never));
        i.settled();
        loading = &i;
        preparing_filter_for_tests = [] {
            ask(*std::exchange(loading, nullptr), 1);
            throw std::bad_alloc();
        };
        bool failed = false;
        try {
            i.load(saved(.8f, !never));
        } catch (const std::exception&) { // It says that memory ran out.
            failed = true;
        }
        preparing_filter_for_tests = nullptr;
        require(failed && i.settled() == (never ? .5f : 1.f), "heard after a failed load");
        look(i);
        require(i.filter().refused_slot().has_value() == never &&
                    i.bank().playing == (never ? 0U : 1U),
                "saved after a failed load");
    }
    // While nothing plays.
    i.load(saved(.5f, true));
    i.settled();
    i.core.stop(true);
    i.core.ask_slot(1);
    look(i);
    require(i.filter().refused_slot() == 1u && i.bank().playing == 0, "chosen while stopped");
    require(i.core.start(i.host, 512, i.settings, false), "a start");
    require(i.settled() == .5f, "a start plays the slot refused");
    ask(i, 2);
    ask(i, 0);
    require(i.settled() == .5f, "back to A");
    look(i);
    stays(0, .5f);
    i.core.stop(true);
    i.core.ask_slot(1);
    look(i);
    box(false);
    left(0);
    require(i.bank().playing == 0, "the box unticked while stopped");
}

// What plays keeps its own Gain until a filter of the project opened over it is
// heard, whichever of them the host chooses, and whenever.
void gain_of_a_project_opened() {
    const auto project = [](float scale, std::size_t taps, double gain_db) {
        HostBank b = bank_of_levels({scale, .9f * scale, .8f * scale});
        for (auto& s : b.slots) {
            auto c = *s.filter;
            for (auto& path : c.paths) {
                path.impulse.resize(taps);
                path.impulse.back() = path.impulse.front() *= .5f;
            }
            s.filter = std::make_shared<const Configuration>(std::move(c));
        }
        auto s = pairs::state(std::move(b));
        s.settings = pairs::with_gain(gain_db);
        return s;
    };
    // The last two: also a file loaded into the project's own slot, or that slot
    // removed, before the audio thread takes any of it.
    enum { never, while_loading, before_a_call, a_call_later, after_a_file, after_removal };
    for (const int when :
         {never, while_loading, before_a_call, a_call_later, after_a_file, after_removal})
        for (const std::uint32_t slot : {1u, 2u}) {
            pairs::Instance i(pairs::with_gain(-20));
            i.load(project(1, 100, -20));
            require(pairs::near_db(i.settled(), .1), "before the project");
            if (when == while_loading) {
                loading = &i;
                asked_then = slot;
                preparing_filter_for_tests = [] {
                    if (auto* const now = std::exchange(loading, nullptr)) {
                        ask(*now, asked_then);
                        now->heard(64);
                    }
                };
            }
            const auto change = i.load(project(.1f, 20000, 0));
            preparing_filter_for_tests = nullptr;
            require(change.settings.has_value(), "the project's settings");
            i.give(*change.settings);
            if (when == a_call_later)
                i.heard(64);
            look(i);
            if (when == after_a_file) {
                auto c = pairs::level(.07f);
                for (auto& path : c.paths)
                    path.impulse.resize(20000);
                i.choose(HostState{std::move(c)}, "/f/other.wav");
            }
            if (when == after_removal)
                edit(i, {.kind = ComparisonEdit::Kind::remove, .letter = 0});
            if (when >= before_a_call)
                ask(i, slot);
            float most = 0;
            for (int calls = 0; calls < 100; ++calls) {
                i.core.take_slot(i.playing());
                i.heard();
                most = std::max(most, *std::ranges::max_element(i.last));
            }
            require(most < .11f, "what played before was heard at the project's Gain: " +
                                     std::to_string(most) + ", choice " + std::to_string(when));
            require(pairs::near_db(i.heard(), when == never ? .1
                                              : slot == 1   ? .09
                                                            : .08),
                    "the project's filter");
        }
}

// Filter Slot chosen while nothing plays, as a host does before it starts.
void chosen_before_playing() {
    pairs::Instance i;
    i.load(pairs::state(bank_of_levels({.5f, .25f, 1.f})));
    i.settled();
    i.core.stop(false);
    i.core.ask_slot(2);
    look(i);
    require(i.bank().playing == 2, "a slot chosen while stopped is not saved");
    require(i.core.start(i.host, 512, i.settings, false), "a start");
    require(i.heard() == 1, "it does not play from the first frame");
    // The level form, for a host that says only when the value changes.
    i.core.ask_slot(1);
    require(i.core.take_slot(i.playing()) && !i.core.take_slot(i.playing()) && i.settled() == .25f,
            "a slot asked for outside the audio call");
    // The same slot again, after a load that moved Filter Slot and before a call.
    look(i);
    i.load(pairs::state(bank_of_levels({.5f, .6f, .7f})));
    require(i.core.asked_slot() == 0u, "a load leaves Filter Slot where it was");
    i.core.ask_slot(1);
    require(i.core.take_slot(i.playing()) && i.settled() == .6f, "the same slot chosen again");
}

// A bank matched: all as loud as the quietest, which slots nobody listens to
// and those that play nothing do not change.
void bank_matched() {
    pairs::Instance i;
    auto saved = bank_of_levels({.5f, 1.f, .25f, .75f}, true);
    i.load(pairs::state(saved));
    for (const std::uint32_t slot : {0u, 1u, 2u, 3u}) {
        ask(i, slot);
        const auto heard = i.settled();
        require(pairs::near_db(heard, .25),
                "slot " + std::to_string(slot) +
                    " is not as loud as the quietest: " + std::to_string(heard));
    }
    saved.slots.push_back(pairs::slot(4, pairs::level(0), "silence.cfg"));
    i.load(pairs::state(saved));
    ask(i, 1);
    require(pairs::near_db(i.settled(), .25), "a silent filter changed the match");
    ask(i, 4);
    require(i.settled() == 0, "a silent filter");
}

// The window's edits of a bank: any of them plays or goes, and the levels of
// those left do not jump.
void bank_edited() {
    using Edit = ComparisonEdit;
    pairs::Instance i;
    i.load(pairs::state(bank_of_levels({.5f, 1.f, .25f, .75f}, true)));
    i.settled();
    edit(i, {.kind = Edit::Kind::play, .letter = 3});
    require(i.core.asked_slot() == 3u && pairs::near_db(i.settled(), .25), "D plays");
    // The quietest goes: the others stay as loud as they were.
    edit(i, {.kind = Edit::Kind::remove, .letter = 2});
    require(i.bank().slots.size() == 3 && pairs::near_db(i.settled(), .25), "without the quietest");
    ask(i, 1);
    require(pairs::near_db(i.settled(), .25), "B without the quietest");
    // The one that plays goes: the one beside it plays.
    look(i);
    edit(i, {.kind = Edit::Kind::remove, .letter = 1});
    require(i.bank().slots.size() == 2 && i.bank().playing == 3 && i.core.asked_slot() == 3u &&
                pairs::near_db(i.settled(), .25),
            "without the one that played");
    const auto last = edit(i, {.kind = Edit::Kind::play, .letter = 1});
    require(!last.refused.empty(), "a filter that is gone plays");
}

// The window says how much later one of the two compared arrives, also once the
// host has chosen others; Match timing counts every filter of the bank.
void bank_timing() {
    pairs::Instance i;
    auto saved = bank_of_levels({.5f, .5f, .5f, .5f});
    const auto arrives = [&](std::size_t slot, std::size_t frame) {
        saved.slots[slot].filter =
            std::make_shared<const Configuration>(pairs::level(.5f, 48000, frame));
    };
    arrives(1, 1200);
    arrives(2, 2400);
    arrives(3, 96100);
    i.load(pairs::state(saved));
    i.settled();
    const auto later = [&](std::size_t side, double ms) {
        look(i);
        const auto sides = report(i).comparison.sides;
        require(sides[side].later_ms && std::abs(*sides[side].later_ms - ms) < .05 &&
                    !sides[1 - side].later_ms,
                "how much later it arrives than the other: " + std::to_string(ms));
    };
    later(1, 25); // B than A.
    // A filter that stays keeps its side.
    ask(i, 2);
    i.settled();
    later(1, 50); // C, now there, than A.
    ask(i, 1);
    i.settled();
    later(1, 25); // C than B, which took A's.
    using Edit = ComparisonEdit;
    pairs::require_text(
        detail::advice_line(edit(i, {.kind = Edit::Kind::match_timing, .on = true}).refused),
        "2 seconds");
    require(!i.bank().match_timing, "refused, and on");
}

// A filter that does not suit the host is neither compared nor delayed, and
// takes nothing from the others.
void timing_beside_unsuited() {
    pairs::Instance i;
    auto saved = bank_of_levels({.5f, .5f, .5f});
    saved.slots[1].filter = std::make_shared<const Configuration>(pairs::level(.5f, 48000, 1200));
    saved.slots[2].filter = std::make_shared<const Configuration>(pairs::level(.5f, 48000, 2400));
    saved.slots.push_back(pairs::slot(pairs::F, pairs::level(.5f, 96000), "fast.cfg"));
    i.load(pairs::state(saved));
    i.settled();
    look(i);
    const auto later = report(i).comparison.sides[1].later_ms;
    require(later && std::abs(*later - 25) < .05, "how much later B arrives");
    using Edit = ComparisonEdit;
    require(edit(i, {.kind = Edit::Kind::match_timing, .on = true}).refused.problem.empty(),
            "Match timing was refused");
    const auto delayed = [](pairs::Instance& of, double a, double b) {
        const auto ms = [&](std::uint32_t letter) { return of.filter().slot(letter)->delay_ms; };
        require(of.filter().comparison().match_timing && std::abs(ms(pairs::A) - a) < .05 &&
                    std::abs(ms(pairs::B) - b) < .05 && ms(pairs::C) == 0 && ms(pairs::F) == 0,
                "the delays of Match timing");
    };
    delayed(i, 50, 25);
    // Where another of them suits, all are worked out again.
    i.start({96000, 2, 2});
    delayed(i, 0, 0);
    i.start(pairs::stereo);
    delayed(i, 50, 25);
    // From a project, alike.
    pairs::Instance other;
    other.load(decode_host_state(i.saved()));
    delayed(other, 50, 25);
}

// Neither a lag measured against it nor anything else keeps a filter once it
// has gone.
void nothing_keeps_a_filter() {
    pairs::Instance i;
    auto saved = bank_of_levels({.5f, .4f, .3f, .2f});
    saved.match_timing = true; // All are measured, against A.
    i.load(pairs::state(saved));
    i.settled();
    const std::weak_ptr<const Configuration> first = i.filter().filter();
    require(!first.expired(), "A is not held");
    saved.match_timing = false;
    saved.slots.erase(saved.slots.begin());
    saved.playing = 1;
    saved.partner = 2;
    i.load(pairs::state(saved));
    i.settled();
    look(i);
    require(first.expired(), "a filter that went is still in memory");
}

// More than the host may switch: it says so, and the window still switches.
void too_large() {
    pairs::Instance i;
    const auto host_switching = [&] { return i.filter().host_switching(i.host); };
    i.load(pairs::state(bank_of_levels({.5f, .25f, 1.f})));
    require(host_switching().on && host_switching().refused.empty(), "a small bank");
    auto large = bank_of_levels({.5f, .25f});
    auto c = pairs::level(1, 48000, 0, 1);         // On each of the host's two channels,
    c.paths[0].impulse.resize(9U * 1024U * 1024U); // each about 150 MiB prepared.
    large.slots.push_back(pairs::slot(2, std::move(c), "long.cfg"));
    i.load(pairs::state(std::move(large)));
    require(!host_switching().on && !host_switching().refused.empty(), "a large bank");
    i.settled();
    i.log();
    ask(i, 1);
    require(i.settled() == .5f, "the host switched a large bank");
    look(i);
    pairs::require_text(note(i), "these filters are too large for the host to switch; A plays");
    require(edit(i, {.kind = ComparisonEdit::Kind::play, .letter = 1}).refused.empty(),
            "the window may not switch a large bank");
    require(i.settled() == .25f, "the window's choice");
    // One that does not suit the host is not prepared, so it does not count, also
    // where it is the one to play.
    for (const std::uint32_t playing : {2U, 0U}) {
        auto unsuited = bank_of_levels({.5f, .25f});
        auto fast = pairs::level(1, 96000, 0, 1);
        fast.paths[0].impulse.resize(9U * 1024U * 1024U);
        unsuited.slots.push_back(pairs::slot(2, std::move(fast), "fast.cfg"));
        unsuited.playing = playing;
        unsuited.partner = 1;
        i.load(pairs::state(std::move(unsuited)));
        require(host_switching().on, "counted, though it is not prepared");
        require(i.settled() == (playing ? 0 : .5f), "what is restored");
        ask(i, 1);
        require(i.settled() == .25f, "the host's choice beside one that does not suit it");
        look(i);
        require(host_switching().on && i.bank().playing == 1, "and after it");
    }
}
} // namespace

int main(int argc, char** argv) {
    const std::vector<test::Case> cases = {
        {"idle_switches", idle_switches},
        {"work_per_frame", work_per_frame},
        {"many_paths", many_paths},
        {"take_turns", take_turns},
        {"longer_added_meanwhile", longer_added_meanwhile},
        {"work_in_turns", work_in_turns},
        {"blind_turns", blind_turns},
        {"late_draw", late_draw},
        {"slow_draw", slow_draw},
        {"reset_during_draw", reset_during_draw},
        {"reset_blind_pause", reset_blind_pause},
        {"overlapping_pauses", overlapping_pauses},
        {"draw_after_silence", draw_after_silence},
        {"draw_at_fade_end", draw_at_fade_end},
        {"draw_with_history", draw_with_history},
        {"after_a_silent_turn", after_a_silent_turn},
        {"longest_tail", longest_tail},
        {"as_modelled", as_modelled},
        {"rapid_requests", rapid_requests},
        {"loaded_in_the_music", loaded_in_the_music},
        {"added_and_chosen", added_and_chosen},
        {"unknown_settings_kept", unknown_settings_kept},
        {"longer_than_kept", longer_than_kept},
        {"bank_shrinks", bank_shrinks},
        {"restored_while_stopped", restored_while_stopped},
        {"chosen_while_loading", chosen_while_loading},
        {"timing_beside_unsuited", timing_beside_unsuited},
        {"nothing_keeps_a_filter", nothing_keeps_a_filter},
        {"input_kept", input_kept},
        {"choice_while_prepared", choice_while_prepared},
        {"remap_slots", remap_slots},
        {"asked_anew", asked_anew},
        {"gain_of_a_project_opened", gain_of_a_project_opened},
        {"host_choices", host_choices},
        {"bank_restored", bank_restored},
        {"bank_refused", bank_refused},
        {"no_filter_refused", no_filter_refused},
        {"chosen_before_playing", chosen_before_playing},
        {"bank_matched", bank_matched},
        {"bank_edited", bank_edited},
        {"bank_timing", bank_timing},
        {"too_large", too_large},
    };
    const auto failed = test::run_selected(cases, argc, argv, [] { audio_thread = false; });
    std::cout << "worst error against uninterrupted processors, full scale 1: " << worst << '\n';
    if (failed)
        return 1;
    std::cout << "banks passed\n";
}
