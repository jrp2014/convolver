// SPDX-License-Identifier: GPL-2.0-or-later
// VST3-11, VST3-12: what the window tests (editor_tests.mm on macOS,
// editor_win_tests.cpp on Windows) play the host with: a component handler
// that records the edits, a frame that records resize requests, and a
// filter file to load, and the plug-in set up as the Mix-note cases need.
#pragma once
#include "../native/require.hpp"
#include "../native/riff_wave.hpp"
#include "component_handler.hpp"
#include "pluginterfaces/gui/iplugview.h"
#include "processor.hpp"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace convolver::vst3::test {
using namespace Steinberg;
using namespace Steinberg::Vst;

using ::convolver::test::require;

// The host's window frame: records the sizes the view asks for and, as hosts
// do, gives the view its new size (onSize).
class Frame final : public IPlugFrame {
  public:
    tresult PLUGIN_API resizeView(IPlugView* view, ViewRect* size) override {
        if (!view || !size)
            return kInvalidArgument;
        asked.push_back(*size);
        if (refuse)
            return kResultFalse; // A host that keeps the window's size (PLUG-102).
        return view->onSize(size);
    }
    tresult PLUGIN_API queryInterface(const TUID _iid, void** obj) override {
        QUERY_INTERFACE(_iid, obj, FUnknown::iid, IPlugFrame)
        QUERY_INTERFACE(_iid, obj, IPlugFrame::iid, IPlugFrame)
        *obj = nullptr;
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override {
        return 1;
    }
    uint32 PLUGIN_API release() override {
        return 1;
    }
    std::vector<ViewRect> asked;
    bool refuse = false;
};

// PLUG-102: a paired controller normally gets the new report at once.
// Leave it with the previous report while the host sets the new mode.
// Reconnecting delivers the pending choice without a second edit or a sleep.
inline HostReport delayed_gain_report(Processor& p, Controller& c, GainMode next,
                                      const auto& refresh, const auto& check_pending) {
    const auto held = c.report();
    require(held && held->reported_gain_mode != next, "need a different Gain mode to test a delay");
    require(c.disconnect(&p) == kResultOk, "hold the previous Gain report");
    refresh(); // Let the meters settle before checking the note's effect on layout.
    require(c.setParamNormalized(gain_mode_id, normalized_gain_mode(next)) == kResultOk,
            "set Gain mode while disconnected");
    check_pending();
    require(c.report() == held, "the Gain report changed before reconnection");
    require(c.connect(&p) == kResultOk, "reconnect after delayed Gain report");
    refresh();
    const auto current = c.report();
    require(current && current->reported_gain_mode == next,
            "new Gain report missing after reconnection");
    // Fits the two changes the window tests make: from a note (Clip-safe, no
    // filter) the new mode must bring its own note; from a number (Estimated
    // with a filter) its own number. A third pairing needs its own check here.
    require(held->gain_played.empty() ? !current->gain_note.empty() : !current->gain_played.empty(),
            "matching Gain report lost its note or number");
    return *current;
}

// Plays `blocks` blocks of 512 frames at `level` through the mono
// processor, as a host's audio thread does, so the meters move. With the
// Latency of 1024 the window sets, a level reaches the outputs two blocks
// later: three blocks show it. `channels`: those of a wider processor, each
// at `level`.
// `frames`: fewer than 512, for a processor that takes no more.
inline void play(Processor& p, float level, int blocks = 1, int channels = 1, int frames = 512) {
    const auto n = static_cast<std::size_t>(channels);
    std::vector<float> in(512, level), out(512 * n, 0.f);
    std::vector<float*> ins(n, in.data()), outs(n);
    for (std::size_t i = 0; i < n; ++i)
        outs[i] = out.data() + 512 * i;
    AudioBusBuffers input{}, output{};
    input.numChannels = output.numChannels = channels;
    input.channelBuffers32 = ins.data();
    output.channelBuffers32 = outs.data();
    ProcessData data{};
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;
    data.numSamples = frames;
    data.numInputs = data.numOutputs = 1;
    data.inputs = &input;
    data.outputs = &output;
    for (int i = 0; i < blocks; ++i)
        require(p.process(data) == kResultOk, "process");
}

// PLUG-22 with PLUG-23, CI-67: the host side of both windows' Mix-note
// case. A six-channel (5.1) track restores a saved 2->6 crossover and
// activates it, so the filter leaves no dry signal and the report dims Mix.
// Each window test then attaches its own view to `frame` and inspects its
// own controls and note: a passing Cocoa test says nothing about a Windows
// control. close() deactivates, disconnects and terminates, as a host
// does, once the test has removed its view; a failed check skips it, as
// the tests always have.
struct SurroundCrossover {
    SurroundCrossover() {
        require(p.initialize(&context) == kResultOk && c.initialize(&context) == kResultOk &&
                    c.setComponentHandler(&handler) == kResultOk && p.connect(&c) == kResultOk &&
                    c.connect(&p) == kResultOk,
                "mix note initialize");
        SpeakerArrangement six = SpeakerArr::k51;
        require(p.setBusArrangements(&six, 1, &six, 1) == kResultOk, "mix note buses");
        p.activateBus(kAudio, kInput, 0, true);
        p.activateBus(kAudio, kOutput, 0, true);
        restore({0, 1, 0, 1, 0, 1});
        ProcessSetup setup{kRealtime, kSample32, 512, 48000};
        require(p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk,
                "mix note activate");
    }
    // The saved crossover with each output fed by the input given for it.
    void restore(const std::array<std::size_t, 6>& inputs) {
        HostState saved;
        Configuration x{48000, 2, 6, 0, {}, {}, {}};
        for (std::size_t o = 0; o < 6; ++o)
            x.paths.push_back({{1.f}, {{inputs[o], 1}}, {{o, 1}}});
        saved.configuration = x;
        MemoryStream state;
        require(write_state(&state, saved), "mix note state");
        state.seek(0, IBStream::kIBSeekSet, nullptr);
        require(p.setState(&state) == kResultOk, "mix note restore");
    }
    SurroundCrossover(const SurroundCrossover&) = delete;
    SurroundCrossover& operator=(const SurroundCrossover&) = delete;
    void close() {
        p.setActive(false);
        p.disconnect(&c);
        c.disconnect(&p);
        c.terminate();
        p.terminate();
    }
    HostApplication context;
    Handler handler;
    Frame frame;
    Processor p;
    Controller c;
};

using ::convolver::test::write_impulse_wav;

// EDGE-4: a stereo processor that plays with one filter loaded, and another
// that plays louder to compare it with; close() as SurroundCrossover's.
struct TwoFilters {
    explicit TwoFilters(const std::filesystem::path& folder)
        : one(folder / "one.wav"), two(folder / "two.wav") {
        std::filesystem::create_directories(folder);
        write_impulse_wav(one, 48000, 2, 4800);
        write_impulse_wav(two, 48000, 2, 4800, 4);
        require(p.initialize(&context) == kResultOk && c.initialize(&context) == kResultOk &&
                    c.setComponentHandler(&handler) == kResultOk && p.connect(&c) == kResultOk &&
                    c.connect(&p) == kResultOk,
                "two filters: initialize");
        SpeakerArrangement stereo = SpeakerArr::kStereo;
        require(p.setBusArrangements(&stereo, 1, &stereo, 1) == kResultOk, "two filters: buses");
        p.activateBus(kAudio, kInput, 0, true);
        p.activateBus(kAudio, kOutput, 0, true);
        ProcessSetup setup{kRealtime, kSample32, 512, 48000};
        require(p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk,
                "two filters: activate");
        const auto path = one.u8string();
        require(c.load_file({path.begin(), path.end()}), "two filters: the first");
    }
    TwoFilters(const TwoFilters&) = delete;
    TwoFilters& operator=(const TwoFilters&) = delete;
    // The filters compared, as the processor reports them.
    HostComparison held() {
        const auto report = c.report();
        require(report.has_value(), "two filters: no report");
        return report->comparison;
    }
    // Which plays: "A" or "B".
    std::string plays() {
        const auto now = held();
        return now.active ? std::string(1, static_cast<char>('A' + (now.sides[0].plays ? 0 : 1)))
                          : std::string();
    }
    // Another beside the one that plays, `held` samples long.
    void beside(const std::string& name, int held = 1) {
        const auto file = one.parent_path() / name;
        write_impulse_wav(file, 48000, 2, 4800, held);
        const auto path = file.u8string();
        require(c.load_file({path.begin(), path.end()}, FileLoad::beside),
                "filters: " + name + " beside");
    }
    // one.wav saved again, louder (`held` samples long) and `minutes` from now.
    void save_again(int held, int minutes) const {
        write_impulse_wav(one, 48000, 2, 4800, held);
        std::filesystem::last_write_time(one, std::filesystem::file_time_type::clock::now() +
                                                  std::chrono::minutes(minutes));
    }
    // The first alone, below what Gain can be set to, as after a comparison.
    void below_gain() {
        Configuration filter{48000, 2, 2, 0, {}, {}, {}};
        for (std::size_t i = 0; i < 2; ++i)
            filter.paths.push_back({{1.f}, {{i, 1}}, {{i, 1}}});
        HostBank bank;
        bank.playing = 0;
        bank.slots.emplace_back();
        bank.slots.front().filter = std::make_shared<const Configuration>(filter);
        bank.slots.front().offset_db = -12;
        HostState below;
        below.bank = std::make_shared<const HostBank>(std::move(bank));
        below.settings.emplace();
        below.settings->gain_db = -98;
        Steinberg::MemoryStream state;
        require(write_state(&state, below) &&
                    state.seek(0, IBStream::kIBSeekSet, nullptr) == kResultOk &&
                    p.setState(&state) == kResultOk &&
                    state.seek(0, IBStream::kIBSeekSet, nullptr) == kResultOk &&
                    c.setComponentState(&state) == kResultOk && held().clearing_is_louder,
                "two filters: one below Gain");
    }
    void close() {
        p.setActive(false);
        p.disconnect(&c);
        c.disconnect(&p);
        c.terminate();
        p.terminate();
    }
    // EDGE-20: one.wav through a .cfg, aligned in Speakers.
    std::string aligned() {
        const auto cfg = one.parent_path() / "main.cfg";
        std::ofstream(cfg) << "48000 2 2 3\n0 0\n0 0\none.wav\n0\n0.0\n0.0\n"
                              "one.wav\n1\n1.0\n1.0\n";
        const auto path = cfg.u8string();
        require(c.load_file({path.begin(), path.end()}), "two filters: main.cfg");
        using Kind = OutputEdit::Kind;
        for (const auto& edit :
             {OutputEdit{Kind::trim, 0, false, -6}, OutputEdit{Kind::delay, 1, false, 1},
              OutputEdit{Kind::polarity, 1, true}})
            require(c.edit_outputs(edit).empty(), "two filters: aligned");
        return {path.begin(), path.end()};
    }
    std::filesystem::path one, two;
    HostApplication context;
    Handler handler;
    Frame frame;
    Processor p;
    Controller c;
};
} // namespace convolver::vst3::test
