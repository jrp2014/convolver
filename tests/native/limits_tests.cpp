// SPDX-License-Identifier: GPL-2.0-or-later
// Deterministic boundary tests for configuration, list, IR and host-state limits:
// each limit is accepted at its value and rejected just beyond it, using the
// production constants and without allocating near the decoded-sample limit.
#include "advice.hpp"
#include "config_parse.hpp"
#include "convolver/host.hpp"
#include "convolver/inspection.hpp"
#include "convolver/io.hpp"
#include "require.hpp"
#include "temp_path.hpp"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <system_error>
#include <utility>

namespace fs = std::filesystem;
using namespace convolver;
namespace {
using ::convolver::test::require;
void text_file(const fs::path& p, const std::string& s) {
    std::ofstream f(p, std::ios::binary);
    f << s;
    if (!f)
        throw std::runtime_error("fixture write failed");
}
// The message of the expected rejection, or failure if f succeeds.
template <class F> std::string rejection(F f, const std::string& what) {
    try {
        f();
    } catch (const std::exception& e) {
        return e.what();
    }
    throw std::runtime_error("expected rejection: " + what);
}
bool contains(const std::string& s, const char* part) {
    return s.find(part) != std::string::npos;
}

// A mono 8-bit WAV of silence with the given (even) frame count, written
// sparsely where the filesystem allows.
void silent_u8_wave(const fs::path& path, std::size_t frames) {
    unsigned char header[44] = {'R', 'I', 'F',  'F',  0,   0,   0,    0,    'W', 'A', 'V',
                                'E', 'f', 'm',  't',  ' ', 16,  0,    0,    0,   1,   0,
                                1,   0,   0x80, 0xbb, 0,   0,   0x80, 0xbb, 0,   0,   1,
                                0,   8,   0,    'd',  'a', 't', 'a',  0,    0,   0,   0};
    const auto data = static_cast<std::uint32_t>(frames);
    const std::uint32_t riff = 36 + data;
    for (int i = 0; i < 4; ++i) {
        header[4 + i] = static_cast<unsigned char>(riff >> (8 * i));
        header[40 + i] = static_cast<unsigned char>(data >> (8 * i));
    }
    text_file(path, std::string(reinterpret_cast<const char*>(header), sizeof header));
    fs::resize_file(path, sizeof header + frames);
}

// DIAG-29: the Cause follows the system's reason, so a long path is not
// blamed on links.
void canonical_causes(const fs::path& dir) {
    using namespace detail;
    text_file(dir / "cause-list.txt", "bad.cfg\n");
    const std::pair<std::errc, const char*> cases[] = {
        {std::errc::too_many_symbolic_link_levels, "points back to itself"},
        {std::errc::filename_too_long, "longer than the system accepts"},
        {std::errc::io_error, "could not work out where the path leads"},
    };
    for (const auto& [code, cause] : cases) {
        auto files = Resolver::from(libsndfile_files());
        files.canonical = [&](const fs::path& p) {
            if (p.filename() == "bad.cfg")
                throw fs::filesystem_error("canonical", p, std::make_error_code(code));
            return p;
        };
        std::string text;
        Resolver resolver([](const Resolver::Leaf&) { return false; },
                          [&](const ConfigurationError& e) {
                              text = e.what();
                              return true;
                          },
                          {}, files);
        resolver.run(dir / "cause-list.txt");
        require(contains(text, "cannot follow the path") && contains(text, cause) &&
                    (code != std::errc::filename_too_long || !contains(text, "link")),
                std::string("canonical failure must give its own cause: ") + text);
    }
}

// Canonicalization failures must use the same located error path on every OS,
// including Windows runners without symlink privileges. Only the OS operation
// is substituted; traversal, parsing and continuation use production code.
void canonical_errors(const fs::path& dir) {
    using namespace detail;
    text_file(dir / "canonical-list.txt", "bad.cfg\ngood.cfg\n");
    text_file(dir / "good.cfg", "48000 1 1 0\n0\n0\nir.wav\n0\n0\n0\n");
    for (const auto* failing : {"bad.cfg", "ir.wav"}) {
        auto files = Resolver::from(libsndfile_files());
        files.canonical = [&](const fs::path& p) {
            if (p.filename() == failing)
                throw fs::filesystem_error("canonical", p,
                                           std::make_error_code(std::errc::permission_denied));
            return p;
        };
        std::vector<ConfigurationError> errors;
        std::vector<fs::path> visited;
        Resolver resolver(
            [&](const Resolver::Leaf& leaf) {
                visited.push_back(leaf.path);
                return false;
            },
            [&](const ConfigurationError& e) {
                errors.push_back(e);
                return true;
            },
            {}, files);
        resolver.run(dir / "canonical-list.txt");
        if (std::string_view(failing) == "bad.cfg") {
            require(visited == std::vector<fs::path>{dir / "good.cfg"},
                    "canonical error must allow the valid sibling");
            require(errors.size() == 1 && errors[0].code() == "unreadable" &&
                        errors[0].location().file == dir / "bad.cfg" &&
                        errors[0].include_chain().size() == 1 &&
                        errors[0].include_chain()[0].line == 1,
                    "canonical error must carry its file and include chain");
            // DIAG-29: in the user's words, with a Cause and Fix.
            const std::string text = errors[0].what();
            require(text.find("cannot follow the path") != std::string::npos &&
                        text.find("\nCause: ") != std::string::npos &&
                        text.find("\nFix: ") != std::string::npos,
                    "canonical error must say what happened: " + text);
        } else {
            // PERF-46 (jrp, 1 December 2026): an IR that cannot be resolved,
            // like a missing one, does not stop the list while its entry is
            // passed over; only bad.cfg, which is missing, is reported, and
            // the IR is watched as named.
            const auto& sources = resolver.sources();
            require(visited == std::vector<fs::path>{dir / "good.cfg"} && errors.size() == 1 &&
                        errors[0].location().file == dir / "bad.cfg" &&
                        std::find(sources.begin(), sources.end(), dir / "ir.wav") != sources.end(),
                    "an IR that cannot be resolved stops the list while its entry is passed over");
            // Chosen, it is reported at its line before its IRs are decoded.
            std::vector<ConfigurationError> chosen_errors;
            Resolver chooser(
                [&](const Resolver::Leaf& leaf) {
                    if (leaf.choose)
                        (*leaf.choose)();
                    return true;
                },
                [&](const ConfigurationError& e) {
                    chosen_errors.push_back(e);
                    return true;
                },
                {}, files);
            chooser.run(dir / "canonical-list.txt");
            require(chosen_errors.size() == 2 &&
                        chosen_errors[1].location().file == dir / "good.cfg" &&
                        chosen_errors[1].location().line == 4 &&
                        chosen_errors[1].code() == "unreadable",
                    "a chosen entry's IR that cannot be resolved is not reported at its line");
        }
    }
    auto files = Resolver::from(libsndfile_files());
    files.canonical = [](const fs::path&) -> fs::path { throw std::bad_alloc(); };
    Resolver resolver([](const Resolver::Leaf&) { return false; },
                      [](const ConfigurationError&) { return true; }, {}, files);
    bool exhausted = false;
    try {
        resolver.run(dir / "canonical-list.txt");
    } catch (const std::bad_alloc&) {
        exhausted = true;
    }
    require(exhausted, "resource exhaustion must not become an input diagnostic");
}

// ROBUST-14: a configuration beneath a folder that may not be searched is
// reported as unreadable, through the resolver as the command line and the
// plug-ins load it, whether a file of that name is there or not, and is
// called neither missing nor there. Making its path canonical, and checking
// whether it was there, threw a filesystem_error past the loaders' advice.
// Skipped where the permission does not stop the read (Windows, or root).
void unsearchable_folder(const fs::path& dir) {
#ifndef _WIN32
    using namespace detail;
    const auto locked = dir / "locked";
    fs::create_directory(locked);
    text_file(locked / "a.cfg", "48000 1 1 0\n0\n0\n");
    fs::permissions(locked, fs::perms::none);
    const bool applies = !std::ifstream(locked / "a.cfg");
    std::vector<std::string> problems;
    if (applies) {
        for (const auto* name : {"a.cfg", "absent.cfg"}) {
            std::string seen = "no error";
            try {
                Resolver resolver([](const Resolver::Leaf&) { return false; },
                                  [](const ConfigurationError&) { return false; }, {},
                                  Resolver::from(libsndfile_files()));
                resolver.run(locked / name);
            } catch (const ConfigurationError& e) {
                const std::string text = e.what();
                seen = e.code() == "unreadable" &&
                               text.find("cannot tell whether the file is there") !=
                                   std::string::npos &&
                               text.find("There is no file") == std::string::npos &&
                               text.find("The file is there") == std::string::npos
                           ? ""
                           : e.code() + ": " + text;
            } catch (const std::exception& e) {
                seen = e.what();
            }
            if (!seen.empty())
                problems.push_back(std::string(name) + ": " + seen);
        }
    }
    fs::permissions(locked, fs::perms::owner_all); // Before any failure, so the folder is removed.
    if (!applies)
        std::cout << "skipped the unsearchable-folder check: the permission does not apply\n";
    for (const auto& problem : problems)
        require(false, "a file beneath a folder that may not be searched: " + problem);
#else
    static_cast<void>(dir);
#endif
}

// AU-22: the system's reason ends the cause of a file it would not let
// this program read, and Apple's Audio Unit hosting process, which never
// reads Downloads or Desktop, is told apart by its name and the folder.
void access_causes(const fs::path& dir) {
    using namespace detail;
    const fs::path home = "/Users/someone";
    const auto folder = [&](const fs::path& file, std::string_view program) {
        return hosting_service_folder(home / file, program, {home});
    };
    require(folder("Downloads/echo/filter.cfg", "AUHostingServiceXPC_arrow") == "Downloads" &&
                folder("Desktop/impulse.wav", "AUHostingServiceXPC") == "Desktop",
            "Downloads and Desktop are out of the hosting process's reach");
    require(!folder("Music/Convolver/filter.cfg", "AUHostingServiceXPC_arrow") &&
                !folder("DownloadsOld/filter.cfg", "AUHostingServiceXPC_arrow") &&
                !folder("Downloads/filter.cfg", "GarageBand") &&
                !hosting_service_folder(home / "Downloads/a.cfg", "AUHostingServiceXPC_arrow", {}),
            "another folder, another program or no home folder is not the hosting process's case");
    // A sandboxed process's HOME can be its container: the account's home
    // folder still finds Downloads, whichever comes first.
    const fs::path container = home / "Library/Containers/com.apple.audio.AUHostingService/Data";
    require(hosting_service_folder(home / "Downloads/echo/filter.cfg", "AUHostingServiceXPC_arrow",
                                   {home, container}) == "Downloads" &&
                hosting_service_folder(home / "Desktop/impulse.wav", "AUHostingServiceXPC_arrow",
                                       {container, home}) == "Desktop" &&
                !hosting_service_folder(home / "Downloads/a.cfg", "AUHostingServiceXPC_arrow",
                                        {container, {}}),
            "a container HOME beside the account's home folder");
    require(!hosting_service_refused_folder(dir / "a.cfg"),
            "this test program is not Apple's Audio Unit hosting process");
    const auto refused = std::make_error_code(std::errc::operation_not_permitted);
    require(system_reason({}).empty() && system_reason(refused) == " (" + refused.message() + ")",
            "the system's reason, in parentheses");
#ifndef _WIN32
    const auto locked = dir / "unreadable.cfg";
    // A second lookup might report a different failure or succeed.
    const auto full = std::make_error_code(std::errc::too_many_files_open);
    const auto original = open_failure(locked, full);
    require(original && original->cause.find(system_detail(full)) != std::string::npos &&
                original->fix != permissions_fix,
            "a failed open was replaced by a later path lookup");
    text_file(locked, "48000 1 1 0\n0\n0\n");
    fs::permissions(locked, fs::perms::none);
    if (!std::ifstream(locked)) {
        const auto failure = open_failure(locked);
        const auto denied = std::make_error_code(std::errc::permission_denied).message();
        require(failure &&
                    failure->cause == "The file is there, but the system did not let this "
                                      "program read it (" +
                                          denied + ")." &&
                    failure->fix == permissions_fix,
                "an unreadable file's cause ends with the system's reason");
        std::string text;
        try {
            static_cast<void>(read_configuration_text(locked));
        } catch (const ConfigurationError& e) {
            text = e.what();
        }
        require(text.find("(" + denied + ")") != std::string::npos,
                "the .cfg reader keeps the system's reason: " + text);
    } else {
        std::cout << "skipped the unreadable-file check: the permission does not apply\n";
    }
    fs::permissions(locked, fs::perms::owner_all);
#endif
}

void run(const fs::path& dir) {
    using namespace detail;
    canonical_errors(dir);
    canonical_causes(dir);
    unsearchable_folder(dir);
    access_causes(dir);
    {
        AudioWriter w(dir / "ir.wav", {48000, 1},
                      OutputEncoding{Container::wav, SampleType::float32});
        const std::vector<float> one{1};
        w.write(one);
        w.close();
    }
    const std::string cfg = "48000 1 1 0\n0\n0\nir.wav\n0\n0\n0\n";
    const std::string skip = "44100 1 1 0\n0\n0\nnot-installed.wav\n0\n0\n0\n";
    text_file(dir / "match.cfg", cfg);
    text_file(dir / "skip.cfg", skip);

    // 1 MiB per text file.
    {
        std::string exact = cfg + "//";
        exact.resize(max_text_bytes, 'x');
        require(parse_configuration_text(exact, "t").configuration.paths.size() == 1,
                "text of exactly 1 MiB is accepted");
        rejection([&] { parse_configuration_text(exact + "x", "t"); }, "1 MiB + 1 byte");
        // PERF-46: read in pieces, up to one byte past the limit, whatever
        // the file's size relative to a piece.
        for (const std::size_t size : {std::size_t{0}, cfg.size(), std::size_t{64 * 1024},
                                       max_text_bytes, max_text_bytes + 1, max_text_bytes + 5}) {
            std::string text = cfg;
            text.resize(size, 'x');
            text_file(dir / "sized.cfg", text);
            require(read_configuration_text(dir / "sized.cfg") ==
                        text.substr(0, std::min(size, max_text_bytes + 1)),
                    "a file of " + std::to_string(size) + " bytes is not read as it is");
        }
        // A sound file's first piece shows it is not a configuration, so a
        // caller that needs only that reads no further.
        std::string binary(2 * max_text_bytes, 'x');
        binary[100] = '\0';
        text_file(dir / "binary.wav", binary);
        const auto first = read_configuration_text(dir / "binary.wav", true);
        require(first.size() <= 64 * 1024 && not_configuration_text(first) &&
                    read_configuration_text(dir / "binary.wav").size() == max_text_bytes + 1,
                "a binary file is read past its first piece");
    }
    // 16 active nesting levels: 15 lists then a configuration load; one more fails.
    for (const std::size_t depth : {max_list_depth, max_list_depth + 1}) {
        for (std::size_t i = 0; i + 1 < depth; ++i)
            text_file(dir / ("nest" + std::to_string(i) + ".txt"),
                      i + 2 < depth ? "nest" + std::to_string(i + 1) + ".txt\n" : "match.cfg\n");
        const auto load = [&] { load_configuration(dir / "nest0.txt"); };
        if (depth == max_list_depth)
            load();
        else
            require(contains(rejection(load, "17 nesting levels"), "nesting/entry limit"),
                    "nesting limit diagnostic");
    }
    // 4096 visits per resolution, counting the list itself.
    for (const std::size_t entries : {max_list_visits - 1, max_list_visits}) {
        std::string list;
        for (std::size_t i = 0; i + 1 < entries; ++i)
            list += "skip.cfg\n";
        list += "match.cfg\n";
        text_file(dir / "visits.txt", list);
        const auto load = [&] { return load_configuration(dir / "visits.txt", 48000); };
        if (entries < max_list_visits)
            require(load().sample_rate == 48000, "4096 visits are accepted");
        else
            require(contains(rejection(load, "4097 visits"), "nesting/entry limit"),
                    "visit limit diagnostic");
    }
    // 16 Mi frames per delay, 64 Mi delay frames in total.
    {
        const auto delays = [](int rate, const std::string& line, std::size_t channels) {
            std::string zeros;
            for (std::size_t c = 0; c < channels; ++c)
                zeros += c ? " 0" : "0";
            return std::to_string(rate) + " " + std::to_string(channels) + " 1 0\n" + line +
                   "\n0\nir.wav\n0\n" + zeros + "\n0\n";
        };
        const auto at_limit = parse_configuration_text(delays(2000, "8388608", 1), "t");
        require(at_limit.configuration.input_delays[0].frames == max_delay_frames,
                "a delay of exactly 16 Mi frames is accepted");
        rejection([&] { parse_configuration_text(delays(2000, "8388609", 1), "t"); },
                  "delay beyond 16 Mi frames");
        parse_configuration_text(delays(2000, "8388608 8388608 8388608 8388608", 4), "t");
        require(contains(rejection(
                             [&] {
                                 parse_configuration_text(
                                     delays(2000, "8388608 8388608 8388608 8388608 1", 5), "t");
                             },
                             "delay storage beyond 64 Mi frames"),
                         "total delay storage"),
                "total delay storage diagnostic");
    }
    // 64 Mi decoded samples: a file declaring two samples more is rejected from its
    // header, before any sample buffer is allocated. (Exactly 64 Mi would decode
    // 256 MiB, so the accepted side is covered by the identical comparison.)
    {
        // An even data size needs no RIFF pad byte.
        const auto frames = max_decoded_samples + 2;
        const auto big = dir / "declared-huge.wav";
        silent_u8_wave(big, frames);
        const auto started = std::chrono::steady_clock::now();
        require(contains(rejection([&] { load_configuration(big); }, "64 Mi + 2 samples"),
                         "64 Mi samples"),
                "decoded sample limit diagnostic");
        require(std::chrono::steady_clock::now() - started < std::chrono::seconds(5),
                "oversized IR rejected before decoding");
        fs::remove(big);
    }
    // 16 MiB of configuration text per resolution; shared sublists count each read.
    {
        std::string large = skip + "//";
        large.resize(1000000, 'x');
        for (int i = 0; i < 17; ++i)
            text_file(dir / ("large" + std::to_string(i) + ".cfg"), large);
        std::string sixteen, seventeen, shared;
        for (int i = 0; i < 16; ++i)
            sixteen += "large" + std::to_string(i) + ".cfg\n";
        seventeen = sixteen + "large16.cfg\n";
        for (int i = 0; i < 17; ++i)
            shared += "large0.cfg\n";
        text_file(dir / "sixteen.txt", sixteen + "match.cfg\n");
        text_file(dir / "seventeen.txt", seventeen + "match.cfg\n");
        text_file(dir / "shared.txt", shared + "match.cfg\n");
        require(load_configuration(dir / "sixteen.txt", 48000).sample_rate == 48000,
                "16 MB of text is accepted");
        for (const auto* name : {"seventeen.txt", "shared.txt"})
            require(contains(rejection([&] { load_configuration(dir / name, 48000); }, name),
                             "exceeds 16 MiB"),
                    "aggregate text limit diagnostic");
        InspectionOptions all;
        all.all_configurations = true;
        const auto report = inspect_configuration(dir / "shared.txt", all);
        require(!report.valid && report.diagnostics.back().code == "limit",
                "all-entry inspection shares the text budget");
    }
    // Each entry validated with --all-configurations gets the decode budget a
    // render would: two entries sharing an IR of more than half the limit pass.
    {
        silent_u8_wave(dir / "half.wav", max_decoded_samples / 2 + 2);
        text_file(dir / "half1.cfg", "48000 1 1 0\n0\n0\nhalf.wav\n0\n0\n0\n");
        text_file(dir / "half2.cfg", "48000 2 2 0\n0 0\n0 0\nhalf.wav\n0\n0\n0\n");
        text_file(dir / "halves.txt", "half1.cfg\nhalf2.cfg\n");
        InspectionOptions all;
        all.all_configurations = true;
        const auto report = inspect_configuration(dir / "halves.txt", all);
        require(report.valid && report.configurations.size() == 2,
                "the decode budget applies per validated entry");
        // One configuration naming the file twice decodes it once (PERF-6) but
        // charges both references, so it is still rejected, at the second.
        text_file(dir / "twice.cfg",
                  "48000 2 2 0\n0 0\n0 0\nhalf.wav\n0\n0\n0\nhalf.wav\n0\n1\n1\n");
        require(contains(rejection([&] { load_configuration(dir / "twice.cfg"); }, "twice.cfg"),
                         "twice.cfg:8:1: decoded impulse data exceeds 64 Mi samples"),
                "a file named twice is charged twice");
        fs::remove(dir / "half.wav");
        // Three references to a file of a third of the limit: the second fits
        // in what the first decode left, so only charging each reference
        // rejects the third, as the loader did when it decoded per reference.
        silent_u8_wave(dir / "third.wav", max_decoded_samples / 3 + 3); // Even: no pad byte.
        text_file(dir / "thirds.cfg", "48000 3 3 0\n0 0 0\n0 0 0\n"
                                      "third.wav\n0\n0\n0\nthird.wav\n0\n1\n1\n"
                                      "third.wav\n0\n2\n2\n");
        require(contains(rejection([&] { load_configuration(dir / "thirds.cfg"); }, "thirds.cfg"),
                         "thirds.cfg:12:1: decoded impulse data exceeds 64 Mi samples"),
                "every reference to a shared file is charged");
        fs::remove(dir / "third.wav");
    }
    // At most 256 diagnostics, then one truncation marker.
    {
        std::string list;
        for (int i = 0; i < 300; ++i)
            list += "absent" + std::to_string(i) + ".cfg\n";
        text_file(dir / "many.txt", list);
        InspectionOptions all;
        all.all_configurations = true;
        const auto report = inspect_configuration(dir / "many.txt", all);
        require(report.diagnostics.size() == 257 &&
                    report.diagnostics.back().code == "diagnostics-truncated" &&
                    contains(report.diagnostics.back().message, "44 further"),
                "diagnostic cap and marker");
        require(!report.valid, "dropped errors still invalidate the report");
    }
    // ROBUST-2: one --all-configurations check stops, with one error, before
    // the next entry once the entries checked have decoded the sample limit,
    // or before an entry that would take the reported paths past theirs; the
    // production limits are 1 Gi samples and 16384 paths. Each match.cfg
    // entry decodes one sample and reports one path.
    {
        std::string list;
        for (int i = 0; i < 5; ++i)
            list += "match.cfg\n";
        text_file(dir / "five.txt", list);
        InspectionOptions all;
        all.all_configurations = true;
        static_assert(max_inspected_samples == 16 * max_decoded_samples &&
                      max_inspected_paths == 4 * max_filter_paths &&
                      max_inspected_routes == 32 * max_routes);
        require(InspectionLimits{}.samples == max_inspected_samples &&
                    InspectionLimits{}.paths == max_inspected_paths &&
                    InspectionLimits{}.routes == max_inspected_routes,
                "the default inspection limits are the production ones");
        for (const auto& [limits, what] :
             {std::pair{InspectionLimits{4, max_inspected_paths}, "decoded"},
              std::pair{InspectionLimits{max_inspected_samples, 4}, "past 4"}}) {
            const auto report = detail::inspect_configuration(dir / "five.txt", all, limits);
            require(!report.valid && report.configurations.size() == 4 &&
                        report.traversal.size() == 6 && report.traversal.back().outcome == "failed",
                    std::string("an all-entry check stops at the fifth entry: ") + what);
            const auto& d = report.diagnostics.back();
            require(report.diagnostics.size() == 1 && d.code == "limit" &&
                        contains(d.message, what) && contains(d.message, "smaller lists") &&
                        d.include_chain.size() == 1 && d.include_chain[0].line == 5,
                    std::string("one located limit diagnostic: ") + what);
            require(
                contains(report.selection_reason, "incomplete: entries validated until a limit") &&
                    contains(d.message, "The check is incomplete: this entry and every entry "
                                        "after it were not checked."),
                "the selection reason and the limit error say the check is incomplete");
        }
        text_file(dir / "four.txt", "match.cfg\nmatch.cfg\nmatch.cfg\nmatch.cfg\n");
        for (const auto& limits :
             {InspectionLimits{4, max_inspected_paths}, InspectionLimits{max_inspected_samples, 4}})
            require(detail::inspect_configuration(dir / "four.txt", all, limits).valid,
                    "an all-entry check reaching a limit exactly passes");
        // The entry that crosses the sample limit is checked in full: with
        // three samples an entry and a limit of 4, the second runs (6
        // samples) and the third is stopped.
        {
            AudioWriter w(dir / "ir3.wav", {48000, 1},
                          OutputEncoding{Container::wav, SampleType::float32});
            const std::vector<float> three{1, 0.5F, 0.25F};
            w.write(three);
            w.close();
        }
        text_file(dir / "three.cfg", "48000 1 1 0\n0\n0\nir3.wav\n0\n0\n0\n");
        text_file(dir / "threes.txt", "three.cfg\nthree.cfg\nthree.cfg\n");
        const auto crossed =
            detail::inspect_configuration(dir / "threes.txt", all, {4, max_inspected_paths});
        require(!crossed.valid && crossed.configurations.size() == 2 &&
                    contains(crossed.diagnostics.back().message, "decoded 6 IR samples"),
                "the entry that crosses the sample limit is checked, the next stopped");
        // Routes count on their own (jrp's review of 7b4cb7a): one path can
        // have thousands, so a list of one-path entries with many routes made a
        // large report within the path limit. Each wide.cfg entry has one path
        // and five routes (one input, four outputs).
        text_file(dir / "wide.cfg", "48000 1 4 0\n0\n0 0 0 0\nir.wav\n0\n0\n0 1 2 3\n");
        text_file(dir / "wides.txt", "wide.cfg\nwide.cfg\nwide.cfg\nwide.cfg\nwide.cfg\n");
        const InspectionLimits twenty{max_inspected_samples, max_inspected_paths, 20};
        const auto wide = detail::inspect_configuration(dir / "wides.txt", all, twenty);
        require(!wide.valid && wide.configurations.size() == 4 && wide.diagnostics.size() == 1 &&
                    wide.diagnostics.back().code == "limit" &&
                    contains(wide.diagnostics.back().message, "routes reported past 20") &&
                    contains(wide.diagnostics.back().message, "The check is incomplete") &&
                    contains(wide.selection_reason, "incomplete:") &&
                    wide.diagnostics.back().include_chain[0].line == 5,
                "an all-entry check stops before the entry past the route limit");
        text_file(dir / "wides4.txt", "wide.cfg\nwide.cfg\nwide.cfg\nwide.cfg\n");
        require(detail::inspect_configuration(dir / "wides4.txt", all, twenty).valid,
                "an all-entry check reaching the route limit exactly passes");
        // The limit error survives the 256-diagnostic cap.
        std::string noisy;
        for (int i = 0; i < 300; ++i)
            noisy += "absent.cfg\n";
        noisy += "wide.cfg\nwide.cfg\n";
        text_file(dir / "noisy.txt", noisy);
        const auto capped = detail::inspect_configuration(
            dir / "noisy.txt", all, {max_inspected_samples, max_inspected_paths, 5});
        const auto has = [&](const char* code) {
            return std::any_of(capped.diagnostics.begin(), capped.diagnostics.end(),
                               [&](const auto& d) { return d.code == code; });
        };
        require(!capped.valid && capped.configurations.size() == 1 &&
                    has("diagnostics-truncated") && has("limit") &&
                    std::any_of(capped.diagnostics.begin(), capped.diagnostics.end(),
                                [](const auto& d) { return d.code == "limit"; }),
                "the limit error is kept past the diagnostic cap");
    }
    // ROBUST-2: a no-match message names at most ten of a list's rates.
    {
        std::string list;
        for (int i = 0; i < 12; ++i) {
            const auto name = "rate" + std::to_string(i) + ".cfg";
            text_file(dir / name, std::to_string(1000 + i) + " 1 1 0\n0\n0\nabsent.wav\n0\n0\n0\n");
            list += name + "\n";
        }
        text_file(dir / "rates.txt", list);
        const auto message =
            rejection([&] { load_configuration(dir / "rates.txt", 48000); }, "no rate matches");
        require(contains(message, "1000 Hz, 1001 Hz") &&
                    contains(message, "1009 Hz or one of "
                                      "the list's 2 other "
                                      "rates") &&
                    !contains(message, "1010 Hz"),
                "the rates named in a no-match message are bounded: " + message);
        list.erase(list.rfind("rate11.cfg"));
        text_file(dir / "rates11.txt", list);
        const auto eleven =
            rejection([&] { load_configuration(dir / "rates11.txt", 48000); }, "eleven rates");
        require(contains(eleven, "1009 Hz or the list's one other rate"),
                "one rate beyond the ten named is singular: " + eleven);
    }
    // 64 MiB of encoded host state.
    {
        std::vector<std::byte> state(max_host_state_bytes + 1);
        rejection([&] { decode_host_state(state); }, "host state beyond 64 MiB");
        state.resize(max_host_state_bytes);
        const auto message = rejection([&] { decode_host_state(state); }, "zeroed 64 MiB state");
        require(!contains(message, "exceeds limit"), "64 MiB state passes the size check");
    }
}
} // namespace

int main() {
    fs::path dir;
    try {
        dir = ::convolver::test::create_temp_folder("convolver-limits");
        run(dir);
        fs::remove_all(dir);
        std::cout << "limit tests passed\n";
    } catch (const std::exception& e) {
        std::error_code ec;
        fs::remove_all(dir, ec);
        std::cerr << e.what() << '\n';
        return 1;
    }
}
