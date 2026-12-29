// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-4: the version before of a file kept beside the one Auto-Reload read
// again: what plays through several saves, what Keep Before and Keep Now
// leave, what is saved and restored, and what ends the comparison.
#include "cases.hpp"
#include "comparison_edit.hpp"
#include "comparison_window.hpp"
#include "host_log.hpp"
#include "host_report.hpp"
#include "host_report_codec.hpp"
#include "pair_instance.hpp"
#include "require.hpp"
#include <cmath>
#include <cstdint>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace convolver;
using namespace convolver::test::pairs;
namespace {
namespace pairs = convolver::test::pairs;
using ::convolver::test::require;
using Do = ComparisonEdit::Kind;

constexpr std::int64_t noon = 1'766'750'400; // 26 December 2025, 12:00 UTC.
const std::string room = "/music/room.cfg";

std::vector<HostFileStamp> stamped(std::int64_t changed) {
    HostFileStamp s;
    s.modified = static_cast<std::uint64_t>(changed);
    s.available = true;
    return {s};
}
HostRequest reads(std::int64_t changed, const std::string& path = room) {
    HostRequest r;
    r.kind = Kind::chosen_file;
    r.source = HostFilterSource::file;
    r.path = path;
    r.files = {path};
    r.stamps = stamped(changed);
    r.changed = changed;
    return r;
}
// The file as the user chose it, as Auto-Reload read it again, and as Reload.
HostChange choose(Window& w, HostState s, std::int64_t changed, const std::string& path = room) {
    return w.load(std::move(s), reads(changed, path));
}
HostChange follow(Window& w, HostState s, std::int64_t changed, const std::string& path = room) {
    auto r = reads(changed, path);
    r.reloaded = r.followed = true;
    return w.load(std::move(s), r);
}
HostChange reload(Window& w, HostState s, std::int64_t changed) {
    auto r = reads(changed);
    r.reloaded = true;
    return w.load(std::move(s), r);
}
std::uint32_t letter_of(Window& w, bool before) {
    const auto& held = w.filter().comparison();
    return before ? *held.before : held.now;
}
void play(Window& w, bool before) {
    if (const auto letter = letter_of(w, before); letter != w.filter().slot().letter)
        w.does(Do::play, letter);
}
// Keep Before, or Keep Now, with the settings it brings given as a host does.
void keep(Window& w, bool before) {
    if (const auto s = w.does(Do::remove, letter_of(w, !before)))
        w.give(*s);
}
// Chosen at half scale at noon, and saved again a minute later at `now`.
std::unique_ptr<Window> two(float now = .25f, HostSettings s = {}) {
    auto w = std::make_unique<Window>(s);
    choose(*w, state(level(.5f)), noon);
    w->settled();
    follow(*w, state(level(now)), noon + 60);
    w->settled();
    return w;
}
void versions(Window& w, bool before_plays, std::int64_t before, std::int64_t now,
              const std::string& what) {
    const auto c = w.compared();
    const auto names = version_names(before, now);
    require(w.filter().versions() && c.active && c.versions && c.match_levels, what + ": versions");
    require(c.sides[0].title == names.before && c.sides[1].title == names.now &&
                c.sides[0].plays == before_plays && c.sides[1].plays != before_plays,
            what + ": " + c.sides[0].title + ", " + c.sides[1].title);
    require(c.changed_at == names.now_time, what + ": when it changed");
    const auto r = w.report();
    const auto& watched = w.filter().version_now();
    require(r.filter_stamps == stamped(now) &&
                r.filter_watched == (watched.read_as ? watched.read_as : watched.number),
            what + ": the version watched");
    require(decode_report(encode_report(r)) == r, what + ": the report as bytes");
}
// Plays alone, as `heard`, in the slot the file was chosen for.
void alone(Window& w, double heard, const std::string& what) {
    require(!w.filter().partner() && w.filter().slot().letter == A, what + ": one filter");
    is(w.settled(), heard, what);
}
// A project saved now and opened by another instance.
void saved_as(Window& w, double heard, const std::string& what) {
    const auto state = w.filter().snapshot(w.settings, w.host.inputs);
    const auto bytes = encode_host_state(state.view());
    require(host_state_size_error(decode_host_state(bytes)).empty(), what + ": its size");
    Window again(w.settings);
    again.load(decode_host_state(bytes), Kind::session);
    require(!again.filter().partner(), what + ": a comparison was saved");
    alone(again, heard, what + ", opened again");
}

void through_several_saves() {
    const auto w = two();
    versions(*w, false, noon, noon + 60, "the first save");
    is(w->settled(), .25, "now plays");
    is(std::pow(10, *w->compared().sides[0].reduction_db / 20), .5, "before is matched to it");
    saved_as(*w, .25, "now");
    // The version before is one that a user can go back to, however often the
    // file is saved.
    follow(*w, state(level(.125f)), noon + 120);
    is(w->settled(), .125, "the second save");
    versions(*w, false, noon, noon + 120, "the second save");
    play(*w, true);
    is(w->settled(), .125, "before, matched");
    versions(*w, true, noon, noon + 120, "before plays");
    saved_as(*w, .125, "before");
    require(w->filter().accepted().changed == noon, "the filter that plays is the one before");
    // It plays on, matched to what the file now holds.
    const auto number = w->filter().accepted().number;
    follow(*w, state(level(.0625f)), noon + 180);
    is(w->settled(), .0625, "a save while before plays");
    versions(*w, true, noon, noon + 180, "a save while before plays");
    require(w->filter().accepted().number == number, "before was loaded again");
    play(*w, false);
    is(w->settled(), .0625, "now, after it");
    versions(*w, false, noon, noon + 180, "now plays again");
    require_text(w->log(), "Two versions of room.cfg, which was read again: Now (");
}

void what_does_not_compare() {
    // Written again with nothing changed in it.
    Window w;
    choose(w, state(level(.5f)), noon);
    follow(w, state(level(.5f)), noon + 60);
    require(!w.filter().partner() && w.filter().accepted().changed == noon + 60, "nothing changed");
    // Reload, as it always was.
    reload(w, state(level(.25f)), noon + 120);
    alone(w, .25, "Reload");
    // A preset that brings settings.
    auto preset = state(level(.5f), "Warm");
    preset.settings = with_gain(-6);
    follow(w, std::move(preset), noon + 180);
    require(!w.filter().partner(), "a preset with settings");
    // The first load, or another file.
    Window empty;
    follow(empty, state(level(.5f)), noon);
    require(!empty.filter().partner(), "nothing to compare with");
    follow(empty, state(level(.25f)), noon, "/music/other.cfg");
    require(!empty.filter().partner(), "another file");
    // Not kept where every slot is taken: it takes the place it had.
    empty.beside(state(level(.5f)), "/music/b.cfg");
    for (int i = 2; i < 8; ++i)
        empty.beside(state(level(.5f)), "/music/more.cfg");
    follow(empty, state(level(.125f)), noon + 60, "/music/other.cfg");
    require(empty.bank().slots.size() == max_bank_slots && !empty.filter().comparison().before,
            "eight");
    is(empty.settled(), .125, "eight");
}

// B of three filters is saved again while it plays: A and C wait as they were.
const std::string revised = "/music/b.cfg";
std::unique_ptr<Window> among(float now = .0625f, const std::string& name = {}) {
    auto w = std::make_unique<Window>();
    choose(*w, state(level(.5f)), noon, "/music/a.cfg");
    auto r = reads(noon, revised);
    r.beside = true;
    w->load(state(level(.25f), name), r);
    w->beside(state(level(.125f)), "/music/c.cfg");
    w->does(Do::compare, B);
    w->does(Do::play, B);
    is(w->settled(), .125, "matched to C");
    follow(*w, state(level(now), name), noon + 60, revised);
    is(w->settled(), now, "the save plays");
    return w;
}
std::vector<std::uint32_t> letters(const HostBank& bank) {
    std::vector<std::uint32_t> r;
    for (const auto& s : bank.slots)
        r.push_back(s.letter);
    return r;
}
// The slots a project saved now holds, and that every filter in it is as loud,
// opened again.
HostBank saved_bank(Window& w, double heard, const std::string& what) {
    const auto bytes = encode_host_state(w.filter().snapshot(w.settings, w.host.inputs).view());
    Window again(w.settings);
    again.load(decode_host_state(bytes), Kind::session);
    is(again.settled(), heard, what + ", opened again");
    const auto bank = again.bank();
    require(letters(bank) == std::vector<std::uint32_t>{A, B, C} && !bank.before,
            what + ": the slots saved");
    for (const auto letter : {A, B, C})
        if (letter != again.filter().slot().letter) {
            again.does(Do::play, letter);
            is(again.settled(), heard, what + ", another of them");
        }
    return bank;
}
void in_a_bank(Window& w, bool before_plays, const std::string& what) {
    const auto r = w.report();
    const auto& c = r.comparison;
    require(w.filter().versions() && c.versions && c.holds_versions &&
                c.sides[0].title.starts_with("Before") && c.sides[1].title.starts_with("Now") &&
                c.sides[0].slot == B && c.sides[1].slot == B && c.sides[0].plays == before_plays &&
                c.others.size() == 2 && c.others[0].title == "a.cfg" &&
                c.others[1].title == "c.cfg" && w.filter().shown_number() == B &&
                r.slot_labels[B] == "B · b.cfg" && r.slot_labels[3] == "D · (empty)",
            what + ": " + c.sides[0].title + ", " + c.sides[1].title + ", " + r.slot_labels[B] +
                ", " + r.slot_labels[3]);
    require(decode_report(encode_report(r)) == r, what + ": the report as bytes");
}

void among_other_filters() {
    const auto w = among();
    in_a_bank(*w, false, "saved again");
    auto kept = saved_bank(*w, .0625, "now");
    require(kept.playing == B && kept.partner == A, "what a project plays");
    play(*w, true);
    is(w->settled(), .0625, "before, matched");
    in_a_bank(*w, true, "before");
    saved_bank(*w, .0625, "before");
    // It plays on through another save.
    follow(*w, state(level(.03125f)), noon + 120, revised);
    is(w->settled(), .03125, "another save");
    in_a_bank(*w, true, "another save");
    kept = saved_bank(*w, .03125, "before, after another save");
    require(same_configuration(*kept.slots[1].filter, level(.25f)), "the version before");
    // No more can be added, or changed of either.
    require(!w->edit(Do::no_filter).refused.empty() &&
                !w->edit(Do::rename, B, false, "x").installed,
            "refused");
}

void one_of_a_bank_is_kept() {
    for (const bool before : {false, true})
        for (const bool plays : {false, true}) {
            const std::string what = std::string(before ? "before" : "now") + " kept while " +
                                     (plays ? "before" : "now") + " plays";
            const auto w = among();
            if (plays)
                play(*w, true);
            w->settled();
            keep(*w, before);
            is(w->settled(), .0625, what);
            const auto bank = w->bank();
            require(letters(bank) == std::vector<std::uint32_t>{A, B, C} && bank.playing == B &&
                        bank.partner == A && !bank.before && w->compared().newer == before &&
                        same_configuration(*in(bank, B).filter, level(before ? .25f : .0625f)),
                    what + ": what is held");
            require(w->filter().accepted().stamps == stamped(noon + 60), what + ": the file seen");
            saved_bank(*w, .0625, what);
            const auto put_back = w->compared().put_back;
            require(put_back.starts_with(before ? "Now (" : "Before ("), what + ": " + put_back);
            w->does(Do::put_back);
            is(w->settled(), .0625, what + ", put back");
            in_a_bank(*w, plays, what + ", put back");
            keep(*w, before);
            // The next save is compared with the one kept, and is as far below
            // its Gain as that was.
            const double own = std::pow(10, in(w->bank(), B).offset_db / 20);
            follow(*w, state(level(.01f)), noon + 180, revised);
            is(w->settled(), .01 * own, what + ", saved again");
            in_a_bank(*w, false, what + ", saved again");
        }
}

// The host's Filter Slot has one slot for both, and leaves them when it chooses
// another.
void the_host_switches_a_bank() {
    const auto w = among();
    const auto asks = [&](std::uint32_t slot) {
        w->core.host_slot(w->playing(), slot);
        w->settled();
        const HostInstance::Locked lock(w->core);
    };
    asks(B);
    in_a_bank(*w, false, "the slot it has");
    asks(A);
    is(w->settled(), .0625, "A");
    auto c = w->compared();
    require(!c.versions && c.holds_versions && w->filter().shown_number() == A &&
                c.others.size() == 2,
            "A, beside the version now");
    saved_bank(*w, .0625, "A");
    require(!w->edit(Do::blind_start, 0, true).refused.empty(), "blind, with a version hidden");
    asks(3); // Where nothing shows a filter.
    require(w->filter().shown_number() == A && w->filter().refused_slot() == 3U, "a hidden slot");
    asks(B);
    c = w->compared();
    require(!c.versions && c.sides[w->filter().plays_second() ? 1 : 0].title.starts_with("Now"),
            "B is the version now");
    w->does(Do::compare, *w->filter().comparison().before);
    in_a_bank(*w, false, "compared again");
    // The file is watched while either plays, and a save compares them again.
    asks(C);
    asks(B);
    follow(*w, state(level(.03125f)), noon + 120, revised);
    in_a_bank(*w, false, "a save");
    is(w->settled(), .03125, "a save");
    // From another filter, one of the two may go.
    asks(C);
    w->does(Do::remove, *w->filter().comparison().before);
    is(w->settled(), .03125, "C, once before has gone");
    require(letters(w->bank()) == std::vector<std::uint32_t>{A, B, C} && w->bank().playing == C &&
                in(w->bank(), B).source == "b.cfg",
            "now has the slot of both");
}

// Which version was chosen outlasts the host's choice of another filter: for
// the slot, for a project and for a restore of what plays already.
void the_version_chosen_last() {
    for (const bool before : {false, true}) {
        const std::string what = before ? "before" : "now";
        const auto w = among();
        play(*w, before);
        w->settled();
        const auto chosen = level(before ? .25f : .0625f);
        const auto asks = [&](std::uint32_t slot) {
            w->core.host_slot(w->playing(), slot);
            const double heard = w->settled();
            const HostInstance::Locked lock(w->core);
            is(heard, .0625, what + ", the host's choice");
        };
        const auto a_beside = [&](const std::string& when) {
            const auto c = w->compared();
            const auto& other = c.sides[w->filter().plays_second() ? 0 : 1];
            require(w->filter().slot().letter == A && !c.versions && c.holds_versions &&
                        other.title.starts_with(before ? "Before" : "Now") && other.slot == B,
                    what + ", A beside it: " + when);
        };
        asks(A);
        a_beside("the host chose it");
        const auto kept = saved_bank(*w, .0625, what + ", with A");
        require(kept.playing == A && kept.partner == B &&
                    same_configuration(*in(kept, B).filter, chosen),
                what + ": what a project holds");
        auto s = w->filter().snapshot(w->settings, w->host.inputs);
        s.settings = w->settings;
        w->load(decode_host_state(encode_host_state(s.view())), Kind::restore);
        is(w->settled(), .0625, what + ", restored");
        a_beside("restored");
        asks(B);
        const auto c = w->compared();
        require(c.sides[w->filter().plays_second() ? 1 : 0].title.starts_with(before ? "Before"
                                                                                     : "Now") &&
                    w->filter().shown_number() == B,
                what + ", the slot again");
        require(same_configuration(*w->filter().filter(), chosen), what + ": what the slot plays");
        // Removed beside A, the other version has its place there.
        asks(A);
        // The other may be there too, and a restore leaves it.
        const auto& head = w->filter().comparison();
        const auto shown = *head.partner, hidden = *head.hidden_version();
        w->does(Do::compare, hidden);
        w->load(decode_host_state(encode_host_state(s.view())), Kind::restore);
        require(w->filter().slot().letter == A && head.partner == hidden,
                what + ": a restore changed what A is compared with");
        // One with the other chosen brings that beside A, and asks the processor
        // anew, as the slots change places.
        w->does(Do::play, hidden);
        w->settled();
        asks(A);
        const auto requests = w->playing().requests();
        w->load(decode_host_state(encode_host_state(s.view())), Kind::restore);
        require(w->filter().slot().letter == A && head.partner == shown &&
                    head.before_chosen == before && w->playing().requests() > requests,
                what + ": a restore of the other version");
        w->does(Do::remove, *w->filter().comparison().partner);
        w->settled();
        require(w->bank().playing == A && w->bank().partner == B && !w->bank().before &&
                    !same_configuration(*in(w->bank(), B).filter, chosen),
                what + ": the other version stays");
    }
}

// The version kept stays on its side, whichever side the filter had.
void each_keeps_its_side() {
    for (const bool right : {false, true})
        for (const bool before : {false, true})
            for (const bool plays : {false, true}) {
                auto w = std::make_unique<Window>();
                choose(*w, state(level(.5f)), noon, right ? "/music/a.cfg" : revised);
                auto r = reads(noon, right ? revised : "/music/a.cfg");
                r.beside = true;
                w->load(state(level(.25f)), r);
                w->settled();
                if (right)
                    w->does(Do::play, B);
                w->settled();
                require(w->filter().plays_second() == right, "the side before the save");
                follow(*w, state(level(.125f)), noon + 60, revised);
                w->settled();
                require(w->filter().versions() && w->filter().plays_second(), "now is second");
                if (plays)
                    play(*w, true);
                w->settled();
                require(w->filter().plays_second() != plays, "before is first");
                keep(*w, before);
                w->settled();
                const auto c = w->compared();
                require(c.active && !c.versions && c.sides[before ? 0 : 1].plays,
                        std::string(before ? "Before" : "Now") + " changed sides");
            }
}

// The two are one slot: its mark, and its name.
void one_mark_and_one_name() {
    const auto w = among();
    w->does(Do::play, letter_of(*w, true));
    w->core.host_slot(w->playing(), A);
    w->settled();
    {
        const HostInstance::Locked lock(w->core);
    }
    w->core.host_slot(w->playing(), B);
    w->settled();
    {
        const HostInstance::Locked lock(w->core);
    }
    const auto marked = [&](bool on, const std::string& what) {
        const auto c = w->compared();
        std::size_t versions = 0;
        for (const auto& side : c.sides)
            if (side.slot == B) {
                ++versions;
                require(side.reference == on && side.name == "b.cfg", what);
            }
        for (const auto& other : c.others)
            if (other.slot == B) {
                ++versions;
                require(other.reference == on, what);
            }
        require(versions == 2, what + ": both");
    };
    marked(false, "no mark");
    w->does(Do::reference, w->filter().slot().letter, true);
    marked(true, "marked");
    w->does(Do::play, A);
    w->does(Do::compare, w->filter().comparison().now);
    w->does(Do::play, w->filter().comparison().now);
    marked(true, "marked, now plays");
    w->does(Do::reference, w->filter().comparison().now, false);
    marked(false, "the mark taken away by the other");
}

// The host's Filter Slot for a slot, as it says another was chosen there.
void switch_to(Window& w, std::uint32_t slot) {
    w.core.host_slot(w.playing(), slot);
    w.settled();
    const HostInstance::Locked lock(w.core);
}

// The mark of either is cleared through the other, though no other could be
// marked: the filters are not all for the same speakers.
void the_mark_is_cleared() {
    auto w = std::make_unique<Window>();
    choose(*w, state(level(.5f)), noon, "/music/a.cfg");
    auto r = reads(noon, revised);
    r.beside = true;
    w->load(state(level(.25f)), r);
    w->does(Do::play, B);
    w->does(Do::reference, B, true);
    auto one = level(.125f);
    one.output_channels = 1;
    one.paths.pop_back();
    w->beside(state(one), "/music/one speaker.cfg");
    w->settled();
    follow(*w, state(level(.2f)), noon + 60, revised);
    w->settled();
    switch_to(*w, A);
    switch_to(*w, B);
    const auto c = w->compared();
    const auto& plays = c.sides[w->filter().plays_second() ? 1 : 0];
    require(!c.versions && c.holds_versions && plays.plays && plays.reference &&
                plays.letter == w->filter().comparison().now && c.reference_refused.empty(),
            "the mark cannot be cleared: " + c.reference_refused);
    w->does(Do::reference, w->filter().slot().letter, false);
    const auto cleared = w->compared();
    require(!cleared.sides[0].reference && !cleared.sides[1].reference, "still marked");
    require_text(cleared.reference_refused, "different speakers");
}

// A blind test of the two hides which is which, and no other filter's name.
void names_in_a_blind_test() {
    const auto w = among();
    w->does(Do::blind_start, 0, true);
    const auto labels = w->report().slot_labels;
    require(labels[A] == "A · a.cfg" && labels[B] == "B · Blind comparison" &&
                labels[C] == "C · c.cfg",
            labels[A] + ", " + labels[B] + ", " + labels[C]);
}

// Another file in the place of the version that plays leaves it on its side.
void replaced_on_its_side() {
    for (const std::uint32_t beside : {A, C})
        for (const bool before : {false, true}) {
            const auto w = among();
            play(*w, before);
            w->settled();
            switch_to(*w, beside);
            switch_to(*w, B);
            const bool second = w->filter().plays_second();
            require(!w->filter().versions() && w->filter().partner()->letter == beside,
                    "beside another");
            choose(*w, state(level(.02f)), noon, "/music/other.wav");
            require(w->filter().slot().letter == B && w->filter().plays_second() == second,
                    "another file changed sides");
        }
    // Nor while the two versions are compared with each other.
    for (const bool before : {false, true}) {
        const auto w = among();
        play(*w, before);
        const bool second = w->filter().plays_second();
        require(w->filter().versions() && second != before, "the versions are compared");
        choose(*w, state(level(.02f)), noon, "/music/other.wav");
        require(!w->filter().comparison().before && w->filter().plays_second() == second,
                "another file in the place of both versions changed sides");
    }
}

// No filter, held where it cannot play, is in the way of no edit but the one that
// would play it.
void beside_no_filter() {
    const auto crossover = [](float gain) {
        auto c = level(gain);
        c.paths[1].inputs = c.paths[0].inputs;
        return state(std::move(c));
    };
    const auto dimmed = [](Window& w) {
        const auto c = w.compared();
        require_text(c.sides[c.sides[0].none ? 0 : 1].unavailable, "tweeter");
    };
    for (const bool before : {false, true}) {
        const auto w = std::make_unique<Window>();
        choose(*w, state(level(.5f)), noon, "/music/a.cfg");
        w->does(Do::no_filter);
        choose(*w, crossover(.3f), noon, revised);
        follow(*w, crossover(.2f), noon + 60, revised);
        w->settled();
        require(w->filter().versions(), "two versions of a crossover");
        keep(*w, before);
        require(w->filter().partner()->kind == HostSlotHead::Kind::no_filter &&
                    !w->filter().comparison().before,
                "one kept beside No filter");
        dimmed(*w);
        // Removed, it can be put back as it was; adding it is refused.
        w->does(Do::remove, w->filter().partner()->letter);
        require(w->compared().put_back == "No filter", w->compared().put_back);
        require(!w->edit(Do::no_filter).refused.empty(), "No filter beside a crossover");
        w->does(Do::put_back);
        dimmed(*w);
        // Or chosen again beside the one that plays.
        w->beside(crossover(.1f), "/music/c.cfg");
        w->does(Do::compare, w->filter().other(0).letter);
        require(!w->edit(Do::play, w->filter().partner()->letter).refused.empty(), "it may play");
    }
}

// Nor is one kept that would leave the host unable to switch them.
void not_past_the_hosts_limit() {
    const auto w = std::make_unique<Window>();
    choose(*w, state(level(.5f)), noon, "/music/a.cfg");
    w->beside(state(level(.5f)), "/music/b.cfg");
    w->beside(state(level(.5f)), "/music/c.cfg");
    w->does(Do::compare, B);
    w->does(Do::play, B);
    const auto heavy = [](float gain) { // About 170 MiB prepared, for two channels.
        auto c = level(gain, 48000, 0, 1);
        c.paths[0].impulse.resize(5U * 1024U * 1024U);
        return c;
    };
    choose(*w, state(heavy(.25f)), noon, "/music/long.cfg");
    w->settled();
    require(w->filter().host_switching(w->host).on, "one long filter");
    follow(*w, state(heavy(.125f)), noon + 60, "/music/long.cfg");
    require(same_configuration(*w->filter().filter(), heavy(.125f)), "the save plays");
    require(!w->filter().comparison().before && w->filter().host_switching(w->host).on &&
                letters(w->bank()) == std::vector<std::uint32_t>{A, B, C} && w->bank().playing == B,
            "the version before was kept");
}

void a_bank_is_restored() {
    for (const bool before : {false, true}) {
        const std::string what = before ? "before" : "now";
        const auto w = among();
        const auto take = [&] {
            auto s = w->filter().snapshot(w->settings, w->host.inputs);
            s.settings = w->settings;
            return encode_host_state(s.view());
        };
        play(*w, before);
        w->settled();
        const auto saved = take();
        play(*w, !before);
        w->settled();
        w->load(decode_host_state(saved), Kind::restore);
        is(w->settled(), .0625, what + " restored");
        in_a_bank(*w, before, what + " restored");
        w->load(decode_host_state(saved), Kind::restore);
        in_a_bank(*w, before, what + " restored again");
    }
    // One of other filters ends it.
    const auto w = among();
    const auto saved = encode_host_state(w->filter().snapshot(w->settings, 2).view());
    w->does(Do::remove, A);
    require(w->filter().comparison().before.has_value(), "A went, and a version with it");
    w->load(decode_host_state(saved), Kind::restore);
    require(!w->filter().comparison().before &&
                letters(w->bank()) == std::vector<std::uint32_t>{A, B, C},
            "a project with A");
}

void another_file_in_a_bank() {
    for (const bool before : {false, true}) {
        const auto w = among();
        play(*w, before);
        w->settled();
        choose(*w, state(level(.02f)), noon, "/music/other.wav");
        is(w->settled(), .02, "another file");
        const auto bank = w->bank();
        require(letters(bank) == std::vector<std::uint32_t>{A, B, C} && bank.playing == B &&
                    bank.partner == A && !bank.before && in(bank, B).source == "other.wav",
                "it has the slot of both");
    }
}

void one_that_cannot_be_read() {
    const auto w = two();
    const auto refused = [&](HostState s) {
        try {
            follow(*w, std::move(s), noon + 120);
        } catch (const std::invalid_argument&) {
            w->core.refuse(false);
            return true;
        }
        return false;
    };
    for (const bool before : {false, true}) {
        play(*w, before);
        w->settled();
        const auto watched = w->report().filter_watched;
        require(refused(state(level(1, 44100))), "a version for another rate was taken");
        versions(*w, before, noon, noon + 60, "one refused");
        is(w->settled(), .25, "one refused");
        // The reason stays, and the window does not read the file again, while
        // the user goes on comparing, and once one is kept.
        const auto still = [&](const std::string& what) {
            const auto r = w->report();
            require(!r.filter_refused.empty() && w->filter().failure_shown() &&
                        r.filter_watched == watched && r.filter_stamps == stamped(noon + 60),
                    what + (before ? ", before" : ", now") +
                        ": why the newest was refused: " + r.filter_refused + ", " +
                        std::to_string(r.filter_watched) + " not " + std::to_string(watched));
        };
        for (const bool other : {!before, before}) {
            play(*w, other);
            still("a switch");
        }
        w->does(Do::match_levels, 0, false);
        w->does(Do::match_levels, 0, true);
        still("Match levels");
        keep(*w, before);
        still("one kept");
        w->does(Do::put_back);
        still("put back");
    }
    // The next one that can be read ends it.
    follow(*w, state(level(.125f)), noon + 180);
    require(w->report().filter_refused.empty() && !w->filter().rejection(), "a version was read");
    versions(*w, true, noon, noon + 180, "one read after it");
}

// EDGE-1: a list is a version as any filter, with each entry's own level.
void lists() {
    Window w;
    const auto listed = [](float gain) {
        HostState s;
        s.list = list_slot(A, gain, "48.cfg").list;
        return s;
    };
    choose(w, listed(.5f), noon);
    is(w.settled(), .5, "a list");
    follow(w, listed(.5f), noon + 30);
    require(!w.filter().partner(), "a list with nothing changed");
    follow(w, listed(.25f), noon + 60);
    versions(w, false, noon + 30, noon + 60, "a list read again");
    is(w.settled(), .25, "its new entry");
    play(w, true);
    is(w.settled(), .25, "its old entry, matched");
    saved_as(w, .25, "the list before");
    keep(w, true);
    alone(w, .25, "the list before, kept");
    require(w.filter().list() && w.filter().list()->size() == 2, "the whole list is kept");
    // Matched in timing too, at a rate that plays the second entry.
    Window v({}, {96000, 2, 2});
    choose(v, listed(.5f), noon);
    v.settled();
    follow(v, listed(.25f), noon + 60);
    v.does(Do::match_timing, 0, true);
    for (const bool before : {false, true}) {
        play(v, before);
        const double heard = v.settled();
        const auto bytes = encode_host_state(v.filter().snapshot(v.settings, 2).view());
        Window again(v.settings, v.host);
        again.load(decode_host_state(bytes), Kind::session);
        is(again.settled(), heard, "a list's second entry, saved");
    }
}

void one_is_kept() {
    for (const auto mode : {GainMode::set, GainMode::estimate, GainMode::no_clipping})
        for (const bool before : {false, true})
            for (const bool plays : {false, true}) {
                const std::string what = "mode " + std::to_string(static_cast<int>(mode)) +
                                         (before ? ", before" : ", now") + " is kept" +
                                         (plays == before ? "" : " while the other plays");
                const auto w = two(.25f, with_gain(mode == GainMode::set ? -3 : 0, mode));
                if (plays)
                    play(*w, true);
                const double heard = w->settled();
                keep(*w, before);
                alone(*w, heard, what);
                saved_as(*w, heard, what);
                const auto& kept = w->filter().accepted();
                const auto c = w->compared();
                // The file as it is on disk was seen, whichever plays.
                require(kept.changed == (before ? noon : noon + 60) &&
                            kept.stamps == stamped(noon + 60),
                        what + ": the version watched");
                require(c.newer == before && kept.newer.has_value() == before,
                        what + ": a newer one on disk");
                const auto names = version_names(noon, noon + 60);
                if (before)
                    require(c.kept_title == names.before && c.newer_at == names.now_time,
                            what + ": " + c.kept_title + ", " + c.newer_at);
                require(c.put_back == (before ? names.now : names.before),
                        what + ": Put Back " + c.put_back);
                const auto back = w->does(Do::put_back);
                if (back)
                    w->give(*back);
                is(w->settled(), heard, what + ", put back");
                versions(*w, plays, noon, noon + 60, what + ", put back");
                // Kept again, and the next save compares with the one kept.
                keep(*w, before);
                follow(*w, state(level(.03125f)), noon + 120);
                w->settled();
                versions(*w, false, before ? noon : noon + 60, noon + 120, what + ", saved again");
                require(!w->compared().newer, what + ", saved again");
            }
}

void reload_compares_again() {
    const auto w = two();
    play(*w, true);
    keep(*w, true);
    w->settled();
    reload(*w, state(level(.25f)), noon + 60);
    versions(*w, false, noon, noon + 60, "reloaded");
    // Reload during a comparison replaces the version now.
    reload(*w, state(level(.125f)), noon + 120);
    versions(*w, false, noon, noon + 120, "reloaded in a comparison");
    // After Keep Now it is a reload as any other.
    keep(*w, false);
    reload(*w, state(level(.5f)), noon + 180);
    require(!w->filter().partner(), "reloaded alone");
}

void another_file_ends_it() {
    for (const bool before : {false, true}) {
        const auto w = two();
        play(*w, before);
        w->settled();
        choose(*w, state(level(.75f)), noon, "/music/other.wav");
        alone(*w, .75, "another file");
        require(!w->compared().newer, "another file has a newer version");
        // The file chosen again is one the user chose, and not a version of it.
        const auto again = two();
        choose(*again, state(level(.75f)), noon + 120);
        alone(*again, .75, "the same file chosen");
    }
    // A preset that brings settings, saved over the one that plays.
    const auto w = two();
    auto preset = state(level(.75f));
    preset.settings = with_gain(0);
    follow(*w, std::move(preset), noon + 120);
    alone(*w, .75, "a preset with settings");
    // ROBUST-68: a preset saved over it that brings settings, as a host saves
    // them, whose filter is alone or in the slot a comparison left it. It
    // plays, and is saved, as it is when it is chosen afresh, whichever
    // version played and whether the file had named itself.
    for (const std::string name : {"", "Room"})
        for (const bool before : {false, true})
            for (const int kind : {0, 1, 2, 3, 4}) {
                const std::string what = "preset " + std::to_string(kind) + " over " +
                                         (before ? "before" : "now") + " named \"" + name + "\"";
                const auto saved = [&] {
                    auto s = kind == 0 ? state(level(.75f)) : state(pairs::alone([&] {
                        auto kept = kind == 3 ? list_slot(B, .75f) : pairs::slot(B, level(.75f));
                        kept.offset_db = kind == 1 ? 0 : -6;
                        kept.name = kind == 1 ? "" : "Night";
                        kept.delay_ms = kind == 4 ? 5 : 0;
                        return kept;
                    }()));
                    s.settings = with_gain(0);
                    return s;
                };
                Window afresh, v;
                choose(afresh, saved(), noon);
                const double heard = afresh.settled();
                is(heard, kind > 1 ? .75 * std::pow(10, -.3) : .75, what + ", chosen");
                choose(v, state(level(.5f)), noon);
                follow(v, state(level(.25f), name), noon + 60);
                play(v, before);
                v.settled();
                follow(v, saved(), noon + 120);
                alone(v, heard, what);
                require(v.filter().slot().delay_ms == afresh.filter().slot().delay_ms,
                        what + ": its delay");
                require(v.report().filter_name == (kind > 1 ? "Night" : "room.cfg"),
                        what + ": " + v.report().filter_name);
                saved_as(v, heard, what);
            }
    // One with an offset, a delay and a Gain, read again as one with others,
    // and then as one with neither. By Reload too.
    for (const bool followed : {true, false}) {
        Window v;
        for (const double offset : {-6., -3., 0.}) {
            auto kept = pairs::slot(B, level(.75f));
            kept.offset_db = offset;
            kept.delay_ms = -offset;
            auto s = offset != 0 ? state(pairs::alone(std::move(kept))) : state(level(.75f));
            s.settings = with_gain(0);
            if (followed)
                follow(v, std::move(s), noon);
            else
                reload(v, std::move(s), noon);
            is(v.settled(), .75 * std::pow(10, offset / 20), "an offset read again");
            require(v.filter().slot().delay_ms == -offset, "a delay read again");
        }
    }
}

// ROBUST-68 with others held: a preset that brings settings takes the slot of the
// two versions with its own offset and name, whether it is their file read again
// or another one chosen, and the rest stay.
void a_preset_over_versions_in_a_bank() {
    for (const std::string name : {"", "Room"})
        for (const bool before : {false, true})
            for (const bool alone_in_a_slot : {false, true})
                for (const bool again : {false, true}) {
                    const std::string what = std::string(alone_in_a_slot ? "a slot" : "a filter") +
                                             (again ? " read again" : " chosen") + " over " +
                                             (before ? "before" : "now") + " named \"" + name +
                                             "\"";
                    const auto w = among(.0625f, name);
                    play(*w, before);
                    w->settled();
                    auto s = state(level(.75f));
                    if (alone_in_a_slot) {
                        auto kept = pairs::slot(A, level(.75f));
                        kept.offset_db = -6;
                        kept.name = "Night";
                        s = state(pairs::alone(std::move(kept)));
                    }
                    s.settings = with_gain(0);
                    if (again)
                        follow(*w, std::move(s), noon + 120, revised);
                    else
                        choose(*w, std::move(s), noon + 120, "/music/other.vstpreset");
                    const auto bank = w->bank();
                    const auto held = in(bank, B);
                    require(letters(bank) == std::vector<std::uint32_t>{A, B, C} && !bank.before &&
                                bank.playing == B && same_configuration(*held.filter, level(.75f)),
                            what + ": what is held");
                    require(held.offset_db == (alone_in_a_slot ? -6 : 0) && !held.preset_name &&
                                held.name == (alone_in_a_slot ? "Night" : ""),
                            what + ": its offset and name, \"" + held.name + "\"");
                    saved_bank(*w, w->settled(), what);
                    w->does(Do::match_levels, 0, false);
                    is(w->settled(), alone_in_a_slot ? .75 * std::pow(10, -.3) : .75, what);
                }
    // A mark on either version, whichever plays, stays with the file.
    for (const bool marked : {false, true})
        for (const bool plays : {false, true})
            for (const bool again : {false, true}) {
                const auto w = among();
                play(*w, marked);
                w->settled();
                for (const auto slot : {A, B}) { // Marked beside A: the two alone take no mark.
                    w->core.host_slot(w->playing(), slot);
                    w->settled();
                    const HostInstance::Locked lock(w->core);
                }
                w->does(Do::reference, letter_of(*w, marked), true);
                w->does(Do::compare, letter_of(*w, !marked));
                require(w->filter().versions(), "the two compared again");
                play(*w, plays);
                w->settled();
                auto s = state(level(.75f));
                s.settings = with_gain(0);
                if (again)
                    follow(*w, std::move(s), noon + 120, revised);
                else
                    choose(*w, std::move(s), noon + 120, "/music/other.vstpreset");
                require(in(w->bank(), B).reference == again,
                        std::string("the mark on ") + (marked ? "before" : "now") + " while " +
                            (plays ? "before" : "now") + " plays, " +
                            (again ? "read again" : "another chosen"));
            }
}

// The host chose another filter while two versions are held: what is removed then
// is named for what it is.
void removed_after_the_host_switched() {
    for (const bool before : {false, true})
        for (const bool version : {false, true}) {
            const std::string what = std::string(version ? before ? "before" : "now" : "A") +
                                     " removed, the slot at " + (before ? "before" : "now");
            const auto w = among();
            play(*w, before);
            w->settled();
            w->core.host_slot(w->playing(), A);
            w->settled();
            {
                const HostInstance::Locked lock(w->core);
            }
            const auto c = w->compared();
            const auto& side = c.sides[(c.sides[0].slot == A) == version ? 1 : 0];
            w->does(Do::remove, static_cast<std::uint32_t>(side.letter));
            const auto named = w->compared().put_back;
            require(named == side.title && named.starts_with(!version ? "a.cfg"
                                                             : before ? "Before ("
                                                                      : "Now ("),
                    what + ": Put Back " + named + ", not " + side.title);
        }
}

void refused_edits() {
    const auto w = two();
    for (const auto kind : {Do::rename, Do::reference, Do::no_filter})
        for (const auto letter : {A, B}) {
            const auto done = w->edit(kind, letter, true, "Mine");
            require(!done.refused.empty() && !done.installed, "an edit of two versions was taken");
        }
    std::string why;
    try {
        w->beside(state(level(1)), "/music/three.wav");
    } catch (const std::invalid_argument& e) {
        why = e.what();
        w->core.refuse(false);
    }
    require_text(why, "Keep one of the versions first");
    versions(*w, false, noon, noon + 60, "after them");
    // Both boxes are the user's.
    w->does(Do::match_levels, 0, false);
    is(w->settled(), .25, "now, not matched");
    play(*w, true);
    is(w->settled(), .5, "before, not matched");
    saved_as(*w, .5, "before, not matched");
}

// A host restores what it saved, as when it undoes something else.
void restored() {
    for (const bool matched : {true, false})
        for (const bool saved : {true, false})
            for (const bool plays : {true, false}) {
                const std::string what = std::string(saved ? "before" : "now") +
                                         " restored while " + (plays ? "before" : "now") + " plays";
                const auto w = two();
                if (!matched)
                    w->does(Do::match_levels, 0, false);
                play(*w, saved);
                const double heard = w->settled();
                const auto take = [&] {
                    auto s = w->filter().snapshot(w->settings, w->host.inputs);
                    s.settings = w->settings;
                    return encode_host_state(s.view());
                };
                const auto bytes = take();
                play(*w, plays);
                w->settled();
                w->load(decode_host_state(bytes));
                is(w->settled(), heard, what);
                require(w->filter().versions() &&
                            (w->filter().slot().letter == letter_of(*w, true)) == saved &&
                            w->filter().comparison().match_levels == matched,
                        what + ": the comparison");
                require(take() == bytes, what + ": saved again");
                // Another level is another moment, and is played as it was.
                auto other = decode_host_state(bytes);
                HostSlot s = other.bank ? other.bank->slots.front() : HostSlot{};
                if (!other.bank)
                    s.filter = std::make_shared<const Configuration>(*other.configuration);
                s.offset_db -= 2;
                other.configuration.reset();
                HostBank one;
                one.playing = s.letter;
                one.delays_known = s.delay_ms != 0;
                one.slots.push_back(std::move(s));
                other.bank = std::make_shared<const HostBank>(std::move(one));
                w->load(std::move(other));
                alone(*w, heard * std::pow(10, -2 / 20.), what + ", quieter");
            }
}

// Output settings that a restore changes act on what plays, at once, if the
// version restored is the one that plays, and otherwise wait for the other.
void restored_outputs() {
    for (const bool before : {true, false})
        for (const bool same : {true, false}) {
            const std::string what = std::string(before ? "before" : "now") + " restored over " +
                                     (same ? "itself" : "the other");
            const auto w = two();
            play(*w, before);
            w->settled();
            const auto bytes = encode_host_state(w->filter().snapshot(w->settings, 2).view());
            play(*w, before == same);
            w->settled();
            const auto published = w->playing().publications();
            auto s = decode_host_state(bytes);
            s.outputs.emplace(2);
            (*s.outputs)[0].trim_db = -6;
            w->load(std::move(s));
            require(w->filter().versions(), what + ": the comparison");
            require((w->playing().publications() == published) == same,
                    what + (same ? ": prepared again" : ": the old filter had the new settings"));
            is(w->settled(), .25 * std::pow(10, -6 / 20.), what);
        }
}

// The host's undo of something older than the save: that state holds no
// comparison, and Match levels is not turned off to fit it in.
void restored_from_before_the_save() {
    Window w;
    choose(w, state(level(.5f)), noon);
    w.settled();
    auto s = w.filter().snapshot(w.settings, w.host.inputs);
    s.settings = w.settings;
    const auto bytes = encode_host_state(s.view());
    follow(w, state(level(.25f)), noon + 60);
    w.settled();
    w.load(decode_host_state(bytes));
    alone(w, .5, "the state from before the save");
    // Match levels leaves the quieter as it is, so before a louder save
    // nothing has to end.
    Window louder;
    choose(louder, state(level(.5f)), noon);
    louder.settled();
    follow(louder, state(level(1)), noon + 60);
    louder.settled();
    louder.load(decode_host_state(bytes));
    is(louder.settled(), .5, "before a louder save");
    versions(louder, true, noon, noon + 60, "before a louder save");
}

void timing() {
    Window w;
    choose(w, state(level(.5f, 48000, 480)), noon);
    follow(w, state(level(.25f)), noon + 60);
    w.settled();
    require(!w.compared().match_timing, "Match timing is on");
    w.does(Do::match_timing, 0, true);
    w.settled();
    require(near_db(*w.compared().sides[1].delay_ms, 10), "now waits for before");
    saved_as(w, .25, "now, delayed");
    const auto s = decode_host_state(encode_host_state(w.filter().snapshot(w.settings, 2).view()));
    require(s.bank && s.bank->slots.size() == 1 && near_db(s.bank->slots[0].delay_ms, 10),
            "its delay was not saved");
}

void its_name() {
    // Seconds only within one minute; the date only on another day.
    const auto far = version_names(noon, noon + 86400 * 2);
    require(far.before.starts_with("Before (26 December, ") ||
                far.before.starts_with("Before (27 December, "),
            far.before);
    require(far.before.size() == std::string("Before (26 December, 12:00)").size(), far.before);
    const auto near = version_names(noon, noon + 5);
    require(near.now.ends_with(":05)") && near.before.ends_with(":00)"), near.now);
    const auto unknown = version_names(0, 0);
    require(unknown.before == "Before" && unknown.now == "Now" && unknown.now_time.empty(),
            unknown.now);
}
// To the host both versions are the slot the file was chosen for.
void one_filter_slot() {
    const auto w = two();
    const auto host_asks = [&](std::uint32_t number) {
        w->core.host_slot(w->playing(), number);
        w->settled();
        const HostInstance::Locked lock(w->core);
    };
    const auto shows = [&](const std::string& what) {
        require(w->core.shown_slot() == A, what + ": the slot");
        const auto labels = w->report().slot_labels;
        require(labels[A] == "A · room.cfg" && labels[B] == "B · (empty)",
                what + ": " + labels[A] + ", " + labels[B]);
    };
    for (const bool before : {false, true}) {
        play(*w, before);
        const std::string what = before ? "Before" : "Now";
        shows(what);
        host_asks(A); // What it shows already.
        versions(*w, before, noon, noon + 60, what + ", the slot repeated");
        host_asks(B);
        versions(*w, before, noon, noon + 60, what + ", an empty slot");
        require_text(slot_refusal(w->filter()), "Filter Slot chose B, which is empty; A plays");
        host_asks(A);
        require(!w->filter().refused_slot(), what + ": still refused");
        versions(*w, before, noon, noon + 60, what + ", the slot again");
        shows(what + ", again");
    }
    // The same while nothing plays, as a project may be saved then.
    play(*w, true);
    w->core.stop(true);
    const auto stopped = [&](std::uint32_t number, bool before) {
        w->core.ask_slot(number);
        const HostInstance::Locked lock(w->core);
        require((w->filter().slot().letter == letter_of(*w, true)) == before,
                "stopped, slot " + std::to_string(number));
    };
    stopped(A, true); // What it shows.
    stopped(B, true);
    stopped(A, true); // The one that played last.
    w->start(w->host);
    play(*w, true);
    keep(*w, true);
    shows("Before kept");
    alone(*w, .25, "Before kept"); // As loud as it was matched to be.
}
} // namespace

int main(int argc, char** argv) {
    const auto failed = convolver::test::run_selected(
        {
            {"through_several_saves", through_several_saves},
            {"what_does_not_compare", what_does_not_compare},
            {"among_other_filters", among_other_filters},
            {"one_of_a_bank_is_kept", one_of_a_bank_is_kept},
            {"the_host_switches_a_bank", the_host_switches_a_bank},
            {"the_version_chosen_last", the_version_chosen_last},
            {"each_keeps_its_side", each_keeps_its_side},
            {"one_mark_and_one_name", one_mark_and_one_name},
            {"the_mark_is_cleared", the_mark_is_cleared},
            {"names_in_a_blind_test", names_in_a_blind_test},
            {"replaced_on_its_side", replaced_on_its_side},
            {"beside_no_filter", beside_no_filter},
            {"not_past_the_hosts_limit", not_past_the_hosts_limit},
            {"a_bank_is_restored", a_bank_is_restored},
            {"another_file_in_a_bank", another_file_in_a_bank},
            {"one_that_cannot_be_read", one_that_cannot_be_read},
            {"lists", lists},
            {"one_is_kept", one_is_kept},
            {"reload_compares_again", reload_compares_again},
            {"another_file_ends_it", another_file_ends_it},
            {"a_preset_over_versions_in_a_bank", a_preset_over_versions_in_a_bank},
            {"removed_after_the_host_switched", removed_after_the_host_switched},
            {"refused_edits", refused_edits},
            {"restored", restored},
            {"restored_outputs", restored_outputs},
            {"restored_from_before_the_save", restored_from_before_the_save},
            {"timing", timing},
            {"its_name", its_name},
            {"one_filter_slot", one_filter_slot},
        },
        argc, argv);
    if (failed)
        return 1;
    std::cout << "file versions passed\n";
}
