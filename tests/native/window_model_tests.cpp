// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-34: what Convolver's window does on every system (portable/window_model.hpp),
// from the typed report the formats pass: the content shown, the
// Latency note, typed values, the settings' edits, Choose… requests, the
// Recent menu and reloading when a filter's files change.
#include "comma_locale.hpp"
#include "convolver/host.hpp"
#include "file_stamp.hpp"
#include "host_report.hpp"
#include "require.hpp"
#include "temp_path.hpp"
#include "window_model.hpp"
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <tuple>
#include <vector>

namespace fs = std::filesystem;
using namespace convolver;
using namespace convolver::view;

namespace {
using ::convolver::test::require;

HostReport sample_report() {
    HostReport r;
    r.status.status = HostStatus::load_failed;
    r.status_name = "Load failed";
    r.title = "Convolver 0.13.6, VST3 #1 in REAPER";
    r.problem = "The file was refused.";
    r.plays = "The earlier filter still plays.";
    r.cause = "Its sample rate is 48000 Hz.";
    r.fix = "Choose a filter made for 44100 Hz.";
    r.note = "A note.";
    r.action = "choose filter";
    r.filter_name = "room.cfg";
    r.filter_note = "Could not load “room-48k.wav”.";
    r.filter_rate = "44100 Hz";
    r.filter_channels = "2 in → 2 out";
    r.filter_length = "1.37 s";
    r.filter_taps = "65536 taps";
    r.filter_path = "/filters/room.cfg";
    r.filter_files = {"/filters/room.cfg", "/filters/left.wav"};
    r.audio = {{"Host sample rate", "44100 Hz", "", false, "The host's rate."},
               {"Host channels", "6 in, 2 out", "(the filter has 2 inputs)", true, "Help."}};
    r.sample_rate = 44100;
    r.latency_waits = true;
    r.mix_note = "No dry signal.";
    r.reference = {{"Filter file", "/filters/room.cfg"}, {"Software", "Convolver 0.13.6"}};
    r.log_path = "/logs/convolver.log";
    r.gain_played = "-7.3";
    r.gain_played_db = -7.25;
    return r;
}

// PLUG-51: a crossover's report reaches the window with a details line for
// every output, in order, including the one no path feeds; the window and
// Copy Diagnostics show them as the report gives them.
void output_route_tests() {
    Configuration crossover{48000, 2, 4, 0, {}, {}, {}};
    crossover.paths = {{{1.f}, {{0, 1}}, {{0, 1}}},
                       {{1.f}, {{1, 1}}, {{1, 1}}},
                       {{1.f}, {{0, 1}, {1, 1}}, {{2, .5f}}}};
    const HostLayout layout{48000, 2, 4};
    HostFilter filter(8);
    filter.load(HostState{crossover}, layout, [](const HostPlayback&) {});
    HostReportFacts facts;
    facts.format = "VST3 #1";
    facts.host = layout;
    facts.running = true;
    const auto report = host_report(filter, facts);
    const auto c = window_content(&report, true, true);
    std::vector<std::pair<std::string, std::string>> outputs;
    for (const auto& line : c.reference)
        if (line.first.starts_with("Out "))
            outputs.emplace_back(line.first, line.second);
    const std::vector<std::pair<std::string, std::string>> expected{
        {"Out 1", "In 1"},
        {"Out 2", "In 2"},
        {"Out 3", "(In 1 + In 2) ×0.5"},
        {"Out 4", "nothing: silent, in bypass too"}};
    require(outputs == expected, "the window's output lines");
}

void content_tests() {
    const auto fields = sample_report();
    const auto c = window_content(&fields, true, true);
    require(c.available && c.status == static_cast<int>(HostStatus::load_failed), "status");
    require(c.status_name == "Load failed" && c.tone == StatusTone::failure &&
                c.symbol == StatusSymbol::failed,
            "status look");
    require(c.title == "Convolver 0.13.6, VST3 #1 in REAPER", "title");
    require(c.problem == "The file was refused." && c.plays == "The earlier filter still plays." &&
                c.cause == "Its sample rate is 48000 Hz." &&
                c.fix == "Choose a filter made for 44100 Hz." && c.note == "A note.",
            "message parts");
    require(c.boxed() && c.message_shown(), "a problem is boxed");
    require(c.action == WindowAction::choose_filter, "Choose is the fix's action");
    require(c.filter_name == "room.cfg", "filter name");
    // PLUG-40: after a refusal the Fix says what to do; no drop hint.
    require(c.filter_note == "Could not load “room-48k.wav”.",
            "filter note after a refusal: " + c.filter_note);
    require(c.facts_shown && c.filter_rate == "44100 Hz" && c.filter_channels == "2 in → 2 out" &&
                c.filter_length == "1.37 s" && c.filter_taps == "65536 taps" &&
                c.filter_speakers.empty(),
            "the filter's facts");
    require(c.audio.size() == 2 && c.audio[0].label == "Host sample rate" &&
                c.audio[0].value == "44100 Hz" && c.audio[0].note.empty() && !c.audio[0].problem &&
                c.audio[0].help == "The host's rate." && c.audio[1].problem &&
                c.audio[1].note == "(the filter has 2 inputs)",
            "audio facts");
    require(c.reference.size() == 2 && c.reference[0].first == "Filter file" &&
                c.reference[0].second == "/filters/room.cfg" && c.reference[1].first == "Software",
            "reference lines");
    require(c.mix_note == "No dry signal." && c.sample_rate == 44100 && c.latency_waits,
            "settings facts");
    // PLUG-55: the dimmed Gain slider is placed from the number, not its text.
    require(c.gain_played == "-7.3" && c.gain_played_db == -7.25, "the gain played");
    require(c.log_path == "/logs/convolver.log" && c.filter_path == "/filters/room.cfg" &&
                c.filter_files == fields.filter_files,
            "paths");
    // The same report shows the same content: no redraw.
    require(window_content(&fields, true, true) == c, "equal content for an equal report");

    // A window that cannot load files gives no Choose action.
    const auto fixed = window_content(&fields, false, true);
    require(fixed.filter_note == "Could not load “room-48k.wav”." &&
                fixed.action == WindowAction::none,
            "a window without loading");

    // Copy Diagnostics stays as an action either way.
    auto report = sample_report();
    report.action = "copy diagnostics";
    report.filter_note.clear();
    const auto& copy = report;
    const auto c2 = window_content(&copy, false, true);
    require(c2.action == WindowAction::copy_diagnostics && c2.filter_note.empty(),
            "copy diagnostics");
    // PLUG-44: no drop hint under the name; the Fix and Choose…'s tooltip
    // name dropping a file.
    require(window_content(&copy, true, true).filter_note.empty(), "a drop hint under the name");

    // Active, nothing to say: no message, no box.
    HostReport active;
    active.status.status = HostStatus::active;
    active.status_name = "Active";
    const auto& quiet = active;
    const auto c3 = window_content(&quiet, true, true);
    require(c3.tone == StatusTone::positive && c3.symbol == StatusSymbol::active &&
                !c3.message_shown() && !c3.boxed() && !c3.facts_shown && c3.audio.empty(),
            "active and quiet");
    for (const auto& [status, tone, symbol] :
         {std::tuple{HostStatus::no_filter, StatusTone::plain, StatusSymbol::empty},
          std::tuple{HostStatus::unchecked, StatusTone::plain, StatusSymbol::waiting},
          std::tuple{HostStatus::fault, StatusTone::warning, StatusSymbol::fault},
          std::tuple{HostStatus::bypassed, StatusTone::plain, StatusSymbol::bypassed},
          std::tuple{HostStatus::silent, StatusTone::warning, StatusSymbol::fault}}) {
        active.status.status = status;
        const auto c4 = window_content(&active, true, true);
        require(c4.tone == tone && c4.symbol == symbol,
                "status look for " + std::to_string(static_cast<int>(status)));
    }
    // PLUG-52: each status word's tooltip names the word it explains.
    for (const auto& [status, word] :
         {std::pair{HostStatus::active, "Active:"}, std::pair{HostStatus::no_filter, "No filter:"},
          std::pair{HostStatus::load_failed, "Load failed:"},
          std::pair{HostStatus::unchecked, "Waiting for host:"},
          std::pair{HostStatus::fault, "Audio fault:"},
          std::pair{HostStatus::bypassed, "Bypassed:"},
          std::pair{HostStatus::mismatch, "Mismatch:"}, std::pair{HostStatus::silent, "Silent:"}}) {
        active.status.status = status;
        const auto help = window_content(&active, true, true).status_help;
        require(help.rfind(word, 0) == 0, "status help: " + help);
        if (status == HostStatus::fault)
            require(help.find("silenced output that grew too large, invalid input samples or an "
                              "audio block") != std::string::npos &&
                        help.find("Copy Diagnostics") != std::string::npos,
                    "fault help: " + help);
    }
    require(window_content(nullptr, true, true).status_help.empty(),
            "status help without a report");
    // The sliders' tooltips name the click that resets them, and nothing for
    // a setting that is not a slider.
    require(slider_help("Gain", "Ctrl-click").find("Ctrl-click to put back 0 dB.") !=
                    std::string::npos &&
                slider_help("Mix", "Option-click").find("Option-click to put back 100%.") !=
                    std::string::npos &&
                slider_help("Latency", "Option-click").empty(),
            "slider help: " + slider_help("Gain", "Ctrl-click"));
    // PLUG-65: the Gain mode menu's tooltip explains each mode by the name the
    // menu shows; Latency's says the host is told the delay. Nothing for a
    // slider.
    const auto mode_help = choice_help("Gain mode");
    for (const char* mode : {"Manual:", "Auto (Estimated):", "Clip-safe (Static):"})
        require(mode_help.find(mode) != std::string::npos, "Gain mode help: " + mode_help);
    require(choice_help("Latency").find("The host is told the delay") != std::string::npos &&
                choice_help("Gain").empty(),
            "choice help: " + choice_help("Latency"));

    // PLUG-52, DIAG-28: a kept filter that does not suit the host is
    // Mismatch, drawn in the warning colour with the waiting clock; Waiting
    // for host with no problem stays plain.
    {
        HostReport kept;
        kept.status.status = HostStatus::mismatch;
        kept.problem = "The saved filter is for 44100 Hz, and the host runs at 48000 Hz.";
        const auto& warned = kept;
        const auto c5 = window_content(&warned, true, true);
        require(c5.tone == StatusTone::warning && c5.symbol == StatusSymbol::waiting &&
                    c5.status_name == "Mismatch" && c5.boxed(),
                "a silent kept filter is a warning");
        HostReport early;
        early.status.status = HostStatus::unchecked;
        const auto c6 = window_content(&early, true, true);
        require(c6.tone == StatusTone::plain && c6.status_name == "Waiting for host",
                "waiting for the host is plain");
        // DIAG-39: Active with a problem of its own (a filter that plays as
        // silence) is a warning, with the warning symbol, not green.
        HostReport noticed;
        noticed.status.status = HostStatus::active;
        noticed.problem = "The filter plays as silence.";
        const auto c7 = window_content(&noticed, true, true);
        require(c7.tone == StatusTone::warning && c7.message_tone() == StatusTone::warning &&
                    c7.symbol == StatusSymbol::fault && c7.status_name == "Active",
                "Active with a problem is a warning");
    }

    // REL-32 (jrp's 0.23.0 smoke test, 6 December 2026): with no filter, a
    // window that chooses files drops the fix, which its Choose Filter
    // button says, but still names the examples (PLUG-45: Try an Example); one that cannot
    // choose files keeps the whole fix. PLUG-94: only a window whose menu
    // lists examples names them, with no filter or with faults and none.
    {
        HostReport empty;
        empty.status.status = HostStatus::no_filter;
        empty.plays = "Audio passes unchanged.";
        empty.fix = "Choose a filter.";
        empty.action = "choose filter";
        const auto chooses = window_content(&empty, true, true);
        require(chooses.fix.empty() && chooses.note == host_examples_hint &&
                    chooses.message_shown() && chooses.filter_name == "No filter loaded",
                "no filter, Choose Filter: " + chooses.note);
        const auto presets = window_content(&empty, false, true);
        require(presets.fix == empty.fix && presets.note.empty(),
                "no filter, presets only: " + presets.note);
        const auto bare = window_content(&empty, true, false);
        require(bare.fix.empty() && bare.note.empty() && bare.message_shown(),
                "no filter, no examples in the menu: " + bare.note);
        HostReport faulted = empty;
        faulted.status.status = HostStatus::fault;
        faulted.note = "Choose a filter.";
        require(window_content(&faulted, true, true).note ==
                        std::string("Choose a filter. ") + host_examples_hint &&
                    window_content(&faulted, true, false).note == faulted.note,
                "faults with no filter: " + window_content(&faulted, true, true).note);
        faulted.filter_rate = "48000 Hz";
        require(window_content(&faulted, true, true).note == faulted.note,
                "faults with a filter: " + window_content(&faulted, true, true).note);
    }

    // No report: the window says so and how to recover.
    const auto none = window_content(nullptr, true, true);
    require(!none.available && none.status == -1 && none.status_name == "Status unavailable" &&
                none.title == "Convolver" && none.boxed() && !none.fix.empty() &&
                none.filter_note.empty(),
            "no report");
}

void latency_tests() {
    require(latency_note(256, 48000, false, false) == "Adds 5.3 ms",
            latency_note(256, 48000, false, false));
    require(latency_note(256, 48000, true, false) ==
                "Adds 5.3 ms; pending: the previous latency still plays",
            "waiting");
    require(latency_note(256, 0, true, false) == "Pending: the previous latency still plays",
            "waiting without a rate");
    require(latency_note(256, 0, false, false).empty(), "nothing to say");
    // PLUG-52: none is said too, beside the host's block size.
    require(latency_note(0, 48000, false, false) == "No added delay" &&
                latency_note(0, 0, false, false) == "No added delay" &&
                latency_note(0, 0, true, false) ==
                    "No added delay; pending: the previous latency still plays",
            latency_note(0, 0, true, false));
    // AU-19 (jrp's review, 22 November 2026): with the plug-in stopped, the
    // choice is selected for the next start.
    require(latency_note(256, 48000, false, true) ==
                "Adds 5.3 ms; applies when the host next starts the plug-in",
            latency_note(256, 48000, false, true));
    require(latency_note(256, 0, false, true) == "Applies when the host next starts the plug-in",
            "stopped without a rate");
}

void typed_tests() {
    const auto is = [](std::optional<double> got, double want) {
        return got && std::abs(*got - want) < 1e-12;
    };
    require(is(typed_value("-6", -100, 24), -6), "-6");
    require(is(typed_value(" -6,5 ", -100, 24), -6.5), "a decimal comma");
    require(is(typed_value("−3.5", -100, 24), -3.5), "a minus sign");
    require(is(typed_value("-6 dB", -100, 24), -6), "a unit after the number");
    require(is(typed_value("50%", 0, 100), 50), "a percent sign");
    require(is(typed_value("200", -100, 24), 24) && is(typed_value("-1e9", -100, 24), -100),
            "clamped to the range");
    require(!typed_value("", 0, 1) && !typed_value("dB", 0, 1) && !typed_value("nan", 0, 1) &&
                !typed_value("1e999", 0, 1),
            "not a finite number");
}

// PLUG-52: the Gain slider's taper keeps its ends at the parameter's range,
// gives -30 to +12 dB most of the travel, and turns back into the same gain.
void taper_tests() {
    require(gain_position(min_gain_db) == 0 && gain_position(max_gain_db) == 1 &&
                gain_position(-500) == 0 && gain_position(500) == 1 &&
                gain_position(std::nan("")) == 0,
            "taper ends");
    require(gain_position(12) - gain_position(-30) > 0.75, "taper's middle");
    double last = -1;
    for (double db = min_gain_db; db <= max_gain_db; db += 0.5) {
        const double at = gain_position(db);
        require(at > last && std::abs(gain_at_position(at) - db) < 1e-9,
                "taper round trip at " + std::to_string(db));
        last = at;
    }
    require(gain_at_position(0) == min_gain_db && gain_at_position(1) == max_gain_db &&
                gain_at_position(-1) == min_gain_db && gain_at_position(2) == max_gain_db,
            "taper positions beyond the ends");
}

// PLUG-76: a shown message takes its own height up to the scroll cap, and 0
// when empty (reverses PLUG-52's fixed slot).
void slot_tests() {
    require(message_height(0, 200) == 0 && message_height(-10, 200) == 0,
            "an empty message collapses");
    require(message_height(17, 200) == 17 && message_height(120, 200) == 120,
            "a message keeps its own height");
    require(message_height(500, 200) == 200, "the most before scrolling");
}

// PLUG-52, PLUG-76: the note beside Choose Filter saying a changed file reloads.
void watch_note_tests() {
    require(watch_note((fs::path("filters") / "room.cfg").string(), true) ==
                "Reloads when room.cfg changes.",
            "watch note");
    const auto long_file =
        (fs::path("filters") / "very-long-room-correction-filter-name-48000.cfg").string();
    require(watch_note(long_file, true) ==
                "Reloads when very-long-room-correction-filter-name-48000.cfg changes.",
            "long watch note");
    require(watch_note("/filters/room.cfg", false).empty() && watch_note("", true).empty(),
            "no watch note");
}

// PLUG-73: what both windows take from the model rather than writing
// twice: the buttons' tooltips, Reload's title and the Gain mode rule.
void shared_text_tests() {
    require(choose_help(false).find(", reloads it, or loads a recent one; you can also drop") !=
                    std::string::npos &&
                choose_help(true).find("; the arrow also reloads it or loads a recent one") !=
                    std::string::npos &&
                choose_help(true).find("The project keeps the filter itself") != std::string::npos,
            "Choose Filter's tooltip: " + choose_help(true));
    require(log_help("File Explorer") == "Shows the Convolver log file in File Explorer." &&
                log_help("the Finder") == "Shows the Convolver log file in the Finder.",
            "Show Log's tooltip: " + log_help("the Finder"));
    require(std::string(bypass_help).rfind("Lets the audio through", 0) == 0 &&
                std::string(diagnostics_help).rfind("Copies this report", 0) == 0 &&
                std::string(choose_prompt).back() != '.',
            "button tooltips");
    const auto room = (fs::path("filters") / "room.cfg").string();
    require(reload_title(room) == "Reload room.cfg" && reload_title("") == "Reload",
            "Reload's title: " + reload_title(room));
    // VST3-33: what a screen reader reads for the Gain and Mix sliders.
    require(spoken_setting("-6", "dB") == "-6 dB" && spoken_setting("50", "% wet") == "50% wet" &&
                spoken_setting("-6", " dB") == "-6 dB" && spoken_setting("3.5", "") == "3.5" &&
                spoken_setting("", "dB").empty(),
            "spoken setting values");
    require(!gain_moded(0, "-7.3", "") && !gain_moded(NAN, "-7.3", "") && !gain_moded(1, "", "") &&
                gain_moded(1, "-7.3", "") && gain_moded(2, "", "No figure for this filter.") &&
                gain_moded(1.4, "-7.3", ""),
            "Gain mode rule");
}

void choose_tests() {
    ChooseRequests choose;
    require(!choose.pending() && !choose.finish(0), "nothing pending");
    const auto first = choose.start();
    const auto second = choose.start(); // A newer dialog replaces the first.
    require(!choose.finish(first) && choose.pending(), "an older request is forgotten");
    require(choose.finish(second) && !choose.pending(), "the pending request");
    require(!choose.finish(second), "an answer is taken once");
    const auto third = choose.start();
    choose.stop(); // The window closed.
    require(!choose.finish(third), "a closed window forgets its request");
}

// PLUG-93: the settings' edits both windows make, as the host sees them:
// each edit opened once and closed once, values only inside an open edit.
void setting_edit_tests() {
    std::vector<std::string> calls;
    SettingEdits edits({[&](std::size_t i) { calls.push_back("begin " + std::to_string(i)); },
                        [&](std::size_t i) { calls.push_back("end " + std::to_string(i)); },
                        [&](std::size_t i, double v) {
                            calls.push_back("write " + std::to_string(i) + " " +
                                            std::to_string(static_cast<int>(v)));
                        }});
    const auto took = [&](const std::vector<std::string>& want, const char* what) {
        require(calls == want, what);
        calls.clear();
    };
    edits.set(0, -6);
    took({"begin 0", "write 0 -6", "end 0"}, "a value of its own is one edit");
    require(!edits.any_open(), "and leaves none open");

    edits.begin(2); // A drag.
    edits.begin(2);
    edits.set(2, 40);
    edits.set(2, 50);
    require(edits.open(2) && !edits.open(0), "the drag's edit stays open");
    edits.close();
    edits.close();
    took({"begin 2", "write 2 40", "write 2 50", "end 2"}, "a drag is one edit, closed once");

    edits.begin(0);
    edits.set(3, 1); // A menu chosen while a drag was left open.
    took({"begin 0", "end 0", "begin 3", "write 3 1", "end 3"},
         "another setting's edit closes the open one first");
    edits.begin(0);
    edits.begin(2);
    took({"begin 0", "end 0", "begin 2"}, "at most one edit is open");
    edits.hold(0);
    require(edits.open(2), "holding another setting leaves the open edit");
    edits.hold(2);
    took({"end 2"}, "holding the setting being dragged ends its edit");

    // Typing in a box.
    require(edits.commit(0, "-3", -100, 24).outcome == SettingEdits::Typed::Outcome::unchanged &&
                calls.empty(),
            "a box the user did not change sets nothing");
    edits.typing(0);
    require(edits.typed(0) && !edits.typed(2), "the box typed in");
    edits.typing(2);
    require(edits.typed(2) && !edits.typed(0), "one box typed in at a time");
    edits.drop_typing(0);
    require(edits.typed(2), "dropping another box's typing leaves this one");
    auto typed = edits.commit(2, "150", 0, 100);
    require(typed.outcome == SettingEdits::Typed::Outcome::set && typed.value == 100 &&
                !edits.typed(2),
            "typed text sets the value, clamped, once");
    took({"begin 2", "write 2 100", "end 2"}, "as an edit of its own");
    edits.typing(0);
    typed = edits.commit(0, "loud", -100, 24);
    require(typed.outcome == SettingEdits::Typed::Outcome::refused && !edits.typed(0) &&
                calls.empty(),
            "text that is not a number is refused and sets nothing");
    edits.typing(0);
    edits.begin(0); // The user drags the slider beside the box.
    edits.drop_typing(0);
    require(edits.commit(0, "-3", -100, 24).outcome == SettingEdits::Typed::Outcome::unchanged,
            "moving the slider drops what was typed");
    edits.typing(0);
    edits.hold(0); // PLUG-50: a Gain mode now plays its own gain.
    require(!edits.typed(0) && !edits.any_open(), "a held setting keeps neither");
    took({"begin 0", "end 0"}, "the drag's edit ended when the setting was held");

    edits.typing(0);
    edits.reset(0, 0); // Option-click or Ctrl-click.
    require(!edits.typed(0), "a reset drops what was typed");
    took({"begin 0", "write 0 0", "end 0"}, "a reset is one edit of its own");

    // A host that calls back while an edit ends (the window reads the
    // settings again) finds none open.
    const SettingEdits* reading = nullptr;
    bool open_inside = true;
    SettingEdits nested(
        {nullptr, [&](std::size_t) { open_inside = reading->any_open(); }, nullptr});
    reading = &nested;
    nested.begin(1);
    nested.close();
    require(!open_inside, "an ended edit is closed before the host hears");
    SettingEdits quiet({});
    quiet.set(0, 1); // No callbacks: nothing to call.
    require(!quiet.any_open(), "an edit with no host still closes");
}

void recent_tests(const fs::path& dir) {
    fs::create_directories(dir / "Filters");
    std::ofstream(dir / "Filters" / "room.cfg") << "x";
    std::ofstream(dir / "near.wav") << "x";
    const auto room = (dir / "Filters" / "room.cfg").string();
    const auto near = (dir / "near.wav").string();
    const auto gone = (dir / "gone.cfg").string();
    const auto entries = recent_entries({room, gone, near});
    require(entries.size() == 2, "missing files are left out");
    require(entries[0].title == "room.cfg — Filters" && entries[0].path == room,
            "name and folder: " + entries[0].title);
    require(entries[1].path == near && entries[1].title.rfind("near.wav — ", 0) == 0,
            "second entry: " + entries[1].title);
    // PLUG-100 (jrp's GarageBand run on 1.2.19, 13 December 2026): copies
    // of one example, installed and downloaded, read the same by name and
    // folder, so each shows the folders that tell it apart, as a saved list
    // entry's label does; a filter.cfg in a folder of another name, and a
    // copy that is gone, widen nothing.
    const auto example = [&](const fs::path& top) {
        const auto folder = dir / top / "examples" / "echo";
        fs::create_directories(folder);
        std::ofstream(folder / "filter.cfg") << "x";
        return (folder / "filter.cfg").string();
    };
    const auto installed = example("Convolver");
    const auto downloaded = example(fs::path("Downloads") / "convolver-1.2.19");
    fs::create_directories(dir / "stereo");
    std::ofstream(dir / "stereo" / "filter.cfg") << "x";
    const auto stereo = (dir / "stereo" / "filter.cfg").string();
    const auto lost = (dir / "Lost" / "examples" / "echo" / "filter.cfg").string();
    const auto alike = recent_entries({installed, room, downloaded, lost, stereo});
    require(alike.size() == 4, "alike: missing files are left out");
    require(alike[0].title == "filter.cfg — Convolver/examples/echo" && alike[0].path == installed,
            "alike, installed: " + alike[0].title);
    require(alike[1].title == "room.cfg — Filters", "alike, others unchanged: " + alike[1].title);
    require(alike[2].title == "filter.cfg — convolver-1.2.19/examples/echo" &&
                alike[2].path == downloaded,
            "alike, downloaded: " + alike[2].title);
    require(alike[3].title == "filter.cfg — stereo", "alike, another folder: " + alike[3].title);
}

void touch(const fs::path& file, const std::string& text, fs::file_time_type when) {
    std::ofstream(file, std::ios::binary | std::ios::trunc) << text;
    fs::last_write_time(file, when);
}

void watch_tests(const fs::path& dir) {
    const auto cfg = dir / "watch.cfg";
#ifdef _WIN32
    const auto wav = dir / "watch.wav";
#else
    // A legal newline in a POSIX filename must remain part of one watched path.
    const auto wav = dir / "watch\nfile.wav";
#endif
    const auto start = fs::file_time_type::clock::now() - std::chrono::hours(1);
    touch(cfg, "a", start);
    touch(wav, "b", start);
    FileWatch watch;
    const auto wait_for_baseline = [&] {
        for (int i = 0; i < 2000 && !watch.settled(); ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        require(watch.settled(), "file baseline timed out");
    };
    const auto check_now = [&] {
        for (int i = 0; i < 2000; ++i) {
            if (auto result = watch.due())
                return *result;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        throw std::runtime_error("file check timed out");
    };
    require(!check_now(), "nothing followed");
    watch.follow(cfg.string(), {cfg.string(), wav.string()});
    require(watch.path() == cfg.string() && !check_now(), "unchanged files");

    // A change is due once it has stayed the same for one check.
    touch(wav, "bb", start + std::chrono::minutes(1));
    require(!check_now(), "a change waits one check");
    require(check_now(), "a settled change is due");
    require(!check_now(), "then taken as what plays");

    // PLUG-96: a file replaced by another of the same size and time (a copy
    // that keeps the original's time) has a new identity, so it is due.
    // The spare exists while the old file does, so it has another number.
    const auto spare = dir / "spare.wav";
    touch(spare, "dd", start + std::chrono::minutes(1));
    fs::rename(spare, wav);
    require(!check_now(), "a replacement keeping size and time waits one check");
    require(check_now(), "a replacement keeping size and time is due");
    require(!check_now(), "then taken as what plays");
    // Permissions alone are not an edit: nothing reloads.
    const auto permissions = fs::status(wav).permissions();
    fs::permissions(wav, fs::perms::owner_write, fs::perm_options::remove);
    require(!check_now() && !check_now(), "a permissions change is not an edit");
    fs::permissions(wav, permissions);
    require(!check_now() && !check_now(), "nor is restoring them");

    // A file still being written is not read half way.
    touch(wav, "bbb", start + std::chrono::minutes(2));
    require(!check_now(), "first change");
    touch(wav, "bbbb", start + std::chrono::minutes(3));
    require(!check_now(), "still changing");
    require(check_now(), "settled");

    // settle() takes the files as they are: a change made while watching
    // was off is not reloaded.
    touch(cfg, "aa", start + std::chrono::minutes(4));
    watch.settle();
    require(!check_now() && !check_now(), "settled by hand");

    // The same list keeps what was recorded; a new list starts again.
    touch(cfg, "aaa", start + std::chrono::minutes(5));
    watch.follow(cfg.string(), {cfg.string(), wav.string()});
    require(!check_now() && check_now(), "the same list keeps its record");
    watch.follow(wav.string(), {wav.string()});
    require(watch.files() == std::vector<std::string>{wav.string()} && !check_now() && !check_now(),
            "a new list starts from now");

    // A deleted file is not reloaded, and its change is then taken as seen.
    fs::remove(wav);
    require(!check_now() && !check_now() && !check_now(), "a deleted file");

    // ROBUST-22 (outside review, 13 December 2026): a changed .cfg may name
    // other files, so it reloads even when a file the old one named has
    // gone; the loader then reads what the new one names (a failed load
    // keeps the filter that plays). Here the .cfg is edited to name
    // replacement.wav and previous.wav is removed between two checks.
    const auto previous = dir / "previous.wav", replacement = dir / "replacement.wav";
    touch(cfg, "a", start);
    touch(previous, "p", start);
    watch.follow(cfg.string(), {cfg.string(), previous.string()});
    require(!check_now() && !check_now(), "a .cfg and its IR, unchanged");
    touch(replacement, "r", start + std::chrono::minutes(5));
    touch(cfg, "names replacement.wav", start + std::chrono::minutes(5));
    require(!check_now(), "the edited .cfg waits one check");
    fs::remove(previous);
    require(!check_now(), "the removal waits one check too");
    require(check_now(), "an edited .cfg whose old IR has gone is due");
    require(!check_now(), "then taken as what plays");
    // A file that has gone, alone, is still not reloaded, and a later edit
    // of the .cfg is not blocked by it.
    touch(previous, "p", start);
    watch.settle();
    wait_for_baseline();
    require(!check_now() && !check_now(), "the old IR is back and watched");
    fs::remove(previous);
    require(!check_now() && !check_now() && !check_now(), "a removed IR alone");
    touch(cfg, "names replacement.wav again", start + std::chrono::minutes(6));
    require(!check_now() && check_now() && !check_now(),
            "an edit of the .cfg after its old IR had gone was never reloaded");
    fs::remove(replacement);
    // Each new baseline starts a worker; a burst of them (more than the
    // cancelled workers left waiting may number) still ends in a working
    // check once they have ended.
    for (int i = 0; i < 64; ++i)
        watch.settle();
    wait_for_baseline();
    touch(cfg, "after a burst of new baselines", start + std::chrono::minutes(7));
    require(!check_now() && check_now() && !check_now(),
            "the watch stopped checking after a burst of new baselines");

    // No filter: nothing is due.
    watch.follow("", {});
    require(!check_now(), "no filter");

    // PLUG-73: the window's check reloads the file only while the report,
    // read again, still names it.
    touch(cfg, "a", start);
    const std::vector<std::string> listed{cfg.string()};
    watch.follow(cfg.string(), listed);
    wait_for_baseline();
    watch.enable(false);
    touch(cfg, "disabled", start);
    require(!watch.settled() && !check_now(), "disabled watch still sampled files");
    watch.enable(true);
    wait_for_baseline();
    require(!check_now() && !check_now(), "reloaded an edit made while off");
    int reads = 0;
    const auto same = [&] {
        ++reads;
        watch.follow(cfg.string(), listed);
    };
    require(!watch.reload_due(same) && reads == 0, "nothing due, nothing read");
    touch(cfg, "aa", start + std::chrono::minutes(6));
    require(!watch.reload_due(same) && reads == 0, "a change waits one check");
    const auto wait_for_check = [&](const auto& reread) {
        for (int i = 0; i < 2000; ++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            if (const auto path = watch.reload_due(reread))
                return *path;
            if (watch.path() != cfg.string())
                break;
        }
        return std::string{};
    };
    require(wait_for_check(same) == cfg.string() && reads == 1, "the file that still plays");
    watch.settle(); // Ignore the pending scan, even if it has already completed.
    wait_for_baseline();
    touch(cfg, "aaa", start + std::chrono::minutes(7));
    const auto replaced = [&] { watch.follow(wav.string(), {wav.string()}); };
    require(wait_for_check(replaced).empty() && watch.path() == wav.string(),
            "the host replaced the filter: nothing reloads");
    watch.follow(cfg.string(), listed);
    wait_for_baseline();
    touch(cfg, "aaaa", start + std::chrono::minutes(8));
    bool attempted = false;
    for (int i = 0; i < 2000 && !attempted; ++i) {
        require(!watch.reload_due([&] {
            attempted = true;
            throw std::bad_alloc();
        }),
                "a failed report read should not reload");
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    require(attempted, "did not exercise the failed report read");
    require(wait_for_check(same) == cfg.string() && !check_now(),
            "a temporary report failure lost or repeated the edit");

    // Edit once, before a worker can possibly see the loaded version.
    const std::vector<HostFileStamp> loaded{detail::file_stamp(cfg)};
    touch(cfg, "bbbb", start + std::chrono::minutes(9));
    watch.follow(cfg.string(), listed, 1, loaded);
    require(!check_now() && check_now() && !check_now(),
            "the first scan swallowed an edit or reloaded it twice");

    // A manual reload of the same path supersedes an outstanding check.
    watch.follow(cfg.string(), listed, 2, loaded);
    require(!check_now(), "reload without two observations");
    bool refreshed = false;
    for (int i = 0; i < 2000 && !refreshed; ++i) {
        require(!watch.reload_due([&] {
            watch.follow(cfg.string(), listed, 3, {detail::file_stamp(cfg)});
            refreshed = true;
        }),
                "reloaded an obsolete request for the same file");
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    require(refreshed && !check_now() && !check_now(), "lost the newer load's stamps");
    watch.follow("", {});
    require(!watch.settled() && !check_now(), "sampler still active after clearing files");

    // ROBUST-22: a link whose file has gone is not there, on every system
    // (Windows described the link itself). Creating a link may need
    // Developer Mode on Windows; without it the check is skipped.
    {
        const auto gone = dir / "gone.wav", dangling = dir / "dangling.wav";
        touch(gone, "g", start);
        std::error_code linked;
        fs::create_symlink(gone, dangling, linked);
        if (linked) {
            std::cout << "dangling link: links cannot be made here (" << linked.message()
                      << "); not checked\n";
        } else {
            require(detail::file_stamp(dangling).available, "a link to a file that is there");
            fs::remove(gone);
            require(!detail::file_stamp(dangling).available,
                    "a link whose file has gone counted as there");
            fs::remove(dangling);
        }
    }

#ifndef _WIN32
    // CFG-5 (jrp, 12 December 2026): a link to the filter is watched with
    // the file it leads to, and pointing it at another file reloads, even
    // one with the same time and size.
    const auto first = dir / "first.cfg", second = dir / "second.cfg", link = dir / "link.cfg";
    touch(first, "same", start);
    touch(second, "same", start);
    fs::create_symlink(first, link);
    watch.follow(link.string(), {first.string(), link.string()});
    require(!check_now() && !check_now(), "a link, unchanged");
    touch(first, "samf", start + std::chrono::minutes(8));
    require(!check_now() && check_now(), "the file behind the link changed");
    touch(first, "same", start);
    watch.settle();
    wait_for_baseline();
    fs::remove(link);
    fs::create_symlink(second, link);
    require(!check_now() && check_now(), "the link now leads to another file");
    watch.follow(link.string(), {second.string(), link.string()});
    wait_for_baseline();
    fs::remove(link);
    fs::create_symlink(first, link);
    fs::remove(second);
    require(!check_now() && check_now() && !check_now(),
            "a missing old target blocked or repeated a link reload");
#endif
    // PLUG-94: a Try an Example list, read-only in the bundle, is followed
    // as no file (no Reload, no watch note); a file of the same name
    // elsewhere is watched as any other.
    const auto examples = dir / "Examples";
    fs::create_directories(examples);
    const auto echo = examples / "echo.txt";
    touch(echo, "a", start);
    watch.follow(echo.string(), {echo.string(), cfg.string()}, 0, {}, examples);
    touch(echo, "aa", start + std::chrono::minutes(8));
    require(watch.path().empty() && watch.files().empty() && !check_now() && !check_now() &&
                reload_title(watch.path()) == "Reload" && watch_note(watch.path(), true).empty(),
            "a bundled example is not watched: " + watch.path());
    watch.follow(echo.string(), {echo.string()}, 0, {}, dir / "other");
    require(watch.path() == echo.string(), "an echo.txt outside the examples folder");
}

// PLUG-10: the Output section from the meters, and a host that stops
// calling the plug-in shown as no audio now.
void meter_tests() {
    OutputMeterReader reader;
    const auto none = reader.read(std::nullopt);
    require(!none.available && none.rows.empty() &&
                none.summary == "Measured once the host starts the plug-in." &&
                none.help.find(words::reset_peaks) != std::string::npos,
            "meters before the host starts: " + none.summary);
    HostMeters m;
    m.sample_rate = 48000;
    m.frames = 48000 * 12;
    m.outputs = {{.peak = .5f, .level = .25f, .overs = 0},
                 {.peak = 1.5f, .level = .1f, .overs = 14},
                 {.peak = .01f, .level = 1e-5f, .overs = 0},
                 {}};
    const auto playing = reader.read(m);
    require(playing.available && playing.over &&
                playing.summary == "Peak +3.5 dBFS on Out 2 in 12 s; 14 samples over full scale" &&
                playing.advice.find("Clip-safe") != std::string::npos &&
                playing.advice.find("lower the level coming into the plug-in") != std::string::npos,
            "summary: " + playing.summary);
    require(
        playing.rows.size() == 4 &&
            playing.rows[0] == OutputMeterRow{"Out 1: −12.0 dBFS now, peak −6.0 dBFS", true} &&
            playing.rows[1] ==
                OutputMeterRow{"Out 2: −20.0 dBFS now, peak +3.5 dBFS, 14 samples over full scale",
                               true} &&
            // −100 dBFS is below meter_active_db.
            playing.rows[2] == OutputMeterRow{"Out 3: no audio now, peak −40.0 dBFS", false} &&
            playing.rows[3] == OutputMeterRow{"Out 4: no audio yet", false},
        "rows: " + playing.rows[0].text + " | " + playing.rows[1].text + " | " +
            playing.rows[2].text + " | " + playing.rows[3].text);
    // The same frames at a read soon after (between two of the host's
    // blocks, or at once after a load): still playing.
    auto now = OutputMeterReader::Clock::now();
    m.frames += 4800;
    require(reader.read(m, now).rows[0].active, "a host that plays");
    require(reader.read(m, now + std::chrono::milliseconds(meter_stop_ms - 1)).rows[0].active,
            "a refresh between two blocks shown as stopped");
    // The same frames for meter_stop_ms: the host stopped calling.
    const auto stopped = reader.read(m, now + std::chrono::milliseconds(meter_stop_ms));
    require(stopped.rows[0] == OutputMeterRow{"Out 1: no audio now, peak −6.0 dBFS", false},
            "a stopped host: " + stopped.rows[0].text);
    m.frames += 4800;
    now += std::chrono::seconds(5);
    require(reader.read(m, now).rows[0].active, "a host that plays again");
    // After Reset Peaks: nothing over, nothing yet.
    m.outputs = {{}, {.peak = 0, .level = .5f, .overs = 0}};
    m.frames = 0;
    const auto reset = reader.read(m, now);
    require(!reset.over && reset.advice.empty() &&
                reset.summary == "No audio in 0.0 s; no samples over full scale" &&
                reset.rows[1] == OutputMeterRow{"Out 2: no audio yet", false},
            "after a reset: " + reset.summary);
    // Many outputs: the rest on one line.
    m.outputs.assign(meter_rows + 4, HostOutputMeter{.peak = .5f, .level = .5f, .overs = 0});
    m.outputs.back().overs = 2;
    m.frames = 100;
    const auto many = reader.read(m);
    require(many.rows.size() == meter_rows + 1 && many.rows.back().active &&
                many.rows.back().text ==
                    "Out 17 to Out 20: 4 more outputs, listed by Copy Diagnostics",
            "many outputs: " + many.rows.back().text);
    // The help never claims to be the theoretical figure.
    require(many.help.find("theoretical peak") != std::string::npos, "help: " + many.help);
}
// PLUG-102: the Option E layout policy's decisions.
void policy_tests() {
    using namespace policy;
    const WidthNeeds needs; // 560 + 32 + 360
    require(!speakers_can_go_beside(951, needs, true) && speakers_can_go_beside(952, needs, true),
            "Speakers can go beside Response where both least widths fit");
    require(columns(1200, false, needs, true) == Columns{false, 1200, 0},
            "Speakers is a workspace until the user puts it beside Response");
    require(columns(1200, true, needs, true) == Columns{true, 808, 360},
            "beside, Response takes all the width Speakers leaves");
    require(columns(900, true, needs, true) == Columns{false, 900, 0},
            "too narrow: Speakers is a workspace again");
    require(
        offered_workspaces(columns(960, false, needs, true), true) ==
            std::vector<Workspace>{Workspace::response, Workspace::speakers, Workspace::details},
        "the bar offers all three workspaces with Speakers not beside");
    require(offered_workspaces(columns(1200, true, needs, true), true) ==
                std::vector<Workspace>{Workspace::response, Workspace::details},
            "beside, the bar offers Response and Details");
    const Columns beside = columns(1200, true, needs, true);
    const Columns apart = columns(900, true, needs, true);
    require(shown_workspace(Workspace::speakers, beside, true) == Workspace::response &&
                shown_workspace(Workspace::speakers, apart, true) == Workspace::speakers &&
                shown_workspace(Workspace::details, beside, true) == Workspace::details &&
                shown_workspace(Workspace::response, apart, true) == Workspace::response,
            "Speakers chosen while beside leaves Response; narrowing keeps the user's workspace");
    // Decision 24: until the plot, the bar offers Speakers and Details and
    // opens on Speakers; Speakers never goes beside a Response there is not.
    require(!speakers_can_go_beside(1600, needs, false) &&
                columns(1600, true, needs, false) == Columns{false, 1600, 0},
            "no Response: Speakers stays a workspace however wide the window");
    require(offered_workspaces(columns(1600, true, needs, false), false) ==
                    std::vector<Workspace>{Workspace::speakers, Workspace::details} &&
                first_workspace(false) == Workspace::speakers &&
                first_workspace(true) == Workspace::response,
            "no Response: Speakers and Details, opening on Speakers");
    require(shown_workspace(Workspace::response, columns(960, false, needs, false), false) ==
                    Workspace::speakers &&
                shown_workspace(Workspace::details, columns(960, false, needs, false), false) ==
                    Workspace::details,
            "a remembered Response with none shows Speakers; Details stays");
    // The outside review's sweep: every width from 560 to 1,600 points.
    for (const bool preferred : {false, true}) {
        double before = 0;
        bool was_beside = false;
        for (double width = least_width; width <= 1600; ++width) {
            const Columns c = columns(width, preferred, needs, true);
            require(c.response >= needs.response,
                    "Response keeps its least width at " + std::to_string(width));
            require(c.response + (c.speakers_beside ? needs.gap + c.speakers : 0) == width,
                    "the columns fill the window at " + std::to_string(width));
            const bool narrowed = c.response < before;
            require(!narrowed || (preferred && c.speakers_beside && !was_beside),
                    "a wider window narrows the plot only where Speakers goes beside it, at " +
                        std::to_string(width));
            before = c.response;
            was_beside = c.speakers_beside;
        }
    }

    const Subject slot_c{Subject::Kind::slot, 2};
    const Problem note{"note:solo", Severity::note, {}, "Left treble is soloed.", "", {}};
    const Problem could{"could-clip:slot 2",
                        Severity::could,
                        slot_c,
                        "C could clip.",
                        "",
                        {"use-clip-safe", "Use Clip-safe"}};
    const Problem happened{"clipped:speaker 0",
                           Severity::happened,
                           Subject{Subject::Kind::speaker, 0},
                           "Left bass reached clipping.",
                           "",
                           {"use-clip-safe", "Use Clip-safe"}};
    const Problem refused{"refused:slot 1",
                          Severity::failure,
                          Subject{Subject::Kind::slot, 1},
                          "Could not load “Living room 96k.cfg”.",
                          "Still playing B · “Living room 48k.cfg”.",
                          {"choose-file", "Choose File…"}};
    const Problem could_d{"could-clip:slot 3",
                          Severity::could,
                          Subject{Subject::Kind::slot, 3},
                          "D could clip.",
                          "",
                          {"use-clip-safe", "Use Clip-safe"}};
    Problems problems;
    require(problems.update({note, could, happened}) ==
                std::vector<std::string>{note.id, could.id, happened.id},
            "every problem is new at first");
    require(problems.ordered() == std::vector<Problem>{happened, could, note},
            "problems are most serious first");
    require(problems.update({could_d, happened, note, could}) ==
                std::vector<std::string>{could_d.id},
            "only the new problem is announced");
    require(problems.ordered() == std::vector<Problem>{happened, could, could_d, note},
            "equals keep the order they first appeared in, whatever order they come in");
    Problem could_again = could;
    could_again.detail = "C plays 2.5 dB lower with Clip-safe.";
    require(problems.update({note, could_again, could_d, happened}).empty() &&
                problems.ordered() == std::vector<Problem>{happened, could_again, could_d, note},
            "a changed problem keeps its place and is not announced again");
    require(problems.update({could_d, refused, note}) == std::vector<std::string>{refused.id} &&
                problems.ordered() == std::vector<Problem>{refused, could_d, note},
            "cleared problems leave and the rest keep their order");
    require(problems.update({could, could_d, note, refused}) ==
                    std::vector<std::string>{could.id} &&
                problems.ordered() == std::vector<Problem>{refused, could_d, could, note},
            "a problem that recurs is new again and takes its place after its equals");
    require(problems.update({}).empty() && problems.ordered().empty(), "all cleared");
    require(problems.update({could, could}) == std::vector<std::string>{could.id} &&
                problems.update({could}).empty() &&
                problems.ordered() == std::vector<Problem>{could},
            "an identity given twice is one problem, announced once");
    require(problems.update({}).empty(), "cleared again");

    require(problems_area({}, 0, 0) == ProblemsArea{}, "no problem, no area");
    require(problems_area({could}, 2, 3) == ProblemsArea{true, false, ""},
            "one problem that fits shows alone, without a summary");
    require(problems_area({could}, 2, 4) == ProblemsArea{true, true, "1 problem · shortened here"},
            "one problem too long for the area gets the summary and Review All");
    require(problems_area({could}, 3, 1).summary, "a long headline counts as too long");
    require(problems_area({refused, could}, 1, 1) ==
                ProblemsArea{true, true, "2 problems · the most serious first"},
            "more than one problem: the count and Review All");

    const Heights h{30, 170, 300, 340, 110}; // 650 in all, 610 at the workspace's least.
    require(wanted_height(h, 640, true, 900, Cause::user) == 650,
            "for the user's action, the window asks to grow to fit");
    require(wanted_height(h, 640, true, 620, Cause::user) == 0,
            "it never asks past the screen, nor to shrink");
    require(wanted_height(h, 700, true, 900, Cause::user) == 0, "it never asks to shrink");
    require(wanted_height(h, 640, true, 900, Cause::content) == 0,
            "a problem or a level never resizes the window");
    require(wanted_height(h, 640, false, 900, Cause::user) == 0,
            "a host that does not resize plug-ins is not asked");
    require(fit_height(h, 700) == Vertical{390, Scrolls::nothing},
            "room to spare goes to the workspace");
    require(fit_height(h, 650) == Vertical{340, Scrolls::nothing}, "a granted request fits");
    require(fit_height(h, 645) == Vertical{335, Scrolls::workspace},
            "a host that grants part of the request: the workspace scrolls");
    require(fit_height(h, 640) == Vertical{330, Scrolls::workspace},
            "a host that refuses: the workspace scrolls, the top and playback in view");
    require(fit_height(h, 600) == Vertical{300, Scrolls::window},
            "below the workspace's least, everything under the first line scrolls");
}

// EDGE-23: the Processing time line changes at once when timing starts or
// starts again, otherwise every processing_time_ms at most, and Technical
// details list it before the Software line.
void processing_time_tests() {
    OutputMeterReader reader;
    require(reader.read(std::nullopt).processing_time.empty(), "processing time before a start");
    HostMeters m;
    m.sample_rate = 48000;
    m.outputs = {{}};
    m.processing.block = 480;
    auto now = OutputMeterReader::Clock::now();
    const auto none = reader.read(m, now).processing_time;
    require(!none.empty() && none[0].second.starts_with("no real-time blocks measured"),
            "none measured: " + (none.empty() ? std::string() : none[0].second));
    m.processing = {
        .calls = 1, .nanoseconds = 1'000'000, .longest = 1'000'000, .frames = 480, .block = 480};
    const auto first = reader.read(m, now).processing_time;
    require(first == processing_time_lines(m), "the first call not shown at once");
    m.processing.calls = 2;
    m.processing.frames = 960;
    m.processing.nanoseconds = 3'000'000;
    m.processing.longest = 2'000'000;
    const auto soon = now + std::chrono::milliseconds(processing_time_ms - 1);
    require(reader.read(m, soon).processing_time == first, "changed before processing_time_ms");
    const auto later = now + std::chrono::milliseconds(processing_time_ms);
    require(reader.read(m, later).processing_time == processing_time_lines(m),
            "not changed after processing_time_ms");
    // Reset Peaks (fewer calls): at once.
    m.processing = {
        .calls = 1, .nanoseconds = 500'000, .longest = 500'000, .frames = 480, .block = 480};
    require(reader.read(m, later).processing_time == processing_time_lines(m),
            "a reset shown late");
    // Without meters: gone, and shown at once when they return.
    require(reader.read(std::nullopt, later).processing_time.empty(), "kept without meters");
    require(reader.read(m, later).processing_time == processing_time_lines(m),
            "shown late after a start");
    const std::vector<HostReference> reference{
        {"File", "room.wav"}, {"Software", "Convolver 1"}, {"Log", "convolver.log"}};
    const std::vector<HostReference> time{{"Processing time", "fast"}, {"About", "why"}};
    const auto details = technical_details(reference, time);
    require(details.size() == 5 && details[1] == time[0] && details[2] == time[1] &&
                details[3].first == "Software",
            "the lines before Software");
    require(technical_details(reference, {}) == reference, "no lines listed");
    const auto no_software = technical_details({{"File", "room.wav"}}, time);
    require(no_software.size() == 3 && no_software[1].first == "Processing time",
            "the lines at the end without Software");
}
} // namespace

// PLUG-102: the top of the Option E window from today's report and meters.
void top_tests() {
    using policy::Severity;
    const auto refused_report = sample_report();
    OutputMeterContent quiet_meters;
    quiet_meters.available = true;
    quiet_meters.summary = "Peak −3.2 dBFS on Out 2 in 12 s; no samples over full scale";
    const auto refused = top_content(window_content(&refused_report, true, true), quiet_meters,
                                     "Reloads when room.cfg changes.");
    require(refused.problems.size() == 1 && refused.problems[0].id == "refused" &&
                refused.problems[0].severity == Severity::failure &&
                refused.problems[0].headline == "Could not load “room-48k.wav”." &&
                refused.problems[0].detail ==
                    "The earlier filter still plays. The file was refused. Its sample rate is "
                    "48000 Hz. Choose a filter made for 44100 Hz. A note." &&
                refused.problems[0].fix == policy::Fix{fixes::choose_file, "Choose File…"},
            "a refusal is one failure: what was refused, what plays, why and the fix");
    require(!refused.notice && refused.quiet.empty(), "a problem leaves no quiet line");
    require(refused.description == "2 in → 2 out · 44100 Hz · 1.37 s long",
            "the filter described: " + refused.description);

    auto kept = sample_report();
    kept.filter_note = "Could not load “room-96k.cfg”.\nStill playing “room-48k.cfg”.";
    require(top_content(window_content(&kept, false, true), quiet_meters, "")
                    .problems[0]
                    .detail.starts_with("Still playing “room-48k.cfg”. The file was refused.") &&
                top_content(window_content(&kept, false, true), quiet_meters, "")
                    .problems[0]
                    .fix.id.empty(),
            "DIAG-44: the note's second line says what plays; no Choose File where the window "
            "cannot load");

    HostReport active;
    active.status.status = HostStatus::active;
    active.status_name = "Active";
    active.filter_rate = "48000 Hz";
    active.filter_channels = "2 in → 6 out";
    active.filter_length = "0.68 s";
    active.filter_speakers = "Front left, front right";
    const auto calm = top_content(window_content(&active, true, true), quiet_meters,
                                  "Reloads when room.cfg changes.");
    require(calm.problems.empty() && !calm.notice &&
                calm.quiet == quiet_meters.summary + " · Reloads when room.cfg changes.",
            "nothing wrong: the quiet line has the meters and the watch note: " + calm.quiet);
    require(calm.description == "2 in → 6 out · 48000 Hz · 0.68 s long · Front left, front right",
            "the speakers come last");

    active.problem = "The four-channel file plays as true stereo.";
    const auto noted = top_content(window_content(&active, true, true), quiet_meters, "");
    require(noted.problems.size() == 1 && noted.problems[0].severity == Severity::note &&
                noted.problems[0].id == "status",
            "a notice about a filter that plays is a note");
    active.status.status = HostStatus::mismatch;
    require(
        top_content(window_content(&active, true, true), quiet_meters, "").problems[0].severity ==
            Severity::failure,
        "Mismatch is a failure");
    active.problem.clear();

    OutputMeterContent over = quiet_meters;
    over.over = true;
    over.summary = "Peak +1.2 dBFS on Out 1 in 12 s; 14 samples over full scale";
    over.advice = "Lower Gain.";
    active.status.status = HostStatus::active;
    const auto clipped = top_content(window_content(&active, true, true), over, "");
    require(clipped.problems.size() == 1 && clipped.problems[0].id == "over-full-scale" &&
                clipped.problems[0].severity == Severity::happened &&
                clipped.problems[0].headline == over.summary &&
                clipped.problems[0].detail == "Lower Gain." &&
                clipped.problems[0].fix.id == fixes::reset_peaks && clipped.quiet.empty(),
            "samples over full scale have happened, until Reset Peaks");

    HostReport empty;
    empty.status.status = HostStatus::no_filter;
    empty.status_name = "No filter";
    empty.plays = "Audio passes unchanged.";
    empty.fix = "Choose a filter.";
    empty.action = "choose filter";
    const auto start = top_content(window_content(&empty, true, true), quiet_meters, "");
    require(start.problems.empty() && start.notice &&
                start.notice->headline == "Audio passes unchanged." &&
                start.notice->detail == host_examples_hint &&
                start.notice->fix.id == fixes::choose_file && start.quiet.empty() &&
                start.description.empty(),
            "no filter: a notice in the problems area's place, not a problem");

    const auto none = top_content(window_content(nullptr, true, true), {}, "");
    require(none.problems.size() == 1 &&
                none.problems[0].headline == "Could not read the plug-in's current status." &&
                none.problems[0].severity == Severity::failure,
            "no report is a failure");
}

int main() {
    fs::path dir;
    int status = 0;
    try {
        dir = ::convolver::test::create_temp_folder("convolver-window-model");
        content_tests();
        output_route_tests();
        latency_tests();
        meter_tests();
        convolver::test::in_comma_locale("meters", meter_tests);
        processing_time_tests();
        convolver::test::in_comma_locale("window content", content_tests);
        convolver::test::in_comma_locale("latency notes", latency_tests);
        convolver::test::in_comma_locale("output routes", output_route_tests);
        typed_tests();
        taper_tests();
        slot_tests();
        watch_note_tests();
        shared_text_tests();
        choose_tests();
        setting_edit_tests();
        recent_tests(dir);
        watch_tests(dir);
        policy_tests();
        top_tests();
        std::cout << "window model checks passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        status = 1;
    }
    std::error_code ec;
    fs::remove_all(dir, ec);
    return status;
}
