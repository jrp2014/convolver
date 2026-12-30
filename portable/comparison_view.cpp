// SPDX-License-Identifier: GPL-2.0-or-later
#include "comparison_view.hpp"
#include "decimal_text.hpp"
#include "host_common.hpp"
#include "host_log.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <cmath>
#include <utility>

namespace convolver::view {
namespace {
using Kind = ComparisonEdit::Kind;
constexpr double least_lag_ms = 1; // A smaller one is not heard as a skip.

std::string decibels(double db) {
    if (std::abs(db) < .05)
        return "0.0 dB";
    return detail::signed_text(detail::fixed_text(db, 1) + " dB");
}
std::string milliseconds(double ms) {
    return detail::fixed_text(ms, 1) + " ms";
}
template <class Side> std::string shown_letter(const Side& side) {
    return slot_letter(static_cast<std::uint32_t>(side.slot));
}
template <class Side> std::string called(const Side& side, bool versions = false) {
    if (versions)
        return side.title;
    return shown_letter(side) + " · " + side.title;
}
bool is_reference(const HostComparison& c) {
    return c.sides[0].reference || c.sides[1].reference ||
           std::ranges::any_of(c.others, &HostOther::reference);
}
// Whether side `i` has another to be matched to.
bool matched(const HostComparison& c, std::size_t i) {
    return !c.sides[1 - i].silent ||
           std::ranges::any_of(c.others, [](const HostOther& o) { return !o.silent; });
}
void compare_with(CompareWith& to, const HostComparison& c) {
    to.shown = !c.others.empty() && !c.versions && !c.blind;
    if (!to.shown)
        return;
    const auto add = [&](const auto& o, bool checked) {
        CompareWith::Choice choice;
        choice.title = called(o);
        if (!o.unavailable.empty())
            choice.title += " (cannot play here)";
        choice.help = o.unavailable;
        choice.checked = checked;
        choice.edit = {.kind = Kind::compare,
                       .letter = static_cast<std::uint32_t>(o.letter),
                       .filters = c.filters};
        to.choices.push_back(std::move(choice));
    };
    const auto& now = c.sides[c.sides[0].plays ? 1 : 0];
    add(now, true);
    for (const auto& other : c.others)
        add(other, false);
    std::ranges::sort(to.choices, {}, &CompareWith::Choice::title); // Which begins with its slot.
    to.help = "Chooses which of the other filters is here. It is not heard until you press Play.";
    to.spoken = "Compare with, now " + called(now);
}
bool apart(const HostCompared& side) {
    return side.later_ms && *side.later_ms >= least_lag_ms;
}
// "The 19:47 version", or "The newer version".
std::string newer_version(const HostComparison& c) {
    return c.newer_at.empty() ? "The newer version" : "The " + c.newer_at + " version";
}
const HostCompared& playing(const HostComparison& c) {
    return c.sides[c.sides[0].plays ? 0 : 1];
}
// While the two are hidden: 1 and 2, and what the listener says of them.
void blind_content(ComparisonContent& to, const HostComparison& c) {
    to.blind = true;
    for (std::size_t i = 0; i < 2; ++i) {
        auto& s = to.sides[i];
        const auto& name = c.sides[i].title;
        s.letter = static_cast<std::uint32_t>(c.sides[i].letter);
        s.plays = c.sides[i].plays;
        s.enabled = !s.plays;
        s.title = (s.plays ? "✓ Playing " : "Play ") + name;
        s.spoken = (s.plays ? "Playing " : "Play ") + name;
        s.help = "One of the two filters. Reveal says which.";
    }
    const std::string unanswered = "Say first which you prefer, or No Preference.";
    const std::string answered = "This round is over: click Again or Reveal.";
    to.rounds = {
        {{Kind::blind_prefer, "I Prefer This One",
          c.answered ? answered : "Counts this round for the filter that plays.", !c.answered},
         {Kind::blind_no_preference, "No Preference",
          c.answered ? answered : "Counts this round for neither.", !c.answered},
         {Kind::blind_again, "Again",
          c.answered ? "Half a second of silence, then another round. 1 and 2 are drawn again, "
                       "whichever they were."
                     : unanswered,
          c.answered},
         {Kind::blind_reveal, "Reveal",
          "Ends the test: says which filter was which and what you preferred, and puts Match "
          "levels and Match timing back.",
          true}}};
}
std::string rounds_done(std::uint64_t n) {
    return n == 1 ? "1 round done." : std::to_string(n) + " rounds done.";
}
} // namespace

std::optional<BlindQuestion> blind_question(const HostWindowFacts& facts) {
    if (facts.comparison.match_levels)
        return std::nullopt;
    return BlindQuestion{"Match levels for the blind comparison?",
                         "A level difference is the easiest tell."};
}

ComparisonContent comparison_content(const HostWindowFacts& facts,
                                     const std::optional<std::size_t>& waiting, int sample_rate) {
    ComparisonContent to;
    const auto& c = facts.comparison;
    if (!c.active)
        return to;
    to.shown = true;
    to.filters = c.filters;
    to.question = is_reference(c) ? "Which correction do you prefer?" : "Which do you prefer?";
    to.short_question = "Which do you prefer?";
    if (c.blind) {
        blind_content(to, c);
        return to;
    }
    to.start = {Kind::blind_start, "Start Blind Test",
                c.blind_refused.empty()
                    ? "Calls the two 1 and 2 at random and hides which is which, so that you "
                      "choose by ear alone."
                    : c.blind_refused,
                c.blind_refused.empty()};
    to.match_levels = c.match_levels;
    to.match_timing = c.match_timing;
    for (std::size_t i = 0; i < 2; ++i) {
        const auto& side = c.sides[i];
        auto& s = to.sides[i];
        s.letter = static_cast<std::uint32_t>(side.letter);
        s.plays = side.plays;
        s.enabled = !side.plays && side.unavailable.empty();
        const auto name = called(side, c.versions && c.others.empty());
        const auto when = side.plays ? plays_in_words(waiting, sample_rate) : std::string();
        s.title = !side.plays                 ? "Play " + name
                  : !side.unavailable.empty() ? name + " (silent)"
                  : when.empty()              ? "✓ Playing " + name
                                              : name + " " + when;
        std::vector<std::string> words;
        s.help = side.title;
        if (side.reference) {
            words.emplace_back("Uncorrected reference");
            s.help += "\nThe reference: no room correction, crossover kept, as you marked it.";
        }
        if (!side.unavailable.empty()) {
            words.push_back(side.unavailable);
            s.help += "\n" + side.unavailable;
        } else {
            if (side.silent) {
                words.emplace_back(c.match_levels ? "silent: not matched" : "silent");
            } else if (c.match_levels && matched(c, i) && side.reduction_db) {
                words.push_back("matched " + decibels(*side.reduction_db));
                s.help += c.others.empty()
                              ? "\nMatch levels turns the louder filter down to the quieter one."
                              : "\nMatch levels turns every filter down to the quietest one.";
            } else if (side.total_db) {
                words.push_back("plays at " + decibels(*side.total_db));
            }
            if (side.delay_ms)
                words.push_back("delayed " + milliseconds(*side.delay_ms));
            if (apart(side) && !c.match_timing)
                words.push_back("arrives " + milliseconds(*side.later_ms) + " later");
        }
        if (side.was)
            words.push_back("was " + std::to_string(side.was));
        s.detail = detail::joined(words, " · ");
        s.spoken =
            (side.plays && side.unavailable.empty() && when.empty() ? "Playing " + name : s.title) +
            (words.empty() ? std::string() : ", " + detail::joined(words, ", "));
        if (apart(side)) {
            to.timing_shown = true;
            to.timing_enabled = *side.later_ms <= max_slot_delay_ms;
            to.timing_help =
                (c.versions ? side.title : shown_letter(side)) + " arrives " +
                milliseconds(*side.later_ms) + " later. " +
                (to.timing_enabled
                     ? "Match timing delays the other by as much, so that a switch skips and "
                       "repeats nothing. A reverb's pre-delay is part of its sound: leave this off "
                       "to judge it."
                     : "Match timing delays a filter by 2 seconds at most.");
        }
    }
    if (c.match_timing)
        to.timing_shown = to.timing_enabled = true;
    compare_with(to.compare_with, c);
    to.versions = c.versions;
    if (!c.versions)
        return to;
    to.keep[0].title = "Keep Before";
    // The other filters of a bank stay.
    const std::string ends = c.others.empty() ? "Ends the comparison." : "Ends it for these two.";
    to.keep[0].help = ends + " The version before plays on, as loud as it is now. The file is not "
                             "changed: it holds the newer version, which Reload compares again.";
    to.keep[1].title = "Keep Now";
    to.keep[1].help = ends + " The version now plays on, as loud as it is now.";
    for (std::size_t i = 0; i < 2; ++i) {
        const auto& side = c.sides[i];
        to.keep[i].spoken = "Keep " + side.title;
        to.keep[i].enabled = side.plays || side.unavailable.empty();
        if (!to.keep[i].enabled)
            to.keep[i].help = side.unavailable;
    }
    return to;
}

std::string match_levels_help() {
    return "Turns every filter down to the quietest one, so that none wins for being louder. "
           "Only the filtered signal is matched: with Mix below 100% they differ by less.";
}

std::string said_after(const ComparisonEdit& edit, const Advice& refused, bool versions,
                       const std::string& line) {
    if (!refused.empty())
        return line;
    switch (edit.kind) {
    case Kind::remove:
        return versions ? line : std::string();
    case Kind::blind_start:
    case Kind::blind_again:
        return "Playing 1. " + line;
    case Kind::blind_prefer:
    case Kind::blind_no_preference:
    case Kind::blind_reveal:
        return line;
    default:
        return {};
    }
}

void ComparisonNote::read(const HostWindowFacts& facts, bool watching, bool choices) {
    const auto& c = facts.comparison;
    const bool came = active_ && !*active_ && c.active;
    const bool ended = active_.value_or(false) && !c.active;
    const auto before = std::exchange(others_, c.others.size());
    const bool grew = active_ && c.active && others_ > before;
    active_ = c.active;
    if (std::exchange(filter_, facts.filter_request) != facts.filter_request || ended ||
        others_ != before)
        note_.clear();
    if (note_.empty())
        note_in_whole_.clear();
    standing_.clear();
    whole_ = c.revealed_whole;
    const bool compared = std::exchange(compares_versions_, c.versions);
    if (c.blind || !c.revealed.empty()) {
        const auto how = "Click 1 or 2 to hear it, then say which you prefer.";
        standing_ = !c.blind     ? c.revealed
                    : c.answered ? rounds_done(c.rounds) + " Click Again for another, or Reveal."
                    : c.rounds   ? rounds_done(c.rounds) + " " + how
                                 : how;
        return;
    }
    if (c.versions) {
        // Short enough for a window of the least width.
        standing_ = (c.changed_at.empty() ? "The file changed" : "Changed at " + c.changed_at) +
                    "; the version before is kept to compare. " +
                    (watching ? "Each save" : "Each reload") + " replaces Now.";
        return;
    }
    if (compared && !c.holds_versions && !c.put_back.empty()) {
        note_ = c.newer ? "Playing " + c.kept_title + ". " + newer_version(c) +
                              " is on disk: Reload compares it again."
                        : "The version now plays on. Put Back in Choose Filter restores the one "
                          "before.";
        return;
    }
    // A preset can bring several filters at once. The quietest one,
    // which sets the level, need not be either of the two on screen.
    if (grew) {
        note_ = std::to_string(c.others.size() + 2) + " filters are held. ";
        note_ +=
            choices ? "The menu beside Choose Filter… chooses which to hear next."
                    : "Press " + std::string(compare_with_title) + " to choose which to hear next.";
    } else if (came) {
        note_ = "Click " + shown_letter(c.sides[0]) + " or " + shown_letter(c.sides[1]) +
                " to hear it.";
        const auto& plays = playing(c);
        const auto& other = c.sides[c.sides[0].plays ? 1 : 0];
        if (const auto lower = plays.reduction_db.value_or(0); c.match_levels && lower <= -.05) {
            note_ += ' '; // Appended: GCC 12 warns wrongly of " " + a temporary.
            note_ += shown_letter(plays) + " now plays " + detail::fixed_text(-lower, 1) +
                     " dB lower, to match " + shown_letter(other) + ".";
        }
    } else {
        return;
    }
    if (c.host_switches)
        note_in_whole_ = note_ + " The host can switch them too, with Filter Slot.";
}

void ComparisonNote::acted(const Advice& refused) {
    note_in_whole_.clear();
    note_ = detail::as_sentence(refused.problem);
    if (!note_.empty() && !refused.fix.empty())
        note_ += " " + refused.fix;
}

std::string newer_note(const HostWindowFacts& facts) {
    return facts.comparison.newer
               ? newer_version(facts.comparison) + " is on disk. Reload compares it."
               : std::string();
}

std::string reload_tip(const HostWindowFacts& facts) {
    if (facts.comparison.newer)
        return newer_version(facts.comparison) +
               " was set aside: this reads it again, to compare with the one that plays.";
    if (facts.comparison.versions)
        return "Reads the filter file again, in place of Now.";
    return reload_help;
}

const char* choose_file_title(const HostWindowFacts& facts) {
    return facts.comparison.active && !facts.comparison.versions ? "Replace This Filter…"
                                                                 : words::choose_file;
}

std::vector<ComparisonItem> comparison_items(const HostWindowFacts& facts, bool choices) {
    std::vector<ComparisonItem> items;
    const auto& c = facts.comparison;
    if (c.blind)
        return items;
    const auto add = [&](std::string title, std::string help, ComparisonEdit edit = {}) -> auto& {
        ComparisonItem item;
        item.title = std::move(title);
        item.help = std::move(help);
        item.edit = std::move(edit);
        item.edit.filters = c.filters;
        items.push_back(std::move(item));
        return items.back();
    };
    const bool full = c.others.size() + 2 >= max_bank_slots;
    const std::string no_room = "Eight filters are held already, the most. Remove one first.";
    if (c.can_compare) {
        auto& file =
            add(c.active && !c.versions ? "Add Filter to Compare…" : "Compare With Another Filter…",
                full       ? no_room
                : c.active ? "Adds another filter, beside the one that plays."
                           : "Adds a second filter, so you can switch between them.");
        file.enabled = !full && !c.holds_versions;
        file.does = ComparisonItem::Does::choose_file;
        file.separated = true;
        if (c.holds_versions) {
            file.help = c.versions ? "Keep Before or Now first."
                                   : "Two versions of a filter are held. Remove one first.";
            const auto why = file.help;
            if (!c.sides[0].none && !c.sides[1].none)
                add("Compare With No Filter", why, {.kind = Kind::no_filter}).enabled = false;
        } else if (!c.active || (!c.sides[0].none && !c.sides[1].none)) {
            // One held already needs no room.
            const bool fits = !full || std::ranges::any_of(c.others, &HostOther::none);
            add("Compare With No Filter",
                !c.no_filter_refused.empty() ? c.no_filter_refused
                : fits ? "Lets you switch between the filter and your sound without it, at the "
                         "same level."
                       : no_room,
                {.kind = Kind::no_filter})
                .enabled = c.no_filter_refused.empty() && fits;
        }
    }
    if (choices) {
        CompareWith with;
        compare_with(with, c);
        for (auto& choice : with.choices)
            if (!choice.checked)
                add("Compare With " + choice.title,
                    choice.help.empty() ? "Puts it beside the one that plays." : choice.help,
                    std::move(choice.edit));
    }
    if (c.active && !c.versions) {
        const auto& plays = playing(c);
        const auto letter = static_cast<std::uint32_t>(plays.letter);
        bool first = true;
        if (!plays.none) {
            auto& name = add("Rename " + shown_letter(plays) + "…",
                             "Gives the filter that plays a name of your own.",
                             {.kind = Kind::rename, .letter = letter, .name = plays.name});
            name.does = ComparisonItem::Does::ask_name;
            name.question = "Name for " + shown_letter(plays) + ":";
            name.separated = std::exchange(first, false);
            auto& mark =
                add("Mark " + shown_letter(plays) + " as Uncorrected Reference",
                    c.reference_refused.empty()
                        ? "For a filter that keeps the crossover and the speaker alignment and "
                          "has no room correction, which only you can know."
                        : c.reference_refused,
                    {.kind = Kind::reference, .letter = letter, .on = !plays.reference});
            mark.checked = plays.reference;
            mark.enabled = c.reference_refused.empty();
        }
        for (const auto& side : c.sides) {
            const auto& kept = c.sides[&side == c.sides.data() ? 1 : 0];
            if (!c.others.empty()) {
                // One of the others can play if that one cannot.
                const bool goes = !side.plays || kept.unavailable.empty() ||
                                  std::ranges::any_of(c.others, [](const HostOther& o) {
                                      return o.unavailable.empty();
                                  });
                auto& remove =
                    add("Remove " + called(side),
                        !goes         ? kept.unavailable
                        : !side.plays ? "The others stay, as loud as they are now."
                                      : (kept.unavailable.empty() ? called(kept) : "Another") +
                                            " plays instead. The others stay, as loud as they "
                                            "are now.",
                        {.kind = Kind::remove, .letter = static_cast<std::uint32_t>(side.letter)});
                remove.separated = std::exchange(first, false);
                remove.enabled = goes;
                continue;
            }
            auto& remove =
                add("Remove " + called(side),
                    !kept.unavailable.empty() ? kept.unavailable
                    : kept.none ? "Ends the comparison. Your sound plays on without a filter, as "
                                  "loud as it is now, with Mix at 100%."
                                : "Ends the comparison. The other filter plays on, as loud as it "
                                  "is now.",
                    {.kind = Kind::remove, .letter = static_cast<std::uint32_t>(side.letter)});
            remove.separated = std::exchange(first, false);
            remove.enabled = kept.unavailable.empty();
        }
    }
    if (c.own_offset_db) {
        auto& clear = add("Clear Matching",
                          "The filter still plays " + detail::fixed_text(-*c.own_offset_db, 1) +
                              " dB below its Gain, from an earlier comparison. " +
                              (c.clearing_is_louder ? "This ends that, so it plays louder."
                                                    : "This moves that into Gain."),
                          {.kind = Kind::clear_matching});
        if (c.clearing_is_louder)
            clear.does = ComparisonItem::Does::ask_first;
    }
    if (!c.put_back.empty())
        add("Put Back " + c.put_back,
            "Restores the filter you removed, with Gain, Gain mode and Match loudness.",
            {.kind = Kind::put_back});
    return items;
}

ClearQuestion clear_question(const HostWindowFacts& facts) {
    const auto louder = -facts.comparison.own_offset_db.value_or(0);
    return {"Clear matching?",
            "The filter will play " + detail::fixed_text(louder, 1) +
                " dB louder. Gain cannot be set low enough to keep its level.",
            "Clear Matching"};
}

std::string name_question(const ComparisonItem& item) {
    return item.question;
}

std::string typed_slot_name(std::string_view text) {
    return std::string(detail::trim_ascii(text));
}
} // namespace convolver::view
