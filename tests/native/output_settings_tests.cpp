// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-20: the output settings, solo and "Never play unfiltered sound" that an
// instance holds (HostFilter::outputs()): what each load does to them, that
// every processor plays them from its first frame, what a project saves, what
// is refused, and what Status, the log and the report say. What a processor
// does with them is native.output_stage's.
#include "cases.hpp"
#include "convolver/host.hpp"
#include "host_instance.hpp"
#include "host_log.hpp"
#include "host_report.hpp"
#include "require.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <iostream>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace convolver;
namespace {
using ::convolver::test::require;
using Outputs = std::vector<HostOutputSettings>;
const HostLayout four{48000, 4, 4};

// `routes`: for each output, the input that feeds it, at `gain`.
Configuration routed(const std::vector<std::size_t>& routes, float gain = 1) {
    Configuration c{48000, routes.size(), routes.size(), 0, {}, {}, {}};
    for (std::size_t o = 0; o < routes.size(); ++o)
        c.paths.push_back({{gain}, {{routes[o], 1}}, {{o, 1}}});
    return c;
}
Configuration straight(float gain = 1) {
    return routed({0, 1, 2, 3}, gain);
}
// A stereo two-way crossover's routes: tweeters on outputs 1 and 2.
Configuration crossover() {
    return routed({0, 1, 0, 1});
}
HostOutputSettings muted(std::string name = {}) {
    HostOutputSettings o;
    o.name = std::move(name);
    o.muted = true;
    return o;
}
HostOutputSettings trimmed(double db) {
    HostOutputSettings o;
    o.trim_db = db;
    return o;
}
HostState state(Configuration c, std::optional<Outputs> outputs = std::nullopt,
                std::optional<bool> never = std::nullopt) {
    HostState s;
    s.configuration = std::move(c);
    s.outputs = std::move(outputs);
    s.never_unfiltered = never;
    return s;
}
std::vector<std::byte> saved(const HostFilter& f) {
    return encode_host_state(f.snapshot().view());
}
std::uint32_t version(const std::vector<std::byte>& bytes) {
    return std::to_integer<std::uint32_t>(bytes.at(4));
}
// A level without the last bits, which an FFT backend may round either way.
float level(float v) {
    return std::round(v * 65536) / 65536;
}
// One call: 1 on every input; the last frame, one level for each output.
std::vector<float> heard(HostProcessor& p, std::size_t frames = 512) {
    std::vector<float> ones(frames, 1);
    std::vector<std::vector<float>> played(4, std::vector<float>(frames));
    const std::vector<const float*> in(4, ones.data());
    std::vector<float*> out;
    for (auto& c : played)
        out.push_back(c.data());
    require(p.process(in, out, frames), "a call was refused");
    std::vector<float> last;
    for (const auto& c : played)
        last.push_back(level(c.back()));
    return last;
}
// Long enough for a new filter to warm up and take over.
std::vector<float> settled(HostProcessor& p) {
    for (int i = 0; i < 12; ++i)
        heard(p);
    return heard(p);
}
// The first frame of a processor that has played nothing.
std::vector<float> first_frame(HostProcessor& p) {
    return heard(p, 1);
}
using Levels = std::vector<float>;
HostSettings at_latency(std::size_t latency = 0) {
    HostSettings s;
    s.latency = latency;
    return s;
}
// An instance playing, at zero Latency unless another is given, driven as VST3 and the Audio Unit
// do.
struct Instance {
    HostInstance core{16, "Test #1"};
    HostSettings settings;
    explicit Instance(const HostLayout& host = four, std::size_t latency = 0)
        : settings(at_latency(latency)) {
        require(core.start(host, 512, settings, false), "the instance did not start");
    }
    HostInstance::Installed load(HostState s, HostRequestKind kind = HostRequestKind::restore) {
        HostRequest r;
        r.kind = kind;
        const auto done = core.install(std::move(s), r, four);
        core.log_accepted(done, four, kind, settings, false);
        return done;
    }
    HostProcessor& playing() {
        return *core.host();
    }
    std::string log() {
        std::string all;
        for (const auto& [line, problem] : core.lines.take())
            all += line + "\n";
        return all;
    }
};
bool has(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}
void require_text(const std::string& text, const std::string& part) {
    require(has(text, part), "missing \"" + part + "\" in: " + text);
}

// What one output plays: trim, polarity, delay in whole frames, mute, solo.
void one_output() {
    HostOutputs o;
    require(o.play(0, 48000) == HostOutputPlay{}, "nothing set is neutral");
    o.settings = Outputs{{"", -6, .45, true, false}, muted(), {"", 0, 50, false, false}};
    const auto first = o.play(0, 48000);
    require(first.gain == -std::pow(10., -.3) && first.delay == 22, "trim, polarity, delay");
    require(o.play(0, 96000).delay == 43 && o.play(2, 44100).delay == 2205, "delay by the rate");
    require(o.play(1, 48000).gain == 0 && o.play(3, 48000) == HostOutputPlay{},
            "a mute, and an output past the last");
    o.soloed = {1, 5};
    require(o.play(0, 48000).gain == 0 && !std::signbit(o.play(0, 48000).gain) &&
                o.play(1, 48000).gain == 0 && o.play(5, 48000).gain == 1 &&
                o.play(4, 48000).gain == 0 && o.play(0, 48000).delay == 22,
            "a solo silences the others, and never lifts a mute");
}

// Every way a processor comes to play has the settings from its first frame.
void every_processor_has_them() {
    Instance i;
    i.load(state(straight()));
    settled(i.playing());
    require(i.core.set_outputs({muted(), trimmed(-20)}).empty(), "settings refused");
    const Levels expected{0, level(.1f), 1, 1};
    require(settled(i.playing()) == expected, "a change while playing");
    // The host stops and starts the instance.
    i.core.stop(true);
    require(i.core.start(four, 512, i.settings, false) && first_frame(i.playing()) == expected,
            "a new start");
    // Another Latency.
    auto chosen = i.settings;
    chosen.latency = 128;
    require(i.core.change_latency(512, chosen, false, nullptr,
                                  [&](std::unique_ptr<HostProcessor> next) noexcept {
                                      i.core.playing.offer(std::move(next));
                                  }),
            "the Latency did not change");
    auto& later = i.playing();
    for (int n = 0; n < 8; ++n)
        require(heard(later, 64)[0] == 0, "a muted output played after a Latency change");
    require(heard(later) == expected, "a Latency change");
    // A preset that brings another Latency is played by a processor of its own.
    auto preset = state(straight());
    preset.settings = at_latency();
    HostInstance::Restart restart;
    restart.max_frames = 512;
    const auto done = i.core.install(
        std::move(preset), {}, four, restart,
        [&](std::unique_ptr<HostProcessor> next, const HostInstance::Installed&) noexcept {
            i.core.playing.offer(std::move(next));
        });
    require(done.restarted && first_frame(i.playing()) == expected, "a preset with a Latency");
    // Another filter.
    i.load(state(straight(.5f)), HostRequestKind::chosen_file);
    require(settled(i.playing()) == Levels({0, level(.05f), .5f, .5f}), "another filter");
}

// jrp, 26 December 2026: what a load does to settings the instance holds.
void what_a_load_changes() {
    const Outputs mine{muted("Left treble"), trimmed(-3)};
    Instance i;
    i.load(state(straight()));
    require(i.core.set_outputs(mine).empty() && i.core.set_never_unfiltered(true).empty(),
            "settings refused");
    i.core.set_soloed({2, 0, 2});
    const auto kept = [&] {
        const auto& o = i.core.filter.outputs();
        return o.settings == mine && o.never_unfiltered == true &&
               o.soloed == std::vector<std::size_t>{0, 2};
    };
    require(kept(), "what was set");
    for (const auto kind : {HostRequestKind::restore, HostRequestKind::chosen_file}) {
        i.load(state(straight(.5f)), kind);
        require(kept() && i.core.filter.outputs_note().empty(), "a state that says nothing");
        i.load(HostState{}, kind);
        require(kept(), "a state with no filter");
        i.load(state(straight()), kind);
        i.core.filter.outputs_note_read();
    }
    // Only what a state records is changed: here the box alone, then the
    // settings alone.
    i.load(state(straight(), std::nullopt, false));
    require(i.core.filter.outputs().settings == mine &&
                i.core.filter.outputs().never_unfiltered == false,
            "a state that records the box");
    require_text(i.core.filter.outputs_note(), "turned Never play unfiltered sound off");
    // Until it is read: another change, a cleared solo above all, can be what
    // makes it heard.
    require(i.core.set_never_unfiltered(true).empty(), "the box ticked again");
    i.core.set_soloed({0});
    i.core.set_soloed({0, 2});
    require_text(i.core.filter.outputs_note(), "turned Never play unfiltered sound off");
    i.core.filter.outputs_note_read();
    require(i.core.filter.outputs_note().empty(), "a note read");
    i.log();
    i.load(state(straight(), Outputs{trimmed(-1)}));
    require(i.core.filter.outputs().settings == Outputs{trimmed(-1)} &&
                i.core.filter.outputs().never_unfiltered == true,
            "a preset that adjusts speakers leaves the protection");
    require(i.core.filter.outputs_note() == "The project or preset unmuted Out 1, Left treble.",
            "a lifted mute is named: " + i.core.filter.outputs_note());
    require_text(i.log(), "The project or preset unmuted Out 1, Left treble. Speaker settings: "
                          "Out 1: \u22121.0 dB. Soloed: Out 1; Out 3.");
    // Unread, it outlives a load with nothing to say, and joins the next's.
    // A mute that is back is no longer news.
    i.core.filter.outputs_note_read();
    require(i.core.set_never_unfiltered(true).empty() &&
                i.core.set_outputs({muted(), muted()}).empty(),
            "two mutes");
    i.load(state(straight(), Outputs{{}, muted()}));
    i.load(state(straight()));
    require(i.core.filter.outputs_note() == "The project or preset unmuted Out 1." &&
                i.core.filter.outputs_load_note().empty(),
            "an unread note after another load: " + i.core.filter.outputs_note());
    i.load(state(straight(), Outputs{muted(), {}}, false));
    require(i.core.filter.outputs_note().starts_with(
                "The project or preset unmuted Out 2. The project or preset turned Never"),
            "notes joined: " + i.core.filter.outputs_note());
    // A project the host opens starts afresh, but for what it records.
    i.core.set_soloed({0, 2});
    i.load(state(straight()), HostRequestKind::session);
    require(i.core.filter.outputs_note().empty(), "a note after a session");
    require(i.core.filter.outputs() == HostOutputs{} && settled(i.playing()) == Levels(4, 1),
            "a session that says nothing");
    i.load(state(straight(), mine, true), HostRequestKind::session);
    require(i.core.filter.outputs() == HostOutputs{mine, {}, true} &&
                i.core.filter.outputs_note().empty(),
            "a session that holds them");
}

// A refused load leaves the settings alone, whatever it held.
void a_refused_load() {
    Instance i;
    i.load(state(straight()));
    require(i.core.set_outputs({muted()}).empty(), "settings refused");
    const auto before = saved(i.core.filter);
    auto wrong = state(straight(), Outputs{trimmed(-1)}, true);
    wrong.configuration->sample_rate = 44100;
    auto invalid = state(straight(), Outputs{trimmed(1)});
    for (auto* s : {&wrong, &invalid}) {
        bool refused = false;
        try {
            i.core.filter.load(
                std::move(*s), four, [&](const HostPlayback& p) { i.playing().play(p); }, {},
                &i.playing());
        } catch (const std::invalid_argument&) {
            refused = true;
        }
        require(refused && saved(i.core.filter) == before &&
                    settled(i.playing()) == Levels({0, 1, 1, 1}),
                "a refused state changed the settings");
    }
}

// Every frame of `frames`, in callbacks of `size`: 1 on every input.
std::vector<std::vector<float>> played(HostProcessor& p, std::size_t frames, std::size_t size) {
    const std::vector<float> ones(size, 1);
    std::vector<std::vector<float>> all(4, std::vector<float>(frames));
    for (std::size_t at = 0; at < frames; at += size) {
        const auto n = std::min(size, frames - at);
        std::vector<float*> out;
        for (auto& c : all)
            out.push_back(c.data() + at);
        require(p.process(std::vector<const float*>(4, ones.data()), out, n), "a call was refused");
    }
    return all;
}
float peak(const std::vector<float>& samples) {
    float most = 0;
    for (const float v : samples)
        most = std::max(most, std::abs(v));
    return level(most);
}

// A mute, trim, solo or "Never play unfiltered sound" that a load lifts lasts
// until the filter before has gone, at any Latency, on every frame and
// whatever the callback's size. The new filter plays nothing for a constant
// input but the first frame of its response, at Latency 0 at a 256th.
void lifted_with_the_filter() {
    auto quiet = straight();
    for (auto& path : quiet.paths)
        path.impulse = {1, -1};
    const auto quarter = trimmed(20 * std::log10(.25));
    for (const std::size_t latency : {std::size_t{0}, std::size_t{64}, std::size_t{4096}}) {
        const auto what = " at Latency " + std::to_string(latency);
        std::vector<std::vector<float>> first;
        for (const std::size_t size : {std::size_t{512}, std::size_t{37}, std::size_t{1}}) {
            Instance i(four, latency);
            i.load(state(straight()));
            require(i.core.set_outputs({{}, muted(), quarter}).empty(), "settings refused");
            i.core.set_soloed({0, 1, 2});
            played(i.playing(), 3 * latency + 2048, 512);
            // The session starts afresh: no settings, no solo.
            i.load(state(quiet), HostRequestKind::session);
            auto all = played(i.playing(), latency + 1024, size);
            require(peak(all[0]) == 1 && peak(all[1]) <= 1 / 256.f && peak(all[2]) <= .25f &&
                        peak(all[3]) <= 1 / 256.f,
                    "the filter before lost its settings" + what);
            // The same with a filter that shows the frame each output returns at.
            require(i.core.set_outputs({{}, muted(), quarter}).empty(), "settings refused");
            played(i.playing(), 1024, 512);
            i.load(state(straight(.5f)), HostRequestKind::session);
            all = played(i.playing(), latency + 1024, size);
            require(first.empty() || all == first,
                    "the settings start by the callback's size" + what);
            first = all;
            i.load(state(straight()));
            played(i.playing(), 3 * latency + 2048, 512);
            require(heard(i.playing()) == Levels({1, 1, 1, 1}), "nothing was lifted" + what);
        }
        // Without the box, bypass plays on through a new filter.
        Instance bypassed(four, latency);
        bypassed.load(state(straight()));
        bypassed.playing().set_bypass(true);
        played(bypassed.playing(), 3 * latency + 2048, 512);
        bypassed.load(state(straight(.5f)));
        for (const auto& c : played(bypassed.playing(), latency + 1024, 64))
            require(std::ranges::all_of(c, [](float v) { return v == 1; }),
                    "a load without the box held bypass back" + what);
        // An empty instance under the box: its input is never heard, whether
        // the filter that comes keeps the box or lifts it.
        for (const bool kept : {true, false}) {
            Instance i(four, latency);
            require(i.core.set_never_unfiltered(true).empty(), "the box was refused");
            played(i.playing(), latency + 1024, 512);
            i.load(state(quiet, std::nullopt, kept));
            for (const auto& c : played(i.playing(), latency + 1024, 64))
                require(peak(c) <= 1 / 256.f, "the input was heard under the box" + what);
        }
    }
}

// The same with a delay before the load, after it or both: the delay still
// holds the filter before when the crossfade ends, so its mute stays until
// that has left the delay. Also when the user lifts the mute only then, or
// changes something else.
void lifted_with_a_delay() {
    auto quiet = straight();
    for (auto& path : quiet.paths)
        path.impulse = {1, -1};
    const auto delayed = [](double ms, bool mute) {
        HostOutputSettings o;
        o.delay_ms = ms;
        o.muted = mute;
        return o;
    };
    enum class Lifted { by_load, by_user, by_load_then_changed };
    const auto run = [&](double before, double after, Lifted how, const Configuration& next,
                         std::size_t size) {
        Instance i(four, 64);
        const Outputs old{delayed(before, true), {}, delayed(before, true)};
        Outputs lifted{delayed(after, false), {}, delayed(after, true)};
        i.load(state(straight(), old));
        played(i.playing(), 8192, 512);
        i.load(state(next, how == Lifted::by_user ? old : lifted));
        // Long after the crossfade, but not after the delay has emptied.
        auto all = played(i.playing(), 512, size);
        if (how == Lifted::by_load_then_changed)
            lifted[0].trim_db = -1;
        if (how != Lifted::by_load)
            require(i.core.set_outputs(lifted).empty(), "settings refused");
        const auto more = played(i.playing(), 6000, size);
        for (std::size_t c = 0; c < 4; ++c)
            all[c].insert(all[c].end(), more[c].begin(), more[c].end());
        return all;
    };
    for (const auto& [before, after] :
         std::vector<std::array<double, 2>>{{50, 0}, {0, 50}, {50, 50}, {15, 35}, {35, 15}})
        for (const auto how : {Lifted::by_load, Lifted::by_user, Lifted::by_load_then_changed}) {
            const auto what = " from " + std::to_string(before) + " to " + std::to_string(after) +
                              " ms, " + std::to_string(static_cast<int>(how));
            // The new filter plays nothing for a constant input, so anything
            // heard is the one before.
            const auto all = run(before, after, how, quiet, 512);
            require(peak(all[0]) <= 1 / 256.f && peak(all[2]) == 0,
                    "the delay played the filter before" + what);
            require(peak(all[1]) == 1, "nothing played" + what);
            // One that is heard shows the frame the mute goes at.
            const auto audible = run(before, after, how, straight(.5f), 512);
            require(audible[0].front() == 0 && audible[0].back() > .4f, "still muted" + what);
            for (const std::size_t size : {std::size_t{37}, std::size_t{1}})
                require(run(before, after, how, straight(.5f), size) == audible,
                        "by the callback's size" + what);
        }
}

// The next load is held to what plays then, not to a mute of long ago; an
// inverted output keeps its polarity, though not its level, until the filter
// before has gone; and a reset leaves nothing to wait for.
void lifted_afresh() {
    Instance i(four, 256);
    i.load(state(straight(), Outputs{muted()}));
    settled(i.playing());
    i.load(state(straight(.5f), Outputs{{}}));
    require(settled(i.playing()) == Levels({.5f, .5f, .5f, .5f}), "the first mute");
    auto inverted = trimmed(20 * std::log10(.5));
    inverted.inverted = true;
    HostOutputSettings same_level;
    same_level.inverted = true;
    i.load(state(straight(), Outputs{inverted, same_level}));
    // One block of warm-up, at 256 frames of Latency.
    const auto all = played(i.playing(), 256, 64);
    require(level(all[0].back()) == .25f &&
                std::ranges::all_of(all[0], [](float v) { return level(v) >= .25f; }) &&
                std::ranges::all_of(all[1], [](float v) { return level(v) == .5f; }),
            "the filter before lost its polarity or its level");
    require(settled(i.playing()) == Levels({-.5f, -1, 1, 1}), "the polarity");

    Instance again;
    again.load(state(straight(), Outputs{muted()}));
    settled(again.playing());
    again.load(state(straight(.5f), Outputs{{}}));
    heard(again.playing(), 100);
    again.playing().reset();
    require(first_frame(again.playing()) == Levels({.5f, .5f, .5f, .5f}),
            "a ramp or a mute after a reset");
}

// The filter that plays, with other settings: it plays on, so they start at
// once, as the user's own do.
void lifted_from_the_same_filter() {
    Instance i(four, 256);
    i.load(state(straight(), Outputs{muted()}, true));
    i.playing().set_bypass(true);
    require(settled(i.playing()) == Levels({0, 0, 0, 0}), "the box");
    const auto before = i.playing().publications();
    i.load(state(straight(), Outputs{{}}, false));
    require(i.playing().publications() == before, "the filter was replaced");
    require(heard(i.playing()) == Levels({1, 1, 1, 1}), "the box stayed on");
    i.playing().set_bypass(false);
    require(heard(i.playing()) == Levels({1, 1, 1, 1}), "the mute stayed");
}

// Two loads at once, and a change by the user, before the first filter is
// heard alone: no output gets louder until the last one is.
void lifted_after_several() {
    // The second arrives while the first fades in, or while it still waits
    // (EDGE-4): it then takes its place, and the filter before both plays on.
    for (const bool fades : {true, false}) {
        Instance i(four, 4096);
        i.load(state(straight()));
        settled(i.playing());
        // The first mutes output 1, which its own filter needs; the second
        // lifts that, and the user a trim of output 2.
        i.load(state(straight(.5f), Outputs{muted(), trimmed(-20)}));
        const std::size_t first = fades ? 4096 + 128 : 1024;
        played(i.playing(), first, 128);
        i.load(state(straight(.25f), Outputs{{}, trimmed(-20)}));
        require(i.core.set_outputs({{}, {}}).empty(), "settings refused");
        // Until the second begins its crossfade.
        const auto all = played(i.playing(), fades ? 128 + 4096 : 4096, 128);
        const std::vector<float> until(all[0].begin() + 64, all[0].end());
        require(peak(until) == 0, "a mute was lifted while its own filter played");
        played(i.playing(), 4096, 512);
        require(heard(i.playing()) == Levels({.25f, .25f, .25f, .25f}), "the last settings");
    }
}

// The audio thread may take a new filter before the load that brought it
// returns: its settings are in place. A load that fails or is overtaken puts
// the ones before back.
void at_the_handover() {
    Instance i;
    i.load(state(straight()));
    const auto quarter = trimmed(20 * std::log10(.25));
    require(i.core.set_outputs({{}, muted(), quarter}).empty(), "settings refused");
    const Levels before{1, 0, .25f, 1}, after{0, .5f, .5f, .5f};
    require(settled(i.playing()) == before, "the settings before");
    const auto load = [&](const std::function<void()>& instead) {
        i.core.filter.load(
            state(straight(.5f), Outputs{muted()}, true), four,
            [&](const HostPlayback& p) {
                if (instead)
                    instead();
                i.playing().play(p);
                require(settled(i.playing()) == after, "a setting was late");
            },
            {}, &i.playing());
    };
    int refused = 0;
    try {
        load([] { throw std::runtime_error("no memory for the test"); });
    } catch (const std::invalid_argument&) {
        ++refused;
    }
    require(refused == 1 && settled(i.playing()) == before, "a failed load left its settings");
    try {
        load([] { throw SupersededRequest(); });
    } catch (const SupersededRequest&) {
        ++refused;
    }
    require(refused == 2 && settled(i.playing()) == before, "an overtaken load left its settings");
    // Nothing unfiltered is heard under a box the load brought and took away.
    HostProcessor& p = i.playing();
    p.set_bypass(true);
    require(settled(p) == before, "the box stayed on");
    p.set_bypass(false);
    load({});
    require(settled(i.playing()) == after, "the settings after");
}

// A filter that comes with another Latency plays in a processor of its own:
// the one before keeps its mute until it is replaced (PERF-72).
void lifted_with_a_latency() {
    Instance i;
    i.load(state(straight(), Outputs{muted()}));
    require(settled(i.playing()) == Levels({0, 1, 1, 1}), "the mute");
    auto next = state(straight(.5f), Outputs{{}});
    next.settings = at_latency(256);
    Levels last;
    const auto done =
        i.core.install(std::move(next), {}, four, {.max_frames = 512},
                       [&](std::unique_ptr<HostProcessor> built, const auto&) noexcept {
                           last = settled(i.playing());
                           i.core.playing.offer(std::move(built));
                       });
    require(done.restarted && last == Levels({0, 1, 1, 1}),
            "the processor to be replaced lost its mute");
    require(settled(i.playing()) == Levels({.5f, .5f, .5f, .5f}), "the new processor's settings");
}

// Settings kept for a filter that feeds its outputs differently are named.
void another_routing() {
    Instance i;
    i.load(state(crossover()));
    i.load(state(straight()));
    require(i.core.filter.outputs_note().empty(), "a note with nothing adjusted");
    require(i.core.set_outputs({muted(), {}, {}, {}, {}, trimmed(-3)}).empty(), "refused");
    i.load(state(straight(.5f)));
    require(i.core.filter.outputs_note().empty(), "a note for the same routes");
    i.load(state(crossover()));
    require(i.core.filter.outputs_note() ==
                "The speaker settings stay as they were (Out 1: muted; Out 6: \u22123.0 dB). This "
                "filter feeds its outputs differently, so check them.",
            i.core.filter.outputs_note());
    i.core.filter.outputs_note_read();
    // A route of no gain feeds nothing.
    auto same = crossover();
    same.paths[0].inputs.push_back({3, 0});
    i.load(state(std::move(same)));
    require(i.core.filter.outputs_note().empty(), "a route of no gain");
    i.load(HostState{});
    require(i.core.filter.outputs_note().empty(), "a note without a filter");
    i.load(state(crossover()));
    require(!i.core.filter.outputs_note().empty(), "the first filter after none");
}

// "Never play unfiltered sound": with a filter, without one, and in words.
void never_unfiltered() {
    Instance i;
    require(settled(i.playing()) == Levels(4, 1), "an empty instance passes its input");
    require(i.core.set_never_unfiltered(true).empty(), "the box was refused");
    require(settled(i.playing()) == Levels(4, 0), "an empty instance with the box ticked");
    const auto rule = [&] { return dry_signal_rule(i.core.filter, four); };
    require(rule() == HostDrySignal::chosen, "the reason without a filter");
    const auto line = [&](bool bypassed) {
        return host_status(i.core.filter, four, true, i.settings, bypassed).text;
    };
    require_text(line(false), "No filter: silent, as you chose never to play unfiltered sound.");
    i.core.stop(true);
    require(i.core.start(four, 512, i.settings, false) && first_frame(i.playing()) == Levels(4, 0),
            "a new start without a filter");
    require_text(i.log(), "You chose never to play unfiltered sound, so Convolver plays silence.");
    // Loading a state without a filter publishes a new processor's worth.
    i.load(HostState{});
    require(settled(i.playing()) == Levels(4, 0), "an empty state");
    i.load(state(straight(.5f)));
    i.playing().set_bypass(true);
    require(settled(i.playing()) == Levels(4, 0) && rule() == HostDrySignal::chosen, "bypass");
    require(line(true) == "Bypassed: silent, as you chose never to play unfiltered sound.",
            line(true));
    i.playing().set_bypass(false);
    i.playing().set_mix(.25);
    require(settled(i.playing()) == Levels(4, .5f), "Mix");
    i.load(state(crossover()));
    require(rule() == HostDrySignal::filter_routes, "the filter's own reason comes first");
    i.load(state(straight(.5f)));
    require(i.core.set_never_unfiltered(false).empty() &&
                settled(i.playing()) == Levels(4, .875f) && rule() == HostDrySignal::present,
            "unticked");
    i.load(HostState{});
    require(settled(i.playing()) == Levels(4, 1), "an empty instance, unticked");
}

// Without a filter the box is a straight ramp to silence and back, whatever
// Mix, so it is never louder than the input.
void ramp_without_a_filter() {
    for (const double mix : {1., .5, 0.}) {
        Instance i;
        i.playing().set_mix(mix);
        settled(i.playing());
        for (const bool on : {true, false}) {
            require(i.core.set_never_unfiltered(on).empty(), "the box was refused");
            for (int t = 1; t <= 80; ++t) {
                const double share = std::min(t, 64) / 64.;
                const double expected = on ? 1 - share : share;
                require(std::abs(heard(i.playing(), 1)[2] - expected) < 1e-5,
                        "the ramp at Mix " + std::to_string(mix));
            }
        }
    }
}

// What a project holds: nothing new until something is set, then all of it
// but solo, neutral settings included; the box as it was set.
void what_is_saved() {
    Instance i;
    i.load(state(straight()));
    const auto today = saved(i.core.filter);
    require(version(today) == 1 && today == encode_host_state(HostState{straight()}),
            "nothing set is saved as before");
    i.core.set_soloed({1});
    require(saved(i.core.filter) == today, "a solo is saved");
    const Outputs mine{{"Left treble", -2.5, 1.25, true, false}, muted()};
    require(i.core.set_outputs(mine).empty(), "settings refused");
    const auto bytes = saved(i.core.filter);
    auto read = decode_host_state(bytes);
    require(version(bytes) == 7 && read.outputs == mine && !read.never_unfiltered &&
                same_configuration(*read.configuration, straight()),
            "the settings with their filter");
    // Opened and saved again, untouched, they are still there.
    Instance other;
    other.load(std::move(read));
    require(saved(other.core.filter) == bytes && other.core.filter.outputs().soloed.empty(),
            "opened and saved again");
    // Neutral again is recorded, so that a preset of it restores neutral.
    require(i.core.set_outputs({}).empty() && i.core.set_never_unfiltered(false).empty(),
            "neutral refused");
    read = decode_host_state(saved(i.core.filter));
    require(read.outputs == Outputs(1) && read.never_unfiltered == false, "neutral, unticked");
    require(i.core.set_never_unfiltered(true).empty(), "the box was refused");
    auto reopened = decode_host_state(saved(i.core.filter));
    for (int n = 0; n < 2; ++n) { // The box is not touched.
        Instance next;
        next.load(std::move(reopened));
        reopened = decode_host_state(saved(next.core.filter));
        require(reopened.never_unfiltered == true, "the box did not survive a project");
    }
    // Neither do they need a filter, and a failed load keeps them.
    Instance empty;
    require(empty.core.set_outputs(mine).empty() && empty.core.set_never_unfiltered(true).empty(),
            "settings without a filter");
    read = decode_host_state(saved(empty.core.filter));
    require(!read.configuration && read.outputs == mine && read.never_unfiltered == true,
            "saved without a filter");
    empty.core.refuse(false);
    read = decode_host_state(saved(empty.core.filter));
    require(read.failed && read.outputs == mine, "saved after a failed load");
}

// PLUG-12: what is accepted can always be saved.
void sizes() {
    const auto host = HostLayout{48000, 1, 1};
    const auto taps = [](std::size_t n, float value) {
        return Configuration{
            48000, 1, 1, 0, {}, {}, {{std::vector<float>(n, value), {{0, 1}}, {{0, 1}}}}};
    };
    const auto alone = encoded_host_state_size(HostState{taps(1, .1f)}) - 4;
    const auto most = (max_host_state_bytes - host_settings_room_bytes - alone) / 4;
    HostFilter f(16);
    f.load(HostState{taps(most, .1f)}, host); // The largest 1.4.99 accepts.
    const auto before = saved(f);
    const auto why = f.set_outputs({trimmed(-1)}, nullptr);
    require_text(why.problem, "the filter is too large to save");
    require(!f.set_never_unfiltered(true, nullptr).empty() && saved(f) == before,
            "a setting that could not be saved was kept");
    f.set_soloed({0}, nullptr); // Never saved, so never refused.
    // And the same filter is refused where the instance holds settings.
    HostFilter adjusted(16);
    require(adjusted.set_outputs({trimmed(-1)}, nullptr).empty(), "settings refused");
    const auto refuses = [&](HostFilter& to, HostState s, HostRequestKind kind) {
        HostRequest r;
        r.kind = kind;
        try {
            to.load(std::move(s), host, {}, r);
            return false;
        } catch (const std::invalid_argument&) {
            // Any other refusal is a failure of this test, whichever answer it wants.
            if (!to.failure() || to.failure()->kind != HostFailureKind::too_large)
                throw;
            return true;
        }
    };
    require(refuses(adjusted, HostState{taps(most, .1f)}, HostRequestKind::restore),
            "the settings held were not counted");
    require(adjusted.outputs().settings == Outputs{trimmed(-1)}, "a refusal lost the settings");
    require(!refuses(adjusted, HostState{taps(most, .1f)}, HostRequestKind::session),
            "a session counted settings it does not keep");
    // EDGE-12: one that fits only with its samples packed is accepted, with
    // settings and, as it must open again, without them.
    const auto packed = taps(20U * 1024 * 1024, .5f);
    require(!refuses(f, state(packed, Outputs{trimmed(-1)}), HostRequestKind::restore) &&
                !refuses(f, HostState{packed}, HostRequestKind::session),
            "a filter that fits only packed");
}

// Each value past its range is refused with the range and what to do.
void refusals() {
    HostFilter f(16);
    const auto refused = [&](HostOutputSettings o) {
        const auto why = f.set_outputs({{}, std::move(o)}, nullptr);
        require(!why.problem.empty() && !why.fix.empty() && !f.outputs().settings,
                "a value out of range was taken");
        return why.problem + " " + why.cause + " " + why.fix;
    };
    require(
        refused(trimmed(2)) ==
            "the trim of Out 2 must be from \u221224.0 dB to 0.0 dB Trim only lowers a "
            "speaker. To raise this one by 2.0 dB, lower the others by 2.0 dB and raise Gain, in "
            "Manual, by 2.0 dB.",
        "a positive trim: " + refused(trimmed(2)));
    require_text(refused(trimmed(-24.1)), "the trim of Out 2");
    require_text(refused(trimmed(std::nan(""))), "the trim of Out 2");
    for (const double ms : {-.1, 50.1, std::nan("")})
        require_text(refused({"", 0, ms, false, false}), "the delay of Out 2 must be from 0 to 50");
    require_text(refused({std::string(65, 'x'), 0, 0, false, false}), "the name of Out 2");
    require_text(refused({"two\nlines", 0, 0, false, false}), "the name of Out 2");
    require_text(f.set_outputs(Outputs(257, muted()), nullptr).problem, "1 to 256 outputs");
    require(f.set_outputs({{"", -24, 50, false, false}, {std::string(64, 'x'), 0, 0, true, true}},
                          nullptr)
                .empty(),
            "values at their ends");
}

// The log has a line for each change, and the report lists what is in force.
void in_words() {
    Instance i;
    i.load(state(straight()));
    i.log();
    require(i.core.set_outputs({{"Left treble", -2, .46, true, false}, muted()}).empty(),
            "settings refused");
    require(i.log() == "Out 1, Left treble: \u22122.0 dB, 0.46 ms (22 samples), inverted. "
                       "Out 2: muted.\n",
            "a change in the log");
    require(i.core.set_outputs({{"Left treble", -2, .46, true, false}}).empty(), "refused");
    require(i.log() == "Out 2: neutral.\n", "back to neutral in the log");
    i.core.set_soloed({0});
    require(i.core.set_never_unfiltered(true).empty(), "the box was refused");
    require(i.log() == "Soloed: Out 1, Left treble. Every other output is silent.\n"
                       "Never play unfiltered sound: on.\n",
            "solo and the box in the log");
    i.core.set_soloed({});
    require(!i.core.set_outputs({trimmed(1)}).empty() && i.log() == "Solo cleared.\n",
            "a refused change was logged");
    i.core.set_soloed({1});
    require(i.core.set_outputs({trimmed(-1), {}, {}, {}, {}, muted("Sub")}).empty(), "refused");
    HostReportFacts facts;
    facts.format = "Test";
    facts.host = four;
    const auto row = [&](const std::string& name) {
        const auto report = host_report(i.core.filter, facts);
        for (const auto& [label, text] : report.reference)
            if (label == name)
                return text;
        return std::string();
    };
    require(row("Speaker settings") == "Out 1: \u22121.0 dB" &&
                row("Speaker settings not used by this filter") == "Out 6, Sub: muted" &&
                row("Solo") == "Out 2; every other output is silent, in exports too" &&
                row("Never play unfiltered sound") == "on",
            "the report: " + row("Speaker settings"));
    i.log();
    require(i.core.start(four, 512, i.settings, false), "the instance did not start");
    require_text(i.log(), " Speaker settings: Out 1: \u22121.0 dB; Out 6, Sub: muted. Soloed: "
                          "Out 2. Every other output is silent. Never play unfiltered sound is "
                          "on.");
    Instance plain;
    plain.load(state(straight()));
    const auto reference = host_report(plain.core.filter, facts).reference;
    require(!has(plain.log(), "peaker settings") &&
                std::ranges::none_of(reference,
                                     [](const auto& r) { return has(r.first, "Speaker sett"); }),
            "words for settings nobody made");
}

// What a window's edits do, each to the settings held when it arrives.
void window_edits() {
    using Kind = OutputEdit::Kind;
    Instance i;
    i.load(state(straight()));
    const auto edit = [&](OutputEdit e) { return i.core.edit_outputs(e); };
    const auto changed = [](const OutputEdited& e) { return e.refused.empty() && e.project; };
    const auto unchanged = [](const OutputEdited& e) { return e.refused.empty() && !e.project; };
    // What is neutral already does not count as adjusting an output.
    for (const auto kind :
         {Kind::mute, Kind::polarity, Kind::trim, Kind::delay, Kind::name, Kind::reset,
          Kind::reset_all, Kind::solo, Kind::clear_solo, Kind::protect, Kind::note_read})
        require(unchanged(edit({kind, 2})), "an edit that changes nothing");
    require(i.core.filter.outputs() == HostOutputs{}, "nothing was adjusted");

    require(changed(edit({Kind::mute, 1, true})) && changed(edit({Kind::trim, 0, false, -6})) &&
                changed(edit({Kind::polarity, 3, true})) &&
                changed(edit({Kind::name, 3, false, 0, "Right treble"})),
            "edits");
    require_text(i.log(), "Out 4, Right treble: inverted.");
    const auto half = level(std::pow(10.F, -.3F));
    require(settled(i.playing()) == Levels({half, 0, 1, -1}), "the edits play");
    // Named, not written inside the checks: GCC 15 warns falsely of a dangling
    // pointer to a list built there.
    HostOutputSettings delayed, inverted;
    delayed.delay_ms = 1;
    inverted.name = "Right treble";
    inverted.inverted = true;
    const Outputs each{trimmed(-6), muted(), delayed, inverted};
    require(changed(edit({Kind::delay, 2, false, 1})) && i.core.filter.outputs().settings == each,
            "each keeps the others");

    // Solo is not the project's.
    require(unchanged(edit({Kind::solo, 3, true})) && unchanged(edit({Kind::solo, 1, true})) &&
                i.core.filter.outputs().soloed == std::vector<std::size_t>{1, 3},
            "two soloed");
    require(settled(i.playing()) == Levels({0, 0, 0, -1}), "a muted output stays silent soloed");
    require(unchanged(edit({Kind::solo, 3, false})) &&
                i.core.filter.outputs().soloed == std::vector<std::size_t>{1},
            "one solo ended");
    require(unchanged(edit({Kind::clear_solo})) && i.core.filter.outputs().soloed.empty(),
            "every solo ended");

    // Refused, changing nothing.
    const auto before = i.core.filter.outputs();
    for (const auto& e : std::vector<OutputEdit>{{Kind::trim, 0, false, 1},
                                                 {Kind::trim, 0, false, std::nan("")},
                                                 {Kind::delay, 0, false, 51},
                                                 {Kind::name, 0, false, 0, "a\nb"},
                                                 {Kind::mute, max_host_outputs, true}}) {
        const auto done = edit(e);
        require(!done.refused.empty() && !done.refused.fix.empty() && !done.project,
                "an edit out of range");
    }
    require(i.core.filter.outputs() == before, "a refused edit changed something");

    // Reset keeps the names, and that the project was adjusted.
    require(changed(edit({Kind::reset, 1})) && !(*i.core.filter.outputs().settings)[1].muted &&
                (*i.core.filter.outputs().settings)[0] == trimmed(-6),
            "one output reset");
    require(changed(edit({Kind::reset_all})), "all reset");
    HostOutputSettings name;
    name.name = "Right treble";
    const Outputs named{{}, {}, {}, name}, neutral{{}};
    require(i.core.filter.outputs().settings == named && settled(i.playing()) == Levels(4, 1),
            "a name outlives a reset");
    require(changed(edit({Kind::name, 3})) && i.core.filter.outputs().settings == neutral &&
                version(saved(i.core.filter)) == 7,
            "neutral again, and saved so");

    // The box, and a load's note.
    require(changed(edit({Kind::protect, 0, true})) && unchanged(edit({Kind::protect, 0, true})) &&
                changed(edit({Kind::protect})) && i.core.filter.outputs().never_unfiltered == false,
            "the box");
    require(changed(edit({Kind::mute, 0, true})), "a mute");
    i.load(state(straight(), Outputs{{}}));
    const auto revision = i.core.filter.revision();
    require(!i.core.filter.outputs_note().empty() && unchanged(edit({Kind::note_read})) &&
                i.core.filter.outputs_note().empty() && i.core.filter.revision() != revision,
            "a note read");
}

// An edit as the Audio Unit's window sends it.
void encoded_edits() {
    const OutputEdit edit{OutputEdit::Kind::delay, 255, true, 12.5, "Left"};
    const auto bytes = encode_output_edit(edit);
    require(decode_output_edit(bytes) == edit &&
                decode_output_edit(encode_output_edit({})) == OutputEdit{},
            "an edit does not read back");
    for (std::size_t n = 0; n + 4 < bytes.size(); ++n)
        require(!decode_output_edit(std::string_view(bytes).substr(0, n)), "an edit cut short");
    const auto with = [&](std::size_t at, char value) {
        auto other = bytes;
        other[at] = value;
        return decode_output_edit(other).has_value();
    };
    require(!with(0, 2) && !with(1, 11) && !with(1, '\xff') && !with(2, 2) && !with(4, 1) &&
                !with(10, 1),
            "a damaged edit was read");
    require(!decode_output_edit(bytes + std::string(max_output_name_bytes, 'x')),
            "a name too long was read");
}
} // namespace

int main(int argc, char** argv) {
    const auto failed = convolver::test::run_selected(
        {
            {"one_output", one_output},
            {"every_processor_has_them", every_processor_has_them},
            {"what_a_load_changes", what_a_load_changes},
            {"a_refused_load", a_refused_load},
            {"lifted_with_the_filter", lifted_with_the_filter},
            {"lifted_with_a_delay", lifted_with_a_delay},
            {"lifted_afresh", lifted_afresh},
            {"lifted_from_the_same_filter", lifted_from_the_same_filter},
            {"lifted_after_several", lifted_after_several},
            {"at_the_handover", at_the_handover},
            {"lifted_with_a_latency", lifted_with_a_latency},
            {"another_routing", another_routing},
            {"never_unfiltered", never_unfiltered},
            {"ramp_without_a_filter", ramp_without_a_filter},
            {"what_is_saved", what_is_saved},
            {"sizes", sizes},
            {"refusals", refusals},
            {"in_words", in_words},
            {"window_edits", window_edits},
            {"encoded_edits", encoded_edits},
        },
        argc, argv);
    if (failed)
        return 1;
    std::cout << "output settings passed\n";
}
