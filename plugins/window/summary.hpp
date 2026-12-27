// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112 (a prototype): what the Linux window shows of the plug-in's
// report, worked out in the plug-in by the shared window model
// (portable/window_model.hpp), as for the macOS and Windows windows, and
// sent to the window program as a Summary (messages.hpp). The program gets
// what it shows and nothing of the report behind it, so a long filter list
// cannot keep what plays, what was refused, why and the fix from arriving.
#pragma once
#include "host_report.hpp"
#include "messages.hpp"

namespace convolver::window {
// The summary's texts for `report` (none: the plug-in has no report to
// give). The caller sets `request` and `bypass`.
Summary summary_of(const HostReport* report);
} // namespace convolver::window
