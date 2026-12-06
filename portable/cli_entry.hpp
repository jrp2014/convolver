// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <filesystem>

namespace convolver::cli {
// Windows supplies UTF-16 arguments; other systems supply native path bytes.
int native_run(int argc, std::filesystem::path::value_type** argv);
} // namespace convolver::cli
