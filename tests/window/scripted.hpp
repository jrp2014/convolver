// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112: what a test needs to run the scripted window program
// (scripted_program.cpp): a script and a record in a scratch folder, the
// environment that points the program at them, and waiting for a line of
// the record.
#pragma once
#include "../native/require.hpp"
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <thread>
#include <unistd.h>
#include <vector>

namespace convolver::window::test {
using ::convolver::test::require;

class Scripted {
  public:
    // `commands`: the script's lines. Selects the scripted face.
    explicit Scripted(const std::string& commands) {
        static int count = 0;
        folder_ =
            std::filesystem::temp_directory_path() /
            ("convolver-window-test-" + std::to_string(::getpid()) + "-" + std::to_string(++count));
        std::filesystem::create_directories(folder_);
        std::ofstream(folder_ / "script") << commands;
        std::ofstream(folder_ / "record");
        ::setenv("CONVOLVER_WINDOW_SCRIPT", (folder_ / "script").c_str(), 1);
        ::setenv("CONVOLVER_WINDOW_RECORD", (folder_ / "record").c_str(), 1);
        ::setenv("CONVOLVER_WINDOW_FACE", "scripted", 1);
    }
    ~Scripted() {
        std::error_code ignored;
        std::filesystem::remove_all(folder_, ignored);
    }
    Scripted(const Scripted&) = delete;
    Scripted& operator=(const Scripted&) = delete;

    // The script of the second window program (convolver-window-second),
    // for a process whose CONVOLVER_WINDOW_FACE lists it after the first.
    void second(const std::string& commands) const {
        std::ofstream(folder_ / "script-second") << commands;
        std::ofstream(folder_ / "record-second", std::ios::app);
        ::setenv("CONVOLVER_WINDOW_SCRIPT_SECOND", (folder_ / "script-second").c_str(), 1);
        ::setenv("CONVOLVER_WINDOW_RECORD_SECOND", (folder_ / "record-second").c_str(), 1);
    }
    // How many of the second program's record's lines start with `prefix`.
    std::size_t second_count(const std::string& prefix) const {
        std::ifstream in(folder_ / "record-second");
        std::size_t found = 0;
        for (std::string line; std::getline(in, line);)
            found += line.starts_with(prefix) ? 1U : 0U;
        return found;
    }

    std::vector<std::string> lines() const {
        std::ifstream in(folder_ / "record");
        std::vector<std::string> out;
        for (std::string line; std::getline(in, line);)
            out.push_back(line);
        return out;
    }
    // How many of the record's lines start with `prefix`.
    std::size_t count(const std::string& prefix) const {
        std::size_t found = 0;
        for (const auto& line : lines())
            found += line.starts_with(prefix) ? 1U : 0U;
        return found;
    }
    // The last line that starts with `prefix`; empty when none does.
    std::string last(const std::string& prefix) const {
        std::string found;
        for (const auto& line : lines())
            if (line.starts_with(prefix))
                found = line;
        return found;
    }
    // Waits until `done` holds, running `turn` (the host's run loop, or
    // nothing) between looks; fails with `what` and the record after ten
    // seconds.
    void wait(
        const std::function<bool()>& done, const std::string& what,
        const std::function<void()>& turn = [] {}) const {
        const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(10);
        while (!done()) {
            if (std::chrono::steady_clock::now() > limit) {
                std::string seen;
                for (const auto& line : lines())
                    seen += "\n  " + line;
                require(false, "timed out waiting for " + what + "; the program recorded:" + seen);
            }
            turn();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }
    // The script for the program's next start.
    void rewrite(const std::string& commands) const {
        std::ofstream(folder_ / "script") << commands;
    }
    // Lets a script past its "gate NAME".
    void open(const std::string& gate) const {
        std::ofstream(folder_ / gate) << "open";
    }
    // Whether the last line that starts with `prefix` holds `part`.
    bool last_has(const std::string& prefix, const std::string& part) const {
        return last(prefix).find(part) != std::string::npos;
    }
    void wait_for(
        const std::string& prefix, std::size_t at_least = 1,
        const std::function<void()>& turn = [] {}) const {
        wait([&] { return count(prefix) >= at_least; }, "\"" + prefix + "\"", turn);
    }

  private:
    std::filesystem::path folder_;
};

// Whether a process with this number exists, running or not yet collected.
inline bool exists(pid_t pid) {
    return std::filesystem::exists("/proc/" + std::to_string(pid));
}
} // namespace convolver::window::test
