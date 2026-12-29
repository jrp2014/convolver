// SPDX-License-Identifier: GPL-2.0-or-later
#include "comparison_edit.hpp"
#include <algorithm>
#include <array>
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
constexpr char edit_encoding = 3; // The first byte; bump on any change.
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
ComparisonEdited without(const HostFilter& filter, std::uint32_t letter, const HostSettings& now,
                         std::size_t inputs) {
    auto bank = *filter.bank();
    const auto levels = filter.levels(now, inputs);
    std::erase_if(bank.slots, [&](const HostSlot& s) { return s.letter == letter; });
    auto& kept = bank.slots.front();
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
    HostSlot none;
    none.kind = HostSlotHead::Kind::no_filter;
    auto preset = filter.accepted().preset;
    if (const auto* other = filter.partner()) {
        none.letter = other->letter;
        std::erase_if(bank.slots, [&](const HostSlot& s) { return s.letter == none.letter; });
    } else {
        none.letter = bank.playing == 0 ? 1 : 0;
        bank.partner = none.letter;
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
            return {.problem = "The two filters are for different speakers, so one cannot be the "
                               "other without correction",
                    .fix = "Mark a filter with the same outputs."};
    return {};
}

ComparisonEdited reference(HostBank bank, std::size_t at, bool on, std::string preset) {
    auto& slot = bank.slots[at];
    if (slot.reference == on)
        return {};
    if (on) {
        if (auto why = reference_refusal(bank, slot); !why.empty())
            return {.refused = std::move(why)};
        for (auto& other : bank.slots)
            other.reference = false;
    }
    slot.reference = on;
    return holding(std::move(bank), std::move(preset));
}
} // namespace

void match_sides(std::array<HostSideLevel, 2>& sides) noexcept {
    const auto heard = [](const HostSideLevel& s) {
        return s.level_db && s.gain_db ? std::optional(*s.level_db + *s.gain_db + s.offset_db)
                                       : std::nullopt;
    };
    const auto a = heard(sides[0]), b = heard(sides[1]);
    if (a && b)
        sides[*a > *b ? 0 : 1].match_db = -std::abs(*a - *b);
}

std::optional<HostSettings> into_gain(double& own_offset_db, const HostSideLevel& level,
                                      double offset_db, HostSettings now) noexcept {
    own_offset_db = 0;
    if (offset_db == 0)
        return std::nullopt;
    const auto total = level.gain_db ? std::optional(*level.gain_db + offset_db) : std::nullopt;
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
    for (std::size_t i = edit_number; i < edit_head; ++i)
        bytes += static_cast<char>(edit.filters >> 8 * (i - edit_number) & 0xff);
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
    std::uint64_t filters = 0;
    for (std::size_t i = edit_number; i < edit_head; ++i)
        filters |= std::uint64_t{static_cast<unsigned char>(bytes[i])} << 8 * (i - edit_number);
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
    if (filter.versions() && (edit.kind == Kind::rename || edit.kind == Kind::reference))
        return gone();
    auto bank = *filter.bank();
    if (edit.kind == Kind::match_levels || edit.kind == Kind::match_timing) {
        auto& on = edit.kind == Kind::match_levels ? bank.match_levels : bank.match_timing;
        if (on == edit.on)
            return {};
        on = edit.on;
        if (edit.kind == Kind::match_timing) {
            bank.delays_known = false;
            if (edit.on && std::abs(filter.partner_lag_ms().value_or(0)) > max_slot_delay_ms)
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
        if (auto why = filter.partner_unsuited(); !why.empty()) {
            return {.refused = std::move(why)};
        }
        if (found->kind == HostSlotHead::Kind::no_filter &&
            filter.outputs().never_unfiltered.value_or(false)) {
            return {.refused = filter.no_filter_refusal()};
        }
        bank.partner = std::exchange(bank.playing, edit.letter);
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
        found->name = edit.name;
        found->preset_name = false;
        return holding(std::move(bank), preset);
    }
    case Kind::reference: {
        const auto at = static_cast<std::size_t>(found - bank.slots.begin());
        return reference(std::move(bank), at, edit.on, preset);
    }
    case Kind::remove:
        if (edit.letter == bank.playing)
            if (auto why = filter.partner_unsuited(); !why.empty()) {
                return {.refused = std::move(why)};
            }
        return without(filter, edit.letter, now, inputs);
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

std::array<std::string, 2> compared_titles(const HostFilter& filter) {
    const auto& plays = filter.slot();
    if (filter.versions()) {
        auto names = version_names(filter.version_before().changed, filter.version_now().changed);
        const bool before = plays.letter == filter.comparison().before.value_or(0);
        return {before ? names.before : names.now, before ? names.now : names.before};
    }
    std::array titles{slot_title(plays), slot_title(*filter.partner())};
    // A filter that came from a preset, or a project without its name.
    if (plays.kind != HostSlotHead::Kind::no_filter && plays.name.empty() && plays.source.empty())
        if (auto name = filter_file_name(filter.accepted()); !name.empty())
            titles[0] = std::move(name);
    return titles;
}

std::optional<double> manual_takeover_db(const HostFilter& filter, const HostSettings& now,
                                         std::size_t inputs) noexcept {
    const auto levels = filter.levels(now, inputs);
    const auto* other = filter.partner();
    const std::array none{filter.slot().kind == HostSlotHead::Kind::no_filter,
                          other && other->kind == HostSlotHead::Kind::no_filter};
    if (filter.comparison().match_levels && levels[0].level_db && levels[1].level_db &&
        levels[0].gain_db && levels[1].gain_db) {
        // Both are heard at the same level, but for rounding: the figure of
        // the first letter, so that it is the same whichever plays.
        const auto& first = levels[other->letter < filter.slot().letter ? 1 : 0];
        const auto heard = *first.level_db + *first.total_db();
        std::optional<double> quietest;
        for (std::size_t i = 0; i < 2; ++i)
            if (const auto own = *levels[i].level_db + levels[i].offset_db;
                !none[i] && (!quietest || own < *quietest))
                quietest = own;
        if (quietest)
            return heard - *quietest;
    }
    if (filter.blind()) { // The same whichever plays, and louder for neither.
        std::optional<double> lower;
        for (std::size_t i = 0; i < 2; ++i)
            if (!none[i] && levels[i].gain_db && (!lower || *levels[i].gain_db < *lower))
                lower = levels[i].gain_db;
        return lower;
    }
    return none[0] ? levels[1].gain_db : levels[0].gain_db;
}
} // namespace convolver
