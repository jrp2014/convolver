// SPDX-License-Identifier: GPL-2.0-or-later
// DIAG-51: Convolver Doctor's report (portable/doctor.hpp), from fake
// installations built in a temporary folder: the folders hosts scan, plug-in
// binaries made as minimal Windows program files, a fake registry and a
// Convolver log. Both architectures installed side by side is normal; what
// stops a host loading Convolver, or makes it load an unexpected copy, needs
// attention.
#include "convolver_identities.hpp"
#include "doctor.hpp"
#include "require.hpp"
#include "temp_path.hpp"
#include "utf8.hpp"
#include <array>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

namespace fs = std::filesystem;
using namespace convolver::doctor;
using ::convolver::test::require;

namespace {

constexpr std::uint16_t x86 = 0x014c, x64 = 0x8664;

void put16(std::string& data, std::size_t at, std::uint32_t value) {
    data[at] = static_cast<char>(value & 0xff);
    data[at + 1] = static_cast<char>((value >> 8) & 0xff);
}
void put32(std::string& data, std::size_t at, std::uint32_t value) {
    put16(data, at, value & 0xffff);
    put16(data, at + 2, value >> 16);
}

// A minimal Windows program file: headers, one section holding the import
// table, and `tail` after it (where a real plug-in has its strings).
std::string program_file(std::uint16_t machine, const std::vector<std::string>& imports,
                         const std::string& tail = {}) {
    const bool wide = machine != x86;
    const std::uint32_t optional_size = wide ? 240 : 224;
    std::string data(0x400 + 0x1000, '\0');
    data[0] = 'M';
    data[1] = 'Z';
    put32(data, 0x3c, 0x40);
    data.replace(0x40, 4, std::string("PE\0\0", 4));
    const std::size_t header = 0x44;
    put16(data, header, machine);
    put16(data, header + 2, 1); // One section.
    put16(data, header + 16, optional_size);
    const std::size_t optional = header + 20;
    put16(data, optional, wide ? 0x20b : 0x10b);
    put32(data, optional + (wide ? 108 : 92), 16); // Data directories.
    const std::size_t directories = optional + (wide ? 112 : 96);
    put32(data, directories + 8, 0x1000); // Imports at RVA 0x1000.
    put32(data, directories + 12, static_cast<std::uint32_t>(20 * (imports.size() + 1)));
    const std::size_t section = optional + optional_size;
    data.replace(section, 6, ".idata");
    put32(data, section + 8, 0x1000);  // Virtual size.
    put32(data, section + 12, 0x1000); // Virtual address.
    put32(data, section + 16, 0x1000); // Raw size.
    put32(data, section + 20, 0x400);  // Raw data.
    std::uint32_t name_rva = 0x1200;
    for (std::size_t i = 0; i < imports.size(); ++i) {
        const std::size_t descriptor = 0x400 + i * 20;
        put32(data, descriptor + 12, name_rva);
        put32(data, descriptor + 16, 0x1800);
        data.replace(0x400 + (name_rva - 0x1000), imports[i].size(), imports[i]);
        name_rva += static_cast<std::uint32_t>(imports[i].size() + 1);
    }
    return data + tail;
}

const std::vector<std::string> runtime_imports{"KERNEL32.dll", "VCRUNTIME140.dll", "MSVCP140.dll",
                                               "api-ms-win-crt-runtime-l1-1-0.dll"};

std::string class_id() {
    std::string hex;
    for (const auto word : convolver::identity::vst3_processor_class_id) {
        std::array<char, 9> digits{};
        std::snprintf(digits.data(), digits.size(), "%08X", static_cast<unsigned>(word));
        hex += digits.data();
    }
    return hex;
}

void write(const fs::path& path, const std::string& data) {
    fs::create_directories(path.parent_path());
    std::ofstream out(path, std::ios::binary);
    out << data;
    if (!out)
        throw std::runtime_error("cannot write " + path.string());
}

std::string moduleinfo(const std::string& version, const std::string& cid = class_id()) {
    return "{\n  \"Name\": \"Convolver\",\n  \"Version\": \"" + version +
           "\",\n  \"Factory Info\": {},\n  \"Classes\": [\n    {\n      \"CID\": \"" + cid +
           "\",\n      \"Version\": \"" + version + "\"\n    }\n  ]\n}\n";
}

// A Convolver.vst3 bundle with binaries for the given architectures.
void bundle(const fs::path& path, const std::string& version,
            const std::vector<std::pair<std::string, std::uint16_t>>& binaries,
            const std::string& binary_version = {}) {
    write(path / "Contents" / "Resources" / "moduleinfo.json", moduleinfo(version));
    for (const auto& [folder, machine] : binaries)
        write(path / "Contents" / folder / path.filename(),
              program_file(machine, runtime_imports,
                           "Session: Convolver " +
                               (binary_version.empty() ? version : binary_version) +
                               ", FFT backend "));
}

class FakeRegistry final : public Registry {
  public:
    std::map<std::tuple<View, std::string, std::string>, std::string> values;
    void set(View view, const std::string& key, const std::string& name, const std::string& value) {
        values[{view, key, name}] = value;
    }
    [[nodiscard]] std::optional<std::string> value(View view, std::string_view key,
                                                   std::string_view name) const override {
        const auto it = values.find({view, std::string(key), std::string(name)});
        return it == values.end() ? std::nullopt : std::optional(it->second);
    }
};

const std::string uninstall_key =
    "Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Convolver";

struct Machine64 {
    fs::path root;
    Computer computer{"Windows 11 Pro, version 24H2, build 26100.2605", "64-bit x86 (x64)", true,
                      "32-bit x86"};
    Places places;
    FakeRegistry registry;
    fs::path programs64, programs32;

    explicit Machine64(const fs::path& folder) : root(folder) {
        fs::remove_all(root);
        places.common_vst3_64 = root / "Program Files" / "Common Files" / "VST3";
        places.common_vst3_32 = root / "Program Files (x86)" / "Common Files" / "VST3";
        const auto local = root / "Users" / "jo.smith" / "AppData" / "Local";
        places.user_vst3 = local / "Programs" / "Common" / "VST3";
        places.older_copies = local / "Convolver" / "Older copies";
        places.log = local / "Convolver" / "Convolver.log";
        places.system_64 = root / "Windows" / "System32";
        places.system_32 = root / "Windows" / "SysWOW64";
        places.private_prefixes = {
            {convolver::detail::utf8_string(local), "%LOCALAPPDATA%"},
            {convolver::detail::utf8_string(root / "Users" / "jo.smith"), "%USERPROFILE%"}};
        for (const auto& system : {places.system_64, places.system_32})
            for (const char* name : {"KERNEL32.dll", "VCRUNTIME140.dll", "MSVCP140.dll"})
                write(system / name, "library");
        fs::create_directories(places.common_vst3_64);
        fs::create_directories(places.common_vst3_32);
        programs64 = root / "Program Files" / "Convolver";
        programs32 = root / "Program Files (x86)" / "Convolver";
    }
    void install(View view, const std::string& version) {
        const bool is64 = view == View::bits64;
        const auto folder = is64 ? programs64 : programs32;
        write(folder / "Uninstall.exe", program_file(is64 ? x64 : x86, {}));
        bundle((is64 ? places.common_vst3_64 : places.common_vst3_32) / "Convolver.vst3", version,
               {{is64 ? "x86_64-win" : "x86-win", is64 ? x64 : x86}});
        const auto text = convolver::detail::utf8_string(folder);
        registry.set(view, "Software\\Convolver", "InstallDir", text);
        registry.set(view, uninstall_key, "DisplayName", is64 ? "Convolver" : "Convolver (32-bit)");
        registry.set(view, uninstall_key, "DisplayVersion", version);
        registry.set(view, uninstall_key, "UninstallString",
                     "\"" + convolver::detail::utf8_string(folder / "Uninstall.exe") + "\"");
    }
    [[nodiscard]] Report report() const {
        return make_report(computer, places, registry, "1.4.73", "2026-12-24 12:00");
    }
};

// The text with / as this system's separator.
std::string native(std::string text) {
    for (auto& c : text)
        if (c == '/')
            c = static_cast<char>(fs::path::preferred_separator);
    return text;
}
bool has(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}
void require_has(const Report& report, const std::string& part, const std::string& what) {
    if (!has(report.text, part))
        throw std::runtime_error(what + ": the report lacks \"" + part + "\":\n" + report.text);
}
void require_lacks(const Report& report, const std::string& part, const std::string& what) {
    if (has(report.text, part))
        throw std::runtime_error(what + ": the report has \"" + part + "\":\n" + report.text);
}
void require_problems(const Report& report, int count, const std::string& what) {
    if (report.problems != count)
        throw std::runtime_error(what + ": " + std::to_string(report.problems) + " problems, not " +
                                 std::to_string(count) + ":\n" + report.text);
}

void program_files() {
    require(machine_in(program_file(x64, {})) == Machine::x64, "x64 machine");
    require(machine_in(program_file(x86, {})) == Machine::x86, "x86 machine");
    require(machine_in(program_file(0xaa64, {})) == Machine::arm64, "Arm64 machine");
    require(machine_in("MZ but not a program") == Machine::not_windows, "short file");
    require(machine_in(std::string(4096, 'x')) == Machine::not_windows, "not MZ");
    auto truncated = program_file(x64, {});
    put32(truncated, 0x3c, 0x7fffffff);
    require(machine_in(truncated) == Machine::not_windows, "PE header beyond the file");
    const auto imports32 = imports_in(program_file(x86, runtime_imports));
    require(imports32 == runtime_imports, "PE32 imports");
    require(imports_in(program_file(x64, runtime_imports)) == runtime_imports, "PE32+ imports");
    require(imports_in(program_file(x64, {})).empty(), "no imports");
    // A corrupt import table stops, rather than reading past the file.
    auto corrupt = program_file(x64, runtime_imports);
    put32(corrupt, 0x400 + 12, 0x7ffffff0);
    require(imports_in(corrupt).empty(), "corrupt import name");
    // A name that is not printable ASCII ends the list, never reaching a path.
    auto damaged = program_file(x64, {"KERNEL32.dll", "AB.dll", "C.dll"});
    damaged[0x400 + 0x200 + 13] = static_cast<char>(0xff);
    damaged[0x400 + 0x200 + 14] = static_cast<char>(0xfe);
    require(imports_in(damaged) == std::vector<std::string>{"KERNEL32.dll"}, "damaged name");
    // A section count far beyond the file, and a table past its end.
    auto sections = program_file(x64, runtime_imports);
    put16(sections, 0x44 + 2, 0xffff);
    require(imports_in(sections) == runtime_imports, "huge section count");
    auto beyond = program_file(x86, runtime_imports);
    put32(beyond, 0x44 + 20 + 96 + 8, 0x1ff0);
    require(imports_in(beyond).empty(), "import table past the end");
    require(imports_in(beyond.substr(0, 0x300)).empty(), "file cut before its section");
    require(version_in("xx Session: Convolver 1.4.71, FFT") == "1.4.71", "version");
    require(version_in("Session: Convolver 1.4.73+gabc (64-bit x86)") == "1.4.73",
            "version with a build suffix");
    require(!version_in("Session: Convolver , FFT").has_value(), "no version");
    require(!version_in("Session: Convolver 1..2 x").has_value(), "malformed version");
}

void privacy() {
    const std::vector<std::pair<std::string, std::string>> prefixes{
        {"C:\\Users\\jo", "%USERPROFILE%"}, {"C:\\Users\\jo\\AppData\\Local", "%LOCALAPPDATA%"}};
    require(without_private("loaded from c:\\users\\JO\\AppData\\Local\\x.vst3.", prefixes) ==
                "loaded from %LOCALAPPDATA%\\x.vst3.",
            "longest prefix first, ignoring case");
    require(without_private("C:\\Users\\joan\\x and C:\\Users\\jo\\y", prefixes) ==
                "C:\\Users\\joan\\x and %USERPROFILE%\\y",
            "only at a path boundary");
    require(without_private("\"C:\\Users\\jo\"", prefixes) == "\"%USERPROFILE%\"", "quoted");
    // CONVOLVER_LOG, or a log line, may spell the folder with /.
    require(without_private("C:/Users/jo/AppData/Local/Convolver.log", prefixes) ==
                "%LOCALAPPDATA%/Convolver.log",
            "either separator");
}

void healthy_side_by_side(const fs::path& folder) {
    Machine64 m(folder / "healthy");
    m.install(View::bits64, "1.4.71");
    m.install(View::bits32, "1.4.53");
    const auto r = m.report();
    // Two architectures at two versions are two separate products.
    require_problems(r, 0, "both architectures installed");
    require_has(r, "Nothing needs attention.", "healthy");
    require_has(r, "Convolver Doctor 1.4.73: report made 2026-12-24 12:00", "heading");
    require_has(r, "  64-bit entry: Convolver 1.4.71", "64-bit entry");
    require_has(r, "  32-bit entry: Convolver (32-bit) 1.4.53", "32-bit entry");
    require_has(r, native("x86_64-win/Convolver.vst3: 64-bit x86 (x64), Convolver 1.4.71 inside"),
                "64-bit binary");
    require_has(r, native("x86-win/Convolver.vst3: 32-bit x86, Convolver 1.4.53 inside"),
                "32-bit binary");
    require_has(r, "Libraries it needs: all 3 found", "imports");
    require_has(r,
                "  64-bit hosts: " +
                    convolver::detail::utf8_string(m.places.common_vst3_64 / "Convolver.vst3") +
                    " (1.4.71)",
                "64-bit hosts' copy");
    require_has(r, "  32-bit hosts: ", "32-bit hosts' copy");
    require_has(r, "There is none yet.", "no log");
    require_has(r, "made by the 32-bit x86 Convolver Doctor", "the Doctor's build");
}

void user_copy_shadows(const fs::path& folder) {
    Machine64 m(folder / "shadow");
    m.install(View::bits64, "1.4.71");
    m.install(View::bits32, "1.4.71");
    bundle(m.places.user_vst3 / "Convolver.vst3", "1.4.10", {{"x86_64-win", x64}});
    const auto r = m.report();
    require_problems(r, 1, "a per-user copy for 64-bit hosts");
    require_has(r, "64-bit hosts can find 2 copies of Convolver", "two 64-bit copies");
    require_lacks(r, "32-bit hosts can find", "32-bit hosts find one copy");
    require_has(r,
                "  64-bit hosts: %LOCALAPPDATA%" + std::string(1, fs::path::preferred_separator) +
                    "Programs",
                "the per-user copy first, without the account's name");
    require_lacks(r, "jo.smith", "the account's name");
}

void wrong_machine(const fs::path& folder) {
    Machine64 m(folder / "machine");
    m.install(View::bits64, "1.4.71");
    write(m.places.common_vst3_64 / "Convolver.vst3" / "Contents" / "x86_64-win" / "Convolver.vst3",
          program_file(x86, runtime_imports, "Session: Convolver 1.4.71, FFT"));
    const auto r = m.report();
    require_has(r, "is a 32-bit x86 binary, but it is in the folder for 64-bit hosts", "machine");
    require_has(r, "  64-bit hosts: none", "no loadable 64-bit copy");
    require_problems(r, 1, "wrong machine");
}

void missing_runtime(const fs::path& folder) {
    Machine64 m(folder / "runtime");
    m.install(View::bits32, "1.4.71");
    fs::remove(m.places.system_32 / "VCRUNTIME140.dll");
    const auto r = m.report();
    require_problems(r, 1, "missing 32-bit runtime");
    require_has(r, "needs VCRUNTIME140.dll, which 32-bit programs cannot find", "runtime");
    require_has(r, "vc_redist.x86.exe", "the 32-bit Redistributable");
    require_has(r, "1 of 3 missing", "imports line");
}

void broken_entries(const fs::path& folder) {
    Machine64 m(folder / "entries");
    m.install(View::bits64, "1.4.71");
    m.install(View::bits32, "1.4.71");
    fs::remove(m.programs64 / "Uninstall.exe");
    m.registry.set(View::bits32, uninstall_key, "DisplayVersion", "1.4.72");
    const auto r = m.report();
    require_has(r, "Uninstall.exe\" (missing)", "the listing marks the uninstaller");
    require_has(r, "which is missing, so it cannot be removed from there", "missing uninstaller");
    require_has(r, "is 1.4.71: an upgrade or removal did not finish", "version mismatch");
    require_problems(r, 2, "two broken entries");

    // Both entries running one uninstaller.
    Machine64 same(folder / "same-uninstaller");
    same.install(View::bits64, "1.4.71");
    same.install(View::bits32, "1.4.71");
    same.registry.set(View::bits32, uninstall_key, "UninstallString",
                      "\"" + convolver::detail::utf8_string(same.programs64 / "Uninstall.exe") +
                          "\"");
    const auto s = same.report();
    require_has(s, "Both entries in Installed apps run the same uninstaller", "same uninstaller");
    require_has(s, "which is not in its installation folder", "wrong folder");
}

void mixed_and_renamed(const fs::path& folder) {
    Machine64 m(folder / "mixed");
    m.install(View::bits64, "1.4.71");
    bundle(m.places.common_vst3_64 / "Convolver.vst3", "1.4.71", {{"x86_64-win", x64}}, "1.4.53");
    // A renamed bundle: hosts load Contents\<arch>\<bundle name> only.
    const auto renamed = m.places.common_vst3_32 / "Convolver old.vst3";
    write(renamed / "Contents" / "Resources" / "moduleinfo.json", moduleinfo("1.4.10"));
    write(renamed / "Contents" / "x86-win" / "Convolver.vst3",
          program_file(x86, runtime_imports, "Session: Convolver 1.4.10, FFT"));
    const auto r = m.report();
    require_has(r, "mixes versions: its moduleinfo.json says 1.4.71", "mixed versions");
    require_has(r, "is not named after its bundle (Convolver old.vst3)", "renamed bundle");
    require_problems(r, 2, "mixed and renamed");
}

void nothing_installed(const fs::path& folder) {
    Machine64 m(folder / "nothing");
    // Another product's bundle of the same name is not Convolver.
    write(m.places.common_vst3_64 / "Convolver.vst3" / "Contents" / "Resources" / "moduleinfo.json",
          moduleinfo("2.0.0", "00000000000000000000000000000000"));
    write(m.places.common_vst3_64 / "Other.vst3" / "Contents" / "Resources" / "moduleinfo.json",
          moduleinfo("1.0.0", "11111111111111111111111111111111"));
    const auto r = m.report();
    require_problems(r, 1, "nothing installed");
    require_has(r, "No Convolver plug-in is in the standard VST3 folders", "nothing");
    require_has(r, "another product's plug-in named like Convolver", "same-named product");
    require_lacks(r, "Other.vst3", "other products are left out");
    require_has(r, "(no such folder)", "the per-user folder is absent");
}

void log_sessions(const fs::path& folder) {
    Machine64 m(folder / "log");
    m.install(View::bits64, "1.4.73");
    m.install(View::bits32, "1.4.71");
    const auto local = convolver::detail::utf8_string(
        m.places.user_vst3.parent_path().parent_path().parent_path());
    const auto binary64 = convolver::detail::utf8_string(
        m.places.common_vst3_64 / "Convolver.vst3" / "Contents" / "x86_64-win" / "Convolver.vst3");
    write(m.places.log,
          "2026-12-23 09:00:00 Convolver 1.4.71 VST3 in vsthostBridge32 (process 40): Session: "
          "Convolver 1.4.71, FFT backend PFFFT (1.3), CPU kernels baseline, process 40, host "
          "program vsthostBridge32.\r\n"
          "2026-12-23 09:00:01 Convolver 1.4.71 VST3 in vsthostBridge32 (process 40): Request 1: "
          "Loaded a filter for 48000 Hz from " +
              local + "\\Music\\room.cfg.\r\n" +
              "2026-12-24 10:00:00 Convolver 1.4.73 VST3 in vsthost (process 41): Session: "
              "Convolver 1.4.73 (64-bit x86), FFT backend PFFFT (1.3), CPU kernels AVX2+FMA, "
              "process 41, host program vsthost, loaded from " +
              binary64 + ".\r\n");
    auto r = m.report();
    require_problems(r, 0, "sessions are notes");
    require_has(r, "2026-12-24 10:00:00  vsthost, process 41: Convolver 1.4.73 VST3, 64-bit x86",
                "the newest session first, with its architecture");
    require_has(r, "      loaded from " + binary64, "where it loaded from");
    require_has(r, "vsthostBridge32, process 40: Convolver 1.4.71 VST3, run by the host's bridge",
                "the bridged session");
    require_has(r, "vsthostBridge32 ran Convolver 1.4.71 at 2026-12-23 09:00:00. A host's bridge",
                "the bridge note");
    require_has(r, "%LOCALAPPDATA%\\Music\\room.cfg", "log lines without the account's folder");
    require_lacks(r, "jo.smith", "the account's name");
    require_lacks(r, "loaded from Convolver", "no false path");
    require_lacks(r, "which is not in the standard VST3 folders", "the loaded file is installed");

    // The newest session loaded a copy that has gone.
    write(m.places.log, "2026-12-24 10:00:00 Convolver 1.4.73 VST3 in vsthost (process 41): "
                        "Session: Convolver 1.4.73 (64-bit x86), FFT backend PFFFT (1.3), "
                        "process 41, host program vsthost, loaded from C:\\Gone\\Convolver.vst3."
                        "\n");
    r = m.report();
    require_has(r,
                "loaded Convolver from C:\\Gone\\Convolver.vst3, which is not in the standard VST3 "
                "folders",
                "a gone copy");
    // A log line in another encoding: shown as it is, never a crash.
    write(m.places.log, "2026-12-24 10:00:00 Convolver 1.4.73 VST3 in vsthost (process 41): "
                        "Session: Convolver 1.4.73 (64-bit x86), FFT backend PFFFT (1.3), "
                        "process 41, host program vsthost, loaded from C:\\M\xfcsik\xff\xfe\\"
                        "Convolver.vst3.\n");
    r = m.report();
    require_has(r, "which is not in the standard VST3 folders", "a log path that is not UTF-8");
}

void older_copies(const fs::path& folder) {
    Machine64 m(folder / "older");
    m.install(View::bits64, "1.4.71");
    bundle(m.places.older_copies / "Convolver 1.4.10.vst3", "1.4.10", {{"x86_64-win", x64}});
    const auto r = m.report();
    require_problems(r, 0, "older copies are notes");
    require_has(r, "Convolver 1.4.10.vst3 (1.4.10)", "the older copy");
    require_has(r, "1 older copy is kept in %LOCALAPPDATA%", "the note");
}

void unlisted_copy(const fs::path& folder) {
    Machine64 m(folder / "unlisted");
    bundle(m.places.common_vst3_64 / "Convolver.vst3", "1.4.71", {{"x86_64-win", x64}});
    const auto r = m.report();
    require_problems(r, 0, "a copy without an entry is a note");
    require_has(r, "has no entry in Installed apps", "unlisted copy");
}

// DIAG-52: an entry is checked against the bundle its installer put in the
// shared folder, not against a copy in a folder below it, which sorts first
// or last by its name.
void copies_below(const fs::path& folder) {
    for (const std::string below : {"Backup", "Old"}) {
        Machine64 m(folder / ("below-" + below));
        m.install(View::bits64, "1.4.82");
        m.install(View::bits32, "1.4.82");
        const auto old = m.places.common_vst3_64 / below / "Convolver.vst3";
        bundle(old, "1.4.10", {{"x86_64-win", x64}});
        auto r = m.report();
        require_has(r, "64-bit hosts can find 2 copies of Convolver", below + ": two copies");
        require_problems(r, 1, below + ": only the second copy");
        // The copy below does not stand in for a missing plug-in.
        fs::remove_all(m.places.common_vst3_64 / "Convolver.vst3");
        r = m.report();
        require_has(r, "but there is no 64-bit plug-in in", below + ": the plug-in is missing");
        require_problems(r, 1, below + ": only the missing plug-in");
        // With no entry at all, it is still one that Installed apps cannot remove.
        for (const char* value : {"DisplayName", "DisplayVersion", "UninstallString"})
            m.registry.values.erase({View::bits64, uninstall_key, value});
        r = m.report();
        require_has(
            r, convolver::detail::utf8_string(old) + " (1.4.10) has no entry in Installed apps",
            below + ": unlisted");
        require_problems(r, 0, below + ": an unlisted copy is a note");
    }
}

void more_entries(const fs::path& folder) {
    Machine64 m(folder / "more-entries");
    m.install(View::bits64, "1.4.71");
    m.install(View::bits32, "1.4.71");
    m.registry.set(View::bits64, uninstall_key, "DisplayName", "Convolver (32-bit)");
    m.registry.values.erase({View::bits32, uninstall_key, "UninstallString"});
    const auto r = m.report();
    require_has(r, "names the other architecture's package", "64-bit entry naming 32-bit");
    require_has(r, "has no uninstaller command", "no uninstaller");
    require_problems(r, 2, "two entry problems");
}

void identity_without_moduleinfo(const fs::path& folder) {
    // What an interrupted removal leaves: no moduleinfo.json, the binary
    // still Convolver's.
    Machine64 m(folder / "no-moduleinfo");
    m.install(View::bits64, "1.4.71");
    fs::remove(m.places.common_vst3_64 / "Convolver.vst3" / "Contents" / "Resources" /
               "moduleinfo.json");
    auto r = m.report();
    require_has(r, "has no readable moduleinfo.json", "missing moduleinfo.json");
    require_has(r, "  64-bit hosts: ", "still found");
    require_problems(r, 1, "missing moduleinfo.json");

    // Named Convolver, nothing inside says so: not counted, not "delete it".
    Machine64 n(folder / "named-only");
    write(n.places.common_vst3_64 / "Convolver Pro.vst3" / "Contents" / "x86_64-win" /
              "Convolver Pro.vst3",
          program_file(x64, runtime_imports));
    r = n.report();
    require_has(r, "neither a moduleinfo.json nor a plug-in file in it says it is Convolver's",
                "named only");
    require_has(r, "No Convolver plug-in is in the standard VST3 folders", "not counted");
    require_problems(r, 1, "named only");

    // An empty folder for one kind of host.
    Machine64 e(folder / "empty-folder");
    e.install(View::bits64, "1.4.71");
    fs::create_directories(e.places.common_vst3_64 / "Convolver.vst3" / "Contents" / "x86-win");
    r = e.report();
    require_has(r, "Contents\\x86-win folder is empty", "empty architecture folder");
}

void links(const fs::path& folder) {
    Machine64 m(folder / "links");
    m.install(View::bits64, "1.4.71");
    fs::create_directories(m.places.user_vst3);
    std::error_code error;
    fs::create_directory_symlink(m.places.common_vst3_64 / "Convolver.vst3",
                                 m.places.user_vst3 / "Convolver.vst3", error);
    if (error) {
        std::cout << "links: skipped, cannot make a link here (" << error.message() << ")\n";
        return;
    }
    const auto r = m.report();
    require_has(r, "reached through a link", "the link is shown");
    require_lacks(r, "can find 2 copies", "a link to the same copy is one copy");
    require_problems(r, 0, "a link to the installed copy");
}

void linked_vendor_folder(const fs::path& folder) {
    Machine64 m(folder / "vendor");
    m.install(View::bits64, "1.4.71");
    bundle(m.root / "Elsewhere" / "Convolver.vst3", "1.4.10", {{"x86_64-win", x64}});
    fs::create_directories(m.places.user_vst3);
    std::error_code error;
    fs::create_directory_symlink(m.root / "Elsewhere", m.places.user_vst3 / "Vendor", error);
    if (error) {
        std::cout << "linked_vendor_folder: skipped, cannot make a link here (" << error.message()
                  << ")\n";
        return;
    }
    const auto r = m.report();
    require_has(r, "64-bit hosts can find 2 copies of Convolver",
                "a copy in a linked vendor folder is found, as hosts find it");
    require_problems(r, 1, "a second 64-bit copy through a linked folder");
}

void misplaced_bundle(const fs::path& folder) {
    Machine64 m(folder / "misplaced");
    bundle(m.places.common_vst3_32 / "Convolver.vst3", "1.4.71", {{"x86_64-win", x64}});
    auto r = m.report();
    require_has(r, "holds no plug-in file for 32-bit hosts, the only ones that scan this folder",
                "an x64 bundle in the 32-bit hosts' folder");
    require_has(r, "  64-bit hosts: none", "64-bit hosts do not look there");
    // A bundle with both builds serves the hosts that look there.
    Machine64 both(folder / "both-builds");
    bundle(both.places.common_vst3_32 / "Convolver.vst3", "1.4.71",
           {{"x86_64-win", x64}, {"x86-win", x86}});
    r = both.report();
    require_lacks(r, "holds no plug-in file for", "a bundle with a build for its folder's hosts");
}

void arm_windows(const fs::path& folder) {
    Machine64 m(folder / "arm");
    m.computer.processor = "64-bit Arm";
    m.install(View::bits64, "1.4.71");
    // Arm64EC binaries say x64 in their header.
    bundle(m.places.user_vst3 / "Convolver.vst3", "1.4.71", {{"arm64ec-win", x64}});
    const auto r = m.report();
    require_has(r, "  Arm hosts: none (Convolver has no Arm build", "Arm hosts");
    require_lacks(r, "is a 64-bit x86 (x64) binary, but it is in the folder", "Arm64EC is x64");
}

void windows_32(const fs::path& folder) {
    Machine64 m(folder / "windows32");
    m.computer.windows_64 = false;
    m.computer.processor = "32-bit x86";
    m.places.common_vst3_64.clear();
    m.places.system_64.clear();
    m.install(View::bits32, "1.4.71");
    // Values in the 64-bit view do not exist on 32-bit Windows.
    m.registry.set(View::bits64, uninstall_key, "DisplayName", "Convolver");
    const auto r = m.report();
    require_problems(r, 0, "32-bit Windows");
    require_has(r, "  Entry: Convolver (32-bit) 1.4.71", "one entry");
    require_lacks(r, "64-bit", "nothing 64-bit on 32-bit Windows");
    require_has(r, "  32-bit hosts: ", "32-bit hosts");
}

} // namespace

int main() {
    fs::path dir;
    int status = 0;
    try {
        dir = ::convolver::test::create_temp_folder("convolver-doctor");
        program_files();
        privacy();
        healthy_side_by_side(dir);
        user_copy_shadows(dir);
        wrong_machine(dir);
        missing_runtime(dir);
        broken_entries(dir);
        mixed_and_renamed(dir);
        nothing_installed(dir);
        log_sessions(dir);
        older_copies(dir);
        unlisted_copy(dir);
        copies_below(dir);
        windows_32(dir);
        more_entries(dir);
        identity_without_moduleinfo(dir);
        links(dir);
        linked_vendor_folder(dir);
        misplaced_bundle(dir);
        arm_windows(dir);
        std::cout << "Convolver Doctor report checks passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        status = 1;
    }
    std::error_code ec;
    fs::remove_all(dir, ec);
    return status;
}
