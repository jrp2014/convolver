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
    const auto kept = *w.filter().comparison().before;
    if (before)
        return kept;
    const auto playing = w.filter().slot().letter;
    return playing == kept ? w.filter().partner()->letter : playing;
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
    // Filters the user compares keep their slots.
    empty.beside(state(level(.5f)), "/music/b.cfg");
    follow(empty, state(level(.125f)), noon + 60, "/music/other.cfg");
    require(empty.filter().partner() && !empty.filter().versions(), "a pair");
    is(empty.settled(), .125, "a pair");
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
        versions(*w, false, noon, noon + 60, what + ", the slot again");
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
    stopped(A, false);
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
            {"one_that_cannot_be_read", one_that_cannot_be_read},
            {"lists", lists},
            {"one_is_kept", one_is_kept},
            {"reload_compares_again", reload_compares_again},
            {"another_file_ends_it", another_file_ends_it},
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
