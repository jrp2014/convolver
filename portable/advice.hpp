// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "convolver/advice.hpp"
#include <algorithm>
#include <cerrno>
#include <exception>
#include <filesystem>
#include <initializer_list>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>
#ifdef _WIN32
#include <cstdio>
#else
#include <cstdlib>
#include <fcntl.h>
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <pwd.h>
#endif

// DIAG-2: every message a user can meet has the same parts (Advice, in
// convolver/advice.hpp; docs/archive/plans/2026-11-05-actionable-diagnostics.md):
// the problem in one sentence, then its cause, the fix and, where an
// environment, host or design limit is the reason, a note. DIAG-4: failure
// records (HostFailure::message, HostFilter::notice()) keep the parts.
// PLUG-39 step 5b: so do exceptions. An AdvisedError keeps its Advice typed
// beside its what() text, which is advice_text(): each part after the
// problem on its own line starting "Cause: ", "Fix: " or "Note: ", a part
// going on over more lines (an example .cfg, say) on lines that start with
// spaces. advice_of() reads the parts back without parsing the text; an
// exception that is not advised (the standard library's, a decoder's) is
// all problem. Internal to Convolver's tools and adapters.
namespace convolver::detail {

inline constexpr char mono_track_note[] =
    "GarageBand uses one channel on a mono track. In other hosts, check the track or routing "
    "settings for stereo input and output.";
using convolver::Advice;

inline constexpr std::string_view advice_labels[] = {"Cause: ", "Fix: ", "Note: "};

// ROBUST-14: whether the system refused to let this program look at a path
// (Unix modes give EACCES, macOS privacy and sandbox refusals EPERM).
inline bool access_refused(const std::error_code& error) {
    return error == std::errc::permission_denied || error == std::errc::operation_not_permitted;
}
// " (the system's words)" for a Cause, or nothing for no error. AU-22:
// the code itself, not only what Convolver made of it.
inline std::string system_reason(const std::error_code& error) {
    return error ? " (" + error.message() + ")" : std::string();
}
// Read immediately after the failing operation, before any cleanup or probe.
inline std::error_code file_error() noexcept {
    return {errno, std::generic_category()};
}
inline std::string system_detail(const std::error_code& error) {
    return error ? " (" + error.message() + ", error " + std::to_string(error.value()) + ")" : "";
}
// AU-22: what opening `path` for reading reports now, for the system's own
// reason after a read failed: no error when it opens. Non-blocking, so a
// named pipe is not waited on.
inline std::error_code open_error(const std::filesystem::path& path) {
#ifdef _WIN32
    std::FILE* file = nullptr;
    if (const auto error = _wfopen_s(&file, path.c_str(), L"rb"))
        return {error, std::generic_category()};
    std::fclose(file);
    return {};
#else
    const int descriptor = ::open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (descriptor < 0)
        return {errno, std::generic_category()};
    ::close(descriptor);
    return {};
#endif
}

inline constexpr std::string_view permissions_fix =
    "Give the program access to that folder (on macOS: System Settings, Privacy & Security, "
    "Files and Folders), or check the permissions of the file and of the folders that hold it.";
// AU-22: where a filter is out of reach of Apple's Audio Unit hosting process.
inline constexpr std::string_view music_folder_fix =
    "Copy the file into your Music folder, for example to Music/Convolver, then choose the "
    "copy. For a .cfg or a list, copy the folder that holds it with every sound file it "
    "names, keeping the folders inside it as they are.";

// AU-22: the folder of the user's home, Downloads or Desktop, that holds
// `path` when `program` is Apple's Audio Unit hosting process
// (AUHostingService, which runs GarageBand's plug-ins), whose sandbox
// profile denies those two folders to every plug-in, whatever a file
// dialog or a drop grants. Each of `homes` is tried, since a sandboxed
// process's HOME can be its container rather than the user's home folder;
// an empty one is skipped. Nothing elsewhere.
inline std::optional<std::string>
hosting_service_folder(const std::filesystem::path& path, std::string_view program,
                       std::initializer_list<std::filesystem::path> homes) {
    if (!program.starts_with("AUHostingService"))
        return std::nullopt;
    const auto file = path.lexically_normal();
    for (const auto& home : homes) {
        if (home.empty())
            continue;
        for (const char* name : {"Downloads", "Desktop"}) {
            const auto folder = (home / name).lexically_normal();
            if (std::mismatch(folder.begin(), folder.end(), file.begin(), file.end()).first ==
                folder.end())
                return name;
        }
    }
    return std::nullopt;
}
// The same for this program, by its name, with the user's home folder from
// the user database first and HOME second; only on macOS.
inline std::optional<std::string>
hosting_service_refused_folder(const std::filesystem::path& path) {
#ifdef __APPLE__
    const char* program = getprogname();
    if (!program || !std::string_view(program).starts_with("AUHostingService"))
        return std::nullopt;

    // getpwuid would invalidate a host's earlier lookup on this thread.
    // Use our own storage and fall back to HOME when the lookup fails.
    std::filesystem::path account, variable;
    const long recommended = sysconf(_SC_GETPW_R_SIZE_MAX);
    std::string buffer(recommended > 0 ? static_cast<std::size_t>(recommended) : 16384, '\0');
    passwd record{};
    passwd* user = nullptr;
    if (getpwuid_r(getuid(), &record, buffer.data(), buffer.size(), &user) == 0 && user &&
        user->pw_dir)
        account = user->pw_dir;
    if (const char* home = std::getenv("HOME"); home && *home)
        variable = home;
    return hosting_service_folder(path, program, {account, variable});
#else
    static_cast<void>(path);
    return std::nullopt;
#endif
}

// What to say about a file the system would not let this program read.
struct AccessAdvice {
    std::string cause;
    std::string fix;
};
// AU-22: Apple's Audio Unit hosting process and a folder it never reads,
// with the system's reason, or nothing when that is not the case.
inline std::optional<AccessAdvice> hosting_service_advice(const std::filesystem::path& path,
                                                          std::string_view reason) {
    const auto folder = hosting_service_refused_folder(path);
    if (!folder)
        return std::nullopt;
    return AccessAdvice{.cause =
                            "The host runs plug-ins in Apple's Audio Unit hosting process, which "
                            "macOS never lets read the " +
                            *folder + " folder, even for a file chosen in the window" +
                            std::string(reason) + ".",
                        .fix = std::string(music_folder_fix)};
}

// ROBUST-14: why a file that would not open was not read, or nothing when
// there is no file at that path. A folder on the way that may not be
// searched hides whether the file is there, so it is called neither missing
// nor there. Wherever there is a cause, access is worth checking. AU-22:
// the system's own reason ends the cause, and a folder Apple's Audio Unit
// hosting process never reads says so, with the fix that works there.
inline std::optional<AccessAdvice> open_failure(const std::filesystem::path& path,
                                                std::error_code original = {}) {
    std::error_code error;
    const bool there = std::filesystem::exists(path, error);
    if (original == std::errc::no_such_file_or_directory || (!original && !there && !error))
        return std::nullopt;
    // Fall back to a probe only for APIs which did not supply a reason.
    const auto refusal = original ? original : (there ? open_error(path) : error);
    if (refusal && !access_refused(refusal))
        return AccessAdvice{.cause =
                                "The system could not open the file" + system_detail(refusal) + ".",
                            .fix = "Check the path and the drive, then try again."};
    if (auto advice = hosting_service_advice(path, system_reason(refusal)))
        return advice;
    if (there)
        return AccessAdvice{
            .cause = "The file is there, but the system did not let this program read it" +
                     system_reason(refusal) + ".",
            .fix = std::string(permissions_fix)};
    // Here the refusal is an access error: every other reason returned
    // above, and with none the file is there.
    return AccessAdvice{.cause =
                            "The system did not let this program look inside a folder that holds "
                            "it, so it cannot tell whether the file is there" +
                            system_reason(refusal) + ".",
                        .fix = std::string(permissions_fix)};
}

// EDGE-4: a comparison this version does not play (plays_bank()).
inline Advice newer_bank() {
    return {.problem = "it holds more filters to compare than this version of Convolver plays",
            .cause = "This version compares two filters.",
            .fix = "Update Convolver to load it."};
}

// DIAG-29: a saved project or preset that ends before all of its data, as
// every reader of the saved state reports it (state_read_message() names
// what was being read).
inline Advice state_cut_short() {
    return {
        .problem = "it ends before all of its data",
        .cause =
            "The project or preset was cut short, perhaps while it was saved or copied, or it is "
            "damaged.",
        .fix = "Load the filter again, then save the project."};
}

// `parts` as one text, `separator` between them.
inline std::string joined(const std::vector<std::string>& parts, std::string_view separator) {
    std::string text;
    for (const auto& part : parts) {
        if (!text.empty())
            text += separator;
        text += part;
    }
    return text;
}
// `parts` joined as "A, B and C" (or with another conjunction such as "or").
inline std::string join_words(const std::vector<std::string>& parts,
                              std::string_view conjunction = "and") {
    std::string text;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i) {
            // Appended piece by piece: GCC 12 warns wrongly on " " + a temporary (CI-118).
            if (i + 1 == parts.size()) {
                text += ' ';
                text += conjunction;
                text += ' ';
            } else {
                text += ", ";
            }
        }
        text += parts[i];
    }
    return text;
}
// Adds `sentence`, if any, to a part, after a space when the part holds one.
inline void append(std::string& part, std::string_view sentence) {
    if (sentence.empty())
        return;
    if (!part.empty())
        part += ' ';
    part += sentence;
}

// The parts as one text, leaving out empty ones.
inline std::string advice_text(const Advice& a) {
    std::string text = a.problem;
    const std::string* parts[] = {&a.cause, &a.fix, &a.note};
    for (std::size_t i = 0; i < 3; ++i)
        if (!parts[i]->empty()) {
            text += '\n';
            text += advice_labels[i];
            text += *parts[i];
        }
    return text;
}

// An exception's Advice, whatever its standard type. Shared, so copying the
// exception cannot throw.
class Advised {
  public:
    explicit Advised(Advice a) : advice_(std::make_shared<const Advice>(std::move(a))) {}
    const Advice& advice() const noexcept {
        return *advice_;
    }

  protected:
    ~Advised() = default;
    Advised(const Advised&) noexcept = default;
    Advised& operator=(const Advised&) noexcept = default;
    void advise(Advice a) {
        advice_ = std::make_shared<const Advice>(std::move(a));
    }

  private:
    std::shared_ptr<const Advice> advice_;
};
// A standard exception (std::runtime_error, std::invalid_argument, ...) or
// one of Convolver's, whose what() is advice_text() of its Advice, so code
// that catches the standard type reads the same text as before.
template <class Error> class AdvisedError final : public Error, public Advised {
  public:
    explicit AdvisedError(Advice a) : Error(advice_text(a)), Advised(std::move(a)) {}
};
// DIAG-35: a mistake in a command-line tool's arguments themselves (an
// unknown option, a missing argument, a value the option does not take),
// found from the command line and the build alone. Every tool exits with
// status 2 for one, and with 1 for any other failure.
class UsageError final : public std::invalid_argument, public Advised {
  public:
    explicit UsageError(Advice a) : std::invalid_argument(advice_text(a)), Advised(std::move(a)) {}
};
// DIAG-2, DIAG-35: throws that mistake with its cause and fix (either may be
// empty), for every mode of a command-line tool to report it the same way.
[[noreturn]] inline void bad_option(std::string problem, std::string cause, std::string fix) {
    throw UsageError(
        {.problem = std::move(problem), .cause = std::move(cause), .fix = std::move(fix)});
}
// The parts of a caught exception: as thrown when it was advised, otherwise
// its text as the problem.
inline Advice advice_of(const std::exception& e) {
    if (const auto* advised = dynamic_cast<const Advised*>(&e))
        return advised->advice();
    return Advice{.problem = e.what()};
}

// Whether a sentence or phrase already ends as a sentence does.
inline bool ends_sentence(std::string_view text) {
    return !text.empty() &&
           (text.back() == '.' || text.back() == '!' || text.back() == '?' || text.back() == ':');
}

// One line, for the Convolver log: "problem. Cause: ... Fix: ... Note: ...".
// Lines that go on (an example .cfg) are joined with " / ", which keeps them
// apart.
inline std::string advice_line(const Advice& a) {
    std::string line;
    const auto join = [&](std::string_view part) {
        for (std::size_t i = 0; i < part.size(); ++i) {
            if (part[i] != '\n') {
                line += part[i];
                continue;
            }
            // A continued line: drop its indentation.
            while (i + 1 < part.size() && part[i + 1] == ' ')
                ++i;
            line += " / ";
        }
    };
    join(a.problem);
    const std::string* parts[] = {&a.cause, &a.fix, &a.note};
    bool first = true;
    for (std::size_t i = 0; i < 3; ++i) {
        if (parts[i]->empty())
            continue;
        if (first && !ends_sentence(line))
            line += '.';
        first = false;
        line += ' ';
        line += advice_labels[i];
        join(*parts[i]);
    }
    return line;
}

// A problem phrase as a sentence of its own, for the plug-in window and the
// log: the first letter in capitals, unless the phrase starts with a file
// name or path (a word holding '.', '/', '\\', ':' or a quote), and a full
// stop at the end.
inline std::string as_sentence(std::string_view phrase) {
    std::string text(phrase);
    if (text.empty())
        return text;
    const auto word = text.substr(0, text.find(' '));
    if (word.find_first_of("./\\:'\"") == std::string::npos && text[0] >= 'a' && text[0] <= 'z')
        text[0] = static_cast<char>(text[0] - 'a' + 'A');
    if (!ends_sentence(text))
        text += '.';
    return text;
}

// PLUG-25 (decisions log, 8 November 2026): the sentence every refusal for
// the host's sample rate adds to its fix, wherever the fix is shown (the
// window, Status details, the Convolver log, LV2's host log). Audacity 4
// played real-time effects at its Default sample rate while it exported at
// the project's, so a filter that exported well was refused during playback.
inline constexpr std::string_view host_playback_rate_fix =
    "The host may play at a different rate from the one it exports at.";

// What a command-line tool prints: "program: KIND: problem" (KIND is error,
// warning or note), then each further line indented by two spaces.
inline std::string cli_message(std::string_view program, std::string_view kind,
                               std::string_view text) {
    std::string out = std::string(program) + ": " + std::string(kind) + ": ";
    for (std::size_t i = 0; i < text.size(); ++i) {
        out += text[i];
        if (text[i] == '\n')
            out += "  ";
    }
    return out + "\n";
}
inline std::string cli_error(std::string_view program, std::string_view text) {
    return cli_message(program, "error", text);
}
} // namespace convolver::detail
