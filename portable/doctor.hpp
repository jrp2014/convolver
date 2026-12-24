// SPDX-License-Identifier: GPL-2.0-or-later
// DIAG-51: Convolver Doctor's report, a read-only description of Convolver on
// a Windows computer for a user to send with a problem report: Windows and
// its runtimes, the installers' entries in both registry views, every copy of
// the plug-in in the folders hosts scan (the architecture each binary really
// is, its version and the libraries it needs), which copy each kind of host
// loads, and the recent sessions in the Convolver log. It loads no Convolver
// code, so it works when the plug-in cannot, and it changes nothing.
//
// Portable, so that tests build fake installations on any system:
// doctor_windows.cpp gathers what only Windows can say (Computer, Places, the
// registry) and doctor_main.cpp shows the report.
#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace convolver::doctor {

// HKEY_LOCAL_MACHINE's two views on 64-bit Windows. 32-bit Windows has only
// the 32-bit one.
enum class View { bits64, bits32 };

class Registry {
  public:
    Registry() = default;
    Registry(const Registry&) = delete;
    Registry& operator=(const Registry&) = delete;
    virtual ~Registry() = default;
    // HKEY_LOCAL_MACHINE\<key>, value <name>, in that view, as UTF-8 text (a
    // number in decimal); nothing when the key or value is absent or cannot
    // be read.
    [[nodiscard]] virtual std::optional<std::string> value(View view, std::string_view key,
                                                           std::string_view name) const = 0;
};

struct Computer {
    std::string windows;    // "Windows 11 Pro, version 24H2, build 26100.2605"
    std::string processor;  // "64-bit x86 (x64)"
    bool windows_64 = true; // 64-bit Windows: 64-bit hosts and two registry views
    std::string doctor;     // The build that made the report: "32-bit x86"
};

struct Places {
    std::filesystem::path common_vst3_64; // Empty on 32-bit Windows.
    std::filesystem::path common_vst3_32;
    std::filesystem::path user_vst3;    // %LOCALAPPDATA%\Programs\Common\VST3
    std::filesystem::path older_copies; // %LOCALAPPDATA%\Convolver\Older copies
    std::filesystem::path log;          // Convolver.log, with Convolver.log.old beside it
    std::filesystem::path system_64; // System32 as 64-bit programs see it; empty on 32-bit Windows
    std::filesystem::path system_32; // Where 32-bit programs find Windows' libraries
    // Text the report shows in another form, so that it leaves out the
    // account's name: (C:\Users\name, %USERPROFILE%) and the like.
    std::vector<std::pair<std::string, std::string>> private_prefixes;
};

struct Report {
    std::string text; // Lines end with \n.
    int problems = 0; // How many things need attention.
};

[[nodiscard]] Report make_report(const Computer& computer, const Places& places,
                                 const Registry& registry, std::string_view version,
                                 std::string_view now);

// The parts, for the tests.

// The machine a Windows executable or library (PE file) is built for.
enum class Machine { not_windows, x86, x64, arm64, arm64ec, other };
[[nodiscard]] Machine machine_in(std::string_view file);
// The libraries it names in its import table, as written there (load-time
// imports only: delay-loaded ones need not be present to load it).
[[nodiscard]] std::vector<std::string> imports_in(std::string_view file);
// The Convolver version written inside a plug-in binary (its log's
// "Session: Convolver VERSION" text), or nothing.
[[nodiscard]] std::optional<std::string> version_in(std::string_view file);
// The text with each private prefix replaced, ignoring ASCII case, where it
// ends at a path boundary.
[[nodiscard]] std::string
without_private(std::string text, const std::vector<std::pair<std::string, std::string>>& prefixes);

} // namespace convolver::doctor
