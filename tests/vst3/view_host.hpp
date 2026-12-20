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
        HostState saved;
        Configuration x{48000, 2, 6, 0, {}, {}, {}};
        for (std::size_t o = 0; o < 6; ++o)
            x.paths.push_back({{1.f}, {{o % 2, 1}}, {{o, 1}}});
        saved.configuration = x;
        MemoryStream state;
        require(write_state(&state, saved), "mix note state");
        state.seek(0, IBStream::kIBSeekSet, nullptr);
        ProcessSetup setup{kRealtime, kSample32, 512, 48000};
        require(p.setState(&state) == kResultOk && p.setupProcessing(setup) == kResultOk &&
                    p.setActive(true) == kResultOk,
                "mix note activate");
    }
    // Before audio starts, each unnamed band shows its number and source.
    static std::string expected_rows(const char* newline, const char* indent) {
        std::string rows;
        for (int i = 0; i < 6; ++i) {
            if (i)
                rows += newline;
            rows += "Out " + std::to_string(i + 1) + "\tno audio yet";
            rows += newline;
            rows += indent;
            rows += i % 2 == 0 ? "In 1" : "In 2";
        }
        return rows;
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
} // namespace convolver::vst3::test
