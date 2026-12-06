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
    for (;;) {
        auto path = private_temp(name);
        if (std::filesystem::create_directory(path))
            return path;
    }
}
} // namespace convolver::test
