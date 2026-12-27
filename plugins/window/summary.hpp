// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112 (a prototype): what the Linux window shows of the plug-in's
// report, worked out in the plug-in by the shared window model
// (portable/window_model.hpp), as for the macOS and Windows windows, and
// sent to the window program as a Summary (messages.hpp). The program gets
// what it shows and nothing of the report behind it, so a long filter list
// cannot keep what plays, what was refused, why and the fix from arriving.
//
// VST3-13: the playback settings too, each as the window shows it, by the
// rules the macOS and Windows windows follow for their rows.
#pragma once
#include "host_report.hpp"
#include "messages.hpp"
#include <string>
#include <vector>

namespace convolver::window {
// A playback setting as the adapter has it now: its value and range in the
// parameter's own units (decibels, per cent, an entry's index), and a
// list's entries.
struct SettingNow {
    double value = 0, minimum = 0, maximum = 1;
    std::vector<std::string> entries;
};
struct SettingsNow {
    SettingNow gain, gain_mode, mix, latency;
};
// The summary's texts for `report` (none: the plug-in has no report to
// give) and `settings`. The caller sets `request`, `bypass` and what is
// said and counted.
Summary summary_of(const HostReport* report, const SettingsNow& settings);
// The value a slider's position (0 to `whole`) stands for: Gain along the
// window's taper, Mix evenly between its ends.
double value_at(Setting setting, std::uint32_t position, const SettingNow& now);
} // namespace convolver::window
