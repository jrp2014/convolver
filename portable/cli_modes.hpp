// SPDX-License-Identifier: GPL-2.0-or-later
// The modes of convolver other than rendering. Each prints its own help.
// run() reports exceptions and maps UsageError to exit status 2.
#pragma once
#include <string_view>

namespace convolver::cli {
int run_comparison(int argc, char** argv);
int run_combination(int argc, char** argv);
// Unlike --compare and --combine, an inspection option need not come first.
bool is_inspection(int argc, char** argv);
int run_inspection(int argc, char** argv);

inline bool help_requested(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        const std::string_view arg = argv[i];
        if (arg == "--help" || arg == "-h")
            return true;
    }
    return false;
}
} // namespace convolver::cli
