// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
// EDGE-14, EDGE-26 and EDGE-13: what the window says beside Match loudness,
// Width and Report filter's delay, the same on every system
// (docs/project/plans/2026-12-28-loudness-width-and-delay.md). Part of
// host_report.cpp; private to the library, as the report carries the words.
#include "convolver/host.hpp"
#include "host_report.hpp"

#include <optional>
#include <string>
#include <vector>

namespace convolver {

// `name`: what the window calls the filter that plays. Without a host a list
// has chosen none yet.
HostReverb reverb_notes(const HostSettings&, const HostFilter&, const std::optional<HostLayout>&,
                        const std::string& name);

// Every text a window keeps room for, with the longest figures and a file's
// name of ordinary length.
struct ReverbNoteTexts {
    std::vector<std::string> match, advice, brief, width, delay;
};
ReverbNoteTexts reverb_note_texts();

} // namespace convolver
