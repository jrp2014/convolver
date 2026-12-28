// SPDX-License-Identifier: GPL-2.0-or-later
// VST3-11: the windows' recent filter files (portable/recent_files.hpp):
// newest first, without repeats, at most ten, beside the log CONVOLVER_LOG
// names and none when it turns the log off. PLUG-29: otherwise in the
// platform's application-data folder, on macOS taking the list from the
// log's folder, where 1.2 kept it, once.
#include "editor_log.hpp"
#include "recent_files.hpp"
#include "require.hpp"
#include "temp_path.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using namespace convolver;
namespace {
using ::convolver::test::require;
void set_variable(const char* name, const std::string& value) {
#ifdef _WIN32
    _putenv_s(name, value.c_str());
#else
    setenv(name, value.c_str(), 1);
#endif
}
void unset_variable(const char* name) {
#ifdef _WIN32
    _putenv_s(name, ""); // Setting a variable empty removes it on Windows.
#else
    unsetenv(name);
#endif
}
void write_text(const fs::path& path, const std::string& text) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << text;
    require(static_cast<bool>(out), "writing " + path.string());
}
std::string joined(const std::vector<std::string>& files) {
    std::string text;
    for (const auto& file : files)
        text += file + ";";
    return text;
}

// PLUG-29: without CONVOLVER_LOG, the platform's application-data folder.
void platform_folder(const fs::path& dir) {
    unset_variable("CONVOLVER_LOG");
#if defined(__APPLE__)
    const auto home = dir / "home";
    set_variable("HOME", home.string());
    const auto list = home / "Library" / "Application Support" / "Convolver" / "recent-filters.txt";
    const auto earlier = home / "Library" / "Logs" / "Convolver" / "recent-filters.txt";
    require(recent_files_path() == list, "macOS list file: " + recent_files_path().string());
    require(earlier_recent_files_path() == earlier,
            "1.2's list file: " + earlier_recent_files_path().string());
    require(recent_files().empty() && !fs::exists(list), "a list before anything was loaded");

    // 1.2's list is read once: copied to the new file and removed.
    write_text(earlier, "/filters/a.cfg\n/filters/b.wav\n");
    require(recent_files() == std::vector<std::string>{"/filters/a.cfg", "/filters/b.wav"},
            "1.2's list: " + joined(recent_files()));
    require(fs::exists(list) && !fs::exists(earlier), "1.2's list moved");
    require(recent_files() == std::vector<std::string>{"/filters/a.cfg", "/filters/b.wav"},
            "the moved list: " + joined(recent_files()));
    // A 1.2 instance still open writes its list again: the new one is read,
    // and the next save removes the old file.
    write_text(earlier, "/filters/old.cfg\n");
    require(recent_files().front() == "/filters/a.cfg", "the new list is read first");
    require(remember_recent_file("/filters/c.cfg") && !fs::exists(earlier) &&
                recent_files() ==
                    std::vector<std::string>{"/filters/c.cfg", "/filters/a.cfg", "/filters/b.wav"},
            "saved after 1.2 wrote: " + joined(recent_files()));
    // Clearing the list removes 1.2's file too.
    fs::remove(list);
    write_text(earlier, "/filters/old.cfg\n");
    require(forget_recent_files() && recent_files().empty() && !fs::exists(earlier),
            "cleared with 1.2's list there");
    // An unreadable old list does not keep the new one from starting.
    fs::remove(list);
    fs::create_directory(earlier);
    require(recent_files().empty(), "an unreadable 1.2 list");
    fs::remove(earlier);
    require(remember_recent_file("/filters/d.cfg") &&
                recent_files() == std::vector<std::string>{"/filters/d.cfg"},
            "a list after an unreadable 1.2 list: " + joined(recent_files()));
#elif defined(_WIN32)
    set_variable("LOCALAPPDATA", (dir / "local").string());
    require(recent_files_path() == dir / "local" / "Convolver" / "recent-filters.txt",
            "Windows list file: " + recent_files_path().string());
    require(earlier_recent_files_path().empty(), "an earlier list file on Windows");
#else
    set_variable("XDG_STATE_HOME", (dir / "state").string());
    require(recent_files_path() == dir / "state" / "convolver" / "recent-filters.txt",
            "list file: " + recent_files_path().string());
    require(earlier_recent_files_path().empty(), "an earlier list file");
    require(remember_recent_file("/filters/a.cfg") &&
                recent_files() == std::vector<std::string>{"/filters/a.cfg"},
            "a list in XDG_STATE_HOME: " + joined(recent_files()));
#endif
}

// The editor tests clear both files. Direct runs must get a fresh folder
// even when a host's log was inherited. CTest keeps its evidence path.
void editor_preferences(const fs::path& dir) {
    for (const auto* name : {"au.editor", "vst3.editor"}) {
        for (const auto& inherited : {fs::path(), dir / "personal.log"}) {
            if (inherited.empty())
                unset_variable("CONVOLVER_LOG");
            else
                set_variable("CONVOLVER_LOG", inherited.string());
            const auto original = recent_files_path();
            test::isolate_editor_preferences(name);
            const auto folder = host_log_path().parent_path();
            require(recent_files_path() != original && fs::is_empty(folder),
                    "the editor test needs a private folder");
            const auto base = test::editor_test_base(host_log_path());
            const auto previous = fs::current_path();
            fs::current_path(base);
            test::isolate_editor_preferences(name);
            fs::current_path(previous);
            require(host_log_path().parent_path() == folder, "child lost the isolated preferences");
            fs::remove(folder);
            fs::remove(folder.parent_path());
            fs::remove(base);
        }
    }
    const auto log = fs::current_path() / "test-logs" / "vst3.editor" / "convolver-tests.log";
    set_variable("CONVOLVER_LOG", log.string());
    test::isolate_editor_preferences("vst3.editor");
    require(host_log_path() == log, "the editor test changed CTest's log");
    auto build = fs::current_path() / ".";
#ifndef _WIN32
    build = dir / "alias";
    fs::create_directory_symlink(fs::current_path(), build);
#endif
    const auto au = build / "test-logs" / "au.editor" / "convolver-tests.log";
    set_variable("CONVOLVER_LOG", au.string());
    test::isolate_editor_preferences("au.editor");
    require(host_log_path() == au, "lost the AU log through a build directory alias");
}

void run(const fs::path& dir) {
    // Beside the log, in a folder made when the first file is remembered.
    set_variable("CONVOLVER_LOG", (dir / "logs" / "convolver.log").string());
    require(recent_files_path() == dir / "logs" / "recent-filters.txt",
            "list file: " + recent_files_path().string());
    require(earlier_recent_files_path().empty(), "an earlier list file beside a chosen log");
    require(recent_files().empty(), "a list before anything was loaded");

    require(remember_recent_file("/filters/a.cfg") && remember_recent_file("/filters/b.wav") &&
                remember_recent_file("/filters/a.cfg"),
            "remembering");
    require(recent_files() == std::vector<std::string>{"/filters/a.cfg", "/filters/b.wav"},
            "newest first, no repeats: " + joined(recent_files()));
    // Paths are kept as given, spaces and all, in UTF-8.
    require(remember_recent_file("/Users/jo/Room filters/kök.cfg") &&
                recent_files().front() == "/Users/jo/Room filters/kök.cfg",
            "a path with spaces and accents");
    require(!remember_recent_file("/filters/two\nlines.cfg") && !remember_recent_file(""),
            "a path with a line break, or none, is not kept");

    for (int i = 0; i < 12; ++i)
        require(remember_recent_file("/filters/" + std::to_string(i) + ".cfg"), "remembering");
    const auto files = recent_files();
    require(files.size() == recent_files_kept && files.front() == "/filters/11.cfg" &&
                files.back() == "/filters/2.cfg",
            "ten kept: " + joined(files));
    // EDGE-19: a run of steps leaves one entry, and a file it only passed
    // through keeps the place it had.
    require(remember_recent_step("/filters/new.cfg", "") &&
                remember_recent_step("/filters/5.cfg", "/filters/new.cfg") &&
                recent_files().front() == "/filters/5.cfg" && recent_files().size() == 10,
            "a step to a file further down: " + joined(recent_files()));
    require(remember_recent_step("/filters/end.cfg", "/filters/5.cfg"), "the last step");
    auto expected = files;
    expected.insert(expected.begin(), "/filters/end.cfg");
    expected.resize(recent_files_kept);
    require(recent_files() == expected, "after a run of steps: " + joined(recent_files()));
    // Back to the file the run began at, and on.
    require(forget_recent_files() && remember_recent_file("/filters/a.cfg") &&
                remember_recent_step("/filters/b.cfg", "") &&
                remember_recent_step("/filters/a.cfg", "/filters/b.cfg") &&
                recent_files() == std::vector<std::string>{"/filters/a.cfg"} &&
                remember_recent_step("/filters/c.cfg", "/filters/a.cfg") &&
                recent_files() == std::vector<std::string>{"/filters/c.cfg", "/filters/a.cfg"},
            "a run past where it began: " + joined(recent_files()));
    // Another window's file since the step before stays.
    require(remember_recent_file("/filters/other.cfg") &&
                remember_recent_step("/filters/d.cfg", "/filters/c.cfg") &&
                recent_files() == std::vector<std::string>{"/filters/d.cfg", "/filters/other.cfg",
                                                           "/filters/c.cfg", "/filters/a.cfg"},
            "two windows: " + joined(recent_files()));
    // A run through another folder leaves the one before its entry.
    require(remember_recent_step("/more/a.cfg", "/filters/d.cfg") &&
                recent_files()[0] == "/more/a.cfg" && recent_files()[1] == "/filters/d.cfg",
            "a step into another folder: " + joined(recent_files()));
    require(!remember_recent_step("", "/filters/d.cfg"), "a step to no file");
    // Nothing left beside the list from its replacement.
    std::size_t entries = 0;
    for (const auto& entry : fs::directory_iterator(dir / "logs"))
        if (entry.path().filename() != "convolver.log")
            ++entries;
    require(entries == 1, "files beside the list: " + std::to_string(entries));

    // A list edited by hand on Windows still reads.
    write_text(recent_files_path(), "C:\\Filters\\room.cfg\r\n\r\nC:\\Filters\\room.cfg\r\n");
    require(recent_files() == std::vector<std::string>{"C:\\Filters\\room.cfg"},
            "CRLF list: " + joined(recent_files()));

    // A damaged line must never select a prefix of the path. A missing
    // newline or many blank lines must not defeat the ten-entry bound.
    const std::string nul("a.cfg\0b.cfg", 11);
    write_text(recent_files_path(), nul + "\ninvalid-\xff\nvalid.cfg");
    require(recent_files() == std::vector<std::string>{"valid.cfg"} && !remember_recent_file(nul),
            "damaged Recent Filters path accepted");
    for (const char ch : {'a', '\n'}) {
        const std::string large(1024 * 1024 + 1, ch);
        write_text(recent_files_path(), large);
        require(recent_files().empty() && !remember_recent_file("new.cfg") &&
                    fs::file_size(recent_files_path()) == large.size(),
                "oversized Recent Filters list read or replaced");
    }
    require(forget_recent_files() && recent_files().empty(), "Clear Menu");

#ifdef _WIN32
    // PLUG-129: another program that reads the list for a moment, sharing
    // reading and writing but not deletion as std::ifstream does, only
    // delays a save.
    require(remember_recent_file("/filters/a.cfg"), "remembering");
    {
        const std::ifstream held(recent_files_path());
        require(held.is_open(), "holding the list");
        require(!remember_recent_file("/filters/held.cfg"), "a held list was replaced");
    }
    // The reader lets go 10 ms after the save has written its own file, so a
    // save that asked once would be refused. More than one try, as a busy
    // machine can keep the reader past the save's wait.
    const auto folder = recent_files_path().parent_path();
    bool saved = false;
    for (int attempt = 0; attempt < 3 && !saved; ++attempt) {
        std::ifstream held(recent_files_path());
        std::atomic<bool> done{false};
        std::thread reader([&] {
            const auto writing = [&] {
                return std::ranges::any_of(fs::directory_iterator(folder), [](const auto& entry) {
                    return entry.path().extension() == ".tmp";
                });
            };
            while (!done && !writing())
                std::this_thread::yield();
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            held.close();
        });
        saved = remember_recent_file("/filters/b.cfg");
        done = true;
        reader.join();
    }
    require(saved && recent_files().front() == "/filters/b.cfg",
            "a list held for a moment was not saved: " + joined(recent_files()));
#endif
#ifndef _WIN32 // Setting a variable empty removes it on Windows.
    const auto list = recent_files_path();
    fs::remove(list);
    fs::create_symlink(list.filename(), list);
    require(!remember_recent_file("/filters/test.cfg") && fs::is_symlink(list),
            "overwrote an unreadable list");
    fs::remove(list);
    fs::create_directory_symlink(dir, list);
    require(!remember_recent_file("/filters/next.cfg") && fs::is_symlink(list),
            "replaced a list after a failed read");
    set_variable("CONVOLVER_LOG", "");
    require(recent_files_path().empty() && recent_files().empty() &&
                !remember_recent_file("/filters/a.cfg"),
            "a list with the log turned off");
#endif
}
} // namespace

int main() {
    fs::path dir;
    int status = 0;
    try {
        dir = ::convolver::test::create_temp_folder("convolver-recent-files");
        platform_folder(dir);
        editor_preferences(dir);
        run(dir);
        std::cout << "recent files checks passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        status = 1;
    }
    std::error_code ec;
    fs::remove_all(dir, ec);
    return status;
}
