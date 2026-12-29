// SPDX-License-Identifier: GPL-2.0-or-later
#include "host_log.hpp"
#include "bounded_read.hpp"
#include "comparison_edit.hpp"
#include "convolver_version.hpp"
#include "decimal_text.hpp"
#include "host_common.hpp"
#include "immortal.hpp"
#include "output_settings.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <atomic>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <fstream>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <system_error>
#include <vector>
#ifndef _WIN32
#include <dlfcn.h> // dladdr, for DIAG-50's own_file()
#endif
#ifdef __APPLE__
#include <os/log.h>
#include <stdlib.h> // getprogname
#include <unistd.h> // getpid
#elif defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <share.h>
#include <windows.h>
#else
#include <errno.h>  // program_invocation_short_name (glibc)
#include <unistd.h> // getpid
#endif

namespace convolver {
namespace {
constexpr std::uintmax_t largest_log = 1024 * 1024;

#ifdef _WIN32
// A copy of the variable, or nothing if it is unset. _wdupenv_s copies it, so
// another plug-in in the host that changes the environment meanwhile cannot
// change the text under us, as it could the pointer _wgetenv returns. Wide:
// user profile folders may hold characters outside the ANSI code page.
std::optional<std::wstring> environment_value(const wchar_t* name) {
    struct Free {
        void operator()(wchar_t* p) const noexcept {
            std::free(p);
        }
    };
    wchar_t* value = nullptr;
    std::size_t length = 0;
    if (_wdupenv_s(&value, &length, name) != 0 || !value)
        return std::nullopt;
    const std::unique_ptr<wchar_t, Free> owned(value);
    return std::wstring(value);
}
#endif

std::filesystem::path from_environment(const char* name) {
#ifdef _WIN32
    std::wstring wide(name, name + std::char_traits<char>::length(name));
    if (const auto value = environment_value(wide.c_str()); value && !value->empty())
        return std::filesystem::path(*value);
#else
    if (const char* value = std::getenv(name); value && *value)
        return std::filesystem::path(value);
#endif
    return {};
}

std::string now() {
    const auto t = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &t);
#else
    localtime_r(&t, &local);
#endif
    char text[32];
    return std::strftime(text, sizeof text, "%Y-%m-%d %H:%M:%S", &local) ? text : "";
}
// DIAG-50: what this copy was built for, so that a log tells the 32-bit
// Windows build from the 64-bit one (each host can load only its own).
constexpr const char* build_architecture() {
#if defined(_M_X64) || defined(_M_AMD64) || defined(__x86_64__)
    return "64-bit x86";
#elif defined(_M_IX86) || defined(__i386__)
    return "32-bit x86";
#elif defined(_M_ARM64) || defined(__aarch64__)
    return "64-bit Arm";
#else
    return sizeof(void*) == 8 ? "64-bit" : "32-bit";
#endif
}
// DIAG-50: the file this code was loaded from: in a plug-in its own library,
// not the host's program, so a log shows which installed copy a host chose.
// Empty when the system cannot say.
std::string find_own_file() {
    static const int anchor = 0;
#ifdef _WIN32
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                                GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            reinterpret_cast<LPCWSTR>(&anchor), &module))
        return {};
    // Long paths can pass MAX_PATH; a full buffer means the name was cut.
    std::wstring name(MAX_PATH, L'\0');
    while (true) {
        const auto size = GetModuleFileNameW(module, name.data(), static_cast<DWORD>(name.size()));
        if (!size)
            return {};
        if (size < name.size()) {
            name.resize(size);
            return detail::utf8_string(std::filesystem::path(name));
        }
        if (name.size() >= 32768)
            return {};
        name.resize(name.size() * 2);
    }
#else
    Dl_info info{};
    if (!dladdr(&anchor, &info) || !info.dli_fname)
        return {};
#ifdef __linux__
    return detail::module_file(info.dli_fname, reinterpret_cast<std::uintptr_t>(&anchor));
#else
    return *info.dli_fname ? detail::utf8_string(std::filesystem::path(info.dli_fname))
                           : std::string();
#endif
#endif
}
// The file cannot change while this code is loaded, so it is looked up once.
// ROBUST-21: never destroyed, as a host's thread may log while the process exits.
std::string own_file() {
    struct Cached {
        std::string path = find_own_file();
    };
    static detail::Immortal<Cached> file;
    return file.get().path;
}
unsigned long process_id() {
#ifdef _WIN32
    return GetCurrentProcessId();
#else
    return static_cast<unsigned long>(getpid());
#endif
}
std::atomic<bool> last_written{true};
// The line, and once per run of failures why the file could not be written,
// where a user or developer can still find them.
bool explained = false; // Under host_log's lock: why was written, since the last good line.
void fall_back(const std::string& line, const std::string& why) noexcept {
    try {
        std::string text;
        if (!explained)
            text = "Convolver: " + why + " Convolver log lines go to standard error instead.\n";
        explained = true;
        text += line;
        std::fwrite(text.data(), 1, text.size(), stderr);
        std::fflush(stderr);
#ifdef _WIN32
        // DIAG-27: the wide form, as the text is UTF-8 and OutputDebugStringA
        // reads the ANSI code page; a byte that is not UTF-8 becomes U+FFFD.
        const int size = static_cast<int>(text.size());
        if (const int units = MultiByteToWideChar(CP_UTF8, 0, text.data(), size, nullptr, 0);
            units > 0) {
            std::wstring wide(static_cast<std::size_t>(units), L'\0');
            if (MultiByteToWideChar(CP_UTF8, 0, text.data(), size, wide.data(), units) == units)
                OutputDebugStringW(wide.c_str());
        }
#endif
    } catch (...) {
    }
}
std::string filter_words(const Configuration& c) {
    return "a filter for " + std::to_string(c.sample_rate) + " Hz, " +
           ports(c.input_channels, c.output_channels);
}
// EDGE-1: "stereo48.cfg (the list's entry 2)", with "as true stereo" where
// a four-channel IR file plays so.
std::string entry_words(const HostListEntry& e, const HostFilter& filter) {
    return e.label + " (the list's entry " + std::to_string(e.position) +
           (filter.entry_true_stereo() ? ", as true stereo" : "") + ")";
}

std::atomic<const char*> sdk_description{nullptr};
} // namespace

void set_host_log_sdk(const char* description) noexcept {
    sdk_description.store(description, std::memory_order_relaxed);
}

ListChoices list_choices(const HostFilter& filter, const HostFailure& failure,
                         const std::optional<HostLayout>& host) {
    ListChoices choices;
    // Only the kept list's own failure: a refused newer request's is not
    // about these entries.
    const auto& list = filter.list();
    const auto& kept = filter.failure();
    if (!list || !failure.list || !filter.kept_unsuited() || !kept || &*kept != &failure)
        return choices;
    for (const auto& entry : *list) {
        const auto& c = *entry.filter;
        if (failure.kind == HostFailureKind::sample_rate) {
            if (std::ranges::find(choices.rates, c.sample_rate) == choices.rates.end())
                choices.rates.push_back(c.sample_rate);
        } else if (failure.kind == HostFailureKind::channels &&
                   (!host || c.sample_rate == host->sample_rate)) {
            const std::pair counts{c.input_channels, c.output_channels};
            if (std::ranges::find(choices.counts, counts) == choices.counts.end())
                choices.counts.push_back(counts);
        }
    }
    std::ranges::sort(choices.rates);
    return choices;
}

std::string either(const std::vector<std::string>& parts) {
    return detail::join_words(parts, "or");
}

#ifdef __linux__
std::string detail::module_file(const char* name, std::uintptr_t address) {
    std::filesystem::path file(name ? name : "");
    if (file.is_absolute())
        return detail::utf8_string(file.lexically_normal());
    // /proc/self/maps: start-end perms offset device inode   path
    std::ifstream maps("/proc/self/maps");
    std::string line;
    while (std::getline(maps, line)) {
        const auto dash = line.find('-');
        const auto space = line.find(' ');
        if (dash == std::string::npos || space == std::string::npos || dash > space)
            continue;
        std::uintptr_t start = 0, end = 0;
        if (std::from_chars(line.data(), line.data() + dash, start, 16).ec != std::errc{} ||
            std::from_chars(line.data() + dash + 1, line.data() + space, end, 16).ec !=
                std::errc{} ||
            address < start || address >= end)
            continue;
        const auto at = line.find('/', space);
        return at == std::string::npos
                   ? std::string()
                   : detail::utf8_string(std::filesystem::path(line.substr(at)));
    }
    return {};
}
#endif

std::string execution_line() {
    const auto host = host_program_name();
    const auto file = own_file();
    const char* sdk = sdk_description.load(std::memory_order_relaxed);
    return "Session: Convolver " CONVOLVER_VERSION_STRING " (" + std::string(build_architecture()) +
           "), FFT backend " + std::string(fft_backend_name()) + " (" + fft_backend_version() +
           "), CPU kernels " + cpu_kernels_name() +
           (sdk ? std::string(", built with ") + sdk : std::string()) + ", process " +
           std::to_string(process_id()) + (host.empty() ? "" : ", host program " + host) +
           (file.empty() ? ", loaded from a file the system did not name"
                         : ", loaded from " + file) +
           ".";
}

bool host_log_written() noexcept {
    return last_written.load(std::memory_order_relaxed);
}

namespace {
std::string request_words(const HostRequest& r) {
    return "Request " + std::to_string(r.number) + ": ";
}

// EDGE-4: comparison_words() after another sentence.
std::string comparison_sentence(const HostFilter& filter) {
    const auto words = comparison_words(filter);
    return words.empty() ? words : " Comparison: " + detail::as_sentence(words);
}

// PLUG-23: the inputs a filter ignores, as a sentence after "Playing ...".
std::string ignored_sentence(const Configuration& c, const HostLayout& host) {
    auto ignored = ignored_inputs(c, host);
    if (ignored.empty())
        return {};
    ignored[0] = 'I';
    const bool several = host.inputs > c.input_channels + 1;
    return " " + ignored + (several ? " are" : " is") + " ignored: the filter reads " +
           (c.input_channels == 1 ? std::string("input 1")
                                  : "inputs 1–" + std::to_string(c.input_channels)) +
           ".";
}
} // namespace

std::string loaded_line(const HostFilter& filter, const std::optional<HostLayout>& host) {
    const auto request = request_words(filter.accepted());
    const auto& f = filter.failure();
    const auto& c = filter.filter();
    if (f && f->kind == HostFailureKind::saved_failure)
        return request + "Loaded a saved project or preset. Convolver plays silence: " +
               detail::advice_line(f->message);
    if (!c)
        return request + "Loaded a saved project or preset with no filter.";
    std::string line = request;
    // EDGE-1: a list kept whole, and the entry chosen for the host, so the
    // log says which one plays (jrp: the choice must be clear to the user).
    if (const auto* e = filter.list_entry())
        line += "Loaded a configuration list keeping " + std::to_string(filter.list()->size()) +
                " entries" +
                (!host ? "; Convolver chooses the entry when the host starts the plug-in."
                 : filter.kept_unsuited()
                     ? "."
                     : "; for the host's settings it uses " + entry_words(*e, filter) + ", " +
                           filter_words(*c) +
                           (filter.notice().empty() ? "."
                                                    : "; " + detail::advice_line(filter.notice())));
    else
        line += "Loaded " + filter_words(*c) +
                (!host                     ? "; waiting for audio settings from the host."
                 : filter.notice().empty() ? "."
                                           : "; " + detail::advice_line(filter.notice()));
    if (host && !(f && f->silent)) {
        line += ignored_sentence(*c, *host);
        if (auto routing = routing_sentence(*c, *host); !routing.empty())
            line += " " + routing;
    }
    return line;
}

std::string comparison_words(const HostFilter& filter) {
    const auto& versions = filter.comparison();
    const auto name = [&](const HostSlotHead& s) {
        if (!versions.is_version(s.letter))
            return "slot " + slot_letter(s.letter);
        // Two hold the slot, one as a slot of its own that nothing else shows.
        return "slot " + slot_letter(*versions.before) + "'s " +
               (s.letter == *versions.before ? "version before" : "version now");
    };
    const auto named = [&](const HostSlotHead& s) {
        auto text = name(s);
        if (!s.name.empty())
            text += " “" + s.name + "”";
        else if (!s.source.empty())
            text += " (" + s.source + ")";
        return text;
    };
    const auto& plays = filter.slot();
    const auto* other = filter.partner();
    const auto& head = filter.comparison();
    std::string text;
    const auto figures = [&](const HostSlotHead& s) {
        if (s.offset_db != 0)
            text += "; " + name(s) + "'s own level is " +
                    detail::signed_text(detail::fixed_text(s.offset_db, 1) + " dB");
        if (s.delay_ms != 0 && (!other || head.match_timing))
            text += "; " + name(s) + " is delayed by " + detail::fixed_text(s.delay_ms, 2) + " ms";
    };
    if (!filter.filter())
        return {};
    if (filter.versions()) {
        // By what the window calls them, not by slots nothing else shows.
        const auto names =
            version_names(filter.version_before().changed, filter.version_now().changed);
        const auto& mine = plays.letter == *head.before ? names.before : names.now;
        const auto& others = plays.letter == *head.before ? names.now : names.before;
        text = "two versions of " + filter_file_name(filter.version_now()) +
               ", which was read again: " + mine + " plays, compared with " + others +
               "; Match levels " + (head.match_levels ? "on" : "off") + ", Match timing " +
               (head.match_timing ? "on" : "off");
        for (const auto* s : {&plays, other})
            if (s->offset_db != 0 || (s->delay_ms != 0 && head.match_timing))
                text += "; " + (s == &plays ? mine : others) + " has a level of " +
                        detail::signed_text(detail::fixed_text(s->offset_db, 1) + " dB") +
                        " of its own and a delay of " + detail::fixed_text(s->delay_ms, 2) + " ms";
        if (const auto& why = filter.partner_unsuited(); !why.empty())
            text += "; " + others + " would be silent: " + detail::advice_line(why);
        return text;
    }
    if (!other) {
        figures(plays);
        return text.empty() && !plays.letter && plays.name.empty() && !plays.reference
                   ? text
                   : named(plays) + " plays" + text;
    }
    text = named(plays) + " plays, compared with " + named(*other) + "; Match levels " +
           (head.match_levels ? "on" : "off") + ", Match timing " +
           (head.match_timing ? "on" : "off");
    figures(plays);
    const auto silent = [&](const HostSlotHead& s) {
        if (const auto& why = filter.unsuited(s.letter); !why.empty())
            text += "; " + name(s) + " would be silent: " + detail::advice_line(why);
    };
    figures(*other);
    silent(*other);
    for (std::size_t i = 0; i < filter.others(); ++i) {
        const auto& s = filter.other(i);
        text += "; " + named(s) + " is held too";
        figures(s);
        silent(s);
    }
    return text;
}

std::string host_switching_words(const HostFilter& filter, const HostLayout& host) {
    const auto switching = filter.host_switching(host);
    return switching.on ? "on: Filter Slot in the host chooses which filter plays"
                        : detail::advice_line(switching.refused);
}

std::string slot_line(const HostFilter& filter) {
    const auto& refused = filter.refused_slot();
    return (refused ? slot_refusal(filter)
                    : "Filter Slot chose " + slot_letter(filter.shown_number()) + ": " +
                          held_title(filter, filter.slot()) + " plays") +
           ".";
}

std::string accepted_line(const HostFilter& filter, const std::optional<HostLayout>& known,
                          const HostLayout& current, HostRequestKind kind, HostLoadCheck check,
                          bool settings_applied, const HostSettings& settings, bool bypassed) {
    // EDGE-4: what plays, and the request it came with, may be the same.
    if (kind == HostRequestKind::edited)
        return "The filters compared were changed in Convolver's window." +
               (settings_applied
                    ? " Settings now: " +
                          settings_words(settings, filter, known.value_or(current)) + "."
                    : std::string()) +
               (filter.filter() ? comparison_sentence(filter)
                                : std::string(" No filter was kept, so the input plays.")) +
               (filter.filter() && !filter.partner()
                    ? " One filter plays alone: " + filter_words(*filter.filter()) + "."
                    : std::string()) +
               load_time_sentence(filter);
    auto line = loaded_line(filter, known);
    // Hosts may restore a project after starting the plug-in, so its
    // "Started at" line shows the settings from before (PLUG-26).
    if (settings_applied)
        line += (filter.accepted().aligned              ? " Settings now: "
                 : kind == HostRequestKind::chosen_file ? " Settings from the preset: "
                                                        : " Restored settings: ") +
                settings_words(settings, filter, known.value_or(current)) + ".";
    line += comparison_sentence(filter);
    if (known && filter.partner())
        if (const auto why = filter.host_switching(*known).refused; !why.empty())
            line += " " + detail::as_sentence(why.problem);
    // EDGE-20: what the load did to the output settings, then what they are.
    if (const auto& note = filter.outputs_load_note(); !note.empty())
        line += " " + note;
    line += detail::outputs_sentences(filter.outputs(), known ? known->sample_rate : 0);
    const auto& f = filter.failure();
    const bool kept = known && filter.kept_unsuited();
    // What plays meanwhile, as the Status says: silence, bypassed or not
    // (PLUG-39 step 4; PLUG-84, no dry share).
    if (kept && f && f->silent && filter.filter())
        line += " The filter does not suit the host's present audio settings, so Convolver keeps "
                "it until they do. " +
                failure_consequence(*f, &*known, dry_signal(filter, *known), bypassed) + " " +
                detail::as_sentence(detail::advice_line(f->message));
    if (kept && check == HostLoadCheck::keep_unless_one_plays)
        line += kept_rather_than_refused_sentence;
    else if (check == HostLoadCheck::keep_until_suited && kind == HostRequestKind::chosen_file)
        line += " Nothing is playing through the plug-in, so the host's channels and rate may "
                "still change; the filter is checked again when the host starts the plug-in.";
    else if (check == HostLoadCheck::keep_until_suited && (kept || !known))
        // PLUG-84 (jrp, 6 December 2026): restored state is never refused
        // for the host's settings, as hosts restore before they settle them.
        line += kind == HostRequestKind::session
                    ? " The host said it is restoring a project, so its channels and rate may "
                      "still change; Convolver keeps it and checks it each time the host starts "
                      "the plug-in."
                    : kept_restored_sentence;
    return line + load_time_sentence(filter);
}

std::string plays_in_words(const std::optional<std::size_t>& waiting, int sample_rate) {
    if (!waiting || sample_rate <= 0)
        return {};
    // Rounded up, so that it never says the filter plays before it does.
    const auto rate = static_cast<std::uint64_t>(sample_rate);
    const auto tenths = (static_cast<std::uint64_t>(*waiting) * 10 + rate - 1) / rate;
    if (tenths < 2) // Heard before anyone could read it.
        return {};
    return "plays in " + std::to_string(tenths / 10) + "." + std::to_string(tenths % 10) + " s";
}

std::string waits_line(const std::optional<std::size_t>& waiting, int sample_rate) {
    const auto when = plays_in_words(waiting, sample_rate);
    return when.empty() ? when
                        : "The new filter " + when +
                              ", once it has heard what it depends on; what plays now goes on "
                              "until then.";
}

std::string load_time_sentence(const HostFilter& filter) {
    const auto& t = filter.load_times();
    if (t.total() <= 0)
        return {};
    const auto ms = [](double seconds) { return detail::fixed_text(seconds * 1000, 1) + " ms"; };
    return std::string(load_time_start) + ms(t.total()) + " (checks " + ms(t.checks) +
           ", gain figures " + ms(t.figures) +
           (t.installed ? ", building the playback " + ms(t.playback) : std::string()) + ").";
}

std::string rejected_line(const HostFilter& filter, bool started, bool bypassed) {
    const auto& r = filter.rejection();
    if (!r)
        return {};
    // A kept filter the host could not start (failure() comes from
    // activation) is kept, but does not play.
    const auto& shown = filter.failure();
    return request_words(r->request) +
           (r->silent                ? "Not loaded, so Convolver plays silence: "
            : shown && shown->silent ? "Not loaded; the previous filter is kept (it does "
                                       "not play): "
            : started && bypassed    ? "Not loaded; the previous filter is kept (bypass is on): "
            : started                ? "Not loaded; the previous filter keeps playing: "
                                     : "Not loaded; the previous filter is kept: ") +
           detail::advice_line(failure_message(*r));
}

std::string setting_text(double value, double low, double high) {
    // Two significant digits for a value too small for one decimal.
    int decimals = 1;
    if (value != 0 && std::abs(value) < .05)
        decimals = std::min(6, 1 - static_cast<int>(std::floor(std::log10(std::abs(value)))));
    const auto text = [&](int places) {
        std::string out = detail::fixed_text(value, places);
        if (out.find('.') != std::string::npos) {
            out.erase(out.find_last_not_of('0') + 1);
            if (out.back() == '.')
                out.pop_back();
        }
        return out == "-0" ? std::string("0") : out;
    };
    // A value near either end of the range keeps enough decimals not to read
    // as the end itself (99.96% wet is not "100% wet").
    auto out = text(decimals);
    for (; decimals < 6; out = text(++decimals)) {
        const double shown = detail::decimal_value(out).value_or(value);
        if (!((shown == low && value != low) || (shown == high && value != high)))
            break;
    }
    return out;
}

namespace {
// A filter's figure in decibels, as setting_text() writes it; figures are
// not limited to the Gain setting's range.
std::string figure_text(double db) {
    return setting_text(db, -1e9, 1e9) + " dB";
}
} // namespace

std::string gain_words(const HostSettings& s, const FilterGains* gains) {
    if (s.gain_mode == GainMode::set) {
        // ROBUST-14: the gain that plays; a host's NaN plays as 0 dB.
        const auto set = setting_text(detail::clamp_gain_db(s.gain_db), min_gain_db, max_gain_db);
        const double match = s.match_loudness && gains ? match_loudness_db(*gains) : 0;
        if (match == 0)
            return "gain " + set + " dB";
        return "gain " + figure_text(*applied_gain_db(s, *gains)) + " (" + set + " dB, and " +
               figure_text(match) + " from Match loudness)";
    }
    const std::string mode = gain_mode_name(s.gain_mode);
    if (!gains)
        return "gain by " + mode;
    const auto played = applied_gain_db(s, *gains);
    if (!played)
        return "gain by " + mode +
               ": no filtered sound, as this mode cannot work out a gain from this filter's "
               "IR values";
    return "gain " + figure_text(*played) + " (" + mode + ")";
}

std::string gain_mode_line(const HostSettings& s, const FilterGains& gains, bool has_filter) {
    auto line = std::string("Gain mode set to ") + gain_mode_name(s.gain_mode);
    if (s.gain_mode == GainMode::set)
        line += ": " + gain_words(s, &gains) +
                (s.match_loudness && match_loudness_db(gains) != 0 ? "." : ", the Gain setting.");
    else if (!has_filter)
        line += ". No filter is loaded; each filter gets its own gain when it loads.";
    else
        line += ": " + gain_words(s, &gains) + ".";
    // DIAG-31: as the note under the window's Gain row says.
    if (has_filter && s.gain_mode == GainMode::no_clipping && gains.bound_far_above_music &&
        applied_gain_db(s, gains))
        line += " That rules out clipping for any input up to full scale, but this filter's "
                "worst case is far above what music makes through it, so it plays far quieter "
                "than music needs; for music, choose Auto (Estimated)" +
                (gains.estimate_db ? ", which plays " + figure_text(*gains.estimate_db)
                                   : std::string()) +
                ".";
    return line;
}

std::string match_loudness_line(const HostSettings& s, const FilterGains& gains, bool has_filter) {
    auto line = std::string("Match loudness turned ") + (s.match_loudness ? "on" : "off");
    if (s.gain_mode != GainMode::set)
        return line + ". It changes the gain in Manual only, and Gain mode is " +
               gain_mode_name(s.gain_mode) + ".";
    if (!has_filter)
        return line + ". No filter is loaded.";
    if (!gains.level_db)
        return line + ". It is only for a sound file used directly, so nothing changes for this "
                      "filter.";
    return line + ": " + gain_words(s, &gains) + ".";
}

GainModeChange change_gain_mode(const HostFilter& filter, const HostSettings& chosen) noexcept {
    GainModeChange change;
    change.problem = filter.filter() && !applied_gain_db(chosen, filter.gains());
    try { // Best effort: out of memory for the line changes nothing else.
        change.line = gain_mode_line(chosen, filter.gains(), filter.filter() != nullptr);
    } catch (...) {
    }
    return change;
}

HostTiming timing_of(const HostProcessor& p) noexcept {
    return {p.latency_frames(), p.filter_delay_frames()};
}

std::string latency_changed_line(const HostTiming& before, const HostTiming& after) {
    const auto frames = [](std::size_t n) { return std::to_string(n) + " frames"; };
    std::string line;
    if (before.latency != after.latency)
        line = "Latency changed from " + std::to_string(before.latency) + " to " +
               frames(after.latency);
    const auto was = before.filter_delay, now = after.filter_delay;
    if (was != now) {
        line += line.empty() ? "The" : ", and the";
        line += was && now ? " filter delay reported to the host changed from " +
                                 std::to_string(was) + " to " + frames(now)
                           : " filter's own delay, " + frames(now ? now : was) +
                                 (now ? ", is now reported to the host"
                                      : ", is no longer reported to the host");
    }
    return line + "; the sound paused briefly while the filter engine restarted.";
}

std::string no_filter_delay_reason(const FilterDelay& delay) {
    switch (delay.kind) {
    case FilterDelay::Kind::no_filter:
        return "no filter plays";
    case FilterDelay::Kind::silent:
        return "the filter is silent";
    case FilterDelay::Kind::uneven:
        return "it is not the same at every frequency";
    case FilterDelay::Kind::routes_differ:
        return "it is not the same on every output";
    case FilterDelay::Kind::filters_differ:
        return "the filters held do not all have the same one";
    case FilterDelay::Kind::too_long:
        return "it is longer than " + setting_text(max_slot_delay_ms / 1000, 0, 1e9) + " seconds";
    case FilterDelay::Kind::shared:
        break;
    }
    return {};
}

std::string report_filter_delay_line(const HostFilter& filter, bool on) {
    if (!on)
        return "Report filter delay turned off.";
    const auto delay = filter.delay();
    if (const auto why = no_filter_delay_reason(delay); !why.empty())
        return "Report filter delay turned on. The filter's own delay is not reported: " + why +
               ".";
    return delay.frames ? "Report filter delay turned on. The filter's own delay is " +
                              std::to_string(delay.frames) + " frames."
                        : "Report filter delay turned on. The filter has no delay of its own.";
}

LatencyChange change_latency(HostFilter& filter, const HostLayout& host, std::size_t max_frames,
                             const HostSettings& chosen, bool bypassed,
                             const HostProcessor& playing, void (*prepare)(), ProcessorOffer offer,
                             const void* context) noexcept {
    LatencyChange change;
    const auto before = timing_of(playing); // Freed once the new one plays.
    auto after = before;
    std::string why;
    try {
        if (prepare)
            prepare();
        // Nothing after start() can fail. The audio side plays the new
        // processor from its next call; the one it replaces is freed once
        // the audio side has let it go.
        auto next = filter.start(host, max_frames, chosen, bypassed);
        after = timing_of(*next);
        offer(context, std::move(next));
        change.changed = true;
    } catch (const std::exception& e) {
        try {
            why = detail::advice_line(detail::advice_of(e));
        } catch (...) {
        }
    } catch (...) {
    }
    // If it failed, the processor playing keeps its latency, and the
    // window's report says the chosen one is not in use.
    change.problem = !change.changed;
    try { // Best effort: out of memory for the line changes nothing else.
        if (change.changed)
            change.line = after == before
                              ? report_filter_delay_line(filter, chosen.report_filter_delay)
                              : latency_changed_line(before, after);
        else
            change.line = (chosen.latency == before.latency
                               ? "Report filter delay could not be applied, so the plug-in goes "
                                 "on as it was"
                               : "Latency " + std::to_string(chosen.latency) +
                                     " frames could not be applied, so the plug-in keeps " +
                                     std::to_string(before.latency) + " frames") +
                          (why.empty() ? std::string(".") : ": " + why);
    } catch (...) {
    }
    return change;
}

std::string gain_note(const HostSettings& s, const FilterGains& gains, bool has_filter) {
    if (s.gain_mode == GainMode::set) {
        if (!s.match_loudness || !has_filter || !gains.level_db)
            return {};
        // EDGE-14: the box shows Gain alone, and this is what plays under it.
        const double match = match_loudness_db(gains);
        const auto figure = detail::fixed_text(std::abs(match), 1) + " dB first";
        if (match == max_match_db && *gains.level_db < -max_match_db)
            return "Match loudness adds " + figure + ", the most it can.";
        if (figure.starts_with("0.0 "))
            return "0 dB is as loud as the input.";
        return std::string("0 dB is as loud as the input: Match loudness ") +
               (match < 0 ? "takes off " : "adds ") + figure + ".";
    }
    // DIAG-39: "gain", not "figure", which a listener does not know; whole
    // in itself, as the message (gain_silence()) is not shown in every state.
    if (!has_filter)
        return "Each filter gets its own gain when it loads.";
    if (!applied_gain_db(s, gains))
        return "No filtered sound: this mode cannot work out a gain from this filter's IR "
               "values.";
    // DIAG-31: a long reverb in Clip-safe can be tens of decibels below
    // Estimated, which sounds like silence; the box shows only the figure.
    if (s.gain_mode == GainMode::no_clipping && gains.bound_far_above_music)
        return gains.estimate_db
                   ? "Plays far quieter than music needs: Auto (Estimated) plays " +
                         figure_text(*gains.estimate_db) + "."
                   : std::string("Plays far quieter than music needs: try Auto (Estimated).");
    return {};
}

detail::Advice gain_silence(const HostSettings& s, const FilterGains& gains) {
    if (applied_gain_db(s, gains))
        return {};
    const std::string check = "how the IR files were exported or scaled: values like these "
                              "are almost always a mistake.";
    // figure_db(): absent when the gain is not a finite float, as for a
    // filter whose taps add up beyond the largest float or, rarely, to so
    // little that the gain to match would be beyond it.
    return {
        .problem = std::string("Gain mode ") + gain_mode_label(s.gain_mode) +
                   " has no gain for this filter, so the filtered sound is silent",
        .cause = "This mode works out a gain from the filter's IR values, and for these it is "
                 "beyond the range of numbers Convolver plays with: the values add up to more than "
                 "about 3.4e38 or, rarely, to so little that the gain would be that large.",
        .fix = s.gain_mode == GainMode::no_clipping && gains.estimate_db
                   ? "Choose Gain mode " + std::string(gain_mode_label(GainMode::estimate)) +
                         ", which plays " + figure_text(*gains.estimate_db) + ", or check " + check
                   : "Check that the right IR files are named, and " + check};
}

std::string gain_played(const HostSettings& s, const FilterGains& gains, bool has_filter) {
    if (s.gain_mode == GainMode::set || !has_filter)
        return {};
    const auto played = applied_gain_db(s, gains);
    return played ? setting_text(*played, -1e9, 1e9) : std::string();
}

std::string settings_words(const HostSettings& s, HostDrySignal dry, const FilterGains* gains) {
    const auto gain = gain_words(s, gains);
    const auto latency = ", latency " + std::to_string(s.latency) + " frames";
    if (dry != HostDrySignal::present)
        return gain + ", mix 100% wet (" + no_dry_reason(dry) + ", so there is no dry signal)" +
               latency;
    return gain + ", mix " + setting_text(100 * detail::clamp_mix(s.mix), 0, 100) + "% wet" +
           latency;
}

std::string no_width_reason(const HostFilter& filter, const std::optional<HostLayout>& host) {
    const auto& c = filter.filter();
    if (!c || filter.slot().kind == HostSlotHead::Kind::no_filter)
        return {};
    if (const auto dry = dry_signal_rule(filter, host); dry != HostDrySignal::present)
        return no_dry_reason(dry);
    const bool each = host && plays_on_each_channel(*c, *host);
    return (each ? host->inputs : c->input_channels) == 2 ? std::string()
                                                          : "it is for two channels";
}

std::string settings_words(const HostSettings& s, const HostFilter& filter,
                           const std::optional<HostLayout>& host) {
    auto words = settings_words(s, dry_signal_rule(filter, host),
                                filter.filter() ? &filter.gains() : nullptr);
    if (const double width = detail::clamp_width(s.width); width != 1) {
        words += ", width " + setting_text(100 * width, 0, 100 * max_width) + "%";
        if (const auto why = no_width_reason(filter, host); !why.empty())
            words += " (no effect: " + why + ")";
    }
    if (s.report_filter_delay) {
        const auto delay = filter.delay();
        const auto why = no_filter_delay_reason(delay);
        words += why.empty() ? ", filter delay of " + std::to_string(delay.frames) +
                                   " frames reported to the host"
                             : ", filter delay not reported (" + why + ")";
    }
    return words;
}

std::string bypass_sentence(bool host_known, bool dry) {
    return !host_known ? "Bypass is on: no filter is applied."
           : dry       ? "Bypass is on: the input plays unfiltered."
                       : "Bypass is on: the outputs are silent.";
}

std::string failure_consequence(const HostFailure& failure, const HostLayout* host, bool dry,
                                bool bypassed) {
    // PLUG-36, PLUG-39 step 4: bypass plays the input wherever there is a dry
    // signal, so with bypass on the words describe that, never the filter.
    if (!failure.silent) {
        if (!host)
            return "The previous filter is kept.";
        if (bypassed)
            return "The previous filter is kept. " + bypass_sentence(true, dry);
        return "The previous filter keeps playing.";
    }
    // No dry signal after a silent failure (dry_signal_rule()), so with bypass
    // on the line says that bypass is silent too. A filter the adapter could
    // not start has no processor, so there nothing is bypassed.
    return bypassed && host && failure.kind != HostFailureKind::activation
               ? bypass_sentence(true, false)
               : "Convolver plays silence.";
}

std::string playing_words(const HostFilter& filter, const HostLayout& host,
                          const HostSettings& used, bool bypassed) {
    const bool equal = dry_signal(filter, host);
    if (const auto& f = filter.failure(); f && f->silent)
        return failure_consequence(*f, &host, equal, bypassed) + " " +
               detail::as_sentence(detail::advice_line(failure_message(*f)));
    if (const auto& c = filter.filter()) {
        // As HostProcessor bypasses: the input when there is a dry signal,
        // otherwise silence (dry_signal_rule()).
        auto line = bypassed ? bypass_sentence(true, equal) + " Loaded: " + filter_words(*c) + "." +
                                   ignored_sentence(*c, host)
                             : "Playing " + filter_words(*c) + "." + ignored_sentence(*c, host);
        if (!filter.notice().empty())
            line += " " + detail::as_sentence(detail::advice_line(filter.notice()));
        return line;
    }
    if (filter.failed())
        return "Playing silence after a failed load.";
    return "No filter. " + no_filter_words(filter, host, used, bypassed);
}

std::string no_filter_words(const HostFilter& filter, const HostLayout& host,
                            const HostSettings& used, bool bypassed) {
    // PLUG-10: Gain and Mix set the level of the input that passes.
    if (const auto rule = dry_signal_rule(filter, host); rule != HostDrySignal::present) {
        std::string why = no_dry_reason(rule);
        why[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(why[0])));
        return why + ", so Convolver plays silence.";
    }
    if (bypassed)
        return "Bypass is on: audio passes unchanged.";
    const auto s = unfiltered_sound(used);
    return s.unchanged ? std::string("Audio passes unchanged.")
                       : "Audio passes at " + s.level + ", set by Gain and Mix.";
}

std::string started_line(const HostFilter& filter, const HostLayout& host, std::size_t max_frames,
                         const HostSettings* settings, bool bypassed) {
    auto line = "Started at " + host_rate_text(host) + ", " + ports(host.inputs, host.outputs) +
                ", blocks of up to " + std::to_string(max_frames) + " frames. " +
                playing_words(filter, host, settings ? *settings : HostSettings{}, bypassed);
    if (settings)
        line += " Settings: " + settings_words(*settings, filter, host) + ".";
    return line + comparison_sentence(filter) +
           detail::outputs_sentences(filter.outputs(), host.sample_rate);
}

std::filesystem::path host_log_path() {
#ifdef _WIN32
    if (const auto chosen = environment_value(L"CONVOLVER_LOG"))
        return std::filesystem::path(*chosen);
    const auto base = from_environment("LOCALAPPDATA");
    return base.empty() ? base : base / "Convolver" / "Convolver.log";
#else
    if (const char* chosen = std::getenv("CONVOLVER_LOG"))
        return std::filesystem::path(chosen);
#ifdef __APPLE__
    const auto home = from_environment("HOME");
    return home.empty() ? home : home / "Library" / "Logs" / "Convolver" / "Convolver.log";
#else
    if (auto state = from_environment("XDG_STATE_HOME"); !state.empty())
        return state / "convolver" / "convolver.log";
    const auto home = from_environment("HOME");
    return home.empty() ? home : home / ".local" / "state" / "convolver" / "convolver.log";
#endif
#endif
}

void host_log(const char* format, const std::string& lines, bool problem) noexcept {
    if (lines.empty())
        return;
    try {
        // DIAG-2: one line per event, whatever the message's own lines
        // (each message's parts are already on one line, advice_line()).
        const auto message = detail::advice_line(Advice{.problem = lines});
#ifndef __APPLE__
        static_cast<void>(problem); // Only the unified log has levels.
#else
        if (problem)
            os_log_error(OS_LOG_DEFAULT, "Convolver %{public}s: %{public}s", format,
                         message.c_str());
        else
            os_log(OS_LOG_DEFAULT, "Convolver %{public}s: %{public}s", format, message.c_str());
#endif
        // One writer at a time within the process; each line is one write.
        // ROBUST-21: never destroyed, as a host's thread may log while the
        // process exits.
        static detail::Immortal<std::mutex> writing;
        std::lock_guard lock(writing.get());
        // The execution line, once per process in the file and once on the
        // fall-back route, so the file still gets it after a failed start.
        static bool session_in_file = false, session_in_fall_back = false;
        const auto host = host_program_name();
        const auto prefix = now() + " Convolver " CONVOLVER_VERSION_STRING " " + format +
                            (host.empty() ? "" : " in " + host) + " (process " +
                            std::to_string(process_id()) + "): ";
        const auto line = prefix + message + "\n";
        const auto session = prefix + execution_line() + "\n";
        const auto fall_back_line = [&]() {
            auto text = session_in_fall_back ? line : session + line;
            session_in_fall_back = true;
            return text;
        };
#ifndef _WIN32
        // Set empty on purpose: the file is off, which is not a failure.
        if (const char* chosen = std::getenv("CONVOLVER_LOG"); chosen && !*chosen) {
            last_written.store(true, std::memory_order_relaxed);
            return;
        }
#endif
        const auto path = host_log_path();
        if (path.empty()) {
            last_written.store(false, std::memory_order_relaxed);
            fall_back(fall_back_line(), "No Convolver log file can be chosen (there is no home "
                                        "folder in the environment).");
            return;
        }
        std::error_code ec;
        if (path.has_parent_path())
            std::filesystem::create_directories(path.parent_path(), ec);
        const auto directory_error = ec;
        if (!directory_error && std::filesystem::file_size(path, ec) > largest_log && !ec) {
            auto old = path;
            old += ".old";
            std::filesystem::rename(path, old, ec);
        }
        const auto text = session_in_file ? line : session + line;
        errno = 0;
        std::ofstream out(path, std::ios::app | std::ios::binary);
        if (out)
            out.write(text.data(), static_cast<std::streamsize>(text.size()));
        auto error = out ? std::error_code{} : detail::file_error();
        out.close();
        if (!out && !error)
            error = detail::file_error();
        last_written.store(!out.fail(), std::memory_order_relaxed);
        if (out) {
            session_in_file = true;
            explained = false;
            static bool warned = false;
            const bool rotation_failed =
                !directory_error && ec && ec != std::errc::no_such_file_or_directory;
            if (rotation_failed && !warned)
                std::fprintf(
                    stderr,
                    "Convolver: cannot check or rotate the log%s. Appending to the current file.\n",
                    detail::system_detail(ec).c_str());
            warned = rotation_failed;
        } else {
            fall_back(fall_back_line(),
                      "The Convolver log file " + detail::utf8_string(path) +
                          " could not be written" +
                          detail::system_detail(directory_error ? directory_error : error) +
                          ". Check the log folder and free space.");
        }
    } catch (...) { // Out of memory: the message is dropped.
        last_written.store(false, std::memory_order_relaxed);
    }
}
// The host's program name, so lines from several hosts can be told apart.
std::string host_program_name() {
#ifdef __APPLE__
    const char* name = getprogname();
    return name ? name : "";
#elif defined(_WIN32)
    std::wstring module(MAX_PATH, L'\0');
    while (true) {
        const auto size =
            GetModuleFileNameW(nullptr, module.data(), static_cast<DWORD>(module.size()));
        if (!size)
            return {};
        if (size < module.size()) {
            module.resize(size);
            return detail::utf8_string(std::filesystem::path(module).stem());
        }
        if (module.size() >= 32768)
            return {};
        module.resize(module.size() * 2);
    }
#elif defined(__GLIBC__)
    return program_invocation_short_name ? program_invocation_short_name : "";
#else
    return {};
#endif
}

std::string host_log_recent(const std::string& format, std::size_t max_lines) {
    try {
        const auto path = host_log_path();
        if (path.empty() || max_lines == 0)
            return {};
        const auto unreadable = [](const std::error_code& error) {
            return "Could not read the Convolver log" + detail::system_detail(error) + ".\n";
        };
        // Keep the same open file across rotation and allow other instances
        // to append while copying. On Windows long is only 32 bits.
        errno = 0;
#ifdef _WIN32
        detail::InputFile in(_wfsopen(path.c_str(), L"rb", _SH_DENYNO));
        const auto seek = _fseeki64;
        const auto tell = _ftelli64;
#else
        detail::InputFile in(std::fopen(path.c_str(), "rb"));
        // Lambdas: taking the address of a standard library function is
        // unspecified.
        const auto seek = [](std::FILE* file, long offset, int origin) {
            return std::fseek(file, offset, origin);
        };
        const auto tell = [](std::FILE* file) { return std::ftell(file); };
#endif
        if (!in) {
            const auto error = detail::file_error();
            if (error == std::errc::no_such_file_or_directory)
                return {};
            return unreadable(error);
        }
        errno = 0;
        if (seek(in.get(), 0, SEEK_END) != 0)
            return unreadable(detail::file_error());
        const auto size = tell(in.get());
        if (size < 0)
            return unreadable(detail::file_error());
        constexpr long largest_read = 64 * 1024;
        const auto start = size > largest_read ? size - largest_read : 0;
        if (seek(in.get(), start, SEEK_SET) != 0)
            return unreadable(detail::file_error());
        // A short read is normal, including when another process truncates
        // the file. Only ferror signals a failed read, even on a partial chunk.
        std::string text(largest_read, '\0');
        errno = 0;
        const auto count = std::fread(text.data(), 1, text.size(), in.get());
        if (const auto reason = detail::read_status(in.get()))
            return unreadable(reason);
        text.resize(count);
        // Every line names its format and process: "... Convolver <version>
        // <format> in <program> (process <id>): <message>", or without " in
        // <program>" where there is none.
        const auto process = " (process " + std::to_string(process_id()) + "): ";
        const auto mine = [&](const std::string& line) {
            const auto at = line.find(process);
            if (at == std::string::npos)
                return false;
            if (line.compare(at + process.size(), 9, "Session: ") == 0)
                return true;
            // DIAG-34: and the windows' shared lines (Recent Filters), which
            // name no instance.
            for (const auto& named : {" " + format, std::string(" Editor")}) {
                const auto tag = line.find(named + " in ");
                if ((tag != std::string::npos && tag < at) ||
                    (at >= named.size() &&
                     line.compare(at - named.size(), named.size(), named) == 0))
                    return true;
            }
            return false;
        };
        std::vector<std::string> lines;
        std::size_t begin = 0;
        if (start > 0) { // Skip the partial first line.
            const auto newline = text.find('\n');
            begin = newline == std::string::npos ? text.size() : newline + 1;
        }
        while (begin < text.size()) {
            auto end = text.find('\n', begin);
            if (end == std::string::npos)
                end = text.size();
            auto line = text.substr(begin, end - begin);
            if (mine(line))
                lines.push_back(std::move(line));
            begin = end + 1;
        }
        const auto first = lines.size() > max_lines ? lines.size() - max_lines : 0;
        std::string recent;
        for (auto i = first; i < lines.size(); ++i)
            recent += lines[i] + "\n";
        return recent;
    } catch (...) { // Out of memory, or the file changed while it was read.
        return {};
    }
}
} // namespace convolver
