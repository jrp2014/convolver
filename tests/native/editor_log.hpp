// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "host_log.hpp"
#include "recent_files.hpp"
#include "require.hpp"
#include "response_view.hpp"
#include "temp_path.hpp"
#include <cstdlib>
#include <filesystem>
#include <string_view>

namespace convolver::test {
// CTest sets <build>/test-logs/<test>/convolver-tests.log.
inline std::filesystem::path editor_test_base(const std::filesystem::path& log) {
    return log.parent_path().parent_path().parent_path();
}

// Call once before opening any window or starting a processor's worker.
// Only CTest's own log folder is safe to clear. Compare the existing build
// directory by identity: the test-logs tree may not have been created yet.
inline void isolate_editor_preferences(std::string_view test_name) {
    namespace fs = std::filesystem;
    const auto suffix = fs::path("test-logs") / test_name / "convolver-tests.log";
    auto log = host_log_path();
    const auto base = editor_test_base(log);
    std::error_code error;
    if (!log.is_absolute() || log != base / suffix ||
        !fs::equivalent(base, fs::current_path(), error)) {
        // Keep manual logs for diagnosis. Use the same layout so a fresh
        // AU process can reopen this run's preferences from the same base.
        log = fs::absolute(create_temp_folder("convolver-editor")) / suffix;
        fs::create_directories(log.parent_path());
#ifdef _WIN32
        const auto result = _wputenv_s(L"CONVOLVER_LOG", log.c_str());
#else
        const auto result = setenv("CONVOLVER_LOG", log.c_str(), 1);
#endif
        require(result == 0, "cannot set CONVOLVER_LOG for the editor test");
    }
    require(host_log_path() == log && recent_files_path().parent_path() == log.parent_path() &&
                view::response_preferences_path().parent_path() == log.parent_path(),
            "cannot isolate the editor test's Recent Filters and Response preferences");
}
} // namespace convolver::test
