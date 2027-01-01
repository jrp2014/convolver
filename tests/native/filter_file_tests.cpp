// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-9: a filter file chosen in a plug-in's window and refused, through
// read_filter_file() and HostFilter::reject() as the Audio Unit and LV2 call
// them. The short status text (the Status parameter, the window's first
// line and Copy diagnostics) must give the refused filter's own rate and
// counts, never "0 in, 0 out" (jrp's GarageBand run, 30 October 2026: a
// mono WAV refused on a stereo track read "the filter has 0 in, 0 out").
#include "advice.hpp"
#include "b_format.hpp"
#include "cases.hpp"
#include "chosen_file.hpp"
#include "convolver/host.hpp"
#include "convolver/io.hpp"
#include "file_stamp.hpp"
#include "filter_file.hpp"
#include "host_log.hpp"
#include "host_report.hpp"
#include "host_report_codec.hpp"
#include "require.hpp"
#include "sound_files.hpp"
#include "temp_path.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <vector>

namespace fs = std::filesystem;
using namespace convolver;
using convolver::test::b_format_wave;
namespace {
using ::convolver::test::rejects;
using ::convolver::test::require;
bool has(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}
void impulse(const fs::path& path, int rate, std::size_t channels) {
    AudioWriter writer(path, {rate, channels}, {Container::wav, SampleType::pcm16});
    std::vector<float> data(channels * 8, 0.f);
    for (std::size_t c = 0; c < channels; ++c)
        data[c] = .5f;
    writer.write(data);
    writer.close();
}
// A stereo filter playing, then `path` chosen for `host` and refused.
std::string refused(const fs::path& path, const HostLayout& host, HostFailureKind expected) {
    HostFilter filter;
    HostState playing;
    playing.configuration = Configuration{host.sample_rate, 2, 2, 0, {}, {}, {}};
    for (std::size_t ch = 0; ch < 2; ++ch)
        playing.configuration->paths.push_back({{1.f}, {{ch, 1}}, {{ch, 1}}});
    filter.load(std::move(playing), host);
    FilterFileFailure why;
    const auto text = detail::utf8_string(path);
    const auto name = detail::utf8_string(path.filename());
    HostRequest request{HostFilterSource::file, text, 0};
    request.kind = HostRequestKind::chosen_file;
    // EDGE-1: a list is read whole, and the control side refuses it when no
    // entry suits the host while a filter that suits it plays.
    if (auto next = read_filter_file(text, host, detail::libsndfile_files(), why)) {
        require(next->list || name.ends_with(".txt"), name + " was accepted");
        try {
            filter.load(std::move(*next), host, {}, request, nullptr,
                        HostLoadCheck::keep_unless_one_plays);
            require(false, name + " was accepted");
        } catch (const std::invalid_argument&) {
        }
        require(filter.rejection() && filter.rejection()->kind == expected,
                name + ": wrong failure kind");
    } else {
        require(why.kind == expected, name + ": wrong failure kind");
        require(has(why.message.problem, name), name + ": not named in " + why.message.problem);
        filter.reject(why.kind, why.message, request, why.filter());
    }
    const auto line = host_status(filter, host).text;
    std::cout << name << ": " << line << '\n';
    require(has(line, "Load failed, previous filter kept: "), "status: " + line);
    require(!has(line, "0 in, 0 out") && !has(line, " 0 Hz"), "unknown values shown: " + line);
    return line;
}
void run(const fs::path& dir) {
    const HostLayout stereo{44100, 2, 2};
    impulse(dir / "mono.wav", 44100, 1);
    impulse(dir / "three.wav", 44100, 3);
    impulse(dir / "fast.wav", 48000, 2);
    const auto channels = refused(dir / "three.wav", stereo, HostFailureKind::channels);
    require(has(channels, "the filter has 3 in, 3 out, the host 2 in, 2 out."),
            "channel counts: " + channels);
    const auto rate = refused(dir / "fast.wav", stereo, HostFailureKind::sample_rate);
    require(has(rate, "the filter is for 48000 Hz, the host runs at 44100 Hz."), "rate: " + rate);
    // DIAG-41: a file refused for the host's rate or channels carries the
    // settings its message names, the others 0, for HostFilter::reject():
    // the channels alone for three.wav, the rate alone for fast.wav.
    for (const auto& [file, named] : {std::pair{"three.wav", HostLayout{0, 2, 2}},
                                      std::pair{"fast.wav", HostLayout{44100, 0, 0}}}) {
        FilterFileFailure why;
        require(!read_filter_file((dir / file).string(), stereo, detail::libsndfile_files(), why) &&
                    why.host == named,
                std::string(file) + ": refused without the settings its message names");
    }
    // A file for another rate and other channels is explained with both, so
    // once the track becomes mono at the same rate the window says the two
    // channels were the host's then, not now (review of fdae668).
    {
        impulse(dir / "fast-odd.wav", 48000, 3);
        HostFilter filter(8);
        Configuration playing{44100, 2, 2, 0, {}, {}, {}};
        for (std::size_t ch = 0; ch < 2; ++ch)
            playing.paths.push_back({{1.f}, {{ch, 1}}, {{ch, 1}}});
        filter.load(HostState{playing}, stereo);
        FilterFileFailure why;
        const auto path = (dir / "fast-odd.wav").string();
        require(!read_filter_file(path, stereo, detail::libsndfile_files(), why) &&
                    why.kind == HostFailureKind::sample_rate,
                "a file for another rate and other channels was not refused for its rate");
        HostRequest request{HostFilterSource::file, path, 0};
        request.kind = HostRequestKind::chosen_file;
        filter.reject(why.kind, why.message, request, why.filter(), why.host);
        HostReportFacts facts;
        facts.format = "Test";
        facts.host = HostLayout{44100, 1, 1};
        facts.running = true;
        const auto report = host_report(filter, facts);
        require(!has(report.problem, "not 2") &&
                    has(report.problem, "is for 48000 Hz and has 3 inputs and 3 outputs") &&
                    has(report.problem, "ran at 44100 Hz and gave the plug-in 2 inputs and 2 "
                                        "outputs at the time") &&
                    report.cause.empty(),
                "a rate and channel refusal after the track became mono: " + report.problem +
                    " / " + report.cause);
        // And a rate change alone, which the message names too.
        facts.host = HostLayout{48000, 2, 2};
        const auto faster = host_report(filter, facts);
        require(has(faster.problem, "at the time"),
                "a rate and channel refusal after a rate change: " + faster.problem);
        // A file refused for its rate alone keeps its reason and cause when
        // only the channels change (review of 41182c7).
        FilterFileFailure rate_only;
        const auto fast = (dir / "fast.wav").string();
        require(!read_filter_file(fast, stereo, detail::libsndfile_files(), rate_only),
                "fast.wav accepted");
        HostRequest fast_request{HostFilterSource::file, fast, 0};
        fast_request.kind = HostRequestKind::chosen_file;
        filter.reject(rate_only.kind, rate_only.message, fast_request, rate_only.filter(),
                      rate_only.host);
        facts.host = stereo;
        const auto before = host_report(filter, facts);
        facts.host = HostLayout{44100, 1, 1};
        const auto mono = host_report(filter, facts);
        require(mono.problem == before.problem && !mono.cause.empty() &&
                    !has(mono.problem, "at the time"),
                "a rate refusal after only the channels changed: " + mono.problem);
    }
    // PLUG-25: a chosen file refused for its rate carries the agreed line in
    // its fix (decisions log, 8 November 2026); one refused for its channels
    // does not.
    {
        FilterFileFailure why;
        require(!read_filter_file((dir / "fast.wav").string(), stereo, detail::libsndfile_files(),
                                  why) &&
                    has(why.message.fix, "set the host's project or audio device to 48000 Hz. "
                                         "The host may play at a different rate from the one it "
                                         "exports at."),
                "chosen file's rate refusal without the playback-rate line: " + why.message.fix);
        require(!read_filter_file((dir / "three.wav").string(), stereo, detail::libsndfile_files(),
                                  why) &&
                    !has(why.message.fix, "exports at"),
                "chosen file's channel refusal names the playback rate: " + why.message.fix);
        // DIAG-39: a stereo .cfg chosen on a mono track: the stereo track
        // first, as GarageBand has no routing settings.
        {
            std::ofstream cfg(dir / "stereo.cfg");
            cfg << "44100 2 2 0\n0 0\n0 0\nmono.wav\n0\n0.0\n0.0\nmono.wav\n0\n1.1\n1.1\n";
        }
        require(!read_filter_file((dir / "stereo.cfg").string(), HostLayout{44100, 1, 1},
                                  detail::libsndfile_files(), why) &&
                    why.message.fix.rfind("Put Convolver on a stereo track, or load a "
                                          "configuration made for 1 input channel and 1 output "
                                          "channel",
                                          0) == 0 &&
                    has(why.message.note, "GarageBand uses one channel on a mono track.") &&
                    has(why.message.note, "track or routing settings for stereo input and output"),
                "a stereo .cfg on a mono track: " + why.message.fix + " / " + why.message.note);
    }

    // VST3-9: a host rate that is not whole hertz is kept exactly, and no
    // filter suits it, not even one for its whole part.
    HostLayout pulled{0, 2, 2};
    set_host_rate(pulled, 48000 / 1.001);
    require(pulled.sample_rate == 47952 && pulled.fractional_rate == 48000 / 1.001 &&
                host_rate_text(pulled) == "47952.04795 Hz",
            "a fractional rate not kept exactly");
    HostLayout rounded{0, 2, 2};
    set_host_rate(rounded, std::nextafter(48000.0, 49000.0));
    require(rounded.sample_rate == 48000 && rounded.fractional_rate == 0 &&
                host_rate_text(rounded) == "48000 Hz" && !same_rate(rounded, pulled),
            "floating-point rounding of 48000 Hz not taken as 48000 Hz");
    HostLayout nearby{0, 2, 2};
    set_host_rate(nearby, 48000.001);
    require(nearby.sample_rate == 48000 && nearby.fractional_rate == 48000.001 &&
                !same_rate(nearby, rounded),
            "48000.001 Hz taken as 48000 Hz");
    // Closer than ten digits show, but not rounding: never shown as 48000 Hz.
    HostLayout closest{0, 2, 2};
    set_host_rate(closest, 48000.000001);
    require(closest.fractional_rate != 0 && host_rate_text(closest) == "48000.000001 Hz",
            "a rate just above 48000 Hz shown as 48000 Hz: " + host_rate_text(closest));
    // The window's Sample rate fact shows the exact rate.
    {
        HostFilter empty;
        HostReportFacts facts;
        facts.host = pulled;
        const auto report = host_report(empty, facts);
        require(std::any_of(report.audio.begin(), report.audio.end(),
                            [](const HostFact& f) {
                                return f.label == "Host sample rate" && f.value == "47952.04795 Hz";
                            }),
                "the report's Sample rate fact is not the exact rate");
    }
    {
        FilterFileFailure why;
        require(!read_filter_file((dir / "fast.wav").string(), pulled, detail::libsndfile_files(),
                                  why) &&
                    why.kind == HostFailureKind::sample_rate &&
                    has(why.message.problem,
                        "the filter is for 48000 Hz, and the host runs at 47952.04795 Hz") &&
                    why.message.fix ==
                        "Set the host's project or audio device to 48000 Hz. The host may play at "
                        "a different rate from the one it exports at.",
                "a file at a fractional rate not refused with both rates");
        // DIAG-41: that message names the rate alone, so only a change of
        // rate makes it stale.
        require(why.host && why.host->sample_rate == pulled.sample_rate &&
                    why.host->fractional_rate == pulled.fractional_rate && why.host->inputs == 0 &&
                    why.host->outputs == 0,
                "a fractional rate refusal records the host's channels too");
        // A filter for the rate's whole part is refused when the file is
        // read, so it cannot slip in before the host is known (when a load
        // is not checked against the host).
        impulse(dir / "whole part.wav", 47952, 2);
        require(!read_filter_file((dir / "whole part.wav").string(), pulled,
                                  detail::libsndfile_files(), why) &&
                    why.kind == HostFailureKind::sample_rate && why.filter() &&
                    why.filter()->sample_rate == 47952 &&
                    has(why.message.problem,
                        "the filter is for 47952 Hz, and the host runs at 47952.04795 Hz"),
                "a filter for the whole part accepted at a fractional rate");
        HostFilter filter;
        filter.reject(why.kind, why.message, {HostFilterSource::file, "whole part.wav", 0},
                      why.filter());
        const auto line = host_status(filter, pulled).text;
        std::cout << "whole part.wav: " << line << '\n';
        require(has(line, "the filter is for 47952 Hz, the host runs at 47952.04795 Hz."),
                "status: " + line);
        // Its channels do not fit either: still a rate refusal, as no
        // filter fits the rate.
        impulse(dir / "whole part mono.wav", 47952, 1);
        require(!read_filter_file((dir / "whole part mono.wav").string(), pulled,
                                  detail::libsndfile_files(), why) &&
                    why.kind == HostFailureKind::sample_rate &&
                    why.message.fix ==
                        "Set the host's project or audio device to 47952 Hz. The host may play at "
                        "a different rate from the one it exports at.",
                "a mono filter for the whole part not refused for its rate");
    }

    // The full explanation speaks to someone in a host, not at a command
    // line (jrp's GarageBand run: it said to omit --output-channels).
    const auto explanation = [&](const fs::path& path, const HostLayout& host) {
        FilterFileFailure why;
        auto next = read_filter_file(path.string(), host, detail::libsndfile_files(), why);
        // EDGE-1: a list is read whole; the control side explains.
        if (next) {
            require(path.extension() == ".txt", path.filename().string() + " was accepted");
            HostFilter fresh;
            try {
                fresh.load(std::move(*next), host);
                require(false, path.filename().string() + " was accepted");
            } catch (const std::invalid_argument&) {
            }
            why.message = fresh.rejection()->message;
        }
        const auto text = detail::advice_text(why.message);
        std::cout << path.filename().string() << ", explained: " << text << "\n\n";
        require(!has(text, "--"), "command-line advice: " + text);
        return text;
    };
    // It names no window: the LV2 plug-in has none (review of 8177017).
    const auto three = explanation(dir / "three.wav", stereo);
    require(has(three, "Use an IR file with one channel per input channel (2), a four-channel "
                       "true-stereo file or one channel for all of them") &&
                !has(three, "window"),
            "the channel advice: " + three);
    require(has(explanation(dir / "fast.wav", stereo), "set the host's project or audio device"),
            "the rate advice names the host");
    {
        std::ofstream cfg(dir / "crossover.cfg");
        cfg << "44100 2 6 0\n0 0\n0 0 0 0 0 0\nmono.wav\n0\n0\n0\n";
    }
    require(has(explanation(dir / "crossover.cfg", stereo),
                "Give the plug-in 2 input channels and 6 output channels in the host's track or "
                "routing settings"),
            "the output-count advice names the host");
    {
        std::ofstream list(dir / "list.txt");
        list << "crossover.cfg\n";
    }
    require(has(explanation(dir / "list.txt", stereo), "in the host's track or routing settings"),
            "the list advice names the host");
    // A list's summary does not report one entry as "the filter": its
    // entries differ (review of 8177017). With an entry at the host's rate it
    // is refused for channels, otherwise for the rate.
    const HostLayout fast_stereo{48000, 2, 2};
    impulse(dir / "fast-three.wav", 48000, 3);
    {
        std::ofstream list(dir / "mixed.txt");
        list << "three.wav\nfast-three.wav\n";
    }
    const auto mixed = refused(dir / "mixed.txt", fast_stereo, HostFailureKind::channels);
    require(has(mixed, "no list entry fits the host's 2 in, 2 out.") && !has(mixed, "44100"),
            "list with an entry at the host's rate: " + mixed);
    {
        std::ofstream list(dir / "slow.txt");
        list << "mono.wav\n";
    }
    const auto slow = refused(dir / "slow.txt", fast_stereo, HostFailureKind::sample_rate);
    // A list keeping one entry is that filter alone.
    require(has(slow, "the filter is for 44100 Hz, the host runs at 48000 Hz.") &&
                !has(slow, "1 in"),
            "list with no entry at the host's rate: " + slow);

    // VST3-11: an accepted file gives every file it was read from, for the
    // window's watch; a refused one gives none.
    {
        std::ofstream cfg(dir / "stereo.cfg");
        cfg << "44100 2 2 0\n0 0\n0 0\nmono.wav\n0\n0\n0\nmono.wav\n0\n1\n1\n";
    }
    std::vector<std::string> files{"stale"};
    FilterFileFailure why;
    require(read_filter_file((dir / "stereo.cfg").string(), stereo, detail::libsndfile_files(), why,
                             &files)
                .has_value(),
            "stereo.cfg refused: " + detail::advice_text(why.message));
    const auto named = [&](const std::string& name) {
        return std::any_of(files.begin(), files.end(),
                           [&](const std::string& f) { return fs::path(f).filename() == name; });
    };
    require(!files.empty() && fs::path(files.front()).filename() == "stereo.cfg" &&
                named("mono.wav") && !named("stale"),
            "files read: " + std::to_string(files.size()));
    require(!read_filter_file((dir / "fast.wav").string(), stereo, detail::libsndfile_files(), why,
                              &files) &&
                files.empty(),
            "a refused file's files");
    // EDGE-1: a list gives the lists and configurations it visited and the
    // IRs they name. An entry no host would play (after another with the
    // same rate and channels) need not have its IRs installed, so a missing
    // one there stops nothing; one that some host would play must, or the
    // whole list is refused, naming the IR.
    {
        std::ofstream shadowed(dir / "shadowed-missing.cfg");
        shadowed << "44100 2 2 0\n0 0\n0 0\nnot-installed.wav\n0\n0\n0\n";
        std::ofstream fast(dir / "fast-missing.cfg");
        fast << "48000 2 2 0\n0 0\n0 0\nnot-installed.wav\n0\n0\n0\n";
        std::ofstream(dir / "watched.txt") << "stereo.cfg\nshadowed-missing.cfg\n";
        std::ofstream(dir / "missing.txt") << "fast-missing.cfg\nstereo.cfg\n";
    }
    require(read_filter_file((dir / "watched.txt").string(), stereo, detail::libsndfile_files(),
                             why, &files)
                .has_value(),
            "watched.txt refused: " + detail::advice_text(why.message));
    require(files.size() >= 4 && fs::path(files[0]).filename() == "watched.txt" &&
                fs::path(files[1]).filename() == "stereo.cfg" && named("mono.wav") &&
                named("shadowed-missing.cfg") && !named("not-installed.wav"),
            "a list's files: " + std::to_string(files.size()));
    require(!read_filter_file((dir / "missing.txt").string(), stereo, detail::libsndfile_files(),
                              why, &files) &&
                has(why.message.problem, "not-installed.wav") && files.empty(),
            "a list with a missing IR for an entry some host would play: " +
                detail::advice_text(why.message));

    // The command line keeps its own advice.
    const auto cli = rejects(
        [&] { load_configuration(dir / "crossover.cfg", ConfigurationSelection{44100, 2, 2}); },
        "crossover.cfg for 2 outputs");
    require(has(cli, "--output-channels"), "CLI advice: " + cli);

    // A rejection that carries no filter says only what is known.
    for (const auto kind : {HostFailureKind::channels, HostFailureKind::sample_rate}) {
        HostFilter filter;
        filter.reject(kind, {.problem = "unreadable"}, {});
        const auto line = host_status(filter, stereo).text;
        std::cout << "no filter carried: " << line << '\n';
        require(!has(line, "0 in, 0 out") && !has(line, " 0 Hz"), "unknown values shown: " + line);
        require(has(line, kind == HostFailureKind::channels ? "the host's 2 in, 2 out"
                                                            : "the host's 44100 Hz"),
                "the host's values: " + line);
    }
}

// PLUG-33: a chosen file follows the rule a preset follows (PLUG-23): the
// host's outputs exactly and at least the filter's inputs. REAPER gives the
// VST3 plug-in on a six-channel track 6 inputs, where the 2-in, 6-out
// crossover was refused when chosen, though its preset played.
void wider_bus(const fs::path& dir) {
    impulse(dir / "wide.wav", 44100, 1);
    const auto write = [&](const std::string& name, const std::string& text) {
        std::ofstream(dir / name) << text;
    };
    write("wide-1x6.cfg", "44100 1 6 0\n0\n0 0 0 0 0 0\nwide.wav\n0\n0\n0\n");
    write("wide-2x6.cfg", "44100 2 6 0\n0 0\n0 0 0 0 0 0\nwide.wav\n0\n1\n5\n");
    write("wide-6x6.cfg", "44100 6 6 0\n0 0 0 0 0 0\n0 0 0 0 0 0\nwide.wav\n0\n0\n0\n");
    impulse(dir / "wide48.wav", 48000, 1);
    write("wide-48k.cfg", "48000 2 6 0\n0 0\n0 0 0 0 0 0\nwide48.wav\n0\n0\n0\n");
    // Entries in list order: fewer inputs first, so order alone does not
    // decide; the entry for another rate is passed over.
    write("wide-fewer.txt", "wide-48k.cfg\nwide-1x6.cfg\nwide-2x6.cfg\n");
    write("wide-exact.txt", "wide-2x6.cfg\nwide-6x6.cfg\n");
    // EDGE-1: what plays for `host`: the file read as a plug-in reads it, a
    // list kept whole, then accepted by the control side for `host` as a
    // preset of it would be, which chooses a list's entry. `entry` is that
    // entry's label, or empty for a file that is not a list; `why` the
    // refusal, by the reader or the control side.
    struct Chosen {
        std::shared_ptr<const Configuration> filter;
        HostFailureKind kind = HostFailureKind::filter_file;
        std::string why, entry;
    };
    const auto chosen = [&](const std::string& name, const HostLayout& host) {
        Chosen result;
        FilterFileFailure why;
        std::vector<std::string> files{"stale"};
        auto state = read_filter_file(detail::utf8_string(dir / name), host,
                                      detail::libsndfile_files(), why, &files);
        if (!state) {
            result.kind = why.kind;
            result.why = detail::advice_text(why.message);
            require(why.kind != HostFailureKind::channels || name.find(".txt") == std::string::npos,
                    name + ": a list refused by the reader for the host's channels");
            return result;
        }
        require(!files.empty() && fs::path(files.front()).filename() == name &&
                    files.back() != "stale",
                name + ": files read");
        HostFilter filter;
        try {
            filter.load(std::move(*state), host);
        } catch (const std::invalid_argument& e) {
            result.kind = filter.rejection()->kind;
            result.why = e.what();
            return result;
        }
        result.filter = filter.filter();
        if (const auto* e = filter.list_entry())
            result.entry = e->label;
        return result;
    };
    // `entry`: the list entry that plays, or none for a file that is not a
    // list.
    const auto inputs = [&](const std::string& name, const HostLayout& host,
                            const std::string& entry = {}) {
        const auto c = chosen(name, host);
        require(c.filter != nullptr, name + " refused on a wider bus: " + c.why);
        require(c.entry == entry, name + ": the entry that plays is \"" + c.entry + "\"");
        require(c.filter->sample_rate == host.sample_rate &&
                    c.filter->output_channels == host.outputs,
                name + ": another rate or output count chosen");
        return c.filter->input_channels;
    };
    const HostLayout six{44100, 6, 6};
    require(inputs("wide-2x6.cfg", six) == 2, "the crossover on 6 inputs");
    require(inputs("wide-1x6.cfg", six) == 1, "a 1-in filter on 6 inputs");
    // A list: an exact entry comes first, then the most inputs below the
    // host's, whatever the order of the entries.
    // The entry is named so the log and the window can say which plays.
    require(inputs("wide-fewer.txt", six, "wide-2x6.cfg") == 2,
            "the list's 2-in entry not chosen on 6 inputs");
    require(inputs("wide-fewer.txt", HostLayout{44100, 2, 6}, "wide-2x6.cfg") == 2,
            "the exact 2-in entry");
    require(inputs("wide-fewer.txt", HostLayout{44100, 1, 6}, "wide-1x6.cfg") == 1,
            "the exact 1-in entry");
    require(inputs("wide-exact.txt", six, "wide-6x6.cfg") == 6,
            "an exact entry passed over for a smaller one");
    require(inputs("wide-exact.txt", HostLayout{44100, 4, 6}, "wide-2x6.cfg") == 2,
            "the 2-in entry on 4 inputs");
    // EDGE-3: the default routings come after PLUG-33, so a list that
    // played its entry for fewer inputs before plays it still: a mono entry
    // later in the list does not play on each channel instead.
    write("wide-1x1.cfg", "44100 1 1 0\n0\n0\nwide.wav\n0\n0\n0\n");
    write("wide-1x2.cfg", "44100 1 2 0\n0\n0 0\nwide.wav\n0\n0\n0\nwide.wav\n0\n0\n1\n");
    write("wide-mono-last.txt", "wide-1x2.cfg\nwide-1x1.cfg\n");
    write("wide-crossover-last.txt", "wide-1x1.cfg\nwide-2x6.cfg\n");
    require(inputs("wide-mono-last.txt", HostLayout{44100, 2, 2}, "wide-1x2.cfg") == 1,
            "the 1-in, 2-out entry passed over for a mono one on each channel");
    require(inputs("wide-crossover-last.txt", six, "wide-2x6.cfg") == 2,
            "the crossover passed over for a mono entry on each of 6 channels");
    // With no entry for fewer inputs, the mono entry plays on each channel.
    write("wide-mono-only.txt", "wide-48k.cfg\nwide-1x1.cfg\n");
    {
        const auto c = chosen("wide-mono-only.txt", HostLayout{44100, 2, 2});
        require(c.filter && c.filter->input_channels == 1 && c.filter->output_channels == 1 &&
                    c.entry == "wide-1x1.cfg",
                "a list's mono entry on 2 channels: " + c.why);
    }
    // Still refused as before: fewer inputs than the filter, other outputs,
    // another rate, and a rate that is not whole hertz.
    const auto refusal = [&](const std::string& name, const HostLayout& host,
                             HostFailureKind kind) {
        const auto c = chosen(name, host);
        require(!c.filter && c.kind == kind, name + " accepted where it does not fit");
    };
    refusal("wide-2x6.cfg", HostLayout{44100, 1, 6}, HostFailureKind::channels);
    refusal("wide-2x6.cfg", HostLayout{44100, 6, 8}, HostFailureKind::channels);
    refusal("wide-2x6.cfg", HostLayout{44100, 8, 2}, HostFailureKind::channels);
    refusal("wide-2x6.cfg", HostLayout{48000, 6, 6}, HostFailureKind::sample_rate);
    refusal("wide-fewer.txt", HostLayout{44100, 6, 2}, HostFailureKind::channels);
    HostLayout pulled{0, 6, 6};
    set_host_rate(pulled, 48000 / 1.001);
    refusal("wide-48k.cfg", pulled, HostFailureKind::sample_rate);
    refusal("wide-fewer.txt", pulled, HostFailureKind::sample_rate);
    // jrp (12 November 2026): the choice must be clear to the user. The log
    // and the window's reference lines name the entry.
    {
        FilterFileFailure why;
        HostRequest request{HostFilterSource::file, detail::utf8_string(dir / "wide-fewer.txt"), 0};
        auto state =
            read_filter_file(request.path, six, detail::libsndfile_files(), why, &request.files);
        require(state.has_value(), "wide-fewer.txt refused: " + detail::advice_text(why.message));
        HostFilter filter;
        filter.load(std::move(*state), six, {}, request);
        const auto line = loaded_line(filter, std::optional<HostLayout>(six));
        std::cout << "wider bus: " << line << '\n';
        require(has(line, "Loaded a configuration list keeping 3 entries; for the host's settings "
                          "it uses wide-2x6.cfg (the list's entry 3), a filter for 44100 Hz") &&
                    has(line, "Inputs 3–6 are ignored: the filter reads inputs 1–2."),
                "the log line does not explain the choice: " + line);
        HostReportFacts facts;
        facts.host = six;
        const auto report = host_report(filter, facts);
        require(std::any_of(report.reference.begin(), report.reference.end(),
                            [](const auto& fact) {
                                return fact.first == "List entry" &&
                                       fact.second ==
                                           "wide-2x6.cfg (entry 3; the list keeps 3 entries)";
                            }),
                "the window's reference lines do not name the list entry");
    }
    // The command line still selects exactly.
    const auto mismatch = rejects(
        [&] { load_configuration(dir / "wide-2x6.cfg", ConfigurationSelection{44100, 6, 6}); },
        "a 2-in filter for 6 inputs");
    require(has(mismatch, "2 input channels, not 6"), "CLI channel refusal: " + mismatch);
}

// Only a retained list knows that its entry came from a configuration.
// Check the same routes after reopening and when reusing a running filter.
void match_file_kind(const fs::path& dir) {
    const HostLayout stereo{48000, 2, 2};
    impulse(dir / "match.wav", 48000, 2);
    impulse(dir / "slow-match.wav", 44100, 2);
    std::ofstream(dir / "match.cfg")
        << "48000 2 2 0\n0 0\n0 0\nmatch.wav\n0\n0\n0\nmatch.wav\n1\n1\n1\n";
    std::ofstream(dir / "single.txt") << "match.cfg\n";
    std::ofstream(dir / "rates.txt") << "match.cfg\nslow-match.wav\n";
    HostFilter filter(8);
    for (const std::string name : {"match.wav", "match.cfg", "rates.txt", "single.txt"}) {
        FilterFileFailure why;
        const auto state = read_filter_file(detail::utf8_string(dir / name), stereo,
                                            detail::libsndfile_files(), why);
        require(state.has_value(), detail::advice_text(why.message));
        const double expected = name == "rates.txt" ? 0 : 6.0206;
        filter.load(*state, stereo);
        HostFilter reopened(8);
        reopened.load(decode_host_state(encode_host_state(*state)), stereo);
        for (const auto* f : {&filter, &reopened})
            require(std::abs(match_loudness_db(f->gains()) - expected) < .001,
                    name + ": wrong loudness correction");
    }
}

// ROBUST-31: change a source between selection and decoding, keeping the
// rate and channel counts the same. No timing or concurrent writer needed.
void list_changes(const fs::path& dir) {
    const auto list = dir / "changing-list.txt";
    const auto entry = dir / "changing.wav";
    const HostLayout stereo{48000, 2, 2};
    const auto changed = [&](const std::string& what, const auto& replace) {
        auto reader = detail::libsndfile_files();
        int passes = 0;
        reader.before_read = [&](const fs::path& path) {
            if (path.filename() == list.filename() && ++passes == 2)
                replace();
        };
        FilterFileFailure why;
        std::vector<std::string> files;
        const auto state = read_filter_file(detail::utf8_string(list), stereo, reader, why, &files);
        require(!state && files.empty() && why.kind == HostFailureKind::filter_file &&
                    has(why.message.problem, "configuration list changed while it was read"),
                what + ": expected a changed list refusal, got " +
                    detail::advice_text(why.message));
    };
    const auto stable = [&](std::size_t inputs) {
        FilterFileFailure why;
        const auto state =
            read_filter_file(detail::utf8_string(list), stereo, detail::libsndfile_files(), why);
        require(state && state->configuration && state->configuration->input_channels == inputs,
                "wrong routing for an unchanged list: " + detail::advice_text(why.message));
    };
    std::ofstream(list) << "changing.wav\n";
    impulse(entry, 48000, 4);
    stable(2);
    changed("B-format marking added", [&] { b_format_wave(entry); });
    stable(4);
    changed("B-format marking removed", [&] { impulse(entry, 48000, 4); });
    changed("IR file replaced by a configuration", [&] {
        std::ofstream(entry) << "48000 4 4 0\n0 0 0 0\n0 0 0 0\nmissing.wav\n0\n0\n0\n";
    });
    // The first entry wins every tie. Check the skipped entry too.
    impulse(entry, 48000, 4);
    impulse(dir / "other.wav", 48000, 4);
    std::ofstream(list) << "changing.wav\nchanging.wav\n";
    changed("skipped entry renamed", [&] { std::ofstream(list) << "changing.wav\nother.wav\n"; });
}

// EDGE-1 (jrp, 6 December 2026): a list's import keeps, in list order and
// counting into nested lists, each entry that some host at a rate it names
// with 1 to 16 inputs and outputs would play, and no other: not one after
// another with the same rate and channels (whose IR need not be there), nor
// one with more channels than a plug-in takes. A four-channel IR file that
// plays only as true stereo is kept for that. The control side then chooses
// among the entries kept what the whole list would give, each with its own
// figures, and a list imported again plays on with its history.
void list_import(const fs::path& dir) {
    impulse(dir / "imp48.wav", 48000, 1);
    impulse(dir / "imp44.wav", 44100, 1);
    impulse(dir / "imp-hall44.wav", 44100, 4);
    const auto write = [&](const std::string& name, const std::string& text) {
        std::ofstream(dir / name) << text;
    };
    write("imp-s48.cfg", "48000 2 2 0\n0 0\n0 0\nimp48.wav\n0\n0\n0\nimp48.wav\n0\n1\n1\n");
    write("imp-s48b.cfg", "48000 2 2 0\n0 0\n0 0\nnot-installed.wav\n0\n0\n0\n");
    write("imp-x48.cfg", "48000 2 6 0\n0 0\n0 0 0 0 0 0\nimp48.wav\n0\n0\n0\nimp48.wav\n0\n1\n5\n");
    write("imp-q44.cfg", "44100 4 4 0\n0 0 0 0\n0 0 0 0\nimp44.wav\n0\n0\n0\nimp44.wav\n0\n1\n1\n"
                         "imp44.wav\n0\n2\n2\nimp44.wav\n0\n3\n3\n");
    const auto write_16 = [&](const std::string& ir) {
        write("imp-16.cfg",
              "48000 2 16 0\n0 0\n0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\n" + ir + "\n0\n1\n15\n");
    };
    write_16("imp48.wav");
    write("imp-wide.cfg",
          "48000 1 17 0\n0\n0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0\nimp48.wav\n0\n0\n0\n");
    write("imp-inner.txt", "imp-x48.cfg\nimp-s48b.cfg\n");
    write("imp-list.txt",
          "imp-s48.cfg\nimp-inner.txt\nimp-q44.cfg\nimp-hall44.wav\nimp-wide.cfg\nimp-16.cfg\n");
    FilterFileFailure why;
    std::vector<std::string> files;
    auto state = read_filter_file((dir / "imp-list.txt").string(), std::nullopt,
                                  detail::libsndfile_files(), why, &files);
    require(state && state->list, "the list not imported: " + detail::advice_text(why.message));
    const auto& list = *state->list;
    std::string kept;
    for (const auto& e : list)
        kept += std::to_string(e.position) + ":" + e.label + (e.sound_file ? "(file)" : "") + " ";
    require(kept ==
                "1:imp-s48.cfg 2:imp-x48.cfg 4:imp-q44.cfg 5:imp-hall44.wav(file) 7:imp-16.cfg ",
            "the entries kept: " + kept);
    // What plays for each host: the entry, and how.
    HostFilter filter;
    const auto original_id = list_identity(list);
    filter.load(std::move(*state), std::nullopt);
    require(filter.saved_identity() == original_id,
            "load changed the list identity for mixed rates and a true-stereo candidate");
    const auto plays = [&](const HostLayout& host, const std::string& label, bool true_stereo) {
        auto start = filter.activation(host);
        require(!start.failure && start.entry && (*filter.list())[*start.entry].label == label &&
                    start.true_stereo == true_stereo,
                "at " + std::to_string(host.sample_rate) + " Hz, " + std::to_string(host.inputs) +
                    " in, " + std::to_string(host.outputs) + " out: not " + label);
        filter.activate(std::move(start));
        // EDGE-14: only an entry that is a sound file has a loudness to match,
        // whatever a .cfg's routes look like.
        auto own = filter_gains(*filter.filter());
        if (!filter.list_entry()->sound_file)
            own.level_db.reset();
        require(filter.list_entry()->label == label && filter.entry_true_stereo() == true_stereo &&
                    filter.gains() == own,
                label + ": not playing with its own figures");
    };
    plays(HostLayout{48000, 2, 2}, "imp-s48.cfg", false);
    plays(HostLayout{48000, 2, 16}, "imp-16.cfg", false);
    plays(HostLayout{48000, 2, 6}, "imp-x48.cfg", false);
    plays(HostLayout{48000, 6, 6}, "imp-x48.cfg", false); // PLUG-33's fewer inputs.
    plays(HostLayout{44100, 4, 4}, "imp-q44.cfg", false);
    plays(HostLayout{44100, 2, 2}, "imp-hall44.wav", true);
    require(true_stereo_routing(*filter.filter()), "the four-channel file not as true stereo");
    const auto mono = filter.activation(HostLayout{48000, 1, 1});
    require(mono.failure && mono.failure->list && mono.failure->kind == HostFailureKind::channels &&
                has(mono.failure->message.fix, "Give the plug-in 2 inputs and 2 outputs"),
            "a mono host with no entry for it");
    // Imported again for the same host, the entry that plays plays on.
    FilterFileFailure again_why;
    auto again = read_filter_file((dir / "imp-list.txt").string(), std::nullopt,
                                  detail::libsndfile_files(), again_why);
    plays(HostLayout{48000, 2, 2}, "imp-s48.cfg", false);
    std::optional<HostPlayback> installed;
    filter.load(std::move(*again), HostLayout{48000, 2, 2},
                [&](const HostPlayback& p) { installed = p; },
                {HostFilterSource::file, (dir / "imp-list.txt").string(), 0});
    require(installed && installed->held, "the same list imported again restarts its entry");
    // A stereo host still needs the IR of a newly reachable 16-output entry.
    write_16("missing-16.wav");
    require(!read_filter_file((dir / "imp-list.txt").string(), HostLayout{48000, 2, 2},
                              detail::libsndfile_files(), why) &&
                has(detail::advice_text(why.message), "missing-16.wav"),
            "an incomplete wide entry was silently lost: " + detail::advice_text(why.message));
    // A list with nothing a plug-in takes is refused, saying why.
    write("imp-none.txt", "imp-wide.cfg\n");
    require(!read_filter_file((dir / "imp-none.txt").string(), std::nullopt,
                              detail::libsndfile_files(), why) &&
                has(why.message.problem, "no entry plays with 1 to 16 inputs and outputs") &&
                has(why.message.cause, "imp-wide.cfg (configuration, 48000 Hz, 1 in, 17 out)"),
            "a list with no entry a plug-in takes: " + detail::advice_text(why.message));
    // DIAG-41: refused for the plug-in's limit, whatever the host: no host
    // settings, so a report never says the host's settings refused it.
    require(!read_filter_file((dir / "imp-none.txt").string(), HostLayout{48000, 2, 2},
                              detail::libsndfile_files(), why) &&
                why.kind == HostFailureKind::channels && !why.host,
            "a list refused for the plug-in's limit carries the host's settings");
    // ROBUST-18: with many such entries, the message names ten and counts the rest.
    std::string wide;
    for (int i = 0; i < 12; ++i)
        wide += "imp-wide.cfg\n";
    write("imp-wide-many.txt", wide);
    require(!read_filter_file((dir / "imp-wide-many.txt").string(), std::nullopt,
                              detail::libsndfile_files(), why) &&
                has(why.message.cause, "imp-wide.cfg (configuration, 48000 Hz, 1 in, 17 out); "
                                       "and 2 more.") &&
                why.message.cause.find("17 out); imp-wide.cfg") != std::string::npos &&
                why.message.cause.size() < 1000,
            "twelve entries no plug-in takes: " + detail::advice_text(why.message));
    // More than 256 entries kept: refused, saying how many.
    std::string many;
    for (int rate = 8000; rate < 8000 + 257; ++rate) {
        const auto name = "imp-rate" + std::to_string(rate) + ".wav";
        impulse(dir / name, rate, 1);
        many += name + "\n";
    }
    write("imp-many.txt", many);
    require(!read_filter_file((dir / "imp-many.txt").string(), std::nullopt,
                              detail::libsndfile_files(), why) &&
                has(why.message.problem, "the list keeps 257 entries, more than a plug-in saves"),
            "a list keeping 257 entries: " + detail::advice_text(why.message));
    // ROBUST-18: a list a saved state could not hold, which decoding and
    // importing never give but an adapter could build, is refused before
    // any entry is read: an entry marked as an IR file that is not shaped
    // as one read as it is, an entry without a filter, one entry or none,
    // and (PERF-84: a list not decoded is still validated in full) an
    // entry with a nonfinite tap, one routed to a channel it lacks, and one
    // delayed past the engine's limit. The filter playing before stays.
    Configuration odd{44100, 4, 4, 0, {}, {}, {}};
    for (std::size_t c = 0; c < 5; ++c)
        odd.paths.push_back({{1.f}, {{c % 4, 1.f}}, {{c % 4, 1.f}}});
    const auto mono_filter = std::make_shared<const Configuration>(
        Configuration{48000, 1, 1, 0, {}, {}, {{{1.f}, {{0, 1.f}}, {{0, 1.f}}}}});
    const HostListEntry second{2, false, false, "b.cfg", mono_filter};
    const auto invalid = [&](auto&& change) {
        auto c = *mono_filter;
        change(c);
        return HostList{{1, false, false, "a.cfg", std::make_shared<const Configuration>(c)},
                        second};
    };
    const std::vector<std::pair<std::string, HostList>> damaged{
        {"an entry with a nonfinite tap", invalid([](Configuration& c) {
             c.paths[0].impulse[0] = std::numeric_limits<float>::quiet_NaN();
         })},
        {"an entry routed to a missing channel",
         invalid([](Configuration& c) { c.paths[0].outputs[0].channel = 1; })},
        {"an entry delayed past the engine's limit",
         invalid([](Configuration& c) { c.input_delays = {max_engine_delay_frames + 1}; })},
        {"an odd IR-file entry",
         {{1, true, false, "odd.wav", std::make_shared<const Configuration>(odd)}, second}},
        {"an entry without a filter", {{1, false, false, "a.cfg", nullptr}, second}},
        {"one entry", {second}},
        {"no entries", {}}};
    for (const auto& [what, entries] : damaged) {
        HostFilter holding;
        HostState before;
        before.configuration = *mono_filter;
        holding.load(std::move(before), std::nullopt, {}, {}, nullptr,
                     HostLoadCheck::keep_until_suited);
        HostState damaged_state;
        damaged_state.list = std::make_shared<const HostList>(entries);
        bool refused = false;
        try {
            holding.load(std::move(damaged_state), HostLayout{44100, 2, 2}, {}, {}, nullptr,
                         HostLoadCheck::keep_until_suited);
        } catch (const std::invalid_argument&) {
            refused = true;
        }
        require(refused && holding.rejection() &&
                    holding.rejection()->kind == HostFailureKind::state_unreadable &&
                    has(holding.rejection()->message.problem, "the list of filters is damaged") &&
                    !holding.list() && holding.filter() && holding.filter()->sample_rate == 48000,
                "a list with " + what +
                    " was not refused as damaged, or the filter before did "
                    "not stay");
    }
}

// PLUG-91: an entry's label, the window's List entry, is its file name, with
// as many of its folders as tell it from another entry's file of the same
// name, as formats.txt's stereo/filter.cfg and crossover/filter.cfg.
void list_labels(const fs::path& dir) {
    const auto at = [&](const fs::path& folder, const std::string& name, int rate) {
        fs::create_directories(dir / folder);
        const auto wav = "labels-" + std::to_string(rate) + ".wav";
        impulse(dir / folder / wav, rate, 1);
        std::ofstream(dir / folder / name) << rate << " 1 1 0\n0\n0\n" << wav << "\n0\n0\n0\n";
    };
    at("labels/stereo", "filter.cfg", 44100);
    at("labels/crossover", "filter.cfg", 48000);
    at("labels/list", "solo.cfg", 88200);
    at("labels/deep/one", "same.cfg", 96000);
    at("labels/two/one", "same.cfg", 192000);
    std::ofstream list(dir / "labels/list/labels.txt");
    list << "../stereo/filter.cfg\n../crossover/filter.cfg\nsolo.cfg\n../deep/one/same.cfg\n"
            "../two/one/same.cfg\n";
    std::string expected = "stereo/filter.cfg crossover/filter.cfg solo.cfg deep/one/same.cfg "
                           "two/one/same.cfg ";
    std::size_t kept = 5;
#ifndef _WIN32 // Windows refuses paths this long (MAX_PATH).
    // A folder that would take the label past 255 bytes: the file name alone.
    const std::string wide_a(250, 'a'), wide_b(250, 'b');
    at("labels/" + wide_a, "long.cfg", 32000);
    at("labels/" + wide_b, "long.cfg", 24000);
    list << "../" << wide_a << "/long.cfg\n../" << wide_b << "/long.cfg\n";
    expected += "long.cfg long.cfg ";
    kept = 7;
#endif
    list.close();
    FilterFileFailure why;
    auto state = read_filter_file((dir / "labels/list/labels.txt").string(), std::nullopt,
                                  detail::libsndfile_files(), why);
    require(state && state->list, "the list not imported: " + detail::advice_text(why.message));
    std::string labels;
    for (const auto& e : *state->list)
        labels += e.label + " ";
    require(labels == expected, "the labels: " + labels);
    // The window names the entry that plays by its label.
    HostFilter filter;
    filter.load(std::move(*state), std::nullopt);
    auto start = filter.activation(HostLayout{48000, 1, 1});
    require(!start.failure, "the 48 kHz entry refused");
    filter.activate(std::move(start));
    HostReportFacts facts;
    facts.format = "Labels #1";
    facts.host = HostLayout{48000, 1, 1};
    facts.max_frames = 64;
    facts.running = true;
    const auto report = host_report(filter, facts);
    const auto shown =
        "crossover/filter.cfg (entry 2; the list keeps " + std::to_string(kept) + " entries)";
    require(std::any_of(report.reference.begin(), report.reference.end(),
                        [&](const auto& fact) {
                            return fact.first == "List entry" && fact.second == shown;
                        }),
            "the window's List entry does not name the folder");
}

// DIAG-7: a name with characters from no single Windows ANSI code page
// (Greek, Cyrillic and Chinese), passed as UTF-8 as every window passes it.
// On Windows, path::string() throws for such a name and path(std::string)
// misreads it, so before DIAG-7 these failed there with a conversion error.
void non_ansi_names(const fs::path& dir) {
    const std::string name = "\xce\xa9\xd0\x96\xe6\xbf\xbe"; // Omega, Zhe, a CJK character.
    const auto folder = dir / detail::utf8_path(name);
    fs::create_directory(folder);
    const HostLayout stereo{44100, 2, 2};
    // An IR file loads directly; a .cfg naming an IR whose extension holds
    // such characters loads too (raw_filter_name() reads every IR's extension).
    impulse(folder / detail::utf8_path(name + ".wav"), 44100, 2);
    impulse(folder / detail::utf8_path("ir." + name), 44100, 2);
    {
        std::ofstream cfg(folder / detail::utf8_path(name + ".cfg"), std::ios::binary);
        cfg << "44100 2 2 0\n0 0\n0 0\nir." << name << "\n0\n0\n0\nir." << name << "\n1\n1\n1\n";
    }
    for (const auto& file : {name + ".wav", name + ".cfg"}) {
        const auto text = detail::utf8_string(folder / detail::utf8_path(file));
        FilterFileFailure why;
        std::vector<std::string> files;
        const auto next = read_filter_file(text, stereo, detail::libsndfile_files(), why, &files);
        require(next.has_value(), file + " was refused: " + why.message.problem);
        require(!files.empty() && has(files.front(), name) && has(files.back(), name),
                file + ": the files read are not named in UTF-8");
    }
    // Refusals name the file in UTF-8: a filter for other channels, and a
    // damaged WAV (the header inspection's message).
    impulse(folder / detail::utf8_path(name + "-three.wav"), 44100, 3);
    refused(folder / detail::utf8_path(name + "-three.wav"), stereo, HostFailureKind::channels);
    {
        const auto whole = folder / detail::utf8_path(name + ".wav");
        const auto cut = folder / detail::utf8_path(name + "-cut.wav");
        fs::copy_file(whole, cut);
        fs::resize_file(cut, fs::file_size(whole) - 6);
        FilterFileFailure why;
        const auto next =
            read_filter_file(detail::utf8_string(cut), stereo, detail::libsndfile_files(), why);
        // DIAG-6: with the reader's reason, not "neither a configuration".
        require(!next && has(why.message.problem, name + "-cut.wav") &&
                    has(why.message.problem, "RIFF/WAVE"),
                "a damaged file with a non-ANSI name: " + why.message.problem);
    }
}
// PLUG-27: the host may give placeholder settings before playback.
// Read the filter and its source files now and check the layout at start.
void before_host_settles(const fs::path& dir) {
    impulse(dir / "early.wav", 48000, 1);
    impulse(dir / "early-slow.wav", 44100, 1);
    {
        std::ofstream cfg(dir / "early.cfg");
        cfg << "48000 2 2 0\n0 0\n0 0\nearly.wav\n0\n0\n0\nearly.wav\n0\n1\n1\n";
        std::ofstream slow(dir / "early-slow.cfg");
        slow << "44100 2 2 0\n0 0\n0 0\nearly-slow.wav\n0\n0\n0\nearly-slow.wav\n0\n1\n1\n";
        std::ofstream list(dir / "early-list.txt");
        list << "early-slow.cfg\nearly.cfg\n";
    }
    std::vector<std::string> files;
    FilterFileFailure why;
    auto cfg = read_filter_file((dir / "early.cfg").string(), std::nullopt,
                                detail::libsndfile_files(), why, &files);
    require(cfg && cfg->configuration && cfg->configuration->sample_rate == 48000 &&
                cfg->configuration->input_channels == 2 && cfg->configuration->output_channels == 2,
            "a single .cfg not read as it is: " + detail::advice_text(why.message));
    require(files.size() >= 2 && fs::path(files[0]).filename() == "early.cfg" &&
                fs::path(files.back()).filename() == "early.wav",
            "a single .cfg's files: " + std::to_string(files.size()));
    auto wav = read_filter_file((dir / "early.wav").string(), std::nullopt,
                                detail::libsndfile_files(), why, &files);
    require(wav && wav->configuration && wav->configuration->sample_rate == 48000 &&
                wav->configuration->input_channels == 1,
            "an IR file not read as it is: " + detail::advice_text(why.message));
    // EDGE-1 (jrp, 6 December 2026): a list is kept whole whatever the host
    // says, before any start, while the host plays or not, and the control
    // side chooses its entry for each start: no list waits for the host's
    // settings any more (PLUG-40's retry is gone).
    const HostLayout started{48000, 2, 2};
    for (const auto& host : {std::optional<HostLayout>(), std::optional<HostLayout>(started)})
        for (const bool settled : {true, false}) {
            files = {"stale"};
            auto list = read_filter_file((dir / "early-list.txt").string(), host,
                                         detail::libsndfile_files(), why, &files, settled);
            require(list && list->list && list->list->size() == 2 && !list->configuration &&
                        (*list->list)[0].label == "early-slow.cfg" &&
                        (*list->list)[0].position == 1 && (*list->list)[1].position == 2 &&
                        !(*list->list)[1].sound_file,
                    "a list not kept whole: " + detail::advice_text(why.message));
            require(files.size() >= 3 && fs::path(files.front()).filename() == "early-list.txt",
                    "a list's files");
            HostFilter filter;
            filter.load(std::move(*list), std::nullopt);
            require(filter.activation(started).playback.filter->sample_rate == 48000 &&
                        filter.activation(HostLayout{44100, 2, 2}).playback.filter->sample_rate ==
                            44100,
                    "a start does not choose the list's entry for its rate");
        }
    // ... while a single filter for another rate is read as it is, to be
    // kept and checked when the host starts, unless the host is playing.
    auto slow = read_filter_file((dir / "early-slow.cfg").string(), started,
                                 detail::libsndfile_files(), why, nullptr, false);
    require(slow && slow->configuration && slow->configuration->sample_rate == 44100,
            "a single filter for another rate refused while the host is not playing");
    require(!read_filter_file((dir / "early-slow.cfg").string(), started,
                              detail::libsndfile_files(), why) &&
                why.kind == HostFailureKind::sample_rate,
            "a single filter for another rate accepted while the host plays");
    // A list whose import keeps one entry is that filter alone (versions 1
    // to 5 still save it).
    {
        std::ofstream list(dir / "early-48k.txt");
        list << "early.cfg\n";
    }
    auto one = read_filter_file((dir / "early-48k.txt").string(), HostLayout{44100, 2, 2},
                                detail::libsndfile_files(), why);
    require(one && !one->list && one->configuration && one->configuration->sample_rate == 48000,
            "a list keeping one entry: " + detail::advice_text(why.message));
    // Something that is not a filter is refused as before, naming the file.
    {
        std::ofstream junk(dir / "early-junk.cfg");
        junk << "not a configuration\n";
    }
    require(!read_filter_file((dir / "early-junk.cfg").string(), std::nullopt,
                              detail::libsndfile_files(), why) &&
                has(why.message.problem, "early-junk.cfg"),
            "an unreadable file: " + detail::advice_text(why.message));
}
// Whether a processor for two channels plays the mono 0.5 tap of each.wav
// on each, when `playback` builds it, replaces what it played, or is
// prepared and published in its place (PLUG-57: each lays the filter out):
// 1 and 2 in give 0.5 and 1 out, where one channel's input reaching the
// other, or a channel left unfiltered, would differ.
enum class Reached { built, replaced, prepared };
bool plays_each_channel(const HostPlayback& playback, Reached how) {
    constexpr std::size_t frames = 64;
    const auto stereo = filter_playback(Configuration{
        48000, 2, 2, 0, {}, {}, {{{1.f}, {{0, 1}}, {{0, 1}}}, {{1.f}, {{1, 1}}, {{1, 1}}}}});
    HostProcessor processor(how == Reached::built ? playback : stereo, frames);
    if (how == Reached::replaced)
        processor.replace(playback);
    else if (how == Reached::prepared)
        processor.publish(processor.prepare(playback));
    std::vector<float> left(frames, 1.f), right(frames, 2.f), out_left(frames), out_right(frames);
    const std::array<const float*, 2> in{left.data(), right.data()};
    const std::array<float*, 2> out{out_left.data(), out_right.data()};
    for (std::size_t done = 0; done < 2 * processor.latency_frames() + 8192; done += frames)
        if (!processor.process(in, out, frames))
            return false;
    return out_left.back() == .5f && out_right.back() == 1.f;
}
bool plays_each_channel(const HostPlayback& playback) {
    return plays_each_channel(playback, Reached::built) &&
           plays_each_channel(playback, Reached::replaced) &&
           plays_each_channel(playback, Reached::prepared);
}
// EDGE-3 (jrp, 25 November 2026): a mono IR file on a stereo track plays on
// each channel, kept as it is so that it suits a mono track too; a
// four-channel one plays as true stereo, read so whenever the host's two
// channels are known, also while it is not playing.
void default_layouts(const fs::path& dir) {
    const HostLayout stereo{48000, 2, 2}, mono{48000, 1, 1};
    impulse(dir / "each.wav", 48000, 1);
    impulse(dir / "hall.wav", 48000, 4);
    const auto fact = [](const HostReport& report, const std::string& label) {
        for (const auto& f : report.audio)
            if (f.label == label)
                return f;
        return HostFact{};
    };
    for (const bool settled : {true, false}) {
        FilterFileFailure why;
        auto state = read_filter_file((dir / "each.wav").string(), stereo,
                                      detail::libsndfile_files(), why, nullptr, settled);
        require(state && state->configuration && state->configuration->input_channels == 1 &&
                    state->configuration->output_channels == 1,
                "a mono IR file on a stereo track not kept as it is: " +
                    detail::advice_text(why.message));
        HostFilter filter;
        std::optional<HostPlayback> installed;
        filter.load(std::move(*state), stereo, [&](const HostPlayback& p) { installed = p; },
                    {HostFilterSource::file, (dir / "each.wav").string(), 0});
        // PLUG-57: what plays shares the mono filter, laid out on each
        // channel only by the processor built from it.
        require(installed && installed->filter == filter.filter() && installed->each_channel == 2 &&
                    plays_each_channel(*installed),
                "the mono filter installed on a stereo track is not on each channel");
        require(filter.filter()->input_channels == 1, "the saved filter is not the mono one");
        const auto played = filter.activation(stereo);
        require(!played.failure && played.playback.filter == filter.filter() &&
                    plays_each_channel(played.playback),
                "a start on a stereo track does not play the mono filter on each channel");
        const auto one = filter.activation(mono);
        require(!one.failure && one.playback.filter->input_channels == 1 &&
                    !one.playback.each_channel,
                "the mono filter does not play as it is on a mono track");
        const auto status = host_status(filter, stereo).text;
        require(has(status, "Filter loaded: 48000 Hz, 1 in, 1 out; on each of 2 channels."),
                "status: " + status);
        HostReportFacts facts;
        facts.host = stereo;
        const auto routing = fact(host_report(filter, facts), "Routing");
        require(routing.value == "In 1 → Out 1, In 2 → Out 2" &&
                    routing.note == "(mono filter on each channel)",
                "routing: " + routing.value + " " + routing.note);
        const auto host_channels = fact(host_report(filter, facts), "Host channels");
        require(host_channels.note.empty(), "an input reported ignored: " + host_channels.note);
        const auto line = loaded_line(filter, std::optional<HostLayout>(stereo));
        require(has(line, "it plays on each of the host's 2 channels"), "log: " + line);
    }
    // True stereo, once the host's channels are known (settled or not).
    for (const bool settled : {true, false}) {
        FilterFileFailure why;
        auto state = read_filter_file((dir / "hall.wav").string(), stereo,
                                      detail::libsndfile_files(), why, nullptr, settled);
        require(state && state->configuration && state->configuration->input_channels == 2 &&
                    state->configuration->paths.size() == 4 &&
                    true_stereo_routing(*state->configuration),
                "a four-channel IR file not read as true stereo: " +
                    detail::advice_text(why.message));
        HostFilter filter;
        filter.load(std::move(*state), stereo);
        const auto status = host_status(filter, stereo).text;
        require(has(status, "2 in, 2 out; true stereo."), "status: " + status);
        HostReportFacts facts;
        facts.host = stereo;
        require(fact(host_report(filter, facts), "Routing").note == "(true stereo)",
                "the true-stereo routing not named");
    }
    // On four channels it filters each channel; before any start it is read
    // as it is, and a stereo start says to choose it again.
    {
        FilterFileFailure why;
        auto quad = read_filter_file((dir / "hall.wav").string(), HostLayout{48000, 4, 4},
                                     detail::libsndfile_files(), why);
        require(quad && quad->configuration->input_channels == 4 &&
                    !true_stereo_routing(*quad->configuration),
                "a four-channel IR file on four channels not read as it is");
        auto early = read_filter_file((dir / "hall.wav").string(), std::nullopt,
                                      detail::libsndfile_files(), why);
        require(early && early->configuration->input_channels == 4,
                "a four-channel IR file before the host's channels not read as it is");
        HostFilter filter;
        filter.load(std::move(*early), std::nullopt);
        const auto start = filter.activation(stereo);
        require(start.failure && has(start.failure->message.note, "choose it again"),
                "a four-channel file read before the host started gives no advice");
    }
    // jrp's review of a404df0: a B-format file chosen on a stereo host is
    // refused with its reason, whether the host plays or not and whether or
    // not a filter that suits it plays (PLUG-42 keeps other unsuited files),
    // never kept as four channels.
    b_format_wave(dir / "b-format.wav");
    for (const bool settled : {true, false})
        for (const bool keep : {true, false}) {
            FilterFileFailure why;
            const auto state =
                read_filter_file((dir / "b-format.wav").string(), stereo,
                                 detail::libsndfile_files(), why, nullptr, settled, keep);
            const auto text = detail::advice_text(why.message);
            require(!state && has(text, "Ambisonics B-format") && !why.carried &&
                        why.kind == HostFailureKind::channels,
                    "a B-format file on a stereo host, settled " + std::to_string(settled) +
                        ", keep " + std::to_string(keep) +
                        ", not refused with its reason: " + text);
        }
    // Where true stereo could not apply (2 in, 6 out), it is any four-channel
    // file: kept as it is while the host is stopped (review of a044d1d).
    {
        FilterFileFailure why;
        const auto kept = read_filter_file((dir / "b-format.wav").string(), HostLayout{48000, 2, 6},
                                           detail::libsndfile_files(), why, nullptr, false);
        require(kept && kept->configuration->input_channels == 4,
                "a B-format file on a stopped 2-in, 6-out host not kept as it is: " +
                    detail::advice_text(why.message));
    }
}
// An edit after resolution but before the IR opens must not become the
// baseline, even if the loader visits a dependency again.
void load_stamps(const fs::path& dir) {
    const auto list = dir / "watched-list.txt";
    const auto cfg = dir / "watched.cfg";
    const auto wav = dir / "watched.wav";
    std::ofstream(list) << "watched.cfg\n";
    std::ofstream(cfg) << "48000 1 1 0\n0\n0\nwatched.wav\n0\n0\n0\n";
    impulse(wav, 48000, 1);
    const std::vector<HostFileStamp> expected{detail::file_stamp(list), detail::file_stamp(cfg),
                                              detail::file_stamp(wav)};
    auto reader = detail::libsndfile_files();
    reader.open = [](const fs::path& path) {
        if (path.filename() == "watched.wav")
            fs::last_write_time(path, fs::last_write_time(path) + std::chrono::minutes(1));
        return detail::libsndfile_files().open(path);
    };
    auto chosen = read_chosen_request(detail::utf8_string(list), {}, reader);
    require(chosen.state && detail::file_stamp(wav) != expected.back(),
            "did not edit the IR during loading: " + detail::advice_text(chosen.failure.message));
    HostFilter filter;
    filter.load(std::move(*chosen.state), HostLayout{48000, 1, 1}, {}, chosen.request);
    const auto report = decode_report(encode_report(host_report(filter, HostReportFacts{})));
    require(report && report->filter_request && report->filter_stamps == expected,
            "window lost the original list, configuration or IR stamp");

    // A file dated before 1970 has no date to show, and a new date is still seen.
    // 1970 on the file clock, near enough: the libraries differ in how they convert.
    const auto start =
        fs::file_time_type::clock::now() - std::chrono::duration_cast<fs::file_time_type::duration>(
                                               std::chrono::system_clock::now().time_since_epoch());
    fs::last_write_time(wav, start - std::chrono::hours(48));
    const auto older = detail::file_stamp(wav);
    fs::last_write_time(wav, start - std::chrono::hours(24));
    const auto old = detail::file_stamp(wav);
    require(detail::modified_seconds(old) < 0 && old != older, "a file dated before 1970");
}

// PERF-63: with the host's channels settled, a single filter file is
// opened once, whether it plays as it is, by a default routing (a mono IR
// file on a stereo track, a four-channel one as true stereo) or is refused;
// it was opened twice before, an exact match then the default routings or
// PLUG-33's fewer inputs. The same layout is chosen as before. A list still
// reads its entries in the order that keeps PLUG-33's fewer inputs before
// the default routings.
std::vector<fs::path> sound_files_opened;
std::unique_ptr<detail::SoundFile> counted_open(const fs::path& path) {
    sound_files_opened.push_back(path.filename());
    return detail::libsndfile_files().open(path);
}
void single_read(const fs::path& dir) {
    const detail::SoundFiles counting{counted_open, detail::libsndfile_files().open_raw,
                                      detail::libsndfile_files().recognised};
    impulse(dir / "once-mono.wav", 48000, 1);
    impulse(dir / "once-stereo.wav", 48000, 2);
    impulse(dir / "once-three.wav", 48000, 3);
    impulse(dir / "once-hall.wav", 48000, 4);
    b_format_wave(dir / "once-b-format.wav");
    const HostLayout stereo{48000, 2, 2};
    struct Read {
        std::optional<HostState> state;
        FilterFileFailure why;
        std::vector<fs::path> opened;
        [[nodiscard]] std::size_t times(const std::string& name) const {
            return static_cast<std::size_t>(std::count(opened.begin(), opened.end(), name));
        }
    };
    const auto read = [&](const std::string& name, const HostLayout& host) {
        Read r;
        sound_files_opened.clear();
        r.state = read_filter_file(detail::utf8_string(dir / name), host, counting, r.why);
        r.opened = sound_files_opened;
        return r;
    };
    const auto once = [&](const std::string& name, const HostLayout& host) {
        auto r = read(name, host);
        require(r.opened.size() == 1,
                name + " opened " + std::to_string(r.opened.size()) + " times");
        return r;
    };
    const auto exact = once("once-stereo.wav", stereo);
    require(exact.state && exact.state->configuration->input_channels == 2, "a stereo IR refused");
    const auto mono = once("once-mono.wav", stereo);
    require(mono.state && mono.state->configuration->input_channels == 1 &&
                mono.state->configuration->output_channels == 1,
            "a mono IR file on a stereo track not kept as it is");
    // PLUG-33's fewer inputs: a mono IR file on a 2-in, 1-out bus, and a
    // 1-in, 2-out configuration on a stereo track, whose file is visited
    // once and its IR read for its two paths.
    const auto narrow = once("once-mono.wav", HostLayout{48000, 2, 1});
    require(narrow.state && narrow.state->configuration->input_channels == 1 &&
                narrow.state->configuration->output_channels == 1,
            "a mono IR file on a 2-in, 1-out bus refused: " +
                detail::advice_text(narrow.why.message));
    std::ofstream(dir / "once-1x2.cfg") << "48000 1 2 0\n0\n0 0\nonce-mono.wav\n0\n0\n0\n"
                                           "once-mono.wav\n0\n0\n1\n";
    const auto wide = read("once-1x2.cfg", stereo);
    require(wide.state && wide.state->configuration->input_channels == 1 &&
                wide.state->configuration->output_channels == 2,
            "a 1-in, 2-out configuration on a stereo track refused: " +
                detail::advice_text(wide.why.message));
    require(wide.times("once-1x2.cfg") == 1 && wide.times("once-mono.wav") <= 2,
            "the 1-in, 2-out configuration visited " + std::to_string(wide.times("once-1x2.cfg")) +
                " times, its IR read " + std::to_string(wide.times("once-mono.wav")) + " times");
    // At a rate that is not whole hertz, nothing suits (VST3-9): the
    // configuration is refused for its rate as before, before its IR is read.
    HostLayout pulled{0, 2, 2};
    set_host_rate(pulled, 48000.5);
    const auto fractional = read("once-1x2.cfg", pulled);
    require(!fractional.state && fractional.why.kind == HostFailureKind::sample_rate &&
                fractional.times("once-mono.wav") == 0,
            "a 1-in, 2-out configuration at 48000.5 Hz not refused for its rate before its IR "
            "is read: " +
                detail::advice_text(fractional.why.message));
    const auto hall = once("once-hall.wav", stereo);
    require(hall.state && hall.state->configuration->input_channels == 2 &&
                true_stereo_routing(*hall.state->configuration),
            "a four-channel IR file on a stereo track not read as true stereo");
    // Refused, with the explanation the second read gave: for its channels,
    // its rate, and a B-format file that is never true stereo.
    for (const auto& [name, host, kind, part] :
         {std::tuple{"once-three.wav", stereo, HostFailureKind::channels, "3 input channels"},
          std::tuple{"once-mono.wav", HostLayout{44100, 2, 2}, HostFailureKind::sample_rate,
                     "48000 Hz"},
          std::tuple{"once-b-format.wav", stereo, HostFailureKind::channels,
                     "Ambisonics B-format"}}) {
        const auto refused = once(name, host);
        const auto text = detail::advice_text(refused.why.message);
        require(!refused.state && refused.why.kind == kind && has(text, part),
                std::string(name) + " not refused as before: " + text);
    }
    // The control: a list whose first entry plays by a default routing and
    // whose second has fewer inputs than the host (PLUG-33) still plays the
    // second, named, with its own routing: input 1 to both outputs. EDGE-1:
    // the list is read whole, and the control side chooses the entry.
    std::ofstream(dir / "once-list.txt") << "once-mono.wav\nonce-1x2.cfg\n";
    auto list = read("once-list.txt", stereo);
    require(list.state && list.state->list && list.state->list->size() == 2,
            "the list not kept whole: " + detail::advice_text(list.why.message));
    HostFilter chooser;
    chooser.load(std::move(*list.state), stereo);
    require(chooser.filter()->input_channels == 1 && chooser.filter()->output_channels == 2 &&
                chooser.list_entry()->label == "once-1x2.cfg",
            "the list's 1-in, 2-out entry passed over for a mono one on each channel");
    const auto& paths = chooser.filter()->paths;
    require(paths.size() == 2 &&
                std::all_of(paths.begin(), paths.end(),
                            [](const auto& p) {
                                return p.inputs.size() == 1 && p.inputs[0].channel == 0 &&
                                       p.outputs.size() == 1;
                            }) &&
                paths[0].outputs[0].channel == 0 && paths[1].outputs[0].channel == 1,
            "the list's 1-in, 2-out entry not routed from its input to each output");
    // No more than before EDGE-1: the list and each entry tried as a sound
    // file in a first walk that reads their headers, then again in a second
    // that decodes the entries kept and their IRs.
    require(list.opened.size() <= 7,
            "the list's files opened " + std::to_string(list.opened.size()) + " times");
    std::cout << "single read: each single file opened once; the list's entries "
              << list.opened.size() << " times\n";
}
// DIAG-25: only the command line has --raw-filter-format; a plug-in
// (plugin) and convolver-preset (options) explain a raw filter that cannot
// be read in their own terms, and none speaks of a channel count, as a raw
// filter is mono. A NaN sample is not called cut short.
// CFG-5: what the window watches (Auto-Reload) holds a link to the .cfg,
// and a link to an IR, as well as the files they lead to, so pointing a
// link at another file is seen.
void linked_sources(const fs::path& dir) {
#ifdef _WIN32
    (void)dir; // Links need a privilege on Windows; the rule is the same code.
#else
    const auto real = dir / "linked-real", beside = dir / "linked-beside";
    fs::create_directories(real);
    fs::create_directories(beside);
    impulse(real / "room.wav", 48000, 1);
    fs::create_symlink(real / "room.wav", real / "link.wav");
    {
        std::ofstream(real / "room.cfg") << "48000 1 1 0\n0\n0\nlink.wav\n0\n0\n0\n";
    }
    fs::create_symlink(real / "room.cfg", beside / "room.cfg");
    // The .cfg's names resolve beside the real file (CFG-5), so its IR link is
    // named in the real folder, through any link to that folder (macOS's
    // /var is one).
    for (const auto* list : {"", "list.txt"}) {
        auto named = beside / "room.cfg";
        if (*list) {
            std::ofstream(real / list) << "../linked-beside/room.cfg\n";
            named = real / list;
        }
        std::vector<fs::path> sources;
        filter_file_state(named, ConfigurationSelection{48000, 1, 1}, detail::libsndfile_files(),
                          {.chosen_paths = &sources, .plugin = true});
        auto chosen =
            read_chosen_request(detail::utf8_string(named), {}, detail::libsndfile_files());
        require(chosen.state && chosen.request.stamps.size() == sources.size(),
                "missing observations for a linked filter");
        HostFilter filter;
        filter.load(std::move(*chosen.state), HostLayout{48000, 1, 1}, {}, chosen.request);
        const auto report = decode_report(encode_report(host_report(filter, HostReportFacts{})));
        require(report && report->filter_stamps == chosen.request.stamps &&
                    std::count_if(report->filter_stamps.begin(), report->filter_stamps.end(),
                                  [](const auto& stamp) { return !stamp.target.empty(); }) == 2,
                "the window lost the configuration or IR link target");
        const auto watched = [&](const fs::path& p) {
            return std::find(sources.begin(), sources.end(), p) != sources.end();
        };
        require(watched(fs::canonical(real / "room.cfg")) &&
                    watched(fs::absolute(beside / "room.cfg").lexically_normal()) &&
                    watched(fs::canonical(real / "room.wav")) &&
                    watched(fs::canonical(real) / "link.wav"),
                std::string("the window watches each link and the file it leads to") +
                    (*list ? ", through a list" : ""));
    }
#endif
}

void plugin_raw_filter(const fs::path& dir) {
    {
        std::ofstream(dir / "short.pcm", std::ios::binary) << "abc";
        std::ofstream(dir / "short.cfg") << "48000 1 1 0\n0\n0\nshort.pcm\n0\n0\n0\n";
        const float nan = std::numeric_limits<float>::quiet_NaN();
        std::ofstream(dir / "nan.pcm", std::ios::binary)
            .write(reinterpret_cast<const char*>(&nan), sizeof nan);
        std::ofstream(dir / "nan.cfg") << "48000 1 1 0\n0\n0\nnan.pcm\n0\n0\n0\n";
    }
    struct Tool {
        const char* name;
        bool plugin, options;
        const char* reads;
    };
    for (const auto& tool :
         {Tool{"plug-in", true, false,
               "Plug-ins read raw filters as mono "
               "32-bit float"},
          Tool{"convolver-preset", false, true, "This tool reads raw filters as mono 32-bit float"},
          Tool{"command line", false, false, "Raw filters are read as mono f32le"}})
        for (const char* cfg : {"short.cfg", "nan.cfg"}) {
            std::string text;
            try {
                filter_file_state(dir / cfg, ConfigurationSelection{48000, 1, 1},
                                  detail::libsndfile_files(),
                                  {.plugin = tool.plugin, .from_options = tool.options});
            } catch (const std::exception& e) {
                text = detail::advice_text(detail::advice_of(e));
            }
            const bool option = !tool.plugin && !tool.options;
            const bool nan = std::string_view(cfg) == "nan.cfg";
            require(has(text, "raw filter '") && !has(text, "channel count") &&
                        !has(text, "--raw-format") && has(text, "--raw-filter-format") == option &&
                        has(text, tool.reads) && has(text, "cut short") != nan,
                    std::string(tool.name) + " " + cfg + ": " + text);
        }
}

} // namespace

int main() {
    fs::path dir;
    try {
        dir = ::convolver::test::create_temp_folder("convolver-filter-file");
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    const auto failed = convolver::test::run_cases({
        {"run", [&] { run(dir); }},
        {"non_ansi_names", [&] { non_ansi_names(dir); }},
        {"wider_bus", [&] { wider_bus(dir); }},
        {"list_import", [&] { list_import(dir); }},
        {"match_file_kind", [&] { match_file_kind(dir); }},
        {"list_changes", [&] { list_changes(dir); }},
        {"list_labels", [&] { list_labels(dir); }},
        {"before_host_settles", [&] { before_host_settles(dir); }},
        {"default_layouts", [&] { default_layouts(dir); }},
        {"load_stamps", [&] { load_stamps(dir); }},
        {"single_read", [&] { single_read(dir); }},
        {"plugin_raw_filter", [&] { plugin_raw_filter(dir); }},
        {"linked_sources", [&] { linked_sources(dir); }},
    });
    std::error_code ec;
    fs::remove_all(dir, ec);
    if (failed)
        return 1;
    std::cout << "filter file tests passed\n";
}
