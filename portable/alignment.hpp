// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// EDGE-20: the trims, delays and polarities set in Speakers against a filter
// that may hold them already, an aligned copy of its .cfg (aligned_copy.hpp),
// so that they never apply twice
// (docs/archive/plans/2026-12-26-outputs-panel.md#keeping-an-alignment-in-a-cfg).
#include "convolver/host.hpp"
#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace convolver {
// The trim, delay and polarity of the first `outputs` outputs at `rate`,
// without mute and solo, which a copy never holds.
std::vector<HostOutputPlay> alignment_of(const HostOutputs&, std::size_t outputs, int rate);
inline HostOutputPlay play_at(std::span<const HostOutputPlay> plays, std::size_t c) noexcept {
    return c < plays.size() ? plays[c] : HostOutputPlay{};
}
// Whether any of them does something.
bool aligns(std::span<const HostOutputPlay>) noexcept;
// `outputs` with those settings neutral on the first `count` outputs. Names,
// mutes, solo and "Never play unfiltered sound" stay, and it always records
// settings, so that a project saved from here on says that they are neutral.
HostOutputs without_alignment(HostOutputs outputs, std::size_t count);

// Whether `copy` is `original` with `plays` written into its route gains and
// output delays: delays to the frame, gains to the rounding of a .cfg's numbers.
bool is_aligned_copy(const Configuration& copy, const Configuration& original,
                     std::span<const HostOutputPlay> plays) noexcept;

// What an instance does with `next`, a file the user chose or a preset from the
// host, that is an aligned copy of a filter it holds, made with the settings it
// has now. A chosen list, or preset of two filters, with one in it is refused.
struct AlignmentTaken {
    bool copy = false;                      // Otherwise nothing below applies.
    Advice refused{};                       // Why it cannot play the copy as it plays now.
    std::optional<HostSettings> settings{}; // Unless `next` brings its own.
    HostOutputs outputs{};
    std::string note{}; // What changed, for the window and the log.
};
// Off the audio thread; `request.before` holds the settings in use. `next`
// records no output settings.
AlignmentTaken take_alignment(const HostFilter& filter, const HostState& next,
                              const HostRequest& request, const std::optional<HostLayout>& host);
} // namespace convolver
