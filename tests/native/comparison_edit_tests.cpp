// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-4: what a user does in a window to the filters compared, through
// HostInstance::edit_comparison() and a file chosen beside the one that plays:
// what is heard while and after it, what is saved, what the window is told and
// what is refused.
#include "cases.hpp"
#include "comparison.hpp"
#include "comparison_edit.hpp"
#include "comparison_window.hpp"
#include "gain_rules.hpp"
#include "host_log.hpp"
#include "host_report.hpp"
#include "host_report_codec.hpp"
#include "require.hpp"
#include "response_view.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

using namespace convolver;
using namespace convolver::test::pairs;
namespace {
using ::convolver::test::require;
using Do = ComparisonEdit::Kind;

Configuration crossover(float gain = .5f) {
    // Out 1 gets the sum, as no input of its own number feeds it alone.
    auto c = level(gain);
    c.paths[0].inputs = {{1, 1}};
    c.paths[1].inputs = {{0, 1}};
    return c;
}
// A at half scale and B at a quarter, chosen as a user does; A plays.
std::unique_ptr<Window> two(HostSettings s = {}, float a = .5f, float b = .25f) {
    auto w = std::make_unique<Window>(s);
    w->choose(state(level(a)), "/music/one.wav");
    w->settled();
    w->beside(state(level(b)), "/music/two.wav");
    w->settled();
    return w;
}
double gain_from(double db) {
    return std::pow(10, db / 20);
}
// Calls of 64 frames, none of which plays anything but `level`.
void steady(Window& w, double level, const std::string& what, int calls = 40) {
    for (int i = 0; i < calls; ++i) {
        w.heard(64);
        for (const float v : w.last)
            is(v, level, what + ", call " + std::to_string(i));
    }
}

void a_file_beside() {
    Window w;
    w.choose(state(level(.5f)), "/music/one.wav");
    w.settled();
    const auto playing = w.filter().accepted().number;
    const auto counts = w.playing().meters().frames;
    w.beside(state(level(.25f)), "/music/two.wav");
    require(w.filter().accepted().number == playing &&
                w.filter().accepted().path == "/music/one.wav",
            "the file that plays is another");
    require(w.playing().meters().frames >= counts, "the meters started again");
    is(w.settled(), .25, "matched to the quieter one");
    const auto r = w.report();
    const auto& c = r.comparison;
    require(c.active && c.match_levels && !c.match_timing && c.can_compare, "the comparison");
    require(c.sides[0].title == "one.wav" && c.sides[0].plays && !c.sides[1].plays &&
                c.sides[1].title == "two.wav" && c.sides[0].letter == A && c.sides[1].letter == B,
            "the sides: " + c.sides[0].title + ", " + c.sides[1].title);
    is(std::pow(10, *c.sides[0].reduction_db / 20), .5, "what is told");
    require(*c.sides[1].reduction_db == 0, "the quieter one is as it is");
    const auto bytes = encode_report(r);
    require(decode_report(bytes) == r, "the report as bytes");
    // Another comes beside the one that plays, and the first stays.
    w.beside(state(level(.125f)), "/music/three.wav");
    is(w.settled(), .125, "another beside");
    require(w.bank().slots.size() == 3 && in(w.bank(), B).source == "two.wav" &&
                in(w.bank(), A).source == "one.wav" && in(w.bank(), C).source == "three.wav" &&
                w.bank().playing == A && w.bank().partner == C,
            "what is saved");
    // One that does not suit is refused, and changes nothing.
    const auto before = w.saved();
    bool refused = false;
    try {
        w.beside(state(level(.1f, 44100)), "/music/four.wav");
    } catch (const std::invalid_argument& e) {
        refused = true;
        require_text(e.what(), "44100 Hz");
    }
    require(refused && w.saved() == before && w.filter().rejection() &&
                w.filter().rejection()->request.path == "/music/four.wav",
            "a file for another rate");
    refused = false;
    HostState both = state(pair(slot(A, level(1)), slot(B, level(1))), "Both");
    try {
        w.beside(std::move(both), "/music/both.vstpreset");
    } catch (const std::invalid_argument&) {
        refused = true;
    }
    require(refused && w.saved() == before, "a preset of two filters");
    // Settings of a preset chosen beside do not reach what plays.
    auto preset = state(level(.5f), "Warm");
    preset.settings = with_gain(12);
    require(!w.beside(std::move(preset), "/music/warm.vstpreset").settings, "its settings");
    require(w.compared().sides[1].title == "Warm", "its name");
}

// Three filters and more: which of them is beside the one that plays, and which
// side each is on.
void among_eight() {
    const auto w = two();
    const auto shows = [&](const std::string& what, std::uint32_t left, std::uint32_t right,
                           std::uint32_t playing, const std::vector<std::uint32_t>& waiting) {
        const auto r = w->report();
        const auto& c = r.comparison;
        std::vector<std::uint32_t> others;
        for (const auto& other : c.others)
            others.push_back(static_cast<std::uint32_t>(other.letter));
        require(c.sides[0].letter == left && c.sides[1].letter == right &&
                    c.sides[playing == left ? 0 : 1].plays &&
                    !c.sides[playing == left ? 1 : 0].plays && others == waiting,
                what);
        require(decode_report(encode_report(r)) == r, what + ", as bytes");
    };
    shows("two", A, B, A, {});
    w->beside(state(level(.125f)), "/music/three.wav");
    is(w->settled(), .125, "matched to the third");
    shows("a third", A, C, A, {B});
    require(w->compared().others[0].title == "two.wav", "its name");
    require(!w->does(Do::compare, B) && w->heard() == w->settled(), "compared, and heard");
    shows("the second again", A, B, A, {C});
    w->does(Do::play, B);
    is(w->settled(), .125, "B");
    shows("B plays, where it was", A, B, B, {C});
    w->does(Do::compare, C);
    shows("C beside it, where A was", C, B, B, {A});
    w->does(Do::play, C);
    shows("C plays", C, B, C, {A});
    const auto saved = w->saved();
    for (const auto letter : {B, C}) {
        const auto e = w->edit(Do::compare, letter);
        require(e.refused.empty() && !e.installed, "nothing to change");
    }
    require(!w->edit(Do::compare, F).refused.empty() && w->saved() == saved, "none there");
    // One that is not compared may go, and leaves the rest as they are.
    w->does(Do::remove, A);
    is(w->settled(), .125, "without A");
    shows("without A", C, B, C, {});
    // The first free letter is taken, and there are eight.
    for (int i = 0; i < 6; ++i)
        w->beside(state(level(.5f)), "/music/more" + std::to_string(i) + ".wav");
    require(w->bank().slots.size() == max_bank_slots && in(w->bank(), A).source == "more0.wav" &&
                w->bank().playing == C && w->bank().partner == 7u,
            "eight");
    const auto full = w->saved();
    bool refused = false;
    try {
        w->beside(state(level(.5f)), "/music/ninth.wav");
    } catch (const std::invalid_argument& e) {
        refused = true;
        require_text(e.what(), "eight filters");
    }
    require(refused && w->saved() == full, "a ninth");
    require_text(detail::advice_line(w->edit(Do::no_filter).refused), "eight filters");
    is(w->settled(), .125, "as before");
    // The marked reference is what stays beside, once a side goes.
    w->does(Do::reference, B, true);
    w->does(Do::remove, 7);
    require(w->bank().partner == B, "the reference beside it");
    w->does(Do::remove, C);
    require(w->bank().playing == B && w->bank().partner == A, "B plays instead");
}

// A preset saved from what a comparison left holds a bank of one: its filter
// comes in, with its name and mark, and without what goes with its Gain.
void a_preset_of_one() {
    Window w;
    w.choose(state(level(.5f)), "/music/one.wav");
    auto left = slot(B, level(.25f), "four.wav");
    left.name = "Fourth";
    left.reference = true;
    left.offset_db = -9;
    HostBank alone;
    alone.playing = B;
    alone.slots = {left};
    for (const bool marked : {false, true}) {
        if (marked)
            w.does(Do::reference, A, true);
        w.beside(state(alone), "/music/kept.vstpreset");
        const auto now = in(w.bank(), marked ? C : B);
        require(w.bank().slots.size() == (marked ? 3u : 2u) && now.name == "Fourth" &&
                    !now.preset_name && now.source == "four.wav" && now.offset_db == 0 &&
                    now.reference != marked && in(w.bank(), A).reference == marked,
                "a preset of one filter from a comparison");
        is(w.settled(), .25, "matched to that filter");
    }
    w.does(Do::remove, B);
    w.does(Do::remove, C);
    w.beside(state(alone, "Kept"), "/music/kept.vstpreset");
    require(in(w.bank(), B).name == "Kept" && in(w.bank(), B).preset_name, "its preset's name");
    w.does(Do::reference, A, true); // Its mark went as it was left alone.
    // Read again, or chosen in place of the filter that plays, it stays in the
    // comparison: read again with what its slot says now, chosen with what the
    // preset does.
    w.does(Do::play, B);
    w.does(Do::rename, B, false, "Mine");
    for (const bool again : {true, false}) {
        w.choose(state(alone, again ? "Kept" : ""), "/music/kept.vstpreset", again);
        const auto now = in(w.bank(), B);
        require(w.bank().slots.size() == 2 && w.filter().slot().letter == B &&
                    now.name == (again ? "Mine" : "Fourth") && now.offset_db == (again ? 0 : -9) &&
                    !now.reference && in(w.bank(), A).reference && w.bank().match_levels,
                (again ? "read again" : "chosen for the one that plays") + (": \"" + now.name) +
                    "\", " + std::to_string(now.offset_db) + " dB, " +
                    std::to_string(w.bank().slots.size()) + " held");
    }
    w.does(Do::remove, A);
    const auto kept = w.filter().slot();
    w.choose(state(alone), "/music/kept.vstpreset", true);
    require(w.filter().slot().name == kept.name && w.filter().slot().offset_db == kept.offset_db &&
                w.filter().slot().reference == kept.reference,
            "read again on its own");
}

void switching() {
    const auto w = two();
    require(!w->does(Do::play, B), "settings");
    is(w->settled(), .25, "B");
    require(w->filter().accepted().path == "/music/two.wav", "the file that plays");
    require(w->compared().sides[1].plays && w->compared().sides[0].letter == A,
            "each keeps its side");
    require(!w->edit(Do::play, B).installed, "the one that plays");
    w->does(Do::match_levels, 0, false);
    is(w->settled(), .25, "B unmatched");
    w->does(Do::play, A);
    is(w->settled(), .5, "A unmatched");
    require(w->filter().accepted().path == "/music/one.wav", "and back");
    require(!w->edit(Do::play, F).refused.empty(), "a slot that is not there");
    require_text(w->log(), "were changed in Convolver's window");
}

// Whatever goes and whatever plays, the one kept is as loud as it was, from the
// first frame, and Gain says so.
void one_is_kept() {
    for (const auto mode : {GainMode::set, GainMode::estimate, GainMode::no_clipping})
        for (const auto plays : {A, B})
            for (const auto gone : {A, B})
                for (const bool matched : {true, false}) {
                    const auto w = two(with_gain(mode == GainMode::set ? -3 : 0, mode));
                    if (plays == B)
                        w->does(Do::play, B);
                    if (!matched)
                        w->does(Do::match_levels, 0, false);
                    const double heard = w->settled();
                    const double other = w->other();
                    w->playing().select(*w->playing().slots().beside);
                    w->settled();
                    const double kept = plays == gone ? other : heard;
                    const std::string what = "mode " + std::to_string(static_cast<int>(mode)) +
                                             ", " + slot_letter(gone) + " goes while " +
                                             slot_letter(plays) + " plays" +
                                             (matched ? ", matched" : "");
                    const auto with = w->does(Do::remove, gone);
                    // The host hands the settings over some calls later.
                    if (plays != gone) {
                        steady(*w, kept, what + ", before its settings");
                    } else {
                        for (int i = 0; i < 40; ++i) {
                            w->heard(64);
                            for (const float v : w->last)
                                require(v < std::max(heard, kept) * 1.001 &&
                                            v > std::min(heard, kept) * .999,
                                        what + ": " + std::to_string(v));
                        }
                    }
                    if (with) {
                        require(with->gain_mode == GainMode::set, what + ": the mode");
                        w->give(*with);
                    }
                    steady(*w, kept, what + ", after its settings");
                    require(!w->filter().partner() && w->filter().slot().offset_db == 0,
                            what + ": an offset is left");
                    const auto letter = gone == A ? B : A;
                    require(w->filter().slot().letter == letter, what + ": its letter");
                    // And the project opened again.
                    Window again(w->settings);
                    again.load(decode_host_state(w->saved()), Kind::session);
                    is(again.settled(), kept, what + ", saved");
                    // Put Back: the pair, the settings, and what played.
                    require(!w->compared().put_back.empty(), what + ": nothing to put back");
                    const auto back = w->does(Do::put_back);
                    require(back && back->gain_mode == mode, what + ": the mode put back");
                    w->give(*back);
                    is(w->settled(), heard, what + ", put back");
                    is(w->other(), other, what + ", the other put back");
                    require(w->filter().accepted().path ==
                                (plays == A ? "/music/one.wav" : "/music/two.wav"),
                            what + ": the file put back");
                    require(w->compared().put_back.empty(), what + ": twice");
                }
}

// EDGE-14: Gain counts from the match, so Put Back restores Match loudness with
// it, whichever way the box was changed meanwhile.
void match_put_back() {
    for (const bool matched : {true, false}) {
        const std::string what = matched ? "matched" : "not matched";
        HostSettings s;
        s.match_loudness = matched;
        const auto w = two(s, 8, 4);
        const auto heard = w->settled();
        if (matched)
            is(heard, 1, what + ", compared", .05);
        w->give(w->does(Do::remove, B).value_or(w->settings));
        const auto kept = w->settled();
        const auto other =
            with_match_loudness(w->settings, w->report().reverb.match_gain, !matched);
        w->give(other);
        if (matched) // Clearing the box moves the match into Gain.
            is(w->settled(), kept, what + ", the box changed");
        const auto back = w->does(Do::put_back);
        require(back && back->match_loudness == matched && back->gain_db == s.gain_db,
                what + ": the settings put back");
        w->give(*back);
        is(w->settled(), heard, what + ", put back");
    }
}

// The same in a bank, of three and of all eight: whichever goes, Put Back has
// each filter as loud as it was, on its side, and the loudness of each measured.
void match_put_back_in_a_bank() {
    for (const std::size_t count : {std::size_t{3}, std::size_t{max_bank_slots}})
        for (const bool matched : {true, false})
            for (std::uint32_t gone = 0; gone < count; ++gone) {
                HostSettings s;
                s.match_loudness = matched;
                const auto w = two(s, 8, 4);
                for (std::size_t i = 2; i < count; ++i) {
                    w->beside(state(level(3.f / static_cast<float>(i))),
                              "/music/" + std::to_string(i) + ".wav");
                    w->settled();
                }
                w->does(Do::play, B);
                const std::string what = std::to_string(count) + (matched ? ", matched, " : ", ") +
                                         slot_letter(gone) + " goes";
                // What each plays, in its slot, and what the window says of all.
                const auto each = [&] {
                    std::vector<double> gains;
                    for (const auto& slot : w->bank().slots) {
                        require(!slot.loudness.empty() &&
                                    slot.loudness[0].state == HostLoudness::State::measured,
                                what + ": not measured");
                        gains.push_back(slot.loudness[0].db);
                        gains.push_back(slot.offset_db);
                    }
                    return gains;
                };
                const auto heard = w->settled();
                if (matched)
                    is(heard, 1, what + ", compared", .05);
                const auto was = w->report();
                const auto gains = each();
                require(was.comparison.others.size() == count - 2 &&
                            decode_report(encode_report(was)) == was,
                        what + ": as bytes");
                w->give(w->does(Do::remove, gone).value_or(w->settings));
                is(w->settled(), heard, what);
                // The box is changed meanwhile, as a user may.
                w->give(with_match_loudness(w->settings, w->report().reverb.match_gain, !matched));
                w->settled();
                const auto back = w->does(Do::put_back);
                require(back && *back == s, what + ": the settings put back");
                w->give(*back);
                is(w->settled(), heard, what + ", put back");
                const auto now = w->report();
                require(each() == gains, what + ": as loud as each was");
                require(now.comparison.sides == was.comparison.sides &&
                            now.comparison.others == was.comparison.others &&
                            now.slot_labels == was.slot_labels && now.reverb == was.reverb,
                        what + ": what the window shows");
            }
}

// Calls of 64 frames in which nothing plays beside `one` and `other`.
void between(Window& w, double one, double other, const std::string& what, int calls) {
    for (int i = 0; i < calls; ++i) {
        w.heard(64);
        for (const float v : w.last)
            require(v < std::max(one, other) * 1.001 && v > std::min(one, other) * .999,
                    what + ", call " + std::to_string(i) + ": " + std::to_string(v));
    }
}

// As in a plug-in: the settings are there by the next call, also when what is
// left must first catch up with what was played.
void its_settings_are_there() {
    struct Way {
        bool matched, heard_before, louder_goes;
        std::size_t late;
    };
    std::vector<Way> ways;
    for (const bool matched : {true, false})
        for (const bool heard_before : {true, false})
            for (const bool louder_goes : {true, false})
                for (const std::size_t late : {std::size_t{0}, std::size_t{60000}})
                    ways.push_back({matched, heard_before, louder_goes, late});
    for (const auto& way : ways) {
        const auto& [matched, heard_before, louder_goes, late] = way;
        const std::string what = std::string(matched ? "matched" : "not matched") + ", " +
                                 std::to_string(late) + " late" +
                                 (heard_before ? "" : ", never heard") +
                                 (louder_goes ? "" : ", the quieter goes");
        Window w(with_gain(-3));
        const float first = louder_goes ? .5f : .25f, second = .75f - first;
        w.choose(state(level(first)), "/music/one.wav");
        w.settled();
        w.beside(state(level(second, 48000, late)), "/music/two.wav");
        if (!matched)
            w.does(Do::match_levels, 0, false);
        if (heard_before)
            for (int i = 0; i < 300; ++i)
                w.heard();
        w.heard();
        const double played = w.heard(), left = std::pow(10, -3. / 20) * (matched ? .25f : second);
        const auto with = w.does(Do::remove, A);
        w.give(with.value_or(w.settings));
        between(w, played, left, what, 2200);
        steady(w, left, what + ", in the end");
    }
}

// Gain moved by automation goes on through a removal that changes no setting.
void gain_moves_on() {
    for (const auto gone : {A, B})
        for (const std::size_t late : {std::size_t{0}, std::size_t{30000}}) {
            const std::string what = slot_letter(gone) + " goes, " + std::to_string(late) + " late";
            Window w;
            w.choose(state(level(.5f)), "/music/one.wav");
            w.settled();
            w.beside(state(level(.5f, 48000, late)), "/music/two.wav");
            for (int i = 0; i < 200; ++i) {
                if (i == 20)
                    require(!w.does(Do::remove, gone), what + ": settings");
                w.give(with_gain(-.1 * i));
                is(w.heard(), .5 * gain_from(-.1 * i), what + ", call " + std::to_string(i));
            }
        }
    // With settings of its own, one the user moves is followed soon.
    const auto w = two();
    auto with = w->does(Do::remove, B).value();
    with.gain_db -= 6;
    w->give(with);
    for (int i = 0; i < 7; ++i)
        w->heard();
    is(w->heard(), .25 * gain_from(-6), "Gain moved as the filter goes");
}

// A file chosen just as the settings come: what plays goes on as it was.
void replaced_as_its_settings_come() {
    for (const bool come : {true, false}) {
        // A preset that brings its own.
        const auto v = two();
        const auto own = v->does(Do::remove, B).value();
        steady(*v, .25, "before its settings", 2);
        if (come)
            v->give(own);
        auto preset = state(level(.5f, 48000, 30000));
        preset.settings = with_gain(-1);
        const auto brought = v->choose(std::move(preset), "/music/three.vstpreset").settings;
        v->give(brought.value());
        steady(*v, .25, "a preset takes its place", 400);
        const auto w = two();
        const auto with = w->does(Do::remove, B).value();
        steady(*w, .25, "before its settings", 2);
        if (come)
            w->give(with);
        w->choose(state(level(.5f, 48000, 30000)), "/music/three.wav");
        if (!come)
            w->give(with);
        steady(*w, .25, "a file takes its place", 400);
    }
}

// Whatever comes next, one on its way out plays no louder or quieter until the filter
// left alone has caught up.
void what_goes_keeps_its_level() {
    for (const std::string next :
         {"nothing", "put back", "no filter", "another file", "restored", "Gain up", "Gain down"}) {
        Window w;
        w.choose(state(level(.25f)), "/music/one.wav");
        w.settled();
        w.beside(state(level(2, 48000, 90000)), "/music/two.wav");
        w.heard();
        auto with = w.does(Do::remove, A).value();
        w.give(with);
        const auto stays = [&](int calls, double at = .25) {
            for (int i = 0; i < calls; ++i)
                is(w.heard(), at, next + ", call " + std::to_string(i));
        };
        stays(19);
        if (next == "put back")
            w.give(w.does(Do::put_back).value_or(w.settings));
        else if (next == "no filter")
            w.does(Do::no_filter);
        else if (next == "another file")
            w.beside(state(level(2)), "/music/three.wav");
        else if (next == "restored")
            w.load(decode_host_state(w.saved()));
        else if (next.starts_with("Gain"))
            with.gain_db += next == "Gain up" ? 1 : -6;
        if (next.starts_with("Gain"))
            w.give(with);
        // Only turned down is it heard on the one that goes too.
        stays(150, next == "Gain down" ? .25 * gain_from(-6) : .25);
        for (int i = 0; i < 200; ++i)
            w.heard();
        is(w.heard(),
           next == "Gain up"     ? .25 * gain_from(1)
           : next == "Gain down" ? .25 * gain_from(-6)
                                 : .25,
           next + ", in the end");
    }
}

// Two actions before the filter that waits is heard, and No filter kept.
void what_waits_is_removed() {
    for (const bool now : {true, false})
        for (const auto gone : {A, B}) {
            const std::string what =
                slot_letter(gone) + " goes" + (now ? "" : ", its settings later");
            Window w(with_gain(12));
            w.choose(state(level(.5f)), "/music/one.wav");
            w.settled();
            w.beside(state(level(.0625f, 48000, 30000)), "/music/two.wav");
            for (int i = 0; i < 20; ++i)
                w.heard();
            const double heard = w.heard();
            w.does(Do::play, B);
            const auto with = w.does(Do::remove, gone);
            if (now)
                w.give(with.value_or(w.settings));
            between(w, heard, heard, what, 20);
            w.give(with.value_or(w.settings));
            between(w, heard, heard, what + ", after them", 1500);
        }
    // While one fades into the other.
    for (const bool now : {true, false})
        for (const bool louder_first : {true, false})
            for (const auto gone : {A, B}) {
                const std::string what = slot_letter(gone) + " goes in the crossfade from " +
                                         (louder_first ? "the louder" : "the quieter") +
                                         (now ? "" : ", its settings later");
                const auto w = std::make_unique<Window>(with_gain(-3));
                auto one = slot(A, level(louder_first ? .5f : .125f), "one.wav");
                one.offset_db = -2;
                auto two = slot(B, level(louder_first ? .125f : .5f), "two.wav");
                two.offset_db = -1;
                w->load(state(pair(one, two)), Kind::session);
                const double heard = w->settled();
                w->does(Do::play, B);
                w->heard(64);
                const auto with = w->does(Do::remove, gone);
                if (now)
                    w->give(with.value_or(w->settings));
                between(*w, heard, heard, what, 20);
                w->give(with.value_or(w->settings));
                between(*w, heard, heard, what + ", after them", 20);
            }
    for (const bool now : {true, false}) {
        auto half = with_gain(0);
        half.mix = .5;
        Window w(half);
        w.choose(state(level(.25f)), "/music/one.wav");
        w.settled();
        w.does(Do::no_filter);
        w.does(Do::play, B);
        is(w.settled(), .25, "No filter, matched");
        const auto with = w.does(Do::remove, A);
        require(with && with->mix == 1, "No filter kept: its settings");
        if (now)
            w.give(*with);
        steady(w, .25, "No filter kept", 20);
        w.give(*with);
        steady(w, .25, "No filter kept, after its settings");
    }
}

// The settings that go with it never come, or others do.
void its_settings_are_late() {
    const auto w = two();
    const auto with = w->does(Do::remove, B);
    require(with.has_value(), "no settings");
    steady(*w, .25, "none come", 20);
    w->give(with_gain(-20)); // The user moved Gain meanwhile.
    for (int i = 0; i < 48000 / 64 + 40; ++i)
        w->heard(64);
    is(w->heard(), .05, "given up after a second");
    // A project opened before they came brings its own.
    const auto u = two();
    u->does(Do::remove, B);
    u->load(state(alone(slot(A, level(.5f), "one.wav"))));
    u->give(with_gain(-20));
    for (int i = 0; i < 6; ++i)
        u->heard(64);
    is(u->heard(64), .05, "another project's settings");
    // Another change of the comparison before they came decides instead.
    const auto v = two();
    v->does(Do::remove, B);
    v->beside(state(level(.125f)), "/music/three.wav");
    is(v->settled(), .125, "another filter beside it");
}

void out_of_gains_range() {
    const auto w = two(with_gain(-98));
    const double heard = w->settled();
    require(!w->does(Do::remove, B), "Gain cannot take it");
    steady(*w, heard, "its own offset");
    is(std::pow(10, w->filter().slot().offset_db / 20), .5, "the offset");
    const auto c = w->compared();
    require(c.own_offset_db && c.clearing_is_louder, "what the window is told");
    require(!w->does(Do::clear_matching), "Clear Matching leaves Gain");
    is(w->settled(), heard * 2, "cleared");
    // With room in Gain it goes there.
    auto lower = slot(A, level(.5f), "one.wav");
    lower.offset_db = -6;
    Window v;
    v.load(state(alone(lower)), Kind::session);
    const double before = v.settled();
    require(!v.compared().clearing_is_louder, "it is as loud");
    const auto with = v.does(Do::clear_matching);
    require(with && std::abs(with->gain_db + 6) < 1e-9, "into Gain");
    steady(v, before, "before its settings");
    v.give(*with);
    steady(v, before, "after its settings");
}

void no_filter() {
    Window w(with_gain(-20));
    w.choose(state(level(.5f)), "/music/one.wav");
    w.settled();
    w.does(Do::no_filter);
    is(w.settled(), .05, "the filter is the quieter");
    is(w.other(), .05, "No filter, matched, whatever Gain says");
    w.other();
    w.does(Do::match_levels, 0, false);
    w.does(Do::play, B);
    is(w.settled(), 1, "No filter plays the input");
    w.give(with_gain(-40));
    is(w.settled(), 1, "untouched by Gain");
    auto s = w.settings;
    s.mix = 0;
    w.give(s);
    is(w.settled(), 1, "and Mix");
    w.give(with_gain(-20));
    const auto r = w.report();
    require(r.filter_name == "No filter" && r.comparison.sides[1].none &&
                r.comparison.sides[1].title == "No filter" &&
                r.comparison.no_filter_refused.empty(),
            "what the window is told: " + r.filter_name);
    // Saved, and in a project opened for another number of channels.
    Window again(with_gain(-20), {48000, 2, 2});
    again.load(decode_host_state(w.saved()), Kind::session);
    is(again.settled(), 1, "restored");
    require(again.saved() == w.saved(), "saved again");
    Window mono(with_gain(-20), {48000, 1, 1});
    mono.load(state(pair(slot(A, level(.5f, 48000, 0, 1)),
                         [] {
                             HostSlot none;
                             none.letter = B;
                             none.kind = HostSlotHead::Kind::no_filter;
                             return none;
                         }())),
              Kind::session);
    mono.start({48000, 6, 6});
    is(mono.settled(), .05, "a mono filter on six channels");
    is(mono.other(), .05, "No filter on six channels");
    // Kept alone it is an empty instance, as loud as it was.
    mono.does(Do::play, B);
    mono.settled();
    const auto with = mono.does(Do::remove, A);
    require(with && with->gain_mode == GainMode::set && with->mix == 1, "its settings");
    mono.give(*with);
    is(mono.settled(), .05, "an empty instance");
    require(!mono.filter().filter() && mono.compared().put_back == "Saved filter",
            "empty, with \"" + mono.compared().put_back + "\" to put back");
    mono.give(*mono.does(Do::put_back));
    is(mono.settled(), .05, "put back");
    require(mono.filter().filter() && mono.settings.gain_db == -20, "with its settings");
}

// It never plays where unfiltered sound may not.
void no_filter_is_refused() {
    Window w;
    w.choose(state(crossover()), "/music/crossover.cfg");
    w.settled();
    require_text(w.compared().no_filter_refused, "tweeter");
    require_text(detail::advice_line(w.edit(Do::no_filter).refused), "tweeter");
    require(!w.filter().partner(), "refused, and there");
    w.choose(state(level(.5f)), "/music/one.wav");
    w.settled();
    w.does(Do::no_filter);
    w.settled();
    // A file without a dry signal cannot come beside it while it plays.
    w.does(Do::play, B);
    const auto before = w.saved();
    bool refused = false;
    try {
        w.beside(state(crossover()), "/music/crossover.cfg");
    } catch (const std::invalid_argument& e) {
        refused = true;
        require_text(e.what(), "tweeter");
    }
    require(refused && w.saved() == before, "a crossover beside No filter");
    is(w.settled(), .5, "still playing");
    w.does(Do::play, A);
    // One that takes the filter's own place is accepted: No filter is dimmed.
    w.choose(state(crossover()), "/music/crossover.cfg");
    require_text(w.compared().sides[1].unavailable, "tweeter");
    require(!w.edit(Do::play, B).refused.empty(), "played beside a crossover");
    w.playing().select(1);
    for (int i = 0; i < 40; ++i)
        w.heard();
    require(w.heard() == 0, "silent, if anything asks for it");
    w.playing().select(0);
    w.settled();
    // Never play unfiltered sound.
    w.choose(state(level(.5f)), "/music/one.wav");
    w.settled();
    w.core.set_never_unfiltered(true);
    require_text(w.compared().sides[1].unavailable, "Never play unfiltered sound");
    require(!w.edit(Do::play, B).refused.empty(), "played while unfiltered sound may not");
}

// Nor may it be left alone where it could not play.
void no_filter_left() {
    const auto none = [](std::uint32_t letter) {
        HostSlot s;
        s.letter = letter;
        s.kind = HostSlotHead::Kind::no_filter;
        return s;
    };
    for (const bool plays : {true, false}) {
        Window w;
        auto filter = slot(A, crossover(), "crossover.cfg");
        w.load(plays ? state(pair(filter, none(B))) : state(pair(none(B), filter)), Kind::session);
        for (int i = 0; i < 20; ++i)
            w.heard();
        const auto c = w.compared();
        require(c.active && c.sides[plays ? 0 : 1].plays, "the comparison");
        require_text(c.sides[1].unavailable, "tweeter");
        if (!plays)
            require(w.heard() == 0, "unfiltered sound beside a crossover");
        require_text(detail::advice_line(w.edit(Do::remove, A).refused), "tweeter");
        require(w.filter().partner(), "refused, and gone");
        w.does(Do::remove, B);
        require(w.settled() > .4, "the crossover alone");
    }
    // Never play unfiltered sound, set while No filter plays.
    Window w(with_gain(-20));
    w.choose(state(level(.5f)), "/music/one.wav");
    w.settled();
    w.does(Do::no_filter);
    w.does(Do::play, B);
    w.settled();
    w.core.set_never_unfiltered(true);
    require(w.settled() == 0, "unfiltered sound that may not play");
    require_text(w.compared().sides[1].unavailable, "Never play unfiltered sound");
    require(!w.edit(Do::remove, A).refused.empty(), "left alone where it is silent");
    w.does(Do::play, A);
    is(w.settled(), .05, "the filter again");
}

// While it plays, nothing the window says counts Gain or Mix.
void no_filter_has_no_gain() {
    auto chosen = with_gain(24);
    chosen.mix = .5;
    Window w(chosen);
    w.choose(state(level(2)), "/music/one.wav");
    w.settled();
    w.does(Do::no_filter);
    const auto details = [&] {
        std::string all;
        const auto now = w.report();
        for (const auto& line : now.audio)
            all += line.label + ": " + line.value + " " + line.note + "\n";
        return all;
    };
    require_text(details(), "set Manual gain to");
    w.does(Do::play, B);
    const auto heard = w.settled();
    const auto r = w.report();
    require(details().find("set Manual gain to") == std::string::npos, details());
    require_text(r.mix_note, "No filter plays your sound as it is");
    const auto s = view::response_source({}, &r, 24, static_cast<double>(GainMode::set), 50);
    require(s.gain_known && s.gain_db == 0 && !s.mix_applies, "Response counts Gain or Mix");
    is(gain_from(s.gain_db + s.matched_db), heard, "Response's level");
    // Kept: Mix at 100%, and Put Back brings Mix back.
    const auto with = w.does(Do::remove, A);
    require(with && with->mix == 1, "Mix of an empty instance");
    is(w.settled(), heard, "kept, before its settings");
    w.give(*with);
    is(w.settled(), heard, "kept");
    const auto back = w.does(Do::put_back);
    require(back && back->mix == .5, "Mix put back");
    // Quieter than Gain goes: Gain at its lowest.
    Window v(with_gain(-50));
    v.choose(state(level(.001f)), "/music/one.wav");
    v.settled();
    v.does(Do::no_filter);
    v.does(Do::play, B);
    v.settled();
    require(v.does(Do::remove, A)->gain_db == min_gain_db, "below Gain's lowest");
}

// What an edit is not for, and what other filters make of one.
void refused_edits() {
    const auto w = two();
    require(!w->edit(Do::clear_matching).refused.empty(), "Clear Matching with two");
    require(!w->edit(Do::put_back).refused.empty(), "nothing to put back");
    w->does(Do::no_filter);
    require(!w->edit(Do::no_filter).installed && w->edit(Do::no_filter).refused.empty(),
            "No filter twice");
    require(!w->edit(Do::rename, C, false, "Night").refused.empty(), "a name for No filter");
    // The user's own edits and a file read again leave a menu as it is; what
    // else is loaded does not.
    const auto number = [&] { return w->filter().filters_number(); };
    const auto seen = number();
    w->does(Do::play, B);
    w->does(Do::play, A);
    w->choose(state(level(.4f)), "/music/one.wav", true);
    require(number() == seen, "the same filters");
    const auto stale = [&](Do kind, const std::string& what) {
        const auto before = w->saved();
        const auto done = w->core.edit_comparison({kind, A, false, {}, seen}, {}, false, w->host);
        require(!done.installed && w->saved() == before, what + " acted on other filters");
        require_text(detail::advice_line(done.refused), "have changed");
    };
    w->beside(state(level(.2f)), "/music/three.wav");
    for (const auto kind : {Do::play, Do::match_levels, Do::rename, Do::reference, Do::remove,
                            Do::no_filter, Do::put_back})
        stale(kind, "edit " + std::to_string(static_cast<int>(kind)));
    w->load(state(alone([] {
                auto s = slot(A, level(.5f));
                s.offset_db = -6;
                return s;
            }())),
            Kind::session);
    stale(Do::clear_matching, "Clear Matching");
}

// What a file chosen beside, and a switch, keep.
void what_stays() {
    Window w(with_gain(0, GainMode::set));
    w.choose(state(level(.5f), "Warm"), "/music/warm.vstpreset");
    require(w.filter().awaiting(), "not waiting for the host's rate");
    w.beside(state(level(.25f)), "/music/two.wav");
    require(w.filter().awaiting(), "no longer waiting for the host's rate");
    w.does(Do::match_levels, 0, false);
    require(w.filter().awaiting(), "no longer waiting, after an edit");
    require(in(w.bank(), A).name == "Warm" && in(w.bank(), A).preset_name, "the preset's name");
    const auto before = w.filter().accepted().number;
    w.does(Do::play, B);
    require(w.filter().accepted().number != before, "a switch is the same request");
    Window v;
    v.choose(state(level(.5f), "Warm"), "/music/warm.vstpreset");
    v.settled();
    v.does(Do::no_filter);
    require(in(v.bank(), A).name == "Warm" && in(v.bank(), A).preset_name, "beside No filter");
}

// An offset of a filter's own counts in what is matched, saved and taken over;
// and a gain that Gain cannot be set to stays with its mode.
void its_own_offset() {
    for (const auto mode : {GainMode::set, GainMode::estimate}) {
        const std::string what = "mode " + std::to_string(static_cast<int>(mode));
        auto lower = slot(A, level(.5f), "one.wav");
        lower.offset_db = -9;
        Window w(with_gain(0, mode));
        w.load(state(pair(lower, slot(B, level(.5f), "two.wav"))), Kind::session);
        const double heard = w.settled();
        is(w.other(), heard, what + ": matched to one with an offset");
        w.other();
        const auto levels = w.filter().levels(w.settings, 2);
        is(levels[0].offset_db + levels[0].match_db, -9, what + ": its own", 1e-6);
        const auto db = w.report().manual_gain_db;
        require(db.has_value(), what + ": no gain to take over");
        w.give(with_gain(*db));
        is(w.settled(), heard, what + ", Manual");
        is(w.other(), heard, what + ", Manual, the other");
    }
    Window w(with_gain(0, GainMode::estimate));
    auto lower = slot(A, level(.001f), "quiet.wav"); // Estimated: +60 dB.
    lower.offset_db = -9;
    w.load(state(pair(lower, slot(B, level(.5f), "two.wav"))), Kind::session);
    const double heard = w.settled();
    require(!w.does(Do::remove, B) && w.filter().slot().offset_db == -9,
            "Gain set above its highest");
    is(w.settled(), heard, "above Gain's highest");
}

void timing() {
    Window w;
    w.choose(state(level(.5f, 48000, 100)), "/music/one.wav");
    w.beside(state(level(.5f, 48000, 1300)), "/music/two.wav");
    auto c = w.compared();
    require(c.sides[1].later_ms && std::abs(*c.sides[1].later_ms - 25) < .03 &&
                !c.sides[0].later_ms && !c.sides[0].delay_ms,
            "B arrives 25 ms later");
    w.does(Do::match_timing, 0, true);
    c = w.compared();
    require(c.match_timing && c.sides[0].delay_ms && std::abs(*c.sides[0].delay_ms - 25) < .03 &&
                c.sides[1].later_ms,
            "A waits for it");
    w.does(Do::play, B);
    c = w.compared();
    require(c.sides[1].later_ms && !c.sides[0].later_ms && c.sides[0].delay_ms, "after a switch");
    w.does(Do::match_timing, 0, false);
    require(!w.compared().sides[0].delay_ms, "off");
    // It ends with the comparison.
    w.does(Do::match_timing, 0, true);
    w.does(Do::remove, B);
    require(w.filter().slot().delay_ms == 0, "a delay is left");
    Window far;
    far.choose(state(level(.5f)), "/music/one.wav");
    far.beside(state(level(.5f, 48000, 96100)), "/music/two.wav");
    require_text(detail::advice_line(far.edit(Do::match_timing, 0, true).refused), "2 seconds");
    require(!far.compared().match_timing, "refused, and on");
}

void names_and_reference() {
    const auto w = two();
    w->does(Do::rename, B, false, "Night");
    require(w->compared().sides[1].title == "Night" && in(w->bank(), B).name == "Night", "a name");
    require(!w->edit(Do::rename, B, false, "Night").installed, "the same name");
    require(!w->edit(Do::rename, B, false, "two\nlines").refused.empty(), "two lines");
    w->does(Do::reference, A, true);
    require(w->compared().sides[0].reference, "the reference");
    w->does(Do::reference, B, true);
    require(w->compared().sides[1].reference && !w->compared().sides[0].reference, "one alone");
    // The name goes with the filter that stays.
    w->does(Do::remove, A);
    require(w->report().filter_name == "Night" && !w->filter().slot().reference &&
                w->filter().snapshot().preset_name == "Night",
            "kept as " + w->report().filter_name);
    w->does(Do::put_back);
    w->does(Do::rename, B, false, "");
    require(w->compared().sides[1].title == "two.wav", "the file's name again");
    // Not one for other speakers.
    Window v;
    auto left = level(.5f), rear = level(.5f);
    left.channel_mask = 3;
    rear.channel_mask = 0x30;
    v.choose(state(left), "/music/front.wav");
    v.beside(state(rear), "/music/rear.wav");
    require_text(detail::advice_line(v.edit(Do::reference, B, true).refused), "different speakers");
    v.does(Do::no_filter);
    require(!v.edit(Do::reference, B, true).refused.empty(), "No filter as the reference");
}

// Manual takes over the gain at which nothing moves.
void manual_takes_over() {
    for (const bool matched : {true, false})
        for (const auto mode : {GainMode::estimate, GainMode::no_clipping}) {
            const auto w = two(with_gain(0, mode), 2.f, 4.f);
            if (!matched)
                w->does(Do::match_levels, 0, false);
            const double heard = w->settled(), other = w->other();
            w->other();
            const auto db = w->report().manual_gain_db;
            require(db.has_value(), "no gain to take over");
            w->give(with_gain(*db));
            const std::string what = "mode " + std::to_string(static_cast<int>(mode));
            is(w->settled(), heard, what);
            if (matched)
                is(w->other(), other, what + ", the other");
        }
    // EDGE-14: Match loudness, which acts in Manual only, goes on adding its
    // part; during a blind comparison whichever plays, and louder for neither.
    for (const bool matched : {true, false}) {
        auto s = with_gain(0, GainMode::estimate);
        s.match_loudness = true;
        const auto w = two(s, 2.f, 4.f);
        if (!matched)
            w->does(Do::match_levels, 0, false);
        const double heard = w->settled();
        const auto manual = [&] {
            auto to = s;
            to.gain_mode = GainMode::set;
            to.gain_db = w->report().manual_gain_db.value();
            return to;
        };
        w->give(manual());
        is(w->settled(), heard, "with Match loudness");
        w->give(s);
        w->settled();
        const std::array before{w->settled(), w->other()};
        w->other();
        w->does(Do::blind_start, 0, matched);
        w->settled();
        const auto to = manual();
        w->does(Do::play, w->compared().sides[0].plays ? 1 : 0);
        w->settled();
        require(std::abs(manual().gain_db - to.gain_db) < 1e-9, "a gain that tells which plays");
        w->give(to);
        const double most = std::max(before[0], before[1]);
        require(w->settled() < most * 1.001 && w->other() < most * 1.001,
                "louder than either played");
    }
    // With No filter, which has no gain.
    Window w(with_gain(0, GainMode::estimate));
    w.choose(state(level(4)), "/music/one.wav");
    w.settled();
    w.does(Do::no_filter);
    w.does(Do::play, B);
    const double heard = w.settled();
    w.give(with_gain(*w.report().manual_gain_db));
    is(w.settled(), heard, "No filter");
    is(w.other(), heard, "the filter beside it");
}

// EDGE-14: clearing Match loudness keeps the level of what is compared, or
// during a blind comparison without Match levels makes neither louder.
void loudness_box() {
    const auto crossed = [](float gain) {
        auto c = level(gain);
        std::swap(c.paths[0].outputs, c.paths[1].outputs);
        return c;
    };
    struct Case {
        const char* name;
        Configuration a, b;
        bool none = false;
    };
    for (const auto& of : {Case{"two loud ones", level(8), level(4)},
                           Case{"a loud and a quiet one", level(8), level(.5f)},
                           Case{"a file and a configuration", level(.1f), crossed(.18f)},
                           Case{"a configuration and a file", crossed(.18f), level(.1f)},
                           Case{"a loud one and No filter", level(8), level(8), true}})
        for (const double gain : {0., 10., -20.})
            for (const bool matched : {true, false})
                for (const bool blind : {false, true})
                    for (const bool other_plays : {false, true}) {
                        auto s = with_gain(gain);
                        s.match_loudness = true;
                        Window w(s);
                        w.choose(state(of.a), "/music/one.wav");
                        w.settled();
                        if (of.none)
                            w.does(Do::no_filter);
                        else
                            w.beside(state(of.b), "/music/two.wav");
                        w.settled();
                        if (!matched)
                            w.does(Do::match_levels, 0, false);
                        if (blind)
                            w.does(Do::blind_start, 0, matched);
                        for (int n = 0; blind && n < 500 && w.heard() == 0; ++n) // The silence.
                            continue;
                        if (other_plays)
                            w.other();
                        const std::array before{w.settled(), w.other()};
                        w.other();
                        const HostInstance::Locked lock(w.core); // Follows what plays.
                        const auto box = w.report().reverb.match_gain;
                        require(box.same_level == (matched || !blind), "what the note says");
                        const auto cleared = with_match_loudness(w.settings, box, false);
                        w.give(cleared);
                        const std::array after{w.settled(), w.other()};
                        const std::string what =
                            std::string(of.name) + (matched ? ", matched" : "") +
                            (blind ? ", blind" : "") + (other_plays ? ", the other plays" : "") +
                            ", Gain " + std::to_string(gain);
                        if (cleared.gain_db == min_gain_db || cleared.gain_db == max_gain_db)
                            continue;
                        if (box.same_level && !(of.none && !matched))
                            is(after[0], before[0], what);
                        if (matched)
                            is(after[1], before[1], what + ", the one beside it");
                        if (blind)
                            require(after[0] <= before[0] * 1.001 && after[1] <= before[1] * 1.001,
                                    what + ": louder");
                    }
}

// Ticking it makes no filter held louder than what goes in, unless it was, not
// even in a blind comparison, whose filters it must not tell apart.
void loudness_box_ticked() {
    auto swapped = level(.18f);
    std::swap(swapped.paths[0].outputs, swapped.paths[1].outputs);
    for (const auto& [name, a, b] :
         {std::tuple{"two quiet ones", level(.05f), level(.06f)},
          std::tuple{"a quiet and a louder one", level(.1f), level(.5f)},
          std::tuple{"a configuration and a quiet one", swapped, level(.1f)},
          std::tuple{"two configurations", swapped, swapped}})
        for (const double gain : {24., 20., 0., -20.})
            for (const bool matched : {true, false})
                for (const bool blind : {false, true}) {
                    std::array<MatchGain, 2> told;
                    for (const bool other_plays : {false, true}) {
                        Window w(with_gain(gain));
                        w.choose(state(a), "/music/one.wav");
                        w.settled();
                        w.beside(state(b), "/music/two.wav");
                        w.settled();
                        if (!matched)
                            w.does(Do::match_levels, 0, false);
                        if (blind)
                            w.does(Do::blind_start, 0, matched);
                        for (int n = 0; blind && n < 500 && w.heard() == 0; ++n) // The silence.
                            continue;
                        if (other_plays)
                            w.other();
                        const std::array before{w.settled(), w.other()};
                        w.other();
                        const HostInstance::Locked lock(w.core); // Follows what plays.
                        const auto box = w.report().reverb.match_gain;
                        told[other_plays ? 1 : 0] = box;
                        const auto ticked = with_match_loudness(w.settings, box, true);
                        w.give(ticked);
                        const std::array after{w.settled(), w.other()};
                        const std::string what = std::string(name) + (matched ? ", matched" : "") +
                                                 (blind ? ", blind" : "") +
                                                 (other_plays ? ", the other plays" : "") +
                                                 ", Gain " + std::to_string(gain);
                        for (const std::size_t i : {0U, 1U})
                            require(after[i] <= std::max(before[i], 1.f) * 1.001f,
                                    what + ": louder, " + std::to_string(before[i]) + " to " +
                                        std::to_string(after[i]));
                        if (std::string(name) == "two configurations")
                            require(ticked.gain_db == gain, what + ": nothing is matched");
                    }
                    if (blind)
                        require(told[0] == told[1], "the box tells the two apart");
                }
}

// Loudness a project saved, measured another way, serves until a filter is
// measured beside it: the same filter twice is then as loud as itself.
void saved_loudness() {
    auto one = slot(A, level(.5f), "one.wav"), two = slot(B, level(.25f), "two.wav");
    const double truly = *pink_level_db(level(.5f));
    one.loudness = {{HostLoudness::State::measured, truly + 1.77}};
    two.loudness = {{HostLoudness::State::measured, truly - 20 * std::log10(2.)}};
    Window w;
    w.load(decode_host_state(encode_host_state(state(pair(one, two)))), Kind::session);
    const auto bytes = w.saved();
    const double plays = w.settled(), other = w.other();
    is(plays, other * std::pow(10, -1.77 / 20), "the project sounds as it was saved");
    require(w.saved() == bytes, "and is saved as it was");
    w.other();
    w.beside(state(level(.5f)), "/music/one-again.wav");
    is(w.settled(), w.other(), "the same filter beside itself");
    w.beside(state(level(.25f)), "/music/two-again.wav");
    is(w.settled(), w.other(), "another beside it");

    // A preset that has a figure too, and No filter, whose level is exact.
    two.loudness = {{HostLoudness::State::measured, truly + 3}};
    const auto open = [&](Window& at) {
        at.load(decode_host_state(encode_host_state(state(pair(one, two)))), Kind::session);
    };
    Window preset;
    open(preset);
    auto same = slot(A, level(.5f));
    same.offset_db = -1; // Else it is saved as a filter without a comparison.
    same.loudness = {{HostLoudness::State::measured, truly}};
    preset.beside(decode_host_state(encode_host_state(state(alone(same)))), "/music/one.vstpreset");
    is(preset.settled(), preset.other(), "a preset beside a project's filter");
    Window none;
    open(none);
    none.does(Do::no_filter);
    is(none.settled(), none.other(), "No filter beside a project's filter");

    // The entry of a list for another rate, once a figure beside it is new.
    auto list = list_slot(A, .5f);
    list.loudness = {{HostLoudness::State::measured, truly + 1.77}, {}};
    auto file = slot(B, level(.5f), "file.wav");
    file.loudness = {{HostLoudness::State::measured, truly + 1.77}};
    auto both = pair(list, file);
    Window other_rate(HostSettings{}, {96000, 2, 2});
    other_rate.load(decode_host_state(encode_host_state(state(both))), Kind::session);
    other_rate.settled();
    Window again;
    again.load(decode_host_state(other_rate.saved()), Kind::session);
    is(again.settled(), again.other(), "a list's entry beside a file, at the first rate again");
}

void bytes() {
    for (const auto& e : {ComparisonEdit{Do::rename, 7, true, "Näme", 0xf1e2d3c4b5a69788},
                          ComparisonEdit{Do::put_back}, ComparisonEdit{Do::blind_reveal}})
        require(decode_comparison_edit(encode_comparison_edit(e)) == e, "an edit as bytes");
    const auto good = encode_comparison_edit({Do::play, 1});
    require(!decode_comparison_edit(good.substr(1)) && !decode_comparison_edit(""), "short");
    for (const auto& [at, value] :
         std::array<std::array<char, 2>, 4>{{{0, 9}, {1, 15}, {2, 8}, {3, 2}}}) {
        auto bad = good;
        bad[static_cast<std::size_t>(at)] = value;
        require(!decode_comparison_edit(bad), "byte " + std::to_string(at));
    }
}
} // namespace

int main(int argc, char** argv) {
    const auto failed = convolver::test::run_selected(
        {
            {"a_file_beside", a_file_beside},
            {"among_eight", among_eight},
            {"a_preset_of_one", a_preset_of_one},
            {"switching", switching},
            {"one_is_kept", one_is_kept},
            {"match_put_back", match_put_back},
            {"match_put_back_in_a_bank", match_put_back_in_a_bank},
            {"its_settings_are_there", its_settings_are_there},
            {"gain_moves_on", gain_moves_on},
            {"what_goes_keeps_its_level", what_goes_keeps_its_level},
            {"replaced_as_its_settings_come", replaced_as_its_settings_come},
            {"what_waits_is_removed", what_waits_is_removed},
            {"no_filter_left", no_filter_left},
            {"no_filter_has_no_gain", no_filter_has_no_gain},
            {"refused_edits", refused_edits},
            {"what_stays", what_stays},
            {"its_own_offset", its_own_offset},
            {"its_settings_are_late", its_settings_are_late},
            {"out_of_gains_range", out_of_gains_range},
            {"no_filter", no_filter},
            {"no_filter_is_refused", no_filter_is_refused},
            {"timing", timing},
            {"names_and_reference", names_and_reference},
            {"manual_takes_over", manual_takes_over},
            {"loudness_box", loudness_box},
            {"loudness_box_ticked", loudness_box_ticked},
            {"saved_loudness", saved_loudness},
            {"bytes", bytes},
        },
        argc, argv);
    if (failed)
        return 1;
    std::cout << "comparison edits passed\n";
}
