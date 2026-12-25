// SPDX-License-Identifier: GPL-2.0-or-later
// DIAG-51: Convolver Doctor's report (doctor.hpp).
#include "doctor.hpp"
#include "convolver_identities.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <system_error>

namespace convolver::doctor {
namespace fs = std::filesystem;
namespace {

// --- Text ---------------------------------------------------------------

char lower(char c) {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}
std::string lowered(std::string_view text) {
    std::string out(text);
    std::ranges::transform(out, out.begin(), lower);
    return out;
}
bool contains_ignoring_case(std::string_view text, std::string_view part) {
    return lowered(text).find(lowered(part)) != std::string::npos;
}
bool starts_with_ignoring_case(std::string_view text, std::string_view start) {
    return text.size() >= start.size() && lowered(text.substr(0, start.size())) == lowered(start);
}
std::string path_text(const fs::path& path) {
    return detail::utf8_string(path);
}
bool same_path(const fs::path& a, const fs::path& b) {
    // Windows compares file names without regard to case.
    return lowered(path_text(a.lexically_normal())) == lowered(path_text(b.lexically_normal()));
}
// "1.4.71": digits in parts separated by single dots.
bool well_formed_version(std::string_view version) {
    bool digits = false;
    for (const char c : version) {
        if (c == '.') {
            if (!digits)
                return false;
            digits = false;
        } else if (c >= '0' && c <= '9')
            digits = true;
        else
            return false;
    }
    return digits;
}
std::string plural(std::size_t count, std::string_view one, std::string_view many) {
    return std::to_string(count) + " " + std::string(count == 1 ? one : many);
}

std::string processor_class_id() {
    std::string hex;
    for (const auto word : identity::vst3_processor_class_id) {
        std::array<char, 9> digits{};
        std::snprintf(digits.data(), digits.size(), "%08X", static_cast<unsigned>(word));
        hex += digits.data();
    }
    return hex;
}

// --- Files --------------------------------------------------------------

std::optional<std::string> read_file(const fs::path& path, std::uintmax_t limit) {
    std::error_code error;
    const auto size = fs::file_size(path, error);
    if (error || size > limit)
        return std::nullopt;
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return std::nullopt;
    std::string data(static_cast<std::size_t>(size), '\0');
    in.read(data.data(), static_cast<std::streamsize>(data.size()));
    data.resize(static_cast<std::size_t>(in.gcount()));
    if (in.bad())
        return std::nullopt;
    return data;
}
// The last `tail` bytes of a file, from the start of a line.
std::optional<std::string> read_tail(const fs::path& path, std::uintmax_t tail) {
    std::error_code error;
    const auto size = fs::file_size(path, error);
    if (error)
        return std::nullopt;
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return std::nullopt;
    const auto start = size > tail ? size - tail : 0;
    in.seekg(static_cast<std::streamoff>(start));
    std::string data(static_cast<std::size_t>(size - start), '\0');
    in.read(data.data(), static_cast<std::streamsize>(data.size()));
    data.resize(static_cast<std::size_t>(in.gcount()));
    if (in.bad())
        return std::nullopt;
    if (start > 0) {
        const auto newline = data.find('\n');
        data.erase(0, newline == std::string::npos ? data.size() : newline + 1);
    }
    return data;
}
std::string local_time(fs::file_time_type when) {
    using namespace std::chrono;
    // The file clock's epoch differs between libraries; measure from now.
    const auto system = time_point_cast<system_clock::duration>(
        when - fs::file_time_type::clock::now() + system_clock::now());
    const auto seconds = system_clock::to_time_t(system);
    std::tm local{};
#ifdef _WIN32
    if (localtime_s(&local, &seconds) != 0)
        return "unknown";
#else
    if (!localtime_r(&seconds, &local))
        return "unknown";
#endif
    std::array<char, 32> out{};
    return std::strftime(out.data(), out.size(), "%Y-%m-%d %H:%M", &local) ? out.data() : "unknown";
}
bool on_disk(const fs::path& path) {
    std::error_code error;
    return !path.empty() && fs::exists(path, error);
}
bool is_folder(const fs::path& path) {
    std::error_code error;
    return !path.empty() && fs::is_directory(path, error);
}

// --- Windows executables ------------------------------------------------

struct Bytes {
    std::string_view data;
    [[nodiscard]] std::optional<std::uint32_t> u16(std::size_t at) const {
        if (at > data.size() || data.size() - at < 2)
            return std::nullopt;
        const auto b = [&](std::size_t i) { return static_cast<unsigned char>(data[at + i]); };
        return static_cast<std::uint32_t>(b(0) | (b(1) << 8));
    }
    [[nodiscard]] std::optional<std::uint32_t> u32(std::size_t at) const {
        if (at > data.size() || data.size() - at < 4)
            return std::nullopt;
        const auto b = [&](std::size_t i) {
            return static_cast<std::uint32_t>(static_cast<unsigned char>(data[at + i]));
        };
        return b(0) | (b(1) << 8) | (b(2) << 16) | (b(3) << 24);
    }
};

// Where the PE header starts, after "PE\0\0", or nothing.
std::optional<std::size_t> pe_header(Bytes file) {
    if (file.data.size() < 64 || file.data.substr(0, 2) != "MZ")
        return std::nullopt;
    const auto at = file.u32(0x3c);
    if (!at || *at > file.data.size() || file.data.size() - *at < 24 ||
        file.data.substr(*at, 4) != std::string_view("PE\0\0", 4))
        return std::nullopt;
    return *at + 4;
}

// The file offset of a relative virtual address, through the section table.
std::optional<std::size_t> file_offset(Bytes file, std::size_t header, std::uint32_t rva) {
    const auto sections = file.u16(header + 2);
    const auto optional_size = file.u16(header + 16);
    if (!sections || !optional_size)
        return std::nullopt;
    const std::size_t table = header + 20 + *optional_size;
    for (std::uint32_t i = 0; i < *sections; ++i) {
        const std::size_t entry = table + std::size_t{i} * 40;
        const auto virtual_size = file.u32(entry + 8);
        const auto address = file.u32(entry + 12);
        const auto raw_size = file.u32(entry + 16);
        const auto raw = file.u32(entry + 20);
        if (!virtual_size || !address || !raw_size || !raw)
            return std::nullopt;
        const auto extent = std::max(*virtual_size, *raw_size);
        if (rva >= *address && rva - *address < extent) {
            // In 64 bits, so that a 32-bit build cannot wrap around.
            const std::uint64_t offset = std::uint64_t{*raw} + (rva - *address);
            return offset < file.data.size() ? std::optional(static_cast<std::size_t>(offset))
                                             : std::nullopt;
        }
    }
    return std::nullopt;
}

const char* machine_words(Machine machine) {
    switch (machine) {
    case Machine::x86:
        return "32-bit x86";
    case Machine::x64:
        return "64-bit x86 (x64)";
    case Machine::arm64:
        return "64-bit Arm";
    case Machine::arm64ec:
        return "64-bit Arm (Arm64EC)";
    case Machine::other:
        return "a processor Convolver does not support";
    case Machine::not_windows:
        break;
    }
    return "not a Windows program file";
}

// The VST3 bundle folder for each kind of binary, and the hosts that use it.
struct Architecture {
    std::string_view folder; // Contents\<folder>\<bundle name>
    Machine machine;
    std::string_view hosts; // "64-bit hosts"
};
constexpr std::array architectures{
    Architecture{"x86_64-win", Machine::x64, "64-bit hosts"},
    Architecture{"x86-win", Machine::x86, "32-bit hosts"},
    Architecture{"arm64-win", Machine::arm64, "Arm hosts"},
    // Arm64EC images say x64 in their header.
    Architecture{"arm64ec-win", Machine::x64, "Arm64EC hosts"},
    Architecture{"arm64x-win", Machine::arm64, "Arm hosts"},
};
const Architecture* architecture_of(std::string_view folder) {
    for (const auto& a : architectures)
        if (lowered(folder) == a.folder)
            return &a;
    return nullptr;
}

// --- Facts ----------------------------------------------------------------

enum class Identity { convolver, other, unknown };

struct Binary {
    fs::path path;
    const Architecture* architecture = nullptr; // From its folder (or, alone, its machine).
    bool named_as_bundle = true;                // Hosts load only Contents\<arch>\<bundle name>.
    std::optional<std::string> bytes;           // Nothing when unreadable.
    Machine machine = Machine::not_windows;
    std::optional<std::string> version;
    std::vector<std::string> imports;
    std::uintmax_t size = 0;
    std::string modified = "unknown";
};

struct Copy {
    fs::path path;
    fs::path real;       // Where it is, links followed.
    bool linked = false; // It, or a folder between it and the folder scanned, is a link.
    bool single_file = false;
    Identity identity = Identity::unknown;
    bool has_moduleinfo = false;
    std::optional<std::string> version; // moduleinfo.json's
    std::vector<Binary> binaries;
    std::vector<std::string> empty_folders; // Contents\<arch> folders with no binary.
};

struct Folder {
    fs::path path;
    std::string label;
    bool hosts_64 = false; // Scanned by 64-bit hosts.
    bool hosts_32 = false;
    std::vector<Copy> copies;
    bool present = false;
};
Folder folder_to_scan(fs::path path, std::string label, bool hosts_64, bool hosts_32) {
    Folder folder;
    folder.path = std::move(path);
    folder.label = std::move(label);
    folder.hosts_64 = hosts_64;
    folder.hosts_32 = hosts_32;
    return folder;
}

Binary inspect_binary(const fs::path& path) {
    Binary binary;
    binary.path = path;
    std::error_code error;
    binary.size = fs::file_size(path, error);
    if (error)
        binary.size = 0;
    if (const auto when = fs::last_write_time(path, error); !error)
        binary.modified = local_time(when);
    // Convolver's binaries are a few megabytes; refuse anything absurd.
    binary.bytes = read_file(path, 512ULL * 1024 * 1024);
    if (binary.bytes) {
        binary.machine = machine_in(*binary.bytes);
        binary.imports = imports_in(*binary.bytes);
        binary.version = version_in(*binary.bytes);
        binary.bytes->clear();
        binary.bytes->shrink_to_fit();
    }
    return binary;
}

std::optional<std::string> moduleinfo_version(const std::string& info) {
    // JSON5, so read only the field needed: the module's own "Version", which
    // comes before the classes' (as host_doctor.py reads it).
    const auto key = info.find("\"Version\"");
    if (key == std::string::npos)
        return std::nullopt;
    auto at = info.find_first_not_of(" \t\r\n", key + 9);
    if (at == std::string::npos || info[at] != ':')
        return std::nullopt;
    at = info.find_first_not_of(" \t\r\n", at + 1);
    if (at == std::string::npos || info[at] != '"')
        return std::nullopt;
    const auto end = info.find('"', at + 1);
    if (end == std::string::npos)
        return std::nullopt;
    return info.substr(at + 1, end - at - 1);
}

// A bundle or single file named *.vst3 that is, or may be, Convolver's;
// nothing for another product's plug-in.
std::optional<Copy> inspect_copy(const fs::path& path, const fs::path& root,
                                 const std::string& class_id) {
    Copy copy;
    copy.path = path;
    std::error_code error;
    copy.real = fs::canonical(path, error);
    if (error)
        copy.real = path;
    // A link inside the folder scanned leads somewhere else. Both sides are
    // canonical, so a short (8.3) name in the folder's path is no link.
    const auto canonical_root = fs::canonical(root, error);
    copy.linked = !error && !same_path(copy.real, canonical_root / path.lexically_relative(root));
    const bool named = contains_ignoring_case(path_text(path.filename()), "convolver");
    if (!is_folder(path)) {
        copy.single_file = true;
        auto binary = inspect_binary(path);
        copy.version = binary.version;
        copy.identity = binary.version ? Identity::convolver : Identity::unknown;
        if (!binary.version && !named)
            return std::nullopt;
        for (const auto& a : architectures)
            if (a.machine == binary.machine) {
                binary.architecture = &a;
                break;
            }
        copy.binaries.push_back(std::move(binary));
        return copy;
    }
    if (const auto info = read_file(path / "Contents" / "Resources" / "moduleinfo.json", 1 << 20)) {
        copy.has_moduleinfo = true;
        copy.identity =
            contains_ignoring_case(*info, class_id) ? Identity::convolver : Identity::other;
        copy.version = moduleinfo_version(*info);
    }
    if (copy.identity != Identity::convolver && !named)
        return std::nullopt;
    const auto contents = path / "Contents";
    std::vector<fs::path> folders;
    for (fs::directory_iterator it(contents, error), end; !error && it != end; it.increment(error))
        if (it->is_directory(error) && architecture_of(path_text(it->path().filename())))
            folders.push_back(it->path());
    std::ranges::sort(folders);
    for (const auto& folder : folders) {
        const auto* architecture = architecture_of(path_text(folder.filename()));
        std::vector<fs::path> files;
        for (fs::directory_iterator it(folder, error), end; !error && it != end;
             it.increment(error))
            if (it->is_regular_file(error) && lowered(path_text(it->path().extension())) == ".vst3")
                files.push_back(it->path());
        std::ranges::sort(files);
        if (files.empty())
            copy.empty_folders.push_back(std::string(architecture->folder));
        for (const auto& file : files) {
            auto binary = inspect_binary(file);
            binary.architecture = architecture;
            binary.named_as_bundle =
                lowered(path_text(file.filename())) == lowered(path_text(path.filename()));
            copy.binaries.push_back(std::move(binary));
        }
    }
    // Without moduleinfo.json (an interrupted removal deletes it first), the
    // version written inside a binary still says it is Convolver's.
    if (copy.identity == Identity::unknown &&
        std::ranges::any_of(copy.binaries, [](const Binary& b) { return b.version.has_value(); }))
        copy.identity = Identity::convolver;
    return copy;
}

void scan(Folder& folder, const std::string& class_id) {
    folder.present = is_folder(folder.path);
    if (!folder.present)
        return;
    // VST3 allows subfolders; hosts look a few levels down.
    std::error_code error;
    // Hosts follow a linked vendor folder too; the depth bound stops a loop.
    fs::recursive_directory_iterator it(folder.path,
                                        fs::directory_options::skip_permission_denied |
                                            fs::directory_options::follow_directory_symlink,
                                        error);
    std::vector<fs::path> found;
    for (const fs::recursive_directory_iterator end; !error && it != end; it.increment(error)) {
        const auto& entry = *it;
        if (lowered(path_text(entry.path().extension())) == ".vst3") {
            found.push_back(entry.path());
            it.disable_recursion_pending();
        } else if (it.depth() >= 3)
            it.disable_recursion_pending();
    }
    std::ranges::sort(found);
    for (const auto& path : found)
        if (auto copy = inspect_copy(path, folder.path, class_id))
            folder.copies.push_back(std::move(*copy));
}

struct Installation {
    View view = View::bits64;
    std::string bits; // "64-bit"
    std::optional<std::string> folder, name, version, uninstaller;
    [[nodiscard]] bool listed() const {
        return name || version || uninstaller;
    }
};

// The program an uninstall entry's command runs: the quoted part, or the
// whole command.
fs::path command_program(std::string_view command) {
    if (!command.empty() && command.front() == '"') {
        const auto end = command.find('"', 1);
        return detail::utf8_path(command.substr(1, end == std::string_view::npos ? end : end - 1));
    }
    return detail::utf8_path(command);
}

struct Session {
    std::string time, version, format, program, process, architecture, loaded_from;
};

// "2026-12-24 10:00:01 Convolver 1.4.72 VST3 in vsthost (process 12): Session: ..."
std::optional<Session> parse_session(std::string_view line) {
    constexpr std::string_view marker = " Convolver ";
    if (line.size() < 19 || line.substr(19, marker.size()) != marker)
        return std::nullopt;
    Session session;
    session.time = std::string(line.substr(0, 19));
    auto rest = line.substr(19 + marker.size());
    const auto space = rest.find(' ');
    if (space == std::string_view::npos)
        return std::nullopt;
    session.version = std::string(rest.substr(0, space));
    rest.remove_prefix(space + 1);
    const auto process = rest.find(" (process ");
    if (process == std::string_view::npos)
        return std::nullopt;
    const auto who = rest.substr(0, process);
    if (const auto in = who.find(" in "); in != std::string_view::npos) {
        session.format = std::string(who.substr(0, in));
        session.program = std::string(who.substr(in + 4));
    } else
        session.format = std::string(who);
    rest.remove_prefix(process + 10);
    const auto close = rest.find("): ");
    if (close == std::string_view::npos)
        return std::nullopt;
    session.process = std::string(rest.substr(0, close));
    const auto message = rest.substr(close + 3);
    constexpr std::string_view start = "Session: Convolver ";
    if (message.substr(0, start.size()) != start)
        return std::nullopt;
    // DIAG-50: "Session: Convolver V (64-bit x86), ..., loaded from PATH."
    auto after = message.substr(start.size());
    if (const auto open = after.find(" ("); open != std::string_view::npos &&
                                            open == after.find_first_of(" ,") &&
                                            after.find("), ") != std::string_view::npos) {
        const auto end = after.find(')', open);
        session.architecture = std::string(after.substr(open + 2, end - open - 2));
    }
    constexpr std::string_view from = ", loaded from ";
    if (const auto at = message.rfind(from); at != std::string_view::npos) {
        auto path = message.substr(at + from.size());
        if (!path.empty() && path.back() == '.')
            path.remove_suffix(1);
        session.loaded_from = std::string(path);
    }
    return session;
}

bool bridged(const Session& session) {
    return contains_ignoring_case(session.program, "bridge");
}

// --- The report -----------------------------------------------------------

class Writer {
  public:
    explicit Writer(const Places& places) : places_(places) {}
    void line(std::string_view text = {}) {
        body_ += without_private(std::string(text), places_.private_prefixes) + "\n";
    }
    [[nodiscard]] std::string shown(const fs::path& path) const {
        return without_private(path_text(path), places_.private_prefixes);
    }
    void problem(const std::string& text) {
        problems_.push_back(without_private(text, places_.private_prefixes));
    }
    void note(const std::string& text) {
        notes_.push_back(without_private(text, places_.private_prefixes));
    }
    [[nodiscard]] Report finish(std::string_view heading) const {
        std::string out(heading);
        if (problems_.empty())
            out += "Nothing needs attention.\n";
        else {
            out += plural(problems_.size(), "thing needs", "things need") + " attention:\n";
            for (const auto& p : problems_)
                out += "- " + p + "\n";
        }
        if (!notes_.empty()) {
            out += "\nNotes:\n";
            for (const auto& n : notes_)
                out += "- " + n + "\n";
        }
        return {out + "\n" + body_, static_cast<int>(problems_.size())};
    }

  private:
    const Places& places_;
    std::string body_;
    std::vector<std::string> problems_, notes_;
};

std::string runtime_advice(std::string_view library, Machine machine) {
    const auto name = lowered(library);
    for (const char* runtime : {"vcruntime", "msvcp", "concrt", "vccorlib", "vcomp"})
        if (name.starts_with(runtime))
            return std::string(" Install the Microsoft Visual C++ Redistributable (") +
                   (machine == Machine::x86 ? "vc_redist.x86.exe" : "vc_redist.x64.exe") +
                   "), linked from Convolver's installation guide.";
    return " Reinstall Convolver.";
}

void describe_computer(Writer& w, const Computer& computer, const Registry& registry) {
    w.line("Computer");
    w.line("  Windows: " + (computer.windows.empty() ? std::string("unknown") : computer.windows));
    w.line("  Processor: " +
           (computer.processor.empty() ? std::string("unknown") : computer.processor));
    w.line("  This report: made by the " + computer.doctor + " Convolver Doctor");
    const auto runtime = [&](View view, std::string_view key, std::string_view bits) {
        const std::string path =
            "SOFTWARE\\Microsoft\\VisualStudio\\14.0\\VC\\Runtimes\\" + std::string(key);
        const auto installed = registry.value(view, path, "Installed");
        const auto version = registry.value(view, path, "Version");
        w.line("  Visual C++ runtime for " + std::string(bits) + " programs: " +
               (installed == "1" ? (version ? *version : std::string("installed")) +
                                       " (Windows' record of the Redistributable)"
                                 : std::string("no Redistributable recorded")));
    };
    if (computer.windows_64)
        runtime(View::bits64, "x64", "64-bit");
    runtime(View::bits32, "x86", "32-bit");
    w.line();
}

std::vector<Installation> read_installations(const Computer& computer, const Registry& registry) {
    std::vector<Installation> found;
    for (const auto view : {View::bits64, View::bits32}) {
        if (view == View::bits64 && !computer.windows_64)
            continue;
        Installation i;
        i.view = view;
        i.bits = view == View::bits64 ? "64-bit" : "32-bit";
        constexpr std::string_view entry =
            "Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Convolver";
        i.folder = registry.value(view, "Software\\Convolver", "InstallDir");
        i.name = registry.value(view, entry, "DisplayName");
        i.version = registry.value(view, entry, "DisplayVersion");
        i.uninstaller = registry.value(view, entry, "UninstallString");
        found.push_back(std::move(i));
    }
    return found;
}

void describe_installations(Writer& w, const std::vector<Installation>& installations,
                            bool windows_64) {
    w.line("Installed apps, or Apps & features on Windows 10 (the entries Convolver's "
           "installers write)");
    for (const auto& i : installations) {
        const std::string label = windows_64 ? "  " + i.bits + " entry: " : "  Entry: ";
        if (!i.listed() && !i.folder) {
            w.line(label + "none");
            continue;
        }
        w.line(label + i.name.value_or("(no name)") + " " + i.version.value_or("(no version)"));
        if (i.folder)
            w.line("    Folder: " + *i.folder +
                   (is_folder(detail::utf8_path(*i.folder)) ? "" : " (missing)"));
        if (i.uninstaller)
            w.line("    Uninstaller: " + *i.uninstaller +
                   (on_disk(command_program(*i.uninstaller)) ? "" : " (missing)"));
    }
    w.line();
}

void describe_binary(Writer& w, const Copy& copy, const Binary& b) {
    const auto name = copy.single_file ? std::string("The file")
                                       : path_text(b.path.lexically_relative(copy.path));
    if (!b.bytes) {
        w.line("      " + name + ": cannot be read");
        return;
    }
    w.line("      " + name + ": " + machine_words(b.machine) + ", " +
           (b.version ? "Convolver " + *b.version + " inside" : std::string("no version inside")) +
           ", " + std::to_string(b.size) + " bytes, changed " + b.modified);
}

// The libraries a binary needs that are files: API sets are names Windows
// resolves itself.
std::vector<std::string> library_files(const Binary& b) {
    std::vector<std::string> files;
    for (const auto& library : b.imports)
        if (!starts_with_ignoring_case(library, "api-ms-") &&
            !starts_with_ignoring_case(library, "ext-ms-"))
            files.push_back(library);
    return files;
}

// Where Windows' libraries are for this binary's kind of program.
const fs::path& system_for(const Binary& b, const Places& places) {
    return b.machine == Machine::x86 ? places.system_32 : places.system_64;
}

// The libraries a binary needs that its kind of program cannot find.
std::vector<std::string> missing_libraries(const Binary& b, const Places& places) {
    std::vector<std::string> missing;
    const auto& system = system_for(b, places);
    if (system.empty())
        return missing;
    for (const auto& library : library_files(b)) {
        const auto file = detail::utf8_path(library);
        if (!on_disk(system / file) && !on_disk(b.path.parent_path() / file))
            missing.push_back(library);
    }
    return missing;
}

std::string version_or_unknown(const std::optional<std::string>& version) {
    return version ? *version : std::string("of unknown version");
}

void describe_copies(Writer& w, std::vector<Folder>& folders, const Places& places) {
    w.line("Plug-ins in the folders hosts scan");
    for (auto& folder : folders) {
        w.line("  " + folder.label + ":");
        if (!folder.present) {
            w.line("    " + w.shown(folder.path) + " (no such folder)");
            continue;
        }
        if (folder.copies.empty()) {
            w.line("    " + w.shown(folder.path) + ": no Convolver plug-in");
            continue;
        }
        for (const auto& copy : folder.copies) {
            w.line("    " + w.shown(copy.path));
            if (copy.linked)
                w.line("      reached through a link: it is " + w.shown(copy.real));
            if (copy.identity == Identity::other) {
                w.line("      another product's plug-in (its moduleinfo.json names another class)");
                continue;
            }
            if (copy.identity == Identity::unknown) {
                w.line("      named Convolver, but nothing in it says it is Convolver's: not "
                       "counted");
                continue;
            }
            if (!copy.single_file)
                w.line("      moduleinfo.json: " + (!copy.has_moduleinfo
                                                        ? std::string("missing or unreadable")
                                                    : copy.version ? "Convolver " + *copy.version
                                                                   : std::string("no version")));
            for (const auto& b : copy.binaries) {
                describe_binary(w, copy, b);
                const auto missing = missing_libraries(b, places);
                const auto needed = library_files(b).size();
                if (needed && !system_for(b, places).empty())
                    w.line("        Libraries it needs: " +
                           (missing.empty() ? "all " + std::to_string(needed) + " found"
                                            : std::to_string(missing.size()) + " of " +
                                                  std::to_string(needed) + " missing"));
            }
            for (const auto& empty : copy.empty_folders)
                w.line("      Contents\\" + empty + ": no plug-in file");
            if (copy.binaries.empty() && copy.empty_folders.empty() && !copy.single_file)
                w.line("      no plug-in file for any kind of host");
        }
    }
    w.line();
}

// Problems with each copy on its own: what stops a host loading it.
void check_copies(Writer& w, const std::vector<Folder>& folders, const Places& places) {
    for (const auto& folder : folders)
        for (const auto& copy : folder.copies) {
            const auto where = w.shown(copy.path);
            if (copy.identity == Identity::other) {
                w.note(where + " is another product's plug-in named like Convolver; it is not "
                               "counted.");
                continue;
            }
            if (copy.identity == Identity::unknown) {
                w.note(where + " is named Convolver, but neither a moduleinfo.json nor a plug-in "
                               "file in it says it is Convolver's, so it is not counted. It may "
                               "be another product's, or what an interrupted removal left.");
                continue;
            }
            if (!copy.single_file && !copy.has_moduleinfo)
                w.problem(where + " has no readable moduleinfo.json, which Convolver's installers "
                                  "always write: an interrupted installation or removal leaves a "
                                  "copy like this, and an installer may refuse to replace it. "
                                  "Move it out of the folder, then reinstall Convolver.");
            else if (!copy.single_file && !copy.version)
                w.problem(where + ": its moduleinfo.json gives no version. Reinstall Convolver.");
            if (copy.binaries.empty() && !copy.single_file)
                w.problem(where + " holds no plug-in file, so no host can load it. Delete it, "
                                  "or reinstall Convolver.");
            for (const auto& empty : copy.empty_folders)
                w.problem(where + ": its Contents\\" + empty +
                          " folder is empty, so hosts cannot load it. Reinstall Convolver.");
            for (const auto& b : copy.binaries) {
                const auto file = w.shown(b.path);
                if (!b.bytes) {
                    w.problem(file + " cannot be read, so hosts cannot load it. Reinstall "
                                     "Convolver.");
                    continue;
                }
                if (b.machine == Machine::not_windows) {
                    w.problem(file + " is not a Windows program file, so hosts cannot load "
                                     "it. Reinstall Convolver.");
                    continue;
                }
                if (b.architecture && b.architecture->machine != b.machine)
                    w.problem(file + " is a " + machine_words(b.machine) +
                              " binary, but it is in the folder for " +
                              std::string(b.architecture->hosts) +
                              ", which cannot load it. Reinstall Convolver.");
                if (!b.named_as_bundle)
                    w.problem(file + " is not named after its bundle (" +
                              path_text(copy.path.filename()) +
                              "), so hosts do not load it. Keep the bundle's name and the file's "
                              "name the same, or reinstall Convolver.");
                if (b.version && copy.version && *b.version != *copy.version)
                    w.problem(where + " mixes versions: its moduleinfo.json says " + *copy.version +
                              ", but " + path_text(b.path.lexically_relative(copy.path)) + " is " +
                              *b.version +
                              ". An upgrade or removal did not finish. Reinstall Convolver.");
                for (const auto& library : missing_libraries(b, places))
                    w.problem(file + " needs " + library + ", which " +
                              (b.machine == Machine::x86 ? "32-bit" : "64-bit") +
                              " programs cannot find on this computer, so hosts cannot load "
                              "it." +
                              runtime_advice(library, b.machine));
            }
            // In a folder only one kind of host scans, a copy needs a build
            // that kind loads: an x64 bundle in the folder for 32-bit hosts
            // is loaded by no host.
            if (folder.hosts_64 != folder.hosts_32) {
                const auto usable = [](const Binary& b) {
                    return b.architecture && b.architecture->machine == b.machine &&
                           b.named_as_bundle;
                };
                const auto here = [&](const Binary& b) {
                    return usable(b) && (b.machine == Machine::x86) == folder.hosts_32;
                };
                if (std::ranges::any_of(copy.binaries, usable) &&
                    std::ranges::none_of(copy.binaries, here))
                    w.problem(where + " holds no plug-in file for " +
                              (folder.hosts_64 ? "64-bit" : "32-bit") +
                              " hosts, the only ones that scan this folder, so no host loads it. "
                              "Move it to the VST3 folder for the hosts its build suits, or "
                              "reinstall Convolver.");
            }
        }
}

struct Loadable {
    const Folder* folder;
    const Copy* copy;
    const Binary* binary;
};

// The copies one kind of host can load, in the order hosts look.
std::vector<Loadable> loadable(const std::vector<Folder>& folders, Machine machine, bool hosts_64) {
    std::vector<Loadable> found;
    for (const auto& folder : folders) {
        if (hosts_64 ? !folder.hosts_64 : !folder.hosts_32)
            continue;
        for (const auto& copy : folder.copies) {
            if (copy.identity != Identity::convolver)
                continue;
            for (const auto& b : copy.binaries)
                if (b.architecture && b.architecture->machine == machine && b.machine == machine &&
                    b.named_as_bundle) {
                    found.push_back({&folder, &copy, &b});
                    break;
                }
        }
    }
    // A link to a copy already listed is the same copy.
    std::vector<Loadable> unique;
    for (const auto& l : found)
        if (std::ranges::none_of(
                unique, [&](const Loadable& u) { return same_path(u.copy->real, l.copy->real); }))
            unique.push_back(l);
    return unique;
}

void describe_hosts(Writer& w, const std::vector<Folder>& folders, const Computer& computer) {
    w.line("Which copy each kind of host finds");
    struct Kind {
        Machine machine;
        bool hosts_64;
        std::string_view name;
    };
    std::vector<Kind> kinds;
    if (computer.windows_64)
        kinds.push_back({Machine::x64, true, "64-bit hosts"});
    kinds.push_back({Machine::x86, false, "32-bit hosts"});
    for (const auto& kind : kinds) {
        const auto found = loadable(folders, kind.machine, kind.hosts_64);
        if (found.empty()) {
            w.line("  " + std::string(kind.name) + ": none");
            continue;
        }
        w.line("  " + std::string(kind.name) + ": " + w.shown(found.front().copy->path) + " (" +
               version_or_unknown(found.front().copy->version) + ")");
        for (std::size_t i = 1; i < found.size(); ++i)
            w.line("    and also " + w.shown(found[i].copy->path) + " (" +
                   version_or_unknown(found[i].copy->version) + ")");
        if (found.size() > 1) {
            std::string list;
            for (const auto& l : found)
                list +=
                    "\n    " + version_or_unknown(l.copy->version) + "  " + w.shown(l.copy->path);
            w.problem(std::string(kind.name) + " can find " + std::to_string(found.size()) +
                      " copies of Convolver, and may load any of them; most load the one in "
                      "your account's folder, which they scan first:" +
                      list +
                      "\n  Keep one, usually the one the installer put in the shared folder, and "
                      "remove the others yourself (Convolver Doctor changes nothing).");
        }
    }
    if (computer.processor.find("Arm") != std::string::npos)
        w.line("  Arm hosts: none (Convolver has no Arm build; x64 hosts run it through "
               "Windows' emulation)");
    w.line("  (Hosts with plug-in folders of their own may also find copies there; this report "
           "checks only the standard VST3 folders.)");
    w.line();
}

const Folder* common_folder(const std::vector<Folder>& folders, View view) {
    for (const auto& f : folders)
        if (f.hosts_64 != f.hosts_32 && f.hosts_64 == (view == View::bits64))
            return &f;
    return nullptr;
}

// The installers' entries against the files: each architecture's installer
// puts Convolver.vst3 in its own Common Files folder and its own entry in
// its own registry view.
void check_installations(Writer& w, const std::vector<Installation>& installations,
                         const std::vector<Folder>& folders, bool windows_64) {
    std::map<std::string, std::string> uninstallers; // lowered program -> entry
    for (const auto& i : installations) {
        const auto machine = i.view == View::bits64 ? Machine::x64 : Machine::x86;
        const auto* common = common_folder(folders, i.view);
        const std::string hosts = windows_64 ? i.bits + " hosts" : "hosts";
        const auto suits = [&](const Copy& copy) {
            return copy.identity == Identity::convolver &&
                   std::ranges::any_of(copy.binaries, [&](const Binary& b) {
                       return b.architecture && b.architecture->machine == machine;
                   });
        };
        // The bundle the installer puts there, not a copy in a folder below
        // it (DIAG-52): describe_hosts() reports those.
        const Copy* installed = nullptr;
        if (common)
            for (const auto& copy : common->copies)
                if (suits(copy) && same_path(copy.path, common->path / "Convolver.vst3"))
                    installed = &copy;
        const std::string entry = (windows_64 ? "The " + i.bits + " entry in Installed apps, "
                                              : std::string("The entry in Installed apps, ")) +
                                  i.name.value_or("Convolver") + " " +
                                  i.version.value_or("(no version)") + ",";
        if (!i.listed()) {
            if (common)
                for (const auto& copy : common->copies)
                    if (suits(copy) && lowered(path_text(copy.path.filename())) == "convolver.vst3")
                        w.note(w.shown(copy.path) + " (" + version_or_unknown(copy.version) +
                               ") has no entry in Installed apps: it was copied by hand, or its "
                               "entry was removed. Installed apps cannot remove it; delete it "
                               "yourself if you no longer need it.");
            continue;
        }
        if (windows_64 && i.name) {
            const bool says_32 = i.name->find("32-bit") != std::string::npos;
            if (says_32 != (i.view == View::bits32))
                w.problem(entry + " names the other architecture's package. Uninstall it from "
                                  "Installed apps, then install the package you need.");
        }
        if (!i.uninstaller)
            w.problem(entry +
                      " has no uninstaller command, so it cannot be removed from "
                      "there. Run the installer for " +
                      hosts + " again: it replaces the entry.");
        else {
            const auto program = command_program(*i.uninstaller);
            if (!on_disk(program))
                w.problem(entry + " runs " + w.shown(program) +
                          ", which is missing, so it cannot be removed from there. Run the "
                          "installer for " +
                          hosts + " again: it replaces the entry.");
            if (i.folder && !same_path(program.parent_path(), detail::utf8_path(*i.folder)))
                w.problem(entry + " runs " + w.shown(program) +
                          ", which is not in its "
                          "installation folder " +
                          *i.folder +
                          ", so removing it would run another installation's uninstaller. "
                          "Run the installer for " +
                          hosts + " again: it replaces the entry.");
            const auto key = lowered(path_text(program.lexically_normal()));
            if (const auto other = uninstallers.find(key); other != uninstallers.end())
                w.problem("Both entries in Installed apps run the same uninstaller, " +
                          w.shown(program) +
                          ", so removing one would remove the other's files. Run each "
                          "architecture's installer again.");
            uninstallers.emplace(key, i.bits);
        }
        if (!installed)
            w.problem(entry + " but there is no " + (windows_64 ? i.bits + " " : std::string()) +
                      "plug-in in " +
                      (common ? w.shown(common->path / "Convolver.vst3")
                              : std::string("the shared VST3 folder")) +
                      ". Run its installer again.");
        else if (i.version && installed->version && *i.version != *installed->version)
            w.problem(entry + " but the plug-in in " + w.shown(installed->path) + " is " +
                      *installed->version +
                      ": an upgrade or removal did not finish. Run the newest installer for " +
                      hosts + " again.");
    }
}

void describe_older_copies(Writer& w, const Places& places, const std::string& class_id) {
    if (!is_folder(places.older_copies))
        return;
    std::vector<fs::path> found;
    std::error_code error;
    for (fs::directory_iterator it(places.older_copies, error), end; !error && it != end;
         it.increment(error))
        if (lowered(path_text(it->path().extension())) == ".vst3")
            found.push_back(it->path());
    std::ranges::sort(found);
    if (found.empty())
        return;
    w.line("Older copies the installers moved out of the hosts' way (hosts do not look here)");
    for (const auto& path : found) {
        const auto copy = inspect_copy(path, places.older_copies, class_id);
        w.line("  " + w.shown(path) +
               (copy && copy->version ? " (" + *copy->version + ")" : std::string()));
    }
    w.note(plural(found.size(), "older copy is", "older copies are") + " kept in " +
           w.shown(places.older_copies) + ", where hosts do not look. Delete " +
           (found.size() == 1 ? "it" : "them") + " once you no longer need " +
           (found.size() == 1 ? "it." : "them."));
    w.line();
}

void describe_log(Writer& w, const Places& places, const std::vector<Folder>& folders) {
    if (places.log.empty())
        return;
    std::string text;
    auto old_log = places.log;
    old_log += ".old";
    const bool have_old = on_disk(old_log);
    if (have_old)
        if (const auto old = read_tail(old_log, 128 * 1024))
            text = *old;
    const auto current = read_tail(places.log, 256 * 1024);
    if (current)
        text += *current;
    if (!current && !have_old) {
        w.line("Convolver log (" + w.shown(places.log) + ")");
        w.line(on_disk(places.log) ? "  It cannot be read." : "  There is none yet.");
        w.line();
        if (on_disk(places.log))
            w.note("The Convolver log, " + w.shown(places.log) + ", cannot be read.");
        return;
    }
    std::vector<std::string_view> lines;
    for (std::size_t begin = 0; begin < text.size();) {
        auto end = text.find('\n', begin);
        if (end == std::string::npos)
            end = text.size();
        auto line = std::string_view(text).substr(begin, end - begin);
        if (!line.empty() && line.back() == '\r')
            line.remove_suffix(1);
        if (!line.empty())
            lines.push_back(line);
        begin = end + 1;
    }
    std::vector<Session> sessions;
    for (const auto line : lines)
        if (auto s = parse_session(line))
            sessions.push_back(std::move(*s));
    w.line("Recent sessions in the Convolver log (" + w.shown(places.log) + "), newest first");
    if (sessions.empty())
        w.line("  none");
    constexpr std::size_t shown_sessions = 10;
    const auto first = sessions.size() > shown_sessions ? sessions.size() - shown_sessions : 0;
    for (auto i = sessions.size(); i-- > first;) {
        const auto& s = sessions[i];
        w.line("  " + s.time + "  " + (s.program.empty() ? std::string("a host") : s.program) +
               ", process " + s.process + ": Convolver " + s.version + " " + s.format +
               (s.architecture.empty() ? "" : ", " + s.architecture) +
               (bridged(s) ? ", run by the host's bridge program" : ""));
        if (!s.loaded_from.empty())
            w.line("      loaded from " + s.loaded_from);
    }
    if (!sessions.empty() && sessions.back().architecture.empty())
        w.line("  (Older Convolver versions do not log which build or file a host loaded.)");
    // The newest session through a bridge, and the newest that loaded a file
    // no longer there.
    if (const auto it = std::ranges::find_if(sessions.rbegin(), sessions.rend(), bridged);
        it != sessions.rend())
        w.note(it->program + " ran Convolver " + it->version +
               (it->architecture.empty() ? "" : " (" + it->architecture + ")") + " at " + it->time +
               ". A host's bridge program runs a plug-in in a separate process, often one "
               "built for the other architecture (32-bit in a 64-bit host, or the reverse), so "
               "the host may not be using the copy you expect. To use the host's own "
               "architecture, choose that copy in its plug-in list.");
    if (!sessions.empty() && !sessions.back().loaded_from.empty()) {
        // As text: the log may hold bytes that are not UTF-8, which no path can.
        const auto file = lowered(sessions.back().loaded_from);
        const bool installed_now = std::ranges::any_of(folders, [&](const Folder& f) {
            return std::ranges::any_of(f.copies, [&](const Copy& c) {
                return std::ranges::any_of(c.binaries, [&](const Binary& b) {
                    return lowered(path_text(b.path)) == file;
                });
            });
        });
        if (!installed_now)
            w.note("The newest session loaded Convolver from " + sessions.back().loaded_from +
                   ", which is not in the standard VST3 folders this report checks: the copy "
                   "has moved or gone, or the host has a plug-in folder of its own.");
    }
    w.line();
    constexpr std::size_t last_lines = 20;
    w.line("Last lines of the Convolver log");
    const auto from = lines.size() > last_lines ? lines.size() - last_lines : 0;
    for (auto i = from; i < lines.size(); ++i)
        w.line("  " + std::string(lines[i]));
    w.line();
}

} // namespace

Machine machine_in(std::string_view file) {
    const Bytes bytes{file};
    const auto header = pe_header(bytes);
    if (!header)
        return Machine::not_windows;
    switch (bytes.u16(*header).value_or(0)) {
    case 0x014c:
        return Machine::x86;
    case 0x8664:
        return Machine::x64;
    case 0xaa64:
        return Machine::arm64;
    case 0xa641:
        return Machine::arm64ec;
    default:
        return Machine::other;
    }
}

std::vector<std::string> imports_in(std::string_view file) {
    std::vector<std::string> names;
    const Bytes bytes{file};
    const auto header = pe_header(bytes);
    if (!header)
        return names;
    const std::size_t optional = *header + 20;
    const auto magic = bytes.u16(optional);
    // PE32 or PE32+: where the data directories start.
    std::size_t directories = 0, count_at = 0;
    if (magic == 0x10bU) {
        count_at = optional + 92;
        directories = optional + 96;
    } else if (magic == 0x20bU) {
        count_at = optional + 108;
        directories = optional + 112;
    } else
        return names;
    const auto count = bytes.u32(count_at);
    if (!count || *count < 2)
        return names;
    const auto table = bytes.u32(directories + 8); // Entry 1: imports.
    if (!table || *table == 0)
        return names;
    auto at = file_offset(bytes, *header, *table);
    // A real import table has a few dozen entries; stop at a corrupt one.
    for (int entry = 0; at && entry < 4096; ++entry, *at += 20) {
        const auto name_rva = bytes.u32(*at + 12);
        const auto thunks = bytes.u32(*at + 16);
        if (!name_rva || !thunks || (*name_rva == 0 && *thunks == 0))
            break;
        const auto name_at = file_offset(bytes, *header, *name_rva);
        if (!name_at)
            break;
        const auto end = file.find('\0', *name_at);
        if (end == std::string_view::npos || end == *name_at || end - *name_at > 260)
            break;
        // A library's name is printable ASCII; anything else is damage.
        const auto name = file.substr(*name_at, end - *name_at);
        if (!std::ranges::all_of(name, [](char c) { return c > ' ' && c < 0x7f; }))
            break;
        names.emplace_back(name);
    }
    return names;
}

std::optional<std::string> version_in(std::string_view file) {
    constexpr std::string_view marker = "Session: Convolver ";
    for (auto at = file.find(marker); at != std::string_view::npos;
         at = file.find(marker, at + 1)) {
        const auto start = at + marker.size();
        auto end = start;
        while (end < file.size() && ((file[end] >= '0' && file[end] <= '9') || file[end] == '.'))
            ++end;
        const auto version = file.substr(start, end - start);
        if (well_formed_version(version))
            return std::string(version);
    }
    return std::nullopt;
}

std::string without_private(std::string text,
                            const std::vector<std::pair<std::string, std::string>>& prefixes) {
    auto ordered = prefixes;
    std::ranges::stable_sort(
        ordered, [](const auto& a, const auto& b) { return a.first.size() > b.first.size(); });
    for (const auto& [prefix, replacement] : ordered) {
        if (prefix.size() < 3)
            continue;
        // Windows takes / for \, so either spelling of a folder matches.
        const auto folded = [](std::string s) {
            std::ranges::replace(s, '/', '\\');
            return lowered(s);
        };
        const auto key = folded(prefix);
        std::string out;
        std::size_t from = 0;
        auto low = folded(text);
        for (auto at = low.find(key); at != std::string::npos; at = low.find(key, at + 1)) {
            const auto after = at + key.size();
            const bool boundary =
                after == text.size() ||
                std::string_view("\\/\"' ,;)\r\n").find(text[after]) != std::string_view::npos;
            if (!boundary || at < from)
                continue;
            out += text.substr(from, at - from) + replacement;
            from = after;
        }
        text = out + text.substr(from);
    }
    return text;
}

Report make_report(const Computer& computer, const Places& places, const Registry& registry,
                   std::string_view version, std::string_view now) {
    const auto class_id = processor_class_id();
    Writer w(places);
    std::vector<Folder> folders;
    folders.push_back(folder_to_scan(
        places.user_vst3,
        "Your account's VST3 folder, which hosts that follow the VST3 rules scan first", true,
        true));
    if (computer.windows_64) {
        folders.push_back(folder_to_scan(places.common_vst3_64,
                                         "Shared VST3 folder for 64-bit hosts", true, false));
        folders.push_back(folder_to_scan(places.common_vst3_32,
                                         "Shared VST3 folder for 32-bit hosts", false, true));
    } else
        folders.push_back(folder_to_scan(places.common_vst3_32, "Shared VST3 folder", false, true));
    for (auto& folder : folders)
        scan(folder, class_id);

    describe_computer(w, computer, registry);
    const auto installations = read_installations(computer, registry);
    describe_installations(w, installations, computer.windows_64);
    describe_copies(w, folders, places);
    describe_hosts(w, folders, computer);
    describe_older_copies(w, places, class_id);
    describe_log(w, places, folders);

    const bool any = std::ranges::any_of(folders, [](const Folder& f) {
        return std::ranges::any_of(f.copies,
                                   [](const Copy& c) { return c.identity == Identity::convolver; });
    });
    if (!any)
        w.problem("No Convolver plug-in is in the standard VST3 folders. Install Convolver: the "
                  "installation guide says which package your host needs.");
    check_copies(w, folders, places);
    check_installations(w, installations, folders, computer.windows_64);

    const std::string heading =
        "Convolver Doctor " + std::string(version) + ": report made " + std::string(now) +
        "\nRead-only: Convolver Doctor changed nothing on this computer. Your account's folders "
        "are shown as %USERPROFILE% and %LOCALAPPDATA%.\n\n";
    return w.finish(heading);
}

} // namespace convolver::doctor
