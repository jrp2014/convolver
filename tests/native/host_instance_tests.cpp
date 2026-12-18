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
#include "host_instance.hpp"
#include "require.hpp"
#include "temp_path.hpp"
#include <cstdlib>
#include <filesystem>
#include <fstream>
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

// PERF-72: a new Latency whose processor cannot be built: the processor
// playing prepares the filter at its own Latency, and the adapter's Latency
// change then says why the new one is not in use.
void restored_latency_unbuildable() {
    HostInstance core(8, "Test #8");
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
        {"restored_latency_unbuildable", restored_latency_unbuildable},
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
