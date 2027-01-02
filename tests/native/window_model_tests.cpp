// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-34: what Convolver's window does on every system (portable/window_model.hpp),
// from the typed report the formats pass: the content shown, the
// Latency note, typed values, the settings' edits, Choose… requests, the
// Recent menu and reloading when a filter's files change.
#include "comma_locale.hpp"
#include "convolver/host.hpp"
#include "file_stamp.hpp"
#include "host_report.hpp"
#include "host_report_text.hpp"
#include "require.hpp"
#include "temp_path.hpp"
#include "window_model.hpp"
#include <algorithm>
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
    r.title = "Convolver 0.13.6, VST3 #1 in REAPER";
    r.problem = "The file was refused.";
    r.plays = "The earlier filter still plays.";
    r.cause = "Its sample rate is 48000 Hz.";
    r.fix = "Choose a filter made for 44100 Hz.";
    r.note = "A note.";
    r.action = "choose filter";
    r.filter_name = "room.cfg";
    r.filter_refused = "Could not load “room-48k.wav”.";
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
    // PLUG-55: the dimmed Gain slider is placed from the number, not its text.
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
    const auto c = window_content(&report, true, Examples::listed);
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
    const auto c = window_content(&fields, true, Examples::listed);
    require(c.available && c.status == HostStatus::load_failed, "status");
    require(c.status_name == "Load failed" && c.tone == StatusTone::failure &&
                c.symbol == StatusSymbol::failed,
            "status look");
    require(static_cast<const HostWindowFacts&>(c) == static_cast<const HostWindowFacts&>(fields),
            "the window must copy the title, filter name and facts, audio facts, reference lines, "
            "settings facts, the gain played and paths from the report");
    require(c.problem == "The file was refused." && c.plays == "The earlier filter still plays." &&
                c.cause == "Its sample rate is 48000 Hz." &&
                c.fix == "Choose a filter made for 44100 Hz." && c.note == "A note.",
            "message parts");
    require(c.boxed() && c.message_shown(), "a problem is boxed");
    require(c.action == WindowAction::choose_filter, "Choose is the fix's action");
    // PLUG-40: after a refusal the Fix says what to do; no drop hint.
    require(c.filter_note() == "Could not load “room-48k.wav”.",
            "filter note after a refusal: " + c.filter_note());
    require(c.facts_shown, "the filter's facts");
    // The same report shows the same content: no redraw.
    require(window_content(&fields, true, Examples::listed) == c,
            "equal content for an equal report");

    // A window that cannot load files gives no Choose action.
    const auto fixed = window_content(&fields, false, Examples::listed);
    require(fixed.filter_note() == "Could not load “room-48k.wav”." &&
                fixed.action == WindowAction::none,
            "a window without loading");

    // Copy Diagnostics stays as an action either way.
    auto report = sample_report();
    report.action = "copy diagnostics";
    report.filter_refused.clear();
    const auto c2 = window_content(&report, false, Examples::listed);
    require(c2.action == WindowAction::copy_diagnostics && c2.filter_note().empty(),
            "copy diagnostics");
    // PLUG-44: no drop hint under the name; the Fix and Choose…'s tooltip
    // name dropping a file.
    require(window_content(&report, true, Examples::listed).filter_note().empty(),
            "a drop hint under the name");

    // Active, nothing to say: no message, no box.
    HostReport active;
    active.status.status = HostStatus::active;
    const auto c3 = window_content(&active, true, Examples::listed);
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
        const auto c4 = window_content(&active, true, Examples::listed);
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
        const auto help = window_content(&active, true, Examples::listed).status_help;
        require(help.rfind(word, 0) == 0, "status help: " + help);
        if (status == HostStatus::fault)
            require(help.find("silenced output that grew too large, invalid input samples or an "
                              "audio block") != std::string::npos &&
                        help.find("Copy Diagnostics") != std::string::npos,
                    "fault help: " + help);
    }
    require(window_content(nullptr, true, Examples::listed).status_help.empty(),
            "status help without a report");
    // The sliders' tooltips name the click that resets them, and nothing for
    // a setting that is not a slider.
    require(slider_help("Gain", "Ctrl-click").find("Ctrl-click to put back 0 dB.") !=
                    std::string::npos &&
                slider_help("Mix", "Option-click").find("Option-click to put back 100%.") !=
                    std::string::npos &&
                slider_help("Mix", "Ctrl-click").find("protects a speaker driver") !=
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
        const auto c5 = window_content(&kept, true, Examples::listed);
        require(c5.tone == StatusTone::warning && c5.symbol == StatusSymbol::waiting &&
                    c5.status_name == "Mismatch" && c5.boxed(),
                "a silent kept filter is a warning");
        HostReport early;
        early.status.status = HostStatus::unchecked;
        const auto c6 = window_content(&early, true, Examples::listed);
        require(c6.tone == StatusTone::plain && c6.status_name == "Waiting for host",
                "waiting for the host is plain");
        // DIAG-39: Active with a problem of its own (a filter that plays as
        // silence) is a warning, with the warning symbol, not green.
        HostReport noticed;
        noticed.status.status = HostStatus::active;
        noticed.problem = "The filter plays as silence.";
        const auto c7 = window_content(&noticed, true, Examples::listed);
        require(c7.tone == StatusTone::warning && c7.message_tone() == StatusTone::warning &&
                    c7.symbol == StatusSymbol::fault && c7.status_name == "Active",
                "Active with a problem is a warning");
    }

    // PLUG-119: with nothing loaded, a window that chooses files leads with
    // what to do and has both ways to start. PLUG-94: it names the examples
    // only where its menu lists them. One that cannot choose files keeps the
    // report's fix, and one without the menu (Linux) says what plays.
    {
        HostReport empty;
        empty.status.status = HostStatus::no_filter;
        empty.plays = "Audio passes unchanged.";
        empty.fix = "Choose a filter.";
        empty.action = "choose filter";
        const auto chooses = window_content(&empty, true, Examples::listed);
        require(chooses.start && chooses.fix == words::choose_to_start &&
                    chooses.plays == "Until then audio passes unchanged. Try an Example plays one "
                                     "at once, such as a concert hall reverb. You can also drop a "
                                     "filter's file on this window." &&
                    chooses.note.empty() && chooses.filter_name == "No filter loaded",
                "no filter, Choose Filter: " + chooses.plays);
        const auto bare = window_content(&empty, true, Examples::missing);
        require(bare.start && bare.plays == "Until then audio passes unchanged. You can also drop "
                                            "a filter's file on this window.",
                "no filter, no examples installed: " + bare.plays);
        const auto presets = window_content(&empty, false, Examples::listed);
        require(!presets.start && presets.fix == empty.fix && presets.plays == empty.plays,
                "no filter, presets only: " + presets.plays);
        const auto small = window_content(&empty, true, Examples::none);
        require(!small.start && small.fix.empty() && small.plays == empty.plays,
                "no filter, no Try an Example menu: " + small.plays);
        for (const char* plays :
             {"Inputs and outputs differ, so Convolver plays silence.",
              "Bypass is on: audio passes unchanged.",
              "Nothing plays until the host starts the plug-in. The host has not sent its audio "
              "settings yet."}) {
            empty.plays = plays;
            require(window_content(&empty, true, Examples::missing)
                        .plays.starts_with(std::string(plays) + " You can also drop"),
                    std::string("what plays, as it is: ") + plays);
        }
        // Faults counted with nothing loaded, and a first load that failed:
        // the reason leads, and both buttons stay.
        HostReport faulted = empty;
        faulted.problem = "The host sent samples that are not numbers.";
        for (const auto status : {HostStatus::fault, HostStatus::load_failed}) {
            faulted.status.status = status;
            const auto shown = window_content(&faulted, true, Examples::listed);
            const auto top = top_message(shown);
            require(shown.start && shown.fix == faulted.fix && shown.plays == faulted.plays &&
                        top && top->start && top->headline == faulted.problem,
                    "a problem with no filter keeps its words: " + shown.plays);
        }
        // A filter that plays on after a refusal is not a first use.
        faulted.filter_rate = "48000 Hz";
        require(!window_content(&faulted, true, Examples::listed).start,
                "a filter is loaded: Choose File… alone");
        require(no_examples("/there") == "No examples found in /there" &&
                    no_examples({}) == "Folder unavailable",
                "what Try an Example says without any");
    }

    // No report: the window says so and how to recover.
    const auto none = window_content(nullptr, true, Examples::listed);
    require(!none.available && !none.status && none.status_name == "Status unavailable" &&
                none.title == "Convolver" && none.boxed() && !none.fix.empty() &&
                none.filter_note().empty(),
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
    // EDGE-13: the filter's own delay, reported with it.
    require(latency_note(0, 48000, false, false, 682.7) ==
                    "Reports 682.7 ms: the filter's own delay" &&
                latency_note(512, 48000, false, false, 682.7) ==
                    "Reports 693.4 ms with the filter's delay" &&
                latency_note(512, 48000, false, true, 682.7) ==
                    "Reports 693.4 ms; applies when the host next starts the plug-in",
            latency_note(512, 48000, false, false, 682.7));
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
    // Without a space too: "d" and "e" are also hexadecimal digits.
    for (const auto* text : {"-6dB", "-6db", "-6.0dB", " -6 dB", "-6e", "-6e+", "-6.e0dB"})
        require(is(typed_value(text, -100, 24), -6), text);
    require(is(typed_value(".5dB", -100, 24), .5) && is(typed_value("+6dB", -100, 24), 6),
            "a leading point or plus");
    require(!typed_value("-", 0, 1) && !typed_value(".", 0, 1) && !typed_value("e1", 0, 1),
            "no digits");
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

// EDGE-2: the window's width within its least and most, and how the
// height it is given is shared out.
void size_tests() {
    require(window_width(0) == layout::width && window_width(-5) == layout::width &&
                window_width(std::nan("")) == layout::width,
            "no width given: the smallest");
    require(window_width(300) == layout::width && window_width(760) == 760 &&
                window_width(3440) == 3440 && window_width(7680) == 7680 &&
                window_width(1e9) == layout::most_width,
            "a given width: no less than the least, and no design limit above");
    // Prose keeps to about 75 characters a line, or its least width.
    require(reading_width(520, 0, 7) == 520, "at the least width, the width it has");
    require(reading_width(1720, 1200, 7) == 525, "wider: a line of 75 characters");
    require(reading_width(1720, 1200, 6) == 520 && reading_width(700, 180, 8) == 600,
            "never narrower than at the least, nor wider than the window gives");
    require(reading_width(600, 80, 0) == 520, "no character width: the least width");
}

// PLUG-110: the stable frame. The window's height is given; the top line
// and playback keep their edges, the explanation gives up height down to
// what it keeps, the plot down to its least, then the workspace scrolls.
void frame_tests() {
    // A 640 window: 40 for the top line, 60 for the rest of the top, 150
    // for playback, so 390 between them.
    FrameNeeds n{.height = 640, .top_line = 40, .top = 60, .playback = 150};
    n.workspace = 300;
    n.plot = 180;
    FrameLayout f = frame_layout(n);
    require(!f.forced && f.explanation == 0 && f.workspace == 390 && f.plot == 270 &&
                f.content == 390 && !f.workspace_scrolls() && f.body == 600,
            "the plot takes the room the workspace leaves");
    // Speakers' list instead: as tall as its rows, less where it scrolls them.
    n.list = true;
    f = frame_layout(n);
    require(f.plot == 180 && f.content == 300 && f.workspace == 390, "a list and the room left");
    n.height = 540;
    f = frame_layout(n);
    require(f.plot == 170 && f.content == 290 && !f.workspace_scrolls(), "a list that scrolls");
    n.plot = 58; // One row.
    n.workspace = 178;
    f = frame_layout(n);
    require(f.plot == 58 && f.content == 178, "a short list under the least plot");
    n = {.height = 640, .top_line = 40, .top = 60, .workspace = 300, .plot = 180, .playback = 150};
    // A problem: its explanation gives up height first, down to what it
    // keeps, so the workspace shows whole with the plot at its own height;
    // the window and playback stay.
    n.explanation = 150;
    n.keep = 70;
    f = frame_layout(n);
    require(f.explanation == 90 && f.workspace == 300 && f.plot == 180 && f.content == 300 &&
                !f.workspace_scrolls() && f.body == 600,
            "a problem's explanation gives up height before the plot: " +
                std::to_string(f.explanation));
    // A longer one in a shorter window: the explanation down to what it
    // keeps, then the plot gives up height; nothing scrolls yet.
    n.height = 560; // 310 between the top and playback.
    n.explanation = 400;
    f = frame_layout(n);
    require(f.explanation == 70 && f.workspace == 240 && f.plot == 120 && f.content == 240 &&
                !f.workspace_scrolls(),
            "then the plot gives up height: " + std::to_string(f.plot));
    // What it keeps (the refusal, what plays and the fix) beats the
    // workspace's least, down to the shortest workspace.
    n.keep = 250;
    f = frame_layout(n);
    require(!f.forced && f.explanation == 250 && f.workspace == 60 && f.workspace_scrolls(),
            "the explanation keeps what plays and the fix");
    // A refusal whose reason is longer than the window has room for keeps
    // three lines in view, never forcing a window at its least height or
    // taller: the rest scrolls in the explanation, the workspace at its
    // shortest, playback where it was.
    n.keep = n.explanation = 900;
    n.least_keep = 50;
    f = frame_layout(n);
    require(!f.forced && f.explanation == 310 - shortest_workspace &&
                f.workspace == shortest_workspace && f.body == 520,
            "a long reason scrolls in the explanation: " + std::to_string(f.explanation));
    n.height = 40 + 60 + 150 + 50 + shortest_workspace - 1;
    f = frame_layout(n);
    require(f.forced, "below its three lines and the shortest workspace, the window is forced");
    n.least_keep = 0;
    n.height = 640;
    // Only the workspace's content changes (a disclosure opens, Speakers'
    // rows arrive): the explanation and the plot keep their heights, and
    // the workspace scrolls rather than move anything in view.
    {
        FrameNeeds h{.height = 640,
                     .top_line = 40,
                     .top = 60,
                     .explanation = 150,
                     .keep = 70,
                     .workspace = 300,
                     .plot = 180,
                     .playback = 150};
        const FrameLayout before = frame_layout(h); // Explanation 90, workspace 300.
        h.workspace = 380;                          // The plot's options opened under it.
        const FrameLayout shared = frame_layout(h);
        require(shared.explanation < before.explanation || shared.plot < before.plot,
                "without a hold, more content takes from the explanation or the plot");
        h.held = &before;
        const FrameLayout held = frame_layout(h);
        require(held.explanation == before.explanation && held.plot == before.plot &&
                    held.workspace == before.workspace && held.content == 380 &&
                    held.workspace_scrolls() && !held.forced,
                "held: the explanation " + std::to_string(held.explanation) + ", the plot " +
                    std::to_string(held.plot));
        h.workspace = 200; // A disclosure closed: room at the workspace's foot.
        const FrameLayout closed = frame_layout(h);
        require(closed.explanation == before.explanation && closed.plot == before.plot &&
                    closed.content == 200 && !closed.workspace_scrolls(),
                "held as the content shrinks");
        // Another View or Input, chosen above the plot: the plot fills the
        // room again, longer or shorter, and the explanation stays.
        h.refill = true;
        for (const double content : {200.0, 324.0}) {
            h.workspace = content;
            const FrameLayout refilled = frame_layout(h);
            require(refilled.explanation == before.explanation &&
                        refilled.content == refilled.workspace &&
                        refilled.plot == 180 + 300 - content,
                    "refilled: the plot " + std::to_string(refilled.plot));
        }
    }
    // Without a plot the workspace keeps its own height, at the top.
    n.explanation = n.keep = 0;
    n.plot = 0;
    n.workspace = 200;
    f = frame_layout(n);
    require(f.plot == 0 && f.workspace == 390 && f.content == 200 && !f.workspace_scrolls(),
            "a workspace without a plot keeps its height");
    n.workspace = 900; // Speakers' rows or Technical details, whole.
    f = frame_layout(n);
    require(f.content == 900 && f.workspace == 390 && f.workspace_scrolls(),
            "a long workspace scrolls as one");
    // Below the least: everything under the top line scrolls as one, the
    // workspace whole, playback after it.
    n.height = 280;
    n.workspace = 300;
    n.plot = 180;
    n.explanation = 150;
    n.keep = 70;
    f = frame_layout(n);
    require(f.forced && f.explanation == 150 && f.plot == least_plot && f.workspace == f.content &&
                f.content == 230 && f.body == 60 + 150 + 230 + 150,
            "a forced window scrolls under the top line");
    n.plot_least = least_difference_plot;
    f = frame_layout(n);
    require(f.plot == least_difference_plot && f.content == 280,
            "EDGE-4: with the difference between two filters under it, the plot keeps more");
    n.plot_least = least_plot;
    // PLUG-134, PLUG-136: a plot the workspace's edge would cut gives up more
    // height to stand whole in it; with too little room it starts under the edge.
    {
        FrameNeeds h{.height = 400,
                     .top_line = 40,
                     .top = 60,
                     .workspace = 300,
                     .plot = 180,
                     .above_plot = 40,
                     .plot_whole = 70,
                     .playback = 150}; // 150 between them.
        const auto within = [&](double plot, double before, double shown) {
            f = frame_layout(h);
            require(f.plot == plot && f.before_plot == before && f.workspace == shown &&
                        f.content == 120 + before + plot && !f.forced,
                    std::to_string(h.height) + ": the plot " + std::to_string(f.plot) + " after " +
                        std::to_string(f.before_plot) + " in " + std::to_string(f.workspace));
        };
        within(90, 0, 150); // Whole, clear of the cue at the edge.
        h.height = 420;
        within(110, 0, 170); // Just whole at its least.
        h.height = 380;
        within(70, 0, 130);
        const FrameLayout whole = f;
        h.height = 379;
        within(89, 89, 129); // Whole between the cues once scrolled to.
        const FrameLayout below = f;
        h.height = 340;
        within(70, 50, 90);
        require(f.fade == 10, "lower cues, with the plot between them: " + std::to_string(f.fade));
        h.height = 310;
        within(70, 20, 60); // Too low for the plot whole.
        require(f.fade == 1, "no more of the plot hidden: " + std::to_string(f.fade));
        h.height = 379;
        h.plot_least = 60; // No taller than it wants to be.
        within(70, 89, 129);
        h.plot_least = least_plot;
        h.height = 640; // Nothing to cut.
        within(270, 0, 390);
        // Neither place moves while only the workspace's content changes.
        for (const auto& [height, before] : {std::pair{380., whole}, std::pair{379., below}}) {
            h.height = height;
            h.workspace = 340;
            h.held = &before;
            const FrameLayout held = frame_layout(h);
            require(held.plot == before.plot && held.before_plot == before.before_plot &&
                        held.content == 160 + before.before_plot + before.plot,
                    "held: the plot " + std::to_string(held.plot) + " after " +
                        std::to_string(held.before_plot));
        }
        // PLUG-134: Show Difference with the layout held. Off where there is
        // room, nothing moves; on, a plot too low for it takes the room again,
        // here under the edge; and off again, it is back.
        const auto toggled = [&](const FrameLayout& before, bool difference, double height) {
            h.workspace = 300;
            h.height = height;
            h.held = &before;
            h.plot_least = difference ? 160 : least_plot;
            h.plot_whole = difference ? 135 : 70;
        };
        FrameLayout roomy;
        roomy.plot = 160;
        toggled(roomy, false, 510);
        within(160, 0, 260);
        roomy.plot = 140;
        toggled(roomy, true, 510); // Raised to what it is given at least.
        within(160, 0, 260);
        toggled(roomy, true, 460);
        within(150, 0, 210); // As far as the cue leaves.
        toggled(whole, true, 380);
        within(135, 90, 130);
        const FrameLayout under = f;
        toggled(under, false, 380);
        within(70, 0, 130);
        // Wherever the workspace is as high as the plot at its lowest, the
        // whole of it can be scrolled to, clear of the cues at both edges.
        h.held = nullptr;
        int scrolled_to = 0;
        for (const double after : {10., 80., 300.}) // Under the plot.
            for (const double whole_at : {70., 91., 135.})
                for (h.height = 300; h.height <= 640; ++h.height) {
                    h.workspace = 40 + 180 + after;
                    h.plot_least = std::max(least_plot, whole_at);
                    h.plot_whole = whole_at;
                    f = frame_layout(h);
                    if (f.forced || f.workspace < whole_at + 2)
                        continue;
                    const double top = f.before_plot + 40, end = f.content - f.workspace;
                    // At rest, or with its top at the upper cue's foot.
                    const auto clear = [&](double at) {
                        const double over = top - at, left = f.workspace - over - f.plot;
                        return over >= (at > 0 ? f.fade : 0) && left >= (at < end ? f.fade : 0);
                    };
                    const double to = std::clamp(top - f.fade, 0., std::max(end, 0.));
                    scrolled_to += !clear(0);
                    require(clear(0) || clear(to),
                            std::to_string(h.height) + ": the plot " + std::to_string(f.plot) +
                                " cannot be seen whole in " + std::to_string(f.workspace) +
                                ", cues " + std::to_string(f.fade));
                }
        require(scrolled_to > 100, "few plots to scroll to: " + std::to_string(scrolled_to));
        h.workspace = 300;
        h.plot_least = least_plot;
        h.plot_whole = 70;
        // Forced, the workspace is whole and the body scrolls: nothing cuts it.
        h.height = 280;
        f = frame_layout(h);
        require(f.forced && f.plot == least_plot && f.before_plot == 0, "forced");
    }
    // The least height leaves the workspace its least with a problem of a
    // two-line headline and three lines of explanation, and is never
    // forced: the top line 40, the bar 24, a box of 26 round headline
    // lines of 16, a description of 16, playback 150.
    const LeastParts parts{.top_line = 40,
                           .bar = 24,
                           .headline = 16,
                           .box = 26,
                           .three_lines = 51,
                           .description = 16,
                           .playback = 150};
    const double least_top = 16 + layout::under_description + 24 + layout::under_bar + 26 + 2 * 16 +
                             layout::under_problem + layout::problem_line + layout::above_workspace;
    const double least = least_height(parts);
    require(least == 40 + least_top + 51 + least_workspace + 150,
            "the least height: " + std::to_string(least));
    n.top = least_top;
    n.explanation = 900; // A long cause, which scrolls; three lines kept.
    n.keep = n.least_keep = 51;
    n.height = least;
    f = frame_layout(n);
    require(!f.forced && f.explanation == 51 && f.workspace == least_workspace,
            "the least height keeps three lines and the least workspace: " +
                std::to_string(f.explanation) + ", " + std::to_string(f.workspace));
    n.keep = 900; // A reason too long for any window: still not forced.
    f = frame_layout(n);
    require(!f.forced && f.explanation == 51 + least_workspace - shortest_workspace &&
                f.workspace == shortest_workspace,
            "a long reason at the least height: " + std::to_string(f.explanation));
    n.top = 60;
    n.explanation = 150;
    n.keep = 70;
    n.least_keep = 0;
    n.height = 40 + 60 + 70 + least_workspace + 150;
    f = frame_layout(n);
    require(!f.forced && f.explanation == 70 && f.workspace == least_workspace,
            "the least height is not forced");
    // No height yet: everything at its own.
    n.height = 0;
    f = frame_layout(n);
    require(f.explanation == 150 && f.workspace == 300 && f.plot == 180 && !f.forced,
            "no height given: the content's");

    // The explanation keeps what plays, why and the fix, and at least three
    // lines, never more than all of it; a reason too long keeps three.
    require(explanation_heights(0, 0, 51) == ExplanationHeights{}, "no explanation");
    require(explanation_heights(300, 120, 51) == ExplanationHeights{300, 120, 51},
            "through the fix");
    require(explanation_heights(300, 20, 51) == ExplanationHeights{300, 51, 51}, "three lines");
    require(explanation_heights(30, 20, 51) == ExplanationHeights{30, 30, 30},
            "no more than the whole");
    TopMessage message{.kind = TopKind::failure,
                       .headline = "Could not load “a.wav”.",
                       .plays = "Still playing “b.wav”.",
                       .reason = "It has 3 channels.",
                       .cause = "The track is stereo.",
                       .fix = "Choose a stereo filter.",
                       .note = "Copy Diagnostics for more."};
    const TopMessage kept = kept_message(message);
    require(kept.cause.empty() && kept.note.empty() && kept.plays == message.plays &&
                kept.reason == message.reason && kept.fix == message.fix &&
                kept.headline == message.headline,
            "the kept message: what plays, why and the fix");

    // The top line: Bypass always; the status gives way first, then
    // Choose Filter. Choose 120, status 90, Bypass 80.
    const double whole_line = 120 + layout::after_choose + 90 + layout::before_bypass + 80; // 314
    require(top_line_fit(whole_line, 120, 0, 90, 80) == TopLineFit{true, false, true},
            "all of it fits");
    require(top_line_fit(whole_line - 1, 120, 0, 90, 80) == TopLineFit{true, false, false},
            "the status gives way first");
    require(top_line_fit(120 + layout::before_bypass + 80, 120, 0, 90, 80) ==
                TopLineFit{true, false, false},
            "Choose Filter while it fits beside Bypass");
    require(top_line_fit(120 + layout::before_bypass + 79, 120, 0, 90, 80) ==
                TopLineFit{false, false, false},
            "then Choose Filter");
    require(top_line_fit(90 + layout::before_bypass + 80, 0, 0, 90, 80) ==
                TopLineFit{false, false, true},
            "no Choose Filter (a host without a loader): the status");
    require(top_line_fit(120 + layout::after_choose + 90, 120, 0, 90, 0) ==
                TopLineFit{true, false, true},
            "no Bypass parameter");
    // EDGE-19: Previous and Next (60) give way before the status, to leave the
    // filter's name some room; the rest then goes as without them.
    const double with_steps = whole_line + 60 + layout::least_name;
    require(top_line_fit(with_steps, 120, 60, 90, 80) == TopLineFit{true, true, true} &&
                top_line_fit(with_steps - 1, 120, 60, 90, 80) == TopLineFit{true, false, true} &&
                top_line_fit(whole_line, 120, 60, 90, 80) == TopLineFit{true, false, true} &&
                top_line_fit(whole_line - 1, 120, 60, 90, 80) == TopLineFit{true, false, false} &&
                top_line_fit(120 + layout::before_bypass + 79, 120, 60, 90, 80) ==
                    TopLineFit{false, false, false},
            "Previous and Next");

    // PLUG-116: the status's slot holds every ordinary word, so a change
    // of status changes neither the slot nor what of the line fits.
    const auto statuses = status_slot_words();
    require(std::ranges::all_of(host_status_names,
                                [&](const char* name) {
                                    return std::ranges::find(statuses, name) != statuses.end();
                                }) &&
                std::ranges::find(statuses, words::loaded) != statuses.end() &&
                std::ranges::find(statuses, words::status_unavailable) == statuses.end(),
            "the status slot's words: the Status names and Loaded, not the rare Status "
            "unavailable");
    require(std::ranges::find(statuses, std::string("Waiting for host")) != statuses.end(),
            "the longest Status name is in the slot");

    // PLUG-117: the four kinds of change, the largest one counting.
    const FrameKey key{.width = 560,
                       .height = 640,
                       .scale = 1,
                       .top = 120,
                       .message = 1,
                       .workspace = 0,
                       .filter = true,
                       .drawn = true,
                       .view = 0,
                       .input = 0};
    const auto changed = [&](auto edit) {
        FrameKey now = key;
        edit(now);
        return frame_change(key, now);
    };
    require(frame_change(std::nullopt, key) == FrameChange::resize, "the first layout");
    require(frame_change(key, key) == FrameChange::display, "a refresh with nothing else changed");
    require(changed([](FrameKey& k) { k.width = 700; }) == FrameChange::resize, "a wider window");
    require(changed([](FrameKey& k) { k.height = 500; }) == FrameChange::resize,
            "a shorter window");
    require(changed([](FrameKey& k) { k.scale = 2; }) == FrameChange::resize, "a new scale");
    require(changed([](FrameKey& k) { k.workspace = 2; }) == FrameChange::workspace,
            "another workspace");
    require(changed([](FrameKey& k) { k.message = 2; }) == FrameChange::content, "another problem");
    require(changed([](FrameKey& k) { k.top = 140; }) == FrameChange::content,
            "the rest of the top grew");
    require(changed([](FrameKey& k) { k.drawn = false; }) == FrameChange::content,
            "an analysis's first answer, or its going");
    // PLUG-119: Response's first row comes with the first filter, before
    // its answer: a plot kept from without one would make it scroll.
    require(changed([](FrameKey& k) { k.filter = false; }) == FrameChange::content,
            "the first filter, or its going");
    require(changed([](FrameKey& k) { k.view = 1; }) == FrameChange::choice, "another View");
    require(changed([](FrameKey& k) { k.input = 1; }) == FrameChange::choice, "another Input");
    require(changed([](FrameKey& k) { k.caption = 34; }) == FrameChange::choice,
            "words on what is heard came, for which the plot gives the room");

    // PLUG-119: the notice of late blocks: three within ten seconds, until
    // ten seconds pass without one, read twice a second.
    {
        LateBlocks late;
        HostMeters m;
        double now = 100;
        const auto read = [&](double at, std::uint64_t more) {
            now = at;
            m.processing.overruns += more;
            late.read(m, now);
            return late.noticed();
        };
        const auto quiet = [&](double until) {
            while (now + 0.5 < until)
                read(now + 0.5, 0);
        };
        require(!late_message(late, true), "nothing read");
        m.processing.overruns = 5000;
        require(!read(100, 0), "late blocks from before the window opened");
        // Three, each more than ten seconds after the last but one.
        require(!read(100.5, 1), "one");
        quiet(106);
        require(!read(106, 1), "two");
        quiet(111);
        require(!read(111, 1), "three over more than ten seconds");
        require(read(115.5, 1), "three within ten seconds");
        const auto larger = late_message(late, true), largest = late_message(late, false);
        require(larger && larger->kind == TopKind::notice && !larger->start &&
                    larger->action == WindowAction::none &&
                    larger->fix.find("larger Latency") != std::string::npos,
                "late blocks point to Latency");
        require(largest && largest->fix.find("Latency") == std::string::npos &&
                    !largest->fix.empty(),
                "late blocks at the largest Latency point elsewhere");
        require(read(116, 5000) && late_message(late, true) == larger,
                "more late blocks lay nothing out again");
        // It stays while a single one comes now and then, and goes ten
        // seconds after the last.
        quiet(125);
        require(late.noticed() && read(125, 1), "one more keeps it");
        quiet(134.9);
        require(late.noticed(), "not yet ten seconds without one");
        require(!read(135, 0) && !late_message(late, true), "ten seconds without one");
        require(!read(135.5, 2) && read(136, 1), "and three again");
        // Clear Peaks, a new filter or a start: the count begins again.
        m.processing.overruns = 0;
        require(!read(136.5, 0), "Clear Peaks");
        require(!read(137, 2), "two since");
        require(read(137.5, 6), "eight since");
        m.processing.overruns = 0;
        require(read(138, 3), "a count that began again counts from none");
        m.processing.overruns = 0;
        require(!read(138.5, 2), "and two of it are too few");
        // A window that was not looking does not know when they came.
        require(!read(160, 50), "late blocks while the window was closed");
        late.read(m, 160.5);
        require(!read(161, 2), "two after it");
        late.read(std::nullopt, 161.5);
        require(!late.noticed() && !read(162, 1), "no meters begin afresh");
        // Begun again between two readings, with as many late since: the two
        // are new, so one more makes three.
        m.processing.overruns = 2;
        m.processing.calls = 1000;
        late = {};
        require(!read(200, 0), "two from before");
        m.processing.calls = 20;
        require(!read(200.5, 0) && read(201, 1), "a start that reached the same count");
    }
    require(changed([](FrameKey& k) {
                k.width = 700;
                k.workspace = 1;
                k.message = 3;
            }) == FrameChange::resize,
            "a resize counts over everything else");
    require(changed([](FrameKey& k) {
                k.workspace = 1;
                k.message = 3;
                k.view = 2;
            }) == FrameChange::workspace,
            "a workspace counts over content and a choice");
    require(keeps_layout(FrameChange::display) && keeps_layout(FrameChange::choice) &&
                !keeps_layout(FrameChange::content) && !keeps_layout(FrameChange::workspace) &&
                !keeps_layout(FrameChange::resize),
            "only a display update or a choice keeps the layout");
    // PLUG-117's Done when: changes routed through frame_change() and
    // keeps_layout() into frame_layout(), as both windows route them, never
    // move playback from the bottom edge, nor the top line or the workspace
    // bar from the top (they sit above everything frame_layout() shares).
    {
        FrameNeeds needs{.height = 640,
                         .top_line = 40,
                         .top = 60,
                         .workspace = 300,
                         .plot = 180,
                         .playback = 150};
        FrameKey laid_for = key;
        laid_for.top = needs.top;
        FrameLayout laid = frame_layout(needs);
        const auto apply = [&](const char* what, auto edit) {
            FrameKey now = laid_for;
            edit(now, needs);
            const FrameChange change = frame_change(laid_for, now);
            needs.held = keeps_layout(change) ? &laid : nullptr;
            needs.refill = change == FrameChange::choice;
            const FrameLayout next = frame_layout(needs);
            const double above_playback =
                needs.top_line + needs.top + next.explanation + next.workspace;
            require(!next.forced && std::abs(above_playback + needs.playback - needs.height) < 0.5,
                    std::string(what) + ": playback moved, " + std::to_string(above_playback));
            // A display update or a choice moves nothing in view either:
            // the explanation, and but for a choice the plot, keep their
            // heights.
            require(!keeps_layout(change) ||
                        (next.explanation == laid.explanation &&
                         (change == FrameChange::choice || next.plot == laid.plot)),
                    std::string(what) + ": the layout was not kept");
            laid = next;
            laid_for = now;
            needs.held = nullptr;
        };
        apply("a filter loaded", [](FrameKey&, FrameNeeds&) {});
        apply("another status", [](FrameKey&, FrameNeeds&) {});
        apply("meters", [](FrameKey&, FrameNeeds&) {});
        apply("an analysis's first answer", [](FrameKey& k, FrameNeeds&) { k.drawn = !k.drawn; });
        apply("a disclosure opened", [](FrameKey&, FrameNeeds& w) { w.workspace = 380; });
        apply("another View", [](FrameKey& k, FrameNeeds& w) {
            k.view = 1;
            w.workspace = 260;
        });
        apply("a problem", [](FrameKey& k, FrameNeeds& w) {
            k.message = 9;
            w.top = 110;
            k.top = w.top;
            w.explanation = 150;
            w.keep = 70;
        });
        apply("another workspace", [](FrameKey& k, FrameNeeds& w) {
            k.workspace = 2;
            w.workspace = 500;
            w.plot = 0;
        });
        apply("the problem gone", [](FrameKey& k, FrameNeeds& w) {
            k.message = 10;
            w.top = 60;
            k.top = w.top;
            w.explanation = w.keep = 0;
        });
    }

    // The notes' slots hold every text they can show.
    const auto gains = gain_note_texts();
    require(gains.size() == 17 && std::ranges::any_of(gains,
                                                      [](const std::string& t) {
                                                          return t.find("Plays far quieter") == 0 &&
                                                                 t.find("199.9 dB.") !=
                                                                     std::string::npos;
                                                      }),
            "the Gain note's texts");
    require(std::ranges::any_of(gains,
                                [](const std::string& t) {
                                    return t.starts_with("Match loudness stays on") &&
                                           t.find("−100 dB") != std::string::npos;
                                }),
            "room for the note when Match loudness stays on");
    // PLUG-119: none of the window's own is longer than the gain note's
    // longest, "No filtered sound…". On the Mac one more line under Gain, for
    // a text of 84 characters, left the plot under its least height at 560 by 640.
    for (const auto& t : gains)
        require(std::ranges::count_if(t, [](char c) { return (c & 0xc0) != 0x80; }) <= 81,
                "a note under Gain is too long: " + t);
    const auto mixes = mix_note_texts();
    require(mixes.size() == 7 && mixes[5] == mix_note(convolver::HostDrySignal::chosen) &&
                mixes.back() == convolver::no_filter_note() &&
                std::ranges::count_if(mixes,
                                      [](const std::string& t) {
                                          return t.find("so there is no dry signal") !=
                                                 std::string::npos;
                                      }) == 6,
            "the Mix note's texts");
    const auto latencies = latency_note_texts();
    require(latencies.size() == 15 &&
                std::ranges::any_of(latencies,
                                    [](const std::string& t) {
                                        return t == "Adds 512.0 ms; pending: the previous latency "
                                                    "still plays";
                                    }) &&
                std::ranges::any_of(latencies,
                                    [](const std::string& t) {
                                        return t == "No added delay; applies when the host next "
                                                    "starts the plug-in";
                                    }),
            "the Latency note's texts");

    // The opening size: the user's last, or 560 by 640, within the screen.
    // AU-28: GarageBand's plug-ins run in AUHostingService (its log names
    // AUHostingServiceXPC_arrow), whose windows keep their opening size.
    require(host_keeps_window_size("AUHostingServiceXPC_arrow") &&
                host_keeps_window_size("AUHostingService") && !host_keeps_window_size("REAPER") &&
                !host_keeps_window_size("auval") && !host_keeps_window_size(""),
            "the hosts that keep the window's size");
    require(opening_size({}, {}, 500) == FrameSize{layout::width, opening_height},
            "the first window");
    require(opening_size({900, 800}, {}, 500) == FrameSize{900, 800}, "the user's size");
    require(opening_size({2400, 1300}, {1440, 860}, 500) ==
                FrameSize{1440 - host_frame.width, 860 - host_frame.height},
            "within the screen, with room for the host's frame (PLUG-120)");
    require(opening_size({1440, 860}, {1440, 900}, 500) == FrameSize{1440 - host_frame.width, 804},
            "a remembered size as large as the screen leaves the host's frame on it");
    require(opening_size({400, 300}, {1440, 860}, 500) == FrameSize{layout::width, 500},
            "no smaller than the least");
    require(opening_size({}, {1000, 400}, 500).height == 500,
            "the least beats a screen too short for it");
}

// PLUG-52, PLUG-76: the note beside Choose Filter saying a changed file reloads.
void watch_note_tests() {
    require(watch_note((fs::path("filters") / "room.cfg").string(), {}, true) ==
                "Reloads when room.cfg changes.",
            "watch note");
    const auto long_file =
        (fs::path("filters") / "very-long-room-correction-filter-name-48000.cfg").string();
    require(watch_note(long_file, {}, true) ==
                "Reloads when very-long-room-correction-filter-name-48000.cfg changes.",
            "long watch note");
    require(watch_note("/filters/room.cfg", {}, false).empty() && watch_note("", {}, true).empty(),
            "no watch note");
    // EDGE-19: a pair and a folder have files of their own; a file's folder
    // can be spelled in another way there (a short name on Windows, a link).
    require(watch_note("/short~1/room.wav", {"/short folder/room.wav"}, true) ==
                    "Reloads when room.wav changes." &&
                watch_note("/irs/Hall L.wav + Hall R.wav", {"/irs/Hall L.wav", "/irs/Hall R.wav"},
                           true) == "Reloads when its files change." &&
                watch_note("/irs/Hall", {"/irs/Hall/44k.wav", "/irs/Hall/48k.wav"}, true) ==
                    "Reloads when its files change.",
            "watch note of a file, a pair and a folder");

    // PLUG-137: in a line too short for it only the name gives way, a letter
    // here being a column.
    const auto within = [](std::size_t columns) {
        return [columns](const std::string& text) {
            const auto letters = std::ranges::count_if(
                text, [](char c) { return (static_cast<unsigned char>(c) & 0xC0U) != 0x80U; });
            return static_cast<std::size_t>(letters) <= columns;
        };
    };
    const auto fitted = [&](const StepNote& note, std::size_t columns, const std::string& wanted) {
        const auto got = fitted_note(note, within(columns));
        require(got == wanted, std::to_string(columns) + " columns: '" + got + "'");
    };
    const auto note = watched_note(long_file, {}, true);
    const std::string whole =
        "Reloads when very-long-room-correction-filter-name-48000.cfg changes.";
    require(note.text == whole && note.help == whole, note.text);
    fitted(note, whole.size(), whole);
    fitted(note, 42, "Reloads when very-long-\u202648000.cfg changes.");
    fitted(note, 41, "Reloads when very-long\u202648000.cfg changes.");
    fitted(note, 31, "Reloads when very\u2026.cfg changes.");
    fitted(note, 30, "Reloads when changed.");
    fitted(watched_note("/filters/room.cfg", {}, true), 25, "Reloads when changed.");
    // Between letters: a composed one, and one with its accent apart.
    fitted(
        watched_note("/\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9\u00e9.cfg", {}, true),
        31, "Reloads when \u00e9\u00e9\u00e9\u00e9\u2026.cfg changes.");
    fitted(watched_note("/aaaaaaaae\u0301e\u0301e\u0301e\u0301", {}, true), 35,
           "Reloads when aaaa\u2026e\u0301e\u0301e\u0301e\u0301 changes.");
    fitted(watched_note("/aaaa\u304b\u3099\u304b\u3099\u304b\u3099\u304b\u3099.wav", {}, true), 31,
           "Reloads when aaaa\u2026.wav changes.");
    fitted(watched_note("/aaaaaa\u304b\u3099\u304b\u3099\u304b\u3099\u304b\u3099", {}, true), 35,
           "Reloads when aaaa\u2026\u304b\u3099\u304b\u3099\u304b\u3099\u304b\u3099 changes.");
    // One without a name to cut stays whole for the window to end.
    fitted(watched_note("/irs/Hall", {"/irs/Hall/44k.wav"}, true), 5,
           "Reloads when its files change.");
    // Room for it: all, or up to half the line beside a long description.
    require(note_width(500, 200, 150) == 150 && note_width(500, 300, 220) == 220 &&
                note_width(500, 400, 300) == 250 && note_width(500, 200, 300) == 290,
            "the note's width");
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
                std::string(bypass_help).find("protects a speaker driver") != std::string::npos &&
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
    require(gain_display(0, GainMode::estimate) == GainDisplay::manual &&
                gain_display(NAN, GainMode::set) == GainDisplay::manual &&
                gain_display(1, GainMode::set) == GainDisplay::pending &&
                gain_display(2, GainMode::estimate) == GainDisplay::pending &&
                gain_display(1, GainMode::no_clipping) == GainDisplay::pending &&
                gain_display(1, GainMode::estimate) == GainDisplay::automatic &&
                gain_display(2, GainMode::no_clipping) == GainDisplay::automatic,
            "Gain must wait for a report from the selected automatic mode");
}

// PLUG-119: Manual chosen in the window.
void manual_gain_tests() {
    using convolver::manual_gain;
    using convolver::ManualGainNote;
    constexpr auto estimate = GainMode::estimate, safe = GainMode::no_clipping;
    const auto kept = [](const convolver::ManualGain& m) {
        return !m.refused && !m.gain_db && m.note.empty();
    };
    require(kept(manual_gain(GainMode::set, -6.0, -3)) && kept(manual_gain(safe, std::nullopt, -3)),
            "nothing to take over");
    const auto taken = manual_gain(safe, -35.71234567890123, -6);
    require(taken.gain_db && *taken.gain_db <= -35.71234567890123 && *taken.gain_db > -35.712355 &&
                taken.note == "Taken from Clip-safe. Your earlier Manual gain was \u22126.0 dB.",
            "the exact gain, never above it: " + taken.note);
    require(static_cast<double>(static_cast<float>(*taken.gain_db)) == *taken.gain_db,
            "a gain a host's float keeps");
    require(manual_gain(estimate, 3.25, 0).note == "Taken from Auto." &&
                manual_gain(estimate, 3.25, .04).note == "Taken from Auto." &&
                manual_gain(estimate, 3.25, 2).note ==
                    "Taken from Auto. Your earlier Manual gain was 2.0 dB.",
            "the earlier gain only if it was set");
    const auto high = manual_gain(estimate, 27.31, -6);
    require(!high.refused && high.gain_db == 24.0 &&
                high.note == "Stopped at 24 dB, below Auto's 27.3 dB. Earlier Manual gain: "
                             "\u22126.0 dB.",
            "above Gain's range: " + high.note);
    require(manual_gain(safe, 24.0, 0).gain_db == 24.0 &&
                manual_gain(safe, 24.0, 0).note == "Taken from Clip-safe." &&
                manual_gain(safe, 24.01, 0).note == "Stopped at 24 dB, below Clip-safe's 24.01 dB.",
            "the top of Gain's range");
    const auto low = manual_gain(safe, -106.0, -6);
    require(low.refused && !low.gain_db &&
                low.note == "Still Clip-safe: Manual cannot go as low as \u2212106.0 dB.",
            "below Gain's range: " + low.note);
    require(manual_gain(safe, -100.0, 0).gain_db == -100.0 &&
                manual_gain(safe, -100.001, 0).refused &&
                manual_gain(safe, -100.001, 0).note ==
                    "Still Clip-safe: Manual cannot go as low as \u2212100.001 dB.",
            "the bottom of Gain's range");

    // The note lasts until Gain, the mode or the filter changes.
    ManualGainNote note;
    const auto choose = [&](std::optional<double> played) {
        note = {};
        note.read(7, safe, played, 2, -6, false);
        return note.choose();
    };
    require(choose(-35.5).gain_db == -35.5 && !note.text().empty(), "Manual taken");
    note.read(7, GainMode::set, std::nullopt, 0, -35.4999, false);
    require(!note.text().empty(), "the same Gain, as a host hands it back");
    note.read(7, GainMode::set, std::nullopt, 0, -35.4, false);
    require(note.text().empty(), "Gain changed");
    choose(-35.5);
    note.read(8, GainMode::set, std::nullopt, 0, -35.5, false);
    require(note.text().empty(), "the filter changed");
    choose(-35.5);
    note.read(7, safe, -35.5, 2, -35.5, false);
    require(note.text().empty(), "the mode changed");
    require(choose(-106).refused, "Manual refused");
    note.read(7, safe, -106.0, 2, -6, false);
    require(note.text().find("Still Clip-safe") == 0, "the refusal's note stays with the mode");
    note.read(7, estimate, -30.0, 1, -6, false);
    require(note.text().empty(), "the refusal's note goes with the mode");
    // A report that still gives another mode's figure is not the gain that
    // plays.
    note.read(7, safe, -35.5, 1, -6, false);
    require(kept(note.choose()) && note.text().empty(), "a figure not of the mode shown");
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
                reload_title(watch.path()) == "Reload" &&
                watch_note(watch.path(), watch.files(), true).empty(),
            "a bundled example is not watched: " + watch.path());
    watch.follow(echo.string(), {echo.string()}, 0, {}, dir / "other");
    require(watch.path() == echo.string(), "an echo.txt outside the examples folder");
}

// PLUG-106: one worker checks each filter chosen in turn, unless it is in a
// filesystem call, which may never return: a new one then takes over.
void watch_worker_tests(const fs::path& dir) {
    const auto start = fs::file_time_type::clock::now() - std::chrono::hours(1);
    const std::vector<std::string> names{(dir / "one.cfg").string(), (dir / "two.cfg").string()};
    for (const auto& name : names)
        touch(name, "a", start);
    FileWatch watch;
    std::uint64_t request = 0;
    const auto choose = [&](const std::string& name) { watch.follow(name, {name}, ++request); };
    const auto wait_until_idle = [&] {
        for (int i = 0; i < 2000 && !watch.settled(); ++i)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        require(watch.settled(), "a chosen filter's baseline timed out");
    };
    const auto changed = [&] {
        for (int i = 0; i < 2000; ++i) {
            if (const auto due = watch.due())
                return *due;
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        throw std::runtime_error("a chosen filter's check timed out");
    };
    auto expected = FileWatch::workers_started() + 1;
    for (int i = 0; i < 20; ++i) {
        const auto& name = names[static_cast<std::size_t>(i) % 2];
        choose(name);
        wait_until_idle();
        touch(name, "edited", start + std::chrono::minutes(i + 1));
        require(!changed() && changed() && !changed(), "an edit of the filter chosen last");
    }
    require(FileWatch::workers_started() == expected, "an idle worker was not used again");

    // A list long enough that its scan is still running a little later
    // stands in for a call that never returns. ROBUST-22: more busy workers
    // than may be left waiting at once give way in turn, and checks still
    // work once they have ended.
    constexpr std::uint64_t replaced = 12; // max_abandoned_scans is 8.
    const std::vector<std::string> many(50000, names[0]);
    for (int i = 0; i < 400 && FileWatch::workers_started() < expected + replaced; ++i) {
        watch.follow(names[0], many, ++request);
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        choose(names[1]);
    }
    require(FileWatch::workers_started() >= expected + replaced, "a busy worker was waited for");
    wait_until_idle();
    touch(names[1], "after a busy worker", start + std::chrono::minutes(30));
    require(!changed() && changed() && !changed(), "the worker that took over");

    expected = FileWatch::workers_started();
    watch.enable(false); // A closed window keeps no worker.
    watch.enable(true);
    wait_until_idle();
    require(FileWatch::workers_started() == ++expected, "a worker kept while checks were off");
}

// PLUG-10: the Output section from the meters, and a host that stops
// calling the plug-in shown as no audio now.
void meter_tests() {
    OutputMeterReader reader;
    const auto none = reader.read(std::nullopt);
    require(!none.available && none.rows.empty() &&
                none.summary == "Measured once the host starts the plug-in." &&
                none.help.find(words::clear_peaks) != std::string::npos,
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
                clip_advice().find("Clip-safe") != std::string::npos &&
                clip_advice().find("lower the level coming into the plug-in") != std::string::npos,
            "summary: " + playing.summary);
    // The level bars are checked with Speakers' rows (outputs_view_tests.cpp).
    const auto row = [&](std::size_t i, const char* name, const char* level, bool active) {
        const auto& r = playing.rows[i];
        return r.name == name && r.level == level && r.active == active;
    };
    require(
        playing.rows.size() == 4 && row(0, "Out 1", "−12.0 dBFS now, peak −6.0 dBFS", true) &&
            row(1, "Out 2", "−20.0 dBFS now, peak +3.5 dBFS, 14 samples over full scale", true) &&
            // −100 dBFS is below meter_active_db.
            row(2, "Out 3", "no audio now, peak −40.0 dBFS", false) &&
            row(3, "Out 4", "no audio yet", false),
        "rows: " + playing.rows[0].level + " | " + playing.rows[1].level + " | " +
            playing.rows[2].level + " | " + playing.rows[3].level);
    // The same frames at a read soon after (between two of the host's
    // blocks, or at once after a load): still playing.
    auto now = OutputMeterReader::Clock::now();
    m.frames += 4800;
    require(reader.read(m, now).rows[0].active, "a host that plays");
    require(reader.read(m, now + std::chrono::milliseconds(meter_stop_ms - 1)).rows[0].active,
            "a refresh between two blocks shown as stopped");
    // The same frames for meter_stop_ms: the host stopped calling.
    const auto stopped = reader.read(m, now + std::chrono::milliseconds(meter_stop_ms));
    require(!stopped.rows[0].active && stopped.rows[0].bar == 0 && stopped.rows[0].bar_peak > 0 &&
                stopped.rows[0].level == "no audio now, peak −6.0 dBFS",
            "a stopped host: " + stopped.rows[0].level);
    m.frames += 4800;
    now += std::chrono::seconds(5);
    require(reader.read(m, now).rows[0].active, "a host that plays again");
    // After Clear Peaks: nothing over, nothing yet.
    m.outputs = {{}, {.peak = 0, .level = .5f, .overs = 0}};
    m.frames = 0;
    const auto reset = reader.read(m, now);
    require(!reset.over && reset.summary == "No audio in 0.0 s; no samples over full scale" &&
                reset.rows[1] == OutputMeterRow{"Out 2", "no audio yet", false},
            "after a reset: " + reset.summary);
    // EDGE-20: the input's peak, a problem only once a sample is over full scale.
    m.inputs = {{.peak = 1, .full = 3}, {}};
    auto in = reader.read(m, now);
    require(in.input == convolver::input_words(m) && in.input_help == input_help() &&
                !in.input_over && in.input.find("may already be clipped") != std::string::npos,
            "an input at full scale: " + in.input);
    m.inputs[1].peak = 1.25f;
    in = reader.read(m, now);
    require(in.input_over && !in.over, "an input over full scale: " + in.input);
    m.hidden = true;
    m.outputs.clear();
    m.inputs.clear();
    in = reader.read(m, now);
    require(in.input.empty() && !in.input_over, "nothing of it in a blind comparison: " + in.input);
    // The help never claims to be the theoretical figure.
    require(reset.help.find("theoretical peak") != std::string::npos, "help: " + reset.help);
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
    // Clear Peaks (fewer calls): at once.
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

// PLUG-102: the problems area and the description from the report alone
// (a meter refresh cannot change them), and Speakers from the report's
// outputs and the meters.
void top_tests() {
    const auto refused_report = sample_report();
    const auto refused = top_message(window_content(&refused_report, true, Examples::listed));
    require(refused &&
                *refused == TopMessage{TopKind::failure, "Could not load “room-48k.wav”.",
                                       "The earlier filter still plays.", "The file was refused.",
                                       "Its sample rate is 48000 Hz.",
                                       "Choose a filter made for 44100 Hz.", "A note.",
                                       WindowAction::choose_filter},
            "a refusal: what was refused, what plays, why, the cause and the fix, apart");
    require(filter_description(window_content(&refused_report, true, Examples::listed)) ==
                "2 in → 2 out · 44100 Hz · 1.37 s long",
            "the filter described");

    // DIAG-44: what still plays, from the report's own field.
    auto kept = sample_report();
    kept.filter_refused = "Could not load “room-96k.cfg”.";
    kept.filter_playing = "Still playing “room-48k.cfg”\nFrom “rooms.txt”.";
    const auto still = top_message(window_content(&kept, false, Examples::listed));
    require(still && still->headline == kept.filter_refused &&
                still->plays == kept.filter_playing && still->action == WindowAction::none,
            "what still plays; no Choose File where the window cannot load");

    HostReport active;
    active.status.status = HostStatus::active;
    active.filter_rate = "48000 Hz";
    active.filter_channels = "2 in → 6 out";
    active.filter_length = "0.68 s";
    active.filter_speakers = "Front left, front right";
    require(!top_message(window_content(&active, true, Examples::listed)), "nothing to say");
    require(filter_description(window_content(&active, true, Examples::listed)) ==
                "2 in → 6 out · 48000 Hz · 0.68 s long · Front left, front right",
            "the speakers come last");
    active.problem = "The four-channel file plays as true stereo.";
    const auto noted = top_message(window_content(&active, true, Examples::listed));
    require(noted && noted->kind == TopKind::warning && noted->headline == active.problem &&
                noted->reason.empty(),
            "a notice about a filter that plays is a warning");
    // The box follows the Status's tone: orange beside an orange Status.
    for (const auto status : {HostStatus::mismatch, HostStatus::fault, HostStatus::silent}) {
        active.status.status = status;
        const auto c = window_content(&active, true, Examples::listed);
        require(c.tone == StatusTone::warning && top_message(c)->kind == TopKind::warning,
                "Audio fault, Mismatch and Silent are warnings, as their Status");
    }
    active.status.status = HostStatus::mismatch;
    require(filter_description(window_content(&active, true, Examples::listed))
                .starts_with("Filter: 2 in → 6 out · 48000 Hz"),
            "the retained filter rate must not look like the host rate");
    active.status.status = HostStatus::load_failed;
    require(top_message(window_content(&active, true, Examples::listed))->kind == TopKind::failure,
            "Load failed is a failure");

    HostReport empty;
    empty.status.status = HostStatus::no_filter;
    empty.plays = "Audio passes unchanged.";
    empty.fix = "Choose a filter.";
    empty.action = "choose filter";
    const auto start = top_message(window_content(&empty, true, Examples::listed));
    require(start && start->kind == TopKind::notice && start->headline == words::choose_to_start &&
                start->start && start->plays.starts_with("Until then audio passes unchanged. ") &&
                filter_description(window_content(&empty, true, Examples::listed)).empty(),
            "no filter: a notice in the problems area's place, not a problem: " +
                (start ? start->headline : std::string("none")));

    const auto none = top_message(window_content(nullptr, true, Examples::listed));
    require(none && none->kind == TopKind::failure &&
                none->headline == "Could not read the plug-in's current status.",
            "no report is a failure");

    require(workspaces.front() == Workspace::response && workspaces[1] == Workspace::speakers &&
                std::string(workspace_name(Workspace::response, true)) == "Response" &&
                std::string(workspace_name(Workspace::details, true)) == "Details",
            "the bar: Response, Speakers, then Details (decision 24)");
    require(workspaces.size() == 4 && workspaces[2] == Workspace::reverb &&
                workspaces.back() == Workspace::details &&
                std::string(workspace_name(Workspace::reverb, true)) == "Reverb",
            "Reverb before Details (EDGE-14)");
    // Outputs while no output names a speaker (jrp's review of #675).
    require(std::string(workspace_name(Workspace::speakers, false)) == "Outputs" &&
                std::string(workspace_name(Workspace::speakers, true)) == "Speakers",
            "Speakers or Outputs");
    // The line under the rows is short; the whole advice is its tooltip.
    require(meter_note().size() < 100 && clip_note().size() < 100 &&
                clip_note().find("Clip-safe") != std::string::npos &&
                meter_help().size() > meter_note().size() &&
                clip_advice().size() > clip_note().size(),
            "the notes under Speakers: " + meter_note() + " | " + clip_note());
}

// PLUG-105: what both windows decide as a report changes.
void refresh_tests() {
    TopMessage refused;
    refused.kind = TopKind::failure;
    refused.headline = "Could not load “a.wav”.";
    refused.action = WindowAction::choose_filter;
    TopMessage notice;
    notice.headline = "Choose a filter.";
    auto warning = refused;
    warning.kind = TopKind::warning;
    auto again = refused;
    again.cause = "Another cause.";
    auto other_file = refused;
    other_file.headline = "Could not load “b.wav”.";
    require(!message_announced(std::nullopt, refused, true), "a window opening: not said");
    require(message_announced(std::nullopt, refused, false) &&
                message_announced(notice, refused, false) &&
                message_announced(refused, warning, false) &&
                message_announced(refused, other_file, false),
            "a new problem, or a new kind or headline, is said");
    require(!message_announced(refused, again, false) && !message_announced(refused, notice, false),
            "the same problem again, or a notice, is not said");
    require(std::string(kind_word(TopKind::failure)) == "Problem" &&
                std::string(kind_word(TopKind::warning)) == "Warning" &&
                std::string(kind_word(TopKind::notice)) == "Notice",
            "the problems area's kind in words");
    require(std::string(fix_title(WindowAction::choose_filter)) == words::choose_file &&
                std::string(fix_title(WindowAction::copy_diagnostics)) == words::copy_diagnostics &&
                std::string(fix_title(WindowAction::none)).empty(),
            "the fix's button, in the menu's words");
    require(chosen_workspace() == workspaces.front(), "windows open on the bar's first workspace");
    chosen_workspace() = Workspace::details;
    require(chosen_workspace() == Workspace::details, "the next window opens on the last chosen");
    chosen_workspace() = workspaces.front();
}

// EDGE-2: Speakers beside Response, where the user asks for it and both fit.
void beside_tests() {
    for (const auto chosen : workspaces)
        for (const auto& [wanted, fits] :
             {std::pair{false, false}, std::pair{false, true}, std::pair{true, false}}) {
            const auto s = shown_workspaces(chosen, wanted, fits);
            require(
                s.workspace == chosen && !s.beside && s.speakers_offered && s.shows(chosen) &&
                    std::ranges::count_if(workspaces, [&](Workspace w) { return s.shows(w); }) == 1,
                "one workspace, the one chosen");
        }
    for (const auto chosen : {Workspace::response, Workspace::speakers}) {
        const auto s = shown_workspaces(chosen, true, true);
        require(s.workspace == Workspace::response && s.beside && !s.speakers_offered &&
                    s.shows(Workspace::response) && s.shows(Workspace::speakers) &&
                    !s.shows(Workspace::details),
                "both, whichever was chosen");
    }
    for (const auto chosen : {Workspace::reverb, Workspace::details}) {
        const auto s = shown_workspaces(chosen, true, true);
        require(s.workspace == chosen && !s.beside && !s.speakers_offered &&
                    !s.shows(Workspace::speakers) && !s.shows(Workspace::response),
                "Reverb or Details alone, the bar as it was");
    }

    // Response keeps at least the width the narrowest window gives it.
    require(!speakers_fit_beside(layout::inner + layout::column_gap + 399.5, 400) &&
                speakers_fit_beside(layout::inner + layout::column_gap + 400, 400) &&
                !speakers_fit_beside(4000, 0),
            "where both fit");
    require(column_list_height(500, 260, 200) == 200 && column_list_height(400, 260, 200) == 140 &&
                column_list_height(200, 260, 200) == std::min(least_plot, 200.) &&
                column_list_height(200, 260, 60) == 60 && column_list_height(0, 260, 0) == 0,
            "the list beside the plot");
    require(beside_title(true) == "Speakers beside Response" &&
                beside_title(false) == "Outputs beside Response",
            "the box's words");

    FrameKey now{.width = 1200, .height = 700};
    const std::optional<FrameKey> laid = now;
    now.beside = true;
    require(frame_change(laid, now) == FrameChange::workspace, "another set of workspaces");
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
        size_tests();
        frame_tests();
        beside_tests();
        watch_note_tests();
        shared_text_tests();
        choose_tests();
        manual_gain_tests();
        convolver::test::in_comma_locale("Manual gain", manual_gain_tests);
        setting_edit_tests();
        recent_tests(dir);
        watch_tests(dir);
        watch_worker_tests(dir);
        top_tests();
        refresh_tests();
        std::cout << "window model checks passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        status = 1;
    }
    std::error_code ec;
    fs::remove_all(dir, ec);
    return status;
}
