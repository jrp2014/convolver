// SPDX-License-Identifier: GPL-2.0-or-later
// Private: --compare, which checks a rendered file against the file it should
// match (for example a host's render against a first-use example's expected.wav).
#pragma once

namespace convolver::cli {
// True when argv[1] is --compare, which run_comparison then handles.
bool is_comparison(int argc, char** argv);
// Exit status: 0 the files match, 1 they differ or cannot be read, 2 invalid usage.
int run_comparison(int argc, char** argv);
} // namespace convolver::cli
