// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-4: what the windows say of two filters compared, and what each item of
// the Choose Filter menu does.
#include "cases.hpp"
#include "comparison_view.hpp"
#include "gain_rules.hpp"
#include "host_log.hpp"
#include "require.hpp"
#include <algorithm>
#include <iostream>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace convolver;
using namespace convolver::view;
namespace {
using ::convolver::test::require;
using Kind = ComparisonEdit::Kind;
using Does = ComparisonItem::Does;

void same(const std::string& is, const std::string& wanted) {
    require(is == wanted, "\"" + is + "\", not \"" + wanted + "\"");
}
// A plays, 1.1 dB too loud for B.
HostWindowFacts two() {
    HostWindowFacts f;
    auto& c = f.comparison;
    c.active = c.match_levels = c.can_compare = true;
    c.sides[0].title = c.sides[0].name = "one.wav";
    c.sides[0].plays = true;
    c.sides[0].reduction_db = -1.1;
    c.sides[0].total_db = -4.1;
    c.sides[1].letter = c.sides[1].slot = 1;
    c.sides[1].title = c.sides[1].name = "two.wav";
    c.sides[1].reduction_db = 0;
    c.sides[1].total_db = -3;
    return f;
}
const ComparisonItem& item(const std::vector<ComparisonItem>& items, const std::string& title) {
    const auto found = std::ranges::find(items, title, &ComparisonItem::title);
    if (found == items.end()) {
        std::string all;
        for (const auto& i : items)
            all += "\n  " + i.title;
        require(false, "no item \"" + title + "\" in:" + all);
    }
    return *found;
}

void sides() {
    auto silent = two();
    silent.comparison.sides[0].unavailable = "Never play unfiltered sound is on.";
    same(comparison_content(silent, {}, 48000).sides[0].title, "A · one.wav (silent)");
    require(!comparison_content({}, {}, 48000).shown, "shown for one filter");
    auto f = two();
    auto c = comparison_content(f, {}, 48000);
    require(c.shown && c.match_levels && !c.timing_shown, "what is shown");
    same(c.question, "Which do you prefer?");
    same(c.sides[0].title, "✓ Playing A · one.wav");
    same(c.sides[0].detail, "matched −1.1 dB");
    same(c.sides[0].spoken, "Playing A · one.wav, matched −1.1 dB");
    same(c.sides[1].title, "Play B · two.wav");
    same(c.sides[1].detail, "matched 0.0 dB");
    require(!c.sides[0].enabled && c.sides[1].enabled, "what can be pressed");
    // Asked for, and not heard yet.
    c = comparison_content(f, 48000 * 14 / 10, 48000);
    same(c.sides[0].title, "A · one.wav plays in 1.4 s");
    same(c.sides[1].title, "Play B · two.wav");
    // Unmatched, one without a level, and one that cannot play.
    f.comparison.match_levels = false;
    c = comparison_content(f, {}, 48000);
    same(c.sides[0].detail, "plays at −4.1 dB");
    same(c.sides[1].detail, "plays at −3.0 dB");
    f.comparison.match_levels = true;
    f.comparison.sides[1].silent = true;
    f.comparison.sides[0].reference = true;
    c = comparison_content(f, {}, 48000);
    same(c.question, "Which correction do you prefer?");
    same(c.sides[0].detail, "Uncorrected reference · plays at −4.1 dB");
    same(c.sides[1].detail, "silent: not matched");
    f.comparison.sides[1].unavailable = "Never play unfiltered sound is on.";
    c = comparison_content(f, {}, 48000);
    require(!c.sides[1].enabled, "it can be pressed");
    same(c.sides[1].detail, "Never play unfiltered sound is on.");
}

void timing() {
    auto f = two();
    f.comparison.sides[1].later_ms = .9;
    require(!comparison_content(f, {}, 48000).timing_shown, "too little to match");
    f.comparison.sides[1].later_ms = 25.06;
    auto c = comparison_content(f, {}, 48000);
    require(c.timing_shown && c.timing_enabled && !c.match_timing, "offered");
    same(c.sides[1].detail, "matched 0.0 dB · arrives 25.1 ms later");
    require(c.timing_help.starts_with("B arrives 25.1 ms later."), c.timing_help);
    f.comparison.match_timing = true;
    f.comparison.sides[0].delay_ms = 25.06;
    c = comparison_content(f, {}, 48000);
    same(c.sides[0].detail, "matched −1.1 dB · delayed 25.1 ms");
    same(c.sides[1].detail, "matched 0.0 dB");
    f.comparison.match_timing = false;
    f.comparison.sides[1].later_ms = 2001;
    c = comparison_content(f, {}, 48000);
    require(c.timing_shown && !c.timing_enabled, "more than it can delay");
    // On, and the filters are as one now: it can still be turned off.
    f.comparison.sides[1].later_ms.reset();
    f.comparison.match_timing = true;
    c = comparison_content(f, {}, 48000);
    require(c.timing_shown && c.timing_enabled, "gone while on");
}

void note() {
    ComparisonNote n;
    n.read(two());
    same(n.text(), ""); // A project that has two already.
    n.read({});
    n.read(two());
    same(n.text(), "Click A or B to hear it. A now plays 1.1 dB lower, to match B.");
    n.read(two());
    require(!n.text().empty(), "gone before it was read");
    n.acted({});
    n.read(two());
    same(n.text(), "");
    n.acted({.problem = "no filter was removed", .fix = "Load one."});
    n.read(two());
    same(n.text(), "No filter was removed. Load one.");
    auto another = two();
    another.filter_request = 7;
    n.read(another);
    same(n.text(), "");
    n.read({});
    auto level = two();
    level.comparison.sides[0].reduction_db = 0;
    n.read(level);
    same(n.text(), "Click A or B to hear it.");
    n.read({});
    same(n.text(), "");
}

void menu() {
    require(comparison_items({}).empty(), "without a filter");
    HostWindowFacts f;
    same(choose_file_title(f), "Choose File…");
    f.comparison.can_compare = true;
    auto items = comparison_items(f);
    require(items.size() == 2, "one filter alone");
    require(item(items, "Compare With Another Filter…").does == Does::choose_file, "a file");
    const auto none = item(items, "Compare With No Filter");
    require(none.enabled && none.edit.kind == Kind::no_filter, "No filter");
    f.comparison.no_filter_refused = "Not for a crossover.";
    items = comparison_items(f);
    require(!item(items, "Compare With No Filter").enabled &&
                item(items, "Compare With No Filter").help == "Not for a crossover.",
            "refused");
    f = two();
    f.comparison.put_back = "three.wav";
    items = comparison_items(f);
    same(choose_file_title(f), "Replace This Filter…");
    require(item(items, "Rename A…").does == Does::ask_name &&
                item(items, "Rename A…").edit == ComparisonEdit{Kind::rename, 0, false, "one.wav"},
            "a name");
    same(name_question(item(items, "Rename A…")), "Name for A:");
    require(item(items, "Mark A as Uncorrected Reference").edit ==
                ComparisonEdit{Kind::reference, 0, true, {}},
            "the reference");
    require(item(items, "Remove A · one.wav").edit == ComparisonEdit{Kind::remove, 0, false, {}} &&
                item(items, "Remove B · two.wav").edit ==
                    ComparisonEdit{Kind::remove, 1, false, {}},
            "Remove");
    require(item(items, "Put Back three.wav").edit.kind == Kind::put_back, "Put Back");
    // About the filters shown, whatever is loaded while the menu is open.
    f.comparison.filters = 7;
    require(std::ranges::all_of(comparison_items(f),
                                [](const ComparisonItem& i) { return i.edit.filters == 7; }) &&
                comparison_content(f, {}, 48000).filters == 7,
            "about other filters");
    // Not one that would leave a filter that cannot play.
    f.comparison.sides[1].unavailable = "For 44100 Hz.";
    items = comparison_items(f);
    require(!item(items, "Remove A · one.wav").enabled &&
                item(items, "Remove A · one.wav").help == "For 44100 Hz." &&
                item(items, "Remove B · two.wav").enabled,
            "what is left alone");
    f.comparison.sides[1].unavailable.clear();
    f.comparison.sides[1].none = true;
    require(item(comparison_items(f), "Remove A · one.wav").help.find("Mix at 100%") !=
                std::string::npos,
            "what happens to Mix");
    f.comparison.sides[1].none = false;
    // No filter plays: it has no name to change, and is there already.
    f.comparison.sides[0].none = true;
    items = comparison_items(f);
    require(std::ranges::none_of(items,
                                 [](const ComparisonItem& i) {
                                     return i.title.starts_with("Rename") ||
                                            i.title.starts_with("Mark") ||
                                            i.title == "Compare With No Filter";
                                 }),
            "offered for No filter");
    // One alone with a level of its own.
    f = {};
    f.comparison.can_compare = true;
    f.comparison.own_offset_db = -6;
    require(item(comparison_items(f), "Clear Matching").does == Does::edit, "into Gain");
    f.comparison.clearing_is_louder = true;
    require(item(comparison_items(f), "Clear Matching").does == Does::ask_first, "asks first");
    require(clear_question(f).text.find("6.0 dB louder") != std::string::npos,
            clear_question(f).text);
}

// A bank: A plays beside B, and the others wait.
HostWindowFacts bank_of(std::size_t held) {
    auto f = two();
    for (std::size_t letter = 2; letter < held; ++letter)
        f.comparison.others.push_back(
            {.letter = letter, .slot = letter, .title = std::to_string(letter + 1) + ".wav"});
    return f;
}
void a_bank() {
    require(!comparison_content(two(), {}, 48000).compare_with.shown, "with two");
    auto f = bank_of(4);
    auto& c = f.comparison;
    c.filters = 7;
    c.others[0].unavailable = "For 44100 Hz.";
    auto with = comparison_content(f, {}, 48000).compare_with;
    require(with.shown && with.choices.size() == 3, "all but the one that plays");
    same(with.spoken, "Compare with, now B · two.wav");
    same(with.choices[0].title, "B · two.wav");
    same(with.choices[1].title, "C · 3.wav (cannot play here)");
    same(with.choices[1].help, "For 44100 Hz.");
    same(with.choices[2].title, "D · 4.wav");
    require(with.choices[0].checked && !with.choices[1].checked && !with.choices[2].checked &&
                with.choices[2].edit == ComparisonEdit{Kind::compare, 3, false, {}, 7},
            "what is there now, and what D does");
    // By letter, whichever plays.
    std::swap(c.sides[0].letter, c.others[1].letter);
    std::swap(c.sides[0].slot, c.others[1].slot);
    c.sides[1].plays = std::exchange(c.sides[0].plays, false);
    with = comparison_content(f, {}, 48000).compare_with;
    same(with.choices[0].title, "A · 4.wav");
    same(with.choices[2].title, "D · one.wav");
    require(with.choices[2].checked, "the one beside");
    c.versions = true;
    require(!comparison_content(f, {}, 48000).compare_with.shown, "with Before and Now");
    c.versions = false;
    c.blind = true;
    require(!comparison_content(f, {}, 48000).compare_with.shown, "in a blind comparison");

    // The reference is one of them, and only what plays is matched to one.
    f = bank_of(3);
    f.comparison.others[0].reference = true;
    f.comparison.sides[1].silent = true;
    auto content = comparison_content(f, {}, 48000);
    same(content.question, "Which correction do you prefer?");
    same(content.sides[0].detail, "matched −1.1 dB");
    require(content.sides[0].help.find("the quietest one") != std::string::npos,
            content.sides[0].help);
    f.comparison.others[0].silent = true;
    same(comparison_content(f, {}, 48000).sides[0].detail, "plays at −4.1 dB");
}
void menu_of_a_bank() {
    auto f = bank_of(3);
    auto items = comparison_items(f);
    require(item(items, "Add Filter to Compare…").enabled &&
                item(items, "Add Filter to Compare…").does == Does::choose_file &&
                item(items, "Compare With No Filter").enabled,
            "one more");
    require(std::ranges::none_of(items, [](const auto& i) { return i.edit.kind == Kind::compare; }),
            "said twice in a window with the button");
    items = comparison_items(f, true);
    require(item(items, "Compare With C · 3.wav").edit ==
                ComparisonEdit{Kind::compare, 2, false, {}},
            "a window without the button");
    require(std::ranges::none_of(
                items, [](const auto& i) { return i.title.starts_with("Compare With B"); }),
            "the one there now");
    same(item(items, "Remove A · one.wav").help,
         "B · two.wav plays instead. The others stay, as loud as they are now.");
    same(item(items, "Remove B · two.wav").help, "The others stay, as loud as they are now.");
    // C plays instead, where B cannot.
    f.comparison.sides[1].unavailable = "For 44100 Hz.";
    require(item(comparison_items(f), "Remove A · one.wav").enabled, "C can play");
    f.comparison.others[0].unavailable = "For 96000 Hz.";
    same(item(comparison_items(f, true), "Compare With C · 3.wav (cannot play here)").help,
         "For 96000 Hz.");
    same(item(comparison_items(f), "Remove A · one.wav").help, "For 44100 Hz.");
    require(!item(comparison_items(f), "Remove A · one.wav").enabled, "none that stays can play");
    // Eight are the most.
    f = bank_of(max_bank_slots);
    items = comparison_items(f);
    for (const char* title : {"Add Filter to Compare…", "Compare With No Filter"}) {
        require(!item(items, title).enabled, title);
        same(item(items, title).help,
             "Eight filters are held already, the most. Remove one first.");
    }
    f.comparison.others.back().none = true;
    require(item(comparison_items(f), "Compare With No Filter").enabled, "it is held already");
}
void notes_of_a_bank() {
    ComparisonNote n;
    n.read({});
    auto f = two();
    f.comparison.host_switches = true;
    n.read(f);
    same(n.text(), "Click A or B to hear it. A now plays 1.1 dB lower, to match B.");
    same(n.whole(), n.text() + " The host can switch them too, with Filter Slot.");
    n.read(bank_of(3));
    same(n.text(), "3 filters are held. Press Compare with… to choose which to hear next.");
    same(n.whole(), n.text());
    n.read(bank_of(3));
    require(!n.text().empty(), "gone before it was read");
    ComparisonNote linux_window; // Which has no such button.
    linux_window.read(two(), false, true);
    linux_window.read(bank_of(3), false, true);
    same(linux_window.text(),
         "3 filters are held. The menu beside Choose Filter… chooses which to hear next.");
    n.read(two()); // One removed: nothing more to choose from.
    same(n.text(), "");
    // A preset loaded into an open window can introduce a whole bank at
    // once. The level of A need not have been matched to B.
    ComparisonNote loaded;
    loaded.read({});
    auto bank = bank_of(3);
    bank.comparison.host_switches = true;
    loaded.read(bank);
    same(loaded.text(), "3 filters are held. Press Compare with… to choose which to hear next.");
    same(loaded.whole(), loaded.text() + " The host can switch them too, with Filter Slot.");
    ComparisonNote restored;
    restored.read(bank_of(4));
    same(restored.text(), "");
}

// EDGE-4: a file and the version before it, which Auto-Reload kept.
HostWindowFacts file_versions() {
    auto f = two();
    auto& c = f.comparison;
    c.versions = c.holds_versions = true;
    c.filters = 7;
    c.changed_at = "19:47";
    c.sides[0].title = "Before (19:42)";
    c.sides[0].letter = 0;
    c.sides[0].plays = false;
    c.sides[1].title = "Now (19:47)";
    c.sides[1].plays = true;
    return f;
}
// The same in a bank, where they have the slot C, and with a pair that the host
// chose meanwhile.
void versions_in_a_bank() {
    auto f = file_versions();
    auto& c = f.comparison;
    c.holds_versions = true;
    c.sides[0].slot = c.sides[1].slot = c.sides[0].letter = 2;
    c.sides[1].letter = 3;
    c.others = {{.letter = 0, .slot = 0, .title = "a.wav"},
                {.letter = 1, .slot = 1, .title = "b.wav"}};
    auto to = comparison_content(f, {}, 48000);
    require(to.versions && !to.compare_with.shown, "Keep, and no Compare with…");
    same(to.sides[0].title, "Play C · " + c.sides[0].title);
    same(to.sides[1].title, "✓ Playing C · " + c.sides[1].title);
    require(to.keep[0].help.starts_with("Ends it for these two."), to.keep[0].help);
    auto items = comparison_items(f);
    require(!item(items, "Compare With Another Filter…").enabled, "one more beside versions");
    same(item(items, "Compare With Another Filter…").help, "Keep Before or Now first.");
    // The host chose A: both stay, and can be compared again.
    std::swap(c.sides[0], c.sides[1]);
    c.versions = false;
    const auto before = c.sides[1];
    c.sides[1] = {.letter = 0, .slot = 0, .title = "a.wav"};
    c.others[0] = {.letter = before.letter, .slot = before.slot, .title = before.title};
    std::swap(c.sides[0].plays, c.sides[1].plays);
    to = comparison_content(f, {}, 48000);
    require(!to.versions && to.compare_with.choices.size() == 3, "all to choose from");
    same(to.compare_with.choices[0].title, "B · b.wav");
    same(to.compare_with.choices[1].title, "C · " + before.title);
    require(to.compare_with.choices[1].edit.letter == 2 && to.compare_with.choices[2].checked &&
                to.compare_with.choices[2].edit.letter == 3,
            "each of the two by a letter of its own");
    items = comparison_items(f);
    same(item(items, "Add Filter to Compare…").help,
         "Two versions of a filter are held. Remove one first.");
    require(item(items, "Rename A…").edit.letter == 0, "Rename");
    std::swap(c.sides[0].plays, c.sides[1].plays); // One of the two plays.
    c.sides[0].name = "room.cfg";
    items = comparison_items(f);
    same(item(items, "Rename C…").edit.name, "room.cfg"); // Not its version.
}
void versions() {
    auto f = file_versions();
    auto c = comparison_content(f, {}, 48000);
    require(c.versions, "versions");
    same(c.sides[0].title, "Play Before (19:42)");
    same(c.sides[1].title, "✓ Playing Now (19:47)");
    same(c.keep[0].title, "Keep Before");
    same(c.keep[1].spoken, "Keep Now (19:47)");
    require(c.keep[0].enabled && c.keep[1].enabled, "each can be kept");
    // The other is what goes.
    require(c.keeping(0) == ComparisonEdit{Kind::remove, 1, false, {}, 7} &&
                c.keeping(1) == ComparisonEdit{Kind::remove, 0, false, {}, 7},
            "what Keep does");
    f.comparison.sides[0].later_ms = 5;
    c = comparison_content(f, {}, 48000);
    require(c.timing_help.starts_with("Before (19:42) arrives 5.0 ms later."), c.timing_help);
    // One that cannot play is not kept.
    f.comparison.sides[0].unavailable = "For 44100 Hz.";
    c = comparison_content(f, {}, 48000);
    require(!c.keep[0].enabled && c.keep[0].help == "For 44100 Hz." && c.keep[1].enabled,
            "one that cannot play");

    // The line under them stays while they are compared, whatever came first.
    f = file_versions();
    ComparisonNote n;
    const std::string kept = "Changed at 19:47; the version before is kept to compare. Each save "
                             "replaces Now.";
    n.read(f, true);
    same(n.text(), kept);
    n.acted({.problem = "that cannot be done", .fix = "Try again."});
    same(n.text(), "That cannot be done. Try again.");
    n.acted({});
    same(n.text(), kept);
    f.comparison.changed_at.clear();
    n.read(f);
    same(n.text(), "The file changed; the version before is kept to compare. Each reload "
                   "replaces Now.");
    same(reload_tip(f), "Reads the filter file again, in place of Now.");
    // Nothing else is done to them in the menu.
    f.comparison.put_back = "three.wav";
    const auto items = comparison_items(f);
    require(items.size() == 3, "the menu's items");
    for (const char* title : {"Compare With Another Filter…", "Compare With No Filter"})
        require(!item(items, title).enabled &&
                    item(items, title).help == "Keep Before or Now first.",
                title);
    require(item(items, "Put Back three.wav").enabled, "Put Back");
    same(choose_file_title(f), "Choose File…");
    same(newer_note(f), "");

    // The one kept, which the file no longer holds.
    HostWindowFacts one;
    one.filter_request = f.filter_request;
    one.comparison.newer = true;
    one.comparison.kept_title = "Before (19:42)";
    one.comparison.newer_at = "19:47";
    one.comparison.put_back = "Now (19:47)";
    n.read(one);
    same(n.text(),
         "Playing Before (19:42). The 19:47 version is on disk: Reload compares it again.");
    same(reload_tip(one), "The 19:47 version was set aside: this reads it again, to compare with "
                          "the one that plays.");
    same(reload_tip({}), reload_help);
    n.acted({});
    same(n.text(), "");
    same(newer_note(one), "The 19:47 version is on disk. Reload compares it.");
    one.comparison.newer_at.clear();
    same(newer_note(one), "The newer version is on disk. Reload compares it.");
    // The other one kept.
    n.read(file_versions());
    one.comparison.newer = false;
    one.comparison.put_back = "Before (19:42)";
    n.read(one);
    same(n.text(), "The version now plays on. Put Back in Choose Filter restores the one before.");
    // Another file in place of both.
    n.read(file_versions());
    n.read({});
    same(n.text(), "");
}

void names_and_notes() {
    same(typed_slot_name("  Night \t"), "Night");
    same(typed_slot_name(" "), "");
    // Under Gain, as the window reads its settings before and after.
    ManualGainNote gain;
    const auto read = [&](std::uint64_t filter, GainMode mode, double db) {
        gain.read(filter, mode, std::nullopt, static_cast<double>(mode), db, false);
    };
    read(1, GainMode::set, 0);
    gain.ending();
    read(2, GainMode::set, -1.1);
    same(gain.text(), "Gain is −1.1 dB, the level you compared at. It was 0.0 dB.");
    read(2, GainMode::set, -1.1);
    require(!gain.text().empty(), "gone before it was read");
    read(2, GainMode::set, -2);
    same(gain.text(), "");
    read(2, GainMode::estimate, -2);
    gain.ending();
    read(3, GainMode::set, -8);
    same(gain.text(), "Gain is −8.0 dB, the level you compared at. It was set to Auto.");
    // Nothing changed, and what changes later is not that.
    read(3, GainMode::set, 0);
    gain.ending();
    read(4, GainMode::set, 0);
    same(gain.text(), "");
    read(4, GainMode::set, -3);
    same(gain.text(), "");
}

// EDGE-4: a blind comparison, as the report describes one that is going on.
HostWindowFacts blind(std::uint64_t rounds = 0, bool answered = false) {
    HostWindowFacts f;
    auto& c = f.comparison;
    c.active = c.can_compare = c.blind = true;
    c.filters = 7;
    c.rounds = rounds;
    c.answered = answered;
    c.sides[0].title.assign(1, '1'); // GCC 12 warns wrongly of = "1".
    c.sides[0].plays = true;
    c.sides[1].title.assign(1, '2');
    c.sides[1].letter = c.sides[1].slot = 1;
    return f;
}
void blind_rounds() {
    // Before it: the button, or why it cannot start.
    auto f = two();
    auto c = comparison_content(f, {}, 48000);
    require(!c.blind && c.start.enabled && c.start.kind == Kind::blind_start, "Start");
    same(c.start.title, "Start Blind Test");
    require(!blind_question(f), "asked with the levels matched");
    f.comparison.match_levels = false;
    same(blind_question(f).value().title, "Match levels for the blind comparison?");
    f.comparison.blind_refused = "Too far apart.";
    c = comparison_content(f, {}, 48000);
    require(!c.start.enabled, "a test that cannot start");
    same(c.start.help, "Too far apart.");

    // During it: 1 and 2, no menu, and an answer before the next round.
    c = comparison_content(blind(), {}, 48000);
    require(c.shown && c.blind && c.filters == 7 && !c.versions && !c.timing_shown &&
                std::string(c.start.title).empty(),
            "what is shown");
    same(c.sides[0].title, "✓ Playing 1");
    same(c.sides[1].title, "Play 2");
    require(!c.sides[0].enabled && c.sides[1].enabled && c.sides[0].detail.empty() &&
                c.sides[1].detail.empty(),
            "the sides");
    require(comparison_items(blind()).empty(), "the menu");
    const auto can = [](const HostWindowFacts& facts) {
        std::string words;
        for (const auto& b : comparison_content(facts, {}, 48000).rounds)
            if (b.enabled)
                words.append(b.title).append(". ");
        return words;
    };
    same(can(blind()), "I Prefer This One. No Preference. Reveal. ");
    same(can(blind(1, true)), "Again. Reveal. ");

    // The line under them, and what a screen reader is told after a click.
    ComparisonNote n;
    const std::string how = "Click 1 or 2 to hear it, then say which you prefer.";
    n.read(two());
    n.read(blind());
    same(n.text(), how);
    same(said_after({Kind::blind_start}, {}, false, n.whole()),
         std::string("Playing 1. ").append(how));
    n.acted({.problem = "a file could not be loaded", .fix = "Click Reveal to see why."});
    n.read(blind());
    same(n.text(), "A file could not be loaded. Click Reveal to see why.");
    n.acted({});
    n.read(blind(1, true));
    same(n.text(), "1 round done. Click Again for another, or Reveal.");
    n.read(blind(2));
    same(n.text(), "2 rounds done. " + how);
    f = two();
    f.comparison.revealed = "You preferred one.wav.";
    f.comparison.revealed_whole = "1 was two.wav and 2 was one.wav. You preferred one.wav.";
    f.comparison.sides[0].was = 2;
    f.comparison.sides[1].was = 1;
    n.read(f);
    same(n.text(), "You preferred one.wav.");
    same(n.whole(), "1 was two.wav and 2 was one.wav. You preferred one.wav.");
    c = comparison_content(f, {}, 48000);
    same(c.sides[0].detail, "matched −1.1 dB · was 2");
    n.read(two());
    same(n.text(), "");
}
} // namespace

int main(int argc, char** argv) {
    const auto failed = convolver::test::run_selected({{"sides", sides},
                                                       {"timing", timing},
                                                       {"note", note},
                                                       {"menu", menu},
                                                       {"a_bank", a_bank},
                                                       {"menu_of_a_bank", menu_of_a_bank},
                                                       {"notes_of_a_bank", notes_of_a_bank},
                                                       {"versions", versions},
                                                       {"versions_in_a_bank", versions_in_a_bank},
                                                       {"names_and_notes", names_and_notes},
                                                       {"blind_rounds", blind_rounds}},
                                                      argc, argv);
    if (failed)
        return 1;
    std::cout << "comparison view passed\n";
}
