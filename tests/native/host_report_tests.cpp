// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-9: the editor report (portable/host_report.hpp), one case per kind of
// state a plug-in window shows: its status, the full explanation with what
// to change, the Audio facts and reference lines, the fields an adapter sends, the plain text and
// the Copy diagnostics text with this instance's Convolver log lines.
#include "advice.hpp"
#include "cases.hpp"
#include "comma_locale.hpp"
#include "convolver/host.hpp"
#include "decimal_text.hpp"
#include "host_activation.hpp"
#include "host_log.hpp"
#include "host_report.hpp"
#include "host_report_codec.hpp"
#include "host_report_text.hpp"
#include "outputs_view.hpp"
#include "require.hpp"
#include "temp_path.hpp"
#include "window_model.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cerrno>
#include <cfenv>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <locale>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace convolver;
namespace {
using ::convolver::test::require;
bool contains(const std::string& text, const std::string& part) {
    return text.find(part) != std::string::npos;
}
// Identity paths: a filter for `rate` with `channels` in and out.
Configuration filter(int rate, std::size_t channels) {
    Configuration c{rate, channels, channels, 0, {}, {}, {}};
    for (std::size_t i = 0; i < channels; ++i)
        c.paths.push_back({{1.f, .5f, .25f}, {{i, 1}}, {{i, 1}}});
    return c;
}
constexpr HostLayout two_to_four{44100, 2, 4};
Configuration crossover_filter() {
    Configuration c{
        two_to_four.sample_rate, two_to_four.inputs, two_to_four.outputs, 0, {}, {}, {}};
    for (std::size_t i = 0; i < c.output_channels; ++i)
        c.paths.push_back({{1.f}, {{i % c.input_channels, 1}}, {{i, 1}}});
    return c;
}
const HostFact& fact(const HostReport& r, const std::string& label) {
    for (const auto& f : r.audio)
        if (f.label == label)
            return f;
    throw std::runtime_error("no Audio fact " + label);
}
bool has_fact(const HostReport& r, const std::string& label) {
    for (const auto& f : r.audio)
        if (f.label == label)
            return true;
    return false;
}
std::string reference(const HostReport& r, const std::string& label) {
    for (const auto& [name, value] : r.reference)
        if (name == label)
            return value;
    throw std::runtime_error("no reference line " + label);
}
bool has_reference(const HostReport& r, const std::string& label) {
    for (const auto& line : r.reference)
        if (line.first == label)
            return true;
    return false;
}
HostReportFacts facts(std::optional<HostLayout> host, HostSettings settings = {}) {
    HostReportFacts f;
    f.format = "Test #7";
    f.host = host;
    f.max_frames = host ? 512 : 0;
    f.running = host.has_value(); // Started, unless a case says it stopped.
    f.settings = settings;
    f.latency_frames = settings.latency; // In use, as chosen.
    f.tail_frames = 2;
    return f;
}

// Check the facts in their own fields. For example, a rate in the
// problem cannot make up for a missing rate in the remedy.
struct ExpectedMessage {
    std::vector<std::string> problem{}, plays{}, cause{}, fix{}, note{};
};
struct Case {
    const char* name;
    std::function<HostReport()> make;
    HostStatus status;
    ExpectedMessage message;
    std::vector<std::string> absent; // Parts it must not.
};

HostReport fault_report(HostReportFacts state, Configuration c = filter(44100, 2)) {
    HostFilter f(8);
    if (state.host)
        f.load(HostState{c}, state.host, [](const HostPlayback&) {});
    else
        f.load(HostState{c}, std::nullopt);
    HostFaults totals;
    totals.rejected_input = 3;
    static_cast<void>(f.observe(totals));
    return host_report(f, state);
}

void cases() {
    const HostLayout stereo{44100, 2, 2}, mono{44100, 1, 1};
    // A remedy that swaps the device and filter rates makes the problem worse.
    const std::vector<std::string> rate_problem{"filter is for 48000 Hz", "host runs at 44100 Hz"};
    const std::vector<std::string> rate_fix{"filter made for 44100 Hz", "audio device to 48000 Hz",
                                            "exports"};
    const std::vector<Case> all{
        {"empty, not started",
         [] {
             HostFilter f(8);
             return host_report(f, facts(std::nullopt));
         },
         HostStatus::no_filter,
         // PLUG-44: the heading's "No filter loaded" and the status say there is no
         // filter, so the message does not repeat it.
         // PLUG-52: the part for what plays says nothing plays yet.
         {.plays = {"Nothing plays", "host starts"},
          .fix = {"Convolver preset", "host's preset menu", "convolver-preset"}},
         {"Silent", "No filter is loaded.", "The host has not sent"}},
        // The Audio Unit's window has Choose Filter.
        {"empty, the window chooses files",
         [&] {
             HostFilter f(8);
             auto x = facts(stereo);
             x.chooses_files = true;
             x.file_reader = "macOS AudioToolbox";
             auto r = host_report(f, x);
             const auto software = reference(r, "Software");
             if (software.find("; sound files read with macOS AudioToolbox") == std::string::npos)
                 throw std::runtime_error("the Software line does not name the reader: " +
                                          software);
             return r;
         },
         HostStatus::no_filter,
         {.fix = {"IR file", ".cfg", "configuration list", ".vstpreset", "Convolver preset",
                  "host's preset menu"}},
         // PLUG-94: only the window, which sees its menu, names Try an Example.
         {"Silent", "Try an Example"}},
        // DIAG-28 (jrp, 4 December 2026): a restored failure says what is
        // heard, why and how to hear audio again, and no more.
        {"restored failure, the window chooses files",
         [&] {
             HostFilter f(8);
             HostState failed;
             failed.failed = true;
             f.load(failed, stereo, [](const HostPlayback&) {});
             auto x = facts(stereo);
             x.chooses_files = true;
             return host_report(f, x);
         },
         HostStatus::load_failed,
         {.problem = {"No filter is playing"},
          .cause = {"saved", "failed to load"},
          .fix = {"Choose a filter"}},
         {"Note:", "Convolver plays silence"}},
        {"restored failure, no window",
         [&] {
             HostFilter f(8);
             HostState failed;
             failed.failed = true;
             f.load(failed, stereo, [](const HostPlayback&) {});
             return host_report(f, facts(stereo));
         },
         HostStatus::load_failed,
         {.problem = {"No filter is playing"},
          .cause = {"saved", "failed to load"},
          .fix = {"Convolver preset"}},
         {"Choose a filter"}},
        {"empty, Gain -20 dB",
         [&] {
             HostFilter f(8);
             return host_report(f, facts(stereo, {-20, 1}));
         },
         HostStatus::no_filter,
         {.plays = {"-20", "dB"}, .fix = {"Convolver preset"}},
         {"unchanged"}},
        // jrp's GarageBand run: a stereo preset on a mono track plays silence.
        {"stereo filter on a mono track",
         [&] {
             HostFilter f(8);
             f.load(HostState{filter(44100, 2)}, std::nullopt);
             static_cast<void>(test::started(f, mono));
             return host_report(f, facts(mono));
         },
         HostStatus::mismatch,
         // DIAG-39: the stereo track first, as GarageBand has no routing
         // settings; the other way to two channels in the note.
         {.problem = {"filter has 2 inputs and 2 outputs",
                      "host gives the plug-in 1 input and 1 output"},
          .plays = {"silence"},
          .fix = {"Put Convolver on a stereo track", "filter made for 1 input and 1 output"},
          .note = {"mono track", "track or routing settings"}},
         {"load a Convolver preset"}},
        // The independent review: a stereo track cannot fix a 6-channel filter.
        {"6-channel filter on a mono track",
         [&] {
             HostFilter f(8);
             f.load(HostState{filter(44100, 6)}, std::nullopt);
             static_cast<void>(test::started(f, mono));
             return host_report(f, facts(mono));
         },
         HostStatus::mismatch,
         {.fix = {"Give the plug-in 6 inputs and 6 outputs"}},
         {"stereo track"}},
        {"wrong rate",
         [] {
             HostFilter f(8);
             f.load(HostState{filter(48000, 2)}, std::nullopt);
             static_cast<void>(test::started(f, {44100, 2, 2}));
             return host_report(f, facts(HostLayout{44100, 2, 2}));
         },
         HostStatus::mismatch,
         {.problem = rate_problem,
          .plays = {"silence", "kept", "next starts"},
          .cause = {"never resamples"},
          .fix = rate_fix},
         {"stereo track"}},
        // jrp's review of 0.5.5: the report says what a rejected first load at
        // Mix 50% plays. PLUG-23 (jrp, 7 November 2026): with no filter kept
        // there is no dry signal, so that is silence.
        {"failed first load, Mix 50%",
         [&] {
             HostFilter f(8);
             f.reject(HostFailureKind::state_unreadable,
                      {.problem = "The saved state could not be read."});
             return host_report(f, facts(stereo, {0, .5}));
         },
         HostStatus::load_failed,
         {.problem = {"saved state", "could not be read"}, .plays = {"silence"}},
         {"load a Convolver preset", "only the dry signal", "The filter is kept"}},
        // PLUG-84 (jrp, 6 December 2026): a kept filter with equal counts
        // that does not suit the host plays silence at Mix 50% too (before
        // PLUG-84 it passed the dry share), and the report says why.
        {"wrong rate, Mix 50%",
         [] {
             HostFilter f(8);
             f.load(HostState{filter(48000, 2)}, std::nullopt);
             static_cast<void>(test::started(f, {44100, 2, 2}));
             return host_report(f, facts(HostLayout{44100, 2, 2}, {0, .5}));
         },
         HostStatus::mismatch,
         {.plays = {"silence"}},
         {"only the dry signal"}},
        {"refused replacement",
         [&] {
             HostFilter f(8);
             f.load(HostState{filter(44100, 2)}, stereo, [](const HostPlayback&) {});
             try {
                 f.load(HostState{filter(48000, 2)}, stereo, [](const HostPlayback&) {});
             } catch (const std::invalid_argument&) {
             }
             return host_report(f, facts(stereo));
         },
         HostStatus::load_failed,
         {.problem = rate_problem, .plays = {"previous filter", "keeps playing"}, .fix = rate_fix},
         {}},
        // PLUG-22: the window's heading names the filter and the Audio
        // section describes it, so nothing is said under the status.
        {"active",
         [&] {
             HostFilter f(8);
             f.load(HostState{filter(44100, 2)}, stereo, [](const HostPlayback&) {});
             return host_report(f, facts(stereo));
         },
         HostStatus::active,
         {},
         {"A filter for", "preset menu", "Fix:"}},
        {"bypassed",
         [&] {
             HostFilter f(8);
             f.load(HostState{filter(44100, 2)}, stereo, [](const HostPlayback&) {});
             auto bypassed = facts(stereo);
             bypassed.bypassed = true;
             return host_report(f, bypassed);
         },
         HostStatus::bypassed,
         {},
         {"The input plays unfiltered", "silent", "Fix:"}},
        {"bypassed, unequal counts",
         [&] {
             HostFilter f(8);
             f.load(HostState{crossover_filter()}, two_to_four, [](const HostPlayback&) {});
             auto bypassed = facts(two_to_four);
             bypassed.bypassed = true;
             return host_report(f, bypassed);
         },
         HostStatus::bypassed,
         {.plays = {"silent", "2 in, 4 out", "no unfiltered signal"}},
         {"plays unfiltered"}},
        {"bypassed, host unknown",
         [&] {
             HostFilter f(8);
             f.load(HostState{filter(44100, 2)}, std::nullopt, [](const HostPlayback&) {});
             auto bypassed = facts(std::nullopt);
             bypassed.bypassed = true;
             return host_report(f, bypassed);
         },
         HostStatus::bypassed,
         {.plays = {"No filter is applied", "bypass off"}},
         {"silent", "Fix:"}},
        {"bypassed without a filter",
         [&] {
             auto bypassed = facts(stereo);
             bypassed.bypassed = true;
             return host_report(HostFilter(8), bypassed);
         },
         HostStatus::no_filter,
         // PLUG-52: the heading's "No filter loaded" and the status say there is no filter.
         {.plays = {"Bypass is on", "passes unchanged"}},
         {"No filter", "turn bypass off"}},
        // PLUG-36: bypass plays the untouched input where there is a dry
        // signal, whatever Gain and Mix say, so the report says that when no
        // filter is heard.
        {"bypassed without a filter, Gain -6 dB",
         [&] {
             auto bypassed = facts(stereo, {-6, .5});
             bypassed.bypassed = true;
             return host_report(HostFilter(8), bypassed);
         },
         HostStatus::no_filter,
         {.plays = {"Bypass is on", "passes unchanged"}},
         {"Gain and Mix", "-2.5 dB"}},
        {"wrong rate, bypassed",
         [] {
             HostFilter f(8);
             f.load(HostState{filter(48000, 2)}, std::nullopt);
             static_cast<void>(test::started(f, {44100, 2, 2}));
             auto bypassed = facts(HostLayout{44100, 2, 2}, {0, .5});
             bypassed.bypassed = true;
             return host_report(f, bypassed);
         },
         // PLUG-84: bypass is silent too, and says so.
         HostStatus::mismatch,
         {.plays = {"Bypass is on", "silent"}},
         {"only the dry signal", "Mix at"}},
        // Bypass with no dry signal plays silence, and the report says so:
        // a kept filter with unequal counts (PLUG-23).
        {"kept crossover, bypassed",
         [] {
             Configuration c{48000, 2, 6, 0, {}, {}, {}};
             c.paths.push_back({{1.f}, {{0, 1}}, {{0, 1}}});
             HostFilter f(8);
             f.load(HostState{c}, std::nullopt);
             static_cast<void>(test::started(f, {44100, 2, 2}));
             auto bypassed = facts(HostLayout{44100, 2, 2});
             bypassed.bypassed = true;
             return host_report(f, bypassed);
         },
         HostStatus::mismatch,
         {.plays = {"Bypass is on", "silent"}},
         {"dry signal plays"}},
        // A failed load with no filter kept stays silent, bypassed too
        // (PLUG-23, jrp, 7 November 2026).
        {"failed first load, bypassed",
         [&] {
             HostFilter f(8);
             f.reject(HostFailureKind::state_unreadable,
                      {.problem = "The saved state could not be read."});
             auto bypassed = facts(stereo, {0, .5});
             bypassed.bypassed = true;
             return host_report(f, bypassed);
         },
         HostStatus::load_failed,
         {.plays = {"Bypass is on", "silent"}},
         {"dry signal plays"}},
        // A filter the adapter could not start has no processor, so bypass
        // has nothing to pass either.
        {"activation failure, bypassed",
         [] {
             HostFilter f(8);
             f.load(HostState{filter(44100, 2)}, HostLayout{44100, 2, 2});
             f.fail_activation(nullptr);
             auto bypassed = facts(HostLayout{44100, 2, 2});
             bypassed.bypassed = true;
             return host_report(f, bypassed);
         },
         HostStatus::load_failed,
         {.plays = {"silence"}},
         {"Bypass is on", "dry signal plays"}},
        {"waiting",
         [] {
             HostFilter f(8);
             f.load(HostState{filter(44100, 2)}, std::nullopt);
             return host_report(f, facts(std::nullopt));
         },
         HostStatus::unchecked,
         {.plays = {"Waiting", "sample rate", "channels"}},
         {"has not sent"}},
        {"fault",
         [&] { return fault_report(facts(stereo)); },
         HostStatus::fault,
         {.plays = {"keeps playing"},
          .fix = {"Bypass", "before Convolver"},
          .note = {"Audio fault", "restarts"}},
         {}},
        // PLUG-39 step 4 (jrp's review, 20 November 2026): with bypass on,
        // a fault and a refused replacement describe what bypass plays, not
        // the filter.
        {"fault, bypassed",
         [&] {
             auto bypassed = facts(stereo);
             bypassed.bypassed = true;
             return fault_report(bypassed);
         },
         HostStatus::fault,
         {.plays = {"Bypass is on", "input plays unfiltered"}},
         {"keeps playing"}},
        {"fault, bypassed, unequal counts",
         [&] {
             auto bypassed = facts(two_to_four);
             bypassed.bypassed = true;
             return fault_report(bypassed, crossover_filter());
         },
         HostStatus::fault,
         {.plays = {"Bypass is on", "silent"}},
         {"keeps playing", "plays unfiltered"}},
        {"fault, bypassed, not started",
         [&] {
             auto bypassed = facts(std::nullopt);
             bypassed.bypassed = true;
             return fault_report(bypassed);
         },
         HostStatus::fault,
         {.plays = {"Bypass is on", "no filter is applied"}},
         {"keeps playing", "plays unfiltered"}},
        // A fault counted before the host stopped, with bypass off: no
        // processor runs, so nothing keeps playing until the host starts.
        {"fault, not started",
         [&] { return fault_report(facts(std::nullopt)); },
         HostStatus::fault,
         {.plays = {"kept", "starts again"}},
         {"keeps playing", "Bypass is on"}},
        // jrp's review of PR #236: after the host rendered and stopped, its
        // layout stays known (the Audio Unit binds it, VST3 keeps the last
        // start), but no processor runs, so nothing keeps playing.
        {"fault, stopped with the layout known",
         [&] {
             auto stopped = facts(stereo);
             stopped.running = false;
             return fault_report(stopped);
         },
         HostStatus::fault,
         {.plays = {"kept", "starts again"}},
         {"keeps playing", "Bypass is on"}},
        {"refused replacement, bypassed",
         [&] {
             HostFilter f(8);
             f.load(HostState{filter(44100, 2)}, stereo, [](const HostPlayback&) {});
             try {
                 f.load(HostState{filter(48000, 2)}, stereo, [](const HostPlayback&) {});
             } catch (const std::invalid_argument&) {
             }
             auto bypassed = facts(stereo);
             bypassed.bypassed = true;
             return host_report(f, bypassed);
         },
         HostStatus::load_failed,
         {.plays = {"previous filter", "still selected", "Bypass is on", "input plays unfiltered"}},
         {"keeps playing"}},
        {"refused replacement after activation failed, bypassed",
         [&] {
             HostFilter f(8);
             f.load(
                 HostState{filter(44100, 1)}, mono, [](const HostPlayback&) {},
                 HostRequest{HostFilterSource::file, "room.wav"});
             f.fail_activation(nullptr);
             f.reject(HostFailureKind::state_unreadable, {.problem = "Unreadable preset."});
             auto bypassed = facts(mono);
             bypassed.running = false;
             bypassed.bypassed = true;
             return host_report(f, bypassed);
         },
         HostStatus::load_failed,
         {.problem = {"Unreadable preset"}, .plays = {"room.wav", "still selected", "silence"}},
         {"input plays unfiltered", "keeps playing"}},
    };
    for (const auto& c : all) {
        const auto r = c.make();
        const std::string name = c.name;
        require(r.status.status == c.status, name + ": status " + r.status_name);
        require(r.status_name == host_status_names[static_cast<std::size_t>(c.status)],
                name + ": status name");
        if (c.status == HostStatus::fault)
            require(contains(r.problem, "invalid samples") && contains(r.problem, "3 times"),
                    name + ": missing fault or count");
        std::string explanation;
        const auto check = [&](const std::string& field, const std::vector<std::string>& clues,
                               const std::string& label) {
            for (const auto& clue : clues)
                require(contains(field, clue), name + ": missing " + clue + " in " + label + field);
            if (!field.empty())
                explanation += label + field;
        };
        check(r.problem, c.message.problem, "");
        check(r.plays, c.message.plays, r.problem.empty() ? "" : " ");
        check(r.cause, c.message.cause, "\nCause: ");
        check(r.fix, c.message.fix, "\nFix: ");
        check(r.note, c.message.note, "\nNote: ");
        require(explanation == r.explanation,
                name + ": wrong message fields or order: " + r.explanation);
        for (const auto& part : c.absent)
            require(!contains(r.explanation, part),
                    name + ": explanation has \"" + part + "\": " + r.explanation);
        // The window shows the same status line as the Status parameter.
        require(!r.status.text.empty() && r.status.text.size() <= max_status_text,
                name + ": status line");
        require(contains(r.title, "Convolver ") && contains(r.title, "Test #7"), name + ": title");
        const auto text = report_text(r);
        require(contains(text, r.title) && contains(text, r.explanation) &&
                    contains(text, "Status: " +
                                       (r.status.text.starts_with(r.status_name)
                                            ? r.status.text
                                            : r.status_name + ". " + r.status.text) +
                                       "\n") &&
                    !contains(text, "\n\n\n") && !contains(text, ".;") &&
                    contains(text, "Software: Convolver "),
                name + ": report text");
        // PLUG-39 step 5: every field survives the transport's encoding.
        require(decode_report(encode_report(r)) == r, name + ": the encoded report differs");
        std::cout << name << ": " << r.status_name << ". " << r.explanation << "\n";
    }

    // PLUG-76: ordinary dry-path bypass collapses the window's message box
    // (Status and copied diagnostics still say what plays), while crossover
    // bypass and unknown-host bypass keep their visible explanation.
    {
        HostFilter dry(8);
        dry.load(HostState{filter(44100, 2)}, stereo, [](const HostPlayback&) {});
        auto b = facts(stereo);
        b.bypassed = true;
        const auto dry_report = host_report(dry, b);
        const auto dry_content = view::window_content(&dry_report, true, view::Examples::listed);
        require(!dry_content.message_shown() && dry_report.plays.empty() &&
                    dry_report.status.text == "Bypassed: the input plays unfiltered." &&
                    contains(diagnostics_text(dry_report, "", std::nullopt),
                             "Status: Bypassed: the input plays unfiltered.\n"),
                "ordinary dry bypass: " + dry_report.plays + " | " + dry_report.status.text);

        HostFilter silent_filter(8);
        silent_filter.load(HostState{crossover_filter()}, two_to_four, [](const HostPlayback&) {});
        auto xb = facts(two_to_four);
        xb.bypassed = true;
        const auto xover_report = host_report(silent_filter, xb);
        require(view::window_content(&xover_report, true, view::Examples::listed).message_shown() &&
                    contains(xover_report.plays, "The outputs are silent"),
                "crossover bypass message: " + xover_report.plays);

        HostFilter unknown(8);
        unknown.load(HostState{filter(44100, 2)}, std::nullopt, [](const HostPlayback&) {});
        auto ub = facts(std::nullopt);
        ub.bypassed = true;
        const auto unknown_report = host_report(unknown, ub);
        require(
            view::window_content(&unknown_report, true, view::Examples::listed).message_shown() &&
                contains(unknown_report.plays, "No filter is applied") &&
                contains(unknown_report.plays, "bypass"),
            "unknown-host bypass message: " + unknown_report.plays);
    }

    // The Audio facts, in plain words, and the reference lines.
    HostFilter f(8);
    f.load(HostState{filter(44100, 2)}, stereo, [](const HostPlayback&) {});
    const auto r = host_report(f, facts(stereo, {-6, .25}));
    const auto check = [](const HostFact& got, const std::string& value, const std::string& note) {
        require(got.value == value && got.note == note && !got.problem && !got.help.empty(),
                got.label + ": \"" + got.value + "\" \"" + got.note + "\"");
    };
    // jrp, 7 November 2026: short labelled values ("Host sample rate"), not
    // prose; the filter's own values are under its name, so the Audio
    // section neither repeats its rate and speakers nor lists its length.
    // PLUG-44: a host that matches the filter is one line saying so.
    check(fact(r, "Host audio settings"), "44100 Hz, 2 in → 2 out", "✓ matches the filter");
    require(!has_fact(r, "Host sample rate") && !has_fact(r, "Host channels"),
            "the host's values repeat the filter's");
    check(fact(r, "Routing"), "In 1 → Out 1, In 2 → Out 2", "");
    require(!has_fact(r, "Filter length"), "the filter's length repeated as a fact");
    // PLUG-22: the Latency setting shows the time it adds, so the Audio
    // section does not repeat it.
    require(!has_fact(r, "Added delay"), "the latency repeated as a fact");
    // PLUG-44: 3 taps ring out for 2 frames, which Length already says.
    require(!has_fact(r, "Tail"), "Tail repeats the filter's length");
    // jrp's review, 21 November 2026: while no processor plays, the tail is
    // the filter's own, in its frames, so a 1 s tail of a 22050 Hz filter
    // reads 1 s, not the 0.5 s those frames last at the host's 44100 Hz.
    {
        auto own = facts(stereo, {-6, .25});
        own.running = false;
        own.tail_frames = 22050;
        own.tail_rate = 22050;
        check(fact(host_report(f, own), "Tail"), "1.00 s", "");
        own.tail_rate = 0; // A processor's tail, at the host's rate.
        check(fact(host_report(f, own), "Tail"), "500.0 ms", "");
    }
    // jrp's review, 22 November 2026: stopped after the host ran at 96 kHz,
    // a 48 kHz filter whose routing delay makes its tail longer than its
    // paths shows the whole tail at its own rate: 24000 frames of delay and
    // its 3-tap paths' 2 frames last 500.0 ms at 48 kHz (250.0 ms if counted
    // at the host's 96 kHz). The same filter without the delay rings out
    // for what its Length says, at its own rate, so no Tail line shows
    // (PLUG-44 and PLUG-46 together).
    {
        const auto stopped_after_96k = [](const HostFilter& d) {
            auto stopped = facts(HostLayout{96000, 2, 2});
            stopped.running = false;
            stopped.tail_frames = d.filter_tail();
            stopped.tail_rate = 48000;
            return host_report(d, stopped);
        };
        auto delayed = filter(48000, 2);
        delayed.input_delays = {24000, 0};
        HostFilter d(8);
        d.load(HostState{delayed}, HostLayout{48000, 2, 2}, [](const HostPlayback&) {});
        require(d.filter_tail() == 24002,
                "the delayed filter's tail is " + std::to_string(d.filter_tail()) + " frames");
        check(fact(stopped_after_96k(d), "Tail"), "500.0 ms", "");
        HostFilter plain(8);
        plain.load(HostState{filter(48000, 2)}, HostLayout{48000, 2, 2},
                   [](const HostPlayback&) {});
        require(!has_fact(stopped_after_96k(plain), "Tail"),
                "a stopped 48 kHz filter's Tail repeats its length after 96 kHz");
    }
    // The identity paths have peak 1.75 (1 + .5 + .25): +4.9 dB. Gain
    // scales only the filtered path, which Mix then adds to the dry input:
    // at Gain -6 dB and Mix 25%, .25 * .501 * 1.75 + .75 = .97.
    check(fact(r, "Theoretical peak"), "up to +4.9 dB",
          "(won't clip input up to full scale at this Gain and Mix)");
    // PLUG-52 (jrp, 26 November 2026): the host's block size is a reference
    // line, so its milliseconds are not read beside Latency as added delay.
    require(!has_fact(r, "Host block size") &&
                reference(r, "Host block size") ==
                    "up to 512 frames (11.6 ms); the host's own, not delay Convolver adds",
            "Host block size: " + reference(r, "Host block size"));
    // jrp, 7 November 2026: the filter's own facts, under its name in the
    // window; the Audio section gives the host's.
    require(r.filter_rate == "44100 Hz" && r.filter_channels == "2 in → 2 out" &&
                r.filter_length == "0.1 ms" && r.filter_taps == "3 taps" &&
                r.filter_speakers.empty(),
            "filter facts: " + r.filter_rate + " | " + r.filter_channels + " | " + r.filter_length +
                " | " + r.filter_speakers);
    {
        // Known before the host starts, and with the speakers it names.
        auto labelled = filter(48000, 2);
        labelled.channel_mask = 0x3;
        HostFilter waiting(8);
        waiting.load(HostState{labelled}, std::nullopt);
        const auto w = host_report(waiting, facts(std::nullopt));
        require(w.filter_rate == "48000 Hz" && w.filter_channels == "2 in → 2 out" &&
                    w.filter_speakers == "Front left, front right" &&
                    // PLUG-44: one line for the host.
                    fact(w, "Host audio settings").value == "Not sent by the host yet" &&
                    fact(w, "Host audio settings").note.empty() &&
                    !has_fact(w, "Host sample rate") && !has_fact(w, "Host channels"),
                "filter facts before the host starts: " + w.filter_rate + " | " +
                    w.filter_speakers);
        // PLUG-22: the identity a saved name is matched against: 16 hex
        // digits, the same for the same filter, different for another.
        require(r.filter_identity.size() == 16 &&
                    r.filter_identity.find_first_not_of("0123456789abcdef") == std::string::npos &&
                    decode_report(encode_report(r))->filter_identity == r.filter_identity &&
                    host_report(f, facts(stereo)).filter_identity == r.filter_identity &&
                    w.filter_identity.size() == 16 && w.filter_identity != r.filter_identity,
                "filter identity: " + r.filter_identity + " | " + w.filter_identity);
        auto quieter = labelled;
        quieter.paths.at(0).impulse.at(0) *= .5f;
        HostFilter other(8);
        other.load(HostState{quieter}, std::nullopt);
        require(host_report(other, facts(std::nullopt)).filter_identity != w.filter_identity,
                "a changed sample keeps the identity");
        // jrp's review of c496cba: two 1024-tap filters that differ only in
        // the middle tap had the same identity when only the ends were
        // hashed. Every sample counts now.
        Configuration long_one{48000, 1, 1, 0, {}, {}, {}};
        long_one.paths.push_back({std::vector<float>(1024, .001f), {{0, 1}}, {{0, 1}}});
        auto middle = long_one;
        middle.paths[0].impulse[512] = .002f;
        require(configuration_identity(long_one) != configuration_identity(middle) &&
                    configuration_identity(long_one) ==
                        configuration_identity(Configuration(long_one)),
                "a middle tap does not change the identity");
        HostFilter cached(8);
        cached.load(HostState{middle}, std::nullopt);
        require(cached.filter_identity() == configuration_identity(middle) &&
                    HostFilter(8).filter_identity() == 0,
                "the accepted filter's identity is not cached");
        const auto none = host_report(HostFilter(8), facts(std::nullopt));
        require(none.filter_rate.empty() && none.filter_channels.empty() &&
                    none.filter_length.empty() && none.filter_speakers.empty() &&
                    none.filter_identity.empty(),
                "filter facts without a filter");
        // PLUG-39 step 4b: the identity's text reads back exactly (VST3's
        // controller state), and nothing else reads as one.
        require(parse_filter_identity_text(r.filter_identity) == f.filter_identity() &&
                    !parse_filter_identity_text("") &&
                    !parse_filter_identity_text(r.filter_identity.substr(1)) &&
                    !parse_filter_identity_text(r.filter_identity + "0") &&
                    !parse_filter_identity_text("ABCDEF0123456789") &&
                    !parse_filter_identity_text("0123456789abcdeg"),
                "filter identity text read back");
        // The name saved beside the playing filter's state: none for state
        // without one, the state's own, a file's name, and none with no filter.
        HostFilter named(8);
        HostRequest preset;
        preset.name = "Room preset";
        named.load(HostState{labelled}, std::nullopt, {}, preset);
        const auto from_preset = host_report(named, facts(std::nullopt)).filter_saved_name;
        HostRequest file{HostFilterSource::file,
                         (std::filesystem::path("filters") / "room.wav").string(), 0};
        file.kind = HostRequestKind::chosen_file;
        named.load(HostState{labelled}, std::nullopt, {}, file);
        const auto from_file = host_report(named, facts(std::nullopt)).filter_saved_name;
        require(w.filter_saved_name.empty() && from_preset == "Room preset" &&
                    from_file == "room.wav" && none.filter_saved_name.empty(),
                "filter saved name: " + from_preset + " | " + from_file);
    }
    require(r.audio.front().label == "Host audio settings" &&
                r.audio.back().label == "Theoretical peak",
            "Audio order");
    const auto loud = host_report(f, facts(stereo));
    require(fact(loud, "Theoretical peak").note == "(set Manual gain to −4.9 dB or lower)",
            "loudest peak at 0 dB: " + fact(loud, "Theoretical peak").note);
    // The Gain that rules out clipping does not depend on Mix (above 0):
    // at Mix 50% and Gain -3 dB, .5 * .708 * 1.75 + .5 = 1.12 can clip, and
    // at Mix 25% it still takes -4.9 dB. At Mix 0 nothing can clip.
    for (const HostSettings s : {HostSettings{-3, .5}, HostSettings{0, .25}})
        require(fact(host_report(f, facts(stereo, s)), "Theoretical peak").note ==
                    "(set Manual gain to −4.9 dB or lower)",
                "loudest peak at gain " + std::to_string(s.gain_db) + ", mix " +
                    std::to_string(s.mix));
    require(fact(host_report(f, facts(stereo, {24, 0})), "Theoretical peak").note ==
                "(won't clip input up to full scale at this Gain and Mix)",
            "loudest peak at mix 0");
    // PLUG-10: the note follows the gain that plays, not the Gain setting:
    // Clip-safe cannot clip at any Gain; Manual at -30 dB cannot either, but
    // Estimated plays the filter's own figure (its bound here: f has no
    // estimate), so the note names the mode.
    HostSettings moded{-30, 1, 0, GainMode::no_clipping};
    require(fact(host_report(f, facts(stereo, moded)), "Theoretical peak").note ==
                "(won't clip input up to full scale in this Gain mode and Mix)",
            "loudest peak in Clip-safe: " +
                fact(host_report(f, facts(stereo, moded)), "Theoretical peak").note);
    // PLUG-50: the window's Gain row shows the Clip-safe gain in its box,
    // with nothing more to say under it; Manual shows neither.
    {
        const auto moded_report = host_report(f, facts(stereo, moded));
        require(moded_report.gain_played == gain_played(moded, f.gains(), true) &&
                    !moded_report.gain_played.empty() && moded_report.gain_note.empty() &&
                    host_report(f, facts(stereo)).gain_played.empty(),
                "Gain row in Clip-safe: " + moded_report.gain_played + " | " +
                    moded_report.gain_note);
        // PLUG-55: the same gain as a number, for the slider; none in Manual.
        require(moded_report.gain_played_db == applied_gain_db(moded, f.gains()) &&
                    !host_report(f, facts(stereo)).gain_played_db,
                "Gain row's number in Clip-safe");
    }
    moded.gain_mode = GainMode::set;
    require(fact(host_report(f, facts(stereo, moded)), "Theoretical peak").note ==
                "(won't clip input up to full scale at this Gain and Mix)",
            "loudest peak at -30 dB in Manual");
    HostFilter estimated(8);
    HostState with_estimate{filter(44100, 2)};
    with_estimate.settings = HostSettings{0, 1, 0, GainMode::estimate};
    estimated.load(with_estimate, stereo, [](const HostPlayback&) {});
    moded.gain_mode = GainMode::estimate;
    const auto estimate_note =
        fact(host_report(estimated, facts(stereo, moded)), "Theoretical peak");
    require(estimated.gains().estimate_db &&
                *estimated.gains().estimate_db > *estimated.gains().no_clipping_db &&
                estimate_note.note == "(Gain mode Clip-safe (Static) rules out clipping)",
            "loudest peak in Estimated: " + estimate_note.note);
    // PLUG-52: a long reverb's bound is far above the level Estimated finds,
    // so the note names Estimated before the Gain that rules out clipping.
    // 4096 taps of +-1/64 (unity energy): the bound is 64 (+36.1 dB).
    {
        Configuration reverb{44100, 2, 2, 0, {}, {}, {}};
        std::uint32_t seed = 1;
        for (std::size_t ch = 0; ch < 2; ++ch) {
            std::vector<float> taps(4096);
            for (auto& tap : taps) {
                seed = seed * 1664525u + 1013904223u;
                tap = (seed >> 31) ? 1.f / 64 : -1.f / 64;
            }
            reverb.paths.push_back({taps, {{ch, 1}}, {{ch, 1}}});
        }
        HostFilter long_filter(8);
        long_filter.load(HostState{reverb}, stereo, [](const HostPlayback&) {});
        // PLUG-87: the estimate is found at the load, whatever the Gain mode,
        // so the note in Manual names its figure.
        const auto estimate = long_filter.gains().estimate_db;
        require(estimate && *estimate > -36.1 + 12,
                "the reverb's estimate is far above its bound: " +
                    (estimate ? std::to_string(*estimate) : std::string("none")));
        std::string played = detail::fixed_text(*estimate, 1) + " dB";
        if (played.starts_with("-"))
            played.replace(0, 1, "−");
        const auto set_note =
            fact(host_report(long_filter, facts(stereo)), "Theoretical peak").note;
        require(set_note == "(rarely reached by music: Gain mode Auto (Estimated) plays " + played +
                                "; set Manual gain to −36.2 dB or lower)",
                "far bound in Manual: " + set_note);
        const auto estimate_mode =
            fact(host_report(long_filter, facts(stereo, {0, 1, 0, GainMode::estimate})),
                 "Theoretical peak")
                .note;
        require(estimate_mode ==
                    "(rarely reached by music; Gain mode Clip-safe (Static) rules out clipping)",
                "far bound in Estimated: " + estimate_mode);
        // DIAG-31: in Clip-safe the bound holds, but the note says music
        // rarely gets near it and names Estimated's figure; so does the note
        // under the Gain row.
        const auto clip_safe =
            host_report(long_filter, facts(stereo, {0, 1, 0, GainMode::no_clipping}));
        require(long_filter.gains().bound_far_above_music &&
                    fact(clip_safe, "Theoretical peak").note ==
                        "(rarely reached by music: Gain mode Auto (Estimated) plays " + played +
                            "; won't clip input up to full scale in this Gain mode and Mix)",
                "far bound in Clip-safe: " + fact(clip_safe, "Theoretical peak").note);
        require(clip_safe.gain_note ==
                    "Plays far quieter than music needs: Auto (Estimated) plays " +
                        setting_text(*estimate, -1e9, 1e9) + " dB.",
                "Gain row note for a far bound in Clip-safe: " + clip_safe.gain_note);
    }
    // PLUG-44: hosts without Convolver's window show only the Gain setting,
    // so Status names the figure the Gain mode plays; Manual adds nothing.
    {
        const auto line = [&](GainMode mode) {
            HostSettings s{-30, 1, 0, mode};
            return host_status(estimated, stereo, true, s).text;
        };
        const auto expected =
            " Estimated gain " + detail::fixed_text(*estimated.gains().estimate_db, 1) + " dB.";
        require(contains(line(GainMode::estimate), expected) &&
                    contains(line(GainMode::no_clipping), " Clip-safe gain ") &&
                    !contains(line(GainMode::set), " plays ") &&
                    !contains(line(GainMode::estimate), "−"),
                "the gain the mode plays in Status: " + line(GainMode::estimate) + " | " +
                    line(GainMode::no_clipping));
    }
    // PLUG-44: Tail shows only when it says more than the filter's
    // Length: 3 taps ring out for 2 frames, but a Latency of 256 frames
    // adds to that; the title gives the release version, without the
    // build's suffix.
    {
        require(!has_fact(loud, "Tail") && loud.filter_length == "0.1 ms",
                "Tail repeats the filter's length");
        auto later = facts(stereo);
        later.tail_frames = 258;
        require(has_fact(host_report(f, later), "Tail"),
                "Tail hidden although the Latency lengthens it");
        require(!contains(r.title, "+") && contains(reference(r, "Software"), "Convolver"),
                "title: " + r.title);
    }
    // PLUG-44: the Latency values hosts' own controls show.
    require(latency_value_text(0, 48000) == "0 frames" &&
                latency_value_text(256, 48000) == "256 frames (5.3 ms)" &&
                latency_value_text(1024, 0) == "1024 frames",
            "Latency value text: " + latency_value_text(256, 48000));
    require(r.filter_name == "Saved filter (no name)" && r.filter_note().empty(),
            "filter row: " + r.filter_name + " / " + r.filter_note());
    require(reference(r, "Filter source") == "the project or preset (request 1 in the log)",
            "filter source: " + reference(r, "Filter source"));
    require(r.settings == settings_words({-6, .25}, HostDrySignal::present), "settings words");
    require(!contains(reference(r, "Software"), "Session:"), "software line");
    require(
        contains(report_text(r), "Settings: " + r.settings + "\n") &&
            contains(report_text(r),
                     "Host audio settings: 44100 Hz, 2 in → 2 out ✓ matches the filter\n") &&
            contains(report_text(r), "Filter values: 44100 Hz, 2 in → 2 out, 0.1 ms (3 taps)\n") &&
            contains(report_text(r),
                     "Filter source: the project or preset (request 1 in the log)\n"),
        "report text:\n" + report_text(r));
    // Active: the status word says it; nothing is wrong, so there is no
    // problem, fix or action, and the heading and Audio section say what
    // plays (PLUG-22).
    require(r.plays.empty() && r.problem.empty() && r.fix.empty() && r.action.empty() &&
                r.explanation.empty(),
            "active message: " + r.explanation);

    // Before the host starts: what is known.
    const auto unstarted = host_report(HostFilter(8), facts(std::nullopt));
    // PLUG-44: no Routing without a filter, and the heading's "No filter loaded" is not
    // said again in the message.
    require(fact(unstarted, "Host audio settings").value == "Not sent by the host yet" &&
                !has_fact(unstarted, "Routing") && !has_fact(unstarted, "Theoretical peak") &&
                !has_reference(unstarted, "Host block size") &&
                !contains(report_text(unstarted), "Filter values:"),
            "facts before start");
    require(unstarted.filter_name == "No filter loaded" && unstarted.problem.empty() &&
                contains(unstarted.plays, "Nothing plays") &&
                contains(unstarted.plays, "host starts"),
            "empty filter row: " + unstarted.plays);

    // A refused file while the previous filter plays: the problem shows in
    // the fact, naming the refused file, and the file in the row.
    HostFilter refused(8);
    refused.load(HostState{filter(44100, 2)}, stereo, [](const HostPlayback&) {});
    try {
        refused.load(
            HostState{filter(48000, 2)}, stereo, [](const HostPlayback&) {},
            HostRequest{HostFilterSource::file, "/filters/room-48k.cfg"});
    } catch (const std::invalid_argument&) {
    }
    const auto rr = host_report(refused, facts(stereo));
    require(fact(rr, "Host sample rate").problem &&
                fact(rr, "Host sample rate").note == "the refused file is for 48000 Hz",
            "refused rate: " + fact(rr, "Host sample rate").note);
    const auto window = view::window_content(&rr, true, view::Examples::listed);
    require(rr.status.status == HostStatus::load_failed && window.status_name == "Active" &&
                window.problem == rr.problem && !window.problem.empty() &&
                window.fix == "Choose a filter made for 44100 Hz." &&
                // DIAG-39: the cause too, beside the first remedy.
                window.cause == rr.cause && contains(window.cause, "never resamples") &&
                window.plays == rr.plays && window.filter_note() == rr.filter_note() &&
                window.reference.front().second == rr.explanation &&
                window.tone == view::StatusTone::positive &&
                window.message_tone() == view::StatusTone::failure,
            "the badge, refusal and first remedy: " + window.status_name + " / " + window.problem +
                " / " + window.fix);
    const auto new_rate = host_report(refused, facts(HostLayout{48000, 2, 2}));
    require(view::window_content(&new_rate, true, view::Examples::listed)
                    .fix.find("Try the filter again") != std::string::npos,
            "the refused rate now fits");
    const auto new_buses = host_report(refused, facts(HostLayout{48000, 4, 4}));
    require(view::window_content(&new_buses, true, view::Examples::listed).fix ==
                "Choose a filter for 4 in, 4 out.",
            new_buses.refusal_advice);
    // DIAG-39: on a mono track, a mono filter, or a stereo track for a stereo
    // one (GarageBand has no routing settings); with the cause.
    const HostLayout mono_layout{48000, 1, 1};
    HostFilter on_mono(8);
    on_mono.load(HostState{filter(48000, 1)}, mono_layout, [](const HostPlayback&) {});
    try {
        on_mono.load(
            HostState{filter(48000, 2)}, mono_layout, [](const HostPlayback&) {},
            HostRequest{HostFilterSource::file, "/filters/stereo.cfg"});
    } catch (const std::invalid_argument&) {
    }
    const auto mono_track = host_report(on_mono, facts(mono_layout));
    const auto mono_window = view::window_content(&mono_track, true, view::Examples::listed);
    require(mono_window.fix ==
                    "Choose a mono filter for this mono track, or put Convolver on a stereo "
                    "track." &&
                contains(mono_window.cause, "match the filter's outputs"),
            "a stereo file on a mono track: " + mono_window.fix + " / " + mono_window.cause);
    // A filter no stereo track takes either: a mono filter only.
    HostFilter six_on_mono(8);
    six_on_mono.load(HostState{filter(48000, 1)}, mono_layout, [](const HostPlayback&) {});
    try {
        six_on_mono.load(
            HostState{filter(48000, 6)}, mono_layout, [](const HostPlayback&) {},
            HostRequest{HostFilterSource::file, "/filters/six.cfg"});
    } catch (const std::invalid_argument&) {
    }
    const auto six_report = host_report(six_on_mono, facts(mono_layout));
    require(view::window_content(&six_report, true, view::Examples::listed).fix ==
                "Choose a mono filter for this mono track.",
            "a six-channel file on a mono track: " + six_report.refusal_advice);
    // Once the host's settings change, the remedy answers them, and the
    // refusal's cause, which described the earlier ones, is left to the
    // details (the independent review of DIAG-39).
    for (const auto& now : {HostLayout{48000, 2, 2}, HostLayout{44100, 1, 1}}) {
        const auto changed = host_report(on_mono, facts(now));
        const auto cw = view::window_content(&changed, true, view::Examples::listed);
        require(cw.cause.empty() && !cw.fix.empty() &&
                    contains(cw.reference.front().second, "Cause: "),
                "a channel refusal after the host changed: " + cw.fix + " / " + cw.cause);
    }
    const auto shown = [](const HostFilter& filter, const HostLayout& now) {
        const auto report = host_report(filter, facts(now));
        return view::window_content(&report, true, view::Examples::listed);
    };
    // DIAG-41: also when the new settings still refuse the filter. A
    // four-channel filter refused on a stereo track, which then becomes
    // mono: the box answers the mono track, its problem says the stereo
    // track was then, and the cause, which explained the stereo track, is
    // left to the details, which keep the refusal as it was explained.
    HostFilter four_on_stereo(8);
    four_on_stereo.load(HostState{filter(48000, 2)}, HostLayout{48000, 2, 2},
                        [](const HostPlayback&) {});
    try {
        four_on_stereo.load(
            HostState{filter(48000, 4)}, HostLayout{48000, 2, 2}, [](const HostPlayback&) {},
            HostRequest{HostFilterSource::file, "/filters/quad.cfg"});
    } catch (const std::invalid_argument&) {
    }
    const auto still_stereo = shown(four_on_stereo, HostLayout{48000, 2, 2});
    require(contains(still_stereo.problem, "2 inputs and 2 outputs") && !still_stereo.cause.empty(),
            "the refusal as the host still is: " + still_stereo.problem);
    const auto now_mono = shown(four_on_stereo, HostLayout{48000, 1, 1});
    require(now_mono.fix == "Choose a mono filter for this mono track." && now_mono.cause.empty() &&
                contains(now_mono.problem, "has 4 inputs and 4 outputs") &&
                contains(now_mono.problem, "2 inputs and 2 outputs at the time") &&
                contains(now_mono.problem, "changed since") &&
                contains(now_mono.reference.front().second, "2 inputs and 2 outputs"),
            "a channel refusal after the track became mono: " + now_mono.problem + " / " +
                now_mono.cause + " / " + now_mono.fix);
    // A rate refusal at 44100 Hz, then a host at 96000 Hz: a filter made for
    // 96000 Hz, and 44100 Hz only as the rate then.
    const auto now_96k = shown(refused, HostLayout{96000, 2, 2});
    require(now_96k.fix == "Choose a filter made for 96000 Hz." && now_96k.cause.empty() &&
                contains(now_96k.problem, "is for 48000 Hz") &&
                contains(now_96k.problem, "44100 Hz at the time") &&
                contains(now_96k.problem, "changed since") &&
                contains(now_96k.reference.front().second, "44100 Hz"),
            "a rate refusal after the host changed rate: " + now_96k.problem + " / " +
                now_96k.cause + " / " + now_96k.fix);
    // Only the settings the refusal named: a rate refusal still describes
    // a host whose channels alone changed.
    const auto more_channels = shown(refused, HostLayout{44100, 4, 4});
    require(contains(more_channels.problem, "44100 Hz") && !more_channels.cause.empty(),
            "a rate refusal after a channel change: " + more_channels.problem);
    // A list's problem names the rate and the channels.
    HostFilter list_refused(8);
    list_refused.load(HostState{filter(48000, 2)}, HostLayout{48000, 2, 2},
                      [](const HostPlayback&) {});
    HostState fast_list;
    fast_list.list = std::make_shared<const HostList>(HostList{
        {1, false, false, "fast.cfg", std::make_shared<const Configuration>(filter(96000, 2))},
        {2, false, false, "faster.cfg", std::make_shared<const Configuration>(filter(192000, 2))}});
    try {
        list_refused.load(
            fast_list, HostLayout{48000, 2, 2}, [](const HostPlayback&) {},
            HostRequest{HostFilterSource::file, "/filters/rates.txt"});
    } catch (const std::invalid_argument&) {
    }
    const auto list_now = shown(list_refused, HostLayout{44100, 2, 2});
    require(list_refused.rejection() && list_refused.rejection()->list &&
                list_now.problem == "No entry in the list fitted 48000 Hz with 2 inputs and 2 "
                                    "outputs, the host's settings at the time; the host's "
                                    "settings have changed since." &&
                list_now.cause.empty(),
            "a refused list after the host changed rate: " + list_now.problem);
    // A refusal for the plug-in's own limit, not the host's settings: the
    // same problem and cause whatever the host has since (review of
    // 02bfa6e).
    HostFilter too_wide(8);
    too_wide.load(HostState{filter(48000, 2)}, HostLayout{48000, 2, 2}, [](const HostPlayback&) {});
    try {
        too_wide.load(
            HostState{filter(48000, 10)}, HostLayout{48000, 2, 2}, [](const HostPlayback&) {},
            HostRequest{HostFilterSource::file, "/filters/ten.cfg"});
    } catch (const std::invalid_argument&) {
    }
    const auto wide_before = shown(too_wide, HostLayout{48000, 2, 2});
    const auto wide_mono = shown(too_wide, HostLayout{48000, 1, 1});
    require(contains(wide_mono.problem, "which this plug-in cannot take") &&
                wide_mono.problem == wide_before.problem &&
                contains(wide_mono.cause, "1 to 8 channels") &&
                !contains(wide_mono.problem, "at the time"),
            "a refusal for the plug-in's limit after the track became mono: " + wide_mono.problem +
                " / " + wide_mono.cause);
    // A refusal an adapter records (a file read for the host's settings)
    // carries those its message names too: here the channels.
    HostFilter rejected(8);
    rejected.load(HostState{filter(48000, 2)}, HostLayout{48000, 2, 2}, [](const HostPlayback&) {});
    const auto quad = filter(48000, 4);
    rejected.reject(
        HostFailureKind::channels,
        {.problem = "the filter has 4 inputs and 4 outputs, and the host gives the plug-in 2 "
                    "inputs and 2 outputs",
         .cause = "A filter plays only with the outputs it was made for.",
         .fix = "Load a filter made for 2 inputs and 2 outputs."},
        HostRequest{HostFilterSource::file, "/filters/quad.cfg"}, &quad, HostLayout{0, 2, 2});
    const auto rejected_mono = shown(rejected, HostLayout{48000, 1, 1});
    require(rejected_mono.cause.empty() && contains(rejected_mono.problem, "at the time"),
            "an adapter's refusal after the track became mono: " + rejected_mono.problem);
    HostRequest other_file{HostFilterSource::file, "/presets/Alternative.vstpreset"};
    other_file.preset = "Stereo echo";
    refused.reject(HostFailureKind::state_unreadable, {.problem = "Unreadable preset."},
                   other_file);
    require(host_report(refused, facts(stereo)).filter_note() ==
                "Could not load “Alternative.vstpreset”.",
            "the refusal must name the file that was chosen");
    const auto unknown = host_report(refused, facts(std::nullopt));
    const auto waiting_badge = view::window_content(&unknown, true, view::Examples::listed);
    require(waiting_badge.status_name == "Waiting for host" &&
                waiting_badge.tone == view::StatusTone::plain &&
                waiting_badge.message_tone() == view::StatusTone::failure,
            "a refusal tinted the badge before the host supplied settings");
    // PLUG-44: the note names the refused file; the message says once what
    // becomes of the kept filter.
    require(rr.filter_note() == "Could not load “room-48k.cfg”." &&
                rr.plays == "The previous filter keeps playing." &&
                reference(rr, "Refused file") == "/filters/room-48k.cfg (request 2 in the log)",
            "refused file: " + rr.filter_note());
    // DIAG-44: the saved list is named in the heading. The user needs to
    // know which of its entries plays, even without the original files.
    {
        const HostLayout track{48000, 2, 2};
        HostFilter playing(8);
        HostState state;
        state.list = std::make_shared<const HostList>(
            HostList{{1, false, false, "echo-48000-stereo/filter.cfg",
                      std::make_shared<const Configuration>(filter(48000, 2))},
                     {2, false, false, "repeat-96000-stereo/filter.cfg",
                      std::make_shared<const Configuration>(filter(96000, 2))}});
        HostRequest restored{HostFilterSource::state, "", 1};
        restored.name = "echo-48k-repeat-96k.txt";
        playing.load(state, track, [](const HostPlayback&) {}, restored);
        try {
            playing.load(
                HostState{filter(44100, 2)}, track, [](const HostPlayback&) {},
                HostRequest{HostFilterSource::file, "/work/echo-44100-stereo/filter.cfg"});
        } catch (const std::invalid_argument&) {
        }
        const auto report = host_report(playing, facts(track));
        const auto window_list = view::window_content(&report, true, view::Examples::listed);
        require(
            window_list.filter_note() == "Could not load “echo-44100-stereo/filter.cfg”.\n"
                                         "Still playing “echo-48000-stereo/filter.cfg”\n"
                                         "From “echo-48k-repeat-96k.txt”." &&
                window_list.plays.empty() && window_list.cause.empty() &&
                window_list.problem.starts_with("The new filter is for 44100 Hz.") &&
                window_list.problem.ends_with(" is running at 48000 Hz.") &&
                window_list.fix == "Choose a filter made for 48000 Hz." &&
                // PLUG-102: the two parts apart, for the window's problems area.
                report.filter_refused == "Could not load “echo-44100-stereo/filter.cfg”." &&
                report.filter_playing == "Still playing “echo-48000-stereo/filter.cfg”\n"
                                         "From “echo-48k-repeat-96k.txt”." &&
                contains(reference(report, "Refused file"), "/work/echo-44100-stereo/filter.cfg") &&
                contains(report.explanation, "44100 Hz") &&
                decode_report(encode_report(report)) == report,
            "saved list and refused echo: " + window_list.filter_note() + " / " +
                window_list.problem);
    }
#ifdef __APPLE__
    // The same two example folders as GarageBand's Downloads check. Exercise
    // the hosting service's advice without asking macOS for file access.
    {
        const auto* program = getprogname();
        const auto* home = std::getenv("HOME");
        require(home && *home, "no home folder for the Downloads example");
        const auto choice =
            std::filesystem::path(home) / "Downloads/session/echo-44100-stereo/filter.cfg";
        HostFilter playing(8);
        playing.load(
            HostState{filter(44100, 2)}, stereo, [](const HostPlayback&) {},
            HostRequest{
                HostFilterSource::file,
                "/Library/Application Support/Convolver/examples/echo-44100-stereo/filter.cfg"});
        setprogname("AUHostingServiceXPC_arrow");
        const auto advice = detail::hosting_service_advice(choice, " (permission denied)");
        require(advice.has_value(), "no Audio Unit advice for Downloads");
        playing.reject(HostFailureKind::filter_file,
                       {.problem = "filter.cfg: cannot read this file",
                        .cause = advice->cause,
                        .fix = advice->fix},
                       HostRequest{HostFilterSource::file, choice.string()});
        const auto report = host_report(playing, facts(stereo));
        setprogname(program);
        require(report.filter_note() ==
                        "Could not load “Downloads/…/echo-44100-stereo/filter.cfg”.\n"
                        "Still playing “Convolver/examples/echo-44100-stereo/filter.cfg”." &&
                    report.problem == "macOS prevents this Audio Unit from reading Downloads." &&
                    contains(report.refusal_advice, "Music/Convolver") &&
                    contains(report.explanation, "permission denied") && report.cause.empty(),
                "Audio Unit copy in Downloads: " + report.filter_note() + " / " + report.problem);
    }
#endif
    // DIAG-33: a refused file and the kept filter that share a name are
    // told apart by folder, or the kept one as last loaded for the same
    // file; a refusal with its own fix shows its cause in the box.
    {
        HostFilter same(8);
        same.load(
            HostState{filter(44100, 2)}, stereo, [](const HostPlayback&) {},
            HostRequest{HostFilterSource::file, "/Users/me/Music/Convolver/filter.cfg"});
        const detail::Advice unreadable{.problem = "filter.cfg: cannot read this file",
                                        .cause = "The host runs plug-ins in Apple's Audio Unit "
                                                 "hosting process, which macOS never lets "
                                                 "read the Downloads folder.",
                                        .fix = "Copy the file into your Music folder."};
        same.reject(HostFailureKind::filter_file, unreadable,
                    HostRequest{HostFilterSource::file, "/Users/me/Downloads/filter.cfg"});
        const auto r1 = host_report(same, facts(stereo));
        const auto w1 = view::window_content(&r1, true, view::Examples::listed);
        require(r1.filter_note() == "Could not load “Downloads/filter.cfg”.\n"
                                    "Still playing “Convolver/filter.cfg”." &&
                    r1.plays.empty() && w1.cause == unreadable.cause && w1.fix == unreadable.fix &&
                    w1.problem == "filter.cfg: cannot read this file.",
                "same names, other folders: " + r1.filter_note() + " / " + r1.plays + " / " +
                    w1.cause);
        same.reject(HostFailureKind::filter_file, unreadable,
                    HostRequest{HostFilterSource::file, "/Volumes/Old/Convolver/filter.cfg"});
        const auto r2 = host_report(same, facts(stereo));
        require(r2.filter_note() == "Could not load “Old/Convolver/filter.cfg”.\n"
                                    "Still playing “Music/Convolver/filter.cfg”." &&
                    r2.plays.empty(),
                "same names, same folder names: " + r2.filter_note() + " / " + r2.plays);
        same.reject(HostFailureKind::filter_file, unreadable,
                    HostRequest{HostFilterSource::file, "/Users/me/Music/Convolver/filter.cfg"});
        const auto r3 = host_report(same, facts(stereo));
        require(r3.filter_note() == "Could not load “Convolver/filter.cfg”.\n"
                                    "Still playing “Convolver/filter.cfg” (last loaded version)." &&
                    r3.plays.empty(),
                "the same file: " + r3.filter_note() + " / " + r3.plays);
        same.reject(HostFailureKind::filter_file, unreadable,
                    HostRequest{HostFilterSource::file, "/Users/me/Downloads/other.cfg"});
        const auto r4 = host_report(same, facts(stereo));
        require(r4.filter_note() == "Could not load “other.cfg”.\n"
                                    "Still playing “Convolver/filter.cfg”." &&
                    r4.plays.empty(),
                "other names: " + r4.filter_note() + " / " + r4.plays);
        same.reject(HostFailureKind::filter_file, unreadable,
                    HostRequest{HostFilterSource::file, "/filter.cfg"});
        const auto r5 = host_report(same, facts(stereo));
        require(r5.filter_note() == "Could not load “/filter.cfg”.\n"
                                    "Still playing “Convolver/filter.cfg”." &&
                    r5.plays.empty(),
                "a file at the root: " + r5.filter_note() + " / " + r5.plays);
        // Kept from a project or preset that saved the filter's name.
        HostFilter saved(8);
        HostRequest restored{HostFilterSource::state, "", 3};
        restored.name = "filter.cfg";
        saved.load(HostState{filter(44100, 2)}, stereo, [](const HostPlayback&) {}, restored);
        saved.reject(HostFailureKind::filter_file, unreadable,
                     HostRequest{HostFilterSource::file, "C:\\Users\\me\\Downloads\\filter.cfg"});
        const auto r6 = host_report(saved, facts(stereo));
        require(r6.filter_note() == "Could not load “Downloads/filter.cfg”.\n"
                                    "Still playing “filter.cfg” (saved copy)." &&
                    r6.plays.empty(),
                "kept from saved state: " + r6.filter_note() + " / " + r6.plays);
    }
    // DIAG-28: state the host restored or chose (its preset menu) is a
    // refused preset, not a file, in the file lines.
    {
        HostFilter host_preset(8);
        host_preset.load(HostState{filter(44100, 2)}, stereo, [](const HostPlayback&) {});
        host_preset.reject(HostFailureKind::state_unreadable, {.problem = "Unreadable preset."},
                           HostRequest{HostFilterSource::state, "", 3});
        const auto rs = host_report(host_preset, facts(stereo));
        require(reference(rs, "Refused preset") == "the project or preset (request 3 in the log)" &&
                    !has_reference(rs, "Refused file"),
                "refused preset: " + reference(rs, "Refused preset"));
    }
    require(
        contains(report_text(rr), "Host sample rate: 44100 Hz; the refused file is for 48000 Hz\n"),
        "refused report text:\n" + report_text(rr));
    // PLUG-44: a file refused for another reason (unreadable) leaves the
    // one Host line, as nothing about the host differs. The message names
    // both files (jrp's review of 735b0af): the kept one "keeps playing"
    // only while the host plays it, and "is still selected" once stopped
    // or bypassed, when it is not heard.
    {
        HostFilter unreadable(8);
        unreadable.load(
            HostState{filter(44100, 2)}, stereo, [](const HostPlayback&) {},
            HostRequest{HostFilterSource::file, "/filters/room.cfg"});
        unreadable.reject(HostFailureKind::filter_file,
                          {.problem = "/filters/broken.wav could not be read."},
                          HostRequest{HostFilterSource::file, "/filters/broken.wav"});
        const auto ru = host_report(unreadable, facts(stereo));
        const auto dry = host_report(unreadable, facts(stereo, HostSettings{0, 0, 0}));
        require(!contains(dry.filter_note(), "Still playing") &&
                    contains(dry.plays, "“room.cfg” is still selected. Only the dry signal plays"),
                "refusal at Mix 0%: " + dry.filter_note() + " / " + dry.plays);
        auto stopped = facts(stereo);
        stopped.running = false;
        auto bypassed = facts(stereo);
        bypassed.bypassed = true;
        require(!contains(host_report(unreadable, stopped).filter_note(), "Still playing") &&
                    host_report(unreadable, stopped).plays ==
                        "The filter “room.cfg” is still selected.",
                "stopped after refusal");
        const auto rb = host_report(unreadable, bypassed);
        require(view::window_content(&rb, true, view::Examples::listed).status_name == "Bypassed" &&
                    !contains(rb.filter_note(), "Still playing"),
                "refused while bypassed");
        unreadable.fail_activation(nullptr);
        const auto silent = host_report(unreadable, bypassed);
        require(view::window_content(&silent, true, view::Examples::listed).status_name ==
                        "Load failed" &&
                    contains(silent.plays, "plays silence"),
                "the retained filter cannot start");
        require(has_fact(ru, "Host audio settings") && !has_fact(ru, "Host sample rate") &&
                    ru.filter_note() == "Could not load “broken.wav”.\nStill playing “room.cfg”." &&
                    ru.problem.rfind("broken.wav could not be read", 0) == 0 && ru.plays.empty() &&
                    contains(ru.explanation, "The filter “room.cfg” keeps playing.") &&
                    rb.plays == "The filter “room.cfg” is still selected. Bypass is on: the input "
                                "plays unfiltered.",
                "unreadable refusal: " + ru.filter_note() + " | " + ru.problem + " | " + ru.plays);
    }
    // VST3-11: the window's Reload and its watch on the files take the
    // accepted file's path and files, never a refused one's or saved state's.
    require(rr.filter_path.empty() && rr.filter_files.empty(), "path from saved state");
    HostFilter chosen(8);
    HostRequest from_file{HostFilterSource::file, "/filters/room.cfg"};
    from_file.files = {"/filters/room.cfg", "/filters/left.wav", "/filters/right.wav"};
    chosen.load(HostState{filter(44100, 2)}, stereo, [](const HostPlayback&) {}, from_file);
    try {
        chosen.load(
            HostState{filter(48000, 2)}, stereo, [](const HostPlayback&) {},
            HostRequest{HostFilterSource::file, "/filters/room-48k.cfg"});
    } catch (const std::invalid_argument&) {
    }
    const auto rc = host_report(chosen, facts(stereo));
    require(rc.filter_path == "/filters/room.cfg" && rc.filter_files == from_file.files,
            "accepted file's path and files: " + rc.filter_path);
    // PLUG-22: a file's name keeps its extension; saved state shows the
    // name saved beside it, and the generic words only without one.
    require(rc.filter_name == "room.cfg", "file name: " + rc.filter_name);
    HostFilter named(8);
    HostRequest saved_name;
    saved_name.name = "Living room 48k.cfg";
    named.load(HostState{filter(44100, 2)}, stereo, [](const HostPlayback&) {}, saved_name);
    require(host_report(named, facts(stereo)).filter_name == "Living room 48k.cfg" &&
                host_report(named, facts(stereo)).filter_path.empty(),
            "saved name: " + host_report(named, facts(stereo)).filter_name);
    HostFilter unnamed(8);
    unnamed.load(HostState{filter(44100, 2)}, stereo, [](const HostPlayback&) {});
    require(host_report(unnamed, facts(stereo)).filter_name == "Saved filter (no name)",
            "no saved name: " + host_report(unnamed, facts(stereo)).filter_name);
    // PLUG-53 (jrp, 26 November 2026): a named preset's own name heads the
    // window, whether restored or chosen, and the file lines keep the filter
    // file's name; the kept filter after a refusal is named the same way. A
    // filter file chosen afterwards clears the name.
    {
        HostState echo{filter(44100, 2)};
        echo.preset_name = "Stereo echo";
        HostRequest restored;
        restored.name = "impulse.wav";
        HostFilter named_preset(8);
        named_preset.load(HostState{echo}, stereo, [](const HostPlayback&) {}, restored);
        const auto rp = host_report(named_preset, facts(stereo));
        require(rp.filter_name == "Stereo echo" && rp.filter_saved_name == "impulse.wav" &&
                    reference(rp, "Filter source")
                            .rfind("impulse.wav, from the project or preset (request ", 0) == 0,
                "restored preset: " + rp.filter_name + " | " + rp.filter_saved_name + " | " +
                    reference(rp, "Filter source"));
        HostRequest chosen_preset{HostFilterSource::file, "/presets/Stereo echo.vstpreset", 7};
        chosen_preset.name = "impulse.wav";
        chosen_preset.kind = HostRequestKind::chosen_file;
        named_preset.load(HostState{echo}, stereo, [](const HostPlayback&) {}, chosen_preset);
        try {
            named_preset.load(
                HostState{filter(48000, 2)}, stereo, [](const HostPlayback&) {},
                HostRequest{HostFilterSource::file, "/filters/room-48k.cfg"});
        } catch (const std::invalid_argument&) {
        }
        const auto rk = host_report(named_preset, facts(stereo));
        require(rk.filter_name == "Stereo echo" &&
                    reference(rk, "Filter source") ==
                        "impulse.wav, from /presets/Stereo echo.vstpreset (request 7 in the log)" &&
                    contains(rk.filter_note(), "Still playing “Stereo echo”"),
                "chosen preset, then refused: " + rk.filter_name + " | " +
                    reference(rk, "Filter source") + " | " + rk.plays);
        HostRequest direct{HostFilterSource::file, "/filters/room.wav", 9};
        direct.kind = HostRequestKind::chosen_file;
        named_preset.load(HostState{filter(44100, 2)}, stereo, [](const HostPlayback&) {}, direct);
        const auto rd = host_report(named_preset, facts(stereo));
        // A name the state could not save again is not kept (so no save
        // can fail on it): the heading falls back to the saved file name.
        HostState unstorable{filter(44100, 2)};
        unstorable.preset_name = "Bad\x01name";
        HostFilter dropped(8);
        dropped.load(HostState{unstorable}, stereo, [](const HostPlayback&) {}, restored);
        require(host_report(dropped, facts(stereo)).filter_name == "impulse.wav" &&
                    dropped.accepted().preset.empty(),
                "unstorable preset name: " + host_report(dropped, facts(stereo)).filter_name);
        require(rd.filter_name == "room.wav" && rd.filter_saved_name == "room.wav" &&
                    reference(rd, "Filter source") == "/filters/room.wav (request 9 in the log)",
                "direct file after a preset: " + rd.filter_name + " | " +
                    reference(rd, "Filter source"));
    }
    // A stereo filter the host started on a mono track: not playing.
    HostFilter idle(8);
    idle.load(HostState{filter(44100, 2)}, std::nullopt);
    static_cast<void>(test::started(idle, {44100, 1, 1}));
    const auto ri = host_report(idle, facts(HostLayout{44100, 1, 1}));
    require(fact(ri, "Host channels").problem &&
                fact(ri, "Host channels").note == "the filter has 2 in → 2 out" &&
                fact(ri, "Routing").note == "(not playing)" && ri.filter_note().empty(),
            "mono track facts: " + report_text(ri));

    // PLUG-10: a Latency chosen but not yet in use (not applied yet, or it
    // could not be). PLUG-44: the window's Latency row says so
    // (latency_waits), not the message again.
    auto waiting_facts = facts(stereo, {0, 1, 1024});
    waiting_facts.latency_frames = 256;
    const auto waiting = host_report(f, waiting_facts);
    require(!contains(waiting.explanation, "Latency") && waiting.note.empty(),
            "waiting latency said again in the message: " + waiting.explanation);
    // DIAG-10: the Status line says so too, in short.
    require(contains(waiting.status.text, " Latency 1024 frames not in use yet.") &&
                !contains(r.status.text, "Latency"),
            "waiting latency Status: " + waiting.status.text);
    require(waiting.latency_waits && !r.latency_waits && waiting.sample_rate == 44100,
            "latency waits field");
    // AU-19 (jrp's review, 22 November 2026): with no processor, the chosen
    // Latency is selected for the next start, never waiting; while one
    // plays, neither.
    auto stopped_facts = facts(stereo, {0, 1, 1024});
    stopped_facts.running = false;
    const auto stopped = host_report(f, stopped_facts);
    require(stopped.latency_next_start && !stopped.latency_waits && !r.latency_next_start &&
                !waiting.latency_next_start,
            "latency selected for the next start");
    // The window receives it through the encoded report.
    const auto decoded = decode_report(encode_report(stopped));
    require(decoded && decoded->latency_next_start, "latency_next_start not encoded");
}

std::optional<std::string> log_variable() {
#ifdef _WIN32 // _dupenv_s copies the value, as MSVC asks instead of getenv.
    char* value = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&value, &length, "CONVOLVER_LOG") == 0 && value) {
        std::string copy(value);
        std::free(value);
        return copy;
    }
#else
    if (const char* value = std::getenv("CONVOLVER_LOG"))
        return std::string(value);
#endif
    return std::nullopt;
}
void set_log_variable(const std::optional<std::string>& value) {
#ifdef _WIN32
    _putenv_s("CONVOLVER_LOG", value ? value->c_str() : "");
#else
    if (value)
        setenv("CONVOLVER_LOG", value->c_str(), 1);
    else
        unsetenv("CONVOLVER_LOG");
#endif
}

// Copy diagnostics: the report and this instance's own lines from the log.
void diagnostics() {
    const auto folder = ::convolver::test::create_temp_folder("convolver-host-report-test");
    const auto path = folder / "Convolver.log";
    const auto earlier = log_variable();
    set_log_variable(path.string());
    {
        // Lines from another process and another instance, which are left out.
        std::ofstream other(path, std::ios::binary);
        other << "2026-10-25 10:00:00 Convolver 0.6.0 Test #7 in other (process 1): not mine\n";
        other << "2026-10-25 10:00:00 Convolver 0.6.0 Editor in other (process 1): not mine\n";
    }
    host_log("Test #7", "first of mine");
    host_log("Test #70", "another instance");
    // DIAG-34: the windows' shared lines (Recent Filters) of this process.
    host_log("Editor", "shared by the windows");
    host_log("Test #7", "second of mine", false);
    HostFilter f(8);
    auto r = host_report(f, facts(std::nullopt));
    const auto text = diagnostics_text(r, "Test #7", std::nullopt);
    require(contains(text, report_text(r)), "diagnostics lack the report");
    require(contains(text, "Output meters: none, as the host has not started the plug-in.\n"),
            "diagnostics without meters:\n" + text);
    require(contains(text, ": first of mine\n") && contains(text, ": second of mine\n") &&
                contains(text, ": shared by the windows\n") &&
                contains(text, "Session: Convolver "),
            "diagnostics lack this instance's lines:\n" + text);
    require(!contains(text, "not mine") && !contains(text, "another instance"),
            "diagnostics hold other lines:\n" + text);
    require(contains(text, "first of mine") &&
                text.find("first of mine") < text.find("second of mine"),
            "log lines out of order");
    require(r.log_path == path.string() && contains(reference(r, "Log"), path.string()),
            "log line: " + reference(r, "Log"));
    // At most the last lines asked for.
    for (int i = 0; i < 50; ++i)
        host_log("Test #7", "line " + std::to_string(i));
    // The reader asks for 64 KiB. A shorter file (including one shortened
    // after seeking) ends in ordinary EOF, even with an earlier system error.
    errno = EACCES;
    const auto recent = host_log_recent("Test #7", 5);
    require(contains(recent, ": line 49\n") && contains(recent, ": line 45\n") &&
                !contains(recent, ": line 44\n"),
            "recent lines:\n" + recent);
    {
        // Another instance can still have the log open for writing.
        std::ofstream writer(path, std::ios::binary | std::ios::app);
        writer << "another instance\n" << std::flush;
        require(writer && host_log_recent("Test #7", 5) == recent,
                "copying diagnostics failed with a concurrent log writer");
    }
    std::filesystem::resize_file(path, 0);
    errno = EACCES;
    require(host_log_recent("Test #7").empty(), "a truncated log was reported as unreadable");
    {
        std::ofstream prefix(path, std::ios::binary);
        prefix << std::string(70000, 'x') << '\n';
    }
    host_log("Test #7", "after truncation");
    require(contains(host_log_recent("Test #7"), ": after truncation\n"),
            "a log larger than the read limit lost its last line");
#ifndef _WIN32
    // Opening a directory can succeed. A failed seek or read must not be
    // confused with an empty file.
    set_log_variable(folder.string());
    require(contains(host_log_recent("Test #7"), "Could not read the Convolver log"),
            "a log read failure was reported as ordinary EOF");
    // A loop makes open fail even when the test runs with elevated privileges.
    const auto loop = folder / "log-loop";
    std::filesystem::create_symlink(loop.filename(), loop);
    set_log_variable(loop.string());
    require(
        contains(diagnostics_text(r, "Test #7", std::nullopt), "Could not read the Convolver log"),
        "an unreadable log was reported as empty");
    // The log turned off on purpose.
    set_log_variable(std::string());
    r = host_report(f, facts(std::nullopt));
    require(contains(reference(r, "Log"), "turned off"), "log turned off: " + reference(r, "Log"));
    require(contains(diagnostics_text(r, "Test #7", std::nullopt), "(none found)"),
            "no lines without a log");
#endif
    set_log_variable(earlier);
    std::filesystem::remove_all(folder);
}
// DIAG-2: the window's action button for each kind of message: Choose
// Filter… where a new filter puts it right and the window can choose one,
// Copy Diagnostics for a Convolver bug, none otherwise.
void actions() {
    const HostLayout stereo{44100, 2, 2};
    auto choosing = facts(stereo);
    choosing.chooses_files = true;
    HostFilter empty(8);
    require(host_report(empty, choosing).action == "choose filter" &&
                host_report(empty, facts(stereo)).action.empty(),
            "no filter: Choose Filter only where the window chooses files");
    HostFilter refused(8);
    refused.load(HostState{filter(44100, 2)}, stereo, [](const HostPlayback&) {});
    try {
        refused.load(HostState{filter(48000, 2)}, stereo, [](const HostPlayback&) {});
    } catch (const std::invalid_argument&) {
    }
    require(host_report(refused, choosing).action == "choose filter", "refused file");
    HostFilter unprepared(8);
    try {
        unprepared.load(HostState{filter(44100, 2)}, stereo,
                        [](const HostPlayback&) { throw std::bad_alloc(); });
    } catch (const std::invalid_argument&) {
    }
    const auto prepared = host_report(unprepared, choosing);
    require(prepared.action.empty() && contains(prepared.problem, "could not be prepared") &&
                contains(prepared.fix, "Close other projects or programs"),
            "preparation failure: " + prepared.explanation);
    HostFilter bug(8);
    bug.load(HostState{filter(44100, 2)}, stereo, [](const HostPlayback&) {});
    HostFaults totals;
    totals.output_overflow = 2;
    totals.rejected_input = 1;
    static_cast<void>(bug.observe(totals));
    const auto faulted = host_report(bug, choosing);
    require(faulted.problem.starts_with("The output became too large to represent (2 times)") &&
                faulted.note.starts_with("Also: the host sent invalid samples (once). The status "
                                         "shows Audio fault until"),
            "two faults, the most serious first: " + faulted.explanation);
    // Faults are counted with no filter too: the window then says what
    // plays (PLUG-52: the heading's "No filter loaded" says there is no filter) and still
    // offers to choose one.
    HostFilter unfiltered(8);
    static_cast<void>(test::started(unfiltered, stereo));
    HostFaults input;
    input.rejected_input = 3;
    static_cast<void>(unfiltered.observe(input));
    const auto bare = host_report(unfiltered, choosing);
    require(bare.status.status == HostStatus::fault && bare.action == "choose filter" &&
                !contains(bare.explanation, "filter keeps playing") &&
                bare.plays == "Audio passes unchanged." && contains(bare.note, "Choose an IR file"),
            "fault with no filter: " + bare.explanation);
    // A refused file's message names its full path, for the log; the window's
    // problem names only the file.
    const std::string path = "/Users/me/Filters/room.cfg";
    HostFilter named(8);
    named.reject(HostFailureKind::filter_file,
                 {.problem = path + ":2:1: the delay line has 3 values",
                  .cause = "A cause.",
                  .fix = "A fix."},
                 {HostFilterSource::file, path, 1});
    const auto shown = host_report(named, choosing);
    require(shown.problem == "room.cfg:2:1: the delay line has 3 values." &&
                contains(rejected_line(named, true, false), path + ":2:1:"),
            "refused file's name: " + shown.problem);
    // PLUG-52: the other parts name the file too; the reference line keeps
    // the path.
    HostFilter caused(8);
    caused.reject(HostFailureKind::filter_file,
                  {.problem = path + " is for 48000 Hz",
                   .cause = path + " is an IR file used directly as the filter.",
                   .fix = "Replace " + path + ".",
                   .note = "Or rename " + path + "."},
                  {HostFilterSource::file, path, 1});
    const auto parts = host_report(caused, choosing);
    require(parts.cause == "room.cfg is an IR file used directly as the filter." &&
                parts.fix == "Replace room.cfg." && contains(parts.note, "Or rename room.cfg.") &&
                !contains(parts.explanation, path) &&
                contains(reference(parts, "Refused file"), path),
            "refused file's name in every part: " + parts.explanation);
}
// The log's start line gives the same corrective action as the window.
void log_agrees() {
    const HostLayout mono{44100, 1, 1};
    HostFilter f(8);
    f.load(HostState{filter(44100, 2)}, std::nullopt);
    static_cast<void>(test::started(f, mono));
    const auto line = started_line(f, mono, 512, nullptr, false);
    require(
        contains(line, "Put Convolver on a stereo track") &&
            contains(host_report(f, facts(mono)).explanation, "Put Convolver on a stereo track"),
        "log line lacks the mono-track hint: " + line);
    const auto hint = std::string("Put Convolver on a stereo track");
    // A copy: with MSVC a reference to a member the report inherits read as empty.
    const auto explained = host_report(f, facts(mono)).explanation;
    require(explained.find(hint) == explained.rfind(hint), "hint given twice: " + explained);
    // DIAG-12: with no filter, the window says what plays under its "No filter loaded"
    // heading, and the log's start line says "No filter." and then the same.
    struct Unfiltered {
        const char* name;
        HostLayout host;
        HostSettings settings;
        bool bypassed;
        const char* plays;
    };
    const std::vector<Unfiltered> unfiltered{
        {"defaults", {44100, 2, 2}, {}, false, "Audio passes unchanged."},
        {"Gain -20 dB",
         {44100, 2, 2},
         {-20, 1},
         false,
         "Audio passes at -20.0 dB, set by Gain and Mix."},
        {"bypassed at Gain -20 dB",
         {44100, 2, 2},
         {-20, 1},
         true,
         "Bypass is on: audio passes unchanged."},
        {"2 in, 6 out",
         {44100, 2, 6},
         {},
         false,
         "Inputs and outputs differ, so Convolver plays silence."},
    };
    for (const auto& c : unfiltered) {
        HostFilter none(8);
        auto x = facts(c.host, c.settings);
        x.bypassed = c.bypassed;
        const auto window = host_report(none, x).plays;
        const auto log = started_line(none, c.host, 512, &c.settings, c.bypassed);
        require(window == c.plays, std::string(c.name) + ": the window says " + window);
        require(contains(log, std::string(" frames. No filter. ") + c.plays + " Settings: "),
                std::string(c.name) + ": the log says " + log);
    }
}
// PERF-33: fixed_text() and general_text() write with std::to_chars; their
// text is byte for byte what the std::ostringstream they replaced wrote (in
// the classic locale), and what printf writes in the C locale (in a comma locale, still with a
// point), for every precision the plug-ins use and more, at both signs and the edges.
std::string stream_text(double value, int precision, bool fixed, bool plus) {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    if (plus)
        out << std::showpos;
    if (fixed)
        out << std::fixed;
    out.precision(precision);
    out << value;
    return out.str();
}
std::string printf_reference(double value, int precision, bool fixed, bool plus) {
    // On the stack: a std::vector here cost about 13 microseconds a call
    // under libc++ with sanitizers, the library macOS uses (CI-75).
    std::array<char, 512> text{};
    const int length =
        fixed ? (plus ? std::snprintf(text.data(), text.size(), "%+.*f", precision, value)
                      : std::snprintf(text.data(), text.size(), "%.*f", precision, value))
              : (plus ? std::snprintf(text.data(), text.size(), "%+.*g", precision, value)
                      : std::snprintf(text.data(), text.size(), "%.*g", precision, value));
    return {text.data(), static_cast<std::size_t>(length)};
}
void decimal_text(bool c_locale) {
    std::vector<double> values{0.0,
                               -0.0,
                               0.05,
                               -0.05,
                               0.15,
                               0.25,
                               1.25,
                               2.5,
                               -2.5,
                               0.125,
                               9.95,
                               99.95,
                               999.95,
                               1e-7,
                               123456789.0,
                               1e21,
                               -1e300,
                               std::numeric_limits<double>::max(),
                               std::numeric_limits<double>::min(),
                               std::numeric_limits<double>::denorm_min(),
                               std::numeric_limits<double>::infinity(),
                               -std::numeric_limits<double>::infinity(),
                               std::numeric_limits<double>::quiet_NaN(),
                               -std::numeric_limits<double>::quiet_NaN()};
    // Halfway in decimal but not in binary, and every tenth of a dB the
    // window shows.
    for (int i = -1000; i <= 1000; ++i) {
        values.push_back(i / 10.0);
        values.push_back(i / 100.0 + 0.005);
        values.push_back(static_cast<float>(i / 10.0));
    }
    std::mt19937_64 random(33);
    std::uniform_real_distribution<double> exponent(-12, 12);
    std::uniform_real_distribution<double> mantissa(-10, 10);
    for (int i = 0; i < 5000; ++i)
        values.push_back(mantissa(random) * std::pow(10.0, exponent(random)));
    std::size_t compared = 0;
    for (const double value : values)
        for (const bool plus : {false, true}) {
            for (int places = 0; places <= 8; ++places) {
                const std::string text = detail::fixed_text(value, places, plus);
                const std::string stream = stream_text(value, places, true, plus);
                // The message only on a failure: built for each of the
                // 375,000 texts in each locale, it took two thirds of the
                // program's time (CI-75).
                if (text != stream || (c_locale && !std::isnan(value) &&
                                       text != printf_reference(value, places, true, plus)))
                    require(false, "fixed_text(" + printf_reference(value, 17, false, false) +
                                       ", " + std::to_string(places) + (plus ? ", plus" : "") +
                                       ") wrote " + text + ", the stream " + stream);
                ++compared;
            }
            for (int significant = 1; significant <= 8; ++significant) {
                const std::string text = detail::general_text(value, significant, plus);
                const std::string stream = stream_text(value, significant, false, plus);
                if (text != stream || (c_locale && !std::isnan(value) &&
                                       text != printf_reference(value, significant, false, plus)))
                    require(false, "general_text(" + printf_reference(value, 17, false, false) +
                                       ", " + std::to_string(significant) + (plus ? ", plus" : "") +
                                       ") wrote " + text + ", the stream " + stream);
                ++compared;
            }
        }
    std::cout << "decimal text: " << compared << " texts as the stream"
              << (c_locale ? " and printf" : "") << " wrote them\n";
    // jrp's review of 1c80888: the stream follows the rounding mode and
    // to_chars does not (upward, the stream writes 1.25 to one place as
    // "1.3", to_chars "1.2"), so the text follows the stream whatever the mode.
    const int mode = std::fegetround();
    std::size_t changed = 0;
    for (const int rounding : {FE_UPWARD, FE_DOWNWARD, FE_TOWARDZERO}) {
        require(std::fesetround(rounding) == 0, "the rounding mode could not be set");
        for (const double value : {1.25, -1.25, 0.125, 2.5, 0.05, 9.95, 99.95, 1.0 / 3.0})
            for (const bool plus : {false, true})
                for (int precision = 1; precision <= 3; ++precision) {
                    const std::string fixed = detail::fixed_text(value, precision, plus);
                    const std::string general = detail::general_text(value, precision, plus);
                    const std::string fixed_stream = stream_text(value, precision, true, plus);
                    const std::string general_stream = stream_text(value, precision, false, plus);
                    std::fesetround(mode);
                    changed += static_cast<std::size_t>(fixed !=
                                                        detail::fixed_text(value, precision, plus));
                    require(fixed == fixed_stream && general == general_stream,
                            "with rounding mode " + std::to_string(rounding) + ", " +
                                printf_reference(value, 17, false, false) + " to " +
                                std::to_string(precision) + " wrote " + fixed + " and " + general +
                                ", the stream " + fixed_stream + " and " + general_stream);
                    std::fesetround(rounding);
                }
    }
    std::fesetround(mode);
    std::cout << "decimal text: as the stream in every rounding mode (" << changed
              << " texts differ from the nearest mode's)\n";
}

} // namespace

// PLUG-23: a 2-in, 6-out crossover on REAPER's 6 inputs and 6 outputs: the
// Host channels says which inputs are ignored, and Mix has its own note
// (no dry signal), for the window to show by the Mix row.
void wider_inputs() {
    const HostLayout six{48000, 6, 6};
    Configuration x{48000, 2, 6, 0, {}, {}, {}};
    x.paths.push_back({{1.f}, {{0, 1}}, {{0, 1}}});
    x.paths.push_back({{1.f}, {{1, 1}}, {{5, 1}}});
    HostFilter f(8);
    f.load(HostState{x}, six);
    static_cast<void>(test::started(f, six));
    const auto r = host_report(f, facts(six));
    require(r.status.status == HostStatus::active && r.problem.empty(),
            "a crossover on a wider bus is reported as a problem: " + r.explanation);
    const auto channels = fact(r, "Host channels");
    require(channels.value == "6 in → 6 out" && channels.note == "(inputs 3–6 ignored)" &&
                !channels.problem,
            "Channels: " + channels.value + " " + channels.note);
    require(r.mix_note == "The filter's inputs and outputs differ, so there is no dry signal: Mix "
                          "has no effect, and bypass plays silence.",
            "mix note: " + r.mix_note);
    // An empty instance on the same track has a dry signal; a stereo filter
    // on a stereo track has no Mix note.
    HostFilter empty(8);
    require(host_report(empty, facts(six)).mix_note.empty(), "an empty instance has a mix note");
    HostFilter stereo(8);
    stereo.load(HostState{filter(48000, 2)}, HostLayout{48000, 2, 2});
    const auto rs = host_report(stereo, facts(HostLayout{48000, 2, 2}));
    // PLUG-44: a host that matches the filter is one line.
    require(rs.mix_note.empty() && !has_fact(rs, "Host channels") &&
                fact(rs, "Host audio settings").value == "48000 Hz, 2 in → 2 out" &&
                fact(rs, "Host audio settings").note == "✓ matches the filter",
            "a stereo filter has a mix note, or its host's values are repeated");
    // Without a filter and with unequal counts, the host's counts decide.
    HostFilter none(8);
    require(contains(host_report(none, facts(HostLayout{48000, 2, 6})).mix_note,
                     "Inputs and outputs differ"),
            "no mix note for an empty instance with unequal counts");
    // jrp, 7 November 2026: the crossover kept at the wrong rate on the
    // six-channel track, and a failed load with no filter kept, have no dry
    // signal either; PLUG-84 names the mismatch as the reason, as it holds
    // for any kept filter that does not suit the host.
    HostFilter kept(8);
    kept.load(HostState{x}, std::nullopt);
    const HostLayout slower{44100, 6, 6};
    static_cast<void>(test::started(kept, slower));
    const auto rk = host_report(kept, facts(slower, {0, .5}));
    require(rk.mix_note == "The filter does not suit the host's audio settings, so there is no "
                           "dry signal: Mix has no effect, and bypass plays silence." &&
                contains(rk.explanation, "Convolver plays silence.") &&
                contains(rk.settings,
                         "mix 100% wet (the filter does not suit the host's audio settings"),
            "a kept crossover that does not suit the host: " + rk.mix_note + " | " +
                rk.explanation + " | " + rk.settings);
    HostFilter failed(8);
    failed.reject(HostFailureKind::filter_file, {.problem = "The filter file could not be read."});
    const auto rf = host_report(failed, facts(six, {0, .5}));
    require(view::window_content(&rf, true, view::Examples::listed).status_name == "Load failed" &&
                rf.mix_note ==
                    "A load failed and no filter is kept, so there is no dry signal: Mix "
                    "has no effect, and bypass plays silence." &&
                contains(rf.settings, "mix 100% wet (a load failed and no filter is kept"),
            "a failed load with no filter kept: " + rf.mix_note + " | " + rf.settings);
    // The same before the host has started the instance, and on a mono
    // instance (jrp, 7 November 2026).
    for (const auto& host : {std::optional<HostLayout>{}, std::optional{HostLayout{48000, 1, 1}}})
        require(host_report(failed, facts(host, {0, .5})).mix_note == rf.mix_note,
                "a failed load with no filter kept, host " +
                    std::string(host ? "mono" : "unknown") + ": " +
                    host_report(failed, facts(host, {0, .5})).mix_note);
    // An empty instance the adapter could not start, its host no longer
    // known: the report agrees with Status that nothing plays.
    HostFilter unstarted(8);
    unstarted.fail_activation(nullptr);
    const auto ru = host_report(unstarted, facts(std::nullopt, {0, .5}));
    require(!ru.mix_note.empty() && contains(ru.settings, "mix 100% wet") &&
                contains(host_status(unstarted, std::nullopt, true, {0, .5}).text, "Silent: "),
            "an unstarted empty instance: " + ru.mix_note + " | " + ru.settings);
}

// PLUG-27 (jrp, 20 November 2026): a file chosen while the host was not
// playing is kept; a start at another rate (Audacity's placeholder 44.1 kHz)
// is too little evidence to say it is wrong, so Status and the window say it
// is selected and waiting, until the adapter reports that the host played it
// (confirm()); then Silent, waiting, with both rates (PLUG-44: still the
// Waiting status, as the filter stays kept). The log keeps the start's facts.
void awaiting_validation() {
    const HostLayout placeholder{44100, 2, 2};
    const std::string waiting = "Filter selected. Waiting for the host's audio settings.";
    HostFilter f(8);
    HostRequest chosen{HostFilterSource::file, "/filters/room.cfg", 0};
    chosen.kind = HostRequestKind::chosen_file;
    f.load(HostState{filter(48000, 2)}, std::nullopt, {}, chosen, nullptr,
           HostLoadCheck::keep_until_suited);
    auto s = host_status(f, std::nullopt, true, {});
    require(f.awaiting() && s.status == HostStatus::unchecked && s.text == waiting,
            "chosen before any start: " + s.text);
    // The processor that plays, as an adapter's start() builds it.
    HostProcessor playing(test::started(f, placeholder), 64, HostSettings{}, placeholder.inputs);
    s = host_status(f, placeholder, true, {});
    auto r = host_report(f, facts(placeholder));
    require(f.waiting() && f.failure() && !f.shown_failure() && s.status == HostStatus::unchecked &&
                s.text == waiting && contains(r.plays, waiting) &&
                !contains(r.explanation, "44100 Hz"),
            "after a start at a placeholder rate: " + s.text + " | " + r.explanation);
    require(contains(started_line(f, placeholder, 512, nullptr, false), "44100 Hz"),
            "the log no longer says what the start found: " +
                started_line(f, placeholder, 512, nullptr, false));
    // DIAG-34: nor do Mix's note and Bypass's help say that it does not suit
    // the host, while the status hides that; the log's rule still does.
    require(r.mix_note.empty() && r.bypass_silence.empty() &&
                dry_signal_rule(f, std::nullopt) == HostDrySignal::present &&
                dry_signal_rule(f, placeholder) == HostDrySignal::mismatch,
            "a placeholder start's mismatch leaks: " + r.mix_note + " | " + r.bypass_silence);
    // ROBUST-14: no failure is shown while it waits, so a fault the audio
    // side meets shows as Audio fault, and the fault signal is not held over it.
    HostFaults fault;
    fault.rejected_input = 1;
    auto observed = f.observe(fault);
    require(!f.failure_shown() && !observed.held() &&
                host_status(f, placeholder, true, {}).status == HostStatus::fault,
            "a fault while a chosen file awaits validation was held");
    // DIAG-28: the window, the Status parameter and the log name the same
    // status for an actual fault.
    {
        const auto fault_report = host_report(f, facts(placeholder));
        const auto logged = fault_message(observed);
        require(fault_report.status_name == "Audio fault" &&
                    contains(logged, "The status shows Audio fault until"),
                "window and log disagree on a fault: " + fault_report.status_name + " | " + logged);
    }
    playing.hold_fault_signal(f.failure_shown()); // As start() leaves it: not held.
    playing.refuse_call();
    require(playing.fault_to_signal(), "a fault while it waits was not signalled");
    // PLUG-86: confirm() holds the processor's signal itself, as confirming
    // shows the wait (Mismatch), which comes before Audio fault.
    f.confirm(&playing);
    require(!playing.fault_to_signal(), "confirming did not hold the fault signal");
    s = host_status(f, placeholder, true, {});
    require(!f.waiting() && s.status == HostStatus::mismatch &&
                s.text.rfind("Silent, waiting for 48000 Hz", 0) == 0 &&
                contains(s.text, "44100 Hz"),
            "after the host played it: " + s.text);
    // Waiting for settings that suit the filter comes before Audio fault,
    // and the log names the status the host shows (ROBUST-14: it said Load
    // failed; DIAG-28: the same word as the Status parameter's).
    fault.rejected_input = 2;
    observed = f.observe(fault);
    const auto held = fault_message(observed);
    const std::string shown_word =
        host_status_names[static_cast<std::size_t>(host_status(f, placeholder, true, {}).status)];
    require(f.failure_shown() && observed.held() && observed.waits() && shown_word == "Mismatch" &&
                host_report(f, facts(placeholder)).status_name == shown_word &&
                contains(held, "The status shows " + shown_word + " instead of Audio fault") &&
                !contains(held, "Load failed"),
            "a fault while the filter waits for settings: " + held);
    // A start that could not be done at all is shown, not waited out (the
    // independent review): the processor could not be built.
    HostFilter unstarted(8);
    unstarted.load(HostState{filter(48000, 2)}, std::nullopt, {}, chosen, nullptr,
                   HostLoadCheck::keep_until_suited);
    static_cast<void>(test::started(unstarted, HostLayout{48000, 2, 2}));
    unstarted.fail_activation(nullptr);
    s = host_status(unstarted, HostLayout{48000, 2, 2}, true, {});
    require(unstarted.awaiting() && !unstarted.waiting() && s.status == HostStatus::load_failed &&
                s.text.find("Silent: ") == 0,
            "a start that failed is shown as waiting: " + s.text);
    // Restored state does not wait: the earlier rule stands.
    HostFilter restored(8);
    restored.load(HostState{filter(48000, 2)}, std::nullopt, {}, {}, nullptr,
                  HostLoadCheck::keep_until_suited);
    static_cast<void>(test::started(restored, placeholder));
    require(!restored.awaiting() &&
                host_status(restored, placeholder, true, {})
                        .text.rfind("Silent, waiting for 48000 Hz: the host runs at 44100 Hz", 0) ==
                    0,
            "restored state waits as a chosen file does");
    // A file refused while the kept filter waits (here, unreadable) is named
    // under the heading and in the file lines, not only in the log; the
    // status line keeps the kept filter's reason (jrp, 21 November 2026,
    // PLUG-44).
    restored.reject(HostFailureKind::filter_file, {.problem = "The file could not be read."},
                    HostRequest{HostFilterSource::file, "/filters/broken.wav"});
    r = host_report(restored, facts(placeholder));
    s = host_status(restored, placeholder, true, {});
    require(view::window_content(&r, true, view::Examples::listed).status_name == "Mismatch" &&
                r.filter_note() == "Could not load “broken.wav”." &&
                reference(r, "Refused file") == "/filters/broken.wav (request 2 in the log)" &&
                s.status == HostStatus::load_failed &&
                contains(s.text, "the filter is for 48000 Hz, the host runs at 44100 Hz"),
            "a file refused while a kept filter waits: " + r.filter_note() + " | " + s.text);
    // PLUG-84: at Mix 50% too, the kept filter plays silence.
    const auto partial = host_report(restored, facts(placeholder, {0, .5}));
    require(contains(partial.plays, "Convolver plays silence.") &&
                !contains(partial.plays, "dry signal"),
            partial.plays);
    // Status agrees, also once the host's settings are no longer known.
    s = host_status(restored, std::nullopt, true, {0, .5});
    require(s.text.rfind("Silent: ", 0) == 0, "the same, its host no longer known: " + s.text);
    // DIAG-28 (the independent review): a file refused while a chosen filter
    // waits out a placeholder start (PLUG-27) leaves the badge at Waiting
    // for host, plain, not Mismatch: that start judges nothing.
    {
        HostFilter g(8);
        g.load(HostState{filter(48000, 2)}, std::nullopt, {}, chosen, nullptr,
               HostLoadCheck::keep_until_suited);
        static_cast<void>(test::started(g, placeholder));
        g.reject(HostFailureKind::filter_file, {.problem = "The file could not be read."},
                 HostRequest{HostFilterSource::file, "/filters/broken.wav"});
        const auto gr = host_report(g, facts(placeholder));
        const auto window = view::window_content(&gr, true, view::Examples::listed);
        require(g.waiting() && window.status_name == "Waiting for host" &&
                    window.tone == view::StatusTone::plain &&
                    window.message_tone() == view::StatusTone::failure,
                "a file refused during a placeholder start: " + window.status_name);
    }
    // jrp's review of 735b0af: the chosen room.cfg (48 kHz) waits in a 44.1
    // kHz host, then broken.wav is refused. The message explains broken.wav,
    // the latest action, and says the filter is still selected and what it
    // plays at, rather than telling the user to change the rate as the fix.
    f.reject(HostFailureKind::filter_file, {.problem = "/filters/broken.wav could not be read."},
             HostRequest{HostFilterSource::file, "/filters/broken.wav"});
    r = host_report(f, facts(placeholder));
    require(r.problem.rfind("broken.wav could not be read", 0) == 0 &&
                r.plays == "The filter “room.cfg” is still selected and will play at 48000 Hz. "
                           "Convolver plays silence." &&
                !contains(r.fix, "48000 Hz") && r.filter_note() == "Could not load “broken.wav”.",
            "a file refused while a chosen filter waits: " + r.problem + " | " + r.plays + " | " +
                r.fix);
}

// EDGE-1 (jrp, 6 December 2026): a configuration list kept whole, with a
// stereo filter and a crossover for 48 kHz. Where no entry fits the host,
// Status says what plays and waits for the suggested entry's settings, the
// window explains, naming the entries and one setting that plays one, and
// bypass is silent too (PLUG-84); a start that suits an entry plays it and
// the window names it. PLUG-40's list waiting for the host's settings, which
// this replaces, is gone: a list is never refused for settings unknown
// (filter_file_tests' before_host_settles and the native journeys keep the
// list across starts).
void kept_list() {
    auto crossover = filter(48000, 2);
    crossover.output_channels = 6;
    const auto list = std::make_shared<const HostList>(HostList{
        {1, false, false, "stereo48.cfg", std::make_shared<const Configuration>(filter(48000, 2))},
        {2, false, false, "crossover.cfg",
         std::make_shared<const Configuration>(std::move(crossover))}});
    const HostLayout slow{44100, 2, 2}, stereo{48000, 2, 2}, six{48000, 2, 6};
    HostFilter f(8);
    HostState state;
    state.list = list;
    HostRequest request{HostFilterSource::file, "/filters/rates.txt", 0};
    request.kind = HostRequestKind::chosen_file;
    f.load(
        state, slow, [](const HostPlayback&) {}, request, nullptr,
        HostLoadCheck::keep_until_suited);
    require(f.kept_unsuited() && f.list() == list && f.list_entry() &&
                f.list_entry()->label == "stereo48.cfg",
            "a list with no entry for the host not kept, suggesting its stereo entry");
    f.confirm();
    auto s = host_status(f, slow, true, {});
    require(s.status == HostStatus::mismatch &&
                s.text == "Silent, waiting for 48000 Hz: the host runs at 44100 Hz. Details in "
                          "the Convolver log.",
            "status: " + s.text);
    s = host_status(f, slow, true, {}, true);
    require(contains(s.text, "Silent, bypass too, waiting for 48000 Hz"), "bypassed: " + s.text);
    auto r = host_report(f, facts(slow));
    require(contains(r.problem, "No entry in the list fits 44100 Hz with 2 inputs and 2 outputs") &&
                contains(r.cause, "The list keeps stereo48.cfg (48000 Hz, 2 inputs and 2 "
                                  "outputs); crossover.cfg (48000 Hz, 2 inputs and 6 outputs).") &&
                contains(r.fix, "Set the host's project or audio device to 48000 Hz to play "
                                "stereo48.cfg."),
            "explanation: " + r.explanation);
    // DIAG-34: report all list rates in the details. The early hint gives
    // only the rates that suit this track, then says the list is kept.
    {
        const auto choices = std::make_shared<const HostList>(HostList{
            {1, false, false, "slow.cfg", std::make_shared<const Configuration>(filter(44100, 2))},
            {2, false, false, "fast.cfg", std::make_shared<const Configuration>(filter(96000, 2))},
            {3, false, false, "surround.cfg",
             std::make_shared<const Configuration>(filter(88200, 6))}});
        HostFilter g(8);
        HostState listed;
        listed.list = choices;
        g.load(
            listed, stereo, [](const HostPlayback&) {}, request, nullptr,
            HostLoadCheck::keep_until_suited);
        g.confirm();
        const auto line = host_status(g, stereo, true, {});
        const auto gr = host_report(g, facts(stereo));
        require(g.kept_unsuited() &&
                    contains(line.text,
                             "waiting for 44100, 88200 or 96000 Hz: the host runs at 48000 Hz") &&
                    contains(gr.plays, "This track can use 44100 or 96000 Hz. The filter is kept "
                                       "and waits until the host next starts the plug-in with "
                                       "matching settings.") &&
                    fact(gr, "Host sample rate").note ==
                        "the filter is for 44100, 88200 or 96000 Hz" &&
                    // DIAG-54: the filter description under the name lists every kept entry's
                    // rate and channel layout rather than one arbitrary entry alone.
                    gr.filter_rate == "44100 Hz, 96000 Hz, 88200 Hz" &&
                    gr.filter_channels == "2 in → 2 out, 6 in → 6 out" &&
                    contains(gr.filter_length, "up to ") && contains(gr.filter_taps, "up to ") &&
                    gr.filter_speakers.empty(),
                "a list's rates: " + line.text + " | " + gr.plays + " | " +
                    fact(gr, "Host sample rate").note + " | " + gr.filter_rate + " | " +
                    gr.filter_channels);
    }
    // Channels only: the suggestion keeps the host's rate.
    const auto quad = f.activation(HostLayout{48000, 4, 4});
    require(quad.failure && quad.failure->kind == HostFailureKind::channels && quad.failure->list &&
                contains(quad.failure->message.fix,
                         "Give the plug-in 2 inputs and 2 outputs in the host's track or routing "
                         "settings to play stereo48.cfg."),
            "a list on four channels at its rate");
    // A start that suits an entry plays it, and the window names it.
    auto start = f.activation(six);
    require(!start.failure && start.entry == 1u && start.playback.filter->output_channels == 6,
            "the crossover not chosen for 2 inputs and 6 outputs");
    f.activate(std::move(start));
    require(!f.kept_unsuited() && f.list_entry()->label == "crossover.cfg" &&
                f.filter()->output_channels == 6,
            "the crossover not playing");
    s = host_status(f, six, true, {});
    require(contains(s.text, "Filter loaded: 48000 Hz, 2 in, 6 out."), "playing: " + s.text);
    r = host_report(f, facts(six));
    const auto playing_entry = reference(r, "List entry");
    require(playing_entry == "crossover.cfg (entry 2; the list keeps 2 entries)",
            "the window does not name the entry that plays: " + playing_entry);
    // What is saved is the list, whichever entry plays.
    const auto saved = f.snapshot();
    require(saved.list == list && !saved.configuration, "the snapshot is not the list");
    start = f.activation(stereo);
    f.activate(std::move(start));
    require(f.list_entry()->label == "stereo48.cfg" && f.snapshot().list == list,
            "a start at 48 kHz stereo does not play the stereo entry");
    // Restored before the host's settings are known: no entry is chosen
    // yet, so neither Status nor the window names one or gives its tail,
    // gain or dry signal (the reviews of 5f19c07 and b86c246), and the facts
    // describe the entries kept. The crossover comes first, as the entry
    // whose figures would show.
    HostState crossover_first;
    auto first = (*list)[1], second = (*list)[0];
    first.position = 1;
    second.position = 2;
    crossover_first.list = std::make_shared<const HostList>(HostList{first, second});
    HostFilter unknown(8);
    unknown.load(crossover_first, std::nullopt);
    s = host_status(unknown, std::nullopt, true, {});
    require(s.text == "Configuration list loaded (2 entries); waiting for audio settings from "
                      "the host to choose one.",
            "status before the host is known: " + s.text);
    auto unknown_facts = facts(std::nullopt, HostSettings{0, .5, 0, GainMode::no_clipping});
    const auto tail = published_tail(nullptr, unknown); // As the adapters give it.
    unknown_facts.tail_frames = tail.frames;
    unknown_facts.tail_rate = tail.rate;
    r = host_report(unknown, unknown_facts);
    const auto pending_entry = reference(r, "List entry");
    require(
        pending_entry ==
                "none yet: chosen when the host starts the plug-in (the list keeps 2 entries)" &&
            r.filter_rate == "48000 Hz" && contains(r.filter_channels, ", ") &&
            std::none_of(
                r.audio.begin(), r.audio.end(),
                [](const HostFact& a) { return a.label == "Routing" || a.label == "Tail"; }) &&
            r.gain_played.empty() && r.mix_note.empty() && r.bypass_silence.empty() &&
            contains(r.plays, "Waiting for the host's sample rate and channels to select a list "
                              "entry"),
        "the window before the host is known: " + pending_entry + "; " + r.filter_channels);
    // A list of crossovers, one per rate, has no dry signal whichever entry
    // plays, so that is said before the start too; its length is its
    // longest entry in time (48 kHz, 1000 taps: 20.8 ms), its taps the most
    // of any entry (96 kHz, 1500 taps, only 15.6 ms).
    Configuration fast_x = filter(96000, 2), slow_x = filter(48000, 2);
    fast_x.output_channels = slow_x.output_channels = 6;
    fast_x.paths[0].impulse.assign(1500, 0.F);
    fast_x.paths[0].impulse[0] = 1;
    slow_x.paths[0].impulse.assign(1000, 0.F);
    slow_x.paths[0].impulse[0] = 1;
    HostState crossovers;
    crossovers.list = std::make_shared<const HostList>(
        HostList{{1, false, false, "x48.cfg", std::make_shared<const Configuration>(slow_x)},
                 {2, false, false, "x96.cfg", std::make_shared<const Configuration>(fast_x)}});
    HostFilter both(8);
    both.load(crossovers, std::nullopt);
    r = host_report(both, facts(std::nullopt, HostSettings{0, .5, 0, GainMode::set}));
    require(contains(r.mix_note, "no dry signal") && r.filter_taps == "up to 1500 taps" &&
                contains(r.filter_length, "up to 20.8 ms"),
            "a list of crossovers before the host is known: " + r.mix_note + "; " +
                r.filter_length + "; " + r.filter_taps);
}

// PLUG-39 step 5: the report's one encoding for a format's transport (the
// VST3 message, the Audio Unit property): every field read back as written,
// text with tabs, line breaks and zero bytes kept, and anything not read
// whole refused.
void encoding() {
    HostReport r;
    r.status = {HostStatus::fault, "Audio fault: invalid samples."};
    r.status_name = "Audio fault";
    r.title = "Convolver 0.17.0, Test #7 in a host";
    r.problem = std::string("tab\tline\nzero") + '\0' + "end";
    r.filter_files = {"/a.cfg", "", "/b.wav"};
    r.filter_request = 7;
    r.filter_stamps = {{1, 20, true, 2, 3, "target.cfg"}, {}, {99, 100, true, 7, 8}};
    r.audio = {{"Host channels", "1 in, 1 out", "the filter has 2 in, 2 out", true, "help"},
               {"Tail", "2 frames", "", false, ""}};
    r.reference = {{"Software", "Convolver"}, {"", "a line without a label"}};
    r.sample_rate = 96000;
    r.latency_waits = true;
    r.reported_gain_mode = GainMode::estimate;
    r.gain_played = "-7.3";
    r.gain_played_db = -7.25;
    r.log_written = false;
    r.speaker_settings = {
        {{{"Left treble", -3.5, .25, true, false}, {}, {"", 0, 0, false, true}}}, {1, 2}, true};
    r.outputs_note = "The project or preset unmuted Out 1.";
    r.step = {
        5, 24, "Reverbs", {{"Six.wav", "has 6 inputs and 6 outputs"}, {"a\tb.wav", ""}}, true};
    r.step_refused = "Choose a filter first.";
    r.list = {{"48.wav", "48000 Hz", "2 in, 2 out", "5.3 ms", true}, {}};
    r.list_rates = 2;
    r.several_filters = "/filters/All";
    r.host_inputs = 2;
    r.host_outputs = 6;
    const auto bytes = encode_report(r);
    const auto back = decode_report(bytes);
    require(back && *back == r, "the report does not read back as written");
    require(decode_report(encode_report(HostReport{})) == HostReport{}, "an empty report");
    // Cut short at every length, and with a byte left over: refused.
    for (std::size_t n = 0; n < bytes.size(); ++n)
        require(!decode_report(std::string_view(bytes).substr(0, n)),
                "a report cut to " + std::to_string(n) + " bytes was read");
    require(!decode_report(bytes + '\0'), "a report with a byte left over was read");
    // Another encoding version, or a status out of range: refused.
    auto other = bytes;
    other[0] = static_cast<char>(other[0] + 1);
    require(!decode_report(other), "another encoding version was read");
    auto status = bytes;
    status[8] = static_cast<char>(host_status_names.size());
    require(!decode_report(status), "an out-of-range status was read");
    // PLUG-55: a gain played marked present but not a finite number is
    // refused, so a window never places its slider at infinity or NaN.
    for (const auto bad :
         {std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()}) {
        HostReport played;
        played.gain_played = "-1.0";
        played.gain_played_db = -1.0;
        auto text = encode_report(played);
        const auto old_bits = std::bit_cast<std::uint64_t>(-1.0);
        const auto new_bits = std::bit_cast<std::uint64_t>(bad);
        std::string old_bytes, new_bytes;
        for (int i = 0; i < 8; ++i) {
            old_bytes += static_cast<char>((old_bits >> (8 * i)) & 0xff);
            new_bytes += static_cast<char>((new_bits >> (8 * i)) & 0xff);
        }
        const auto at = text.find(old_bytes);
        require(at != std::string::npos && decode_report(text), "the gain played not found");
        text.replace(at, 8, new_bytes);
        require(!decode_report(text), "a gain played that is not finite was read");
    }
    // EDGE-20: speaker settings no instance could hold are refused, since a
    // window acts on them.
    for (const auto& wrong : std::vector<HostOutputs>{
             {{{{"", 1, 0, false, false}}}, {}, std::nullopt},
             {{{{"", 0, std::numeric_limits<double>::quiet_NaN(), false, false}}}, {}, {}},
             {std::vector<HostOutputSettings>{}, {}, std::nullopt},
             {std::nullopt, {2, 1}, std::nullopt}}) {
        HostReport speakers;
        speakers.speaker_settings = wrong;
        require(!decode_report(encode_report(speakers)), "impossible speaker settings were read");
    }
    // A list count no bytes could hold is refused before anything is
    // allocated for it.
    HostReport listed;
    listed.filter_files = {"x"};
    auto huge = encode_report(listed);
    const auto at = huge.find(std::string("\x01\0\0\0\0\0\0\0\x01\0\0\0\0\0\0\0x", 17));
    require(at != std::string::npos, "the file list's count not found");
    for (std::size_t i = 0; i < 8; ++i)
        huge[at + i] = static_cast<char>(0xff);
    require(!decode_report(huge), "a huge list count was read");
}

// PLUG-51: every output's routes as reference lines, in output order, so a
// crossover's paths past the Routing fact's first four, and an output no
// path feeds, can be read in the window's details and Copy Diagnostics.
std::vector<std::pair<std::string, std::string>> outputs_of(const HostReport& r) {
    std::vector<std::pair<std::string, std::string>> lines;
    for (const auto& line : r.reference)
        if (line.first.starts_with("Out "))
            lines.push_back(line);
    return lines;
}
std::string joined(const std::vector<std::pair<std::string, std::string>>& lines) {
    std::string text;
    for (const auto& [label, value] : lines)
        text += label + ": " + value + "\n";
    return text;
}
void output_routes() {
    // A crossover, 2 in → 6 out at 48 kHz: each input to a tweeter and an
    // inverted woofer, both inputs to the subwoofer at half gain, the
    // tweeter on Out 3 delayed 1 ms, In 2 delayed one frame, Out 6 unfed.
    Configuration crossover{48000, 2, 6, 0, {0, 1}, {0, 0, 48, 0, 0, 0}, {}};
    crossover.paths = {{{1.f}, {{0, 1}}, {{0, 1}}},
                       {{1.f}, {{1, 1}}, {{1, 1}}},
                       {{1.f}, {{0, 1}}, {{2, -1}}},
                       {{1.f}, {{1, 1}}, {{3, -1}}},
                       {{1.f}, {{0, 1}, {1, .5f}}, {{4, .5f}}}};
    const HostLayout six{48000, 2, 6};
    HostFilter f(8);
    f.load(HostState{crossover}, six, [](const HostPlayback&) {});
    const auto r = host_report(f, facts(six));
    const std::vector<std::pair<std::string, std::string>> expected{
        {"Out 1", "In 1"},
        {"Out 2", "In 2 delayed 1 frame"},
        {"Out 3", "In 1 ×-1, output delayed 48 frames (1.0 ms)"},
        {"Out 4", "(In 2 delayed 1 frame) ×-1"},
        {"Out 5", "(In 1 + In 2 ×0.5 delayed 1 frame) ×0.5"},
        // No dry signal (2 in, 6 out): bypass is silent too.
        {"Out 6", "nothing: silent, in bypass too"}};
    require(outputs_of(r) == expected, "crossover outputs:\n" + joined(outputs_of(r)));
    // The Routing fact still summarises the first four paths.
    require(contains(fact(r, "Routing").value, "and 1 more"), "routing summary");
    // After the filter file, before the software; and in Copy Diagnostics.
    require(r.reference.front().first == "Filter source" && r.reference[1].first == "Out 1",
            "the outputs follow the filter file");
    require(contains(report_text(r), "Out 6: nothing: silent, in bypass too\n"),
            "the report text lacks the unfed output");
    // PLUG-102: the same outputs as structured rows for Speakers; this
    // crossover names no speakers and neither does the bus.
    require(r.outputs.size() == 6 && r.outputs[2].name == "Out 3" &&
                r.outputs[2].feed == expected[2].second &&
                std::ranges::all_of(r.outputs, [](const auto& o) { return o.speaker.empty(); }),
            "crossover output rows");
    {
        // Both editors derive the workspace button from the displayed rows.
        const auto workspace = [](const HostReport& report) {
            const auto content = view::outputs_content(
                view::window_content(&report, true, view::Examples::listed), {});
            return std::string(view::workspace_name(view::Workspace::speakers, content.named));
        };
        HostLayout surround{48000, 6, 6};
        surround.output_speakers = 0x3f; // FL FR FC LFE BL BR
        HostFilter split(8);
        split.load(HostState{crossover}, surround, [](const HostPlayback&) {});
        const auto routed = host_report(split, facts(surround));
        require(workspace(routed) == "Outputs" && routed.outputs.size() == 6 &&
                    routed.outputs[2].feed == expected[2].second &&
                    std::ranges::all_of(routed.outputs,
                                        [](const auto& o) { return o.speaker.empty(); }),
                "the host's 5.1 bus labelled an unlabelled 2 to 6 crossover");
        HostFilter g(8);
        g.load(HostState{filter(48000, 6)}, surround, [](const HostPlayback&) {});
        const auto named = host_report(g, facts(surround));
        require(workspace(named) == "Speakers" && named.outputs.size() == 6 &&
                    named.outputs[0].speaker == "Front left" &&
                    named.outputs[3].speaker == "Subwoofer" &&
                    named.outputs[5].speaker == "Back right" &&
                    decode_report(encode_report(named)) == named,
                "5.1 speaker names: " +
                    (named.outputs.empty() ? std::string("none") : named.outputs[0].speaker));
    }

    // Repeated routes are legal. Expanding the full input mix once per output
    // route used to turn this one path into more than a megabyte of text.
    Configuration dense{48000, 2, 3, 0, {}, {48, 0, 0}, {}};
    dense.paths = {{{1.f}, std::vector<Route>(512, {0, .5f}), std::vector<Route>(512, {0, 1})},
                   {{1.f}, {{1, 1}}, {{1, 1}}}};
    const HostLayout layout{48000, 2, 3};
    HostFilter many(8);
    many.load(HostState{dense}, layout);
    const auto big = host_report(many, facts(layout));
    const auto lines = outputs_of(big);
    require(lines.size() == 3 && contains(lines[0].second, "512 output routes") &&
                contains(lines[0].second, "details omitted") &&
                contains(lines[0].second, "delayed 48 frames") && lines[1].second == "In 2" &&
                lines[2].second == "nothing: silent, in bypass too",
            "oversized routing should summarise only the affected output");
    require(contains(fact(big, "Routing").value, "512 input routes") &&
                encode_report(big).size() < 16384,
            "oversized routing still expands in the report");
    // Neither side alone exceeds the limit. Count the expanded mix per
    // output, including subsequent paths, and keep the full 256th term.
    dense.paths[0].inputs.resize(16);
    dense.paths[0].outputs.resize(16);
    many.load(HostState{dense}, layout);
    const auto full = outputs_of(host_report(many, facts(layout)))[0].second;
    require(std::count(full.begin(), full.end(), '+') == 16 * 15, "lost routing at the limit");
    dense.paths[1].outputs.push_back({0, 1});
    many.load(HostState{dense}, layout);
    require(contains(outputs_of(host_report(many, facts(layout)))[0].second,
                     "17 output routes (details omitted)"),
            "a later path exceeded the output's routing limit");

    // A matrix, 3 in → 3 out with crossfeed: two paths reach Out 1 and
    // Out 2; nothing reaches Out 3, so there is no dry signal (PLUG-130).
    Configuration matrix{48000, 3, 3, 0, {}, {}, {}};
    matrix.paths = {{{1.f}, {{0, 1}}, {{0, 1}}},
                    {{1.f}, {{1, .3f}}, {{0, 1}}},
                    {{1.f}, {{1, 1}}, {{1, 1}}},
                    {{1.f}, {{0, .3f}}, {{1, 1}}}};
    const HostLayout three{48000, 3, 3};
    HostFilter m(8);
    m.load(HostState{matrix}, three, [](const HostPlayback&) {});
    const std::vector<std::pair<std::string, std::string>> expected_matrix{
        {"Out 1", "In 1; In 2 ×0.3"},
        {"Out 2", "In 2; In 1 ×0.3"},
        {"Out 3", "nothing: silent, in bypass too"}};
    const auto rm = host_report(m, facts(three));
    require(outputs_of(rm) == expected_matrix, "matrix outputs:\n" + joined(outputs_of(rm)));
    // Two paths and the output's own delay: the paths are bracketed, so the
    // delay is not read as the last path's.
    {
        auto delayed_matrix = matrix;
        delayed_matrix.output_delays = {96, 0, 0};
        HostFilter d(8);
        d.load(HostState{delayed_matrix}, three, [](const HostPlayback&) {});
        require(outputs_of(host_report(d, facts(three))).front().second ==
                    "(In 1; In 2 ×0.3), output delayed 96 frames (2.0 ms)",
                "two paths and an output delay: " +
                    outputs_of(host_report(d, facts(three))).front().second);
    }
    // PLUG-66: one input with its own gain is bracketed before the path's
    // output gain, so the two gains are not read as one.
    {
        auto weighted = matrix;
        weighted.paths[1].outputs = {{0, .5f}};
        HostFilter w(8);
        w.load(HostState{weighted}, three, [](const HostPlayback&) {});
        const auto out1 = outputs_of(host_report(w, facts(three))).front().second;
        require(out1 == "In 1; (In 2 ×0.3) ×0.5", "an input gain and an output gain: " + out1);
    }

    // Independent review of e76eba6: a filter that does not play is only
    // described, as the Routing fact's "(not playing)" says, never with
    // what would play on an unfed output. The host could not start it:
    HostFilter failed(8);
    failed.load(HostState{matrix}, three, [](const HostPlayback&) {});
    failed.fail_activation(nullptr);
    const std::vector<std::pair<std::string, std::string>> not_playing{
        {"Out 1", "In 1; In 2 ×0.3 (not playing)"},
        {"Out 2", "In 2; In 1 ×0.3 (not playing)"},
        {"Out 3", "nothing (not playing)"}};
    const auto rf = host_report(failed, facts(three));
    require(fact(rf, "Routing").note == "(not playing)" && outputs_of(rf) == not_playing,
            "activation failure:\n" + joined(outputs_of(rf)));
    // Kept when the host restarts with other channels, or at another rate:
    // the filter's own outputs, not the host's, and not playing.
    for (const auto& other : {HostLayout{48000, 2, 2}, HostLayout{44100, 3, 3}}) {
        HostFilter kept(8);
        kept.load(HostState{matrix}, three, [](const HostPlayback&) {});
        auto activation = kept.activation(other);
        kept.activate(std::move(activation));
        const auto rk = host_report(kept, facts(other));
        require(outputs_of(rk) == not_playing,
                "kept unsuited (" + std::to_string(other.sample_rate) + " Hz, " +
                    std::to_string(other.inputs) + " in):\n" + joined(outputs_of(rk)));
    }

    // EDGE-3: a one-channel filter plays on each of the host's channels.
    HostFilter e(8);
    e.load(HostState{filter(44100, 1)}, HostLayout{44100, 2, 2}, [](const HostPlayback&) {});
    const auto re = host_report(e, facts(HostLayout{44100, 2, 2}));
    const std::vector<std::pair<std::string, std::string>> expected_each{{"Out 1", "In 1"},
                                                                         {"Out 2", "In 2"}};
    require(outputs_of(re) == expected_each, "each channel:\n" + joined(outputs_of(re)));
    // With its delays and gain, which apply on each channel.
    {
        Configuration one{48000, 1, 1, 0, {10}, {3}, {}};
        one.paths = {{{1.f}, {{0, 1}}, {{0, .5f}}}};
        const HostLayout two{48000, 2, 2};
        HostFilter g(8);
        g.load(HostState{one}, two, [](const HostPlayback&) {});
        const decltype(expected_each) expected_delays{
            {"Out 1", "(In 1 delayed 10 frames (0.2 ms)) ×0.5, output delayed 3 frames (0.1 ms)"},
            {"Out 2", "(In 2 delayed 10 frames (0.2 ms)) ×0.5, output delayed 3 frames (0.1 ms)"}};
        const auto rg = host_report(g, facts(two));
        require(outputs_of(rg) == expected_delays,
                "each channel with delays:\n" + joined(outputs_of(rg)));
    }
    // Before the host is known, the filter's own one output.
    HostFilter u(8);
    u.load(HostState{filter(44100, 1)}, std::nullopt);
    const auto ru = host_report(u, facts(std::nullopt));
    require(outputs_of(ru) == decltype(expected_each){{"Out 1", "In 1"}},
            "before the host:\n" + joined(outputs_of(ru)));
    require(outputs_of(host_report(HostFilter(8), facts(six))).empty(), "outputs without a filter");
}

// DIAG-15: the one-decimal Manual setting the report recommends must keep a
// full-scale sample within full scale, including at the bottom of Gain's range.
void manual_gain_advice() {
    const HostLayout mono{48000, 1, 1};
    struct Limit {
        float tap;
        double db;
        const char* text;
    };
    for (const Limit limit : {Limit{2, -6.1, "−6.1"}, Limit{.5f, 6.0, "+6.0"},
                              Limit{10, -20.0, "−20.0"}, Limit{100000, -100.0, "−100.0"}}) {
        HostFilter f(8);
        f.load(
            HostState{Configuration{48000, 1, 1, 0, {}, {}, {{{limit.tap}, {{0, 1}}, {{0, 1}}}}}},
            mono);
        HostSettings s{max_gain_db, 1};
        const auto note = [&](const HostSettings& settings) {
            return fact(host_report(f, facts(mono, settings)), "Theoretical peak").note;
        };
        require(contains(note(s), std::string("set Manual gain to ") + limit.text + " dB or lower"),
                "Manual limit for tap " + std::to_string(limit.tap) + ": " + note(s));
        // The peak shown is the bound rounded up, the mirror of the Manual
        // gain: "up to +6.1 dB" beside "set Manual gain to −6.1 dB".
        const std::string peak = limit.text[0] == '+'
                                     ? std::string("−") + (limit.text + 1)
                                     : std::string("+") + (limit.text + 3); // After UTF-8 "−".
        const auto shown = fact(host_report(f, facts(mono, s)), "Theoretical peak").value;
        require(shown == "up to " + peak + " dB",
                "peak shown for tap " + std::to_string(limit.tap) + ": " + shown);
        s.gain_db = limit.db;
        require(contains(note(s), "won't clip"), "recommended gain: " + note(s));
        auto processor = f.start(mono, 1, s, false);
        const float input = 1.f;
        float output = 0.f;
        const float* in = &input;
        float* out = &output;
        require(processor->process({&in, 1}, {&out, 1}, 1) && output > .98f && output <= 1.f,
                "output at recommended Manual gain: " + std::to_string(output));
    }
    HostFilter loud(8);
    loud.load(HostState{Configuration{48000, 1, 1, 0, {}, {}, {{{100001}, {{0, 1}}, {{0, 1}}}}}},
              mono);
    const auto r = host_report(loud, facts(mono, {min_gain_db, 1}));
    require(contains(fact(r, "Theoretical peak").note, "Gain mode Clip-safe"),
            "Manual cannot go low enough: " + fact(r, "Theoretical peak").note);

    // A bound beyond the float range has no Clip-safe gain at all.
    const float largest = std::numeric_limits<float>::max();
    HostFilter beyond(8);
    beyond.load(HostState{Configuration{
                    48000, 1, 1, 0, {}, {}, {{{largest, largest}, {{0, 1}}, {{0, 1}}}}}},
                mono);
    const auto too_loud = host_report(beyond, facts(mono));
    require(contains(fact(too_loud, "Theoretical peak").note, "Clip-safe plays silence"),
            "no Clip-safe figure: " + fact(too_loud, "Theoretical peak").note);
}

// DIAG-17 (beside DIAG-16, jrp's report of 29 November 2026): the Bypass
// button's and the status word's tooltips named the input whatever played,
// so with a crossover, a failed first load or a filter that could not
// start they said bypass let the audio through while Status and the log
// said the outputs were silent. They now follow what Status says, and still
// name the input where it plays.
void bypass_follows_status() {
    const HostLayout stereo{44100, 2, 2};
    struct Case {
        const char* name;
        HostReport report;
        bool silent;
    };
    std::vector<Case> all;
    const auto bypassed = [](const HostLayout& host, HostSettings s = {}) {
        auto f = facts(host, s);
        f.bypassed = true;
        return f;
    };
    {
        // A crossover: no dry signal, so bypass fades to silence.
        HostFilter f(8);
        f.load(HostState{crossover_filter()}, two_to_four, [](const HostPlayback&) {});
        all.push_back({"crossover", host_report(f, bypassed(two_to_four)), true});
    }
    {
        // A failed first load keeps no filter, so nothing plays.
        HostFilter f(8);
        f.reject(HostFailureKind::state_unreadable,
                 {.problem = "The saved state could not be read."});
        all.push_back({"failed first load", host_report(f, bypassed(stereo, {0, .5})), true});
    }
    {
        // A filter the plug-in could not start has no processor.
        HostFilter f(8);
        f.load(HostState{filter(44100, 2)}, stereo);
        f.fail_activation(nullptr);
        all.push_back({"activation failure", host_report(f, bypassed(stereo)), true});
        // A first start that fails never records the host's layout.
        auto unknown = facts(std::nullopt);
        all.push_back({"activation failure, layout unknown", host_report(f, unknown), true});
        unknown.bypassed = true;
        all.push_back(
            {"activation failure, layout unknown, bypassed", host_report(f, unknown), true});
    }
    {
        // PLUG-130: as many inputs as outputs, with the channels swapped.
        auto swapped = filter(44100, 2);
        std::swap(swapped.paths[0].outputs, swapped.paths[1].outputs);
        swapped.paths[0].impulse = {4.f}; // Loud enough to clip.
        HostFilter f(8);
        f.load(HostState{swapped}, stereo, [](const HostPlayback&) {});
        const auto r = host_report(f, bypassed(stereo));
        require(r.plays == "The outputs are silent: not every output is fed by its own input, so "
                           "the filter has no unfiltered signal to play. Turn bypass off to hear "
                           "the filter." &&
                    r.mix_note == "Not every output is fed by its own input, so there is no dry "
                                  "signal: Mix has no effect, and bypass plays silence.",
                "a bypassed channel swap: " + r.plays + " | " + r.mix_note);
        all.push_back({"channels swapped", r, true});
        // Mix has no effect on it, so the headroom note leaves Mix out too.
        const auto headroom = [&](double mix) {
            return fact(host_report(f, facts(stereo, HostSettings{0, mix, 0})), "Theoretical peak")
                .note;
        };
        require(contains(headroom(1), "set Manual gain to ") && headroom(1) == headroom(0),
                "Mix 0%: " + headroom(0) + " | " + headroom(1));
    }
    {
        // No filter on a track whose inputs and outputs differ.
        HostFilter empty(8);
        all.push_back({"no filter, 2 in and 4 out",
                       host_report(empty, bypassed(HostLayout{44100, 2, 4, 0, 0})), true});
    }
    {
        HostFilter f(8);
        f.load(HostState{filter(44100, 2)}, stereo, [](const HostPlayback&) {});
        all.push_back({"equal counts", host_report(f, bypassed(stereo)), false});
        HostFilter empty(8);
        all.push_back({"no filter", host_report(empty, bypassed(stereo)), false});
    }
    for (const auto& [name, report, silent] : all) {
        const auto c = view::window_content(&report, true, view::Examples::listed);
        const auto status = report.status.text;
        const bool status_silent = contains(status, "ilent") || contains(report.plays, "silence") ||
                                   contains(report.plays, "silent");
        require(status_silent == silent,
                std::string(name) + ": Status " + status + " | " + report.plays);
        require(contains(c.bypass_help, "the outputs are then silent, as ") == silent &&
                    contains(c.bypass_help, "Lets the audio through") == !silent,
                std::string(name) + ": Bypass tooltip " + c.bypass_help);
        require(!silent || (!contains(c.status_help, "passes") &&
                            !contains(c.status_help, "plays unfiltered")),
                std::string(name) + ": status tooltip " + c.status_help);
        // The statuses whose tooltip says what plays say silence by name.
        const bool says_plays = report.status.status == HostStatus::bypassed ||
                                report.status.status == HostStatus::no_filter;
        require(!says_plays || contains(c.status_help, "the outputs are silent, as ") == silent,
                std::string(name) + ": status tooltip " + c.status_help);
        require(decode_report(encode_report(report)) == report,
                std::string(name) + ": the encoded report differs");
    }
}

// PERF-64: an open window asks for the report twice a second. While nothing
// changes, the count stays and no report is built; any change, from the
// host, the window or the filter, gives a new count at once, and the report
// built for it shows the change.
void report_count() {
    const HostLayout stereo{48000, 2, 2};
    HostFilter f(8);
    HostReportCount count;
    auto given = facts(stereo);
    const auto built = host_reports_built();
    auto last = count(f, given);
    require(last != 0, "a count of 0");
    const auto idle = [&](const std::string& after) {
        // What every read does while the window is open.
        for (int i = 0; i < 4; ++i) {
            f.confirm();
            static_cast<void>(f.observe(f.faults()));
            require(count(f, given) == last, "the count moved with nothing changed " + after);
        }
    };
    const auto moved = [&](const std::string& what) {
        const auto next = count(f, given);
        require(next != last, "the count stayed after " + what);
        last = next;
    };
    idle("while empty");
    require(host_reports_built() == built, "counting built a report");
    f.load(HostState{filter(48000, 2)}, stereo, [](const HostPlayback&) {});
    moved("a load");
    idle("after a load");
    auto r = host_report(f, given);
    require(r.status.status == HostStatus::active, "the loaded filter not reported: " + r.plays);
    // The host's and the window's changes, which the facts carry.
    given.settings.gain_db = -6;
    moved("a Gain change");
    given.bypassed = true;
    moved("bypass");
    r = host_report(f, given);
    require(r.status.status == HostStatus::bypassed, "bypass not reported");
    given.bypassed = false;
    moved("bypass off");
    given.host = HostLayout{44100, 2, 2};
    moved("a new host rate");
    given.host = stereo;
    moved("the host rate back");
    idle("after the settings");
    // Faults the processor counted.
    HostFaults totals;
    totals.rejected_input = 3;
    static_cast<void>(f.observe(totals));
    moved("new faults");
    static_cast<void>(f.observe(totals)); // The same totals: nothing new.
    require(count(f, given) == last, "the count moved for faults already taken");
    // A refusal.
    f.reject(HostFailureKind::filter_file, {.problem = "/filters/x.wav: not found"});
    moved("a refusal");
    r = host_report(f, given);
    require(contains(r.explanation, "not found"), "the refusal not reported: " + r.explanation);
    idle("after a refusal");
    // A copy of the filter, as the Audio Unit's snapshot, keeps the count;
    // another count, as another instance or processor has, never gives it.
    const HostFilter copy = f;
    require(count(copy, given) == last, "a copy of the filter moved the count");
    HostReportCount other;
    require(other(copy, given) != last, "another instance gave the same count");
}

// PERF-64 (the independent review of 6c675f6): every call that may change
// what a report reads moves HostFilter::revision(), including those whose
// change no fact would show (a failed processor build, an estimate found
// in the cache); the calls an open window makes at every read move it only
// when something changed.
void revision_moves() {
    const HostLayout stereo{48000, 2, 2};
    HostFilter f(8);
    f.load(HostState{filter(48000, 2)}, stereo, [](const HostPlayback&) {});
    const auto moves = [&](const std::string& what, const std::function<void()>& call) {
        const auto before = f.revision();
        call();
        require(f.revision() != before, what + " left the revision");
    };
    const auto stays = [&](const std::string& what, const std::function<void()>& call) {
        const auto before = f.revision();
        call();
        require(f.revision() == before, what + " moved the revision");
    };
    moves("activate()", [&] { static_cast<void>(test::started(f, stereo)); });
    moves("start()", [&] { static_cast<void>(f.start(stereo, 512, {}, false)); });
    moves("fail_activation(nullptr)", [&] { f.fail_activation(nullptr); });
    moves("fail_activation(error)", [&] {
        const std::runtime_error error("no memory");
        f.fail_activation(&error);
    });
    moves("start() again", [&] { static_cast<void>(f.start(stereo, 512, {}, false)); });
    moves("offer_name()", [&] { f.offer_name("Hall", f.filter_identity()); });
    moves("load()",
          [&] { f.load(HostState{filter(48000, 2)}, stereo, [](const HostPlayback&) {}); });
    HostFaults totals;
    totals.output_overflow = 1;
    moves("observe() with new faults", [&] { static_cast<void>(f.observe(totals)); });
    stays("observe() with the same totals", [&] { static_cast<void>(f.observe(totals)); });
    stays("confirm() with nothing awaiting validation", [&] { f.confirm(); });
    moves("reject()", [&] {
        HostRequest file{HostFilterSource::file, "/filters/rates.txt", 0};
        file.kind = HostRequestKind::chosen_file;
        f.reject(HostFailureKind::filter_file, {.problem = "unreadable"}, file);
    });
    // fail_request() changes only a filter with none accepted.
    HostFilter none(8);
    const auto before = none.revision();
    none.fail_request();
    require(none.revision() != before && none.failed(), "fail_request() left the revision");
    // With no record of the failure and no host yet, the message says once
    // that nothing plays.
    const auto unrecorded = host_report(none, facts(std::nullopt));
    require(unrecorded.plays == "Nothing plays until the host starts the plug-in.",
            "an unrecorded failure before the host starts: " + unrecorded.plays);
}

// PLUG-10: the output meters in words, as Copy Diagnostics gives them.
void meters_words() {
    require(dbfs_text(0) == "silent" && dbfs_text(1) == "0.0 dBFS" &&
                dbfs_text(0.5f) == "−6.0 dBFS" && dbfs_text(2) == "+6.0 dBFS" &&
                dbfs_text(0.9999f) == "0.0 dBFS",
            "dBFS: " + dbfs_text(0.5f) + " " + dbfs_text(2) + " " + dbfs_text(0.9999f));
    HostMeters m;
    m.sample_rate = 48000;
    for (const auto& [frames, words] : {std::pair<std::uint64_t, const char*>{24000, "0.5 s"},
                                        {475200, "9.9 s"},
                                        {477600, "10 s"},
                                        {48000 * 12, "12 s"},
                                        {48000 * 185, "3 min 5 s"},
                                        {48000 * 7440ULL, "2 h 4 min"}}) {
        m.frames = frames;
        require(measured_time(m) == words, "measured time: " + measured_time(m));
    }
    m.frames = 48000 * 12;
    m.outputs = {{.peak = .5f, .level = .25f, .overs = 0},
                 {.peak = 1.5f, .level = .1f, .overs = 14},
                 {.peak = 0, .level = 0, .overs = 0}};
    const auto text = meters_text(m);
    require(text == "Output meters, since the host last started the plug-in, a filter was "
                    "loaded or Clear Peaks was pressed (12 s of audio):\n"
                    "Peak: +3.5 dBFS on Out 2; 14 samples over full scale\n"
                    "Out 1: peak −6.0 dBFS, level −12.0 dBFS when copied\n"
                    "Out 2: peak +3.5 dBFS, 14 samples over full scale, level −20.0 dBFS when "
                    "copied\n"
                    "Out 3: no audio\n",
            "meters text:\n" + text);
    m.outputs = {{}, {}};
    require(contains(meters_text(m), "Peak: silent on every output; 0 samples over full scale\n"),
            "silent meters:\n" + meters_text(m));
    // Without a rate the time is left out, not shown empty.
    auto no_rate = m;
    no_rate.sample_rate = 0;
    require(contains(meters_text(no_rate), "Clear Peaks was pressed:\n"),
            "meters without a rate:\n" + meters_text(no_rate));
    // A count no audio could reach in a lifetime still reads as a time.
    no_rate.sample_rate = 1;
    no_rate.frames = std::numeric_limits<std::uint64_t>::max();
    require(measured_time(no_rate) == "8784 h 0 min", "a huge count: " + measured_time(no_rate));
    m.outputs[1].overs = 1;
    m.outputs[1].peak = 1.01f;
    require(contains(meters_text(m), "; 1 sample over full scale\n"), "one sample over");
    // EDGE-4: a filter loaded during playback that is not heard yet, rounded
    // up, and nothing for a wait nobody could read.
    for (const auto& [frames, words] :
         {std::pair<std::size_t, const char*>{65535, "plays in 1.4 s"},
          {144000, "plays in 3.0 s"},
          {67200, "plays in 1.4 s"},
          {67201, "plays in 1.5 s"},
          {4801, "plays in 0.2 s"},
          {4800, ""},
          {0, ""}})
        require(plays_in_words(frames, 48000) == words,
                "the wait in words: " + plays_in_words(frames, 48000));
    require(plays_in_words(std::nullopt, 48000).empty() && plays_in_words(48000, 0).empty(),
            "a wait in words without one, or without a rate");
    require(waits_line(4800, 48000).empty() && waits_line(std::nullopt, 48000).empty() &&
                contains(waits_line(48000, 48000), "The new filter plays in 1.0 s"),
            "the log's line for a wait");
    require(!contains(meters_text(m), "plays in"), "meters with no wait");
    m.waiting = 65535;
    require(
        contains(meters_text(m),
                 "The filter loaded last plays in 1.4 s; what played before goes on until then\n"),
        "meters during a wait:\n" + meters_text(m));
    require(decode_meters(encode_meters(m)) == m, "a wait through the encoding");
    m.waiting = 0;
    require(decode_meters(encode_meters(m)) == m, "the end of a wait through the encoding");
    // EDGE-4: hidden during a blind comparison, whose filters levels tell apart.
    HostMeters hidden;
    hidden.hidden = true;
    hidden.frames = 48000;
    hidden.sample_rate = 48000;
    require(decode_meters(encode_meters(hidden)) == hidden, "hidden levels through the encoding");
    require(contains(meters_text(hidden), "Hidden during a blind comparison") &&
                !contains(meters_text(hidden), "Peak: "),
            meters_text(hidden));
    // EDGE-20: what came in, in words and through the encoding.
    require(input_words(m).empty(), "an input's words without one");
    const auto received = [&](std::vector<HostInputMeter> inputs, const std::string& words) {
        m.inputs = std::move(inputs);
        require(input_words(m) == words && contains(meters_text(m), words + "\n") &&
                    decode_meters(encode_meters(m)) == m,
                "the input in words: " + input_words(m));
    };
    received({{}, {}}, "Input: no audio");
    received({{.peak = .25f, .full = 0}, {.peak = .5f, .full = 0}},
             "Input peak \u22126.0 dBFS on In 2");
    received({{.peak = 1, .full = 9}, {.peak = 1, .full = 5}},
             "Input peak 0.0 dBFS on In 1; 14 samples at full scale, so it may already be clipped");
    received({{.peak = input_full_scale, .full = 1}},
             "Input peak 0.0 dBFS on In 1; 1 sample at full scale, so it may already be clipped");
    received({{.peak = 1, .full = 2}, {.peak = 2, .full = 1}},
             "Input peak +6.0 dBFS on In 2; 3 samples at or over full scale");
    {
        auto wrong = m;
        wrong.inputs[0].peak = std::numeric_limits<float>::quiet_NaN();
        require(!decode_meters(encode_meters(wrong)), "an impossible input decoded");
        wrong.inputs.assign(max_channel_count + 1, {});
        require(!decode_meters(encode_meters(wrong)), "too many inputs decoded");
    }
    // The Audio Unit's transport: whole or not at all.
    const auto bytes = encode_meters(m);
    require(decode_meters(bytes) == m, "meters through their encoding");
    require(!decode_meters(bytes.substr(0, bytes.size() - 1)) && !decode_meters(bytes + "x") &&
                !decode_meters(""),
            "cut or padded meters decoded");
    auto negative = m;
    negative.outputs[0].peak = -1;
    auto huge = m;
    huge.outputs[0].level = std::numeric_limits<float>::infinity();
    require(!decode_meters(encode_meters(negative)) && !decode_meters(encode_meters(huge)),
            "an impossible magnitude decoded");
    HostMeters too_many;
    too_many.outputs.resize(max_channel_count + 1);
    require(!decode_meters(encode_meters(too_many)), "too many outputs decoded");
    HostFilter f(8);
    const auto r = host_report(f, facts(std::nullopt));
    const auto copied = diagnostics_text(r, "Test #8", m);
    require(copied.find("Output meters, since") > copied.find(report_text(r)) &&
                copied.find("Output meters, since") < copied.find("Recent Convolver log lines"),
            "meters between the report and the log:\n" + copied);
    // The Audio Unit could not read them: says so, and never that the host
    // has not started the plug-in.
    const auto busy = diagnostics_text(r, "Test #8", std::nullopt, true);
    require(contains(busy, "Output meters: not read, as a filter was loading") &&
                !contains(busy, "has not started"),
            "meters not read:\n" + busy);
}

// EDGE-23: the Processing time lines, in Technical details and Copy
// Diagnostics, short labelled figures with the explanation under them
// (jrp's review of PR 697), and through the Audio Unit's encoding.
void processing_time_words() {
    HostMeters m;
    m.sample_rate = 48000;
    m.outputs = {{}};
    // No block size (no processor has said it): no lines.
    require(processing_time_lines(m).empty() && !contains(meters_text(m), "Processing time"),
            "processing time without a block");
    m.processing.block = 512;
    const std::string since = "since the host last started the plug-in, a filter was loaded or "
                              "Clear Peaks was pressed";
    const HostReference about{
        "About these figures",
        "Convolver's own processing time, measured by the clock, so it includes any time the "
        "system took the processor away; the host, other plug-ins and the audio device can still "
        "cause dropouts. The average percentage uses the duration of the audio processed. "
        "The longest block and the overrun count use the host's largest block ("
        "512 frames, 10.67 ms). Many hosts send smaller blocks, which allow less time each."};
    require(processing_time_lines(m) ==
                std::vector<HostReference>{
                    {"Processing time", "no real-time blocks measured " + since}, about},
            "none measured:\n" + joined(processing_time_lines(m)));
    m.processing.offline = true;
    require(processing_time_lines(m) ==
                std::vector<HostReference>{
                    {"Processing time", "no real-time blocks measured " + since},
                    {"Offline render", "not measured: it runs at whatever speed the host chooses."},
                    about},
            "offline only:\n" + joined(processing_time_lines(m)));
    m.processing = {.calls = 1000,
                    .nanoseconds = 800'000'000,
                    .longest = 6'000'000,
                    .overruns = 0,
                    .frames = 512'000,
                    .block = 512};
    const auto busy = processing_time_lines(m);
    require(busy ==
                std::vector<HostReference>{
                    {"Processing time", "1000 blocks, 11 s of audio, " + since},
                    {"Average block", "0.80 ms (7.5% of the audio's time)"},
                    {"Longest block", "6.00 ms (56% of 10.67 ms, the host's largest block)"},
                    {"Blocks over 10.67 ms", "none"},
                    {"Suggestion", "the longest block took more than half of 10.67 ms: a "
                                   "larger Latency uses less processor time per block."},
                    about},
            "processing time:\n" + joined(busy));
    require(contains(meters_text(m), "\n" + joined(busy)),
            "Copy Diagnostics' lines:\n" + meters_text(m));
    // A host may send less than its maximum. At 48 kHz, 240 frames take
    // 5 ms, but the host allows up to 480 frames (10 ms).
    m.processing = {
        .calls = 1, .nanoseconds = 1'000'000, .longest = 1'000'000, .frames = 240, .block = 480};
    const auto small = meters_text(m);
    require(
        contains(small, "Average block: 1.00 ms (20% of the audio's time)") &&
            contains(small, "Longest block: 1.00 ms (10% of 10.00 ms, the host's largest block)") &&
            contains(small, "Blocks over 10.00 ms: none"),
        "short block percentages:\n" + small);
    // Light work, overruns and an offline render too.
    m.processing = {.calls = 1,
                    .nanoseconds = 42'000,
                    .longest = 42'000,
                    .overruns = 1,
                    .frames = 64,
                    .block = 64,
                    .offline = true};
    m.sample_rate = 1'000'000; // 64 µs allowed: 42 µs is 66% of it.
    auto one = joined(processing_time_lines(m));
    require(
        contains(one, "Processing time: 1 block, ") &&
            contains(one, "Average block: 0.042 ms (66% of the audio's time)\n") &&
            contains(one, "Longest block: 0.042 ms (66% of 0.064 ms, the host's largest block)") &&
            contains(one, "Blocks over 0.064 ms: 1 of 1\n") && contains(one, "Suggestion: ") &&
            contains(one, "Offline render: not measured"),
        "one block:\n" + one);
    m.processing.overruns = 2;
    m.processing.calls = 3;
    m.processing.longest = 20'000;
    m.processing.nanoseconds = 27'000;
    m.processing.frames = 192;
    const auto two = joined(processing_time_lines(m));
    require(contains(two, "Blocks over 0.064 ms: 2 of 3\n") &&
                contains(two, "(14% of the audio's time)") && contains(two, "(31% of 0.064 ms") &&
                !contains(two, "Suggestion"),
            "two overruns:\n" + two);
    // Through the Audio Unit's encoding, whole or not at all.
    require(decode_meters(encode_meters(m)) == m, "processing time through the encoding");
    auto huge = m;
    huge.processing.block = max_block_frames + 1;
    require(!decode_meters(encode_meters(huge)), "an impossible block decoded");
}

// DIAG-39 (an outside walkthrough of the window, 13 December 2026): a
// problem while a filter plays is never boxed in green, and a Gain mode with
// no gain for the filter says why it is silent and what to do.
void window_warnings() {
    const HostLayout stereo{48000, 2, 2}, mono{48000, 1, 1};
    Configuration zeros{48000, 2, 2, 0, {}, {}, {}};
    for (std::size_t i = 0; i < 2; ++i)
        zeros.paths.push_back({{0.f, 0.f}, {{i, 1}}, {{i, 1}}});
    HostFilter silent(8);
    silent.load(
        HostState{zeros}, stereo, [](const HostPlayback&) {},
        HostRequest{HostFilterSource::file, "/filters/zeros.wav"});
    const auto sr = host_report(silent, facts(stereo));
    const auto sw = view::window_content(&sr, true, view::Examples::listed);
    // DIAG-40: its status is Silent, not Active.
    require(sw.status_name == "Silent" && sr.status.status == HostStatus::silent &&
                sw.tone == view::StatusTone::warning &&
                sw.message_tone() == view::StatusTone::warning &&
                sw.symbol == view::StatusSymbol::fault && sw.boxed() &&
                sw.problem == "The filter produces no sound." &&
                sw.cause == "Every value in its IR files is zero or too small to play." &&
                sw.fix == "Check the IR files and their export levels.",
            "a silent filter: " + sw.problem + " / tone " +
                std::to_string(static_cast<int>(sw.tone)));
    // PLUG-130: no input reaches its outputs, so it has no dry signal and is
    // Silent at any Mix; bypass still shows Bypassed, and a refused file
    // leaves the kept filter's Silent on the badge.
    const auto half_silent = host_report(silent, facts(stereo, HostSettings{0, .5, 0}));
    for (const auto* report : {&sr, &half_silent})
        require(report->status.status == HostStatus::silent &&
                    view::window_content(report, true, view::Examples::listed).plays.empty() &&
                    !contains(report->status.text, "dry signal"),
                "a silent filter says the dry signal plays: " + report->status.text);
    auto bypassed_facts = facts(stereo);
    bypassed_facts.bypassed = true;
    require(host_report(silent, bypassed_facts).status.status == HostStatus::bypassed,
            "a bypassed silent filter is Bypassed");
    try {
        silent.load(
            HostState{filter(44100, 2)}, stereo, [](const HostPlayback&) {},
            HostRequest{HostFilterSource::file, "/filters/other-rate.cfg"});
    } catch (const std::invalid_argument&) {
    }
    const auto kept = host_report(silent, facts(stereo));
    const auto kw = view::window_content(&kept, true, view::Examples::listed);
    require(kept.status.status == HostStatus::load_failed && kw.status_name == "Silent" &&
                kw.message_tone() == view::StatusTone::failure &&
                !contains(kw.filter_note(), "Still playing") && contains(kw.plays, "plays silence"),
            "a refusal while a silent filter is kept: " + kw.status_name + " / " + kw.plays);
    // A filter that plays: Active stays green, with no box.
    HostFilter plays(8);
    plays.load(HostState{filter(48000, 2)}, stereo, [](const HostPlayback&) {});
    const auto pr = host_report(plays, facts(stereo));
    const auto pw = view::window_content(&pr, true, view::Examples::listed);
    require(pw.tone == view::StatusTone::positive && pw.symbol == view::StatusSymbol::active &&
                !pw.boxed(),
            "a filter that plays stays positive");
    // Taps whose sum is beyond the largest float: no gain in either mode,
    // so the filtered sound is silent, said in the box as well as the Gain
    // row's note; Manual has no such message.
    Configuration huge{48000, 1, 1, 0, {}, {}, {}};
    for (int i = 0; i < 2; ++i)
        huge.paths.push_back({{3e38f}, {{0, 1}}, {{0, 1}}});
    HostFilter loud(8);
    loud.load(
        HostState{huge}, mono, [](const HostPlayback&) {},
        HostRequest{HostFilterSource::file, "/filters/loud.wav"});
    for (const auto mode : {GainMode::no_clipping, GainMode::estimate}) {
        const HostSettings s{0, 1, 0, mode};
        const auto r = host_report(loud, facts(mono, s));
        const auto w = view::window_content(&r, true, view::Examples::listed);
        require(w.status_name == "Silent" && w.tone == view::StatusTone::warning &&
                    w.problem == std::string("Gain mode ") + gain_mode_label(mode) +
                                     " has no gain for this filter, so the filtered sound is "
                                     "silent." &&
                    contains(w.cause, "beyond the range of numbers") &&
                    contains(w.fix, "exported or scaled") &&
                    r.gain_note == "No filtered sound: this mode cannot work out a gain from "
                                   "this filter's IR values.",
                "no gain in " + std::string(gain_mode_label(mode)) + ": " + w.problem + " / " +
                    w.fix + " / " + r.gain_note);
    }
    // Many taps whose sum is beyond the largest float but whose noise is
    // not: Clip-safe has no gain, Estimated has one, which the fix names.
    Configuration wide{48000, 1, 1, 0, {}, {}, {}};
    wide.paths.push_back({std::vector<float>(100, 1e37f), {{0, 1}}, {{0, 1}}});
    HostFilter some(8);
    some.load(HostState{wide}, mono, [](const HostPlayback&) {});
    const auto sg = some.gains();
    if (!sg.no_clipping_db && sg.estimate_db) {
        const HostSettings clip{0, 1, 0, GainMode::no_clipping};
        const auto wr = host_report(some, facts(mono, clip));
        require(wr.fix.rfind("Choose Gain mode Auto (Estimated), which plays ", 0) == 0 &&
                    contains(wr.fix, "exported or scaled"),
                "Clip-safe names Estimated: " + wr.fix);
    } else {
        throw std::runtime_error("the wide filter should have an estimate and no bound");
    }
    // At Mix 50% on equal counts the dry signal plays: Active, not Silent.
    const HostSettings half{0, .5, 0, GainMode::no_clipping};
    const auto half_report = host_report(loud, facts(mono, half));
    require(half_report.status.status == HostStatus::active &&
                contains(half_report.status.text, "only the dry signal plays") &&
                view::window_content(&half_report, true, view::Examples::listed).plays ==
                    "Only the dry signal plays.",
            "no gain at Mix 50%: " + half_report.status.text);
    const auto manual = host_report(loud, facts(mono));
    require(manual.problem.empty() && manual.gain_note.empty(),
            "Manual has a gain: " + manual.problem);
    // The same with a file refused meanwhile: the kept filter's name, and
    // that only the dry signal plays.
    try {
        loud.load(
            HostState{filter(44100, 1)}, mono, [](const HostPlayback&) {},
            HostRequest{HostFilterSource::file, "/filters/other-rate.cfg"});
    } catch (const std::invalid_argument&) {
    }
    const auto dry_kept = host_report(loud, facts(mono, half));
    require(
        dry_kept.playback_status == HostStatus::active &&
            !contains(dry_kept.filter_note(), "Still playing") &&
            contains(dry_kept.plays, "“loud.wav” is still selected. Only the dry signal plays") &&
            !contains(dry_kept.explanation, "keeps playing"),
        "refusal with no gain at Mix 50%: " + dry_kept.filter_note() + " / " + dry_kept.plays);
}

int main() {
    if (convolver::test::run_cases({
            {"bypass_follows_status", bypass_follows_status},
            {"awaiting_validation", awaiting_validation},
            {"kept_list", kept_list},
            {"report_count", report_count},
            {"revision_moves", revision_moves},
            {"cases", cases},
            {"cases_in_comma_locale", [] { convolver::test::in_comma_locale("report", cases); }},
            {"actions", actions},
            {"window_warnings", window_warnings},
            {"manual_gain_advice", manual_gain_advice},
            {"log_agrees", log_agrees},
            {"diagnostics", diagnostics},
            {"meters_words", meters_words},
            {"processing_time_words", processing_time_words},
            {"processing_time_words_in_comma_locale",
             [] { convolver::test::in_comma_locale("processing time", processing_time_words); }},
            {"meters_words_in_comma_locale",
             [] { convolver::test::in_comma_locale("meters", meters_words); }},
            {"wider_inputs", wider_inputs},
            {"encoding", encoding},
            {"output_routes", output_routes},
            {"decimal_text", [] { decimal_text(true); }},
            {"decimal_text_in_comma_locale",
             [] { convolver::test::in_comma_locale("decimal text", [] { decimal_text(false); }); }},
            // jrp's review of 8898830: an output's gain read "×0,5" in de_DE.
            {"output_routes_in_comma_locale",
             [] { convolver::test::in_comma_locale("output routes", output_routes); }},
        }))
        return 1;
    std::cout << "host report tests passed\n";
    return 0;
}
