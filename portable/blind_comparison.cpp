// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-4: rounds of listening that hide which of the two filters plays.
#include "comparison_edit.hpp"
#include <algorithm>
#include <cmath>
#include <random>
#include <utility>

namespace convolver {
namespace {
using Kind = ComparisonEdit::Kind;

ComparisonEdited refused(std::string problem, std::string fix) {
    return {.refused = {.problem = std::move(problem), .fix = std::move(fix)}};
}
// The slots called 1 and 2 in a round, each draw independent of the others.
std::array<std::uint32_t, 2> drawn(const HostBank& bank) {
    std::array letters{bank.playing, *bank.partner};
    std::random_device random;
    if (std::uniform_int_distribution(0, 1)(random))
        std::swap(letters[0], letters[1]);
    return letters;
}
Advice too_far_apart() {
    return {.problem = "the filters are more than 2 seconds apart, which would tell which "
                       "is which",
            .fix = "Compare filters that are closer together."};
}
void play(HostBank& bank, std::uint32_t letter) {
    if (bank.playing != letter)
        bank.partner = std::exchange(bank.playing, letter);
}
} // namespace

void HostBlind::put_back(HostBankHead& head) const noexcept {
    head.delays_known = head.delays_known && head.match_timing == match_timing;
    head.match_levels = match_levels;
    head.match_timing = match_timing;
    head.blind.reset();
}
void HostBlind::put_back(HostBank& bank) const noexcept {
    put_back(static_cast<HostBankHead&>(bank));
    if (!bank.delays_known)
        for (auto& slot : bank.slots) {
            slot.delay_ms = 0;
            slot.entry = 0;
        }
}

Advice blind_refusal(const HostFilter& filter) {
    const auto* other = filter.partner();
    if (!other)
        return {.problem = "there is only one filter", .fix = "Choose another to compare it with."};
    if (filter.comparison().before && !filter.versions())
        return {.problem = "Convolver holds two versions of a filter",
                .fix = "Remove one of them first."};
    if (auto why = filter.partner_unsuited(); !why.empty())
        return why;
    if (!blind_stopped(filter).empty())
        return {.problem = "a filter does not suit the host's settings",
                .fix = "Compare two that do."};
    const auto none = [](const HostSlotHead& s) { return s.kind == HostSlotHead::Kind::no_filter; };
    if (none(filter.slot()) || none(*other))
        if (auto why = filter.no_filter_refusal(); !why.empty())
            return why;
    if (std::abs(filter.partner_lag_ms().value_or(0)) > max_slot_delay_ms)
        return too_far_apart();
    return {};
}

Advice blind_stopped(const HostFilter& filter) {
    const bool unsuited = !filter.partner_unsuited().empty();
    if (!unsuited && (filter.plays_suiting() || filter.waiting()))
        return {};
    return {.problem = unsuited || filter.kept_unsuited()
                           ? "a filter does not suit the host's settings now"
                           : "Convolver could not start",
            .fix = "Click Reveal to see why."};
}
Advice blind_trouble(const HostFilter& filter) {
    if (auto why = blind_stopped(filter); !why.empty())
        return why;
    if (filter.rejection())
        return {.problem = "a file could not be loaded", .fix = "Click Reveal to see why."};
    return {};
}

ComparisonEdited blind_start(const HostFilter& filter, bool match_levels) {
    if (auto why = blind_refusal(filter); !why.empty())
        return {.refused = std::move(why)};
    // Match timing delays all of a bank to its latest; a report does not say
    // so, as finding that takes long.
    if (filter.others() && !filter.comparison().match_timing &&
        filter.widest_lag_ms() > max_slot_delay_ms)
        return {.refused = too_far_apart()};
    auto bank = *filter.bank();
    HostBlind blind;
    blind.match_levels = bank.match_levels;
    blind.match_timing = bank.match_timing;
    blind.letters = drawn(bank);
    bank.match_levels = bank.match_levels || match_levels;
    if (!bank.match_timing) {
        bank.match_timing = true;
        bank.delays_known = false;
    }
    bank.blind = blind.letters;
    play(bank, blind.letters[0]);
    auto r = holding(std::move(bank), filter.accepted().preset);
    r.blind = blind;
    r.pause = true;
    return r;
}

namespace {
// "You preferred Revised in 3 of 5 rounds and Reference in 1, with no preference
// in 1."; nothing without a round. `names` in letter order, as the preferences.
std::string tally(const HostBlind& blind, const std::array<std::string, 2>& names) {
    const auto count = [](std::uint32_t n) { return std::to_string(n); };
    const auto& liked = blind.preferred;
    const std::size_t more = liked[1] > liked[0] ? 1 : 0;
    const auto neither = blind.rounds - liked[0] - liked[1];
    if (!blind.rounds)
        return {};
    if (!liked[more])
        return blind.rounds == 1
                   ? "You had no preference."
                   : "You had no preference in any of " + count(blind.rounds) + " rounds.";
    auto words = "You preferred " + names[more];
    if (blind.rounds == 1)
        return words + ".";
    words += " in " + count(liked[more]) + " of " + count(blind.rounds) + " rounds";
    if (liked[1 - more])
        words += " and " + names[1 - more] + " in " + count(liked[1 - more]);
    if (neither)
        words += ", with no preference in " + count(neither);
    return words + ".";
}
HostRevealed revealed(const HostFilter& filter, const HostBlind& blind) {
    constexpr std::size_t longest_line = 80; // Read whole in the least window.
    auto titles = compared_titles(filter);
    std::array letters{filter.slot().letter, filter.partner()->letter};
    if (letters[0] > letters[1]) {
        std::swap(letters[0], letters[1]);
        std::swap(titles[0], titles[1]);
    }
    std::array<std::string, 2> brief;
    for (std::size_t i = 0; i < 2; ++i)
        brief[i] = !filter.versions()                          ? slot_letter(letters[i])
                   : letters[i] == *filter.comparison().before ? "Before"
                                                               : "Now";
    if (titles[0] == titles[1])
        for (std::size_t i = 0; i < 2; ++i)
            titles[i] = brief[i] + " · " + titles[i];
    const auto called = [&](const std::array<std::string, 2>& names) {
        const std::size_t first = letters[0] == blind.letters[0] ? 0 : 1;
        return (blind.rounds > 1 ? "In the last round, 1 was " : "1 was ") + names[first] +
               " and 2 was " + names[1 - first] + ".";
    };
    HostRevealed r;
    r.letters = blind.letters;
    r.whole = called(titles);
    if (!blind.rounds) {
        r.line = r.whole.size() <= longest_line ? r.whole : called(brief);
        return r;
    }
    const auto named = tally(blind, titles);
    r.whole += " " + named;
    r.line = named.size() <= longest_line ? named : tally(blind, brief);
    return r;
}
} // namespace

ComparisonEdited blind_edited(const HostFilter& filter, const ComparisonEdit& edit) {
    auto blind = *filter.blind();
    auto bank = *filter.bank();
    const auto preset = filter.accepted().preset;
    ComparisonEdited r;
    switch (edit.kind) {
    case Kind::play: // By its number in this round.
        if (edit.letter >= blind.letters.size() || bank.playing == blind.letters[edit.letter])
            return {};
        if (auto why = blind_stopped(filter); !why.empty())
            return {.refused = std::move(why)};
        play(bank, blind.letters[edit.letter]);
        r = holding(std::move(bank), preset);
        break;
    case Kind::blind_prefer:
    case Kind::blind_no_preference:
        if (blind.answered)
            return {};
        blind.answered = true;
        ++blind.rounds;
        if (edit.kind == Kind::blind_prefer)
            ++blind.preferred[bank.playing < *bank.partner ? 0 : 1];
        break;
    case Kind::blind_again:
        if (!blind.answered)
            return {};
        if (auto why = blind_stopped(filter); !why.empty())
            return {.refused = std::move(why)};
        blind.answered = false;
        blind.letters = drawn(bank);
        bank.blind = blind.letters;
        // A load whether or not the side changes, so that what follows one,
        // such as the host being told, never says which it was.
        play(bank, blind.letters[0]);
        r = holding(std::move(bank), preset);
        r.pause = true;
        break;
    case Kind::blind_reveal: {
        // A load in any case: Filter Slot has the letters as they were.
        blind.put_back(bank);
        r = holding(std::move(bank), preset);
        r.revealed = revealed(filter, blind);
        return r;
    }
    default:
        return refused("a blind comparison is going on", "Click Reveal first.");
    }
    r.blind = blind;
    return r;
}
} // namespace convolver
