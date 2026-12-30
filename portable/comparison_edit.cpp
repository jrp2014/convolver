// SPDX-License-Identifier: GPL-2.0-or-later
#include "comparison_edit.hpp"
#include "bytes.hpp"
#include <algorithm>
#include <cmath>
#include <ctime>
#include <memory>
#include <utility>
#include <vector>

namespace convolver {
ComparisonEdited holding(HostBank bank, std::string preset) {
    HostState state;
    state.preset_name = std::move(preset);
    if (bank.slots.size() == 1) {
        auto& last = bank.slots.front();
        if (!last.name.empty() && storable_preset_name(last.name))
            state.preset_name = std::exchange(last.name, {});
        last.name.clear();
        last.preset_name = last.reference = false;
        const auto letter = last.letter;
        static_cast<HostBankHead&>(bank) = {};
        bank.playing = letter;
    }
    if (!bank.delays_known)
        for (auto& slot : bank.slots) {
            slot.delay_ms = 0;
            slot.entry = 0;
        }
    // Of filters accepted before, unchanged.
    state.bank = std::make_shared<const HostBank>(std::move(bank));
    state.validated_bank = state.bank;
    ComparisonEdited r;
    r.state = std::move(state);
    return r;
}

namespace {
using Kind = ComparisonEdit::Kind;
constexpr char edit_encoding = 4; // The first byte; bump on any change.
constexpr std::size_t edit_number = 4, edit_head = edit_number + 8;

ComparisonEdited refused(std::string problem, std::string fix) {
    return {.refused = {.problem = std::move(problem), .fix = std::move(fix)}};
}
ComparisonEdited gone() {
    return refused("the filters Convolver compares have changed", "Look at the window again.");
}
// The channels of a slot's outputs, of the first entry of a list.
const Configuration* configuration(const HostSlot& slot) {
    return slot.list ? slot.list->front().filter.get() : slot.filter.get();
}

// Why the filter in `slot` cannot be the one that plays, or empty.
Advice cannot_play(const HostFilter& filter, const HostSlotHead& slot) {
    if (const auto& why = filter.unsuited(slot.letter); !why.empty())
        return why;
    if (filter.withheld(slot))
        return filter.no_filter_refusal();
    return {};
}

// The slot of `bank` to compare with `playing`, or to play where that is none:
// the uncorrected reference, or the first, of those that can play, if any can.
// Of two versions of a file, the one that played last.
std::uint32_t next_slot(const HostFilter& filter, const HostBank& bank,
                        std::optional<std::uint32_t> playing) {
    const auto hidden = bank.hidden_version();
    const auto worth = [&](const HostSlot& slot) {
        return slot.letter == playing               ? 0
               : !cannot_play(filter, slot).empty() ? 1
               : slot.letter == hidden              ? 2
               : slot.reference                     ? 4
                                                    : 3;
    };
    return std::ranges::max_element(bank.slots, {}, worth)->letter; // The first of the best.
}

// What `level` is matched to.
std::optional<double> matched_to(const HostSideLevel& level) {
    return level.level_db && level.gain_db ? std::optional(*level.level_db + *level.total_db())
                                           : std::nullopt;
}

// `bank` with one filter fewer and still two or more, each as loud as it was:
// Gain stays, and where the filter that goes was the quietest, what the others
// were turned down to meet it becomes part of their own offsets.
ComparisonEdited still_compared(const HostFilter& filter, HostBank bank, std::uint32_t removed,
                                const HostLevels& levels, std::string preset) {
    if (removed == bank.playing) {
        const bool partner = cannot_play(filter, *filter.partner()).empty();
        bank.playing = partner ? *bank.partner : next_slot(filter, bank, {});
        if (auto why = cannot_play(filter, *filter.slot(bank.playing)); !why.empty())
            return {.refused = std::move(why)};
    }
    if (bank.partner == removed && bank.is_version(removed) && !bank.is_version(bank.playing))
        bank.partner = removed == *bank.before ? bank.now : *bank.before; // In its place.
    else if (bank.partner == removed || bank.partner == bank.playing)
        bank.partner = next_slot(filter, bank, bank.playing);
    if (bank.match_levels)
        keep_levels(filter, bank, removed, levels);
    // One version of a file is left: load() gives it the slot both stood for.
    if (bank.is_version(removed)) {
        const auto kept = removed == *bank.before ? bank.now : *bank.before;
        const auto& went = *filter.slot(removed);
        if (const auto slot = std::ranges::find(bank.slots, kept, &HostSlot::letter);
            slot != bank.slots.end())
            slot->reference = slot->reference || went.reference;
        bank.before.reset();
        bank.before_chosen = false;
    }
    bank.delays_known = false;
    return holding(std::move(bank), std::move(preset));
}

ComparisonEdited without(const HostFilter& filter, std::uint32_t letter, const HostSettings& now,
                         std::size_t inputs, std::string preset) {
    auto bank = *filter.bank();
    const auto levels = filter.levels(now, inputs);
    std::erase_if(bank.slots, [&](const HostSlot& s) { return s.letter == letter; });
    if (bank.slots.size() > 1)
        return still_compared(filter, std::move(bank), letter, levels, std::move(preset));
    auto& kept = bank.slots.front();
    if (letter == bank.playing)
        if (const auto& why = filter.unsuited(kept.letter); !why.empty())
            return {.refused = why};
    const auto& level = levels[kept.letter == filter.slot().letter ? 0 : 1];
    if (kept.kind == HostSlotHead::Kind::no_filter) {
        // Beside a crossover it is silent, and alone it would not be.
        if (auto why = filter.no_filter_refusal(); !why.empty()) {
            return {.refused = std::move(why)};
        }
        // An empty instance, which plays its input as loud as it was.
        ComparisonEdited r;
        r.state.emplace();
        r.state->settings = now;
        r.state->settings->gain_db = std::max(min_gain_db, level.offset_db + level.match_db);
        r.state->settings->gain_mode = GainMode::set;
        r.state->settings->mix = 1;
        return r;
    }
    auto settings = into_gain(kept.offset_db, level, level.offset_db + level.match_db, now);
    auto r = holding(std::move(bank), {});
    r.state->settings = settings;
    return r;
}

ComparisonEdited beside_no_filter(const HostFilter& filter) {
    if (auto why = filter.no_filter_refusal(); !why.empty()) {
        return {.refused = std::move(why)};
    }
    auto bank = *filter.bank();
    for (const auto& slot : bank.slots)
        if (slot.kind == HostSlotHead::Kind::no_filter) { // Not compared now.
            bank.partner = slot.letter;
            return holding(std::move(bank), filter.accepted().preset);
        }
    // Its level is exact, so the others' are measured now (HostFilter::compare()).
    for (auto& slot : bank.slots)
        slot.loudness.clear();
    HostSlot none;
    none.kind = HostSlotHead::Kind::no_filter;
    auto preset = filter.accepted().preset;
    const auto free = first_free_slot(bank.slots);
    if (!free)
        return refused("Convolver holds eight filters to compare already, its most",
                       "Remove one first, then compare with No filter.");
    none.letter = *free;
    bank.partner = none.letter;
    if (!filter.partner()) {
        bank.match_levels = true;
        if (auto& first = bank.slots.front(); first.name.empty() && !preset.empty()) {
            first.name = std::exchange(preset, {});
            first.preset_name = true;
        }
    }
    bank.delays_known = false;
    bank.slots.push_back(none);
    std::ranges::sort(bank.slots, {}, &HostSlot::letter);
    return holding(std::move(bank), std::move(preset));
}

// Whether two filters are for the same speakers, as far as they say.
Advice reference_refusal(const HostBank& bank, const HostSlot& slot) {
    if (slot.kind == HostSlotHead::Kind::no_filter)
        return {.problem = "No filter cannot be the uncorrected reference",
                .fix = "Mark a filter that keeps the crossover and has no room correction."};
    const auto* c = configuration(slot);
    for (const auto& other : bank.slots)
        if (const auto* o = configuration(other);
            o && (o->output_channels != c->output_channels ||
                  (o->channel_mask && c->channel_mask && o->channel_mask != c->channel_mask)))
            return {.problem = "The filters are for different speakers, so one cannot be another "
                               "without correction",
                    .fix = "Mark a filter with the same outputs."};
    return {};
}

// Of two versions of a file, which are one slot, the mark of either is both's.
bool marked(const HostBank& bank, const HostSlotHead& slot) {
    return std::ranges::any_of(bank.slots, [&](const HostSlot& s) {
        return s.reference && (s.letter == slot.letter ||
                               (bank.is_version(s.letter) && bank.is_version(slot.letter)));
    });
}

ComparisonEdited reference(HostBank bank, std::size_t at, bool on, std::string preset) {
    auto& slot = bank.slots[at];
    if (marked(bank, slot) == on)
        return {};
    if (on)
        if (auto why = reference_refusal(bank, slot); !why.empty())
            return {.refused = std::move(why)};
    for (auto& other : bank.slots) // One at most, so none of them for a mark that goes.
        other.reference = false;
    slot.reference = on;
    return holding(std::move(bank), std::move(preset));
}
} // namespace

void keep_levels(const HostFilter& filter, HostBank& bank, std::uint32_t removed,
                 std::span<const HostSideLevel> levels) {
    // In the order of `levels`.
    std::vector<std::uint32_t> letters{filter.slot().letter, filter.partner()->letter};
    for (std::size_t i = 0; i < filter.others(); ++i)
        letters.push_back(filter.other(i).letter);
    std::vector<HostSideLevel> left;
    std::optional<double> before;
    for (std::size_t i = 0; i < letters.size(); ++i) {
        if (const auto level = matched_to(levels[i]))
            before = level;
        if (letters[i] != removed)
            left.push_back(levels[i]);
    }
    match_sides(left);
    std::optional<double> after;
    for (const auto& level : left)
        if (const auto to = matched_to(level))
            after = to;
    if (before && after && *before < *after)
        for (std::size_t i = 0; i < letters.size(); ++i)
            if (const auto slot = std::ranges::find(bank.slots, letters[i], &HostSlot::letter);
                slot != bank.slots.end() && matched_to(levels[i]))
                slot->offset_db += *before - *after;
}

std::uint32_t one_version(HostBankHead& head, std::uint32_t kept) noexcept {
    if (!head.before)
        return kept;
    const auto slot = *head.before;
    if (head.playing == kept)
        head.playing = slot;
    if (head.partner == kept)
        head.partner = slot;
    head.before.reset();
    head.before_chosen = false;
    return slot;
}

void match_sides(std::span<HostSideLevel> sides) noexcept {
    const auto heard = [](const HostSideLevel& s) {
        return s.level_db && s.gain_db ? std::optional(*s.level_db + *s.gain_db + s.offset_db)
                                       : std::nullopt;
    };
    std::optional<double> quietest;
    for (const auto& side : sides)
        if (const auto level = heard(side); level && (!quietest || *level < *quietest))
            quietest = level;
    for (auto& side : sides)
        if (const auto level = heard(side))
            side.match_db = *quietest - *level;
}

std::optional<HostSettings> into_gain(double& own_offset_db, const HostSideLevel& level,
                                      double offset_db, HostSettings now) noexcept {
    own_offset_db = 0;
    if (offset_db == 0)
        return std::nullopt;
    // EDGE-14: Match loudness goes on adding its part.
    const auto total = level.gain_db
                           ? std::optional(*level.gain_db + offset_db - level.loudness_match_db)
                           : std::nullopt;
    if (!total || *total < min_gain_db || *total > max_gain_db) {
        own_offset_db = offset_db;
        return std::nullopt;
    }
    now.gain_db = *total;
    now.gain_mode = GainMode::set;
    return now;
}

std::string encode_comparison_edit(const ComparisonEdit& edit) {
    std::string bytes{edit_encoding, static_cast<char>(edit.kind),
                      static_cast<char>(std::min(edit.letter, 0xffU)), edit.on ? '\1' : '\0'};
    detail::append_le64(bytes, edit.filters);
    bytes += edit.name;
    return bytes;
}

std::optional<ComparisonEdit> decode_comparison_edit(std::string_view bytes) {
    if (bytes.size() < edit_head || bytes.size() > edit_head + max_preset_name_bytes ||
        bytes[0] != edit_encoding || static_cast<unsigned char>(bytes[3]) > 1)
        return std::nullopt;
    const auto kind = static_cast<unsigned char>(bytes[1]),
               letter = static_cast<unsigned char>(bytes[2]);
    if (kind > static_cast<unsigned char>(Kind::blind_reveal) || letter >= max_bank_slots)
        return std::nullopt;
    const auto filters = detail::read_le64(bytes.substr(edit_number));
    return ComparisonEdit{static_cast<Kind>(kind), letter, bytes[3] != 0,
                          std::string(bytes.substr(edit_head)), filters};
}

ComparisonEdited edited(const HostFilter& filter, const ComparisonEdit& edit,
                        const HostSettings& now, std::size_t inputs) {
    if (edit.filters != filter.filters_number())
        return gone();
    if (filter.blind())
        return blind_edited(filter, edit);
    if (edit.kind == Kind::blind_start)
        return blind_start(filter, edit.on);
    if (edit.kind == Kind::put_back) {
        const auto* last = filter.put_back();
        if (!last)
            return refused("there is no filter to put back",
                           "Choose its file from the Choose Filter menu.");
        ComparisonEdited r;
        r.state.emplace();
        r.state->bank = last->bank;
        r.state->validated_bank = last->bank;
        r.state->preset_name = last->preset;
        // Mix changed only where No filter was kept.
        auto settings = now;
        settings.gain_db = last->settings.gain_db;
        settings.gain_mode = last->settings.gain_mode;
        settings.match_loudness = last->settings.match_loudness; // Gain counts from it.
        if (!filter.filter())
            settings.mix = last->settings.mix;
        r.state->settings = settings;
        return r;
    }
    if (!filter.filter())
        return gone();
    if (edit.kind == Kind::no_filter) {
        if (filter.versions())
            return gone();
        const auto none = [](const HostSlotHead& s) {
            return s.kind == HostSlotHead::Kind::no_filter;
        };
        if (none(filter.slot()) || (filter.partner() && none(*filter.partner())))
            return {};
        if (filter.comparison().before)
            return refused("Convolver holds two versions of a filter",
                           "Remove one of them first, then compare with No filter.");
        return beside_no_filter(filter);
    }
    const auto preset = filter.accepted().preset;
    if (edit.kind == Kind::clear_matching) {
        if (filter.partner())
            return gone();
        if (filter.slot().offset_db == 0)
            return {};
        auto bank = *filter.bank();
        auto& alone = bank.slots.front();
        const auto level = filter.levels(now, inputs)[0];
        auto settings = into_gain(alone.offset_db, level, level.offset_db, now);
        alone.offset_db = 0; // Out of Gain's range: the window said how much louder.
        auto r = holding(std::move(bank), preset);
        r.state->settings = settings;
        return r;
    }
    if (!filter.partner())
        return gone();
    // Two versions of a file have no name, mark or other filter of their own.
    if (filter.versions() &&
        (edit.kind == Kind::rename || edit.kind == Kind::reference || edit.kind == Kind::compare))
        return gone();
    auto bank = *filter.bank();
    if (edit.kind == Kind::match_levels || edit.kind == Kind::match_timing) {
        auto& on = edit.kind == Kind::match_levels ? bank.match_levels : bank.match_timing;
        if (on == edit.on)
            return {};
        on = edit.on;
        if (edit.kind == Kind::match_timing) {
            bank.delays_known = false;
            if (edit.on && filter.widest_lag_ms() > max_slot_delay_ms)
                return refused("the filters are more than 2 seconds apart",
                               "Match timing delays a filter by 2 seconds at most.");
        }
        return holding(std::move(bank), preset);
    }
    const auto found = std::ranges::find(bank.slots, edit.letter, &HostSlot::letter);
    if (found == bank.slots.end())
        return gone();
    switch (edit.kind) {
    case Kind::play:
        if (edit.letter == bank.playing)
            return {};
        if (auto why = cannot_play(filter, *found); !why.empty())
            return {.refused = std::move(why)};
        bank.partner = std::exchange(bank.playing, edit.letter);
        return holding(std::move(bank), preset);
    case Kind::compare:
        if (edit.letter == bank.playing || edit.letter == *bank.partner)
            return {};
        bank.partner = edit.letter;
        return holding(std::move(bank), preset);
    case Kind::rename: {
        if (found->kind == HostSlotHead::Kind::no_filter)
            return gone();
        if (!edit.name.empty() && !storable_preset_name(edit.name))
            return refused("the name cannot be used", "Use at most " +
                                                          std::to_string(max_preset_name_bytes) +
                                                          " bytes, without line breaks.");
        if (found->name == edit.name)
            return {};
        for (auto& slot : bank.slots) // Of two versions of a file, both.
            if (&slot == &*found ||
                (bank.is_version(slot.letter) && bank.is_version(edit.letter))) {
                slot.name = edit.name;
                slot.preset_name = false;
            }
        return holding(std::move(bank), preset);
    }
    case Kind::reference: {
        const auto at = static_cast<std::size_t>(found - bank.slots.begin());
        return reference(std::move(bank), at, edit.on, preset);
    }
    case Kind::remove:
        return without(filter, edit.letter, now, inputs, preset);
    default:
        return {};
    }
}

Advice reference_refusal(const HostFilter& filter) {
    if (!filter.partner())
        return {};
    const auto bank = filter.bank();
    return reference_refusal(*bank,
                             *std::ranges::find(bank->slots, bank->playing, &HostSlot::letter));
}

VersionNames version_names(std::int64_t before, std::int64_t now) {
    const auto local = [](std::int64_t seconds) {
        const auto time = static_cast<std::time_t>(seconds);
        std::tm at{};
#ifdef _WIN32
        const bool known = seconds > 0 && localtime_s(&at, &time) == 0;
#else
        const bool known = seconds > 0 && localtime_r(&time, &at) != nullptr;
#endif
        return known ? std::optional(at) : std::nullopt;
    };
    const auto a = local(before), b = local(now), today = local(std::time(nullptr));
    const auto same_day = [](const std::tm& x, const std::tm& y) {
        return x.tm_year == y.tm_year && x.tm_yday == y.tm_yday;
    };
    const bool one_minute = a && b && same_day(*a, *b) && a->tm_hour == b->tm_hour &&
                            a->tm_min == b->tm_min && before != now;
    const auto words = [&](const std::optional<std::tm>& at) -> std::string {
        if (!at)
            return {};
        // Appended piece by piece: GCC 12 warns wrongly of "text" + a temporary.
        std::string text;
        const auto two = [&](int n) {
            if (n < 10)
                text += '0';
            text += std::to_string(n);
        };
        two(at->tm_hour);
        text += ':';
        two(at->tm_min);
        if (one_minute) {
            text += ':';
            two(at->tm_sec);
        }
        if (today && same_day(*at, *today))
            return text;
        constexpr std::array months{"January",   "February", "March",    "April",
                                    "May",       "June",     "July",     "August",
                                    "September", "October",  "November", "December"};
        auto date = std::to_string(at->tm_mday);
        date += ' ';
        date += months.at(static_cast<std::size_t>(at->tm_mon));
        return date + ", " + text;
    };
    VersionNames names;
    names.before_time = words(a);
    names.now_time = words(b);
    for (auto [name, time] :
         {std::pair(&names.before, &names.before_time), std::pair(&names.now, &names.now_time)})
        if (!time->empty())
            *name += " (" + *time + ")";
    return names;
}

std::string slot_letter(std::uint32_t letter) {
    return std::string(1, static_cast<char>('A' + std::min<std::uint32_t>(letter, 25)));
}

std::string slot_title(const HostSlotHead& slot) {
    if (slot.kind == HostSlotHead::Kind::no_filter)
        return "No filter";
    if (!slot.name.empty())
        return slot.name;
    return slot.source.empty() ? "Saved filter" : slot.source;
}

std::string compared_title(const HostFilter& filter, const HostSlotHead& slot) {
    const auto& head = filter.comparison();
    if (!head.is_version(slot.letter))
        return held_title(filter, slot);
    auto names =
        version_names(filter.source_of(*head.before).changed, filter.source_of(head.now).changed);
    return slot.letter == *head.before ? names.before : names.now;
}

std::array<std::string, 2> compared_titles(const HostFilter& filter) {
    return {compared_title(filter, filter.slot()), compared_title(filter, *filter.partner())};
}

std::string held_title(const HostFilter& filter, const HostSlotHead& slot) {
    if (&slot == &filter.slot() && slot.kind != HostSlotHead::Kind::no_filter &&
        slot.name.empty() && slot.source.empty())
        if (auto name = filter_file_name(filter.accepted()); !name.empty())
            return name;
    return slot_title(slot);
}

std::string slot_label(const HostFilter& filter, std::uint32_t number) {
    const auto* slot = filter.filter() ? filter.numbered_slot(number) : nullptr;
    const auto& blind = filter.blind();
    if (blind && slot && filter.versions() && filter.comparison().is_version(slot->letter))
        return slot_letter(number) + " · Blind comparison";
    if (blind && slot)
        for (std::size_t i = 0; i < blind->letters.size(); ++i)
            if (slot->letter == blind->letters[i])
                return slot_letter(number) + " · Blind " + std::to_string(i + 1);
    return slot_letter(number) + " · " + (slot ? held_title(filter, *slot) : "(empty)");
}

std::string slot_refusal(const HostFilter& filter) {
    const auto& refused = filter.refused_slot();
    if (!refused)
        return {};
    const auto* slot = filter.numbered_slot(*refused);
    const auto* why =
        !slot                                                 ? "which is empty"
        : !filter.unsuited(slot->letter).empty()              ? "which does not suit the host"
        : !host_may_choose(filter.comparison(), slot->letter) ? "but a blind comparison is going on"
        : filter.withheld(*slot) ? "but Never play unfiltered sound is on"
                                 : "but these filters are too large for the host to switch";
    return "Filter Slot chose " + slot_letter(*refused) + ", " + why + "; " +
           slot_letter(filter.shown_number()) + " plays";
}

namespace {
// Whether what is heard does not depend on which filter of a pair plays.
bool heard_alike(const HostFilter& filter, const HostLevels& levels) noexcept {
    return filter.comparison().match_levels && matched_to(levels[0]) && matched_to(levels[1]);
}
// manual_takeover_db(), with Match loudness on or off once Manual plays.
std::optional<double> takeover_db(const HostFilter& filter, const HostSettings& now,
                                  std::size_t inputs, bool match_loudness) noexcept {
    const auto levels = filter.levels(now, inputs);
    const auto none = [](const HostSlotHead* slot) {
        return slot && slot->kind == HostSlotHead::Kind::no_filter;
    };
    const auto at = [&](std::size_t i) {
        return i > 1 ? &filter.other(i - 2) : i ? filter.partner() : &filter.slot();
    };
    // EDGE-14: what Match loudness then adds to Manual's Gain.
    const auto added = [match_loudness](const HostSideLevel& level) {
        return match_loudness ? level.loudness_match_db : 0;
    };
    const auto manual = [&](const HostSideLevel& level) {
        return level.gain_db ? std::optional(*level.gain_db - added(level)) : std::nullopt;
    };
    const std::size_t held = filter.partner() ? filter.others() + 2 : 1;
    // The same whichever of the two plays, and louder for neither.
    if (filter.blind() && !heard_alike(filter, levels)) {
        std::optional<double> lower;
        for (std::size_t i = 0; i < 2; ++i)
            if (!none(at(i)))
                if (const auto gain = manual(levels[i]); gain && (!lower || *gain < *lower))
                    lower = gain;
        return lower;
    }
    if (filter.comparison().match_levels) {
        // All are heard at the same level, but for rounding: the figure of the
        // first letter, so that it is the same whichever plays.
        std::optional<double> heard, quietest;
        std::uint32_t first = max_bank_slots;
        for (std::size_t i = 0; i < held; ++i) {
            const auto to = matched_to(levels[i]);
            if (!to)
                continue;
            if (at(i)->letter < first) {
                first = at(i)->letter;
                heard = to;
            }
            if (const auto own = *levels[i].level_db + levels[i].offset_db + added(levels[i]);
                !none(at(i)) && (!quietest || own < *quietest))
                quietest = own;
        }
        if (heard && quietest && matched_to(levels[0]))
            return *heard - *quietest;
    }
    return manual(levels[none(&filter.slot()) ? 1 : 0]);
}
} // namespace

std::optional<double> manual_takeover_db(const HostFilter& filter, const HostSettings& now,
                                         std::size_t inputs) noexcept {
    return takeover_db(filter, now, inputs, now.match_loudness);
}

MatchGain match_gain(const HostFilter& filter, const HostSettings& now,
                     std::size_t inputs) noexcept {
    MatchGain match;
    if (!filter.filter())
        return {.sets = true}; // For the reverb loaded next.
    auto ticked = now;
    ticked.match_loudness = true;
    ticked.gain_mode = GainMode::set;
    const auto levels = filter.levels(ticked, inputs);
    // Which of the two is matched is not for a blind comparison to tell.
    match.sets = !filter.blind() && filter.slot().kind != HostSlotHead::Kind::no_filter &&
                 filter.gains().level_db.has_value();
    match.lowers = !match.sets && std::ranges::any_of(levels, [](const HostSideLevel& level) {
        return level.loudness_match_db != 0;
    });
    if (const auto gain = takeover_db(filter, ticked, inputs, false))
        match.keeps_db = *gain - now.gain_db;
    match.same_level = !filter.blind() || heard_alike(filter, levels);
    return match;
}
} // namespace convolver
