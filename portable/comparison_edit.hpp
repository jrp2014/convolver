// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// EDGE-4: what the user does in a window to the filters an instance compares.
// Private to the plug-in library.
#include "convolver/host.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace convolver {
// One thing the user does. It says what to do and not what the comparison then
// is, so that one made from an older report never undoes another. A file to
// compare with is a request of its own (HostRequest::beside).
struct ComparisonEdit {
    enum class Kind : std::uint8_t {
        play,           // `letter`
        match_levels,   // `on`
        match_timing,   // `on`
        rename,         // `letter`, `name`; empty for the file's name.
        reference,      // `letter`, `on`: the uncorrected reference.
        remove,         // `letter`
        clear_matching, // A filter alone: its own offset goes, into Gain if it can.
        no_filter,      // Compare with No filter.
        put_back        // HostFilter::put_back()
    };
    Kind kind = Kind::play;
    std::uint32_t letter = 0;
    bool on = false;
    std::string name{};
    // HostComparison::filters of the report the user acted on. A menu, a name
    // or a question can stay open while other filters are loaded, and what the
    // user chose there was not about those: it is refused.
    std::uint64_t filters = 0;
    bool operator==(const ComparisonEdit&) const = default;
};
// An edit as bytes, for the Audio Unit's property; decoding gives nothing for
// bytes that are not exactly one.
std::string encode_comparison_edit(const ComparisonEdit& edit);
std::optional<ComparisonEdit> decode_comparison_edit(std::string_view bytes);

// What an edit makes of what `filter` holds: the state to load with the request
// HostRequestKind::edited, or why it is refused; neither when it changes nothing.
// `now`: the settings in use, on `inputs` channels. The state holds settings
// only when the edit changes them.
struct ComparisonEdited {
    Advice refused{};
    std::optional<HostState> state{};
};
ComparisonEdited edited(const HostFilter& filter, const ComparisonEdit& edit,
                        const HostSettings& now, std::size_t inputs);

// What Match levels takes off the louder of two filters, into its `match_db`,
// as HostProcessor's matched() does on the audio thread.
void match_sides(std::span<HostSideLevel> sides) noexcept;
// Puts the level of a filter that stays alone, `offset_db` from what Gain or
// its Gain mode plays, into Gain, or leaves it as the filter's own offset where
// Gain cannot go. The settings to use, if they change.
std::optional<HostSettings> into_gain(double& own_offset_db, const HostSideLevel& level,
                                      double offset_db, HostSettings now) noexcept;

// Why the filter that plays cannot be the uncorrected reference, or empty.
Advice reference_refusal(const HostFilter& filter);

// "A" to "H".
std::string slot_letter(std::uint32_t letter);
// What a window calls a slot: the name the user gave it, its file's, or
// "No filter".
std::string slot_title(const HostSlotHead& slot);
// slot_title() of a slot `filter` holds. The one that plays may have come from a
// preset, or a project, with only the name kept beside it.
std::string held_title(const HostFilter& filter, const HostSlotHead& slot);
// "C · Quiet listening": a slot as the host's own control names it, with
// "(empty)" for one without a filter.
std::string slot_label(const HostFilter& filter, std::uint32_t letter);
// Why the slot the host's control asks for does not play (refused_slot()), and
// what does: "Filter Slot chose E, which is empty; A plays". Empty for none.
std::string slot_refusal(const HostFilter& filter);
// The Gain at which Manual plays every filter as it plays now under `now`, or
// for filters whose levels are not matched, the one that plays; none when
// nothing has a gain.
std::optional<double> manual_takeover_db(const HostFilter& filter, const HostSettings& now,
                                         std::size_t inputs) noexcept;
} // namespace convolver
