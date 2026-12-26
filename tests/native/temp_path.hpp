// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <filesystem>
#include <random>
#include <string>
namespace convolver::test {
inline std::filesystem::path private_temp(const char* name) {
    return std::filesystem::temp_directory_path() /
           (std::string(name) + "-" + std::to_string(std::random_device{}()));
}
inline std::filesystem::path create_temp_folder(const char* name) {
    // Retry by suffix even if random_device repeats the same value.
    const auto base = private_temp(name);
    for (unsigned n = 0;; ++n) {
        auto path = base;
        if (n) {
            path += "-"; // Appended apart: GCC 12.3 warns falsely of "-" + a temporary.
            path += std::to_string(n);
        }
        if (std::filesystem::create_directory(path))
            return path;
    }
}
} // namespace convolver::test
