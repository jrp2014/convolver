// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-90 and ROBUST-19: the instance core shared by VST3 and the Audio Unit
// (HostInstance) and its log lines (HostLines), driven directly in the
// orders the formats call them. The formats' own suites (vst3.adapter,
// au.adapter and the lifecycle runners) replay the same steps
// through each SDK; these cases pin what the core promises on its own: which
// lines are logged, that a line that cannot be built never throws, and what
// each step leaves playing.
#include "allocation_countdown.hpp"
#include "cases.hpp"
#include "gain_rules.hpp"
#include "host_instance.hpp"
#include "host_report.hpp"
#include "require.hpp"
#include "temp_path.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <new>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

using convolver::test::allocations_left;
void* operator new(std::size_t n) {
    convolver::test::count_allocation();
    if (auto p = std::malloc(n ? n : 1))
        return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept {
    std::free(p);
}
#include "replaced_allocation.hpp"

using namespace convolver;
using ::convolver::test::require;

namespace {
const HostLayout mono_host{48000, 1, 1};

Configuration mono(float gain = 1) {
    return {48000, 1, 1, 0, {}, {}, {{{gain, .25f}, {{0, 1}}, {{0, 1}}}}};
}

std::vector<std::string> texts(const std::vector<HostLines::Line>& lines) {
    std::vector<std::string> out;
    for (const auto& [text, problem] : lines)
        out.push_back(text);
    return out;
}

bool has(const std::vector<HostLines::Line>& lines, const std::string& part) {
    for (const auto& [text, problem] : lines)
        if (text.find(part) != std::string::npos)
            return true;
    return false;
}

// Which lines are queued: a repeat of the last line is left out, a problem
// also under another request number (AU-6: GarageBand restoring one preset
// five times), news (faults, skipped calls) each time and one line for each
// of its lines.
void lines_kept_and_left_out() {
    HostLines lines;
    lines.add("Request 1: loaded a.wav.", false);
    lines.add("Request 1: loaded a.wav.", false);
    lines.add("Request 2: loaded a.wav.", false); // A note: the number is news.
    lines.add("Request 3: refused b.wav.");
    lines.add("Request 4: refused b.wav."); // The same problem again.
    lines.add(std::string());               // Empty: nothing.
    const auto first = texts(lines.take());
    require(first == std::vector<std::string>{"Request 1: loaded a.wav.",
                                              "Request 2: loaded a.wav.",
                                              "Request 3: refused b.wav."},
            "repeats and empty lines were not left out as they should be");
    lines.add_each("While audio played: one fault.");
    lines.add_each("While audio played: one fault.");
    lines.add_each("first\n\nsecond\n");
    lines.add("second");                    // Repeats the last line news left.
    lines.add("Request 4: refused b.wav."); // No longer the last line.
    const auto second = texts(lines.take());
    require(second == std::vector<std::string>{"While audio played: one fault.",
                                               "While audio played: one fault.", "first", "second",
                                               "Request 4: refused b.wav."},
            "news was not logged each time and line by line, or a repeat that was not the last "
            "line was left out");
    require(lines.empty() && lines.take().empty(), "take() left lines queued");
    // PERF-16: a kept problem repeated with another preparation time is
    // still a repeat; a different problem with the same time is not.
    lines.add("Request 5: kept c.wav. Preparing it took 1.0 ms (checks 1.0 ms, gain figures "
              "0.0 ms).");
    lines.add("Request 6: kept c.wav. Preparing it took 2.5 ms (checks 2.5 ms, gain figures "
              "0.0 ms).");
    lines.add("Request 7: kept d.wav. Preparing it took 2.5 ms (checks 2.5 ms, gain figures "
              "0.0 ms).");
    const auto third = texts(lines.take());
    require(third.size() == 2 && third[1].starts_with("Request 7: kept d.wav."),
            "a problem repeated with another preparation time was logged again, or another "
            "was left out");
}

// ROBUST-19: a line that cannot be built, because memory ran out or its
// builder threw, is dropped, and logging never throws (the calls are
// noexcept, so a throw would end the test). A callable is called only here.
void unbuildable_lines_dropped() {
    HostLines lines;
    bool called = false;
    lines.add([&] {
        called = true;
        return std::string("built here");
    });
    require(called, "a callable line was not built");
    lines.add([]() -> std::string { throw std::runtime_error("no line"); });
    allocations_left = 0;
    lines.add([] { return std::string(200, 'x'); });
    lines.add_each([] { return std::string(200, 'y'); });
    allocations_left = 1; // The string, and not the queue's room for it.
    lines.add([] { return std::string(300, 'z'); });
    allocations_left = -1;
    const auto queued = texts(lines.take());
    require(queued == std::vector<std::string>{"built here"},
            "a line that could not be built or queued was not dropped");
    lines.add("afterwards");
    require(texts(lines.take()) == std::vector<std::string>{"afterwards"},
            "logging stopped after lines were dropped");
    require(detail::log_text([]() -> std::string { throw std::bad_alloc(); }).empty(),
            "log_text() did not give an empty line for one that could not be built");
}

// write() writes every queued line to the Convolver log in order, under the
// instance's tag, and leaves none queued (CI-87's ordering is vst3.adapter's
// log_written_on_return, through a processor's two threads).
void written_in_order() {
    const auto folder = test::create_temp_folder("convolver-host-instance");
    const auto file = folder / "convolver.log";
#ifdef _WIN32
    _wputenv_s(L"CONVOLVER_LOG", file.wstring().c_str());
#else
    setenv("CONVOLVER_LOG", file.c_str(), 1);
#endif
    HostLines lines;
    lines.add("first line", false);
    lines.add("second line");
    lines.write("Test #1");
    require(lines.empty(), "write() left lines queued");
    std::ifstream in(file);
    const std::string text{std::istreambuf_iterator<char>(in), {}};
    const auto first = text.find("Test #1");
    const auto a = text.find("first line"), b = text.find("second line");
    require(first != std::string::npos && a != std::string::npos && b != std::string::npos && a < b,
            "the lines were not written to the log under the tag, in order:\n" + text);
    in.close();
    std::error_code ignored;
    std::filesystem::remove_all(folder, ignored);
}

// The steps a format takes at its host's start and stop: the list entry, a
// processor offered, the start recorded and the line that says what plays;
// at the stop, no processor and the configuration bound once audio played.
void started_and_stopped() {
    HostInstance core(8, "Test #2");
    {
        const HostInstance::Locked lock(core);
        core.install(HostState{mono()}, {}, mono_host);
        require(!core.host() && !core.settling.active(), "a load started the instance");
        require(core.start(mono_host, 256, HostSettings{}, false), "the start failed");
        require(core.host() && core.settling.active() && core.settling.last_start(),
                "the start offered no processor or was not recorded");
        core.settling.played();
        core.stop(true);
        require(!core.host() && core.playing.kept() == 0 && !core.settling.active() &&
                    core.settling.known(mono_host),
                "the stop left a processor, or did not bind the configuration audio played");
    }
    const auto lines = core.lines.take();
    require(has(lines, "48000 Hz"), "the start's line was not logged");
}

// A request through install() and log_accepted(), and a refused one through
// refuse(): what each leaves playing and the line each logs.
void loaded_and_refused() {
    HostInstance core(8, "Test #3");
    const HostInstance::Locked lock(core);
    require(core.start(mono_host, 256, HostSettings{}, false), "the start failed");
    HostRequest request;
    request.kind = HostRequestKind::chosen_file;
    const auto installed = core.install(HostState{mono(.5f)}, request, mono_host);
    require(installed.known && core.filter.filter() &&
                installed.check == HostLoadCheck::keep_until_suited,
            "the accepted request did not load, or not with the start's configuration");
    // Logged once: the same line again, as a host restoring one preset
    // repeatedly gives (au.editor's GarageBand case), is left out.
    core.log_accepted(installed, mono_host, request.kind, HostSettings{}, false);
    core.log_accepted(installed, mono_host, request.kind, HostSettings{}, false);
    auto lines = core.lines.take();
    std::size_t accepted = 0;
    for (const auto& [text, problem] : lines)
        accepted += text.find("Request ") == 0 && !problem;
    require(accepted == 1, "an accepted load's line was not logged once");
    // A filter for another rate, chosen while a suiting one plays: refused.
    core.settling.played();
    auto other = mono();
    other.sample_rate = 44100;
    bool threw = false;
    try {
        core.install(HostState{other}, request, mono_host);
    } catch (const std::exception&) {
        threw = true;
        core.refuse(false);
    }
    require(threw && core.filter.filter() && core.filter.rejection(),
            "a filter for another rate was not refused, or the playing one did not stay");
    lines = core.lines.take();
    require(lines.size() == 1 && lines[0].second &&
                lines[0].first.find("44100") != std::string::npos,
            "the refusal's line was not logged as a problem naming the filter's rate");
    core.stop(true);
}

// A processor that cannot be built: the start fails, the failure is recorded
// and logged, and nothing plays (the format then plays silence or refuses).
void failed_start() {
    HostInstance core(8, "Test #4");
    const HostInstance::Locked lock(core);
    core.install(HostState{mono()}, {}, mono_host);
    HostSettings settings;
    allocations_left = 0;
    const bool started = core.start(mono_host, 256, settings, false);
    allocations_left = -1;
    require(!started && !core.host() && core.filter.failure(),
            "a start that could not build its processor did not fail as recorded");
}

// Faults are explained once each, under the processor that counted them, and
// the window's look is held to every ten seconds unless asked now.
void faults_explained_once() {
    HostInstance core(8, "Test #5");
    const HostInstance::Locked lock(core);
    require(!core.observe_faults().any(), "faults were found with no processor");
    require(core.start(mono_host, 256, HostSettings{}, false), "the start failed");
    (void)core.lines.take();
    core.host()->refuse_call(); // As an adapter counts a call it refused.
    const auto fresh = core.observe_faults();
    require(fresh.any() && fresh.faults.invalid_call, "the refused call was not observed");
    require(!core.observe_faults().any(), "the same fault was observed twice");
    const auto lines = core.lines.take();
    require(lines.size() == 1 && lines[0].second && lines[0].first == fault_message(fresh),
            "the fault's explanation was not logged once as a problem");
    require(core.faults_due(true), "the first look was held back");
    require(!core.faults_due(true), "a second look within ten seconds was not held back");
    require(core.faults_due(false), "a look asked for now was held back");
    core.stop(true);
}

// PERF-72: the filters HostProcessor prepares, counted through its test hook.
int preparations = 0;
void count_preparation() {
    ++preparations;
}
HostSettings at_latency(std::size_t frames) {
    HostSettings s;
    s.latency = frames;
    return s;
}
HostState restored(float gain, std::size_t latency) {
    HostState state{mono(gain)};
    state.settings = at_latency(latency);
    return state;
}

// PERF-72: a restore whose Latency differs from the one playing prepares its
// filter once, in a processor built for the new Latency, which is offered
// once the load is accepted; the line says the Latency changed.
void restored_latency_prepared_once() {
    HostInstance core(8, "Test #6");
    const HostInstance::Locked lock(core);
    require(core.start(mono_host, 256, at_latency(256), false), "the start failed");
    core.settling.played();
    const auto* first = core.host();
    require(first && first->latency_frames() == 256, "the start did not play its Latency");
    (void)core.lines.take();
    int offered = 0;
    bool settings_offered = false;
    // The adapter applies the accepted settings from here, before the
    // processor goes to the audio thread (jrp's review of PR 696).
    const auto offer = [&](std::unique_ptr<HostProcessor> built,
                           const HostInstance::Installed& accepted) noexcept {
        ++offered;
        settings_offered = accepted.restarted && accepted.change.settings &&
                           accepted.change.settings->latency == 1024;
        core.playing.offer(std::move(built));
    };
    // A fault the processor playing counts while the filter is prepared
    // (here, before the request) is explained before that processor goes.
    (void)core.observe_faults();
    core.host()->refuse_call();
    preparing_filter_for_tests = count_preparation;
    preparations = 0;
    HostRequest request; // A restore.
    const auto installed = core.install(restored(.5f, 1024), request, mono_host,
                                        {.max_frames = 256, .bypassed = false}, offer);
    const int once = preparations;
    preparing_filter_for_tests = nullptr;
    require(settings_offered, "the processor was offered without the accepted settings");
    require(installed.restarted && once == 1 && offered == 1,
            "a restore that changes Latency prepared its filter " + std::to_string(once) +
                " times, or offered " + std::to_string(offered) + " processors");
    require(core.host() != first && core.host()->latency_frames() == 1024 && core.filter.filter() &&
                core.filter.filter()->paths[0].impulse[0] == .5f,
            "the new Latency's processor does not play the restored filter");
    const auto lines = core.lines.take();
    require(has(lines, "Latency changed from 256 to 1024 frames"),
            "the Latency change was not logged");
    require(has(lines, "the host passed audio that does not match its setup"),
            "a fault the replaced processor counted was not logged");
    require(!core.observe_faults().any() && !core.filter.faults().any(),
            "the new processor did not start counting faults afresh");
    core.stop(true);
}

// PERF-72: the same Latency, no processor playing, or a request without the
// adapter's Restart: the processor playing, if any, prepares the filter, as
// before.
void restored_latency_unchanged() {
    HostInstance core(8, "Test #7");
    const HostInstance::Locked lock(core);
    const auto offer = [&](std::unique_ptr<HostProcessor> built,
                           const HostInstance::Installed&) noexcept {
        core.playing.offer(std::move(built));
    };
    const HostInstance::Restart restart{.max_frames = 256, .bypassed = false};
    // Not started: no processor is built; the next start builds it.
    auto installed = core.install(restored(.5f, 1024), {}, mono_host, restart, offer);
    require(!installed.restarted && !core.host(), "a restore before any start built a processor");
    require(core.start(mono_host, 256, at_latency(256), false), "the start failed");
    core.settling.played();
    const auto* first = core.host();
    preparing_filter_for_tests = count_preparation;
    preparations = 0;
    installed = core.install(restored(.25f, 256), {}, mono_host, restart, offer);
    const int same = preparations;
    preparing_filter_for_tests = nullptr;
    require(!installed.restarted && same == 1 && core.host() == first &&
                first->latency_frames() == 256,
            "a restore at the Latency playing did not replace the filter in place");
    core.stop(true);
}

// EDGE-4: a preset to compare with brings no Latency either: the processor
// playing goes on, and prepares the filter beside the one it plays.
void latency_kept_beside() {
    HostInstance core(8, "Test #8");
    const HostInstance::Locked lock(core);
    require(core.start(mono_host, 256, at_latency(256), false), "the start failed");
    core.settling.played();
    const auto offer = [&](std::unique_ptr<HostProcessor> built,
                           const HostInstance::Installed&) noexcept {
        core.playing.offer(std::move(built));
    };
    const HostInstance::Restart restart{.max_frames = 256, .bypassed = false};
    HostRequest request;
    request.kind = HostRequestKind::chosen_file;
    request.source = HostFilterSource::file;
    request.path = "/music/one.vstpreset";
    core.install(restored(.5f, 256), request, mono_host, restart, offer);
    const auto* first = core.host();
    request.path = "/music/two.vstpreset";
    request.beside = true;
    const auto installed = core.install(restored(.25f, 1024), request, mono_host, restart, offer);
    require(!installed.restarted && !installed.change.settings && core.host() == first &&
                first->latency_frames() == 256 && core.filter.bank()->slots.size() == 2,
            "a preset to compare with changed the Latency");
    core.stop(true);
}

// PERF-72: a new Latency whose processor cannot be built: the processor
// playing prepares the filter at its own Latency, and the adapter's Latency
// change then says why the new one is not in use.
void restored_latency_unbuildable() {
    HostInstance core(8, "Test #9");
    const HostInstance::Locked lock(core);
    require(core.start(mono_host, 256, at_latency(256), false), "the start failed");
    core.settling.played();
    const auto* first = core.host();
    (void)core.lines.take();
    int offered = 0;
    // For install() and change_latency(), which pass no installed request.
    const auto offer = [&](std::unique_ptr<HostProcessor> built, const auto&...) noexcept {
        ++offered;
        core.playing.offer(std::move(built));
    };
    void (*fail)() = [] { throw std::runtime_error("no memory for the test"); };
    preparing_filter_for_tests = count_preparation;
    preparations = 0;
    const auto installed =
        core.install(restored(.5f, 1024), {}, mono_host,
                     {.max_frames = 256, .bypassed = false, .prepare = fail}, offer);
    const int prepared = preparations;
    preparing_filter_for_tests = nullptr;
    require(!installed.restarted && offered == 0 && prepared == 1 && core.host() == first &&
                first->latency_frames() == 256 && core.filter.filter() &&
                core.filter.filter()->paths[0].impulse[0] == .5f,
            "a Latency that could not be built did not leave the restored filter playing at "
            "the old Latency");
    require(!core.change_latency(256, at_latency(1024), false, fail, offer) && offered == 0,
            "the Latency change succeeded with its preparation failing");
    const auto lines = core.lines.take();
    require(has(lines, "Latency 1024 frames could not be applied, so the plug-in keeps 256 "
                       "frames: no memory for the test"),
            "the Latency that could not be applied was not explained");
    core.stop(true);
}

// PLUG-119: a filter of one tap, for a plug-in that keeps its settings as an
// adapter does and gives them to the processor before each block.
struct LoudCase {
    HostInstance core{8, "Test #9"};
    HostSettings now;
    std::function<void()> audio; // What the host plays just as the mode changes.
    const HostInstance::LoudFile loud{[this] { return now; },
                                      [this] {
                                          now.gain_mode = GainMode::estimate;
                                          if (audio)
                                              audio();
                                      },
                                      false};
    static Configuration tap(float gain) {
        return {48000, 1, 1, 0, {}, {}, {{{gain}, {{0, 1}}, {{0, 1}}}}};
    }
    // The gain Estimated gives tap(gain).
    static double estimate_db(float gain) {
        return filter_gains(tap(gain)).estimate_db.value();
    }
    // The tap whose Estimated gain is `db`.
    static float tap_for(double db) {
        return static_cast<float>(std::pow(10, (estimate_db(1) - db) / 20));
    }
    HostInstance::Installed load(HostState state, bool reloaded = false,
                                 HostRequestKind kind = HostRequestKind::chosen_file,
                                 bool beside = false) {
        HostRequest request;
        request.kind = kind;
        request.beside = beside;
        request.reloaded = reloaded;
        const auto installed = core.install(
            std::move(state), request, mono_host, {.max_frames = 256, .bypassed = false},
            [this](std::unique_ptr<HostProcessor> built, const HostInstance::Installed&) noexcept {
                core.playing.offer(std::move(built));
            },
            loud);
        core.log_accepted(installed, mono_host, kind, now, false);
        return installed;
    }
    // `blocks` blocks of a constant 1; every sample played. `read_before`:
    // what the first block's callback had read of the settings.
    std::vector<float> play(int blocks, std::optional<HostSettings> read_before = {}) {
        std::vector<float> all;
        const std::vector<float> in(64, 1.f);
        std::vector<float> out(64);
        const float* ins[] = {in.data()};
        float* outs[] = {out.data()};
        for (int i = 0; i < blocks; ++i) {
            const auto& read = i == 0 && read_before ? *read_before : now;
            core.host()->set_gain_mode(read.gain_mode);
            core.host()->set_gain_db(read.gain_db);
            require(core.host()->process(std::span<const float* const>(ins),
                                         std::span<float* const>(outs), 64),
                    "loud: a block was refused");
            all.insert(all.end(), out.begin(), out.end());
        }
        core.settling.played();
        return all;
    }
};
double db_of(float level) {
    return 20 * std::log10(static_cast<double>(std::abs(level)));
}

// EDGE-4: a filter loaded while another plays waits for its tail, which the
// log says, and its preset's Gain waits with it; a project the host opens
// starts at once.
void waits_and_says_so() {
    auto second = LoudCase::tap(.5f);
    second.paths[0].impulse.resize(48001);
    second.paths[0].impulse.back() = .001f;
    for (const bool opened : {false, true}) {
        LoudCase c;
        const HostInstance::Locked lock(c.core);
        c.core.install(HostState{LoudCase::tap(.25f)}, {}, mono_host);
        require(c.core.start(mono_host, 256, c.now, false), "wait: the start failed");
        c.play(4);
        c.core.lines.take();
        HostState preset{second};
        preset.settings = HostSettings{-6, 1, 0};
        c.load(std::move(preset), false,
               opened ? HostRequestKind::session : HostRequestKind::restore);
        const auto lines = c.core.lines.take();
        require(has(lines, "The new filter plays in 1.0 s") != opened,
                opened ? "a project being opened waits" : "the log does not say when it plays");
        c.now.gain_db = -6;
        const auto played = c.play(20);
        require(std::abs(played.back() - (opened ? .5f * std::pow(10.f, -.3f) : .25f)) < 1e-4f,
                "wait: what plays after 1,280 frames is " + std::to_string(played.back()));
    }
    // The same for a project or preset without a filter, or with a saved
    // failure, that a file follows at once: the project's file plays at once,
    // and what played before a preset takes nothing of the preset's Gain.
    for (const bool opened : {false, true})
        for (const bool failed : {false, true}) {
            LoudCase c;
            const HostInstance::Locked lock(c.core);
            c.core.install(HostState{LoudCase::tap(.25f)}, {}, mono_host);
            require(c.core.start(mono_host, 256, c.now, false), "wait: the start failed");
            c.play(4);
            HostState none;
            none.failed = failed;
            none.settings = HostSettings{12, 1, 0};
            c.load(std::move(none), false,
                   opened ? HostRequestKind::session : HostRequestKind::restore);
            c.load(HostState{second});
            c.now.gain_db = 12;
            const auto played = c.play(20).back();
            require(std::abs(played - (opened ? .5f * std::pow(10.f, .6f) : .25f)) < 1e-4f,
                    "wait: 1,280 frames after a file that followed an empty state, what plays is " +
                        std::to_string(played));
        }
    // A preset whose Gain the host brings itself (LV2): never louder before.
    LoudCase c;
    const HostInstance::Locked lock(c.core);
    c.core.install(HostState{LoudCase::tap(.25f)}, {}, mono_host);
    require(c.core.start(mono_host, 256, c.now, false), "wait: the start failed");
    c.play(4);
    c.load(HostState{second}, false, HostRequestKind::restore);
    c.now.gain_db = 12;
    require(std::abs(c.play(20).back() - .25f) < 1e-4f,
            "wait: a restored Gain made the filter before louder");
}

// A file far too loud for 0 dB is heard only at Estimated's gain, and the
// filter it replaces keeps its own level while it fades out, although
// Estimated would play that one louder.
void loud_file_turned_down() {
    for (const std::size_t latency : {std::size_t{0}, std::size_t{512}}) {
        LoudCase c;
        const HostInstance::Locked lock(c.core);
        const float quiet = LoudCase::tap_for(20), loud = LoudCase::tap_for(-36);
        c.now.latency = latency;
        c.core.install(HostState{LoudCase::tap(quiet)}, {}, mono_host);
        require(c.core.start(mono_host, 256, c.now, false), "loud: the start failed");
        c.play(20);
        // The host plays on with the new mode before it can take the file,
        // also while an earlier choice still fades in: no filter that plays
        // moves to Estimated's gain for it.
        for (const bool fading : {false, true}) {
            if (fading) {
                c.now.gain_mode = GainMode::set;
                c.load(HostState{LoudCase::tap(quiet * .5f)}, true);
                c.play(40);
                c.load(HostState{LoudCase::tap(quiet)}, true);
            }
            const std::string when = fading ? " while a filter faded in" : "";
            c.audio = [&] {
                for (const float v : c.play(2))
                    require(v <= quiet * 1.0001f,
                            "the filter playing went to " + std::to_string(db_of(v)) +
                                " dB before the loud file was handed over" + when);
            };
            c.load(HostState{LoudCase::tap(loud)});
            c.audio = {};
            const auto played = c.play(40);
            require(*std::ranges::max_element(played) <= std::max(quiet, played.back()) * 1.0001f,
                    "the loud file's crossfade went above both filters" + when);
        }
        const auto settle_quiet = [&] {
            c.now.gain_mode = GainMode::set;
            c.now.gain_db = 0;
            c.load(HostState{LoudCase::tap(quiet)}, true);
            c.play(40);
        };
        // A callback that read Manual just before the file was handed over
        // takes the file in the same block, and still not at 0 dB.
        settle_quiet();
        const auto before = c.now;
        c.load(HostState{LoudCase::tap(loud)});
        const auto raced = c.play(40, before);
        require(*std::ranges::max_element(raced) <= std::max(quiet, raced.back()) * 1.0001f,
                "a block that had read Manual played the loud file at " +
                    std::to_string(db_of(*std::ranges::max_element(raced))) + " dB");
        // Another file chosen before the host has taken the loud one: the
        // filter that plays still keeps its gain.
        settle_quiet();
        c.load(HostState{LoudCase::tap(loud)});
        c.load(HostState{LoudCase::tap(1)});
        const auto replaced = c.play(40);
        for (std::size_t t = 0; t < latency; ++t)
            require(std::abs(replaced[t] - quiet) < quiet * 1e-4f,
                    "the filter that played went to " + std::to_string(db_of(replaced[t])) +
                        " dB when a second file replaced the loud one");
        require(*std::ranges::max_element(replaced) <= std::max(quiet, replaced.back()) * 1.0001f,
                "the second file's crossfade went above both filters");
        // Gain or a preset set after the loud file, before the host plays
        // again (stopped, or reset), is what its first block plays.
        for (const bool reset : {false, true})
            for (const int then : {0, 1, 2}) {
                settle_quiet();
                c.load(HostState{LoudCase::tap(loud)});
                HostState preset{LoudCase::tap(then == 1 ? .25f : loud)};
                if (then) {
                    // Another filter's preset, or the loud one's own.
                    preset.settings = HostSettings{-60, 1, latency};
                    const auto change = c.load(std::move(preset)).change;
                    require(change.settings.has_value(), "loud: the preset's settings");
                    c.now = *change.settings;
                } else {
                    c.now = HostSettings{-60, 1, latency};
                    c.core.change_gain_mode(c.now);
                }
                if (reset)
                    c.core.host()->reset();
                const auto first = c.play(40);
                require(*std::ranges::max_element(first) <= std::max(quiet, first.back()) * 1.0001f,
                        "Manual at -60 dB after the loud file, case " + std::to_string(then) +
                            (reset ? ", reset" : "") + ", played " +
                            std::to_string(db_of(*std::ranges::max_element(first))) + " dB");
            }
        settle_quiet();
        const auto installed = c.load(HostState{LoudCase::tap(loud)});
        require(installed.too_loud_db && std::abs(*installed.too_loud_db - 36) < .01 &&
                    c.now.gain_mode == GainMode::estimate && c.now.gain_db == 0 &&
                    c.core.turned_down_db() == installed.too_loud_db,
                "a file 36 dB too loud was not turned down");
        const auto played = c.play(40);
        const float settled = played.back();
        require(std::abs(db_of(settled) - (db_of(loud) - 36)) < .01,
                "the loud file does not play at Estimated's gain");
        // The crossfade's two shares add up to one, so nothing between the
        // two levels is ever passed.
        const float highest = *std::ranges::max_element(played);
        require(highest <= std::max(quiet, settled) * 1.0001f,
                "a block played " + std::to_string(db_of(highest)) +
                    " dB while the loud file took over, above both filters' levels");
        // The old filter alone, through the new one's warm-up.
        for (std::size_t t = 0; t < latency; ++t)
            require(std::abs(played[t] - quiet) < quiet * 1e-4f,
                    "the filter replaced changed level before the loud one was heard");
        const auto lines = c.core.lines.take();
        require(has(lines, "Gain mode changed from Manual to Estimated: this filter would play "
                           "about 36 dB too loud"),
                "the log does not say why Gain mode changed");
        // The same file chosen again at Manual and 0 dB keeps its processor
        // (PLUG-38) and is turned down again.
        c.now.gain_mode = GainMode::set;
        c.core.change_gain_mode(c.now);
        require(!c.core.turned_down_db(), "the note outlived the user's choice of mode");
        require(c.load(HostState{LoudCase::tap(loud)}).too_loud_db &&
                    c.now.gain_mode == GainMode::estimate,
                "the loud file chosen again was not turned down");
        c.core.stop(true);
    }
}

// Which files are turned down.
void loud_file_rule() {
    const auto turned_down =
        [](double estimate, HostSettings before, bool started = true, bool reloaded = false,
           HostRequestKind kind = HostRequestKind::chosen_file, bool own_settings = false) {
            LoudCase c;
            const HostInstance::Locked lock(c.core);
            c.now = before;
            if (started)
                require(c.core.start(mono_host, 256, c.now, false), "loud: the start failed");
            HostState state{LoudCase::tap(LoudCase::tap_for(estimate))};
            if (own_settings)
                state.settings = HostSettings{};
            const auto installed = c.load(std::move(state), reloaded, kind);
            const bool changed = c.now.gain_mode != before.gain_mode;
            require(changed == installed.too_loud_db.has_value() &&
                        changed == c.core.turned_down_db().has_value() &&
                        c.now.gain_db == before.gain_db,
                    "loud: the mode, the result and the note disagree");
            c.core.stop(true);
            return changed;
        };
    const auto at = [](double gain, GainMode mode = GainMode::set) {
        HostSettings s;
        s.gain_db = gain;
        s.gain_mode = mode;
        return s;
    };
    require(turned_down(-12.05, at(0)) && !turned_down(-11.95, at(0)),
            "loud: the limit is not 12 dB");
    require(turned_down(-30, at(0), false), "loud: a file chosen before the host starts");
    require(turned_down(-30, at(1e-6)), "loud: 0 dB as a host's float gives it back");
    require(!turned_down(-30, at(.1)) && !turned_down(-30, at(-6)), "loud: Gain already set");
    require(!turned_down(-30, at(0, GainMode::no_clipping)), "loud: Clip-safe");
    require(!turned_down(-30, at(0), true, true), "loud: Reload");
    require(!turned_down(-30, at(0), true, false, HostRequestKind::restore) &&
                !turned_down(-30, at(0), true, false, HostRequestKind::session),
            "loud: a project or the host's preset");
    require(!turned_down(-30, at(0), true, false, HostRequestKind::chosen_file, true),
            "loud: a preset with its own settings");
    // The window's note about Manual ends with the filter it was about
    // (ManualGainNote), so every accepted filter needs a number of its own,
    // a project's or preset's included.
    {
        LoudCase restored;
        const HostInstance::Locked lock(restored.core);
        const auto number = [&](float gain) {
            restored.core.install(HostState{LoudCase::tap(gain)}, {}, mono_host);
            return host_report(restored.core.filter, HostReportFacts{}).filter_request;
        };
        const auto first = number(.5f);
        require(first && number(.25f) != first, "two projects' filters share a request number");
    }
    // Another file's own acceptance ends the note.
    LoudCase c;
    const HostInstance::Locked lock(c.core);
    require(c.core.start(mono_host, 256, c.now, false), "loud: the start failed");
    require(c.load(HostState{LoudCase::tap(LoudCase::tap_for(-30))}).too_loud_db.has_value(),
            "loud: the first file");
    c.load(HostState{LoudCase::tap(1)});
    require(!c.core.turned_down_db() && c.now.gain_mode == GainMode::estimate,
            "loud: the note outlived its file, or the mode went back");
    // EDGE-4: one to compare with leaves the mode of the filter that plays,
    // also when that is a loud one the user set to Manual again.
    c.load(HostState{LoudCase::tap(LoudCase::tap_for(-30))});
    c.now.gain_mode = GainMode::set;
    c.play(1);
    require(!c.load(HostState{LoudCase::tap(LoudCase::tap_for(-30))}, false,
                    HostRequestKind::chosen_file, true)
                    .too_loud_db &&
                c.now.gain_mode == GainMode::set && c.core.filter.partner(),
            "loud: a file to compare with changed the mode");
    c.load(HostState{LoudCase::tap(1)});
    // A file refused changes nothing.
    c.now.gain_mode = GainMode::set;
    c.play(1);
    auto other = LoudCase::tap(LoudCase::tap_for(-30));
    other.sample_rate = 44100;
    bool refused = false;
    try {
        c.load(HostState{other});
    } catch (const std::exception&) {
        refused = true;
    }
    require(refused && c.now.gain_mode == GainMode::set && !c.core.turned_down_db(),
            "loud: a refused file changed the mode");
    c.core.stop(true);
}
} // namespace

int main(int argc, char** argv) {
    const std::vector<test::Case> cases = {
        {"lines_kept_and_left_out", lines_kept_and_left_out},
        {"unbuildable_lines_dropped", unbuildable_lines_dropped},
        {"written_in_order", written_in_order},
        {"started_and_stopped", started_and_stopped},
        {"loaded_and_refused", loaded_and_refused},
        {"failed_start", failed_start},
        {"faults_explained_once", faults_explained_once},
        {"restored_latency_prepared_once", restored_latency_prepared_once},
        {"restored_latency_unchanged", restored_latency_unchanged},
        {"latency_kept_beside", latency_kept_beside},
        {"restored_latency_unbuildable", restored_latency_unbuildable},
        {"waits_and_says_so", waits_and_says_so},
        {"loud_file_turned_down", loud_file_turned_down},
        {"loud_file_rule", loud_file_rule},
    };
    try {
        // A failed case may leave allocations failing: the next one starts afresh.
        if (test::run_cases(test::select_cases(cases, argc, argv), [] { allocations_left = -1; }))
            return 1;
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 2;
    }
    std::cout << "host instance tests passed\n";
    return 0;
}
