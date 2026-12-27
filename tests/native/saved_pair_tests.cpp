// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-4: a pair of filters in projects and presets, through HostInstance as
// every plug-in uses it: what a restore plays from its first block, what it
// leaves playing, what a file chosen beside another filter becomes, and what is
// saved. What a processor does with the pair is native.pair's.
#include "cases.hpp"
#include "convolver/host.hpp"
#include "host_instance.hpp"
#include "host_log.hpp"
#include "host_report.hpp"
#include "require.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace convolver;
namespace {
using ::convolver::test::require;
using Kind = HostRequestKind;
constexpr HostLayout stereo{48000, 2, 2};
constexpr std::uint32_t A = 0, B = 1, C = 2, F = 5;

// `gain` on each channel, `late` frames after the input.
Configuration level(float gain, int rate = 48000, std::size_t late = 0, std::size_t channels = 2) {
    Configuration c{rate, channels, channels, 0, {}, {}, {}};
    std::vector<float> taps(late + 1);
    taps.back() = gain;
    for (std::size_t i = 0; i < channels; ++i)
        c.paths.push_back({taps, {{i, 1}}, {{i, 1}}});
    return c;
}
HostSlot slot(std::uint32_t letter, Configuration c, std::string source = {}) {
    HostSlot s;
    s.letter = letter;
    s.filter = std::make_shared<const Configuration>(std::move(c));
    s.source = std::move(source);
    return s;
}
// `quieter` than half scale at 48 kHz and, at 96 kHz, by 6 dB more.
HostSlot list_slot(std::uint32_t letter, float gain, std::string label = "a\nb.cfg") {
    HostSlot s;
    s.letter = letter;
    s.kind = HostSlotHead::Kind::list;
    HostList list;
    list.push_back(
        {1, false, false, std::move(label), std::make_shared<const Configuration>(level(gain))});
    list.push_back({2, false, false, "96.cfg",
                    std::make_shared<const Configuration>(level(gain / 2, 96000, 10))});
    s.list = std::make_shared<const HostList>(std::move(list));
    return s;
}
HostBank pair(HostSlot plays, HostSlot other) {
    HostBank b;
    b.playing = plays.letter;
    b.partner = other.letter;
    b.match_levels = true;
    b.slots.push_back(std::move(plays));
    b.slots.push_back(std::move(other));
    std::ranges::sort(b.slots, {}, &HostSlot::letter);
    return b;
}
HostBank alone(HostSlot s) {
    HostBank b;
    b.playing = s.letter;
    b.delays_known = s.delay_ms != 0;
    b.slots.push_back(std::move(s));
    return b;
}
HostState state(HostBank b, std::string name = {}) {
    HostState s;
    s.bank = std::make_shared<const HostBank>(std::move(b));
    s.preset_name = std::move(name);
    return s;
}
HostState state(Configuration c, std::string name = {}) {
    HostState s;
    s.configuration = std::move(c);
    s.preset_name = std::move(name);
    return s;
}
bool near_db(double value, double expected, double within = .1) {
    return std::abs(20 * std::log10(std::abs(value) / std::abs(expected))) < within;
}

// An instance playing, driven as VST3 and the Audio Unit do.
struct Instance {
    HostInstance core{16, "Test #1"};
    HostSettings settings;
    HostLayout host;
    std::vector<float> last; // The first output of the last call.
    explicit Instance(HostSettings chosen = {}, const HostLayout& layout = stereo)
        : settings(chosen), host(layout) {
        start(layout);
    }
    void start(const HostLayout& layout) {
        host = layout;
        core.stop(true);
        require(core.start(layout, 512, settings, false), "the instance did not start");
    }
    HostChange load(HostState s, HostRequest r) {
        const auto kind = r.kind;
        const auto done = core.install(std::move(s), r, host);
        core.log_accepted(done, host, kind, settings, false);
        return done.change;
    }
    HostChange load(HostState s, Kind kind = Kind::restore) {
        HostRequest r;
        r.kind = kind;
        return load(std::move(s), r);
    }
    HostChange choose(HostState s, const std::string& path, bool reloaded = false) {
        HostRequest r;
        r.kind = Kind::chosen_file;
        r.source = HostFilterSource::file;
        r.path = path;
        r.reloaded = reloaded;
        return load(std::move(s), r);
    }
    HostFilter& filter() {
        return core.filter;
    }
    HostProcessor& playing() {
        return *core.host();
    }
    // 1 on every input; the last frame of the first output.
    float heard(std::size_t frames = 512) {
        const std::vector<float> ones(frames, 1);
        std::vector<std::vector<float>> played(host.outputs, std::vector<float>(frames));
        const std::vector<const float*> in(host.inputs, ones.data());
        std::vector<float*> out;
        for (auto& c : played)
            out.push_back(c.data());
        require(playing().process(in, out, frames), "a call was refused");
        core.settling.played();
        last = played[0];
        return last.back();
    }
    // What the adapter gives the processor on the audio thread.
    void give(const HostSettings& s) {
        settings = s;
        playing().set_gain_db(s.gain_db);
        playing().set_mix(s.mix);
        playing().set_gain_mode(s.gain_mode);
    }
    float settled() {
        for (int i = 0; i < 12; ++i)
            heard();
        return heard();
    }
    // The filter not heard now, once it is.
    float other() {
        require(playing().select(1 - playing().playing_slot()), "there is no other filter");
        return settled();
    }
    std::vector<std::byte> saved() {
        return encode_host_state(core.filter.snapshot().view());
    }
    HostBank bank() {
        const auto s = decode_host_state(saved());
        require(s.bank != nullptr, "no bank was saved");
        return *s.bank;
    }
    std::string log() {
        std::string all;
        for (const auto& [line, problem] : core.lines.take())
            all += line + "\n";
        return all;
    }
};
void require_text(const std::string& text, const std::string& part) {
    require(text.find(part) != std::string::npos, "missing \"" + part + "\" in: " + text);
}
HostSettings with_gain(double db, GainMode mode = GainMode::set, std::size_t latency = 0) {
    HostSettings s;
    s.gain_db = db;
    s.gain_mode = mode;
    s.latency = latency;
    return s;
}
const HostSlot& in(const HostBank& b, std::uint32_t letter) {
    const auto found = std::ranges::find(b.slots, letter, &HostSlot::letter);
    require(found != b.slots.end(), "a slot is missing");
    return *found;
}

// Everything a comparison holds comes back as it was saved, byte for byte, and
// what a state leaves out is worked out once.
void round_trip() {
    auto first = slot(C, level(.5f), "reference.cfg"), second = slot(F, level(.25f, 48000, 48));
    first.reference = true;
    first.name = "Before";
    first.offset_db = -2.5;
    first.delay_ms = 1;
    second.name = "Old preset";
    second.preset_name = true;
    second.source = "corrected.cfg";
    for (const auto measured : {false, true}) {
        auto b = pair(second, first);
        b.match_timing = b.delays_known = true;
        if (measured)
            for (auto& s : b.slots)
                s.loudness = {{HostLoudness::State::measured, -3}};
        Instance i;
        i.load(state(b, "Living room"));
        const auto given = encode_host_state(state(b, "Living room")), once = i.saved();
        require(!measured || once == given, "what was saved is not what was restored");
        Instance again;
        again.load(decode_host_state(once), Kind::session);
        require(again.saved() == once, "the project changed when it was opened again");
        const auto kept = i.bank();
        require(static_cast<const HostBankHead&>(kept) == b && kept.slots.size() == 2 &&
                    static_cast<const HostSlotHead&>(kept.slots[0]) == b.slots[0] &&
                    static_cast<const HostSlotHead&>(kept.slots[1]) == b.slots[1],
                "a field of the comparison was lost");
        require(kept.slots[0].loudness.at(0).state == HostLoudness::State::measured,
                "the loudness was not kept");
        require(i.filter().accepted().preset == "Living room" &&
                    filter_file_name(i.filter().accepted()) == "corrected.cfg",
                "the names shown");
    }
}

// The two are as loud as each other from the first block, whatever the state
// left out and however it arrived, at the Gain it is opened with.
void matched_from_the_first_block() {
    const std::array settings{with_gain(0), with_gain(-9), with_gain(6, GainMode::estimate),
                              with_gain(0, GainMode::no_clipping),
                              with_gain(-3, GainMode::set, 256)};
    for (const auto& s : settings)
        for (const auto plays : {A, B}) {
            // 12 dB apart, of which 2 dB is B's own; the louder is turned down.
            auto a = slot(A, level(.25f)), b = slot(B, level(1));
            b.offset_db = -2;
            const auto both = plays == A ? pair(a, b) : pair(b, a);
            // Opened by a project, by a preset while another filter plays, and
            // by a start of the host.
            for (const int way : {0, 1, 2}) {
                Instance i(s);
                if (way == 1) {
                    i.load(state(level(.1f)));
                    i.settled();
                }
                i.load(state(both), way == 0 ? Kind::session : Kind::restore);
                if (way == 2)
                    i.start(stereo);
                // The Latency, then the filter; a preset is heard once ready.
                const double first = way == 1 ? i.settled() : i.heard();
                const double other = i.other();
                require(near_db(first, other), "the two are not as loud: " + std::to_string(first) +
                                                   " and " + std::to_string(other));
                if (s.gain_mode == GainMode::set)
                    require(near_db(first, .25 * std::pow(10., s.gain_db / 20)),
                            "the louder was not turned down to the quieter");
            }
        }
    // Without Match levels each plays as it is.
    auto as_is = pair(slot(A, level(.25f)), slot(B, level(1)));
    as_is.match_levels = false;
    Instance i;
    i.load(state(as_is));
    require(near_db(i.settled(), .25) && near_db(i.other(), 1), "levels not matched");
}

// jrp, 26 December 2026: restoring the comparison that plays interrupts
// nothing, whichever of the two it says plays.
void restored_while_it_plays() {
    Instance i;
    auto b = pair(slot(A, level(.5f)), slot(B, level(1, 48000, 100)));
    i.load(state(b));
    i.settled();
    const auto before = i.playing().publications();
    const auto engine = i.core.host();
    // With the settings in use, as VST3 and the Audio Unit save them.
    const auto with_settings = [&] {
        auto s = state(b);
        s.settings = i.settings;
        return s;
    };
    i.load(state(b));
    std::swap(b.playing, *b.partner);
    i.load(with_settings());
    require(i.playing().publications() == before && i.core.host() == engine,
            "a filter that plays was built again");
    // B has heard everything, so the switch is over in one crossfade.
    i.heard();
    require(near_db(i.last.back(), .5) && i.playing().playing_slot() == 1, "the other plays");
    require(i.bank().playing == B && i.filter().slot().letter == B &&
                i.filter().partner()->letter == A,
            "what plays was not kept");
    // One new filter: the one that stays is not built again, whether it plays.
    b.slots[1] = slot(B, level(.75f));
    i.load(state(b));
    require(i.playing().publications() == before + 1, "both were built again");
    i.settled();
    b.slots[0] = slot(A, level(.7f));
    i.load(state(b));
    require(near_db(i.settled(), .7) && near_db(i.other(), .7), "a new filter beside it");
    // The other way round in the letters: nothing to build either.
    const auto now = i.playing().publications();
    std::swap(b.slots[0].filter, b.slots[1].filter);
    std::swap(b.playing, *b.partner);
    i.load(with_settings());
    require(i.playing().publications() == now, "the same two in other slots were built again");
    // A project being opened keeps nothing of what plays.
    i.load(state(b), Kind::session);
    require(i.playing().publications() > now, "a project kept what played");
    // One filter alone empties the other's place.
    i.load(state(level(.7f)));
    require(!i.filter().partner() && !i.playing().select(1 - i.playing().playing_slot()),
            "the comparison stayed");
    require(near_db(i.settled(), .7) && !decode_host_state(i.saved()).bank, "one filter alone");
}

// What a restore brings beside its filters is for the filter it chooses. The one
// that plays until then never takes it, whether the other is ready at once, still
// warming up, alone or held by a pair that has not been heard.
void settings_wait_for_their_filter() {
    // A tail of half a second, so that a wait is long.
    const auto lasting = [](float gain) {
        auto c = level(gain, 48000, 24000);
        for (auto& p : c.paths)
            std::swap(p.impulse.front(), p.impulse.back());
        for (auto& p : c.paths)
            p.impulse.back() = 1e-7f;
        return c;
    };
    const auto both = [&](float a, float b, std::uint32_t plays) {
        auto x = slot(A, lasting(a)), y = slot(B, lasting(b));
        auto p = plays == A ? pair(x, y) : pair(y, x);
        p.match_levels = false;
        return p;
    };
    // What plays goes on as it was; then the loudest sample while the host
    // gives the settings `s` brings, and what is heard in the end.
    const auto expect = [](Instance& i, HostState s, const HostSettings& given, double loudest,
                           double then, const std::string& what) {
        const float was = i.heard();
        i.load(std::move(s));
        i.give(given);
        i.heard();
        require(std::ranges::all_of(i.last, [&](float v) { return v == was; }),
                what + ": what plays changed at once");
        double peak = 0;
        for (int n = 0; n < 60; ++n) {
            i.heard();
            for (const float v : i.last)
                peak = std::max(peak, std::abs(double(v)));
        }
        require(peak < loudest * 1.001 && near_db(i.last.back(), then, .01),
                what + ": as loud as " + std::to_string(peak) + ", then " +
                    std::to_string(i.last.back()));
    };
    const auto louder = with_gain(12);
    const double more = std::pow(10., 12 / 20.);
    const auto play = [](Instance& i, int blocks) {
        for (int n = 0; n < blocks; ++n)
            i.heard();
    };
    for (const bool warm : {true, false}) { // B is ready, or still warming up.
        const auto played = [&](HostBank b, std::optional<bool> muted = {}) {
            auto i = std::make_unique<Instance>();
            if (!warm) {
                i->load(state(lasting(.5f)));
                play(*i, 60);
            }
            auto s = state(std::move(b));
            if (muted) {
                HostOutputSettings o;
                o.muted = *muted;
                s.outputs = {o, o};
            }
            i->load(std::move(s));
            play(*i, 5);
            return i;
        };
        const auto when = warm ? "" : " while it warms up";
        auto i = played(both(.5f, .1f, A));
        auto s = state(both(.5f, .1f, B));
        s.settings = louder;
        expect(*i, s, louder, .5, .1 * more, std::string("a switch with Gain") + when);
        // Again, with the settings in use: nothing but the switch.
        i->settled();
        const auto before = i->playing().publications();
        s = state(both(.5f, .1f, A));
        s.settings = louder;
        i->load(s);
        i->give(louder);
        i->heard();
        i->heard();
        require(i->playing().publications() == before && near_db(i->last.back(), .5 * more, .01),
                std::string("a switch alone") + when);
        // The settings come some other way (LV2).
        i = played(both(.5f, .1f, A));
        expect(*i, state(both(.5f, .1f, B)), louder, .5, .1 * more,
               std::string("a switch with settings of the host's") + when);
        i = played(both(.5f, .1f, A));
        s = state(lasting(.1f));
        s.settings = louder;
        expect(*i, s, louder, .5, .1 * more, std::string("the other alone") + when);
        i = played(both(.5f, .1f, A), true);
        s = state(both(.5f, .1f, B));
        s.settings = i->settings;
        s.outputs = std::vector<HostOutputSettings>(2);
        expect(*i, s, i->settings, .1, .1, std::string("outputs no longer muted") + when);
        // The own level of the filter that plays, and what matching makes of it.
        auto quiet = both(.5f, .1f, A);
        quiet.slots[0].offset_db = -40;
        i = played(quiet);
        s = state(both(.5f, .1f, B));
        s.settings = i->settings;
        expect(*i, s, i->settings, .1, .1, std::string("another offset") + when);
        quiet = both(.5f, .1f, A);
        quiet.match_levels = true;
        quiet.slots[1].offset_db = -40;
        i = played(quiet);
        expect(*i, s, i->settings, .1, .1, std::string("levels no longer matched") + when);
        i = played(quiet);
        s.bank = std::make_shared<const HostBank>([&] {
            auto b = both(.5f, .1f, B);
            b.match_levels = true;
            return b;
        }());
        expect(*i, s, i->settings, .1, .1, std::string("matched to another offset") + when);
    }
    // A second pair with one of the first, which nobody has heard yet.
    Instance i;
    i.load(state(lasting(.5f)));
    play(i, 60);
    auto s = state(both(.1f, .05f, A));
    s.settings = i.settings;
    i.load(s);
    i.heard();
    s = state(both(.1f, .06f, A));
    s.settings = louder;
    expect(i, s, louder, .5, .1 * more, "another pair before the first was heard");
    // Presets chosen one after the other, without settings of their own: the
    // first is not heard, and what it brought does not reach what plays.
    const auto choose_both = [&](Instance& at, HostBank first, const HostSettings* with, bool heard,
                                 double was, double then, const std::string& what) {
        auto b = first;
        std::swap(b.playing, *b.partner);
        auto one = state(std::move(first));
        if (with)
            one.settings = *with;
        at.load(std::move(one));
        if (with)
            at.give(*with);
        if (heard)
            at.heard();
        at.choose(state(std::move(b)), "/music/other.vstpreset");
        at.heard();
        require(near_db(at.last.back(), was, .01), what + " changed what plays");
        play(at, 60);
        require(near_db(at.last.back(), then, .01), what + " in the end");
    };
    const auto unmatched = both(.03f, .04f, A);
    auto matched = both(.5f, .02f, A);
    matched.match_levels = true;
    Instance again;
    again.load(state(matched));
    play(again, 5);
    for (int n = 0; n < 2; ++n) { // The same one twice.
        again.choose(state(unmatched), "/music/same.vstpreset");
        again.heard();
        require(near_db(again.last.back(), .02, .01), "a preset chosen twice");
    }
    for (const bool heard : {true, false}) {
        Instance m;
        m.load(state(matched));
        play(m, 5);
        choose_both(m, unmatched, nullptr, heard, .02, .04, "two presets without matching");
        Instance n(with_gain(-24));
        n.load(state(lasting(.5f)));
        play(n, 60);
        const auto zero = with_gain(0);
        choose_both(n, unmatched, &zero, heard, .5 * std::pow(10., -24 / 20.), .04,
                    "a preset after a project's settings");
    }
    // The one that plays until another is ready is compared with a third, at
    // another level.
    Instance k;
    k.load(state(lasting(.5f)));
    play(k, 60);
    k.load(state(both(.5f, .1f, A)));
    play(k, 5);
    s = state(both(.5f, .1f, B));
    s.settings = k.settings;
    k.load(s);
    require(k.playing().waiting_frames().value_or(0) > 0, "the other was ready");
    // Chosen again with another level for the one that plays.
    auto quieter = both(.5f, .1f, B);
    quieter.slots[0].offset_db = -20;
    k.choose(state(quieter), "/music/quieter.vstpreset");
    k.heard();
    require(near_db(k.last.back(), .5, .01), "another level for the one that plays");
    auto third = both(.5f, .2f, B);
    third.slots[0].offset_db = -40;
    s = state(third);
    s.settings = k.settings;
    expect(k, s, k.settings, .5, .2, "compared with a third at another level");
    // A new filter beside the one that is compared, whose level changes.
    auto s2 = both(.5f, .1f, A);
    s2.match_levels = true;
    s2.slots[1].offset_db = -40;
    Instance j;
    j.load(state(s2));
    play(j, 5);
    s2.slots[1].offset_db = 0;
    s2.slots[0].filter = std::make_shared<const Configuration>(lasting(.01f));
    s = state(s2);
    s.settings = j.settings;
    expect(j, s, j.settings, .01, .01, "a filter beside one whose level changes");
}

// A file chosen beside another filter takes the place of the one that plays.
void chosen_in_a_pair() {
    auto a = slot(A, level(.5f), "a.cfg"), b = slot(B, level(1), "b.cfg");
    b.offset_db = -1;
    b.reference = true;
    b.name = "Mine";
    a.delay_ms = 2;
    auto both = pair(b, a);
    both.match_timing = both.delays_known = true;
    Instance i;
    i.load(state(both, "Living room"));
    i.settled();
    const auto before = i.playing().publications();
    // The file that plays, corrected: it keeps what was said of it.
    i.choose(state(level(.8f)), "/music/b.cfg", true);
    require(i.playing().publications() == before + (i.bank().slots[0].delay_ms == 2 ? 1 : 2),
            "the filter beside it was built again");
    auto kept = i.bank();
    require(kept.playing == B && kept.partner == A && kept.match_levels && kept.match_timing,
            "the comparison changed");
    require(in(kept, B).offset_db == -1 && in(kept, B).reference && in(kept, B).name == "Mine" &&
                in(kept, B).source == "b.cfg" && in(kept, A).source == "a.cfg",
            "a reloaded file lost what was said of it");
    // Compared again: both arrive at once.
    require(kept.delays_known && in(kept, A).delay_ms == 0, "a delay of the file replaced");
    require(near_db(i.settled(), i.other()), "matched to the new file");
    require(i.filter().accepted().preset == "Living room" &&
                filter_file_name(i.filter().accepted()) == "b.cfg",
            "the names after a reload");
    i.other();
    // Another file takes only the place.
    i.choose(state(level(.3f)), "/music/new.wav");
    kept = i.bank();
    HostSlotHead expected;
    expected.letter = B;
    expected.source = "new.wav";
    require(static_cast<const HostSlotHead&>(in(kept, B)) == expected && kept.partner == A,
            "another file kept what was said of the last");
    // A preset of one filter: its name is that slot's.
    i.choose(state(level(.4f), "Garden"), "/music/garden.vstpreset");
    kept = i.bank();
    require(in(kept, B).name == "Garden" && in(kept, B).preset_name &&
                i.filter().accepted().preset == "Living room",
            "a preset's name beside another filter");
    // A preset of two replaces both.
    i.choose(state(pair(slot(C, level(.2f)), slot(F, level(.1f))), "Two"), "/music/two.vstpreset");
    kept = i.bank();
    require(kept.playing == C && kept.partner == F && i.filter().accepted().preset == "Two",
            "a comparison chosen in place of another");
    // A file that does not suit the track is refused, and nothing changes.
    const auto was = i.saved();
    const auto refused = [&](HostState s) {
        try {
            i.choose(std::move(s), "/music/other.wav");
            return false;
        } catch (const std::invalid_argument&) {
            i.core.refuse(false);
            return true;
        }
    };
    require(refused(state(level(1, 44100))), "a file for another rate was taken");
    require(i.saved() == was, "a refused file changed the comparison");
    require(near_db(i.settled(), i.other()), "a refused file changed what plays");
}

// jrp, 26 December 2026: a filter kept from a comparison plays as it did there.
void one_that_is_left() {
    auto s = slot(C, level(1), "far.cfg");
    s.offset_db = -106;
    s.delay_ms = 10;
    const double quiet = std::pow(10., -106 / 20.);
    Instance i;
    i.load(state(alone(s)));
    require(near_db(i.settled(), quiet, .01), "its own offset");
    const auto once = i.saved();
    Instance again;
    again.load(decode_host_state(once), Kind::session);
    again.heard(481);
    require(again.last[479] == 0 && near_db(again.last[480], quiet, .01) && again.saved() == once,
            "reopened with its offset and delay");
    require_text(again.log(), "Comparison: Slot C (far.cfg) plays; slot C's own level is \u2212"
                              "106.0 dB; slot C is delayed by 10.00 ms.");
    // A louder filter that joins it is turned down to it.
    auto left = in(i.bank(), C);
    left.delay_ms = 0;
    again.load(state(pair(left, slot(A, level(1)))));
    require(near_db(again.settled(), quiet, .01) && near_db(again.other(), quiet),
            "a louder filter beside it");
    // Reloaded alone it is the same filter still; another file is not.
    i.choose(state(level(.5f)), "/music/far.cfg", true);
    require(near_db(i.settled(), quiet / 2, .01) && i.filter().slot().delay_ms == 10,
            "reloaded alone");
    i.choose(state(level(.5f)), "/music/near.cfg");
    require(near_db(i.settled(), .5) && i.filter().slot().letter == C &&
                i.filter().slot().delay_ms == 0,
            "another file");
}

// A filter that does not suit the track is kept, silent if it is chosen, and
// the other plays at the level it would have beside it.
void one_does_not_suit() {
    for (const bool plays : {false, true}) {
        const auto unsuited = slot(A, level(.25f, 44100), "cd.cfg"),
                   suited = slot(B, level(1), "b.cfg");
        const auto both = plays ? pair(unsuited, suited) : pair(suited, unsuited);
        Instance i;
        i.load(state(both), Kind::session);
        const double first = i.heard(), other = i.other();
        const double suits = plays ? other : first, silent = plays ? first : other;
        require(silent == 0 && near_db(suits, .25),
                "what plays: " + std::to_string(suits) + " and " + std::to_string(silent));
        require(i.filter().kept_unsuited() == plays &&
                    i.filter().partner_unsuited().empty() == plays,
                "which one does not suit");
        const auto said = i.log();
        if (!plays)
            require_text(said, "slot A would be silent: ");
        const auto kept = i.bank();
        require(kept.playing == both.playing && kept.partner == both.partner,
                "one that does not suit was not kept");
        // At the other's rate they change places.
        i.start({44100, 2, 2});
        const double then = i.heard(), the_other = i.other();
        require((plays ? then : the_other) > 0 && (plays ? the_other : then) == 0,
                "at the other rate");
    }
    // Its level counts in every Gain mode, as if it suited.
    for (const auto mode : {GainMode::set, GainMode::estimate, GainMode::no_clipping}) {
        double heard[2] = {};
        for (const int rate : {48000, 44100}) {
            Instance i(with_gain(-3, mode));
            i.load(state(pair(slot(B, level(4)), slot(A, level(.25f, rate)))), Kind::session);
            heard[rate == 44100] = i.heard();
        }
        require(near_db(heard[1], heard[0], .01), "beside one that does not suit");
    }
    // It silences what played, not what is left when it goes.
    Instance next;
    const auto b = slot(B, level(.25f));
    next.load(state(pair(slot(A, level(.5f)), b)));
    next.settled();
    next.load(state(pair(slot(C, level(1, 96000)), b)));
    require(next.settled() == 0, "one that does not suit is heard");
    next.load(state(level(.25f)));
    require(near_db(next.settled(), .25), "the filter left stayed silent");
    next.load(state(pair(slot(A, level(.5f)), b)));
    next.load(state(pair(slot(C, level(1, 96000)), b)));
    require(next.settled() == 0 && near_db(next.other(), .25), "the filter beside it");
    // Neither suits: silence, and both stay.
    Instance i;
    i.load(state(pair(slot(A, level(1, 44100)), slot(B, level(1, 44100)))), Kind::session);
    require(i.heard() == 0 && i.other() == 0 && i.bank().slots.size() == 2, "neither suits");
}

// A list plays the entry for the host's rate on either side, matched there.
void lists_follow_the_rate() {
    auto both = pair(list_slot(A, .5f), slot(B, level(1), "b.cfg"));
    both.match_timing = both.delays_known = true; // Worked out for 48 kHz.
    Instance i;
    i.load(state(both));
    require(near_db(i.settled(), .5) && near_db(i.other(), .5), "at 48 kHz");
    auto two = pair(list_slot(A, .5f), list_slot(C, 1, "c.cfg"));
    two.match_timing = two.delays_known = true;
    two.slots[0].delay_ms = 7; // For its entry at 48 kHz only.
    for (const bool starts : {false, true}) {
        Instance fast({}, {96000, 2, 2});
        if (starts) {
            Instance slow;
            slow.load(state(two));
            const auto bytes = slow.saved();
            require(in(*decode_host_state(bytes).bank, A).delay_ms == 7, "a delay was lost");
            slow.start({96000, 2, 2});
            require(near_db(slow.heard(), .25) && near_db(slow.other(), .25),
                    "a start at another rate");
            const auto kept = slow.bank();
            require(kept.delays_known && in(kept, A).entry == 1 && in(kept, A).delay_ms == 0,
                    "a delay worked out for another rate stayed");
            continue;
        }
        fast.load(state(two));
        require(near_db(fast.settled(), .25) && near_db(fast.other(), .25) &&
                    in(fast.bank(), A).delay_ms == 0,
                "restored at another rate");
    }
}

// Match timing: the earlier filter is delayed to meet the later one, before
// anything is heard, and as long at another rate.
void timing() {
    auto both = pair(slot(A, level(1)), slot(B, level(1, 48000, 96)));
    both.match_timing = true;
    Instance i;
    i.load(state(both), Kind::session);
    i.heard();
    require(i.last[95] == 0 && near_db(i.last[96], 1), "the earlier filter was not delayed");
    const auto kept = i.bank();
    require(kept.delays_known && std::abs(in(kept, A).delay_ms - 2) < 1e-9 &&
                in(kept, B).delay_ms == 0,
            "the delay was not kept");
    // Off: nothing is delayed.
    both.match_timing = false;
    Instance off;
    off.load(state(both), Kind::session);
    off.heard();
    require(near_db(off.last[0], 1) && !off.bank().delays_known, "Match timing off");
}

// A new start, another Latency and Bypass keep both.
void starts_and_latency() {
    Instance i;
    i.load(state(pair(slot(A, level(.25f)), slot(B, level(1)))));
    i.start(stereo);
    require(near_db(i.heard(), .25) && near_db(i.other(), .25), "a new start");
    auto chosen = i.settings;
    chosen.latency = 128;
    require(i.core.change_latency(512, chosen, false, nullptr,
                                  [&](std::unique_ptr<HostProcessor> next) noexcept {
                                      i.core.playing.offer(std::move(next));
                                  }),
            "the Latency did not change");
    require(near_db(i.heard(), .25) && near_db(i.other(), .25), "another Latency");
}

// The whole state is measured before any of it is accepted.
void sizes() {
    const HostLayout mono{48000, 1, 1};
    const auto taps = [](std::size_t n) {
        return Configuration{
            48000, 1, 1, 0, {}, {}, {{std::vector<float>(n, .1f), {{0, 1}}, {{0, 1}}}}};
    };
    constexpr std::size_t half = max_host_state_bytes / 8; // Taps that fill half of it.
    HostFilter f(16);
    f.load(state(pair(slot(A, taps(half - 4096)), slot(B, taps(half - 4096)))), mono);
    const auto before = encode_host_state(f.snapshot().view());
    require(before.size() < max_host_state_bytes, "the pair does not fit");
    const auto refused = [&](HostState s, Kind kind) {
        HostRequest r;
        r.kind = kind;
        try {
            f.load(std::move(s), mono, {}, r);
            return false;
        } catch (const std::invalid_argument&) {
            return f.failure() && f.failure()->kind == HostFailureKind::too_large &&
                   encode_host_state(f.snapshot().view()) == before;
        }
    };
    require(refused(state(pair(slot(A, taps(half)), slot(B, taps(half)))), Kind::restore),
            "two that are too large together");
    // Alone it fits; beside the one that stays it does not.
    require(refused(state(taps(half + 4096)), Kind::chosen_file), "a file beside a large filter");
    require(!refused(state(taps(half + 4096)), Kind::restore), "the same filter alone");
}

// Levels at the ends of what is measured, and names that hold anything.
void hard_figures() {
    auto loud = level(1);
    for (auto& p : loud.paths) // 240 dB.
        p.impulse[0] = 1e12f;
    auto quiet = slot(B, level(1e-7f));
    Instance i;
    i.load(state(pair(slot(A, loud), quiet)));
    // One too quiet to measure is not matched: neither is turned down.
    require(near_db(i.settled(), 1e12), "a filter of 240 dB");
    const auto once = i.saved();
    require(in(i.bank(), B).loudness.at(0).state == HostLoudness::State::silent &&
                in(i.bank(), A).loudness.at(0).state == HostLoudness::State::not_measured,
            "figures past their range");
    Instance again;
    again.load(decode_host_state(once));
    require(again.saved() == once, "saved again");
    // A filter of zeros, and the same filter in both slots.
    i.load(state(pair(slot(A, level(0)), slot(B, level(.5f)))));
    require(i.settled() == 0 && near_db(i.other(), .5), "a filter of zeros");
    const auto same = pair(slot(A, level(.5f)), slot(B, level(.5f)));
    i.load(state(same));
    require(near_db(i.settled(), .5) && near_db(i.other(), .5), "the same filter twice");
    const auto before = i.playing().publications();
    i.load(state(same));
    require(i.playing().publications() == before, "the same filter twice was built again");
    // A mono filter beside a stereo one, on each channel, is matched as it plays.
    i.load(state(pair(slot(A, level(.5f, 48000, 0, 1)), slot(B, level(1)))));
    require(near_db(i.settled(), .5) && near_db(i.other(), .5), "a mono filter");
}

// What the log and Copy Diagnostics say.
void in_words() {
    Instance i;
    i.log();
    auto named = slot(B, level(1), "b.cfg");
    named.name = "Garden";
    i.load(state(pair(slot(A, level(.5f), "a.cfg"), named)));
    require_text(i.log(), "Comparison: Slot A (a.cfg) plays, compared with slot B \u201cGarden"
                          "\u201d; Match levels on, Match timing off.");
    i.start(stereo);
    require_text(i.log(), "Comparison: Slot A (a.cfg) plays");
    HostReportFacts facts;
    facts.host = stereo;
    facts.running = true;
    const auto text = report_text(host_report(i.filter(), facts));
    require_text(text, "\nComparison: slot A (a.cfg) plays, compared with slot B");
    i.load(state(level(1)));
    require(i.log().find("Comparison") == std::string::npos, "one filter alone");
}
} // namespace

int main(int argc, char** argv) {
    const auto failed = convolver::test::run_selected(
        {
            {"round_trip", round_trip},
            {"matched_from_the_first_block", matched_from_the_first_block},
            {"restored_while_it_plays", restored_while_it_plays},
            {"settings_wait_for_their_filter", settings_wait_for_their_filter},
            {"chosen_in_a_pair", chosen_in_a_pair},
            {"one_that_is_left", one_that_is_left},
            {"one_does_not_suit", one_does_not_suit},
            {"lists_follow_the_rate", lists_follow_the_rate},
            {"timing", timing},
            {"starts_and_latency", starts_and_latency},
            {"sizes", sizes},
            {"hard_figures", hard_figures},
            {"in_words", in_words},
        },
        argc, argv);
    if (failed)
        return 1;
    std::cout << "saved pairs passed\n";
}
