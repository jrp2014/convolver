// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "host_log.hpp"
#include "recent_files.hpp"
#include "require.hpp"
#include "response_view.hpp"
#include "temp_path.hpp"
#include <cstdlib>
#include <filesystem>

namespace convolver::test {
// Call once before opening any window or starting a processor's worker.
// Only CTest's own log folder is safe to clear. A direct run may inherit
// CONVOLVER_LOG from a real host, or have no override at all.
inline void isolate_editor_preferences() {
    namespace fs = std::filesystem;
    auto log = fs::current_path() / "test-logs" / "vst3.editor" / "convolver-tests.log";
    if (host_log_path() != log) {
        log = fs::absolute(create_temp_folder("convolver-vst3-editor")) / "convolver-tests.log";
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
