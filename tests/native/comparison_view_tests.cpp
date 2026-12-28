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
    c.sides[0].title = "one.wav";
    c.sides[0].plays = true;
    c.sides[0].reduction_db = -1.1;
    c.sides[0].total_db = -4.1;
    c.sides[1].letter = 1;
    c.sides[1].title = "two.wav";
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
} // namespace

int main(int argc, char** argv) {
    const auto failed = convolver::test::run_selected({{"sides", sides},
                                                       {"timing", timing},
                                                       {"note", note},
                                                       {"menu", menu},
                                                       {"names_and_notes", names_and_notes}},
                                                      argc, argv);
    if (failed)
        return 1;
    std::cout << "comparison view passed\n";
}
