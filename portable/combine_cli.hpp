// SPDX-License-Identifier: GPL-2.0-or-later
// Private: --combine, which writes filters in series as one new .cfg with one
// WAV beside it (EDGE-22).
#pragma once

namespace convolver::cli {
// True when argv[1] is --combine, which run_combination then handles.
bool is_combination(int argc, char** argv);
// Exit status: 0 both files are written, 1 a filter or file problem (neither
// is kept), 2 invalid usage.
int run_combination(int argc, char** argv);
} // namespace convolver::cli
