// SPDX-License-Identifier: GPL-2.0-or-later
#include "../native/cases.hpp"
#include "../native/counted_allocation.hpp"
#include "../native/require.hpp"
#include "../native/riff_wave.hpp"
#include "../native/temp_path.hpp"
#include "../plugins/test_log.hpp"
#include "../plugins/wide_filter.hpp"
#include "advice.hpp"
#include "bytes.hpp"
#include "comparison_edit.hpp"
#include "component_handler.hpp"
#include "editor.hpp"
#include "figure_cache.hpp"
#include "host_log.hpp"
#include "pluginterfaces/vst/ivstattributes.h"
#include "pluginterfaces/vst/vstpresetkeys.h"
#include "presets.hpp"
#include "processor.hpp"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/vst/utility/stringconvert.h"
#include "public.sdk/source/vst/vstpresetfile.h"
#include "recent_files.hpp"
#include "sound_files.hpp"
#include "text.hpp"
#include "utf8.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <limits>
#include <map>
#include <memory>
#include <new>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>
// PERF-53: the bytes a thread allocated through operator new while it
// measures, and the most at once; each allocation carries in front of it the
// size it was counted at (0 when not measured). Other threads' allocations and
// the SDK's MemoryStream (malloc) are not counted. Not under ThreadSanitizer,
// whose runtime defines operator new itself.
#if defined(__has_feature)
#if __has_feature(thread_sanitizer)
#define CONVOLVER_ADAPTER_TSAN 1
#endif
#endif
#if defined(__SANITIZE_THREAD__)
#define CONVOLVER_ADAPTER_TSAN 1
#endif
namespace {
// Unused under TSan, which has no operator new below to read them.
[[maybe_unused]] thread_local bool measuring = false;
[[maybe_unused]] thread_local std::size_t measured_now = 0, measured_peak = 0;
#ifdef CONVOLVER_ADAPTER_TSAN
constexpr bool allocations_measured = false;
#else
constexpr bool allocations_measured = true;
#endif
} // namespace
#ifndef CONVOLVER_ADAPTER_TSAN
void* operator new(std::size_t n) {
    const std::size_t counted = measuring ? n : 0;
    auto* p = convolver::test::allocate_counted(n, counted);
    measured_now += counted;
    measured_peak = std::max(measured_peak, measured_now);
    return p;
}
// GCC warns that free() here mismatches the operator new above once this
// delete is inlined; both use malloc's heap, so the pair matches.
#if defined(__GNUC__) && !defined(__clang__) && !defined(CONVOLVER_CHECK_FALSE_WARNINGS)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#endif
void operator delete(void* q) noexcept {
    const auto counted = convolver::test::free_counted(q);
    if (measuring)
        measured_now -= std::min(counted, measured_now);
}
#if defined(__GNUC__) && !defined(__clang__) && !defined(CONVOLVER_CHECK_FALSE_WARNINGS)
#pragma GCC diagnostic pop
#endif
#include "../native/replaced_allocation.hpp"
#endif
using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace convolver::vst3;
using ::convolver::test::require;
using convolver::vst3::test::Handler;
bool initialize_pair(HostApplication& context, Handler& handler, Processor& p, Controller& c) {
    return p.initialize(&context) == kResultOk && c.initialize(&context) == kResultOk &&
           c.setComponentHandler(&handler) == kResultOk;
}
bool connect_pair(Processor& p, Controller& c) {
    return p.connect(&c) == kResultOk && c.connect(&p) == kResultOk;
}
bool initialize_connected(HostApplication& context, Handler& handler, Processor& p, Controller& c) {
    return initialize_pair(context, handler, p, c) && connect_pair(p, c);
}
void activate_audio_buses(Processor& p) {
    p.activateBus(kAudio, kInput, 0, true);
    p.activateBus(kAudio, kOutput, 0, true);
}
// What a host does before it restores state or plays: initialize, arrange
// `layout` on both buses and activate them.
void prepare(Processor& p, HostApplication& context, SpeakerArrangement layout,
             const std::string& what) {
    require(p.initialize(&context) == kResultOk, what + " initialize");
    require(p.setBusArrangements(&layout, 1, &layout, 1) == kResultOk, what + " buses");
    activate_audio_buses(p);
}
// The same for a processor and controller paired and connected.
void prepare_connected(HostApplication& context, Handler& handler, Processor& p, Controller& c,
                       SpeakerArrangement layout, const std::string& what) {
    require(initialize_pair(context, handler, p, c), what + " initialize");
    require(connect_pair(p, c), what + " connect");
    require(p.setBusArrangements(&layout, 1, &layout, 1) == kResultOk, what + " buses");
    activate_audio_buses(p);
}
void activate_processing(Processor& p, ProcessSetup& setup, const std::string& what) {
    require(p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk, what);
}
// Activates and starts processing, as a host does before it plays.
void start_processing(Processor& p, ProcessSetup& setup, const std::string& what) {
    activate_processing(p, setup, what);
    require(p.setProcessing(true) == kResultOk, what);
}
// Stops processing and deactivates, as a host does when it stops.
void deactivate(Processor& p) {
    p.setProcessing(false);
    p.setActive(false);
}
void stop_and_terminate(Processor& p) {
    deactivate(p);
    p.terminate();
}
void disconnect_and_terminate(Processor& p, Controller& c) {
    p.disconnect(&c);
    c.disconnect(&p);
    c.terminate();
    p.terminate();
}
// One edit at `offset` frames into the next block.
void add_edit(ParameterChanges& changes, ParamID id, ParamValue value, int32 offset = 0) {
    int32 index = 0;
    changes.addParameterData(id, index)->addPoint(offset, value, index);
}
// A process() call with only parameter changes, as hosts send while stopped.
tresult flush_changes(Processor& p, IParameterChanges* changes) {
    ProcessData data{};
    data.inputParameterChanges = changes;
    return p.process(data);
}
ProcessData process_data(AudioBusBuffers& input, AudioBusBuffers& output) {
    ProcessData data{};
    data.symbolicSampleSize = kSample32;
    data.numInputs = data.numOutputs = 1;
    data.inputs = &input;
    data.outputs = &output;
    return data;
}
// Own the pointer arrays for the duration of the call sequence. The
// caller owns the samples and can pass the same buffers for in-place audio.
template <std::size_t Channels> struct FloatBlock {
    using Buffers = std::array<float*, Channels>;
    Buffers inputs, outputs;
    AudioBusBuffers input{}, output{};
    ProcessData data = process_data(input, output);

    FloatBlock(Buffers in, Buffers out, int32 frames) : inputs(in), outputs(out) {
        input.numChannels = output.numChannels = static_cast<int32>(Channels);
        input.channelBuffers32 = inputs.data();
        output.channelBuffers32 = outputs.data();
        data.numSamples = frames;
    }
    FloatBlock(const FloatBlock&) = delete;
    FloatBlock& operator=(const FloatBlock&) = delete;
};
// A block that owns its samples, zeros at first, and the pointer arrays.
struct Block {
    std::vector<std::vector<float>> in, out;
    std::vector<float*> ins, outs;
    AudioBusBuffers input{}, output{};
    ProcessData data = process_data(input, output);

    Block(int inputs, int outputs, int frames)
        : in(static_cast<std::size_t>(inputs),
             std::vector<float>(static_cast<std::size_t>(frames))),
          out(static_cast<std::size_t>(outputs),
              std::vector<float>(static_cast<std::size_t>(frames))) {
        for (auto& c : in)
            ins.push_back(c.data());
        for (auto& c : out)
            outs.push_back(c.data());
        input.numChannels = inputs;
        output.numChannels = outputs;
        input.channelBuffers32 = ins.data();
        output.channelBuffers32 = outs.data();
        data.numSamples = frames;
    }
    Block(const Block&) = delete;
    Block& operator=(const Block&) = delete;
};
IBStream* rewound(IBStream& stream) {
    stream.seek(0, IBStream::kIBSeekSet, nullptr);
    return &stream;
}
convolver::HostState saved_state(Processor& p, const char* message) {
    MemoryStream stream;
    require(p.getState(&stream) == kResultOk, message);
    require(stream.seek(0, IBStream::kIBSeekSet, nullptr) == kResultOk, message);
    return read_state(&stream);
}
void write_rewound_state(MemoryStream& stream, const convolver::HostState& state,
                         const char* message) {
    require(write_state(&stream, state), message);
    require(stream.seek(0, IBStream::kIBSeekSet, nullptr) == kResultOk, message);
}
std::unique_ptr<MemoryStream> state_stream(const convolver::HostState& state, const char* message) {
    auto stream = std::make_unique<MemoryStream>();
    write_rewound_state(*stream, state, message);
    return stream;
}
// A one-tap filter from input 1 to the one output, with `settings` when
// given, encoded and rewound. With more `inputs` than this plug-in takes, it
// is refused for itself, never for the host's settings (PLUG-84).
std::unique_ptr<MemoryStream> tap_state(int rate, float tap,
                                        std::optional<convolver::HostSettings> settings = {},
                                        std::size_t inputs = 1) {
    convolver::HostState state;
    state.configuration =
        convolver::Configuration{rate, inputs, 1, 0, {}, {}, {{{tap}, {{0, 1}}, {{0, 1}}}}};
    state.settings = settings;
    return state_stream(state, "encode a one-tap filter");
}
bool contains(const std::string& text, const char* part) {
    return text.find(part) != std::string::npos;
}
auto status_reader(Controller& c) {
    return [&c] {
        return static_cast<convolver::HostStatus>(
            std::lround(c.getParameterObject(status_id)->toPlain(c.getParamNormalized(status_id))));
    };
}
auto record_latency(Processor& p, auto& readings) {
    return [&p, &readings](int32 flags) {
        if (flags & kLatencyChanged)
            readings.push_back(p.getLatencySamples());
    };
}
// The report the window would show; an empty report when there is none,
// so a missing report fails the check that reads it.
convolver::HostReport shown(const std::optional<convolver::HostReport>& report) {
    return report ? *report : convolver::HostReport{};
}
// One block of silence through an active processor: a host that has played
// audio with its configuration has settled it, so restored state that does
// not suit it is refused from then on (until then REAPER may still change
// the buses it started the plug-in with).
void play_block(Processor& p, int inputs, int outputs, int frames, int32 mode = kRealtime) {
    Block block(inputs, outputs, frames);
    block.data.processMode = mode;
    require(p.process(block.data) == kResultOk, "a block of silence");
}
// The default Latency, the delay these tests expect unless they choose another.
constexpr uint32 latency_samples = convolver::default_host_latency;
constexpr int L = static_cast<int>(latency_samples); // For frame indexes.
// PERF-53: write_state() writes the length, then the state as
// encode_host_state() gives it, encoding into the stream; read_state()
// decodes from the stream, and refuses a state cut short or longer than its
// length says, as reading it whole first did. A state the encoder refuses
// leaves the stream untouched.
void streamed_state() {
    using convolver::detail::read_le32;
    using convolver::detail::write_le32;
    convolver::HostState saved;
    saved.configuration = convolver::Configuration{
        48000,
        1,
        2,
        0,
        {},
        {},
        {{std::vector<float>(100000, 0.25f), {{0, 1}}, {{0, 1}, {1, .5f}}}}};
    saved.settings = convolver::HostSettings{};
    saved.preset_name = "Plate";
    const auto bytes = convolver::encode_host_state(saved);
    MemoryStream stream;
    require(write_state(&stream, saved), "streamed state not written");
    int64 size = 0;
    stream.seek(0, IBStream::kIBSeekEnd, &size);
    std::vector<std::byte> written(static_cast<std::size_t>(size));
    stream.seek(0, IBStream::kIBSeekSet, nullptr);
    stream.read(written.data(), static_cast<int32>(size), nullptr);
    require(written.size() == 4 + bytes.size() && read_le32(written) == bytes.size() &&
                std::equal(written.begin() + 4, written.end(), bytes.begin(), bytes.end()),
            "the streamed state differs from its encoding");
    require(convolver::encode_host_state(read_state(rewound(stream))) == bytes,
            "the streamed state did not decode to the same state");
    // The adapter adds no copy of the state: saving allocates little beside
    // the host's stream, and restoring allocates the filter and little more.
    const auto peak_of = [](const auto& step) {
        measured_now = measured_peak = 0;
        measuring = true;
        step();
        measuring = false;
        return measured_peak;
    };
    const std::size_t filter_bytes = 100000 * sizeof(float);
    MemoryStream saved_again;
    const auto save_peak =
        peak_of([&] { require(write_state(&saved_again, saved), "state not written again"); });
    saved_again.seek(0, IBStream::kIBSeekSet, nullptr);
    std::optional<convolver::HostState> restored;
    const auto restore_peak = peak_of([&] { restored = read_state(&saved_again); });
    if (allocations_measured) {
        require(save_peak < bytes.size() / 64, "saving the state made a copy of it");
        require(restore_peak < filter_bytes + bytes.size() / 4,
                "restoring the state made a copy of it");
    }
    const auto refused = [](const std::vector<std::byte>& data) {
        MemoryStream from;
        from.write(const_cast<std::byte*>(data.data()), static_cast<int32>(data.size()), nullptr);
        from.seek(0, IBStream::kIBSeekSet, nullptr);
        try {
            static_cast<void>(read_state(&from));
        } catch (const std::exception&) {
            return true;
        }
        return false;
    };
    require(refused({written.begin(), written.end() - 1}), "a state cut short was read");
    auto longer = written;
    longer.resize(longer.size() + 4);
    write_le32(longer, static_cast<std::uint32_t>(bytes.size() + 4));
    require(refused(longer), "a state longer than its encoding was read");
    auto unsaveable = saved;
    unsaveable.failed = true; // A failed load holds no filter, so it cannot be saved.
    MemoryStream untouched;
    bool threw = false;
    try {
        static_cast<void>(write_state(&untouched, unsaveable));
    } catch (const std::exception&) {
        threw = true;
    }
    int64 end = -1;
    untouched.seek(0, IBStream::kIBSeekEnd, &end);
    require(threw && end == 0, "a state the encoder refused was partly written");
}
void edge_cases() {
    HostApplication context;
    Processor p;
    SpeakerArrangement stereo = SpeakerArr::kStereo;
    prepare(p, context, stereo, "edge");
    convolver::HostState saved;
    saved.configuration =
        convolver::Configuration{48000, 2, 2, 3, {}, {}, {{{0, 1}, {{0, 1}}, {{1, 1}}}}};
    MemoryStream state;
    write_rewound_state(state, saved, "encode routed state");
    require(p.setState(&state) == kResultOk, "restore routed state");
    ProcessSetup setup{kOffline, kSample32, 512, 48000};
    require(p.setupProcessing(setup) == kResultOk, "offline setup");
    // The tail is measured at the output, so it includes the latency.
    require(p.getTailSamples() == 1 + latency_samples, "tail unavailable before activation");
    require(p.setActive(true) == kResultOk, "offline activate");
    require(p.getTailSamples() == 1 + latency_samples, "reported FIR tail");
    p.setProcessing(true);
    std::array<float, 512> left{}, right{}, out_left{}, out_right{};
    left[0] = 1;
    FloatBlock<2> buffers({left.data(), right.data()}, {out_left.data(), out_right.data()}, 100);
    auto& d = buffers.data;
    require(p.process(d) == kResultOk, "routed first block");
    // Flagged silent, but the left buffer still holds its impulse: input flags
    // are not trusted, so it is read and filtered too (VST3-8), and the first
    // block's tail still arrives.
    buffers.input.silenceFlags = 3;
    d.numSamples = 512;
    require(p.process(d) == kResultOk, "silent input with wet tail");
    // The filter echoes each impulse one frame late, plus the latency: the
    // second impulse (frame 0 of this block) at latency + 1, and the first
    // (100 frames earlier) at latency - 99, if that falls in this block.
    const auto echo = static_cast<int>(latency_samples) + 1, earlier = echo - 100;
    for (std::size_t i = 0; i < 512; ++i)
        require(
            std::abs(out_right[i] -
                     (static_cast<int>(i) == earlier || static_cast<int>(i) == echo ? 1.f : 0.f)) <
                    1e-5 &&
                out_left[i] == 0,
            "silence flags cut the tail or dropped flagged audio");
    // Only the left output, all zero, is flagged (VST3-10); the right holds the tail.
    require(buffers.output.silenceFlags == 1, "tail marked silent, or silent output not marked");
    // ROBUST-18: setProcessing(true), which hosts may call on any thread,
    // asks for a reset that the next block performs: an impulse at a
    // block's end leaves its echo for the next block, and a reset asked for
    // from another thread in between drops it. Then asked for over and over
    // while blocks play, it resets between blocks, never inside one.
    {
        buffers.input.silenceFlags = 0;
        left.fill(0);
        left[511] = 1;
        require(p.process(d) == kResultOk, "impulse before a reset");
        std::thread starter([&] { p.setProcessing(true); });
        starter.join();
        left[511] = 0;
        require(p.process(d) == kResultOk, "block after a reset");
        require(std::all_of(out_left.begin(), out_left.end(), [](float v) { return v == 0; }) &&
                    std::all_of(out_right.begin(), out_right.end(), [](float v) { return v == 0; }),
                "the echo played on after setProcessing(true)");
        std::atomic<bool> playing{true};
        std::thread restarting([&] {
            while (playing.load())
                p.setProcessing(true);
        });
        bool finite = true;
        for (int block = 0; block < 200; ++block) {
            left[0] = 1;
            finite = p.process(d) == kResultOk &&
                     std::all_of(out_right.begin(), out_right.end(),
                                 [](float v) { return std::isfinite(v) && std::abs(v) <= 1; }) &&
                     finite;
        }
        playing.store(false);
        restarting.join();
        require(finite, "blocks played wrongly while setProcessing(true) came from another thread");
        left[0] = 1;
    }
    auto mismatch = saved;
    mismatch.configuration->sample_rate = 44100;
    MemoryStream wrong;
    write_rewound_state(wrong, mismatch, "encode wrong");
    // PLUG-84 (jrp, 6 December 2026): valid restored state is kept, silent,
    // even while active, and judged at each start; restoring the earlier
    // state brings it back.
    require(p.setState(&wrong) == kResultOk, "active sample rate mismatch refused");
    {
        require(saved_state(p, "kept state snapshot").configuration->sample_rate == 44100,
                "the kept 44.1 kHz state is not what is saved");
        MemoryStream back;
        write_rewound_state(back, saved, "encode back");
        require(p.setState(&back) == kResultOk, "the 48 kHz state refused again");
    }
    MemoryStream damaged;
    unsigned zero = 0;
    damaged.write(&zero, 4, nullptr);
    require(p.setState(rewound(damaged)) != kResultOk, "malformed state accepted");
    require(saved_state(p, "state snapshot").configuration->sample_rate == 48000,
            "failed restore mutated current state");
    p.setProcessing(false);
    p.setProcessing(true);
    buffers.input.silenceFlags = 0;
    left.fill(1);
    right.fill(1);
    d.numSamples = 512;
    p.process(d); // Fill the latency-matched dry delay.
    ParameterChanges changes;
    add_edit(changes, bypass_id, 1, 16);
    d.inputParameterChanges = &changes;
    require(p.process(d) == kResultOk, "sample-offset bypass automation");
    // Out 2, fed by In 1, plays one; no input feeds Out 1, so bypass is
    // silence (PLUG-130). Transition begins at offset 16.
    require(out_right[15] == 1 && std::abs(out_right[16] - 63.f / 64) < 1e-6 &&
                out_right[79] == 0 &&
                std::all_of(out_left.begin(), out_left.end(), [](float v) { return v == 0; }),
            "bypass ramp offset/length");
    d.inputParameterChanges = nullptr;
    require(flush_changes(p, &changes) == kResultOk, "parameter flush with no buses");
    struct InvalidCount : ParameterChanges {
        int32 PLUGIN_API getParameterCount() override {
            return -1;
        }
        IParamValueQueue* PLUGIN_API getParameterData(int32) override {
            throw std::runtime_error("negative queue count indexed a host queue");
        }
    } invalid;
    require(flush_changes(p, &invalid) == kResultOk,
            "negative parameter count should act like an empty list");
    deactivate(p);
    saved.configuration->paths[0].impulse.resize(1001, 0);
    saved.configuration->input_delays = {3, 0};
    saved.configuration->output_delays = {0, 7};
    MemoryStream longer;
    write_rewound_state(longer, saved, "encode longer");
    require(p.setState(&longer) == kResultOk && p.getTailSamples() == 1010 + latency_samples,
            "inactive replacement tail including routing delays");
    setup.sampleRate = 44100;
    require(p.setupProcessing(setup) == kResultOk, "rate change setup");
    // jrp's review, 21 November 2026: inactive, the tail is the filter's own
    // (1010 frames at 48 kHz) in the host's samples at 44.1 kHz, rounded up.
    require(p.getTailSamples() == 928 + latency_samples,
            "the inactive tail at 44.1 kHz is not the 48 kHz filter's in host samples");
    // Shared adapter contract: a kept filter that does not suit the host plays
    // silence (not the unfiltered input), and returns once the rate is corrected.
    require(p.setActive(true) == kResultOk, "a mismatched IR rate must activate, silent");
    // Bypass still plays the input, delayed by the latency.
    require(p.getTailSamples() == latency_samples, "silent instance tail is not the latency");
    p.setProcessing(true);
    ParameterChanges wet;
    add_edit(wet, bypass_id, 0);
    d.inputParameterChanges = &wet;
    left.fill(1);
    right.fill(1);
    for (int k = 0; k < 3; ++k) {
        require(p.process(d) == kResultOk, "silent process");
        d.inputParameterChanges = nullptr;
    }
    for (std::size_t i = 0; i < 512; ++i)
        require(out_left[i] == 0 && out_right[i] == 0, "mismatched rate not silent");
    require(saved_state(p, "state snapshot at the wrong rate").configuration->sample_rate == 48000,
            "mismatched filter not kept as the saved state");
    deactivate(p);
    setup.sampleRate = 48000;
    require(p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk &&
                p.getTailSamples() == 1010 + latency_samples,
            "corrected rate does not bring the filter back");
    // PLUG-39 step 6: while active the tail stays at the longest filter the
    // processor has played; once the host stops, nothing rings on, so the
    // tail is the accepted filter's.
    require(p.setState(rewound(state)) == kResultOk && p.getTailSamples() == 1010 + latency_samples,
            "a shorter filter shortened the tail while active");
    p.setActive(false);
    require(p.getTailSamples() == 1 + latency_samples,
            "the tail after stopping is not the accepted filter's");
    // jrp's sequence: a start at 96 kHz and a stop leave the 48 kHz filter's
    // tail its own length, twice as many host samples.
    setup.sampleRate = 96000;
    require(p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk &&
                p.setActive(false) == kResultOk && p.getTailSamples() == 2 + latency_samples,
            "after a start at 96 kHz the tail is not the 48 kHz filter's in host samples");
    // ROBUST-18: a host that terminates an active processor without
    // deactivating it first stops it there, so a stray block afterwards is
    // refused instead of reaching buses terminate() removed; initializing
    // again gives the buses' own stereo layout, not the mono one before.
    SpeakerArrangement mono = SpeakerArr::kMono;
    setup.sampleRate = 48000;
    require(p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk &&
                p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk,
            "mono start before terminate()");
    require(p.terminate() == kResultOk, "terminate() while active");
    left.fill(0);
    left[0] = 1;
    require(p.process(d) == kInvalidArgument, "a block after terminate() was played");
    require(p.initialize(&context) == kResultOk, "initialize() after terminate()");
    activate_audio_buses(p);
    SpeakerArrangement in_layout = 0, out_layout = 0;
    require(p.getBusArrangement(kInput, 0, in_layout) == kResultOk &&
                p.getBusArrangement(kOutput, 0, out_layout) == kResultOk &&
                in_layout == SpeakerArr::kStereo && out_layout == SpeakerArr::kStereo,
            "initialize() after terminate() kept the old layout");
    activate_processing(p, setup, "stereo start after initialize()");
    require(p.process(d) == kResultOk, "a stereo block refused after initialize()");
    p.setActive(false);
    p.terminate();
}
void multichannel() {
    HostApplication context;
    Processor p;
    require(p.initialize(&context) == kResultOk, "multichannel initialize");
    SpeakerArrangement oversized_layout = (SpeakerArrangement(1) << 17) - 1,
                       stereo = SpeakerArr::kStereo, surround = SpeakerArr::k51,
                       octo = SpeakerArr::k71Music;
    require(p.setBusArrangements(&oversized_layout, 1, &stereo, 1) != kResultOk &&
                p.setBusArrangements(&stereo, 1, &oversized_layout, 1) != kResultOk,
            "17 channels accepted");
    require(p.setBusArrangements(&octo, 1, &octo, 1) == kResultOk, "8x8 arrangement");
    require(p.setBusArrangements(&stereo, 1, &surround, 1) == kResultOk, "2x6 arrangement");
    SpeakerArrangement current = 0;
    require(p.getBusArrangement(kOutput, 0, current) == kResultOk && current == surround,
            "output arrangement not stored");
    // Left feeds front left and the LFE at half gain; right feeds front right and,
    // one sample later, both surrounds with opposite signs.
    convolver::HostState saved;
    saved.configuration = convolver::Configuration{48000, 2, 6, 0, {}, {}, {}};
    saved.configuration->paths = {{{1}, {{0, 1}}, {{0, 1}, {3, .5f}}},
                                  {{1}, {{1, 1}}, {{1, 1}}},
                                  {{0, 1}, {{1, 1}}, {{4, 1}, {5, -1}}}};
    MemoryStream state;
    write_rewound_state(state, saved, "encode 2x6 state");
    require(p.setState(&state) == kResultOk, "restore 2x6 state");
    activate_audio_buses(p);
    ProcessSetup setup{kRealtime, kSample32, 300, 48000};
    start_processing(p, setup, "2x6 activate");
    Block block(2, 6, 300);
    auto& d = block.data;
    auto& outs = block.out;
    block.in[0][0] = 1;
    block.in[1][0] = 2;
    require(p.process(d) == kResultOk, "2x6 process");
    const std::array<std::array<float, 2>, 6> expected{
        {{1, 0}, {2, 0}, {0, 0}, {.5f, 0}, {0, 2}, {0, -2}}};
    for (std::size_t c = 0; c < 6; ++c)
        for (std::size_t i = 0; i < 300; ++i) {
            float want = i == L ? expected[c][0] : i == L + 1 ? expected[c][1] : 0.f;
            require(std::abs(outs[c][i] - want) < 1e-5, "2x6 routing");
        }
    block.output.numChannels = 2;
    require(p.process(d) != kResultOk, "output bus with wrong channel count accepted");
    deactivate(p);
    require(p.setBusArrangements(&octo, 1, &octo, 1) == kResultOk, "8x8 after 2x6");
    // The 2x6 preset does not suit 8x8 buses: silence, and the preset is kept.
    require(p.setActive(true) == kResultOk && p.getTailSamples() == latency_samples,
            "2x6 preset on 8x8 buses must activate, silent");
    require(saved_state(p, "state snapshot on 8x8 buses").configuration->output_channels == 6,
            "2x6 preset not kept");
    p.setActive(false);
    // PLUG-23: REAPER gives the effect on a six-channel track 6 inputs and 6
    // outputs. The 2x6 preset plays, reading inputs 1-2 and ignoring 3-6.
    require(p.setBusArrangements(&surround, 1, &surround, 1) == kResultOk &&
                p.setActive(true) == kResultOk,
            "2x6 preset on 6x6 buses");
    p.setProcessing(true);
    std::array<std::array<float, 300>, 6> six{};
    std::array<float*, 6> six_ptr{};
    for (std::size_t c = 0; c < 6; ++c) {
        six[c][0] = c == 0 ? 1.f : c == 1 ? 2.f : 7.f;
        six_ptr[c] = six[c].data();
    }
    block.input.numChannels = 6;
    block.input.channelBuffers32 = six_ptr.data();
    block.output.numChannels = 6;
    const auto wide_routing = [&](const std::string& what) {
        for (std::size_t c = 0; c < 6; ++c)
            std::fill(outs[c].begin(), outs[c].end(), 0);
        require(p.process(d) == kResultOk, (what + ": 6x6 process").c_str());
        for (std::size_t c = 0; c < 6; ++c)
            for (std::size_t i = 0; i < 300; ++i) {
                float want = i == L ? expected[c][0] : i == L + 1 ? expected[c][1] : 0.f;
                require(std::abs(outs[c][i] - want) < 1e-5, (what + ": routing").c_str());
            }
    };
    wide_routing("2x6 preset on 6x6 buses");
    // Saved and reopened on the same buses, the filter keeps its own counts.
    MemoryStream surround_state;
    require(p.getState(&surround_state) == kResultOk, "state on 6x6 buses");
    const auto wide_saved = read_state(rewound(surround_state)).configuration;
    require(wide_saved && wide_saved->input_channels == 2 && wide_saved->output_channels == 6,
            "a 2x6 preset on 6x6 buses saved with other channel counts");
    deactivate(p);
    require(p.setState(rewound(surround_state)) == kResultOk && p.setActive(true) == kResultOk,
            "2x6 state reopened on 6x6 buses");
    p.setProcessing(true);
    wide_routing("2x6 state reopened on 6x6 buses");
    // The filter's counts differ, so there is no dry signal although the
    // buses' counts are equal: Mix 0% still plays the filtered sound, and
    // bypass is silent.
    ParameterChanges dry_mix, bypassed, restored;
    add_edit(dry_mix, mix_id, 0);
    d.inputParameterChanges = &dry_mix;
    wide_routing("Mix 0% with a 2x6 preset on 6x6 buses");
    add_edit(bypassed, bypass_id, 1);
    d.inputParameterChanges = &bypassed;
    for (std::size_t c = 0; c < 6; ++c)
        std::fill(outs[c].begin(), outs[c].end(), 1);
    require(p.process(d) == kResultOk, "bypassed 6x6 process");
    for (std::size_t c = 0; c < 6; ++c)
        for (std::size_t i = 64; i < 300; ++i)
            require(outs[c][i] == 0, "bypass with a 2x6 preset on 6x6 buses is not silent");
    add_edit(restored, mix_id, 1);
    add_edit(restored, bypass_id, 0);
    d.inputParameterChanges = &restored;
    require(p.process(d) == kResultOk, "Mix 100% and bypass off again");
    // jrp, 7 November 2026: kept at the wrong rate, the crossover plays
    // nothing, and with no dry signal bypass stays silent too.
    deactivate(p);
    auto slower = setup;
    slower.sampleRate = 44100;
    start_processing(p, slower, "2x6 preset at 44.1 kHz on 6x6 buses must activate, silent");
    for (ParameterChanges* changes : {&bypassed, &dry_mix}) {
        d.inputParameterChanges = changes;
        for (std::size_t c = 0; c < 6; ++c)
            std::fill(outs[c].begin(), outs[c].end(), 1);
        require(p.process(d) == kResultOk, "kept 2x6 preset process");
        for (std::size_t c = 0; c < 6; ++c)
            for (std::size_t i = 0; i < 300; ++i)
                require(outs[c][i] == 0,
                        "a kept 2x6 preset that does not suit the host passes the input");
    }
    d.inputParameterChanges = &restored;
    require(p.process(d) == kResultOk, "Mix 100% and bypass off once more");
    d.inputParameterChanges = nullptr;
    deactivate(p);
    for (auto layout : {octo, SpeakerArr::k71_4, SpeakerArr::k91_6}) {
        require(p.setBusArrangements(&layout, 1, &layout, 1) == kResultOk &&
                    p.getBusArrangement(kInput, 0, current) == kResultOk && current == layout &&
                    p.getBusArrangement(kOutput, 0, current) == kResultOk && current == layout,
                "wide speaker arrangement changed");
        const auto channels = SpeakerArr::getChannelCount(layout);
        // Keep the 8-channel identity check. For immersive layouts, play
        // the state saved by a separate processor with a real filter loaded.
        MemoryStream project;
        if (layout == octo) {
            write_rewound_state(project, {}, "encode identity state");
        } else {
            Processor source;
            require(source.initialize(&context) == kResultOk &&
                        source.setBusArrangements(&layout, 1, &layout, 1) == kResultOk,
                    "wide source layout");
            auto filter =
                state_stream(convolver::test::wide_filter(static_cast<std::size_t>(channels)),
                             "encode wide filter");
            require(source.setState(filter.get()) == kResultOk &&
                        source.getState(&project) == kResultOk &&
                        project.seek(0, IBStream::kIBSeekSet, nullptr) == kResultOk,
                    "load and save wide filter");
            source.terminate();
        }
        setup.symbolicSampleSize = kSample64;
        require(p.setState(&project) == kResultOk && p.setupProcessing(setup) == kResultOk &&
                    p.setActive(true) == kResultOk,
                "restore wide project and activate");
        p.setProcessing(true);
        std::array<std::array<double, 300>, max_bus_channels> wide{};
        std::array<double*, max_bus_channels> wide_ptr{};
        const auto wide_channels = static_cast<std::size_t>(channels);
        for (std::size_t c = 0; c < wide_channels; ++c) {
            wide[c][0] = (static_cast<double>(c) + 1.) / 16;
            wide_ptr[c] = wide[c].data();
        }
        block.input.numChannels = block.output.numChannels = channels;
        block.input.channelBuffers64 = block.output.channelBuffers64 = wide_ptr.data();
        d.symbolicSampleSize = kSample64;
        require(p.process(d) == kResultOk, "wide in-place double process");
        for (std::size_t c = 0; c < wide_channels; ++c) {
            if (layout == octo) {
                for (std::size_t i = 0; i < 300; ++i)
                    require(std::abs(wide[c][i] -
                                     (i == L ? (static_cast<double>(c) + 1.) / 16 : 0.)) < 1e-5,
                            "8-channel identity");
            } else {
                convolver::test::check_wide_output(wide[c], c, wide_channels);
            }
        }
        deactivate(p);
    }
    convolver::HostState too_wide;
    too_wide.configuration = convolver::Configuration{48000, 17, 17, 0, {}, {}, {}};
    for (std::size_t c = 0; c < 17; ++c)
        too_wide.configuration->paths.push_back({{1}, {{c, 1}}, {{c, 1}}});
    MemoryStream wide_state;
    write_rewound_state(wide_state, too_wide, "encode 17x17 state");
    require(p.setState(&wide_state) != kResultOk, "17x17 preset accepted");
    p.terminate();
}
// State a host marks as a project being restored (VST 3.6 IStreamAttributes,
// PresetAttributes::kStateType "Project").
class ProjectStream final : public MemoryStream, public IStreamAttributes {
  public:
    ProjectStream() : attributes_(HostAttributeList::make()) {
        String128 type{};
        const std::string_view project = StateType::kProject;
        std::copy(project.begin(), project.end(), type);
        attributes_->setString(PresetAttributes::kStateType, type);
    }
    tresult PLUGIN_API getFileName(String128) override {
        return kNotImplemented;
    }
    IAttributeList* PLUGIN_API getAttributes() override {
        return attributes_;
    }
    tresult PLUGIN_API queryInterface(const TUID _iid, void** obj) override {
        QUERY_INTERFACE(_iid, obj, IStreamAttributes::iid, IStreamAttributes)
        return MemoryStream::queryInterface(_iid, obj);
    }
    uint32 PLUGIN_API addRef() override {
        return MemoryStream::addRef();
    }
    uint32 PLUGIN_API release() override {
        return MemoryStream::release();
    }

  private:
    IPtr<IAttributeList> attributes_;
};
// jrp's REAPER crossover retest, 7 November 2026: reopening a project, and
// FX Offline then Online, REAPER starts the plug-in on stereo buses, restores
// the saved state, then gives it the track's six inputs and outputs. The
// saved 2-in, 6-out crossover must survive the stereo start and play on six.
// Each order: state while active or after deactivation; a host that has
// played audio on stereo buses but says it is restoring a project; and the
// state saved while the crossover was kept silent on stereo buses (jrp's
// review of eeaa843: saving then must not lose the filter).
void restored_while_host_settles() {
    convolver::HostState saved;
    saved.configuration = convolver::Configuration{48000, 2, 6, 0, {}, {}, {}};
    saved.configuration->paths = {{{1}, {{0, 1}}, {{0, 1}, {3, .5f}}},
                                  {{1}, {{1, 1}}, {{1, 1}}},
                                  {{0, 1}, {{1, 1}}, {{4, 1}, {5, -1}}}};
    const std::array<std::array<float, 2>, 6> expected{
        {{1, 0}, {2, 0}, {0, 0}, {.5f, 0}, {0, 2}, {0, -2}}};
    SpeakerArrangement stereo = SpeakerArr::kStereo, surround = SpeakerArr::k51;
    struct Order {
        bool while_active, project, resaved;
    };
    std::vector<char> silent_save; // From the first order, while kept silent.
    for (const auto& [while_active, project, resaved] :
         {Order{true, false, false}, Order{true, true, false}, Order{false, false, false},
          Order{false, true, false}, Order{true, false, true}}) {
        const std::string order = std::string(while_active ? "active" : "inactive") +
                                  (project ? ", host says project" : "") +
                                  (resaved ? ", saved while kept silent" : "") + ": ";
        const auto need = [&](bool v, const char* what) { require(v, (order + what).c_str()); };
        HostApplication context;
        Processor p;
        need(p.initialize(&context) == kResultOk, "initialize");
        need(p.setBusArrangements(&stereo, 1, &stereo, 1) == kResultOk, "stereo buses");
        activate_audio_buses(p);
        ProcessSetup setup{kRealtime, kSample32, 300, 48000};
        need(p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk,
             "stereo start");
        p.setProcessing(true);
        if (project) // Played already: only the host's word marks a restore.
            play_block(p, 2, 2, 300);
        if (!while_active) {
            deactivate(p);
        }
        std::unique_ptr<MemoryStream> state =
            project ? std::make_unique<ProjectStream>() : std::make_unique<MemoryStream>();
        if (resaved)
            need(state->write(silent_save.data(), static_cast<int32>(silent_save.size()),
                              nullptr) == kResultOk,
                 "copy the state saved while kept silent");
        else
            need(write_state(state.get(), saved), "encode the crossover");
        need(p.setState(rewound(*state)) == kResultOk,
             "the saved crossover was refused on the host's stereo start");
        if (while_active) {
            // Kept but silent on stereo buses, with the reason, and no
            // dry signal: the crossover's counts differ.
            const auto f = p.failure();
            need(f && f->silent && f->kind == convolver::HostFailureKind::channels,
                 "the kept crossover gives no reason for its silence");
            // Past any transition from what played before (the empty
            // instance's unchanged input, once audio has played).
            for (int k = 0; k < 4; ++k) {
                Block block(2, 2, 300);
                for (auto& channel : block.in)
                    std::fill(channel.begin(), channel.end(), 1.f);
                need(p.process(block.data) == kResultOk, "stereo process");
                if (project && k < 3)
                    continue;
                for (const auto& channel : block.out)
                    for (const float v : channel)
                        need(v == 0, "the kept crossover is not silent on stereo buses");
            }
            // What the host saves now is the crossover, not the failure.
            MemoryStream now;
            need(p.getState(&now) == kResultOk, "save while kept silent");
            const auto bytes = static_cast<std::size_t>(now.getSize());
            if (!resaved && !project)
                silent_save.assign(now.getData(), now.getData() + bytes);
            const auto held = read_state(rewound(now));
            need(!held.failed && held.configuration && held.configuration->input_channels == 2 &&
                     held.configuration->output_channels == 6,
                 "saved while kept silent, the state lost the crossover");
            deactivate(p);
        }
        need(p.setBusArrangements(&surround, 1, &surround, 1) == kResultOk &&
                 p.setActive(true) == kResultOk,
             "six-channel start");
        p.setProcessing(true);
        need(!p.failure(), "the restored crossover does not play on six channels");
        Block block(6, 6, 300);
        const auto& outs = block.out;
        for (std::size_t c = 0; c < 6; ++c)
            block.in[c][0] = c == 0 ? 1.f : c == 1 ? 2.f : 7.f;
        need(p.process(block.data) == kResultOk, "six-channel process");
        for (std::size_t c = 0; c < 6; ++c)
            for (std::size_t i = 0; i < 300; ++i) {
                const float want = i == L ? expected[c][0] : i == L + 1 ? expected[c][1] : 0.f;
                need(std::abs(outs[c][i] - want) < 1e-5, "routing on six channels");
            }
        // Before PLUG-84, once the host had played with its buses, a preset
        // that did not suit them was refused and the crossover kept
        // playing. PLUG-84 (jrp, 6 December 2026): it is kept, silent with
        // the reason, and saved, as the host's preset menu then shows it.
        convolver::HostState stereo_filter;
        stereo_filter.configuration =
            convolver::Configuration{48000, 2, 2, 0, {}, {}, {{{.5f}, {{0, 1}}, {{1, 1}}}}};
        MemoryStream preset;
        need(write_state(&preset, stereo_filter), "encode a stereo preset");
        need(p.setState(rewound(preset)) == kResultOk,
             "a stereo preset was refused on six settled outputs");
        const auto f = p.failure();
        need(f && f->silent && f->kind == convolver::HostFailureKind::channels,
             "the kept stereo preset gives no reason for its silence");
        MemoryStream kept;
        need(p.getState(&kept) == kResultOk, "save");
        const auto restored = read_state(rewound(kept)).configuration;
        need(restored && restored->input_channels == 2 && restored->output_channels == 2,
             "the kept stereo preset is not what is saved");
        stop_and_terminate(p);
    }
    // Audio played on six channels does not settle the stereo buses the host
    // changes to next: restored there before audio plays, the crossover is
    // kept, and plays when the host returns to six (the independent review
    // of c3dbf0d).
    HostApplication context;
    Processor p;
    require(p.initialize(&context) == kResultOk, "changed buses: initialize");
    activate_audio_buses(p);
    ProcessSetup setup{kRealtime, kSample32, 300, 48000};
    require(p.setBusArrangements(&surround, 1, &surround, 1) == kResultOk &&
                p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk,
            "changed buses: six-channel start");
    p.setProcessing(true);
    play_block(p, 6, 6, 300);
    deactivate(p);
    require(p.setBusArrangements(&stereo, 1, &stereo, 1) == kResultOk &&
                p.setActive(true) == kResultOk,
            "changed buses: stereo start");
    MemoryStream state;
    write_rewound_state(state, saved, "changed buses: encode the crossover");
    require(p.setState(&state) == kResultOk,
            "changed buses: the crossover was refused before audio played on stereo buses");
    const auto f = p.failure();
    require(f && f->silent && f->kind == convolver::HostFailureKind::channels,
            "changed buses: the kept crossover gives no reason for its silence");
    p.setActive(false);
    require(p.setBusArrangements(&surround, 1, &surround, 1) == kResultOk &&
                p.setActive(true) == kResultOk && !p.failure(),
            "changed buses: the crossover does not play on six channels again");
    p.setActive(false);
    p.terminate();
}
// PLUG-4: version-1 state records counts and an advisory output mask, no layout.
// It is "unspecified" (discrete): it must load on every arrangement with matching
// counts, whatever its mask says, and route by bus index. Stricter layout checks
// (VST3-1) must keep this test passing.
void version1_presets() {
    const std::array<SpeakerArrangement, 4> arrangements{
        SpeakerArr::k51, SpeakerArr::k60Music,
        kSpeakerL | kSpeakerR | kSpeakerC | kSpeakerLfe | kSpeakerSl | kSpeakerSr,
        kSpeakerTfl | kSpeakerTfc | kSpeakerTfr | kSpeakerTrl | kSpeakerTrc | kSpeakerTrr};
    for (const std::uint32_t mask : {0U, 0x3FU, 0x60FU})
        for (auto arrangement : arrangements) {
            HostApplication context;
            Processor p;
            require(p.initialize(&context) == kResultOk, "version-1 initialize");
            SpeakerArrangement stereo = SpeakerArr::kStereo;
            require(p.setBusArrangements(&stereo, 1, &arrangement, 1) == kResultOk,
                    "six-channel arrangement refused");
            // Output c receives input c % 2 with gain c + 1, so order is visible.
            convolver::HostState saved;
            saved.configuration = convolver::Configuration{48000, 2, 6, mask, {}, {}, {}};
            for (std::size_t c = 0; c < 6; ++c)
                saved.configuration->paths.push_back(
                    {{1}, {{c % 2, 1}}, {{c, static_cast<float>(c + 1)}}});
            MemoryStream state;
            require(write_state(&state, saved), "encode version-1 state");
            require(state.getData()[8] == 1 && state.getData()[9] == 0,
                    "state without a layout must still be written as version 1");
            require(p.setState(rewound(state)) == kResultOk, "version-1 preset rejected by layout");
            activate_audio_buses(p);
            ProcessSetup setup{kRealtime, kSample32, 300, 48000};
            activate_processing(p, setup,
                                "version-1 preset failed to activate on a matching count");
            // The output mask is advice only (VST3-1): 5.1 with back or side
            // speakers suits k51 and the side-speaker 5.1; others get a notice.
            const bool five_one = arrangement == SpeakerArr::k51 || arrangement == arrangements[2];
            require(p.notice().empty() == (mask == 0 || five_one),
                    "version-1 output mask compared wrongly with the arrangement");
            p.setProcessing(true);
            Block block(2, 6, 300);
            const auto& outs = block.out;
            block.in[0][0] = 1;
            block.in[1][1] = 1;
            require(p.process(block.data) == kResultOk, "version-1 process");
            for (std::size_t c = 0; c < 6; ++c)
                for (std::size_t i = 0; i < 300; ++i) {
                    const float want = i == L + c % 2 ? static_cast<float>(c + 1) : 0.f;
                    require(std::abs(outs[c][i] - want) < 1e-5,
                            "version-1 preset not routed by bus index");
                }
            stop_and_terminate(p);
        }
}
// VST3-1: arrangements map to WAV speaker bits directly, and a filter whose
// output mask names other speakers than the bus plays anyway, with a notice.
void speaker_arrangements() {
    require(wav_speakers(SpeakerArr::kStereo) == 0x3 && wav_speakers(SpeakerArr::k51) == 0x3F &&
                wav_speakers(SpeakerArr::k71Music) == 0x63F &&
                wav_speakers(SpeakerArr::k71Cine) == 0xFF,
            "arrangement not mapped to WAV speaker bits");
    require(wav_speakers(SpeakerArr::kMono) == 0 &&
                wav_speakers(SpeakerArr::k71CineFullRear) == 0 &&
                wav_speakers(SpeakerArr::kStereoWide) == 0 &&
                wav_speakers(SpeakerArr::kAmbi1stOrderACN) == 0 &&
                wav_speakers(SpeakerArr::k71_4) == 0x2D63F,
            "arrangement mapped wrongly to WAV speaker bits 0-17");
    HostApplication context;
    Processor p;
    SpeakerArrangement cine = SpeakerArr::k71Cine, music = SpeakerArr::k71Music;
    prepare(p, context, cine, "speaker");
    ProcessSetup setup{kRealtime, kSample32, 64, 48000};
    activate_processing(p, setup, "speaker activate");
    convolver::HostState saved;
    saved.configuration = convolver::Configuration{48000, 8, 8, 0x63F, {}, {}, {}};
    for (std::size_t c = 0; c < 8; ++c)
        saved.configuration->paths.push_back({{1}, {{c, 1}}, {{c, 1}}});
    MemoryStream state;
    write_rewound_state(state, saved, "encode 7.1 state");
    require(p.setState(&state) == kResultOk, "7.1 filter refused on 7.1 Cine");
    const auto notice = convolver::detail::advice_text(p.notice());
    require(notice.find("output 7 is filtered for the side left (SL) speaker but plays on the "
                        "front left-centre (FLC)") != std::string::npos &&
                notice.find("output 8 is filtered for the side right (SR)") != std::string::npos,
            "7.1 filter on 7.1 Cine gave no notice");
    require(p.setActive(false) == kResultOk &&
                p.setBusArrangements(&music, 1, &music, 1) == kResultOk &&
                p.setActive(true) == kResultOk && p.notice().empty(),
            "7.1 Music buses kept the notice");
    play_block(p, 8, 8, 64);
    // Changing only the arrangement keeps the host's configuration known: a
    // preset at the wrong rate is judged at once. PLUG-84: it is kept,
    // silent with the reason, rather than refused.
    require(p.setActive(false) == kResultOk &&
                p.setBusArrangements(&cine, 1, &cine, 1) == kResultOk,
            "back to 7.1 Cine buses");
    saved.configuration->sample_rate = 44100;
    MemoryStream wrong_rate;
    write_rewound_state(wrong_rate, saved, "encode 44.1 kHz state");
    require(p.setState(&wrong_rate) == kResultOk && p.failure() && p.failure()->silent &&
                p.failure()->kind == convolver::HostFailureKind::sample_rate,
            "wrong-rate preset not judged at once after an arrangement change");
    require(saved_state(p, "save after the kept preset").configuration->sample_rate == 44100,
            "the kept preset is not what is saved");
    p.terminate();
}
// JUCE-based hosts (and pluginval) call setupProcessing with placeholder values
// before restoring a project's state at its real rate. Until the plug-in has
// been activated, setupProcessing is not binding: the state is kept unjudged.
void placeholder_setup() {
    HostApplication context;
    Processor p;
    require(p.initialize(&context) == kResultOk, "placeholder initialize");
    SpeakerArrangement stereo = SpeakerArr::kStereo;
    require(p.setBusArrangements(&stereo, 1, &stereo, 1) == kResultOk, "placeholder buses");
    ProcessSetup setup{kRealtime, kSample32, 512, 44100};
    require(p.setupProcessing(setup) == kResultOk, "placeholder setup");
    convolver::HostState saved;
    saved.configuration =
        convolver::Configuration{48000, 2, 2, 0, {}, {}, {{{.5f}, {{0, 1}}, {{1, 1}}}}};
    MemoryStream state;
    write_rewound_state(state, saved, "encode 48 kHz state");
    require(p.setState(&state) == kResultOk, "state after a placeholder setup rejected");
    setup.sampleRate = 48000;
    require(p.setupProcessing(setup) == kResultOk, "real setup");
    activate_audio_buses(p);
    require(p.setActive(true) == kResultOk, "activate at the real rate");
    p.setProcessing(true);
    std::array<float, 512> left{}, right{}, out_left{}, out_right{};
    left[0] = 1;
    FloatBlock<2> buffers({left.data(), right.data()}, {out_left.data(), out_right.data()}, 512);
    auto& d = buffers.data;
    require(p.process(d) == kResultOk, "placeholder process");
    for (std::size_t i = 0; i < 512; ++i)
        require(out_left[i] == 0 && std::abs(out_right[i] - (i == L ? .5f : 0.f)) < 1e-6,
                "state restored after a placeholder setup does not play");
    // Now audio has played at that rate: a mismatch while inactive is judged
    // at once, and (PLUG-84) kept, silent with the reason.
    deactivate(p);
    saved.configuration->sample_rate = 44100;
    MemoryStream wrong;
    write_rewound_state(wrong, saved, "encode 44.1 kHz state");
    require(p.setState(&wrong) == kResultOk && p.failure() &&
                p.failure()->kind == convolver::HostFailureKind::sample_rate,
            "mismatch after audio played not judged at once while inactive");
    p.terminate();
}
// A host that stops and restarts processing during a crossfade resets the
// plug-in: a preset loaded in between plays from the first resumed sample.
void restart_mid_transition() {
    HostApplication context;
    Processor p;
    require(p.initialize(&context) == kResultOk, "restart initialize");
    SpeakerArrangement stereo = SpeakerArr::kStereo;
    require(p.setBusArrangements(&stereo, 1, &stereo, 1) == kResultOk, "restart buses");
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    require(p.setupProcessing(setup) == kResultOk, "restart setup");
    activate_audio_buses(p);
    const auto load = [&](float gain) {
        convolver::HostState saved;
        saved.configuration =
            convolver::Configuration{48000, 2, 2, 0, {}, {}, {{{gain}, {{0, 1}}, {{0, 1}}}}};
        MemoryStream state;
        write_rewound_state(state, saved, "encode restart state");
        return p.setState(&state);
    };
    require(load(1) == kResultOk, "restart first state");
    require(p.setActive(true) == kResultOk, "restart activate");
    p.setProcessing(true);
    std::array<float, 512> left{}, right{}, out_left{}, out_right{};
    left.fill(1);
    FloatBlock<2> buffers({left.data(), right.data()}, {out_left.data(), out_right.data()}, 512);
    auto& d = buffers.data;
    for (const int into : {64, 400}) { // Stop during the warm-up, then the crossfade.
        d.numSamples = 512;
        require(p.process(d) == kResultOk, "restart process");
        require(load(2) == kResultOk, "restart replacement");
        d.numSamples = into;
        require(p.process(d) == kResultOk, "restart transition");
        p.setProcessing(false);
        require(load(3) == kResultOk, "restart reload");
        p.setProcessing(true);
        d.numSamples = 512;
        require(p.process(d) == kResultOk, "restart resumed");
        for (std::size_t i = 0; i < 512; ++i)
            require(std::abs(out_left[i] - (i < L ? 0.f : 3.f)) < 1e-5 && out_right[i] == 0,
                    "preset loaded while stopped mid-transition does not play at once");
    }
    stop_and_terminate(p);
}
// A failed first load plays silence, never the unfiltered input: a wrong-rate
// preset sent to an active empty instance, and malformed state before activation.
// PLUG-42 (jrp, 21 November 2026): with nothing playing, the wrong-rate preset
// is kept rather than refused, silent, and saved as the filter, so the saved
// project still plays silence at 48 kHz.
void failed_first_loads() {
    for (const bool while_active : {true, false}) {
        HostApplication context;
        Processor p;
        SpeakerArrangement stereo = SpeakerArr::kStereo;
        prepare(p, context, stereo, "failed-load");
        ProcessSetup setup{kRealtime, kSample32, 512, 48000};
        require(p.setupProcessing(setup) == kResultOk, "failed-load setup");
        std::array<float, 512> left{}, right{}, out_left{}, out_right{};
        FloatBlock<2> buffers({left.data(), right.data()}, {out_left.data(), out_right.data()},
                              512);
        auto& d = buffers.data;
        left.fill(1);
        right.fill(1);
        if (while_active) {
            // An empty 2x2 instance plays identity until a load fails.
            require(p.setActive(true) == kResultOk, "empty activate");
            p.setProcessing(true);
            for (int k = 0; k < 2; ++k)
                require(p.process(d) == kResultOk, "empty process");
            // Accelerate's FFT is not exact, so compare with a tolerance.
            require(std::abs(out_left[511] - 1) < 1e-5 && std::abs(out_right[511] - 1) < 1e-5,
                    "empty 2x2 instance not identity");
            convolver::HostState wrong;
            wrong.configuration =
                convolver::Configuration{44100, 2, 2, 0, {}, {}, {{{1}, {{0, 1}}, {{0, 1}}}}};
            MemoryStream state;
            write_rewound_state(state, wrong, "encode wrong-rate state");
            require(p.setState(&state) == kResultOk,
                    "a wrong-rate first load refused while nothing played");
        } else {
            MemoryStream damaged;
            const std::array<unsigned char, 16> junk{16, 0, 0, 0, 1, 2,  3,  4,
                                                     5,  6, 7, 8, 9, 10, 11, 12};
            damaged.write(const_cast<unsigned char*>(junk.data()), 16, nullptr);
            require(p.setState(rewound(damaged)) != kResultOk, "malformed first state accepted");
            require(p.setActive(true) == kResultOk, "activate after a malformed first state");
            p.setProcessing(true);
        }
        for (int k = 0; k < 3; ++k) // Past any 512-frame transition.
            require(p.process(d) == kResultOk, "process after a failed first load");
        for (std::size_t i = 0; i < 512; ++i)
            require(out_left[i] == 0 && out_right[i] == 0,
                    while_active ? "failed first load while active not silent"
                                 : "malformed first state not silent");
        MemoryStream saved;
        require(p.getState(&saved) == kResultOk, "state after a failed first load");
        const auto kept = read_state(rewound(saved));
        if (while_active)
            require(kept.configuration && kept.configuration->sample_rate == 44100 && !kept.failed,
                    "a wrong-rate first load kept with nothing playing not saved as the filter");
        else
            require(!kept.configuration && kept.failed,
                    "a failed first load must be saved as failed, without the filter");
        stop_and_terminate(p);
        // Reopening that project in a fresh instance stays silent, not identity.
        Processor reopened;
        prepare(reopened, context, stereo, "reopen");
        saved.seek(0, IBStream::kIBSeekSet, nullptr);
        require(reopened.setState(&saved) == kResultOk, "saved failed load rejected on reopen");
        activate_processing(reopened, setup, "reopen activate");
        reopened.setProcessing(true);
        for (int k = 0; k < 2; ++k)
            require(reopened.process(d) == kResultOk, "reopen process");
        for (std::size_t i = 0; i < 512; ++i)
            require(out_left[i] == 0 && out_right[i] == 0, "reopened failed load plays its input");
        stop_and_terminate(reopened);
    }
}
// EDGE-4: setState() with two filters plays one from the first block, matched
// to the other, and getState() saves both; restoring the pair that plays with
// the other one chosen interrupts nothing.
void pair_state() {
    HostApplication context;
    Processor p;
    prepare(p, context, SpeakerArr::kStereo, "pair");
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    // 1 on both inputs: the frames of one call.
    const auto heard = [](Processor& playing) {
        Block block(2, 2, 512);
        for (auto& channel : block.in)
            std::fill(channel.begin(), channel.end(), 1.f);
        require(playing.process(block.data) == kResultOk, "pair process");
        return block.out[0];
    };
    const auto slot = [](std::uint32_t letter, float left, float right, std::size_t late) {
        convolver::HostSlot s;
        s.letter = letter;
        s.source = std::string(1, static_cast<char>('a' + letter)) + ".cfg";
        std::vector<float> l(late + 1), r(late + 1);
        l.back() = left;
        r.back() = right;
        s.filter = std::make_shared<const convolver::Configuration>(convolver::Configuration{
            48000, 2, 2, 0, {}, {}, {{l, {{0, 1}}, {{0, 1}}}, {r, {{1, 1}}, {{1, 1}}}}});
        return s;
    };
    convolver::HostBank bank;
    bank.playing = 1;
    bank.partner = 0;
    bank.match_levels = true;
    bank.slots = {slot(0, -.25f, .25f, 100), slot(1, 1, 1, 0)};
    convolver::HostState pair;
    pair.bank = std::make_shared<const convolver::HostBank>(bank);
    pair.preset_name = "Living room";
    ProjectStream project;
    write_rewound_state(project, pair, "encode a pair");
    require(p.setState(&project) == kResultOk, "a project with two filters was refused");
    start_processing(p, setup, "pair activate");
    const auto near = [](float value, float expected, const std::string& what) {
        require(std::abs(value - expected) < 1e-3f, what + ": plays " + std::to_string(value));
    };
    // Latency 64: matched from the first frame of the filter.
    near(heard(p).back(), .25f, "the louder of a pair");
    const auto saved = saved_state(p, "save the pair");
    require(saved.bank && saved.bank->playing == 1 && saved.bank->partner == 0u &&
                saved.bank->slots.size() == 2 && saved.preset_name == "Living room" &&
                saved.bank->slots[1].source == "b.cfg" &&
                convolver::same_configuration(*saved.bank->slots[0].filter, *bank.slots[0].filter),
            "getState does not save both filters");
    {
        // The controller reads the processor's state too, for its settings.
        Controller c;
        require(c.initialize(&context) == kResultOk &&
                    c.setComponentState(state_stream(saved, "encode for the controller").get()) ==
                        kResultOk,
                "the controller refused a state with two filters");
        c.terminate();
    }
    std::swap(bank.playing, *bank.partner);
    pair.bank = std::make_shared<const convolver::HostBank>(bank);
    require(p.setState(state_stream(pair, "encode the other").get()) == kResultOk,
            "the pair with the other filter was refused");
    // It has heard everything: over in one crossfade, with no silence.
    const auto change = heard(p);
    for (std::size_t i = 0; i + 1 < change.size(); ++i)
        require(std::abs(change[i + 1] - change[i]) < .01f, "a restore of the pair clicked");
    near(change.back(), -.25f, "the other filter of the pair");
    require(saved_state(p, "save the other").bank->playing == 0, "what plays was not saved");
    // One filter alone, as any preset holds.
    convolver::HostState plain;
    plain.configuration = *bank.slots[1].filter;
    require(p.setState(state_stream(plain, "encode one filter").get()) == kResultOk,
            "one filter after a pair was refused");
    for (int i = 0; i < 4; ++i)
        heard(p);
    near(heard(p).back(), 1, "one filter after a pair");
    require(!saved_state(p, "save one filter").bank, "one filter was saved as a pair");
    stop_and_terminate(p);
}
// EDGE-4, VST3-2: a bank of three, of `taps` taps, A at .5, B at .25 and C at 1.
convolver::HostState bank_of_three(std::size_t taps) {
    convolver::HostBank bank;
    bank.playing = 0;
    bank.partner = 1;
    std::uint32_t letter = 0;
    for (const float gain : {.5f, .25f, 1.f}) {
        convolver::HostSlot s;
        s.letter = letter++;
        s.source = std::string(1, static_cast<char>('a' + s.letter)) + ".cfg";
        std::vector<float> h(taps);
        h.front() = gain / 2;
        h.back() += gain / 2;
        s.filter = std::make_shared<const convolver::Configuration>(convolver::Configuration{
            48000, 2, 2, 0, {}, {}, {{h, {{0, 1}}, {{0, 1}}}, {h, {{1, 1}}, {{1, 1}}}}});
        bank.slots.push_back(std::move(s));
    }
    convolver::HostState state;
    state.bank = std::make_shared<const convolver::HostBank>(std::move(bank));
    return state;
}
std::string utf8(const String128 text) {
    return Steinberg::Vst::StringConvert::convert(text);
}
// Filter Slot switches at the sample the host automates it at, the same in
// every callback size and in a bounce; the filter that plays goes on at its
// full level until then and while the one chosen hears the input before. What
// getState() saves is what plays.
void filter_slot_automation() {
    constexpr std::size_t frames = 8192, taps = 2000, at = 2500, back = 6000;
    std::vector<float> first;
    for (const int32 mode : {int32{kRealtime}, int32{kOffline}})
        for (const auto callback : {std::size_t{512}, std::size_t{37}, std::size_t{4096}}) {
            HostApplication context;
            Processor p;
            prepare(p, context, SpeakerArr::kStereo, "slot automation");
            require(p.setState(state_stream(bank_of_three(taps), "encode a bank").get()) ==
                        kResultOk,
                    "a bank of three was refused");
            ProcessSetup setup{mode, kSample32, 4096, 48000};
            start_processing(p, setup, "slot automation activate");
            std::vector<float> output;
            while (output.size() < frames) {
                const auto n = std::min(callback, frames - output.size());
                Block block(2, 2, static_cast<int>(n));
                for (auto& channel : block.in)
                    std::ranges::fill(channel, 1.f);
                ParameterChanges changes;
                for (const auto& [frame, slot] : {std::pair{at, 2u}, std::pair{at + 100, 1u},
                                                  std::pair{at + 101, 2u}, std::pair{back, 0u}})
                    if (frame >= output.size() && frame < output.size() + n)
                        add_edit(changes, slot_id, normalized_slot(slot),
                                 static_cast<int32>(frame - output.size()));
                block.data.processMode = mode;
                block.data.inputParameterChanges = &changes;
                require(p.process(block.data) == kResultOk, "slot automation process");
                output.insert(output.end(), block.out[0].begin(), block.out[0].end());
            }
            require(saved_state(p, "save slot A").bank->playing == 0, "what plays is not saved");
            stop_and_terminate(p);
            if (first.empty())
                first = output;
            require(output == first, "a switch depends on the callback size or the render mode");
        }
    const auto near = [&](std::size_t frame, float expected) {
        require(std::abs(first[frame] - expected) < 1e-3f, "slot automation: frame " +
                                                               std::to_string(frame) + " plays " +
                                                               std::to_string(first[frame]));
    };
    // C needs a full tail. The input arriving during the wait counts too.
    constexpr std::size_t speed = 16, fade = 256;
    constexpr auto heard = at + 101 + (taps - 1 + speed - 1) / speed;
    near(heard - 1, .5f);
    near(back - 1, 1);
    for (std::size_t i = 0; i < fade; ++i) {
        const auto step = .5f * static_cast<float>(i + 1) / fade;
        near(heard + i, .5f + step);
        near(back + i, 1.f - step);
    }
}

// The host's own controls: the parameter's names and the program list's are the
// filters', change with them, and Filter Slot follows a project, a preset and
// the window.
void filter_slot_names() {
    using Kind = convolver::ComparisonEdit::Kind;
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    prepare_connected(context, handler, p, c, SpeakerArr::kStereo, "slot names");
    ParameterInfo info{};
    require(c.getParameterInfo(4, info) == kResultOk && info.id == slot_id && info.stepCount == 7 &&
                info.defaultNormalizedValue == 0 &&
                info.flags == (ParameterInfo::kCanAutomate | ParameterInfo::kIsList |
                               ParameterInfo::kIsProgramChange) &&
                info.unitId == kRootUnitId,
            "Filter Slot's parameter");
    FUnknownPtr<IUnitInfo> units(static_cast<IEditController*>(&c));
    UnitInfo root{};
    ProgramListInfo list{};
    require(units && units->getUnitCount() == 1 && units->getUnitInfo(0, root) == kResultTrue &&
                root.id == kRootUnitId && root.programListId == filter_bank_id &&
                units->getProgramListCount() == 1 &&
                units->getProgramListInfo(0, list) == kResultTrue && list.id == filter_bank_id &&
                list.programCount == 8 && utf8(list.name) == "Filter Bank",
            "the program list");
    const auto names = [&](std::uint32_t slot, const std::string& expected) {
        String128 program{}, value{};
        ParamValue back = -1;
        require(units->getProgramName(filter_bank_id, static_cast<int32>(slot), program) ==
                        kResultTrue &&
                    c.getParamStringByValue(slot_id, normalized_slot(slot), value) == kResultOk &&
                    utf8(program) == expected && utf8(value) == expected &&
                    c.getParamValueByString(slot_id, value, back) == kResultOk &&
                    filter_slot(back) == slot,
                "slot " + std::to_string(slot) + " is called " + utf8(program) + " and " +
                    utf8(value));
        TChar typed[]{u' ', u' ', static_cast<TChar>(u'a' + slot), 0};
        require(c.getParamValueByString(slot_id, typed, back) == kResultOk &&
                    filter_slot(back) == slot,
                "a slot typed after spaces");
    };
    names(0, "A · (empty)");
    String128 none{};
    require(units->getProgramName(filter_bank_id, 8, none) != kResultTrue &&
                units->getProgramName(filter_bank_id + 1, 0, none) != kResultTrue,
            "a program that is not there");
    const auto shown_slot = [&] { return filter_slot(c.getParamNormalized(slot_id)); };
    auto project = bank_of_three(1);
    const auto restore = [&](std::uint32_t playing) {
        convolver::HostBank bank = *project.bank;
        bank.playing = playing;
        bank.partner = playing ? 0 : 1;
        project.bank = std::make_shared<const convolver::HostBank>(std::move(bank));
        const auto stream = state_stream(project, "encode a bank");
        require(p.setState(stream.get()) == kResultOk &&
                    c.setComponentState(rewound(*stream)) == kResultOk,
                "restoring a bank");
    };
    restore(2);
    require(shown_slot() == 2, "Filter Slot does not follow the project");
    names(2, "C · c.cfg");
    names(3, "D · (empty)");
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    start_processing(p, setup, "slot names activate");
    const auto play = [&](std::optional<std::uint32_t> slot) {
        ParameterChanges changes;
        if (slot) {
            add_edit(changes, slot_id, normalized_slot(*slot));
            require(c.setParamNormalized(slot_id, normalized_slot(*slot)) == kResultOk, "a slot");
        }
        float last = 0;
        for (int i = 0; i < 4; ++i) {
            Block block(2, 2, 512);
            for (auto& channel : block.in)
                std::ranges::fill(channel, 1.f);
            if (!i)
                block.data.inputParameterChanges = &changes;
            require(p.process(block.data) == kResultOk, "slot names process");
            last = block.out[0].back();
        }
        return last;
    };
    const auto now = [&] { return shown(c.report()); };
    require(play({}) == 1 && now().comparison.active, "the project's slot plays");
    require(play(1) == .25f && shown_slot() == 1 && saved_state(p, "save").bank->playing == 1,
            "the host's slot");
    // An empty one leaves what plays, and the window says why.
    require(play(5) == .25f && shown_slot() == 5 &&
                contains(now().note, "Filter Slot chose F, which is empty; B plays"),
            "an empty slot: " + now().note);
    // The window's choice moves the host's control, as one edit.
    handler.edits.clear();
    require(
        c.edit_comparison({.kind = Kind::play, .letter = 0, .filters = now().comparison.filters})
                .empty() &&
            shown_slot() == 0 &&
            std::ranges::any_of(handler.edits,
                                [](const Handler::Edit& e) {
                                    return e.id == slot_id && e.kind == 'p' && e.value == 0;
                                }),
        "the host is not told of the window's choice");
    require(play({}) == .5f && !contains(now().note, "Filter Slot"), "the window's slot");
    // A project opened over it, while it plays.
    restore(1);
    require(shown_slot() == 1 && play({}) == .25f && shown_slot() == 1,
            "a project restored while it plays");
    // No filter, refused while Never play unfiltered sound is on: turned off in
    // the window, the host's control goes back to what plays.
    auto guarded = project;
    auto with_none = *project.bank;
    with_none.playing = 0;
    with_none.partner = 1;
    with_none.slots[1] = {};
    with_none.slots[1].letter = 1;
    with_none.slots[1].kind = convolver::HostSlotHead::Kind::no_filter;
    guarded.bank = std::make_shared<const convolver::HostBank>(std::move(with_none));
    guarded.never_unfiltered = true;
    const auto stream = state_stream(guarded, "encode a bank with No filter");
    require(p.setState(stream.get()) == kResultOk &&
                c.setComponentState(rewound(*stream)) == kResultOk && play({}) == .5f,
            "restoring a bank with No filter");
    require(play(1) == .5f && shown_slot() == 1 &&
                contains(now().note, "but Never play unfiltered sound is on; A plays"),
            "No filter: " + now().note);
    require(c.edit_outputs({convolver::OutputEdit::Kind::protect, 0, false}).empty() &&
                shown_slot() == 0 && play({}) == .5f && !contains(now().note, "Filter Slot"),
            "the box turned off");
    require(play(1) == 1 && shown_slot() == 1, "No filter with the box off");
    // One opened while nothing plays has its own slot, not the host's last.
    require(play(2) == 1, "the host's slot before a stop");
    deactivate(p);
    restore(0);
    require(shown_slot() == 0 && saved_state(p, "save stopped").bank->playing == 0,
            "a project restored while stopped");
    start_processing(p, setup, "slot names activate again");
    require(play({}) == .5f, "a project restored while stopped plays another slot");
    deactivate(p);
    disconnect_and_terminate(p, c);
}

// A project opened while another plays, and a slot the host chooses in its next
// block: what plays keeps its own Gain until the filter chosen is heard.
void filter_slot_after_a_project() {
    const auto project = [](float scale, double gain_db) {
        auto s = bank_of_three(24000);
        convolver::HostBank bank = *s.bank;
        for (auto& slot : bank.slots) {
            auto c = *slot.filter;
            for (auto& path : c.paths)
                for (auto& tap : path.impulse)
                    tap *= scale;
            slot.filter = std::make_shared<const convolver::Configuration>(std::move(c));
        }
        s.bank = std::make_shared<const convolver::HostBank>(std::move(bank));
        s.settings.emplace().gain_db = gain_db;
        return s;
    };
    for (const bool choose : {false, true}) {
        HostApplication context;
        Processor p;
        prepare(p, context, SpeakerArr::kStereo, "slot after a project");
        const auto restore = [&](const convolver::HostState& s) {
            require(p.setState(state_stream(s, "encode a bank").get()) == kResultOk, "a project");
        };
        restore(project(2, -20));
        ProcessSetup setup{kRealtime, kSample32, 512, 48000};
        start_processing(p, setup, "slot after a project activate");
        // The loudest and the last frame for 1 on both inputs.
        const auto play = [&](std::optional<std::uint32_t> slot) {
            ParameterChanges changes;
            if (slot)
                add_edit(changes, slot_id, normalized_slot(*slot));
            std::pair<float, float> heard{};
            Block block(2, 2, 512);
            for (auto& channel : block.in)
                channel.assign(channel.size(), 1.f);
            for (int i = 0; i < 150; ++i) {
                block.data.inputParameterChanges = i ? nullptr : &changes;
                require(p.process(block.data) == kResultOk, "slot after a project process");
                heard = {std::max(heard.first, *std::ranges::max_element(block.out[0])),
                         block.out[0].back()};
            }
            return heard;
        };
        const auto near = [](float got, float expected) {
            return std::abs(got - expected) < 1e-3f;
        };
        require(near(play({}).second, .1f), "the first project");
        restore(project(.2f, 0));
        const auto [most, last] = play(choose ? std::optional(2u) : std::nullopt);
        require(near(last, choose ? .2f : .1f) && most < .201f,
                "after a project: " + std::to_string(most) + " at most, then " +
                    std::to_string(last));
        stop_and_terminate(p);
    }
}

// EDGE-20: a project keeps the speaker settings and "Never play unfiltered
// sound": setState() plays them, getState() saves them in state version 7, and
// the controller reads that state. A preset without them leaves the instance's
// alone, and a project without them starts afresh.
void output_settings_state() {
    HostApplication context;
    Processor p;
    prepare(p, context, SpeakerArr::kStereo, "output settings");
    ProcessSetup setup{kRealtime, kSample32, 64, 48000};
    start_processing(p, setup, "output settings activate");
    // The last frame for 1 on both inputs, past any transition.
    const auto heard = [](Processor& playing) {
        Block block(2, 2, 64);
        for (auto& channel : block.in)
            std::fill(channel.begin(), channel.end(), 1.f);
        for (int k = 0; k < 100; ++k)
            require(playing.process(block.data) == kResultOk, "output settings process");
        return std::array{block.out[0].back(), block.out[1].back()};
    };
    const auto near = [](const std::array<float, 2>& got, float left, float right,
                         const std::string& what) {
        require(std::abs(got[0] - left) < 1e-4f && std::abs(got[1] - right) < 1e-4f,
                what + ": plays " + std::to_string(got[0]) + " and " + std::to_string(got[1]));
    };
    const auto version = [](Processor& from) {
        const auto bytes = convolver::encode_host_state(saved_state(from, "output settings save"));
        return std::to_integer<int>(bytes.at(4));
    };
    convolver::HostState plain;
    plain.configuration = convolver::Configuration{
        48000, 2, 2, 0, {}, {}, {{{.5f}, {{0, 1}}, {{0, 1}}}, {{.5f}, {{1, 1}}, {{1, 1}}}}};
    auto speakers = plain;
    speakers.outputs = {{"Woofer", -20, 0, true, false}, {"Tweeter", 0, 0, false, true}};
    speakers.never_unfiltered = true;
    require(p.setState(state_stream(speakers, "encode output settings").get()) == kResultOk,
            "a state with output settings was refused");
    near(heard(p), -.05f, 0, "trimmed, inverted and muted");
    const auto saved = saved_state(p, "save output settings");
    require(saved.outputs == speakers.outputs && saved.never_unfiltered == true && version(p) == 7,
            "getState does not save the output settings in version 7");
    {
        // The controller reads the processor's state too, for its settings.
        Controller c;
        require(c.initialize(&context) == kResultOk &&
                    c.setComponentState(state_stream(saved, "encode for the controller").get()) ==
                        kResultOk,
                "the controller refused a state with output settings");
        c.terminate();
    }
    // Bypass has no unfiltered signal to play.
    ParameterChanges bypass;
    add_edit(bypass, bypass_id, 1);
    require(flush_changes(p, &bypass) == kResultOk, "output settings bypass");
    near(heard(p), 0, 0, "bypassed under Never play unfiltered sound");
    // A preset without output settings (its own Bypass is off).
    require(p.setState(state_stream(plain, "encode a plain preset").get()) == kResultOk,
            "a preset without output settings was refused");
    near(heard(p), -.05f, 0, "a preset without output settings");
    require(saved_state(p, "save after the preset").outputs == speakers.outputs,
            "a preset without output settings changed the instance's");
    // A project the host says it is opening.
    ProjectStream project;
    write_rewound_state(project, plain, "encode a plain project");
    require(p.setState(&project) == kResultOk, "a project without output settings was refused");
    near(heard(p), .5f, .5f, "a project without output settings");
    require(!saved_state(p, "save after the project").outputs &&
                !saved_state(p, "save after the project").never_unfiltered && version(p) < 7,
            "a project without output settings kept those from before it");
    stop_and_terminate(p);
    // The box in a project with no filter: silent from the first frame.
    Processor empty;
    prepare(empty, context, SpeakerArr::kStereo, "protected and empty");
    convolver::HostState no_filter;
    no_filter.never_unfiltered = true;
    require(empty.setState(state_stream(no_filter, "encode the box alone").get()) == kResultOk,
            "a state with only Never play unfiltered sound was refused");
    start_processing(empty, setup, "protected and empty activate");
    Block first(2, 2, 64);
    for (auto& channel : first.in)
        std::fill(channel.begin(), channel.end(), 1.f);
    require(empty.process(first.data) == kResultOk, "protected and empty process");
    for (const auto& channel : first.out)
        require(std::all_of(channel.begin(), channel.end(), [](float v) { return v == 0; }),
                "an empty instance plays its input under Never play unfiltered sound");
    require(saved_state(empty, "save the box alone").never_unfiltered == true,
            "an empty instance does not save Never play unfiltered sound");
    stop_and_terminate(empty);
}
// PLUG-8: every rejected setState and every mismatch found at activation keeps
// a structured reason, which the tests read even though VST3 cannot show it.
void failure_records() {
    using convolver::HostFailureKind;
    HostApplication context;
    Processor p;
    prepare(p, context, SpeakerArr::kStereo, "failure-record");
    ProcessSetup setup{kRealtime, kSample32, 64, 48000};
    activate_processing(p, setup, "failure-record activate");
    play_block(p, 2, 2, 64);
    require(!p.failure(), "empty instance has a failure");
    const auto stream = [](const convolver::HostState& s) {
        return state_stream(s, "encode failure-record state");
    };
    convolver::HostState good;
    good.configuration =
        convolver::Configuration{48000, 2, 2, 0, {}, {}, {{{.5f}, {{0, 1}}, {{1, 1}}}}};
    auto wrong = good;
    wrong.configuration->sample_rate = 44100;
    // PLUG-42: with nothing playing, the wrong-rate state is kept, silent,
    // with the reason, rather than refused.
    require(p.setState(stream(wrong).get()) == kResultOk, "wrong-rate state refused");
    auto f = p.failure();
    require(f && f->kind == HostFailureKind::sample_rate && f->request.number == 1 && f->silent &&
                f->sample_rate == 44100 && f->message.problem.find("44100 Hz") != std::string::npos,
            "wrong-rate first load not recorded");
    require(p.setState(stream(good).get()) == kResultOk && !p.failure(),
            "a good state did not replace the kept one");
    MemoryStream damaged;
    const std::array<unsigned char, 16> junk{12, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
    damaged.write(const_cast<unsigned char*>(junk.data()), 16, nullptr);
    damaged.seek(0, IBStream::kIBSeekSet, nullptr);
    require(p.setState(&damaged) == kResultFalse, "damaged state accepted");
    f = p.failure();
    require(f && f->kind == HostFailureKind::state_unreadable && f->request.number == 3,
            "damaged state not recorded");
    MemoryStream newer;
    const std::array<unsigned char, 16> v9{12, 0, 0, 0, 0x43, 0x4e, 0x56, 0x53,
                                           9,  0, 0, 0, 0,    0,    0,    0};
    newer.write(const_cast<unsigned char*>(v9.data()), 16, nullptr);
    newer.seek(0, IBStream::kIBSeekSet, nullptr);
    require(p.setState(&newer) == kResultFalse, "newer state accepted");
    f = p.failure();
    require(f && f->kind == HostFailureKind::state_newer && f->request.number == 4 &&
                f->message.problem.find("newer version of Convolver") != std::string::npos,
            "newer state not recorded");
    require(p.setState(stream(good).get()) == kResultOk && !p.failure(),
            "a good state did not clear the failure");
    // A failed replacement keeps the working filter and says so (PLUG-84:
    // restored state is refused only for itself, here for more inputs than
    // this plug-in takes).
    auto crossover = good;
    crossover.configuration->input_channels = 17;
    require(p.setState(stream(crossover).get()) == kResultFalse, "17-input state accepted");
    f = p.failure();
    require(f && f->kind == HostFailureKind::channels && f->request.number == 6 && !f->silent,
            "failed replacement not recorded");
    // Reactivating at another rate: the kept filter does not suit, so silence,
    // with the reason belonging to the request that supplied it (5).
    require(p.setActive(false) == kResultOk, "failure-record deactivate");
    setup.sampleRate = 44100;
    activate_processing(p, setup, "activate at 44.1 kHz");
    f = p.failure();
    require(f && f->kind == HostFailureKind::sample_rate && f->request.number == 5 && f->silent &&
                f->message.problem.find("the saved filter is for 48000 Hz") == 0,
            "mismatch at activation not recorded");
    require(p.setActive(false) == kResultOk, "failure-record deactivate again");
    setup.sampleRate = 48000;
    activate_processing(p, setup, "activate at 48 kHz again");
    f = p.failure();
    require(f && f->request.number == 6, "activation failure kept, or request 6's failure lost");
    p.setActive(false);
    p.terminate();
}
// This process's Convolver log, chosen once in main() (CI-28).
std::filesystem::path process_log;
// VST3-9: a host rate that is not a whole number of hertz (48000/1.001, a
// pull-down rate) is accepted, and matched strictly: no filter suits it, so
// the plug-in keeps its filter, plays silence (bypass too, PLUG-84),
// names both rates, and plays the filter again when the host returns to its
// rate. Only floating-point rounding of a whole rate counts as that rate.
void fractional_rates() {
    const convolver::test_log::LogSince log(process_log);
    const auto logged = [&](const std::string& part) {
        return log.text().find(part) != std::string::npos;
    };
    HostApplication context;
    Processor p;
    prepare(p, context, SpeakerArr::kStereo, "fractional");
    // Rates that are not finite, or outside 1 to 768000 Hz, are refused.
    const std::array<double, 6> invalid{std::numeric_limits<double>::quiet_NaN(),
                                        std::numeric_limits<double>::infinity(),
                                        -48000.0,
                                        0.0,
                                        0.999,
                                        convolver::max_sample_rate + 0.5};
    for (const double rate : invalid) {
        ProcessSetup bad{kRealtime, kSample32, 512, rate};
        require(p.setupProcessing(bad) == kInvalidArgument, "an invalid rate accepted");
    }
    // A project opening at a pull-down rate: the state arrives first.
    convolver::HostState saved;
    saved.configuration = convolver::Configuration{
        48000, 2, 2, 0, {}, {}, {{{1}, {{0, 1}}, {{0, 1}}}, {{1}, {{1, 1}}, {{1, 1}}}}};
    MemoryStream state;
    write_rewound_state(state, saved, "encode fractional-rate state");
    require(p.setState(&state) == kResultOk, "state before setup refused");
    const double pulldown = 48000 / 1.001;
    ProcessSetup setup{kRealtime, kSample32, 512, pulldown};
    activate_processing(p, setup, "a fractional rate refused");
    auto f = p.failure();
    require(f && f->kind == convolver::HostFailureKind::sample_rate && f->silent &&
                f->message.problem ==
                    "the saved filter is for 48000 Hz, and the host runs at 47952.04795 Hz" &&
                f->message.fix == "Set the host's project or audio device to 48000 Hz. The host "
                                  "may play at a different rate from the one it exports at." &&
                f->message.cause.find("whole number of hertz") != std::string::npos,
            "fractional rate mismatch not explained with both rates");
    require(logged("Started at 47952.04795 Hz, 2 in, 2 out"), "fractional rate not logged");
    // Silence, with bypass on too (PLUG-84, jrp, 6 December 2026: a kept
    // filter that does not suit the host has no dry signal).
    p.setProcessing(true);
    std::array<float, 512> left{}, right{}, out_left{}, out_right{};
    left.fill(1);
    right.fill(-1);
    FloatBlock<2> buffers({left.data(), right.data()}, {out_left.data(), out_right.data()}, 512);
    auto& d = buffers.data;
    const auto play = [&](int calls, std::optional<bool> bypass = {}) {
        ParameterChanges changes;
        if (bypass)
            add_edit(changes, bypass_id, *bypass ? 1 : 0);
        d.inputParameterChanges = &changes;
        for (int k = 0; k < calls; ++k) {
            require(p.process(d) == kResultOk, "fractional-rate process");
            d.inputParameterChanges = nullptr;
        }
    };
    // Exactly, for silence; within float rounding, for a filtered signal.
    const auto all = [&](float l, float r) {
        const auto near = [](float value) {
            return [value](float x) { return value == 0 ? x == 0 : std::abs(x - value) <= 1e-5f; };
        };
        return std::all_of(out_left.begin(), out_left.end(), near(l)) &&
               std::all_of(out_right.begin(), out_right.end(), near(r));
    };
    play(2);
    require(all(0, 0), "a fractional rate played the filter");
    play(3, true);
    require(all(0, 0), "bypass at a fractional rate plays the input");
    play(1, false);
    play(2);
    require(all(0, 0), "not silent again after bypass");
    require(saved_state(p, "save at a fractional rate").configuration->sample_rate == 48000,
            "the filter was not kept at a fractional rate");
    // A replacement at the fractional rate: no filter plays there, so it is
    // kept rather than refused (PLUG-42), silent with the reason.
    MemoryStream again;
    write_rewound_state(again, saved, "encode again");
    require(p.setState(&again) == kResultOk && p.failure() && p.failure()->silent &&
                p.failure()->message.problem.find("runs at 47952.04795 Hz") != std::string::npos,
            "a replacement at a fractional rate not kept silent with the reason");
    p.setProcessing(false);
    require(p.setActive(false) == kResultOk, "fractional deactivate");
    // Proposed at the whole part after running at the fractional rate: the
    // host's rate is not known again until activation, so state for another
    // rate is kept to be checked then, as at any proposed rate.
    setup.sampleRate = 47952;
    MemoryStream proposed;
    write_rewound_state(proposed, saved, "encode proposed");
    require(p.setupProcessing(setup) == kResultOk && p.setState(&proposed) == kResultOk,
            "the whole part taken as the fractional rate already known");
    // Another fractional rate is a change of rate too.
    setup.sampleRate = 44100 / 1.001;
    require(p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk &&
                p.failure() &&
                p.failure()->message.problem.find("runs at 44055.94406 Hz") != std::string::npos,
            "a second fractional rate not explained");
    require(p.setActive(false) == kResultOk, "second fractional deactivate");
    // Back at the filter's rate, give or take floating-point rounding: the
    // filter plays again.
    setup.sampleRate = std::nextafter(48000.0, 49000.0);
    activate_processing(p, setup, "the filter's rate refused");
    f = p.failure();
    require(!f || !f->silent, "the filter's rate did not bring the filter back");
    require(logged("Started at 48000 Hz, 2 in, 2 out"), "a rounded rate not logged as 48000 Hz");
    p.setProcessing(true);
    play(2);
    require(all(1, -1), "the filter does not play at its rate again");
    p.setProcessing(false);
    require(p.setActive(false) == kResultOk, "recovered deactivate");
    // A rate a thousandth of a hertz away is another rate.
    setup.sampleRate = 48000.001;
    require(p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk &&
                p.failure() && p.failure()->silent &&
                p.failure()->message.problem.find("runs at 48000.001 Hz") != std::string::npos,
            "a nearby rate treated as the filter's");
    p.setActive(false);
    p.terminate();
}
// PLUG-42 (jrp, 21 November 2026), jrp's two tests through VST3. Ardour 8.4
// restarts the plug-in with the outputs set in Pin Connections a little after
// they are set, and a preset loaded in between met the old stereo buses while
// the host played. It is kept, saved as the filter, and plays once the host
// restarts the plug-in with buses that suit it. PLUG-84 (jrp, 6 December
// 2026): so also with a filter playing, as restored state is never refused
// for the host's settings; before PLUG-84 it was refused there, and the
// refusal of a file chosen in the window while a filter plays is what keeps
// that rule (native.host kept_unless_one_plays, and this file's report case,
// "a wrong-rate file accepted").
void kept_until_channels_fit() {
    const convolver::test_log::LogSince log(process_log);
    const auto state_of = [](const convolver::Configuration& c) {
        convolver::HostState s;
        s.configuration = c;
        return state_stream(s, "encode state");
    };
    const auto saved_outputs = [](Processor& p) {
        const auto state = saved_state(p, "save");
        return state.configuration && !state.failed ? state.configuration->output_channels : 0;
    };
    // One block of ones in, the outputs' last samples out.
    const auto play_ones = [](Processor& p, int channels) {
        Block block(channels, channels, 512);
        for (auto& c : block.in)
            std::fill(c.begin(), c.end(), 1.f);
        for (int k = 0; k < 3; ++k) // Past the latency and any transition.
            require(p.process(block.data) == kResultOk, "process");
        return block.out[0][511];
    };
    const convolver::Configuration mono{48000, 1, 1, 0, {}, {}, {{{.5f}, {{0, 1}}, {{0, 1}}}}};
    const convolver::Configuration stereo_filter{
        48000, 2, 2, 0, {}, {}, {{{.25f}, {{0, 1}}, {{0, 1}}}, {{.25f}, {{1, 1}}, {{1, 1}}}}};
    SpeakerArrangement stereo = SpeakerArr::kStereo;
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    const auto restart_with = [&](Processor& p, SpeakerArrangement& buses) {
        deactivate(p);
        require(p.setBusArrangements(&buses, 1, &buses, 1) == kResultOk, "new buses");
        require(p.setActive(true) == kResultOk, "restart");
        p.setProcessing(true);
    };
    // EDGE-3: a mono filter plays on each channel of stereo buses, so the
    // filter that does not suit is a stereo one on mono buses.
    for (const bool working : {false, true}) {
        HostApplication context;
        Processor p;
        prepare(p, context, SpeakerArr::kMono, "mono");
        start_processing(p, setup, "start");
        if (working)
            require(p.setState(state_of(mono).get()) == kResultOk, "the working filter");
        play_block(p, 1, 1, 512); // The host plays with mono buses.
        if (!working) {
            // 1. Nothing plays: the stereo preset waits, saved as the filter.
            require(p.setState(state_of(stereo_filter).get()) == kResultOk,
                    "a stereo preset refused with nothing playing");
            require(contains(p.status().text, "Silent, waiting for 2 in, 2 out"),
                    ("kept stereo preset: " + p.status().text).c_str());
            require(contains(log.text(), "Convolver keeps a restored project or preset whatever "
                                         "the host's audio settings"),
                    "the log does not say the kept preset waits");
            require(saved_outputs(p) == 2, "the kept preset not saved as the filter");
            restart_with(p, stereo);
            require(std::abs(play_ones(p, 2) - .25f) < 1e-5,
                    "the kept preset does not play once the buses suit it");
            require(contains(p.status().text, "Filter loaded"),
                    ("stereo buses: " + p.status().text).c_str());
        } else {
            // 2. A filter plays: the stereo preset is kept all the same,
            // silent on the mono buses, saved, and plays once they suit it.
            require(p.setState(state_of(stereo_filter).get()) == kResultOk,
                    "a stereo preset refused while a mono filter played");
            require(contains(p.status().text, "Silent, waiting for 2 in, 2 out"),
                    ("kept over a playing filter: " + p.status().text).c_str());
            require(play_ones(p, 1) == 0 && saved_outputs(p) == 2,
                    "the kept preset not silent and saved");
            restart_with(p, stereo);
            require(std::abs(play_ones(p, 2) - .25f) < 1e-5 && saved_outputs(p) == 2,
                    "the kept preset does not play once the buses suit it");
        }
        stop_and_terminate(p);
    }
}
// PLUG-130: a project saved before, bypassed and at Mix 50%, with a stereo
// two-way crossover laid out as 4 in, 4 out, tweeters on outputs 1 and 2. It
// reopens as saved, but the full-range inputs 1 and 2 never reach them.
void reopened_equal_count_crossover() {
    HostApplication context;
    Processor p;
    prepare(p, context, SpeakerArr::k40Music, "4x4 crossover");
    convolver::HostState saved;
    saved.configuration = convolver::Configuration{48000, 4, 4, 0, {}, {}, {}};
    // Constant input 1: the tweeters' taps cancel, the woofers' sum to 1.
    for (std::size_t o = 0; o < 4; ++o)
        saved.configuration->paths.push_back(
            {o < 2 ? std::vector<float>{.5f, -.5f} : std::vector<float>{.5f, .5f},
             {{o % 2, 1}},
             {{o, 1}}});
    saved.settings = convolver::HostSettings{0, .5, 0};
    saved.bypass = true;
    require(p.setState(state_stream(saved, "4x4 crossover state").get()) == kResultOk,
            "4x4 crossover restore");
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    start_processing(p, setup, "4x4 crossover activate");
    Block block(4, 4, 512);
    auto& d = block.data;
    for (std::size_t c = 0; c < 2; ++c)
        std::fill(block.in[c].begin(), block.in[c].end(), 1.f);
    const auto plays = [&](float woofers, const std::string& what) {
        // The filter's first frame has no history to cancel, so skip a block.
        for (int k = 0; k < 2; ++k) {
            require(p.process(d) == kResultOk, what);
            d.inputParameterChanges = nullptr;
        }
        for (std::size_t c = 0; c < 4; ++c)
            require(std::ranges::all_of(block.out[c],
                                        [&](float v) { return v == (c < 2 ? 0 : woofers); }),
                    what + ": output " + std::to_string(c + 1) + " plays " +
                        std::to_string(block.out[c].back()));
    };
    plays(0, "a crossover reopened bypassed");
    require(p.status().text == "Bypassed: silent, as not every output is fed by its own input.",
            "Status: " + p.status().text);
    const auto again = saved_state(p, "4x4 crossover saved again");
    require(again.bypass && again.settings && again.settings->mix == .5 &&
                again.configuration->input_channels == 4,
            "the reopened project's bypass, Mix or filter changed");
    ParameterChanges on;
    add_edit(on, bypass_id, 0);
    d.inputParameterChanges = &on;
    plays(1, "bypass off at Mix 50%");
    ParameterChanges automated;
    add_edit(automated, mix_id, 0, 100);
    d.inputParameterChanges = &automated;
    plays(1, "Mix automated to 0%");
    stop_and_terminate(p);
}
// PLUG-39 step 4: with bypass on, the log lines say what bypass plays, not
// the filter: the start line, a refused replacement, and restored state
// kept until it suits the host (Processor::install()).
void bypassed_log_lines() {
    const convolver::test_log::LogSince log(process_log);
    const auto logged = [&](const char* part) {
        return log.text().find(part) != std::string::npos;
    };
    HostApplication context;
    Processor p;
    prepare(p, context, SpeakerArr::kStereo, "bypassed log");
    const auto stream = [](const convolver::HostState& s) {
        return state_stream(s, "encode bypassed log state");
    };
    convolver::HostState good;
    good.configuration = convolver::Configuration{
        48000, 2, 2, 0, {}, {}, {{{.5f}, {{0, 1}}, {{0, 1}}}, {{.5f}, {{1, 1}}, {{1, 1}}}}};
    auto wrong = good;
    wrong.configuration->sample_rate = 44100;
    require(p.setState(stream(good).get()) == kResultOk, "bypassed log filter");
    ProcessSetup setup{kRealtime, kSample32, 64, 48000};
    activate_processing(p, setup, "bypassed log activate");
    ParameterChanges on;
    add_edit(on, bypass_id, 1);
    require(flush_changes(p, &on) == kResultOk, "bypassed log bypass");
    play_block(p, 2, 2, 64);
    // A replacement refused while bypassed (here, a filter with more
    // channels than this plug-in takes; PLUG-84 keeps restored state that
    // only does not suit the host).
    auto too_wide = good;
    too_wide.configuration->input_channels = 17;
    require(p.setState(stream(too_wide).get()) == kResultFalse &&
                logged("Not loaded; the previous filter is kept (bypass is on): the filter has "
                       "17 inputs"),
            "a refused replacement while bypassed is logged as playing");
    require(p.setActive(false) == kResultOk && p.setActive(true) == kResultOk &&
                logged("blocks of up to 64 frames. Bypass is on: the input plays unfiltered. "
                       "Loaded: "),
            "a start while bypassed is logged as playing the filter");
    // Another rate: restored state that does not suit is kept until it
    // does, with the bypass it was saved with (step 1b), which plays silence
    // there (PLUG-84).
    setup.sampleRate = 96000;
    require(p.setActive(false) == kResultOk && p.setupProcessing(setup) == kResultOk &&
                p.setActive(true) == kResultOk,
            "bypassed log second activation");
    auto kept = wrong;
    kept.bypass = true;
    require(
        p.setState(stream(kept).get()) == kResultOk &&
            logged("so Convolver keeps it until they do. Bypass is on: the outputs are silent."),
        "a kept filter while bypassed is logged as playing");
    p.setActive(false);
    p.terminate();
}
// DIAG-1: the Status parameter shows each failure in one line, and the
// Convolver log holds the full explanation.
void status_and_log() {
    // CI-28: the process's own log (main), read from where it ended, so a
    // crash here keeps what the case logged.
    const convolver::test_log::LogSince log(process_log);
    const auto log_text = [&] { return log.text(); };
    HostApplication context;
    Processor p;
    Controller c;
    // CI-6: the Convolver log names the SDK the plug-in was built with.
    // DIAG-49: and says that a commit it names is the SDK's, not Convolver's.
    const auto session = convolver::execution_line();
    require(contains(session, ", built with VST3 SDK ") && !contains(session, ", commit "),
            "SDK missing from the Convolver log's session line, or its commit not the SDK's: " +
                session);
    require(p.initialize(&context) == kResultOk && c.initialize(&context) == kResultOk,
            "status initialize");
    ParameterInfo info{};
    require(c.getParameterCount() == 10 && c.getParameterInfo(9, info) == kResultOk &&
                info.id == status_id && (info.flags & ParameterInfo::kIsReadOnly) &&
                (info.flags & ParameterInfo::kIsList) &&
                !(info.flags & ParameterInfo::kCanAutomate) && info.stepCount == 7,
            "Status parameter not read-only list"); // DIAG-40: eight values, Silent last.
    // The text the host shows for the parameter's current value.
    const auto shown = [&] {
        String128 text{};
        require(c.getParamStringByValue(status_id, c.getParamNormalized(status_id), text) ==
                    kResultOk,
                "status text");
        std::string ascii;
        for (int i = 0; text[i]; ++i)
            ascii += static_cast<char>(text[i]);
        return ascii;
    };
    const auto status = status_reader(c);
    require(connect_pair(p, c), "status connect");
    // PLUG-33: where the window chooses filter files (macOS and Windows),
    // Status names that first; elsewhere only the preset route exists.
    require(shown() == (convolver::vst3::has_editor()
                            ? "No filter loaded. Choose a filter or load a Convolver preset."
                            : "No filter loaded. Load a Convolver preset.") &&
                status() == convolver::HostStatus::no_filter,
            "status before activation");
    // ROBUST-18: the current value as a float-keeping host passes it back
    // reads as the explanation too, not as the value's name.
    {
        String128 text{};
        const auto as_float =
            static_cast<ParamValue>(static_cast<float>(c.getParamNormalized(status_id)));
        std::string ascii;
        if (c.getParamStringByValue(status_id, as_float, text) == kResultOk)
            for (int i = 0; text[i]; ++i)
                ascii += static_cast<char>(text[i]);
        require(as_float != c.getParamNormalized(status_id) && ascii == shown(),
                "the current status, rounded to float, read as its name: " + ascii);
    }
    // Other values read as their names (a host asking how a value would read).
    String128 name{};
    require(c.getParamStringByValue(status_id, 0, name) == kResultOk && name[0] == 'A' &&
                name[1] == 'c',
            "status value names");
    SpeakerArrangement stereo = SpeakerArr::kStereo;
    // DIAG-1: refused host settings are logged with the reason; a refused
    // layout only once per instance, as hosts try one after another.
    SpeakerArrangement oversized_layout = (SpeakerArrangement(1) << 17) - 1;
    require(p.setBusArrangements(&oversized_layout, 1, &stereo, 1) == kResultFalse &&
                p.setBusArrangements(&stereo, 1, &oversized_layout, 1) == kResultFalse,
            "status 17 channels accepted");
    const auto count = [](const std::string& text, const char* part) {
        std::size_t n = 0;
        for (auto at = text.find(part); at != std::string::npos; at = text.find(part, at + 1))
            ++n;
        return n;
    };
    // DIAG-11: a declined offer reads as an offer, not a failure, and says
    // where the layout in use is given.
    require(contains(log_text(), "The host offered 17 input and 2 output channels; Convolver "
                                 "takes 1 to 16 of each, so it declined. For a filter with more "
                                 "than 16 channels, use the command-line tool. Hosts often offer "
                                 "several layouts before one is taken; the next \"Started at\" "
                                 "line gives the one in use.") &&
                count(log_text(), "so it declined.") == 1 &&
                !contains(log_text(), "Refused the host's channel layout"),
            "declined layout not logged once");
    ProcessSetup odd{kRealtime, kSample32, 64, 768000.5};
    require(p.setupProcessing(odd) == kInvalidArgument &&
                contains(log_text(), "Refused the host's processing settings (768000.5 Hz, "
                                     "blocks of up to 64 samples): the sample rate must be "
                                     "from 1 to 768000 Hz."),
            "refused rate not logged");
    require(p.getState(nullptr) == kResultFalse &&
                contains(log_text(), convolver::save_failure_message),
            "failed save not logged");
    require(p.setBusArrangements(&stereo, 1, &stereo, 1) == kResultOk, "status buses");
    activate_audio_buses(p);
    ProcessSetup setup{kRealtime, kSample32, 64, 48000};
    activate_processing(p, setup, "status activate");
    require(contains(shown(), "audio passes unchanged") && contains(log_text(), "VST3 #") &&
                contains(log_text(), ": Started at 48000 Hz, 2 in, 2 out, blocks of up to 64 "
                                     "frames. No filter. Audio passes unchanged."),
            "empty start not shown or logged");
    play_block(p, 2, 2, 64);
    const auto stream = [](const convolver::HostState& s) {
        return state_stream(s, "encode status state");
    };
    convolver::HostState good;
    good.configuration =
        convolver::Configuration{48000, 2, 2, 0, {}, {}, {{{.5f}, {{0, 1}}, {{1, 1}}}}};
    auto wrong = good;
    wrong.configuration->sample_rate = 44100;
    // A wrong-rate preset as the first load: silence, said in the window and
    // explained in the log. Restored state is kept rather than refused
    // (PLUG-84), and the log says it waits for settings that suit it.
    require(p.setState(stream(wrong).get()) == kResultOk, "status wrong rate refused");
    // DIAG-28: Mismatch, as nothing failed to load.
    require(shown() == "Silent, waiting for 44100 Hz: the host runs at 48000 Hz. Details in the "
                       "Convolver log." &&
                status() == convolver::HostStatus::mismatch,
            "kept first load not shown");
    require(contains(log_text(), "The filter does not suit the host's present audio settings, "
                                 "so Convolver keeps it until they do. Convolver plays silence. "
                                 "The saved filter is for "
                                 "44100 Hz, and the host runs at 48000 Hz. Cause: Convolver "
                                 "never resamples") &&
                contains(log_text(), "Convolver keeps a restored project or preset whatever the "
                                     "host's audio settings, and checks it each time the host "
                                     "starts the plug-in."),
            ("kept first load not logged: " + log_text()).c_str());
    require(p.setState(stream(good).get()) == kResultOk &&
                shown() == "Filter loaded: 48000 Hz, 2 in, 2 out." &&
                status() == convolver::HostStatus::active &&
                // PLUG-62: VST3 state always restores its settings (VST3-4),
                // and the line lists them, as the Audio Unit's does.
                contains(log_text(), ": Loaded a filter for 48000 Hz, 2 in, 2 out. Restored "
                                     "settings: gain "),
            "good load not shown or logged");
    // A preset refused while a filter plays (PLUG-84: for itself, here more
    // inputs than this plug-in takes): the filter keeps playing, and both
    // say so.
    auto wide = good;
    wide.configuration->input_channels = 17;
    require(p.setState(stream(wide).get()) == kResultFalse &&
                contains(shown(), "Load failed, previous filter kept: the filter has 17 in") &&
                contains(log_text(), "Not loaded; the previous filter keeps playing: the filter "
                                     "has 17 inputs"),
            "refused replacement not shown or logged");
    MemoryStream damaged;
    const std::array<unsigned char, 16> junk{12, 0, 0, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
    damaged.write(const_cast<unsigned char*>(junk.data()), 16, nullptr);
    require(p.setState(rewound(damaged)) == kResultFalse &&
                contains(shown(), "the saved project or preset could not be read") &&
                contains(log_text(), "the saved project or preset could not be read: "),
            "damaged state not shown or logged");
    // DIAG-1, jrp's reproduction: extreme but finite input and filter values
    // overflow the output. The audio thread writes Fault to the Status
    // parameter; the host passes it to the controller, which asks the
    // processor to explain; the log says what happened and what to change.
    auto loud = good;
    loud.configuration->paths[0].impulse[0] = std::numeric_limits<float>::max() / 4;
    require(p.setState(stream(loud).get()) == kResultOk &&
                status() == convolver::HostStatus::active,
            "loud filter not loaded");
    {
        std::array<float, 64> left{}, right{};
        FloatBlock<2> buffers({left.data(), right.data()}, {left.data(), right.data()}, 64);
        ParameterChanges changes(4);
        auto& d = buffers.data;
        d.outputParameterChanges = &changes;
        p.setProcessing(true);
        // The overflow reaches the output after the latency.
        for (int block = 0; block < 6; ++block) {
            left.fill(0);
            left[0] = std::numeric_limits<float>::max() / 4;
            require(p.process(d) == kResultOk, "overflowing block refused");
            for (std::size_t i = 0; i < 64; ++i)
                require(std::isfinite(left[i]) && std::isfinite(right[i]), "overflow not silenced");
        }
        // One Fault point, written once however many blocks overflow: Fault
        // is value 4 of 0 to 7 (Silent is last, DIAG-40), so 4/7.
        require(changes.getParameterCount() == 1, "Fault not written to the Status parameter");
        auto* queue = changes.getParameterData(0);
        int32 offset = -1;
        ParamValue value = 0;
        require(queue && queue->getParameterId() == status_id && queue->getPointCount() == 1 &&
                    queue->getPoint(0, offset, value) == kResultOk &&
                    std::abs(value - 4.0 / 7) < 1e-12,
                "Fault point");
        require(contains(log_text(), "too large") == false, "fault logged on the audio thread");
        // The host hands the value to the controller, which reads it as the
        // name until the processor has explained; here as a host that keeps
        // normalized values as float does (0.5714286).
        require(c.setParamNormalized(status_id, static_cast<float>(value)) == kResultOk,
                "host passes Fault on");
    }
    require(status() == convolver::HostStatus::fault &&
                shown() ==
                    "Audio fault: output too large, silenced and the filter restarted. Details "
                    "in the Convolver log.",
            "fault not shown");
    require(contains(log_text(), "the output became too large to represent (") &&
                contains(log_text(), "Lower the level going into Convolver"),
            "fault not logged");
    // Stopping playback explains nothing: setProcessing may run on the audio
    // thread. Nothing new is logged twice.
    {
        const auto logged = log_text();
        p.setProcessing(false);
        MemoryStream saved;
        require(p.getState(&saved) == kResultOk && log_text() == logged, "fault logged twice");
    }
    // A second episode with the same text is logged too (the Status already
    // shows Fault, so no new point): saving explains it.
    {
        std::array<float, 64> left{}, right{};
        FloatBlock<2> buffers({left.data(), right.data()}, {left.data(), right.data()}, 64);
        ParameterChanges changes(4);
        auto& d = buffers.data;
        d.outputParameterChanges = &changes;
        p.setProcessing(true);
        for (int block = 0; block < 6; ++block) {
            left.fill(0);
            left[0] = std::numeric_limits<float>::max() / 4;
            require(p.process(d) == kResultOk, "second overflow refused");
        }
        require(changes.getParameterCount() == 0, "Fault written again while shown");
        MemoryStream saved;
        require(p.getState(&saved) == kResultOk &&
                    count(log_text(), "the output became too large to represent (") == 2,
                "second fault episode not logged on save");
    }
    // jrp's review of 0.4.43: a load failure comes before Fault on the audio
    // side too. After a refused replacement, invalid input writes no Fault
    // over "Load failed"; an accepted load releases the signal.
    {
        require(p.setState(stream(good).get()) == kResultOk &&
                    p.setState(stream(wide).get()) == kResultFalse &&
                    status() == convolver::HostStatus::load_failed,
                "refused replacement before invalid input");
        std::array<float, 64> left{}, right{};
        FloatBlock<2> buffers({left.data(), right.data()}, {left.data(), right.data()}, 64);
        auto& d = buffers.data;
        const auto play_invalid = [&](ParameterChanges& changes) {
            d.outputParameterChanges = &changes;
            left.fill(0);
            left[0] = std::numeric_limits<float>::quiet_NaN();
            require(p.process(d) == kResultOk, "invalid input refused");
        };
        ParameterChanges held(4);
        play_invalid(held);
        require(held.getParameterCount() == 0 && status() == convolver::HostStatus::load_failed,
                "Fault written over Load failed");
        // Nor does the log say Fault shows (jrp's review of 0.5.2).
        {
            const auto shows_fault = count(log_text(), "The status shows Audio fault");
            MemoryStream explained;
            require(
                p.getState(&explained) == kResultOk &&
                    contains(log_text(), "The status shows Load failed instead of Audio fault") &&
                    count(log_text(), "The status shows Audio fault") == shows_fault,
                "the log says the status shows Audio fault over Load failed");
        }
        require(p.setState(stream(good).get()) == kResultOk, "good after refusal");
        ParameterChanges released(4);
        play_invalid(released);
        require(released.getParameterCount() == 1, "Fault not written after an accepted load");
        MemoryStream saved;
        require(p.getState(&saved) == kResultOk && status() == convolver::HostStatus::fault,
                "fault after an accepted load not shown");
    }
    // Restarted at another rate: silence until the rate is put back.
    require(p.setState(stream(good).get()) == kResultOk &&
                status() == convolver::HostStatus::active,
            "status good again");
    // ROBUST-8: a Latency whose processor cannot be built leaves the status
    // as it was. The processor that counted the faults above keeps playing,
    // and the load just made cleared them, so Fault does not come back.
    latency_preparation_for_tests = [] { throw std::runtime_error("no memory for the test"); };
    const auto refused = c.setParamNormalized(latency_id, normalized_latency(1024));
    latency_preparation_for_tests = nullptr;
    require(refused == kResultOk && p.getLatencySamples() == latency_samples &&
                status() == convolver::HostStatus::active,
            "a Latency that could not be built brought back the Fault a load had cleared");
    require(c.setParamNormalized(latency_id, normalized_latency(latency_samples)) == kResultOk &&
                p.getLatencySamples() == latency_samples,
            "the default Latency again");
    require(p.setActive(false) == kResultOk, "status deactivate");
    setup.sampleRate = 44100;
    activate_processing(p, setup, "status activate at 44.1 kHz");
    require(contains(shown(), "Silent, waiting for 48000 Hz: the host runs at 44100 Hz") &&
                contains(log_text(), "Started at 44100 Hz, 2 in, 2 out, blocks of up to 64 "
                                     "frames. Convolver plays silence. The saved filter is for "
                                     "48000 Hz"),
            "mismatch at activation not shown or logged");
    // Restarting the same way again does not repeat the line.
    const auto before = log_text();
    require(p.setActive(false) == kResultOk && p.setActive(true) == kResultOk &&
                log_text() == before,
            "repeated start logged again");
    // State restored before the host is known (a project opening): not checked yet.
    Processor q;
    Controller d;
    require(q.initialize(&context) == kResultOk && d.initialize(&context) == kResultOk &&
                q.connect(&d) == kResultOk && d.connect(&q) == kResultOk,
            "second status instance");
    require(q.setState(stream(wrong).get()) == kResultOk, "unchecked state refused");
    String128 text{};
    d.getParamStringByValue(status_id, d.getParamNormalized(status_id), text);
    require(text[0] == 'F' && d.status_text() ==
                                  "Filter loaded: 44100 Hz, 2 in, 2 out; waiting for audio "
                                  "settings from the host.",
            "unchecked state not shown");
    q.disconnect(&d);
    d.disconnect(&q);
    q.terminate();
    d.terminate();
    p.setActive(false);
    p.disconnect(&c);
    c.disconnect(&p);
    p.terminate();
    c.terminate();
}
// VST3-8: the reported tail is measured at the output, as Steinberg's tail
// test does: the last input sample's last tap arrives at sample tail - 1 after
// the input stops, and only rounding residue follows.
void tail_measured_at_output() {
    HostApplication context;
    Processor p;
    require(p.initialize(&context) == kResultOk, "tail initialize");
    activate_audio_buses(p);
    convolver::HostState saved;
    saved.configuration = convolver::Configuration{48000, 2, 2, 3, {}, {}, {}};
    std::vector<float> taps(300, 0.f);
    taps.front() = .5f;
    taps.back() = 1.f;
    saved.configuration->paths = {{taps, {{0, 1}}, {{0, 1}}}, {taps, {{1, 1}}, {{1, 1}}}};
    MemoryStream state;
    write_rewound_state(state, saved, "encode tail state");
    require(p.setState(&state) == kResultOk, "restore tail state");
    ProcessSetup setup{kRealtime, kSample32, 64, 48000};
    activate_processing(p, setup, "tail activate");
    const auto tail = p.getTailSamples();
    require(tail == 299 + latency_samples, "tail is not the filter's tail plus the latency");
    p.setProcessing(true);
    std::array<float, 64> left{}, right{}, out_left{}, out_right{};
    FloatBlock<2> buffers({left.data(), right.data()}, {out_left.data(), out_right.data()}, 64);
    auto& d = buffers.data;
    const int stop = 11 * 64; // The input stops here; the last input sample is 1.
    float last = 0, after = 0;
    for (int b = 0; b < 40; ++b) {
        for (std::size_t i = 0; i < 64; ++i) {
            const int n = b * 64 + static_cast<int>(i);
            left[i] = right[i] =
                n < stop ? (n == stop - 1 ? 1.f : std::sin(.37f * static_cast<float>(n))) : 0.f;
        }
        require(p.process(d) == kResultOk, "tail process");
        for (std::size_t i = 0; i < 64; ++i) {
            const auto since = b * 64 + static_cast<int>(i) - stop;
            if (since == static_cast<int>(tail) - 1)
                last = out_left[i];
            if (since >= static_cast<int>(tail))
                after = std::max({after, std::abs(out_left[i]), std::abs(out_right[i])});
        }
    }
    require(std::abs(last - 1.f) < 1e-5, "the reported tail does not end at the filter's last tap");
    require(after < 1e-6, "output continues after the reported tail");
    stop_and_terminate(p);
}
// VST3-10: an output channel is flagged silent exactly when a call left it all
// zero. Silent input (even flagged silent) does not flag the output until the
// filter's tail and the latency have drained, and bypass keeps the convolution
// running, so the tail of audio played while bypassed is heard after it.
void output_silence_flags() {
    HostApplication context;
    Processor p;
    require(p.initialize(&context) == kResultOk, "silence initialize");
    activate_audio_buses(p);
    convolver::HostState saved;
    saved.configuration = convolver::Configuration{48000, 2, 2, 3, {}, {}, {}};
    std::vector<float> taps(300, 0.f);
    taps.front() = .5f;
    taps.back() = 1.f;
    saved.configuration->paths = {{taps, {{0, 1}}, {{0, 1}}}, {taps, {{1, 1}}, {{1, 1}}}};
    MemoryStream state;
    write_rewound_state(state, saved, "encode silence state");
    require(p.setState(&state) == kResultOk, "restore silence state");
    // 100-frame calls: not a multiple or divisor of the 64-frame first block.
    constexpr int frames = 100;
    ProcessSetup setup{kRealtime, kSample32, frames, 48000};
    activate_processing(p, setup, "silence activate");
    const auto tail = static_cast<int>(p.getTailSamples());
    p.setProcessing(true);
    std::array<float, frames> left{}, right{}, out_left{}, out_right{};
    FloatBlock<2> buffers({left.data(), right.data()}, {out_left.data(), out_right.data()}, frames);
    auto& d = buffers.data;
    int frame = 0;
    // One call with input from `signal` (frame number to value); the bypass
    // switches at `offset` when set. Returns the output flags after checking
    // that each flag means exactly an all-zero channel.
    auto call = [&](auto signal, std::optional<std::pair<int, bool>> bypass = {}) {
        for (std::size_t i = 0; i < frames; ++i)
            left[i] = right[i] = signal(frame + static_cast<int>(i));
        const bool zero_in = std::all_of(left.begin(), left.end(), [](float v) { return v == 0; });
        buffers.input.silenceFlags = zero_in ? 3 : 0;
        buffers.output.silenceFlags = 0;
        ParameterChanges changes;
        d.inputParameterChanges = nullptr;
        if (bypass) {
            add_edit(changes, bypass_id, bypass->second ? 1 : 0, bypass->first);
            d.inputParameterChanges = &changes;
        }
        require(p.process(d) == kResultOk, "silence process");
        for (int c = 0; c < 2; ++c) {
            const auto* out = c ? out_right.data() : out_left.data();
            const bool zero = std::all_of(out, out + frames, [](float v) { return v == 0; });
            require(zero == ((buffers.output.silenceFlags >> c) & 1),
                    "an output flag does not match whether the channel is all zero");
        }
        frame += frames;
        return buffers.output.silenceFlags;
    };
    const int stop = 7 * frames + 13; // The input stops here; its last sample is 1.
    auto music = [&](int n) {
        return n < stop ? (n == stop - 1 ? 1.f : std::sin(.37f * float(n)) * .5f + .6f) : 0.f;
    };
    require(call(music) == (L >= frames ? 3 : 0),
            "the latency is silence, so it is flagged; audio is not");
    while (frame < stop + tail - frames)
        require(call(music) == 0 || frame < L, "audio or the filter's tail was flagged silent");
    // The call holding the tail's last sample. Float rounding in the last
    // blocks computed from the audio can leave values near 1e-8 for up to two
    // partitions after it; from then on the output is exactly zero.
    require(call(music) == 0, "the end of the tail was flagged silent");
    auto drained = [&](auto signal) {
        const int limit = frame + 2 * static_cast<int>(latency_samples) + frames;
        while (call(signal) != 3)
            require(frame <= limit, "drained output not flagged silent");
        for (int k = 0; k < 3; ++k)
            require(call(signal) == 3, "silence after the tail not flagged");
    };
    drained(music);
    // Bypass on while silent: the dry signal is silence too, so still flagged.
    require(call(music, std::pair{0, true}) == 3, "bypassed silence not flagged");
    // An impulse played during bypass, then bypass off 200 frames later: the
    // filter's tail of that impulse (its last tap, 1, at 299 + latency, after
    // the 64-frame ramp even at zero latency) is heard, because bypass kept
    // the convolution running.
    const int impulse = frame + 5;
    auto click = [&](int n) { return n == impulse ? 1.f : 0.f; };
    float last = 0;
    for (int k = 0; k < 8; ++k) {
        const bool switch_off = frame <= impulse + 200 && impulse + 200 < frame + frames;
        // Flags are checked against the content in call().
        if (switch_off)
            call(click, std::pair{impulse + 200 - frame, false});
        else
            call(click);
        const int at = impulse + static_cast<int>(latency_samples) + 299;
        if (frame - frames <= at && at < frame)
            last = out_left[static_cast<std::size_t>(at - (frame - frames))];
    }
    require(std::abs(last - 1.f) < 1e-5, "bypass did not keep the convolution history");
    drained(click);
    stop_and_terminate(p);
}
// VST3-10 with 64-bit host buffers: the flags follow each channel's content.
void output_silence_flags_64() {
    HostApplication context;
    Processor p;
    require(p.initialize(&context) == kResultOk, "64-bit silence initialize");
    activate_audio_buses(p);
    convolver::HostState saved;
    // Input 0 to output 1 only: output 0 is always silent.
    saved.configuration =
        convolver::Configuration{48000, 2, 2, 3, {}, {}, {{{1, 0, .5f}, {{0, 1}}, {{1, 1}}}}};
    MemoryStream state;
    write_rewound_state(state, saved, "encode 64-bit silence state");
    require(p.setState(&state) == kResultOk, "restore 64-bit silence state");
    constexpr int frames = 100;
    ProcessSetup setup{kRealtime, kSample64, frames, 48000};
    start_processing(p, setup, "64-bit silence activate");
    std::array<double, frames> left{}, right{}, out_left{}, out_right{};
    double* ins[] = {left.data(), right.data()};
    double* outs[] = {out_left.data(), out_right.data()};
    AudioBusBuffers input{}, output{};
    input.numChannels = output.numChannels = 2;
    input.channelBuffers64 = ins;
    output.channelBuffers64 = outs;
    ProcessData d{};
    d.symbolicSampleSize = kSample64;
    d.numInputs = d.numOutputs = 1;
    d.inputs = &input;
    d.outputs = &output;
    d.numSamples = frames;
    // An impulse at frame 0 reaches output 1 at the latency and two frames
    // later (taps 1 and .5); rounding residue can follow for a few blocks.
    std::vector<std::uint64_t> flags;
    for (int b = 0; b < 10; ++b) {
        left[0] = b == 0 ? 1 : 0;
        output.silenceFlags = 0;
        require(p.process(d) == kResultOk, "64-bit silence process");
        for (int c = 0; c < 2; ++c) {
            const auto& out = c ? out_right : out_left;
            const bool zero = std::all_of(out.begin(), out.end(), [](double v) { return v == 0; });
            require(zero == ((output.silenceFlags >> c) & 1),
                    "a 64-bit output flag does not match whether the channel is all zero");
        }
        flags.push_back(output.silenceFlags);
    }
    const auto arrives = static_cast<std::size_t>(L / frames);
    require(std::all_of(flags.begin(), flags.begin() + static_cast<std::ptrdiff_t>(arrives),
                        [](std::uint64_t f) { return f == 3; }) &&
                flags[arrives] == 1 && flags[8] == 3 && flags[9] == 3,
            "64-bit output flags do not follow the output");
    stop_and_terminate(p);
}
struct Impulse {
    int frame;
    float value;
};
// Flush the previous audio and measure the first response independently
// of the latency the processor reports to the host.
Impulse measure_impulse(Processor& p, ProcessData& d, std::array<float, 512>& in,
                        const std::array<float, 512>& out, int blocks = 10) {
    const auto process = [&] {
        require(p.process(d) == kResultOk, "latency probe process");
        require(std::all_of(out.begin(), out.end(), [](float v) { return std::isfinite(v); }),
                "non-finite audio in latency probe");
    };
    in.fill(0);
    for (int b = 0; b < blocks; ++b)
        process();
    in[0] = 1;
    for (int b = 0; b < blocks; ++b) {
        process();
        in[0] = 0;
        for (std::size_t i = 0; i < out.size(); ++i)
            if (std::abs(out[i]) > 1e-6)
                return {b * static_cast<int>(out.size()) + static_cast<int>(i), out[i]};
    }
    throw std::runtime_error("no response to latency probe");
}
// VST3-8: the Bypass text converts both ways, and the controller's own
// state calls succeed (it keeps no state, so they store and read nothing).
// VST3-4: Gain, Mix and Latency as parameters, applied by the processor,
// saved in the component state (version 3, defaults included: PLUG-35), and
// a new Latency reported to the host with kLatencyChanged.
void settings_parameters() {
    HostApplication context;
    Handler handler; // Outlives the controller, which holds it.
    Processor p;
    Controller c;
    require(p.initialize(&context) == kResultOk && c.initialize(&context) == kResultOk,
            "settings initialize");
    require(c.setComponentHandler(&handler) == kResultOk, "settings handler");
    require(connect_pair(p, c), "settings connect");
    // The settings first, then Bypass and Status, with their IDs and flags.
    const std::array<ParamID, 10> order{
        gain_id,  gain_mode_id,           mix_id,    latency_id, slot_id, match_loudness_id,
        width_id, report_filter_delay_id, bypass_id, status_id};
    require(c.getParameterCount() == 10, "settings parameter count");
    for (int32 i = 0; i < 10; ++i) {
        ParameterInfo info{};
        require(c.getParameterInfo(i, info) == kResultOk &&
                    info.id == order[static_cast<std::size_t>(i)],
                "settings parameter order");
        const bool automatable = (info.flags & ParameterInfo::kCanAutomate) != 0;
        // PLUG-44: a short title for control surfaces and narrow displays.
        require(info.shortTitle[0] != 0, "a parameter has no short title");
        if (info.id == latency_id)
            require(std::u16string_view(reinterpret_cast<const char16_t*>(info.shortTitle)) ==
                        u"Latency",
                    "Latency's short title");
        if (info.id == gain_id)
            require(automatable && info.stepCount == 0 &&
                        std::abs(info.defaultNormalizedValue - normalized_gain(0)) < 1e-12,
                    "Gain parameter");
        // A host that keeps normalized values as float still sets 0 dB exactly,
        // so a project reset to the default saves as before the settings.
        require(gain_db(static_cast<float>(normalized_gain(0))) == 0 &&
                    gain_db(std::nextafter(static_cast<float>(normalized_gain(0)), 1.f)) == 0 &&
                    gain_db(normalized_gain(-.01)) < 0,
                "Gain near 0 dB from a float host");
        if (info.id == mix_id)
            require(automatable && info.defaultNormalizedValue == 1, "Mix parameter");
        if (info.id == width_id)
            require(automatable && info.stepCount == 0 && info.defaultNormalizedValue == .5 &&
                        width(static_cast<float>(info.defaultNormalizedValue)) == 1,
                    "Width parameter");
        if (info.id == match_loudness_id || info.id == report_filter_delay_id)
            require(!automatable && info.stepCount == 1 && info.defaultNormalizedValue == 0,
                    "an off and on parameter");
        if (info.id == gain_mode_id)
            require(!automatable && (info.flags & ParameterInfo::kIsList) && info.stepCount == 2 &&
                        gain_mode(info.defaultNormalizedValue) == convolver::GainMode::set,
                    "Gain mode parameter");
        if (info.id == latency_id)
            require(!automatable && (info.flags & ParameterInfo::kIsList) && info.stepCount == 7 &&
                        latency_frames(info.defaultNormalizedValue) == 0,
                    "Latency parameter");
    }
    const auto text = [&](ParamID id, ParamValue v) {
        String128 t{};
        require(c.getParamStringByValue(id, v, t) == kResultOk, "settings text");
        std::string ascii;
        for (int i = 0; t[i]; ++i)
            ascii += static_cast<char>(t[i]);
        return ascii;
    };
    require(text(gain_id, normalized_gain(-6.5)) == "-6.5" && text(mix_id, .25) == "25" &&
                text(width_id, .75) == "150" && text(match_loudness_id, 1) == "On" &&
                text(report_filter_delay_id, 0) == "Off" &&
                text(latency_id, normalized_latency(1024)) == "1024 frames" &&
                text(latency_id, normalized_latency(0)) == "0 frames" &&
                text(gain_mode_id, normalized_gain_mode(convolver::GainMode::no_clipping)) ==
                    "Clip-safe (Static)",
            "settings value text");
    // PLUG-131: a host that keeps normalized values as float gives 0 dB back
    // a rounding away (Ardour: 7.15e-07 dB). The windows read Gain through
    // its parameter, which counts that as 0 dB, as the processor does.
    {
        Parameter* gain = c.getParameterObject(gain_id);
        require(gain != nullptr, "the Gain parameter");
        const auto as_float = [](double db) {
            return static_cast<ParamValue>(static_cast<float>(normalized_gain(db)));
        };
        require(as_float(0) != normalized_gain(0) && gain->toPlain(as_float(0)) == 0 &&
                    c.normalizedParamToPlain(gain_id, as_float(0)) == 0 &&
                    gain->toPlain(normalized_gain(0)) == 0,
                "0 dB from a host that keeps float: " + std::to_string(gain->toPlain(as_float(0))));
        require(std::abs(gain->toPlain(as_float(-6)) + 6) < 1e-5 &&
                    std::abs(gain->toPlain(normalized_gain(-6.5)) + 6.5) < 1e-12 &&
                    gain->toPlain(0) == convolver::min_gain_db &&
                    gain->toPlain(1) == convolver::max_gain_db &&
                    gain->toPlain(normalized_gain(.001)) != 0,
                "Gain's other values in decibels");
    }
    // VST3-34: a value that is not a number is each parameter's default, and
    // the controller refuses to hold one; std::lround of NaN gave Latency's
    // text an index far past its eight entries.
    {
        const auto nan = std::numeric_limits<ParamValue>::quiet_NaN();
        require(latency_frames(nan) == 0 && gain_mode(nan) == convolver::GainMode::set &&
                    gain_db(nan) == 0 && width(nan) == 1 && text(latency_id, nan) == "0 frames",
                "a value that is not a number is the default");
        for (const ParamID id : {gain_id, mix_id, latency_id, gain_mode_id, match_loudness_id,
                                 width_id, report_filter_delay_id, bypass_id, status_id}) {
            ParameterInfo info{};
            for (int32 i = 0; i < c.getParameterCount(); ++i)
                if (c.getParameterInfo(i, info) == kResultOk && info.id == id)
                    break;
            require(info.id == id && text(id, nan) == text(id, info.defaultNormalizedValue) &&
                        c.normalizedParamToPlain(id, nan) ==
                            c.normalizedParamToPlain(id, info.defaultNormalizedValue) &&
                        c.plainParamToNormalized(id, nan) == info.defaultNormalizedValue,
                    "a value that is not a number reads and converts as the default");
            if (id == status_id)
                continue;
            const auto before = c.getParamNormalized(id);
            require(c.setParamNormalized(id, nan) == kInvalidArgument &&
                        c.getParamNormalized(id) == before,
                    "a value that is not a number is refused");
        }
        // ROBUST-21: an infinite value is no normalized value either: read
        // as the default, refused, and never handed to std::lround.
        const auto inf = std::numeric_limits<ParamValue>::infinity();
        for (const ParamID id : {gain_id, mix_id, latency_id, gain_mode_id, match_loudness_id,
                                 width_id, report_filter_delay_id, bypass_id, status_id}) {
            require(text(id, inf) == text(id, nan) && text(id, -inf) == text(id, nan) &&
                        c.plainParamToNormalized(id, inf) == c.plainParamToNormalized(id, nan),
                    "an infinite value reads and converts as the default");
            if (id == status_id)
                continue;
            const auto before = c.getParamNormalized(id);
            require(c.setParamNormalized(id, inf) == kInvalidArgument &&
                        c.setParamNormalized(id, -inf) == kInvalidArgument &&
                        c.getParamNormalized(id) == before,
                    "an infinite value is refused");
        }
        require(status_index(inf) == status_index(1) && status_index(-inf) == 0 &&
                    status_index(nan) == 0,
                "a Status value out of range is the nearest end");
    }
    // PLUG-44: Latency's text names the time once the host's rate is known,
    // so typed text is read by the frames that start it; only a value in the
    // menu counts.
    {
        const auto typed = [&](const char* ascii, ParamValue& v) {
            String128 t{};
            for (int i = 0; ascii[i] && i < 127; ++i)
                t[i] = static_cast<TChar>(ascii[i]);
            return c.getParamValueByString(latency_id, t, v);
        };
        ParamValue v = -1;
        require(typed("256 frames (5.3 ms)", v) == kResultOk && v == normalized_latency(256) &&
                    typed("0 frames", v) == kResultOk && v == normalized_latency(0) &&
                    typed("0 frames (none)", v) == kResultOk && v == normalized_latency(0) &&
                    typed(" 512", v) == kResultOk && v == normalized_latency(512),
                "Latency text read back");
        require(typed("300 frames", v) != kResultOk && typed("frames", v) != kResultOk,
                "a Latency not in the menu read from text");
    }
    // Hosts find the wet/dry mix by its function name.
    IParameterFunctionName* function = nullptr;
    require(c.queryInterface(IParameterFunctionName::iid, reinterpret_cast<void**>(&function)) ==
                    kResultOk &&
                function,
            "IParameterFunctionName not offered");
    ParamID found = kNoParamId;
    require(function->getParameterIDFromFunctionName(kRootUnitId, FunctionNameType::kDryWetMix,
                                                     found) == kResultTrue &&
                found == mix_id,
            "Mix not found as kDryWetMix");
    function->release();

    // A one-tap filter of gain 0.5: wet is half the input, dry the input.
    SpeakerArrangement mono = SpeakerArr::kMono;
    require(p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk, "settings buses");
    activate_audio_buses(p);
    convolver::HostState half;
    half.configuration =
        convolver::Configuration{48000, 1, 1, 0, {}, {}, {{{.5f}, {{0, 1}}, {{0, 1}}}}};
    MemoryStream state;
    write_rewound_state(state, half, "encode settings state");
    require(p.setState(&state) == kResultOk, "restore settings state");
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    start_processing(p, setup, "settings activate");
    std::array<float, 512> in{}, out{};
    FloatBlock<1> buffers({in.data()}, {out.data()}, 512);
    auto& d = buffers.data;
    in.fill(1);
    const auto run = [&](ParameterChanges* changes) {
        d.inputParameterChanges = changes;
        require(p.process(d) == kResultOk, "settings process");
        d.inputParameterChanges = nullptr;
        require(p.process(d) == kResultOk, "settings process"); // Past the 64-frame ramp.
        return out[511];
    };
    require(std::abs(run(nullptr) - .5f) < 1e-6, "default settings changed the output");
    // Gain -6.0206 dB halves the wet signal; the host sends the last point
    // of a block, which the processor takes.
    const double halve = 20 * std::log10(.5);
    ParameterChanges gain;
    int32 index = 0;
    auto* queue = gain.addParameterData(gain_id, index);
    queue->addPoint(0, normalized_gain(0), index);
    queue->addPoint(100, normalized_gain(halve), index);
    require(std::abs(run(&gain) - .25f) < 1e-5, "Gain not applied");
    // Even when the host sends bypass before Mix, Mix applies from frame zero.
    // At frame 100 its ramp has settled, before bypass starts at frame 128.
    ParameterChanges combined;
    auto* bypass = combined.addParameterData(bypass_id, index);
    bypass->addPoint(128, 1, index);
    bypass->addPoint(320, 0, index);
    add_edit(combined, mix_id, .25);
    d.inputParameterChanges = &combined;
    require(p.process(d) == kResultOk && std::abs(out[100] - .8125f) < 1e-5 && out[255] == 1 &&
                std::abs(out[511] - .8125f) < 1e-5,
            "bypass queue order changed Mix or its sample offsets");
    // Mix 25%: a quarter of the wet (0.25) and three quarters of the dry (1).
    ParameterChanges mix;
    add_edit(mix, mix_id, .25);
    require(std::abs(run(&mix) - (.25f * .25f + .75f)) < 1e-5, "Mix not applied");
    // The settings travel in the state as version 3, to a new processor and
    // to the controller.
    c.setParamNormalized(gain_id, normalized_gain(halve));
    c.setParamNormalized(mix_id, .25);
    MemoryStream saved;
    require(p.getState(&saved) == kResultOk, "save settings");
    saved.seek(0, IBStream::kIBSeekSet, nullptr);
    {
        std::array<unsigned char, 12> head{};
        int32 got = 0;
        saved.read(head.data(), 12, &got);
        require(got == 12 && head[8] == 3, "settings not saved as state version 3");
        saved.seek(0, IBStream::kIBSeekSet, nullptr);
    }
    const auto restored = read_state(&saved);
    require(restored.settings && std::abs(restored.settings->gain_db - halve) < 1e-9 &&
                restored.settings->mix == .25 && restored.settings->latency == latency_samples,
            "saved settings");
    Handler other_handler;
    Controller other;
    require(other.initialize(&context) == kResultOk &&
                other.setComponentHandler(&other_handler) == kResultOk,
            "second controller");
    require(other.setComponentState(rewound(saved)) == kResultOk &&
                std::abs(other.getParamNormalized(gain_id) - normalized_gain(halve)) < 1e-12 &&
                other.getParamNormalized(mix_id) == .25 && other_handler.latency_restarts() == 0,
            "controller did not read the settings");
    other.terminate();
    // An older state (a preset from convolver-preset) brings the defaults back.
    state.seek(0, IBStream::kIBSeekSet, nullptr);
    require(p.setState(&state) == kResultOk, "restore an older state");
    require(std::abs(run(nullptr) - .5f) < 1e-5, "an older state kept the settings");
    // PLUG-35: the default settings are saved too (state version 3), so a
    // preset saved now restores them wherever it is loaded.
    MemoryStream plain;
    require(p.getState(&plain) == kResultOk, "save default settings");
    plain.seek(0, IBStream::kIBSeekSet, nullptr);
    {
        std::array<unsigned char, 12> head{};
        int32 got = 0;
        plain.read(head.data(), 12, &got);
        require(got == 12 && head[8] == 3, "default settings not saved as state version 3");
        require(read_state(rewound(plain)).settings == convolver::HostSettings{},
                "default settings not recorded");
    }
    // Latency (VST3-16): while active the new choice plays at once, before
    // the controller asks the host to restart, so a host that only reads
    // getLatencySamples() when asked (as REAPER 7.85 does) reads the latency
    // that plays, and one that restarts the component gets the same.
    const auto impulse_delay = [&] { return measure_impulse(p, d, in, out).frame; };
    std::vector<uint32> read_at_restart;
    handler.on_restart = record_latency(p, read_at_restart);
    handler.restarts.clear();
    require(impulse_delay() == L, "output not delayed by the default Latency");
    {
        const convolver::test_log::LogSince log(process_log);
        require(c.setParamNormalized(latency_id, normalized_latency(1024)) == kResultOk &&
                    p.settings().latency == 1024 && p.getLatencySamples() == 1024 &&
                    p.getTailSamples() == 1024 && handler.latency_restarts() == 1 &&
                    read_at_restart == std::vector<uint32>{1024},
                "the new Latency was not in use when the host was asked to restart");
        require(log.text().find("Latency changed from " + std::to_string(latency_samples) +
                                " to 1024 frames; the sound paused "
                                "briefly") != std::string::npos,
                "the Latency change not logged");
    }
    require(impulse_delay() == 1024, "output not delayed by the new Latency at once");
    require(c.setParamNormalized(latency_id, normalized_latency(1024)) == kResultOk &&
                handler.latency_restarts() == 1,
            "an unchanged Latency restarted the component");
    // A host that restarts the component, as the SDK describes, keeps it.
    require(p.setProcessing(false) == kResultOk && p.setActive(false) == kResultOk &&
                p.getLatencySamples() == 1024 && p.setActive(true) == kResultOk &&
                p.setProcessing(true) == kResultOk && p.getLatencySamples() == 1024,
            "restart after Latency");
    require(impulse_delay() == 1024, "output not delayed by the Latency after the restart");
    // Back down, and quick successive choices: each plays when it is read.
    read_at_restart.clear();
    for (const std::size_t frames : {256U, 0U, 2048U, 64U, 512U})
        require(c.setParamNormalized(latency_id, normalized_latency(frames)) == kResultOk &&
                    p.getLatencySamples() == frames && read_at_restart.back() == frames,
                "a successive Latency was not in use when read");
    require(read_at_restart == std::vector<uint32>{256, 0, 2048, 64, 512},
            "successive Latency choices");
    require(impulse_delay() == 512, "output not delayed by the last of several choices");
    // A processor that cannot be built: the running one keeps playing, the
    // host reads the latency that plays, and the log and report say why.
    latency_preparation_for_tests = [] { throw std::runtime_error("no memory for the test"); };
    {
        const convolver::test_log::LogSince log(process_log);
        read_at_restart.clear();
        const auto chosen = c.setParamNormalized(latency_id, normalized_latency(2048));
        latency_preparation_for_tests = nullptr;
        // VST3-26: the latency that plays did not change, so the host is not
        // asked to read it again.
        require(chosen == kResultOk && p.settings().latency == 2048 &&
                    p.getLatencySamples() == 512 && read_at_restart.empty(),
                "a failed Latency preparation changed the latency the host reads");
        require(log.text().find("Latency 2048 frames could not be applied, so the plug-in keeps "
                                "512 frames: no memory for the test") != std::string::npos,
                "a failed Latency preparation not logged");
        // DIAG-10: Status says the chosen Latency is not in use, as the window does.
        const auto waiting = c.report();
        require(waiting && waiting->status.text.find(" Latency 2048 frames not in use yet.") !=
                               std::string::npos,
                "Status after a failed Latency does not say it is not in use");
    }
    require(impulse_delay() == 512, "a failed Latency preparation changed the output");
    // VST3-32 (pre-1.0 review of 0.19.21): a restored state holding the
    // Latency that could not be applied tries it again, rather than taking
    // it as the one already in use.
    {
        MemoryStream retry;
        require(p.getState(&retry) == kResultOk, "save the Latency that could not be applied");
        const auto held = read_state(rewound(retry)).settings;
        require(held && held->latency == 2048,
                "the state does not hold the Latency that could not be applied");
        read_at_restart.clear();
        require(p.setState(rewound(retry)) == kResultOk && p.getLatencySamples() == 2048 &&
                    impulse_delay() == 2048,
                "a restored state did not retry the Latency that could not be applied");
        require(c.setComponentState(rewound(retry)) == kResultOk &&
                    read_at_restart == std::vector<uint32>{2048},
                "the host was not asked to read the retried Latency");
    }
    // Back to 512, as the failed choice left it, for the steps below.
    require(c.setParamNormalized(latency_id, normalized_latency(512)) == kResultOk &&
                p.getLatencySamples() == 512 && impulse_delay() == 512,
            "Latency 512 again");
    // The next activation builds the chosen one: one that could not be
    // applied first.
    latency_preparation_for_tests = [] { throw std::runtime_error("no memory for the test"); };
    const auto refused_again = c.setParamNormalized(latency_id, normalized_latency(2048));
    // Before the checks, so that a failed one leaves no hook for later tests.
    latency_preparation_for_tests = nullptr;
    require(refused_again == kResultOk && p.getLatencySamples() == 512, "the failed Latency again");
    require(p.setProcessing(false) == kResultOk && p.setActive(false) == kResultOk &&
                p.setActive(true) == kResultOk && p.setProcessing(true) == kResultOk &&
                p.getLatencySamples() == 2048 && impulse_delay() == 2048,
            "the activation after a failed Latency did not use it");
    // Inactive, a choice waits for the activation.
    require(p.setProcessing(false) == kResultOk && p.setActive(false) == kResultOk &&
                c.setParamNormalized(latency_id, normalized_latency(1024)) == kResultOk &&
                p.getLatencySamples() == 1024 && p.setActive(true) == kResultOk &&
                p.setProcessing(true) == kResultOk && p.getLatencySamples() == 1024 &&
                impulse_delay() == 1024,
            "a Latency chosen while inactive");
    // Active but stopped (no processing): the host reads the new latency at
    // once, and the first block after processing starts plays it.
    read_at_restart.clear();
    require(p.setProcessing(false) == kResultOk &&
                c.setParamNormalized(latency_id, normalized_latency(512)) == kResultOk &&
                p.getLatencySamples() == 512 && read_at_restart == std::vector<uint32>{512} &&
                p.setProcessing(true) == kResultOk && impulse_delay() == 512,
            "a Latency chosen while stopped was not read at once or did not play next");
    require(c.setParamNormalized(latency_id, normalized_latency(1024)) == kResultOk &&
                impulse_delay() == 1024,
            "the Latency chosen after a stop");
    // A state with another Latency plays it at once too, and the
    // controller's host is asked to restart once (VST3-26: as soon as the
    // processor has restored it).
    require(saved_state(p, "save latency").settings->latency == 1024, "latency not saved");
    handler.restarts.clear();
    read_at_restart.clear();
    require(p.setState(rewound(state)) == kResultOk && p.settings().latency == latency_samples &&
                p.getLatencySamples() == latency_samples && impulse_delay() == L,
            "an older state kept the Latency, or it did not play at once");
    require(c.setComponentState(rewound(state)) == kResultOk &&
                latency_frames(c.getParamNormalized(latency_id)) == latency_samples &&
                handler.latency_restarts() == 1 &&
                read_at_restart == std::vector<uint32>{latency_samples},
            "controller did not ask to restart for the restored Latency");
    // PERF-2 (jrp, 8 November 2026: zero first in the list): a project saved
    // before zero was offered keeps its Latency, since the state holds frames,
    // not the menu position, and hosts cannot automate Latency. Every earlier
    // choice restores to the same frames in the processor and the controller.
    // (One saved at the old default, 256, has no settings and now opens at
    // the new default, as the decision accepted.)
    for (const std::size_t frames : {64U, 128U, 256U, 512U, 1024U, 2048U, 4096U}) {
        convolver::HostState earlier;
        earlier.configuration = half.configuration;
        earlier.settings = convolver::HostSettings{0, 1, frames};
        MemoryStream old_project;
        write_rewound_state(old_project, earlier, "encode an earlier project");
        require(p.setState(&old_project) == kResultOk && p.settings().latency == frames,
                "an earlier project's Latency changed in the processor");
        require(c.setComponentState(rewound(old_project)) == kResultOk &&
                    latency_frames(c.getParamNormalized(latency_id)) == frames &&
                    latency_frames(normalized_latency(frames)) == frames,
                "an earlier project's Latency changed in the controller");
    }
    handler.on_restart = nullptr;
    deactivate(p);
    disconnect_and_terminate(p, c);
}
// DIAG-40: the Status parameter, which hosts show without the window, reads
// Silent for a filter whose taps are all zero while Mix lets no dry signal
// through, and follows Mix at once when the host or the user moves it to or
// from 100%, before the processor's next block.
void silent_follows_mix() {
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    prepare_connected(context, handler, p, c, SpeakerArr::kMono, "silent status");
    // A filter whose taps are too large for a gain plays nothing in Clip-safe.
    convolver::HostState loud;
    loud.configuration = convolver::Configuration{
        48000, 1, 1, 0, {}, {}, {{{3e38f}, {{0, 1}}, {{0, 1}}}, {{3e38f}, {{0, 1}}, {{0, 1}}}}};
    loud.settings = convolver::HostSettings{0, 1, 0, convolver::GainMode::no_clipping};
    MemoryStream state;
    write_rewound_state(state, loud, "silent status state");
    require(p.setState(&state) == kResultOk, "silent status restore");
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    start_processing(p, setup, "silent status activate");
    play_block(p, 1, 1, 512);
    const auto status = status_reader(c);
    // Bypass on and off: each refreshes the Status, as a host's bypass does.
    c.setParamNormalized(bypass_id, 1);
    require(status() == convolver::HostStatus::bypassed, "silent status: not Bypassed");
    c.setParamNormalized(bypass_id, 0);
    require(status() == convolver::HostStatus::silent, "a silent filter at Mix 100% is not Silent");
    require(c.setParamNormalized(mix_id, .5) == kResultOk &&
                status() == convolver::HostStatus::active,
            "Mix 50% (the dry signal plays) still shows Silent");
    require(p.settings().mix == 1, "the controller's Mix played before the processor's block");
    require(c.setParamNormalized(mix_id, .6) == kResultOk &&
                status() == convolver::HostStatus::active,
            "Mix 60% changed the Status");
    require(c.setParamNormalized(mix_id, 1) == kResultOk &&
                status() == convolver::HostStatus::silent,
            "Mix back to 100% does not show Silent");
    deactivate(p);
    disconnect_and_terminate(p, c);
}
// DIAG-40 (outside review of #656): a host that sets Mix on the controller
// before the halves pair. The pairing keeps the host's Mix and tells the
// processor, so the Status reads Active, not Silent, while the dry signal
// plays; before the fix it read Silent with the output at 0.4 or more.
void silent_mix_set_before_pairing() {
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    require(initialize_pair(context, handler, p, c), "unpaired Mix initialize");
    SpeakerArrangement mono = SpeakerArr::kMono;
    require(p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk, "unpaired Mix buses");
    activate_audio_buses(p);
    // A filter whose taps are too large for a gain plays nothing in Clip-safe.
    convolver::HostState loud;
    loud.configuration = convolver::Configuration{
        48000, 1, 1, 0, {}, {}, {{{3e38f}, {{0, 1}}, {{0, 1}}}, {{3e38f}, {{0, 1}}, {{0, 1}}}}};
    loud.settings = convolver::HostSettings{0, 1, 0, convolver::GainMode::no_clipping};
    MemoryStream state;
    write_rewound_state(state, loud, "unpaired Mix state");
    require(p.setState(&state) == kResultOk, "unpaired Mix restore");
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    start_processing(p, setup, "unpaired Mix activate");
    // After the processor's restore, before the halves pair.
    require(c.setParamNormalized(mix_id, .5) == kResultOk, "unpaired Mix set");
    require(connect_pair(p, c), "unpaired Mix connect");
    const auto status = status_reader(c);
    require(std::abs(c.getParamNormalized(mix_id) - .5) < 1e-9,
            "the host's Mix was replaced by the processor's at pairing");
    require(status() == convolver::HostStatus::active,
            "Mix 50% set before pairing: the Status reads Silent while the dry signal plays");
    // The host passes the same Mix to the processor; the dry half plays.
    std::array<float, 512> in{}, out{};
    in.fill(.5f); // The filter's own output stays within the largest float.
    FloatBlock<1> buffers({in.data()}, {out.data()}, 512);
    auto& d = buffers.data;
    ParameterChanges mix;
    add_edit(mix, mix_id, .5);
    d.inputParameterChanges = &mix;
    require(p.process(d) == kResultOk, "unpaired Mix process");
    d.inputParameterChanges = nullptr;
    for (int b = 0; b < 4; ++b)
        require(p.process(d) == kResultOk, "unpaired Mix process");
    require(out[511] == .25f && p.status().status == convolver::HostStatus::active &&
                status() == convolver::HostStatus::active,
            "the dry signal plays at Mix 50% but the Status is not Active (output " +
                std::to_string(out[511]) + ")");
    deactivate(p);
    disconnect_and_terminate(p, c);
}
// PLUG-10: the Gain mode. Estimated and Clip-safe play the filter's own
// figure, found on the control side when the mode is chosen (Estimated) or
// as the filter loads, and the mode travels in host state version 4.
void gain_modes() {
    using convolver::GainMode;
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    SpeakerArrangement mono = SpeakerArr::kMono;
    prepare_connected(context, handler, p, c, mono, "gain modes");
    // 64 taps of 1/64: a constant input of 1 comes out at 1 times the gain.
    // The no-clipping figure is 0 dB; the noise estimate is well above it.
    convolver::HostState two;
    two.configuration = convolver::Configuration{
        48000, 1, 1, 0, {}, {}, {{std::vector<float>(64, 1.f / 64), {{0, 1}}, {{0, 1}}}}};
    const auto figures = convolver::filter_gains(*two.configuration);
    require(figures.estimate_db && figures.no_clipping_db && *figures.estimate_db > 3 &&
                std::abs(*figures.no_clipping_db) < 1e-6,
            "gain modes figures");
    const auto level = [](double db) { return static_cast<float>(std::pow(10.0, db / 20)); };
    MemoryStream state;
    write_rewound_state(state, two, "gain modes state");
    require(p.setState(&state) == kResultOk, "gain modes restore");
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    start_processing(p, setup, "gain modes activate");
    std::array<float, 512> in{}, out{};
    FloatBlock<1> buffers({in.data()}, {out.data()}, 512);
    auto& d = buffers.data;
    in.fill(1);
    // Past a replacement's warm-up block and crossfade, and the gain ramp.
    const auto settle = [&] {
        for (int b = 0; b < 4; ++b)
            require(p.process(d) == kResultOk, "gain modes process");
        return out[511];
    };
    const auto choose = [&](GainMode mode) {
        return c.setParamNormalized(gain_mode_id, normalized_gain_mode(mode)) == kResultOk &&
               p.settings().gain_mode == mode;
    };
    // The Gain setting is kept while another mode plays.
    c.setParamNormalized(gain_id, normalized_gain(-6));
    ParameterChanges gain;
    add_edit(gain, gain_id, normalized_gain(-6));
    d.inputParameterChanges = &gain;
    require(p.process(d) == kResultOk, "gain modes Gain");
    d.inputParameterChanges = nullptr;
    require(std::abs(settle() - level(-6)) < 1e-5, "Set mode does not play the Gain setting");
    {
        const convolver::test_log::LogSince log(process_log);
        require(choose(GainMode::no_clipping) && std::abs(settle() - 1) < 1e-5,
                "Clip-safe does not play the filter's no-clipping figure");
        require(contains(log.text(), "Gain mode set to Clip-safe: gain 0 dB (Clip-safe)."),
                "Clip-safe not logged");
        const auto report = c.diagnostics();
        require(contains(report, "Gain tracks the stored Manual value") &&
                    contains(report, "last audio -6 dB, window -6 dB") &&
                    contains(report, "Settings: gain 0 dB (Clip-safe)"),
                "diagnostics confused Manual Gain with Clip-safe");
    }
    {
        const convolver::test_log::LogSince log(process_log);
        require(choose(GainMode::estimate), "Estimated not chosen");
        // PLUG-87: the estimate was found as the filter loaded, so the
        // filter ramps to it at once and the log names it.
        require(contains(log.text(), "Gain mode set to Estimated: gain ") &&
                    contains(log.text(), " dB (Estimated)."),
                "Estimated not logged");
        require(std::abs(settle() - level(*figures.estimate_db)) < 1e-4,
                "Estimated does not play the filter's estimate");
    }
    const auto version = [](MemoryStream& s) {
        std::array<unsigned char, 12> head{};
        int32 got = 0;
        s.seek(0, IBStream::kIBSeekSet, nullptr);
        s.read(head.data(), 12, &got);
        s.seek(0, IBStream::kIBSeekSet, nullptr);
        return got == 12 ? head[8] : 0;
    };
    MemoryStream saved;
    require(p.getState(&saved) == kResultOk && version(saved) == 4,
            "a Gain mode not saved as state version 4");
    {
        const auto restored = read_state(&saved);
        require(restored.settings && restored.settings->gain_mode == GainMode::estimate &&
                    std::abs(restored.settings->gain_db + 6) < 1e-9,
                "saved Gain mode");
    }
    // The controller reads the mode from the state without sending it back.
    {
        Controller other;
        require(other.initialize(&context) == kResultOk, "gain modes second controller");
        require(other.setComponentState(rewound(saved)) == kResultOk &&
                    gain_mode(other.getParamNormalized(gain_mode_id)) == GainMode::estimate,
                "controller did not read the Gain mode");
        other.terminate();
    }
    // A new instance restoring the state plays the estimate from its first
    // block, found as the state loaded.
    {
        Processor fresh;
        prepare(fresh, context, mono, "gain modes fresh processor");
        require(fresh.setState(rewound(saved)) == kResultOk &&
                    fresh.settings().gain_mode == GainMode::estimate,
                "restore a Gain mode");
        start_processing(fresh, setup, "gain modes fresh activate");
        require(fresh.process(d) == kResultOk && fresh.process(d) == kResultOk &&
                    std::abs(out[511] - level(*figures.estimate_db)) < 1e-4,
                "a restored Estimated does not play the estimate at once");
        stop_and_terminate(fresh);
    }
    // A state without a mode brings Set back, at the state's Gain.
    require(p.setState(rewound(state)) == kResultOk && p.settings().gain_mode == GainMode::set &&
                std::abs(settle() - 1) < 1e-5,
            "an older state kept the Gain mode");
    // Back in Set, the setting plays, and a state at the defaults is version
    // 3 (PLUG-35 records the settings even at the defaults), never 4.
    require(choose(GainMode::no_clipping) && choose(GainMode::set) && std::abs(settle() - 1) < 1e-5,
            "Set after the other modes");
    MemoryStream plain;
    require(p.getState(&plain) == kResultOk && version(plain) == 3,
            "Set at the defaults not saved as state version 3");
    // DIAG-31 (a user's 7 s cathedral reverb, bound +37.9 dB): a large Clip-safe cut
    // plays exactly as Manual at the same gain (the checks above have a 0 dB
    // bound), and the log says such a filter plays far quieter than music
    // needs. 4096 taps of 1/8: the bound is 512 (+54.2 dB), 36 dB over its
    // gain for steady noise; a constant input of 1 comes out at 512 times the
    // gain once the filter is full.
    {
        convolver::HostState loud;
        loud.configuration = convolver::Configuration{
            48000, 1, 1, 0, {}, {}, {{std::vector<float>(4096, 1.f / 8), {{0, 1}}, {{0, 1}}}}};
        const auto loud_figures = convolver::filter_gains(*loud.configuration);
        const double cut_db = -20 * std::log10(512.0);
        require(loud_figures.no_clipping_db &&
                    std::abs(*loud_figures.no_clipping_db - cut_db) < 1e-9 &&
                    loud_figures.bound_far_above_music,
                "large cut figures");
        MemoryStream loud_state;
        write_rewound_state(loud_state, loud, "large cut state");
        require(p.setState(&loud_state) == kResultOk && p.settings().gain_mode == GainMode::set &&
                    p.settings().gain_db == 0,
                "large cut restore");
        // Past the filter's 4096 taps, the replacement's crossfade and the ramp.
        const auto full = [&] {
            for (int b = 0; b < 12; ++b)
                require(p.process(d) == kResultOk, "large cut process");
            return out[511];
        };
        require(std::abs(full() / 512 - 1) < 1e-5, "large cut filter at Manual 0 dB");
        float clip_safe = 0;
        {
            const convolver::test_log::LogSince log(process_log);
            require(choose(GainMode::no_clipping), "large cut Clip-safe chosen");
            clip_safe = full();
            require(std::abs(clip_safe - 1) < 1e-4,
                    "Clip-safe does not play the large cut: " + std::to_string(clip_safe));
            require(contains(log.text(), "Gain mode set to Clip-safe: gain -54.2 dB (Clip-safe). "
                                         "That rules out clipping for any input up to full "
                                         "scale, but this filter's worst case is far above"),
                    "large Clip-safe cut not explained in the log");
        }
        require(choose(GainMode::set), "large cut back to Manual");
        c.setParamNormalized(gain_id, normalized_gain(cut_db));
        ParameterChanges matched;
        add_edit(matched, gain_id, normalized_gain(cut_db));
        d.inputParameterChanges = &matched;
        require(p.process(d) == kResultOk, "large cut Manual gain");
        d.inputParameterChanges = nullptr;
        const float manual = full();
        require(std::abs(manual - clip_safe) < 1e-5, "Clip-safe " + std::to_string(clip_safe) +
                                                         " differs from Manual at its gain " +
                                                         std::to_string(manual));
    }
    deactivate(p);
    disconnect_and_terminate(p, c);
}
// VST3-45: the controller offers PreSonus's IGainReductionInfo, which reads
// the cut the gain that plays makes (Manual's Gain or the mode's figure)
// while the filter plays, and 0 for a boost, at Mix 0, while bypassed,
// inactive or unpaired.
void gain_reduction_meter() {
    using convolver::GainMode;
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    require(p.initialize(&context) == kResultOk && c.initialize(&context) == kResultOk &&
                c.setComponentHandler(&handler) == kResultOk,
            "gain reduction initialize");
    Presonus::IGainReductionInfo* meter = nullptr;
    require(c.queryInterface(Presonus::IGainReductionInfo::iid, reinterpret_cast<void**>(&meter)) ==
                    kResultOk &&
                meter,
            "IGainReductionInfo not offered");
    require(meter->getGainReductionValueInDb() == 0, "gain reduction while unpaired");
    require(connect_pair(p, c), "gain reduction connect");
    SpeakerArrangement mono = SpeakerArr::kMono;
    require(p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk, "gain reduction buses");
    activate_audio_buses(p);
    // 4096 taps of 1/8: Clip-safe cuts 54.2 dB. 64 taps of 1/64: Clip-safe
    // plays 0 dB and Estimated boosts.
    convolver::HostState loud, flat;
    loud.configuration = convolver::Configuration{
        48000, 1, 1, 0, {}, {}, {{std::vector<float>(4096, 1.f / 8), {{0, 1}}, {{0, 1}}}}};
    flat.configuration = convolver::Configuration{
        48000, 1, 1, 0, {}, {}, {{std::vector<float>(64, 1.f / 64), {{0, 1}}, {{0, 1}}}}};
    const auto loud_figures = convolver::filter_gains(*loud.configuration);
    const auto flat_figures = convolver::filter_gains(*flat.configuration);
    require(loud_figures.no_clipping_db && loud_figures.estimate_db &&
                *loud_figures.no_clipping_db < -54 && *loud_figures.estimate_db < 0 &&
                flat_figures.estimate_db && *flat_figures.estimate_db > 3,
            "gain reduction figures");
    MemoryStream loud_state, flat_state;
    write_rewound_state(loud_state, loud, "gain reduction loud state");
    write_rewound_state(flat_state, flat, "gain reduction flat state");
    require(p.setState(&loud_state) == kResultOk, "gain reduction restore");
    const auto choose = [&](GainMode mode) {
        return c.setParamNormalized(gain_mode_id, normalized_gain_mode(mode)) == kResultOk &&
               p.settings().gain_mode == mode;
    };
    const auto reads = [&](double db) {
        return std::abs(meter->getGainReductionValueInDb() - db) < 1e-9;
    };
    // Stopped: nothing plays.
    require(choose(GainMode::no_clipping) && reads(0), "gain reduction while stopped");
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    start_processing(p, setup, "gain reduction activate");
    std::array<float, 512> in{}, out{};
    FloatBlock<1> buffers({in.data()}, {out.data()}, 512);
    auto& d = buffers.data;
    require(p.process(d) == kResultOk, "gain reduction process");
    require(reads(*loud_figures.no_clipping_db), "Clip-safe's cut not reported");
    require(choose(GainMode::estimate) && reads(*loud_figures.estimate_db),
            "Estimated's cut not reported");
    // Manual: the Gain's cut (jrp, 21 December 2026), and none for a boost.
    for (const double gain : {-12.0, 6.0}) {
        ParameterChanges edit;
        add_edit(edit, gain_id, normalized_gain(gain));
        d.inputParameterChanges = &edit;
        require(choose(GainMode::set) && p.process(d) == kResultOk && reads(std::min(gain, 0.0)),
                gain < 0 ? "Manual's cut not reported" : "Manual's boost reported");
        d.inputParameterChanges = nullptr;
    }
    // Bypassed: none, and the cut again once bypass ends.
    require(choose(GainMode::no_clipping), "gain reduction Clip-safe again");
    for (const ParamValue bypass : {1.0, 0.0}) {
        ParameterChanges edit;
        add_edit(edit, bypass_id, bypass);
        d.inputParameterChanges = &edit;
        require(p.process(d) == kResultOk, "gain reduction bypass");
        d.inputParameterChanges = nullptr;
        require(reads(bypass > 0 ? 0 : *loud_figures.no_clipping_db),
                bypass > 0 ? "gain reduction while bypassed" : "gain reduction after bypass");
    }
    // Mix 0 plays only the dry signal, as bypass does: none (jrp, 21
    // December 2026). Any other Mix keeps the filtered share's cut.
    for (const ParamValue mix : {0.0, 0.5, 1.0}) {
        ParameterChanges edit;
        add_edit(edit, mix_id, mix);
        d.inputParameterChanges = &edit;
        require(p.process(d) == kResultOk, "gain reduction Mix");
        d.inputParameterChanges = nullptr;
        require(reads(mix > 0 ? *loud_figures.no_clipping_db : 0),
                mix > 0 ? "gain reduction lost at Mix above 0" : "gain reduction at Mix 0");
    }
    // A poll while another call holds the control lock (here a new
    // Latency being prepared) does not wait: it returns the cut last read.
    // From another thread, as the host polls; waiting would never end.
    {
        static Controller* polled = nullptr;
        static double during = 1;
        polled = &c;
        latency_preparation_for_tests = [] {
            std::thread poll([] { during = polled->getGainReductionValueInDb(); });
            poll.join();
        };
        const auto chosen = c.setParamNormalized(latency_id, normalized_latency(512));
        latency_preparation_for_tests = nullptr;
        require(chosen == kResultOk && p.getLatencySamples() == 512 &&
                    std::abs(during - *loud_figures.no_clipping_db) < 1e-9 &&
                    reads(*loud_figures.no_clipping_db),
                "gain reduction poll while the control lock is held");
    }
    // PLUG-84: a filter kept because it does not suit the host plays
    // silence, so it cuts nothing, whatever its Clip-safe figure.
    {
        auto unsuited = loud;
        unsuited.configuration->sample_rate = 44100;
        unsuited.settings = convolver::HostSettings{0, 1, 0, GainMode::no_clipping};
        MemoryStream wrong;
        write_rewound_state(wrong, unsuited, "gain reduction unsuited state");
        require(p.setState(&wrong) == kResultOk && p.process(d) == kResultOk &&
                    p.settings().gain_mode == GainMode::no_clipping && reads(0),
                "gain reduction for a filter kept unsuited");
    }
    // A boost is not a reduction: Estimated boosts this filter.
    require(p.setState(&flat_state) == kResultOk && p.process(d) == kResultOk &&
                choose(GainMode::estimate) && reads(0),
            "Estimated's boost reported as gain reduction");
    deactivate(p);
    require(p.setState(rewound(loud_state)) == kResultOk && choose(GainMode::no_clipping) &&
                reads(0),
            "gain reduction after the host stopped the plug-in");
    meter->release();
    disconnect_and_terminate(p, c);
    require(c.getGainReductionValueInDb() == 0, "gain reduction after disconnecting");
}
// PLUG-74, PLUG-87: an activation, and a restore while active in offline
// processing (an export), play Estimated's estimate from the first blocks,
// as it is found with the filter's other figures as the filter loads. The
// filter is 64 taps of 1/64, as in gain_modes, followed by two seconds of
// faint noise, and the figure cache is emptied first, so the figures are
// found afresh.
void estimate_waits() {
    using convolver::GainMode;
    convolver::HostState slow;
    {
        std::vector<float> impulse(96000);
        std::fill_n(impulse.begin(), 64, 1.f / 64);
        std::uint32_t seed = 74;
        for (std::size_t t = 512; t < impulse.size(); ++t) {
            seed = 1664525 * seed + 1013904223;
            impulse[t] = (static_cast<float>(seed >> 8) / 16777216.f - .5f) * 2e-6f;
        }
        slow.configuration =
            convolver::Configuration{48000, 1, 1, 0, {}, {}, {{impulse, {{0, 1}}, {{0, 1}}}}};
    }
    slow.settings = convolver::HostSettings{0, 1, 0, GainMode::estimate};
    const auto figures = convolver::filter_gains(*slow.configuration);
    require(figures.estimate_db && figures.no_clipping_db &&
                *figures.estimate_db - *figures.no_clipping_db > 3,
            "estimate waits figures");
    const auto expected = static_cast<float>(std::pow(10.0, *figures.estimate_db / 20));
    MemoryStream state;
    require(write_state(&state, slow), "estimate waits state");
    convolver::HostState plain;
    plain.configuration = convolver::Configuration{
        48000, 1, 1, 0, {}, {}, {{std::vector<float>(64, 1.f / 64), {{0, 1}}, {{0, 1}}}}};
    MemoryStream before;
    require(write_state(&before, plain), "estimate waits first state");
    std::array<float, 512> in{}, out{};
    in.fill(1);
    FloatBlock<1> buffers({in.data()}, {out.data()}, 512);
    auto& d = buffers.data;
    HostApplication context;
    std::string activation_log;
    const auto run = [&](int32 mode, MemoryStream& first, bool restore_active) {
        Processor p;
        prepare(p, context, SpeakerArr::kMono, "estimate waits");
        convolver::detail::clear_figure_cache();
        require(p.setState(rewound(first)) == kResultOk, "estimate waits restore");
        ProcessSetup setup{mode, kSample32, 512, 48000};
        {
            const convolver::test_log::LogSince log(process_log);
            start_processing(p, setup, "estimate waits activate");
            activation_log = log.text();
        }
        int blocks = 2; // As gain_modes' restored instance.
        if (restore_active) {
            require(p.setState(rewound(state)) == kResultOk, "estimate waits restore while active");
            blocks = 4; // Past the replacement's warm-up block and crossfade.
        }
        for (int b = 0; b < blocks; ++b)
            require(p.process(d) == kResultOk, "estimate waits process");
        const auto played = out[511];
        stop_and_terminate(p);
        return played;
    };
    const auto at_activation = run(kRealtime, state, false);
    require(std::abs(at_activation - expected) < 1e-4,
            "an activation in Estimated did not wait for the estimate: played " +
                std::to_string(at_activation) + ", expected " + std::to_string(expected));
    // DIAG-23: its log line names the estimate it plays from the first frame.
    const auto contains = [](const std::string& text, const std::string& part) {
        return text.find(part) != std::string::npos;
    };
    const auto settings_text =
        " Settings: " + convolver::gain_words(*slow.settings, &figures) + ",";
    require(contains(activation_log, "Started at 48000 Hz, 1 in, 1 out") &&
                contains(activation_log, settings_text),
            "an activation in Estimated does not name the estimate it plays (\"" + settings_text +
                "\"): " + activation_log);
    const auto offline = run(kOffline, before, true);
    require(std::abs(offline - expected) < 1e-4,
            "an offline restore in Estimated did not wait for the estimate: played " +
                std::to_string(offline) + ", expected " + std::to_string(expected));
    convolver::detail::clear_figure_cache();
}
// CI-87: a control call returns only once every line it queued is in the
// log, also when another thread's call took the queue first and is still
// writing. Here setActive()'s "Started at" line is taken by a save on
// another thread (a failed getState() logs, as hosts autosave off the main
// thread), held after taking the queue (HostLines::writing_for_tests) until
// setActive()'s own write_log() has begun. Before the fix that call found
// the queue empty and returned with the line unwritten, as the estimate
// search's thread once made estimate_waits read an empty log on Windows.
namespace log_race {
std::atomic<Processor*> instance{nullptr};
std::atomic<bool> taken{false};
std::thread saver;
std::thread::id main_thread;
void stage(int at) {
    if (at == 0 && std::this_thread::get_id() == main_thread && !saver.joinable()) {
        saver = std::thread([] { instance.load()->getState(nullptr); });
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        while (!taken && std::chrono::steady_clock::now() < until)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    } else if (at == 1 && std::this_thread::get_id() != main_thread && !taken.exchange(true)) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    }
}
} // namespace log_race
void log_written_on_return() {
    HostApplication context;
    Processor p;
    SpeakerArrangement mono = SpeakerArr::kMono;
    ProcessSetup setup{kRealtime, kSample32, 256, 48000};
    require(p.initialize(&context) == kResultOk &&
                p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk &&
                p.setupProcessing(setup) == kResultOk,
            "log race initialize");
    log_race::instance = &p;
    log_race::taken = false;
    log_race::main_thread = std::this_thread::get_id();
    std::string text;
    {
        const convolver::test_log::LogSince log(process_log);
        convolver::HostLines::writing_for_tests = log_race::stage;
        // Joined and cleared however this block ends.
        struct Done {
            ~Done() {
                if (log_race::saver.joinable())
                    log_race::saver.join();
                convolver::HostLines::writing_for_tests = nullptr;
            }
        } done;
        const auto activated = p.setActive(true);
        text = log.text(); // Once, straight after the call, as estimate_waits reads it.
        require(activated == kResultOk, "log race activate");
    }
    require(log_race::taken, "log race: the other thread never took the queue");
    require(text.find("Started at 48000 Hz, 1 in, 1 out") != std::string::npos,
            "setActive() returned before its \"Started at\" line was in the log, which a "
            "save on another thread had taken from the queue: " +
                text);
    p.setActive(false);
    p.terminate();
}
// ROBUST-16: every call process() answers without playing the filter is
// accounted for. A call refused for not matching the host's setup (more
// frames than its largest block, other channels than arranged) is a fault:
// Status shows Audio fault, as for an Audio Unit host, and the log says what
// the last one held. The rest are logged, with how often, at the next
// control call that looks for faults (here getState(), as a host's save,
// and each start and stop): audio while inactive as a problem, calls with no
// input or nowhere for the output as notes, the first of each kind at once
// and later ones gathered until a start or stop. Before, each left Status
// and the log as in a good run.
void skipped_blocks_logged() {
    HostApplication context;
    Processor p;
    SpeakerArrangement mono = SpeakerArr::kMono;
    ProcessSetup setup{kRealtime, kSample32, 256, 48000};
    require(p.initialize(&context) == kResultOk &&
                p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk &&
                p.activateBus(kAudio, kInput, 0, true) == kResultOk &&
                p.activateBus(kAudio, kOutput, 0, true) == kResultOk &&
                p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk &&
                p.setProcessing(true) == kResultOk,
            "skipped blocks activate");
    std::array<float, 512> in{}, out{}, wide{};
    float* ins[] = {in.data(), wide.data()};
    float* outs[] = {out.data()};
    AudioBusBuffers input{}, output{};
    input.numChannels = output.numChannels = 1;
    input.channelBuffers32 = ins;
    output.channelBuffers32 = outs;
    ParameterChanges changes(4);
    auto d = process_data(input, output);
    d.outputParameterChanges = &changes;
    d.numSamples = 256;
    require(p.process(d) == kResultOk && changes.getParameterCount() == 0,
            "skipped blocks: a good block");
    const convolver::test_log::LogSince log(process_log);
    MemoryStream saved;
    require(p.getState(&saved) == kResultOk && log.text().find("The host") == std::string::npos,
            "a good block was logged as skipped: " + log.text());
    d.numSamples = 512; // Twice the setup's largest block.
    require(p.process(d) == kInvalidArgument, "skipped blocks: an oversized block was not refused");
    // Fault is value 4 of 0 to 7 (as in faults_and_status).
    int32 offset = -1;
    ParamValue value = 0;
    auto* queue = changes.getParameterCount() == 1 ? changes.getParameterData(0) : nullptr;
    require(queue && queue->getParameterId() == status_id && queue->getPointCount() == 1 &&
                queue->getPoint(0, offset, value) == kResultOk && std::abs(value - 4.0 / 7) < 1e-12,
            "a refused oversized block did not write Audio fault to Status");
    require(p.process(d) == kInvalidArgument, "skipped blocks: a second oversized block");
    d.numSamples = 256;
    input.numChannels = 2; // Arranged mono.
    require(p.process(d) == kInvalidArgument,
            "skipped blocks: a block with other channels was not refused");
    input.numChannels = 1;
    d.numInputs = 0; // No input bus.
    require(p.process(d) == kResultOk, "skipped blocks: no input");
    d.numInputs = 1;
    outs[0] = nullptr; // An output channel without a buffer.
    require(p.process(d) == kResultOk && p.process(d) == kResultOk,
            "skipped blocks: no output buffer");
    outs[0] = out.data();
    require(p.process(d) == kResultOk, "skipped blocks: a good block again");
    require(p.getState(&saved) == kResultOk, "skipped blocks save");
    auto text = log.text();
    const auto contains = [&](const std::string& part) {
        return text.find(part) != std::string::npos;
    };
    require(contains("the host passed audio that does not match its setup, such as more frames "
                     "than its largest block, or more or other channels than it arranged (3 "
                     "times)") &&
                contains("The last call it refused had 2 input and 1 output channels; the host "
                         "had arranged 1 and 1.") &&
                contains("The host gave Convolver no input audio for 1 block") &&
                contains("The host gave Convolver nowhere to write its output for 2 blocks") &&
                !contains("while it was not running"),
            "refused and skipped blocks were not logged with their counts: " + text);
    require(p.getState(&saved) == kResultOk && log.text().size() == text.size(),
            "skipped blocks were logged again with no new ones: " + log.text());
    // An episode that ends with an oversized block names its frames.
    d.numSamples = 300;
    require(p.process(d) == kInvalidArgument && p.getState(&saved) == kResultOk,
            "skipped blocks: an oversized block after the first episode");
    d.numSamples = 256;
    text = log.text();
    require(contains("The last call it refused had 300 frames; the host had set up blocks of up "
                     "to 256"),
            "the refused block's frames were not logged: " + text);
    const auto counted = text.size();
    // Another block with no input is gathered, not logged at the next save,
    // and logged at the stop.
    d.numInputs = 0;
    require(p.process(d) == kResultOk && p.getState(&saved) == kResultOk &&
                log.text().size() == counted,
            "a second block with no input was logged at once: " + log.text());
    d.numInputs = 1;
    p.setProcessing(false);
    require(p.setActive(false) == kResultOk, "skipped blocks deactivate");
    text = log.text();
    require(text.substr(counted).find("The host gave Convolver no input audio for 1 block") !=
                std::string::npos,
            "the gathered block with no input was not logged at the stop: " + text);
    // Audio while inactive, and a malformed call then, are refused and
    // logged at the next start; an empty call is not refused.
    require(p.process(d) == kInvalidArgument, "skipped blocks: audio while inactive");
    d.numSamples = 0;
    require(p.process(d) == kResultOk, "skipped blocks: an empty call while inactive");
    d.numInputs = 2;
    require(p.process(d) == kInvalidArgument, "skipped blocks: a malformed call while inactive");
    d.numInputs = 1;
    require(p.setActive(true) == kResultOk, "skipped blocks reactivate");
    require(log.text().find("The host asked Convolver to process 2 blocks while it was not "
                            "running") != std::string::npos,
            "audio while inactive was not logged: " + log.text());
    p.setActive(false);
    p.terminate();
}
// PLUG-38: a preset or undo that holds the filter already playing and
// changes only Gain keeps the filter and its history. A long tail is excited,
// the input stops, the same filter arrives as state with Gain at -6 dB, and
// the tail rings on as if nothing had arrived, ramping to the new Gain over
// 64 frames (plus one, PLUG-19) instead of falling silent after a
// replacement's crossfade. State the host marks as a project being opened
// (`project`) still replaces the filter, without a reset, so a reopened
// project keeps nothing from before. The PLUG-2 harness's
// same-filter-restore case checks the same in every format without a
// settings change, and that a reset still clears history.
void same_filter_restore(bool project) {
    HostApplication context;
    Processor p;
    prepare(p, context, SpeakerArr::kMono, "same filter");
    std::mt19937 random(0x38);
    std::uniform_real_distribution<float> unit(-1, 1);
    constexpr std::size_t taps = 3000, block = 100, at = 1200, frames = at + taps + 2 * block;
    std::vector<float> impulse(taps);
    for (std::size_t i = 0; i < taps; ++i)
        impulse[i] = unit(random) * .05f * static_cast<float>(std::exp(-double(i) / 1500));
    convolver::HostState playing;
    playing.configuration =
        convolver::Configuration{48000, 1, 1, 0, {}, {}, {{impulse, {{0, 1}}, {{0, 1}}}}};
    playing.settings = convolver::HostSettings{};
    auto quieter = playing;
    quieter.settings->gain_db = -6;
    MemoryStream first;
    const auto second =
        project ? std::make_unique<ProjectStream>() : std::make_unique<MemoryStream>();
    require(write_state(&first, playing) && write_state(second.get(), quieter),
            "same filter states");
    first.seek(0, IBStream::kIBSeekSet, nullptr);
    second->seek(0, IBStream::kIBSeekSet, nullptr);
    require(p.setState(&first) == kResultOk, "same filter restore");
    ProcessSetup setup{kRealtime, kSample32, static_cast<int32>(block), 48000};
    start_processing(p, setup, "same filter activate");
    std::vector<float> input(frames), output(frames);
    for (std::size_t t = 0; t < at; ++t)
        input[t] = unit(random);
    for (std::size_t start = 0; start < frames; start += block) {
        if (start == at)
            require(p.setState(second.get()) == kResultOk,
                    "same filter with a Gain change refused");
        FloatBlock<1> buffers({input.data() + start}, {output.data() + start},
                              static_cast<int32>(block));
        require(p.process(buffers.data) == kResultOk, "same filter process");
    }
    require(p.getLatencySamples() == latency_samples, "same filter changed the latency");
    // The uninterrupted tail, in double precision, then the Gain applied.
    const double gain = std::pow(10.0, -6.0 / 20);
    const std::size_t settled = at + 64 + 1, faded = at + 256 + 1;
    double peak = 0, error = 0, ramp_error = 0, late = 0, after_fade = 0;
    for (std::size_t t = 0; t < frames; ++t) {
        require(std::isfinite(output[t]), "non-finite output during state restore");
        double wet = 0;
        for (std::size_t i = 0; i < taps && i <= t; ++i)
            wet += double(impulse[i]) * input[t - i];
        peak = std::max(peak, std::abs(wet));
        if (t >= at + 300)
            late = std::max(late, std::abs(wet));
        if (t >= faded)
            after_fade = std::max(after_fade, double(std::abs(output[t])));
        if (t < at || (!project && t >= settled)) {
            error = std::max(error, std::abs(output[t] - (t < at ? wet : gain * wet)));
        } else if (!project && t < settled) { // On the ramp: between the old level and the new.
            const double lo = std::min(gain * wet, wet), hi = std::max(gain * wet, wet);
            ramp_error = std::max({ramp_error, lo - output[t], output[t] - hi});
        }
    }
    const double relative = error / peak;
    require(late > .01, "same filter: the test tail is too quiet to show history");
    if (project) {
        // Replaced: the fresh filter has heard nothing since the input stopped.
        require(relative < 2e-6, "same filter as a project: the output before it changed");
        require(after_fade == 0, "a project holding the playing filter kept its history");
    } else {
        std::cout << "same filter with a Gain change: relative error " << relative
                  << " against the uninterrupted tail\n";
        require(relative < 2e-6,
                "a same-filter state with a Gain change lost the filter's history");
        require(ramp_error < 2e-6 * peak, "the Gain ramp left the old and new levels");
    }
    stop_and_terminate(p);
}
// PERF-26 (jrp's review of 7bd024f): getState() encodes outside the lock,
// from a snapshot taken under it. A restore that lands between the two
// must not reach the saved state: its taps, preset name and settings all
// come from the one moment the snapshot was taken, and the next save has
// the restored state whole.
namespace saving {
Processor* processor = nullptr;
IBStream* replacement = nullptr;
int calls = 0;
void restore_mid_save() {
    if (calls++ == 0) {
        replacement->seek(0, IBStream::kIBSeekSet, nullptr);
        require(processor->setState(replacement) == kResultOk, "overlapping save: restore");
    }
}
} // namespace saving
void save_overlapping_replacement() {
    HostApplication context;
    Processor p;
    require(p.initialize(&context) == kResultOk, "overlapping save initialize");
    SpeakerArrangement stereo = SpeakerArr::kStereo;
    require(p.setBusArrangements(&stereo, 1, &stereo, 1) == kResultOk, "overlapping save buses");
    const auto state = [](float tap, const char* name, double gain, double mix) {
        convolver::HostState s;
        std::vector<float> impulse(4096, 0.f);
        impulse[7] = tap;
        s.configuration = convolver::Configuration{
            48000, 2, 2, 0, {}, {}, {{impulse, {{0, 1}}, {{0, 1}}}, {impulse, {{1, 1}}, {{1, 1}}}}};
        s.preset_name = name;
        s.settings = convolver::HostSettings{};
        s.settings->gain_db = gain;
        s.settings->mix = mix;
        return s;
    };
    const auto first = state(.5f, "First", -3, .75), second = state(.25f, "Second", -9, .5);
    MemoryStream a, b;
    require(write_state(&a, first) && write_state(&b, second), "overlapping save states");
    require(p.setState(rewound(a)) == kResultOk, "overlapping save: first restore");
    saving::processor = &p;
    saving::replacement = &b;
    saving::calls = 0;
    saving_for_tests = saving::restore_mid_save;
    MemoryStream saved;
    const auto result = p.getState(&saved);
    saving_for_tests = nullptr;
    require(result == kResultOk && saving::calls == 1, "overlapping save: save");
    require(p.saved_state().preset_name == "Second", "overlapping save: the restore did not land");
    const auto kept = read_state(rewound(saved));
    require(kept.preset_name == "First" && kept.settings == first.settings &&
                convolver::encode_host_state(kept) == convolver::encode_host_state(first),
            "overlapping save: taps, preset name and settings not from one snapshot");
    require(convolver::encode_host_state(saved_state(p, "overlapping save: next save")) ==
                convolver::encode_host_state(second),
            "overlapping save: the next save is not the restored state");
    p.terminate();
}
// VST3-16: Latency choices and filter replacements while the audio thread
// plays. Each choice replaces the processor at once, so the control side
// must not free the previous one while process() still uses it (the
// sanitizer build reports a use after free if it does). Between
// changes the control side waits until the audio thread has finished
// another block, so every change is made while the audio thread is running;
// whether it lands inside a process() call is up to the scheduler, so this
// is a stress test of the handover, not a deterministic interleaving.
void latency_while_playing() {
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    prepare_connected(context, handler, p, c, SpeakerArr::kMono, "playing latency");
    const auto half = tap_state(48000, .5f), quarter = tap_state(48000, .25f);
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    require(p.setState(half.get()) == kResultOk && p.setupProcessing(setup) == kResultOk &&
                p.setActive(true) == kResultOk && p.setProcessing(true) == kResultOk,
            "playing latency activate");
    std::vector<uint32> read_at_restart;
    handler.on_restart = record_latency(p, read_at_restart);
    std::array<float, 512> in{}, out{};
    FloatBlock<1> buffers({in.data()}, {out.data()}, 512);
    auto& d = buffers.data;
    in.fill(1);
    std::atomic<bool> stop{false}, failed{false};
    std::atomic<int> blocks{0};
    std::thread audio([&] {
        while (!stop.load()) {
            if (p.process(d) != kResultOk)
                failed.store(true);
            blocks.fetch_add(1);
        }
    });
    struct Finish { // A failed check below must not leave the thread running.
        std::atomic<bool>& stop;
        std::thread& audio;
        ~Finish() {
            stop.store(true);
            if (audio.joinable())
                audio.join();
        }
    } finish{stop, audio};
    const auto after_a_block = [&] {
        const auto seen = blocks.load();
        while (blocks.load() == seen && !failed.load())
            std::this_thread::yield();
    };
    std::size_t chosen = latency_samples,
                playing = latency_samples; // The controller's and the processor's.
    float gain = .5f;                      // The filter that plays.
    std::vector<uint32> expected;
    for (int i = 0; i < 24; ++i) {
        after_a_block();
        if (i % 3 == 2) { // A replacement filter, whose state resets the Latency to the default.
            auto& next = i % 2 ? quarter : half;
            gain = i % 2 ? .25f : .5f;
            require(p.setState(rewound(*next)) == kResultOk, "playing latency filter");
            // VST3-26: the restore's Latency, which the host reads again.
            if (playing != latency_samples)
                expected.push_back(static_cast<uint32>(latency_samples));
            playing = latency_samples;
            after_a_block();
        }
        // A choice the controller does not hold and the processor does not
        // play, so every one replaces the processor.
        auto at = static_cast<std::size_t>(i);
        auto frames = convolver::host_latencies[at % convolver::host_latencies.size()];
        while (frames == chosen || frames == playing)
            frames = convolver::host_latencies[++at % convolver::host_latencies.size()];
        chosen = playing = frames;
        expected.push_back(static_cast<uint32>(frames));
        require(c.setParamNormalized(latency_id, normalized_latency(frames)) == kResultOk &&
                    p.getLatencySamples() == frames,
                "a Latency chosen while playing is not the one in use");
    }
    after_a_block();
    stop.store(true);
    audio.join();
    require(!failed.load(), "process() failed while the Latency changed");
    require(read_at_restart == expected, "a Latency read while playing was not the one chosen");
    // The last filter at the last Latency.
    const auto [at, value] = measure_impulse(p, d, in, out);
    require(at == static_cast<int>(chosen) && std::abs(value - gain) < 1e-6,
            "the last filter at the last Latency did not play");
    handler.on_restart = nullptr;
    deactivate(p);
    disconnect_and_terminate(p, c);
}
// PERF-72: a restored state with another filter and another Latency, while
// playing, prepares its filter once, for the new Latency (it used to be
// prepared at the old Latency and then again), plays it at once and asks the
// host to read the Latency again. If the new Latency's processor cannot be
// built, the filter plays at the old Latency and the log says why.
namespace prepared_once {
int preparations = 0;
void count() {
    ++preparations;
}
} // namespace prepared_once
void restore_latency_prepared_once() {
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    prepare_connected(context, handler, p, c, SpeakerArr::kMono, "prepared-once");
    const auto one_tap = [](float gain, std::size_t latency) {
        return tap_state(48000, gain, convolver::HostSettings{0, 1, latency});
    };
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    const auto first = one_tap(.5f, 512);
    require(p.setState(first.get()) == kResultOk && p.setupProcessing(setup) == kResultOk &&
                p.setActive(true) == kResultOk && p.setProcessing(true) == kResultOk,
            "prepared-once activate");
    std::vector<uint32> read_at_restart;
    handler.on_restart = record_latency(p, read_at_restart);
    std::array<float, 512> in{}, out{};
    FloatBlock<1> buffers({in.data()}, {out.data()}, 512);
    auto& d = buffers.data;
    require(measure_impulse(p, d, in, out).frame == 512, "the first filter at 512 frames");
    {
        const convolver::test_log::LogSince log(process_log);
        const auto next = one_tap(.25f, 2048);
        convolver::preparing_filter_for_tests = prepared_once::count;
        prepared_once::preparations = 0;
        const auto restored = p.setState(next.get());
        convolver::preparing_filter_for_tests = nullptr;
        require(restored == kResultOk && prepared_once::preparations == 1,
                "a restore that changes Latency prepared its filter " +
                    std::to_string(prepared_once::preparations) + " times");
        require(p.settings().latency == 2048 && p.getLatencySamples() == 2048 &&
                    read_at_restart == std::vector<uint32>{2048},
                "the restored Latency is not the one the host reads, or was not read once");
        require(log.text().find("Latency changed from 512 to 2048 frames") != std::string::npos,
                "the restored Latency's change was not logged");
        const auto [at, value] = measure_impulse(p, d, in, out);
        require(at == 2048 && std::abs(value - .25f) < 1e-6,
                "the restored filter did not play at the restored Latency");
    }
    // The new Latency's processor cannot be built: the filter is prepared
    // at the Latency playing, and the log says why the new one is not used.
    {
        const convolver::test_log::LogSince log(process_log);
        read_at_restart.clear();
        const auto next = one_tap(.5f, 1024);
        latency_preparation_for_tests = [] { throw std::runtime_error("no memory for the test"); };
        const auto restored = p.setState(next.get());
        latency_preparation_for_tests = nullptr;
        require(restored == kResultOk && p.settings().latency == 1024 &&
                    p.getLatencySamples() == 2048 && read_at_restart.empty(),
                "a Latency that could not be built changed the latency the host reads");
        require(log.text().find("Latency 1024 frames could not be applied, so the plug-in keeps "
                                "2048 frames: no memory for the test") != std::string::npos,
                "a restored Latency that could not be built was not explained");
        const auto [at, value] = measure_impulse(p, d, in, out);
        require(at == 2048 && std::abs(value - .5f) < 1e-6,
                "the restored filter did not play at the Latency in use");
    }
    handler.on_restart = nullptr;
    deactivate(p);
    disconnect_and_terminate(p, c);
}
// PERF-72 (jrp's review of PR 696): a restore that brings another Latency
// hands its new processor to process() only once the restored Gain is where
// process() reads it. An audio block played on another thread the moment the
// processor is offered (offered_for_tests) plays the new filter at the
// restored −20 dB, never at the old 0 dB.
namespace offered {
Processor* processor = nullptr;
float heard = -1;
uint32 latency = 1; // getLatencySamples() as the processor is offered.
void play_now() {
    latency = processor->getLatencySamples();
    std::thread audio([] {
        std::array<float, 512> in{}, out{};
        in[100] = 1; // Past any gain ramp at the processor's start.
        FloatBlock<1> buffers({in.data()}, {out.data()}, 512);
        if (processor->process(buffers.data) == kResultOk)
            heard = out[100];
    });
    audio.join();
}
} // namespace offered
void restored_settings_before_handover() {
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    prepare_connected(context, handler, p, c, SpeakerArr::kMono, "handover");
    const auto state = [](double gain_db, std::size_t latency) {
        return tap_state(48000, 1.f, convolver::HostSettings{gain_db, 1, latency});
    };
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    const auto first = state(0, 512);
    require(p.setState(first.get()) == kResultOk && p.setupProcessing(setup) == kResultOk &&
                p.setActive(true) == kResultOk && p.setProcessing(true) == kResultOk,
            "handover activate");
    play_block(p, 1, 1, 512);
    offered::processor = &p;
    offered::heard = -1;
    offered_for_tests = offered::play_now;
    const auto quieter = state(-20, 0);
    const auto restored = p.setState(quieter.get());
    offered_for_tests = nullptr;
    require(restored == kResultOk && p.settings().latency == 0, "the quieter state not restored");
    require(offered::latency == 0,
            "the latency the host reads was " + std::to_string(offered::latency) +
                " while the restored Latency 0 already played (jrp's audit, 17 December 2026)");
    require(std::abs(offered::heard - .1f) < 1e-4,
            "the block played as the processor was offered heard " +
                std::to_string(offered::heard) + ", not the restored Gain's 0.1");
    deactivate(p);
    disconnect_and_terminate(p, c);
}
// DIAG-47 (the outside review of 19 December 2026): the figures logged for
// a refused call are that call's. A block passes process()'s check and is
// held (holding_for_tests) while the host shrinks its largest block below
// it (setupProcessing() while active), so HostProcessor refuses and counts
// the call itself. The log names that block's frames and the new largest
// block, not an earlier refusal's, nor the frames of the part of the block
// that bypass automation split off.
namespace refusal {
std::atomic<bool> inside{false}, leave{false};
void hold_block() {
    inside.store(true);
    while (!leave.load())
        std::this_thread::yield();
}
} // namespace refusal
void refusal_figures_are_the_calls() {
    HostApplication context;
    Processor p;
    SpeakerArrangement mono = SpeakerArr::kMono;
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    require(p.initialize(&context) == kResultOk &&
                p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk &&
                p.activateBus(kAudio, kInput, 0, true) == kResultOk &&
                p.activateBus(kAudio, kOutput, 0, true) == kResultOk &&
                p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk &&
                p.setProcessing(true) == kResultOk,
            "refusal figures activate");
    std::array<float, 1024> in{}, out{};
    FloatBlock<1> buffers({in.data()}, {out.data()}, 1024);
    auto& d = buffers.data;
    const convolver::test_log::LogSince log(process_log);
    MemoryStream saved;
    // An earlier refusal, logged.
    d.numSamples = 600;
    require(p.process(d) == kInvalidArgument && p.getState(&saved) == kResultOk,
            "refusal figures: an oversized block");
    auto text = log.text();
    require(text.find("The last call it refused had 600 frames; the host had set up blocks of "
                      "up to 512") != std::string::npos,
            "refusal figures: the first refusal was not logged: " + text);
    const auto first = text.size();
    struct Unhook { // A failed check below must not leave the hook set.
        ~Unhook() {
            holding_for_tests = nullptr;
        }
    } unhook;
    holding_for_tests = refusal::hold_block;
    d.numSamples = 400;
    // Bypass automation splits the block: its first 100 frames play, and
    // the rest is refused, but the figures are the call's.
    ParameterChanges automation(1);
    add_edit(automation, bypass_id, 0, 100);
    d.inputParameterChanges = &automation;
    std::atomic<tresult> played{kResultOk};
    std::thread audio([&] { played.store(p.process(d)); });
    while (!refusal::inside.load())
        std::this_thread::yield();
    holding_for_tests = nullptr;
    ProcessSetup smaller{kRealtime, kSample32, 256, 48000};
    const bool shrunk = p.setupProcessing(smaller) == kResultOk;
    refusal::leave.store(true);
    audio.join();
    require(shrunk && played.load() == kInvalidArgument,
            "refusal figures: the held block was not refused once the largest block shrank");
    require(p.getState(&saved) == kResultOk, "refusal figures save");
    text = log.text().substr(first);
    require(text.find("The last call it refused had 400 frames; the host had set up blocks of "
                      "up to 256") != std::string::npos &&
                text.find("600 frames") == std::string::npos,
            "refusal figures: the call HostProcessor refused was explained with other figures: " +
                text);
    stop_and_terminate(p);
}
// VST3-16 and PLUG-39 step 3: the same handover, step by step. process() is
// held inside a block (holding_for_tests) while another thread chooses a new
// Latency. The choice returns while process() still holds the old
// processor, the new Latency is reported at once, the old processor is not
// freed while process() uses it, even after setProcessing(), the other
// reader, has held and let go of the new one, or by a later control call
// (freeing_processor_for_tests; AddressSanitizer would also see the block
// play a freed one), a control call after the block frees it, and the next
// block plays the new processor.
namespace handover {
std::atomic<bool> inside{false}, leave{false};
std::atomic<int> freed{0};
void hold_block() {
    inside.store(true);
    while (!leave.load())
        std::this_thread::yield();
}
void note_freeing() {
    freed.fetch_add(1);
}
} // namespace handover
void latency_handover_does_not_wait() {
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    prepare_connected(context, handler, p, c, SpeakerArr::kMono, "handover");
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    start_processing(p, setup, "handover activate");
    std::array<float, 512> in{}, out{};
    FloatBlock<1> buffers({in.data()}, {out.data()}, 512);
    auto& d = buffers.data;
    struct Unhook { // A failed check below must not leave the hooks set.
        ~Unhook() {
            holding_for_tests = nullptr;
            convolver::freeing_processor_for_tests = nullptr;
        }
    } unhook;
    holding_for_tests = handover::hold_block;
    convolver::freeing_processor_for_tests = handover::note_freeing;
    std::atomic<tresult> played{kResultFalse};
    std::thread audio([&] { played.store(p.process(d)); });
    while (!handover::inside.load())
        std::this_thread::yield();
    holding_for_tests = nullptr; // process() is held inside its block.
    std::atomic<bool> chosen{false};
    std::thread control([&] {
        c.setParamNormalized(latency_id, normalized_latency(1024));
        chosen.store(true);
    });
    // The choice returns while the block is held; a choice that waited for
    // it would never return, so give up after ten seconds.
    const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    while (!chosen.load() && std::chrono::steady_clock::now() < limit)
        std::this_thread::yield();
    const bool returned = chosen.load();
    const auto reported = p.getLatencySamples();
    // setProcessing(), the other reader, adopts the new processor meanwhile;
    // letting it go must not let go of the one process() holds.
    const bool started = returned && p.setProcessing(true) == kResultOk;
    // A later control call while the block still holds the old processor.
    const bool saved = started && [&] {
        MemoryStream state;
        return p.getState(&state) == kResultOk;
    }();
    const int freed_while_held = handover::freed.load();
    handover::leave.store(true);
    control.join();
    audio.join();
    require(returned, "choosing a Latency waited for process() to finish its block");
    require(reported == 1024, "the new Latency was not reported while the old block played");
    require(started && saved && freed_while_held == 0,
            "a replaced processor was freed while process() held it");
    require(played.load() == kResultOk, "the held block failed");
    // The next control call frees it; the next block plays the new processor.
    MemoryStream state;
    require(p.getState(&state) == kResultOk && handover::freed.load() == 1,
            "the replaced processor was not freed by the next control call");
    // An impulse comes out 1024 frames later, which only the new processor
    // does (the old one delayed by none).
    const int at = measure_impulse(p, d, in, out, 4).frame;
    require(p.getLatencySamples() == 1024 && at == 1024,
            "the next blocks did not play the new processor");
    deactivate(p);
    disconnect_and_terminate(p, c);
}
using ::convolver::test::write_impulse_wav;
// PLUG-42, jrp's review of #258: an IR file or .cfg chosen in the window
// while the host plays, with no filter that suits it playing, is kept as a
// preset is (it was refused and the project saved a failed load), and plays
// once the host starts the plug-in with buses that suit it; one chosen while
// a suiting filter plays is still refused. EDGE-1: a list with no entry for
// the host's configuration is kept the same way (here one keeping a single
// entry, so that filter alone).
void chosen_file_kept_until_it_fits() {
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    prepare_connected(context, handler, p, c, SpeakerArr::kStereo, "chosen kept:");
    SpeakerArrangement surround = SpeakerArr::k51;
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    start_processing(p, setup, "chosen kept: activate");
    play_block(p, 2, 2, 64); // The host plays: its configuration is settled.
    const auto folder = ::convolver::test::create_temp_folder("convolver-vst3-chosen-kept");
    write_impulse_wav(folder / "slow.wav", 44100, 2, 8);
    write_impulse_wav(folder / "band.wav", 48000, 1, 8);
    std::ofstream(folder / "crossover.cfg")
        << "48000 2 6 0\n0 0\n0 0 0 0 0 0\nband.wav\n0\n0\n0\nband.wav\n0\n1\n5\n";
    std::ofstream(folder / "slow.txt") << "slow.wav\n";
    const auto saved = [&] { return saved_state(p, "chosen kept: save"); };
    // A list with no 48 kHz entry: kept, silent with the reason.
    require(c.load_file((folder / "slow.txt").string()) &&
                p.status().text.find("Silent, waiting for 44100 Hz") == 0,
            ("a list with no fitting entry: " + p.status().text).c_str());
    // The WAV for another rate: kept, silent with the reason, saved.
    require(c.load_file((folder / "slow.wav").string()),
            "a 44.1 kHz WAV chosen with nothing playing refused");
    require(p.status().text.find("Silent, waiting for 44100 Hz") == 0,
            ("the kept WAV: " + p.status().text).c_str());
    auto state = saved();
    require(state.configuration && state.configuration->sample_rate == 44100 && !state.failed,
            "the kept WAV not saved as the filter");
    // The crossover .cfg on stereo buses: the WAV plays nothing, so it is
    // kept too, the latest choice.
    require(c.load_file((folder / "crossover.cfg").string()),
            "a crossover chosen on stereo buses with nothing playing refused");
    state = saved();
    require(state.configuration && state.configuration->output_channels == 6 && !state.failed,
            "the kept crossover not saved as the filter");
    // The host restarts the plug-in with six channels: it plays.
    deactivate(p);
    require(p.setBusArrangements(&surround, 1, &surround, 1) == kResultOk &&
                p.setActive(true) == kResultOk,
            "chosen kept: 5.1 restart");
    p.setProcessing(true);
    play_block(p, 6, 6, 64);
    require(!p.failure() && p.status().text ==
                                "Filter loaded: 48000 Hz, 2 in, 6 out; plug-in inputs 3-6 "
                                "ignored.",
            ("the kept crossover on six channels: " + p.status().text).c_str());
    // Now a suiting filter plays: the WAV is refused, and the crossover stays.
    require(!c.load_file((folder / "slow.wav").string()),
            "a 44.1 kHz WAV accepted while the crossover played");
    state = saved();
    require(state.configuration && state.configuration->output_channels == 6,
            "the refused WAV replaced the playing crossover");
    deactivate(p);
    p.disconnect(&c);
    c.disconnect(&p);
    p.terminate();
    c.terminate();
    std::filesystem::remove_all(folder);
}
// VST3-3: the processor sends the window's report with the status, the
// controller keeps it, and a filter file chosen in the window loads through
// a message as a state restore would, marking the project changed.
void report_and_files() {
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    require(initialize_pair(context, handler, p, c), "report initialize");
    require(!c.report() && c.diagnostics().empty() && !c.meters(), "a report before connecting");
    require(connect_pair(p, c), "report connect");
    auto report = c.report();
    require(shown(report).status_name == "No filter" &&
                shown(report).title.find("VST3 #") != std::string::npos &&
                shown(report).filter_name == "No filter loaded",
            "report of an empty instance");
    require(c.diagnostics().find("Recent Convolver log lines for VST3 #") != std::string::npos,
            "diagnostics text");
    // PLUG-10: no meters before the host starts the plug-in.
    require(!c.meters() && c.diagnostics().find("Output meters: none") != std::string::npos,
            "meters before activation");
    SpeakerArrangement mono = SpeakerArr::kMono;
    require(p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk, "report buses");
    activate_audio_buses(p);
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    activate_processing(p, setup, "report activate");
    report = c.report();
    require(shown(report).sample_rate == 48000, "report rate after activation");
    // A window reads twice a second; the host is asked to reread the
    // parameters only when the Status line changes. PERF-64: an unchanged
    // report is not built again.
    handler.restarts.clear();
    const auto built = convolver::host_reports_built();
    for (int i = 0; i < 4; ++i)
        require(c.report() == report, "an idle window's report changed");
    require(convolver::host_reports_built() == built,
            "an idle window's reads built " +
                std::to_string(convolver::host_reports_built() - built) + " reports");
    require(std::none_of(handler.restarts.begin(), handler.restarts.end(),
                         [](int32 f) { return (f & kParamValuesChanged) != 0; }),
            "an unchanged report asked the host to reread the parameters");
    // A Gain the host changed reaches the report when the window asks again.
    ParameterChanges gain;
    add_edit(gain, gain_id, normalized_gain(-12));
    require(flush_changes(p, &gain) == kResultOk, "report gain");
    require(c.report() != report, "report not refreshed on request");
    require(convolver::host_reports_built() == built + 1,
            "the Gain change built " + std::to_string(convolver::host_reports_built() - built) +
                " reports, not one");
    // So does one the window made: the Latency menu, through the controller.
    report = c.report();
    require(c.setParamNormalized(latency_id, normalized_latency(256)) == kResultOk,
            "report latency");
    require(c.report() != report, "the window's Latency change not in the next report");
    report = c.report();
    const auto settled = convolver::host_reports_built();
    c.report();
    require(convolver::host_reports_built() == settled,
            "a read after the Latency change built a report");

    const auto folder = ::convolver::test::create_temp_folder("convolver-vst3-files");
    const auto good = folder / "room.wav", wrong = folder / "other rate.wav";
    write_impulse_wav(good, 48000, 1, 8);
    write_impulse_wav(wrong, 44100, 1, 8);
    // Accepted: the filter plays, the report names the file, the host is told
    // the project changed, and the saved state holds the filter.
    handler.edits.clear();
    require(c.load_file(good.string()) && handler.dirty == 1, "file not loaded");
    // A host that hears setDirty is shown no edit (VST3-17 is for the others).
    require(handler.edits.empty(), "a load reported an edit to a host that offers setDirty");
    report = c.report();
    require(shown(report).status_name == "Active" && shown(report).filter_name == "room.wav",
            "report after loading a file");
    auto f = p.failure();
    require(!f, "a loaded file left a failure");
    const auto state = saved_state(p, "save after loading a file");
    require(state.configuration && state.configuration->sample_rate == 48000 &&
                std::abs(state.configuration->paths.at(0).impulse.at(0) - .5f) < 1e-4,
            "saved state does not hold the file's filter");
    // PLUG-10: the window reads the playing processor's meters, which the
    // accepted file started afresh, and resets them.
    auto meters = c.meters();
    require(meters && meters->outputs.size() == 1 && meters->frames == 0 &&
                meters->sample_rate == 48000,
            "meters after loading a file");
    // Refused: the filter stays, the report says why, the project is not
    // marked changed.
    play_block(p, 1, 1, 64); // PLUG-27: refused only while the host plays audio.
    meters = c.meters();
    require(meters && meters->frames == 64 &&
                c.diagnostics().find("Output meters, since") != std::string::npos,
            "meters after a block");
    // EDGE-23: the block was timed, within the time the whole call took
    // measured outside it, against the host's largest block (512 frames).
    {
        const auto t = meters->processing;
        require(t.calls == 1 && t.frames == 64 && t.block == 512 && t.overruns <= 1 &&
                    t.longest == t.nanoseconds && !t.offline,
                "processing time after a block: " + std::to_string(t.calls) + " calls");
        const auto began = std::chrono::steady_clock::now();
        play_block(p, 1, 1, 3); // A block the host split: two calls, both timed.
        play_block(p, 1, 1, 509);
        const auto outside = std::chrono::steady_clock::now() - began;
        const auto split = c.meters()->processing;
        require(split.calls == 3 && split.frames == 576 &&
                    split.nanoseconds - t.nanoseconds <=
                        static_cast<std::uint64_t>(
                            std::chrono::duration_cast<std::chrono::nanoseconds>(outside).count()),
                "a split block's time: " + std::to_string(split.nanoseconds - t.nanoseconds) +
                    " ns");
        play_block(p, 1, 1, 0); // A call with no frames (parameters only): not timed.
        require(c.meters()->processing.calls == 3, "a call with no frames was timed");
    }
    // EDGE-20: the input as it came in, before the filter's 0.5.
    {
        Block loud(1, 1, 64);
        loud.in[0][5] = -1.25f;
        require(p.process(loud.data) == kResultOk, "a loud block");
        const auto inputs = c.meters()->inputs;
        require(inputs.size() == 1 && inputs[0].peak == 1.25f && inputs[0].full == 1,
                "the input's peak");
    }
    c.reset_meters();
    require(c.meters()->frames == 0 && c.meters()->inputs.at(0).peak == 0,
            "Clear Peaks through the controller");
    // EDGE-23: Clear Peaks starts the processing time afresh too; an offline
    // render's call is noted, not timed.
    require(c.meters()->processing.calls == 0, "processing time after Clear Peaks");
    play_block(p, 1, 1, 64, kOffline);
    play_block(p, 1, 1, 64, kPrefetch); // Nuendo's offline prefetch: not real time either.
    require(c.meters()->processing.calls == 0 && c.meters()->processing.offline &&
                c.diagnostics().find("no real-time blocks measured") != std::string::npos &&
                c.diagnostics().find("\nOffline render: not measured") != std::string::npos,
            "an offline call timed, or not said");
    play_block(p, 1, 1, 64);
    require(c.meters()->processing.calls == 1 &&
                c.diagnostics().find("overrun count use the host's largest block (512 frames") !=
                    std::string::npos,
            "Copy Diagnostics' processing time:\n" + c.diagnostics());
    require(!c.load_file(wrong.string()) && handler.dirty == 1, "a wrong-rate file accepted");
    f = p.failure();
    require(f && f->request.source == convolver::HostFilterSource::file &&
                f->request.path == wrong.string(),
            "the refused file is not the failure's request");
    report = c.report();
    require(shown(report).filter_name == "room.wav" && !shown(report).filter_note().empty(),
            "report after a refused file");
    require(!c.load_file(""), "an empty path accepted");
    std::filesystem::remove_all(folder);
    p.setActive(false);
    disconnect_and_terminate(p, c);
}
// PLUG-33: a file chosen in the window follows the rule a preset follows
// (PLUG-23). REAPER gives the plug-in on a six-channel track 6 inputs and 6
// outputs; the 2-in, 6-out crossover chosen there was refused with a Fix
// asking for 2 inputs, though its preset played.
void chosen_file_on_wider_bus() {
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    prepare_connected(context, handler, p, c, SpeakerArr::k51, "wider bus");
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    activate_processing(p, setup, "wider bus: activate");
    const auto folder = ::convolver::test::create_temp_folder("convolver-vst3-wider");
    write_impulse_wav(folder / "band.wav", 48000, 1, 8);
    std::ofstream(folder / "filter.cfg")
        << "48000 2 6 0\n0 0\n0 0 0 0 0 0\nband.wav\n0\n0\n0\nband.wav\n0\n1\n5\n";
    std::ofstream(folder / "fewer outputs.cfg") << "48000 2 2 0\n0 0\n0 0\nband.wav\n0\n0\n0\n";
    require(c.load_file((folder / "filter.cfg").string()),
            "the crossover chosen on 6 inputs refused");
    require(!p.failure(), "the chosen crossover left a failure");
    const auto status = p.status();
    require(status.status == convolver::HostStatus::active &&
                status.text == "Filter loaded: 48000 Hz, 2 in, 6 out; plug-in inputs 3-6 ignored.",
            ("status: " + status.text).c_str());
    // Saved with its own counts, as the preset of the same filter is.
    const auto state = saved_state(p, "wider bus: save");
    require(state.configuration && state.configuration->input_channels == 2 &&
                state.configuration->output_channels == 6,
            "the chosen crossover saved with other channel counts");
    // Outputs stay exact: a filter for 2 outputs is still refused while the
    // host plays, and the crossover keeps playing.
    play_block(p, 6, 6, 64);
    require(!c.load_file((folder / "fewer outputs.cfg").string()),
            "a 2-out filter chosen on 6 outputs");
    const auto f = p.failure();
    require(f && f->kind == convolver::HostFailureKind::channels &&
                p.status().text.find("previous filter kept") != std::string::npos,
            ("the refused file: " + p.status().text).c_str());
    // A list with no 6-input entry: the 2-in entry plays, and the window's
    // reference lines say which entry (jrp, 12 November 2026: the choice
    // must be clear to the user).
    std::ofstream(folder / "mono.cfg") << "48000 1 6 0\n0\n0 0 0 0 0 0\nband.wav\n0\n0\n0\n";
    std::ofstream(folder / "layouts.txt") << "mono.cfg\nfilter.cfg\n";
    require(c.load_file((folder / "layouts.txt").string()) && !p.failure(),
            "a list chosen on 6 inputs refused");
    const auto report = shown(c.report());
    std::string reference;
    for (const auto& [label, value] : report.reference)
        reference += label + ": " + value + "\n";
    require(reference.find("List entry: filter.cfg (entry 2; the list keeps 2 entries)\n") !=
                std::string::npos,
            ("the report does not name the list entry: " + reference).c_str());
    std::filesystem::remove_all(folder);
    p.setActive(false);
    disconnect_and_terminate(p, c);
}
// PLUG-26: a Convolver .vstpreset chosen in the window loads as one from the
// host's preset menu does: its filter, and the Gain, Mix and Latency it
// holds (jrp, 8 November 2026), which the controller reports to the host as
// edits, one gesture each, so the host's parameters and the state it saves
// agree with what plays; a changed Latency asks for a latency restart. A
// preset without settings (from convolver-preset) leaves the current ones;
// one a host saved at the default settings resets them (PLUG-35).
// Another plug-in's preset, a damaged one, one with no filter, a missing
// file and a preset for another rate are refused, saying what to do, and
// change nothing. `offers_dirty` false: Audacity 4.0.2 (VST3-17), which the
// settings' own edits tell that the project changed.
void chosen_preset(bool offers_dirty) {
    HostApplication context;
    Handler handler;
    handler.offers_dirty = offers_dirty;
    Processor p;
    Controller c;
    SpeakerArrangement mono = SpeakerArr::kMono;
    prepare_connected(context, handler, p, c, mono, "chosen preset");
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    activate_processing(p, setup, "chosen preset: activate");
    const auto folder = ::convolver::test::create_temp_folder("convolver-vst3-chosen-preset");
    const auto write = [&](const char* name, const std::vector<std::byte>& bytes) {
        const auto path = folder / name;
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
        require(static_cast<bool>(out), "chosen preset: write a preset");
        return path.string();
    };
    const auto filter = [](int rate, float tap) {
        convolver::HostState state;
        state.configuration = convolver::Configuration{rate, 1, 1, 0, {}, {}, {}};
        state.configuration->paths.push_back({{tap, tap / 2}, {{0, 1}}, {{0, 1}}});
        return state;
    };
    const convolver::HostSettings chosen{-6, .5, 512};
    auto hall = filter(48000, .5f);
    hall.settings = chosen;
    const auto hall_path = write("hall.vstpreset", convolver::presets::vst3_preset(hall));
    const auto gestures = [&] {
        std::vector<ParamID> ids;
        for (std::size_t i = 0; i + 2 < handler.edits.size(); i += 3) {
            const auto& b = handler.edits[i];
            const auto& e = handler.edits[i + 2];
            if (b.kind != 'b' || handler.edits[i + 1].kind != 'p' || e.kind != 'e' ||
                b.id != handler.edits[i + 1].id || b.id != e.id)
                return std::vector<ParamID>{kNoParamId};
            ids.push_back(b.id);
        }
        if (handler.edits.size() % 3)
            ids.push_back(kNoParamId);
        return ids;
    };

    // A host's preset with settings: all three apply and reach the host.
    handler.edits.clear();
    handler.restarts.clear();
    require(c.load_file(hall_path), "chosen preset: refused");
    require(!p.failure() && shown(c.report()).filter_name == "hall.vstpreset",
            "chosen preset: not loaded as the chosen file");
    require(p.settings() == chosen && p.getLatencySamples() == 512,
            "chosen preset: its settings do not play");
    require(c.getParamNormalized(gain_id) == normalized_gain(-6) &&
                c.getParamNormalized(mix_id) == .5 &&
                c.getParamNormalized(latency_id) == normalized_latency(512),
            "chosen preset: the controller's parameters disagree with what plays");
    require(gestures() == std::vector<ParamID>{gain_id, mix_id, latency_id} &&
                handler.edits[1].value == normalized_gain(-6) && handler.edits[4].value == .5 &&
                handler.edits[7].value == normalized_latency(512),
            "chosen preset: the settings were not reported as one edit each");
    require(handler.latency_restarts() == 1, "chosen preset: no latency restart");
    require(handler.dirty == (offers_dirty ? 1 : 0), "chosen preset: setDirty");
    // The state saved now is the preset's, so reopening plays the same.
    require(convolver::encode_host_state(saved_state(p, "chosen preset: save")) ==
                convolver::encode_host_state(hall),
            "chosen preset: the saved state is not the preset's");
    // What a host does with the edits: Gain and Mix come back in process(),
    // Latency to setParamNormalized; neither is a new request.
    handler.restarts.clear();
    require(c.setParamNormalized(latency_id, handler.edits[7].value) == kResultOk &&
                handler.latency_restarts() == 0,
            "chosen preset: the Latency handed back read as a new one");
    ParameterChanges changes;
    add_edit(changes, gain_id, handler.edits[1].value);
    add_edit(changes, mix_id, handler.edits[4].value);
    require(flush_changes(p, &changes) == kResultOk, "chosen preset: process");
    require(std::abs(p.settings().gain_db + 6) < 1e-9 && p.settings().mix == .5 &&
                p.getLatencySamples() == 512,
            "chosen preset: the host's values changed the settings");

    // The same preset again: its settings change nothing, so no settings
    // edit is reported, and a host without setDirty still hears VST3-17's
    // Latency edit that keeps its value.
    handler.edits.clear();
    handler.restarts.clear();
    require(c.load_file(hall_path) && p.settings().latency == 512,
            "the same preset again: refused");
    require(offers_dirty ? handler.edits.empty() : gestures() == std::vector<ParamID>{latency_id},
            "the same preset again: unexpected edits");
    require(offers_dirty || handler.edits[1].value == normalized_latency(512),
            "the same preset again: VST3-17's edit changed Latency");
    require(handler.latency_restarts() == 0, "the same preset again: a latency restart");

    // A preset from convolver-preset holds no settings: they stay.
    const auto plain_path =
        write("plain.VSTPRESET", convolver::presets::vst3_preset(filter(48000, .25f)));
    handler.edits.clear();
    handler.restarts.clear();
    require(c.load_file(plain_path) && !p.failure() &&
                shown(c.report()).filter_name == "plain.VSTPRESET",
            "plain preset: refused");
    require(std::abs(p.settings().gain_db + 6) < 1e-9 && p.settings().mix == .5 &&
                p.settings().latency == 512 &&
                c.getParamNormalized(latency_id) == normalized_latency(512),
            "plain preset: the settings changed");
    // Only VST3-17's Latency edit that keeps its value, for a host without setDirty.
    require(offers_dirty ? handler.edits.empty() : gestures() == std::vector<ParamID>{latency_id},
            "plain preset: unexpected edits");
    require(handler.latency_restarts() == 0, "plain preset: a latency restart");

    // PLUG-35: a preset a host saved at the default settings holds them (state
    // version 3), so choosing it resets Gain, Mix and Latency to the defaults,
    // as the host's own preset menu does.
    convolver::HostState at_defaults;
    {
        HostApplication saver_context;
        Processor saver;
        require(saver.initialize(&saver_context) == kResultOk &&
                    saver.setBusArrangements(&mono, 1, &mono, 1) == kResultOk,
                "defaults preset: initialize");
        MemoryStream in_state;
        write_rewound_state(in_state, filter(48000, .75f), "defaults preset: encode");
        require(saver.setState(&in_state) == kResultOk, "defaults preset: restore");
        at_defaults = saved_state(saver, "defaults preset: save");
        saver.terminate();
    }
    require(at_defaults.settings == convolver::HostSettings{},
            "defaults preset: the host's state does not record the default settings");
    const auto defaults_path =
        write("defaults.vstpreset", convolver::presets::vst3_preset(at_defaults));
    handler.edits.clear();
    handler.restarts.clear();
    require(c.load_file(defaults_path) && !p.failure() &&
                shown(c.report()).filter_name == "defaults.vstpreset",
            "defaults preset: refused");
    require(p.settings() == convolver::HostSettings{} && p.getLatencySamples() == 0,
            "defaults preset: the default settings do not play");
    require(c.getParamNormalized(gain_id) == normalized_gain(0) &&
                c.getParamNormalized(mix_id) == 1 &&
                c.getParamNormalized(latency_id) == normalized_latency(0),
            "defaults preset: the controller's parameters disagree with what plays");
    require(gestures() == std::vector<ParamID>{gain_id, mix_id, latency_id},
            "defaults preset: the settings were not reported as one edit each");
    require(handler.latency_restarts() == 1, "defaults preset: no latency restart");
    // Back to the hall preset's settings and the plain preset's filter for
    // the refusals below.
    require(c.load_file(hall_path) && c.load_file(plain_path) && p.settings() == chosen,
            "chosen preset: reload");

    // PLUG-10: a preset saved with a Gain mode (host state version 4) brings
    // it, reported as one edit, as the other settings are.
    auto moded = filter(48000, .25f);
    moded.settings = convolver::HostSettings{-6, .5, 512, convolver::GainMode::no_clipping};
    const auto moded_path = write("moded.vstpreset", convolver::presets::vst3_preset(moded));
    handler.edits.clear();
    require(c.load_file(moded_path) && !p.failure() &&
                p.settings().gain_mode == convolver::GainMode::no_clipping &&
                gain_mode(c.getParamNormalized(gain_mode_id)) == convolver::GainMode::no_clipping,
            "moded preset: its Gain mode does not play");
    require(gestures() == std::vector<ParamID>{gain_mode_id},
            "moded preset: the Gain mode was not reported as one edit");

    // Refusals: nothing changes, and the message says what to do.
    const auto kept = convolver::encode_host_state(filter(48000, .25f));
    const auto refused = [&](const std::string& path, convolver::HostFailureKind kind,
                             const char* says, const char* what) {
        handler.edits.clear();
        handler.restarts.clear();
        require(!c.load_file(path), (std::string(what) + ": accepted").c_str());
        const auto f = p.failure();
        require(
            f && f->kind == kind && f->request.path == path &&
                f->message.problem.find(says) != std::string::npos &&
                (kind != convolver::HostFailureKind::state_unreadable || !f->message.fix.empty()),
            (std::string(what) + ": " + (f ? f->message.problem : "no failure")).c_str());
        require(handler.edits.empty() && handler.latency_restarts() == 0 &&
                    std::abs(p.settings().gain_db + 6) < 1e-9 && p.settings().latency == 512,
                (std::string(what) + ": the settings changed").c_str());
        auto now = saved_state(p, "refused preset: save");
        now.settings.reset();
        now.failed = false;
        require(convolver::encode_host_state(now) == kept,
                (std::string(what) + ": replaced the playing filter").c_str());
    };
    auto foreign = convolver::presets::vst3_preset(hall);
    foreign[8] = static_cast<std::byte>(foreign[8] == std::byte{'0'} ? '1' : '0');
    refused(write("other.vstpreset", foreign), convolver::HostFailureKind::state_unreadable,
            "another plug-in", "another plug-in's preset");
    auto damaged = convolver::presets::vst3_preset(hall);
    damaged.resize(60);
    refused(write("damaged.vstpreset", damaged), convolver::HostFailureKind::state_unreadable,
            "damaged.vstpreset", "a damaged preset");
    refused(write("empty.vstpreset", convolver::presets::vst3_preset({})),
            convolver::HostFailureKind::state_unreadable, "holds no filter",
            "a preset with no filter");
    refused((folder / "gone.vstpreset").string(), convolver::HostFailureKind::filter_file,
            "cannot open", "a missing preset");
    auto slow = filter(44100, .5f);
    slow.settings = convolver::HostSettings{3, 1, 64};
    play_block(p, 1, 1, 64); // PLUG-27: refused only while the host plays audio.
    refused(write("slow.vstpreset", convolver::presets::vst3_preset(slow)),
            convolver::HostFailureKind::sample_rate, "44100", "a 44.1 kHz preset at 48 kHz");
    std::filesystem::remove_all(folder);
    p.setActive(false);
    disconnect_and_terminate(p, c);
}
// PLUG-26: a preset chosen before the host has activated the plug-in (as
// when a project opens with the window): its settings are stored and
// reported, and its Latency is the one the first activation plays.
void chosen_preset_before_activation() {
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    require(initialize_connected(context, handler, p, c), "inactive preset: initialize");
    SpeakerArrangement mono = SpeakerArr::kMono;
    require(p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk, "inactive preset: buses");
    const auto folder = ::convolver::test::create_temp_folder("convolver-vst3-inactive-preset");
    convolver::HostState hall;
    hall.configuration = convolver::Configuration{48000, 1, 1, 0, {}, {}, {}};
    hall.configuration->paths.push_back({{.5f, .25f}, {{0, 1}}, {{0, 1}}});
    hall.settings = convolver::HostSettings{-6, .5, 1024};
    const auto path = (folder / "hall.vstpreset").string();
    {
        const auto bytes = convolver::presets::vst3_preset(hall);
        std::ofstream(path, std::ios::binary)
            .write(reinterpret_cast<const char*>(bytes.data()),
                   static_cast<std::streamsize>(bytes.size()));
    }
    handler.edits.clear();
    handler.restarts.clear();
    require(c.load_file(path) && !p.failure(), "inactive preset: refused");
    require(p.settings() == *hall.settings, "inactive preset: settings not stored");
    require(c.getParamNormalized(gain_id) == normalized_gain(-6) &&
                c.getParamNormalized(mix_id) == .5 &&
                c.getParamNormalized(latency_id) == normalized_latency(1024) &&
                handler.edits.size() == 9 && handler.latency_restarts() == 1,
            "inactive preset: the settings were not reported to the host");
    activate_audio_buses(p);
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    activate_processing(p, setup, "inactive preset: activate");
    require(p.getLatencySamples() == 1024 && p.status().status == convolver::HostStatus::active,
            "inactive preset: the first activation does not play the preset's Latency");
    std::filesystem::remove_all(folder);
    p.setActive(false);
    disconnect_and_terminate(p, c);
}
// PLUG-48 (jrp's live session, 22 November 2026): REAPER offered a 44.1 kHz
// preset at 48 kHz while a filter played at Latency 1024. The processor
// refused it and kept its filter and settings, but the controller took the
// preset's settings, so the window and the host showed Latency 0 while 1024
// played. The parameters follow what the processor plays; a preset it
// accepts still brings its own.
void refused_state_keeps_parameters() {
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    prepare_connected(context, handler, p, c, SpeakerArr::kMono, "refused state");
    const auto state_at = [](int rate, std::size_t latency, double gain_db,
                             std::size_t inputs = 1) {
        return tap_state(rate, .5f, convolver::HostSettings{.gain_db = gain_db, .latency = latency},
                         inputs);
    };
    // The host restores a preset: the processor first, then the controller.
    const auto restore = [&](IBStream& stream) {
        const auto result = p.setState(rewound(stream));
        require(c.setComponentState(rewound(stream)) == kResultOk,
                "refused state: the controller's");
        return result;
    };
    auto playing = state_at(48000, 1024, -6);
    require(restore(*playing) == kResultOk, "refused state: the first filter");
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    activate_processing(p, setup, "refused state: activate");
    play_block(p, 1, 1, 64);
    const auto shown_latency = [&] { return latency_frames(c.getParamNormalized(latency_id)); };
    require(p.getLatencySamples() == 1024 && shown_latency() == 1024,
            "refused state: Latency 1024 before");
    const auto edits = handler.edits.size();
    auto other_rate = state_at(48000, 0, 0, 17);
    require(restore(*other_rate) != kResultOk, "refused state: the 17-input preset was accepted");
    require(p.getLatencySamples() == 1024 && shown_latency() == 1024,
            ("refused state: the parameter shows Latency " + std::to_string(shown_latency()) +
             " while the processor plays " + std::to_string(p.getLatencySamples()))
                .c_str());
    require(c.getParamNormalized(gain_id) == normalized_gain(-6),
            "refused state: the parameter shows the refused preset's Gain");
    require(handler.edits.size() == edits, "refused state: following what plays is an edit");
    // A preset for the host's rate is accepted and brings its settings.
    auto same_rate = state_at(48000, 256, 0);
    require(restore(*same_rate) == kResultOk && p.getLatencySamples() == 256 &&
                shown_latency() == 256 && c.getParamNormalized(gain_id) == normalized_gain(0),
            "refused state: an accepted preset's settings");
    // A host that gives the controller the state first (the SDK says the
    // processor first): a refusal is followed when it comes, and an accepted
    // preset after a refused one keeps its own settings (the independent
    // review: a refusal of another state must not count).
    const auto controller_first = [&](IBStream& stream) {
        require(c.setComponentState(rewound(stream)) == kResultOk,
                "refused state: the controller first");
        return p.setState(rewound(stream));
    };
    require(controller_first(*other_rate) != kResultOk && p.getLatencySamples() == 256 &&
                shown_latency() == 256,
            ("refused state, controller first: shown " + std::to_string(shown_latency()) +
             ", playing " + std::to_string(p.getLatencySamples()))
                .c_str());
    auto another = state_at(48000, 512, -3);
    require(controller_first(*another) == kResultOk && p.getLatencySamples() == 512 &&
                shown_latency() == 512 && c.getParamNormalized(gain_id) == normalized_gain(-3),
            ("refused state, controller first: an accepted preset after a refused one shows " +
             std::to_string(shown_latency()) + " while " + std::to_string(p.getLatencySamples()) +
             " plays")
                .c_str());
    // Codex's review had a refusal follow one restore, not the state's
    // bytes: a preset refused at 48 kHz was accepted once the host ran at
    // 44.1 kHz. PLUG-84 retired that case: restored state is now refused
    // only for itself, so the same bytes always meet the same answer.
    require(restore(*other_rate) != kResultOk && shown_latency() == 512,
            "refused state: the 17-input preset again");
    require(handler.edits.size() == edits, "refused state: following what plays is an edit");
    p.setActive(false);
    c.terminate();
    p.terminate();
}
// HOST-24: foobar2000's VST adapter activates at a provisional rate and
// restores a list before it supplies the track rate, all before processing.
void active_track_rate() {
    HostApplication context;
    Processor p;
    require(p.initialize(&context) == kResultOk, "track initialize");
    activate_audio_buses(p);
    ProcessSetup setup{kRealtime, kSample32, 512, 44100};
    activate_processing(p, setup, "track start");
    auto entries = std::make_shared<convolver::HostList>();
    for (const auto rate : {44100, 48000, 96000}) {
        const auto position = static_cast<unsigned>(entries->size()) + 1;
        std::vector<float> taps(position + 1);
        taps.back() = 1;
        convolver::Configuration filter{rate, 2, 2, 0, {}, {}, {{taps, {{0, 1}}, {{1, 1}}}}};
        entries->push_back({position, false, false, std::to_string(rate) + ".cfg",
                            std::make_shared<convolver::Configuration>(std::move(filter))});
    }
    convolver::HostState saved;
    saved.list = entries;
    require(p.setState(state_stream(saved, "track list").get()) == kResultOk, "track restore");
    setup.sampleRate = 48000;
    require(p.setupProcessing(setup) == kResultOk && p.getTailSamples() == 2, "track 48 kHz");
    // Starting the transport does not by itself render any audio.
    p.setProcessing(true);
    setup.sampleRate = 96000;
    require(p.setupProcessing(setup) == kResultOk && p.getTailSamples() == 3, "track 96 kHz");
    p.setProcessing(true);
    std::array<float, 8> in{1}, zero{}, left{}, right{};
    FloatBlock<2> block({in.data(), zero.data()}, {left.data(), right.data()}, 8);
    require(p.process(block.data) == kResultOk && std::abs(right[3] - 1.f) < 1e-5 &&
                std::abs(right[1]) < 1e-5 && std::abs(right[2]) < 1e-5,
            "track played stale entry");
    // A new rate starts a new stream. A list with no matching entry
    // must go silent, then recover without another restore.
    setup.sampleRate = 88200;
    require(p.setupProcessing(setup) == kResultOk && p.process(block.data) == kResultOk &&
                block.output.silenceFlags == 3,
            "unmatched rate played stale audio");
    p.setProcessing(false);
    setup.sampleRate = 44100;
    require(p.setupProcessing(setup) == kResultOk && p.getTailSamples() == 1 &&
                p.setProcessing(true) == kResultOk && p.process(block.data) == kResultOk &&
                std::abs(right[1] - 1.f) < 1e-5 && std::abs(right[3]) < 1e-5,
            "stopped stream did not follow the next rate");
    p.setProcessing(false);
    setup.sampleRate = 48000;
    require(p.setupProcessing(setup) == kResultOk && p.setActive(false) == kResultOk,
            "unrendered rate probe");
    setup.sampleRate = 44100;
    require(p.setupProcessing(setup) == kResultOk &&
                p.setState(state_stream(saved, "probe list").get()) == kResultOk &&
                p.status().status == convolver::HostStatus::active,
            "an unrendered probe lost the last rate that played");
    p.terminate();
}

// HOST-24: Qtractor installs the controller handler before it has finished
// constructing its plug-in. Keep status readable without re-entering the host.
void activation_callbacks() {
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    require(initialize_connected(context, handler, p, c), "callbacks initialize");
    handler.restarts.clear();
    activate_audio_buses(p);
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    activate_processing(p, setup, "callbacks activate");
    require(handler.restarts.empty(), "restart inside setup or activation");
    require(c.setParamNormalized(gain_id, normalized_gain(-6)) == kResultOk &&
                handler.restarts.empty(),
            "status restart inside the next gain edit");
    require(p.setActive(false) == kResultOk && handler.restarts.empty(), "restart inside stop");

    // A worker restore waiting for its first UI call must not re-enter
    // the host either. The next window refresh still reports the latency.
    convolver::HostState restored;
    restored.settings = convolver::HostSettings{.gain_db = -12, .latency = 1024};
    auto component = state_stream(restored, "callbacks component");
    auto controller = state_stream(restored, "callbacks controller");
    bool accepted = false;
    std::thread worker([&] {
        accepted = p.setState(component.get()) == kResultOk &&
                   c.setComponentState(controller.get()) == kResultOk;
    });
    worker.join();
    require(accepted && p.setActive(true) == kResultOk && handler.restarts.empty(),
            "restart while taking a worker restore inside activation");
    require(c.getParamNormalized(gain_id) == normalized_gain(-12) && c.report() &&
                handler.latency_restarts() == 1,
            "deferred restore did not reach the controller");
    p.setActive(false);
    c.terminate();
    p.terminate();
}

// VST3-42: Carla 2.5.10's JUCE host keeps a copy of each value it has read
// and takes a new one only when asked to reload (kParamValuesChanged), so
// it kept showing Waiting for host after HOST-24. A host that has read
// Status, by value or by its text, is asked at activation and then reads
// the new Status; the next Gain edit still asks nothing. The same when a
// controller restore made on a worker thread is taken first, inside the
// activation's message (the independent review of #729). Qtractor 1.5.11,
// which reads no read-only parameter, is activation_callbacks' host.
void status_copy_told() {
    enum class Read { value, text, value_then_worker_restore };
    for (const auto read : {Read::value, Read::text, Read::value_then_worker_restore}) {
        const std::string name = read == Read::text    ? "copy by text"
                                 : read == Read::value ? "copy by value"
                                                       : "copy with a worker restore";
        HostApplication context;
        Handler handler;
        Processor p;
        Controller c;
        require(initialize_connected(context, handler, p, c), name + ": initialize");
        convolver::HostState saved;
        saved.configuration =
            convolver::Configuration{48000,
                                     2,
                                     2,
                                     0,
                                     {},
                                     {},
                                     {{std::vector<float>{1}, {{0, 1}}, {{0, 1}}},
                                      {std::vector<float>{1}, {{1, 1}}, {{1, 1}}}}};
        require(p.setState(state_stream(saved, name.c_str()).get()) == kResultOk,
                name + ": restore");
        String128 text{};
        if (read == Read::text)
            c.getParamStringByValue(status_id, normalized_status(convolver::HostStatus::unchecked),
                                    text);
        else
            require(c.getParamNormalized(status_id) ==
                        normalized_status(convolver::HostStatus::unchecked),
                    name + ": not Waiting for host before activation");
        activate_audio_buses(p);
        ProcessSetup setup{kRealtime, kSample32, 512, 48000};
        require(p.setupProcessing(setup) == kResultOk, name + ": setup");
        if (read == Read::value_then_worker_restore) {
            convolver::HostState restored;
            restored.settings = convolver::HostSettings{.gain_db = -12};
            auto stream = state_stream(restored, name.c_str());
            std::thread worker([&] { c.setComponentState(stream.get()); });
            worker.join();
        }
        handler.restarts.clear();
        require(p.setActive(true) == kResultOk, name + ": activate");
        require(handler.restarts == std::vector<int32>{kParamValuesChanged},
                name + ": activation did not ask for one reload of Status");
        require(c.getParamNormalized(status_id) == normalized_status(convolver::HostStatus::active),
                name + ": the reload does not read Active");
        handler.restarts.clear();
        require(c.setParamNormalized(gain_id, normalized_gain(-6)) == kResultOk &&
                    handler.restarts.empty(),
                name + ": status restart inside the next gain edit");
        p.setActive(false);
        c.terminate();
        p.terminate();
    }
}

// HOST-24: growing the negotiated maximum in an uninterrupted stream
// must preserve the impulse at the first block's end through repeated starts.
void growing_blocks() {
    HostApplication context;
    Processor p;
    require(p.initialize(&context) == kResultOk, "grow initialize");
    activate_audio_buses(p);
    convolver::HostState saved;
    std::vector<float> taps(501);
    taps.back() = 1;
    saved.configuration =
        convolver::Configuration{48000, 2, 2, 0, {}, {}, {{taps, {{0, 1}}, {{1, 1}}}}};
    require(p.setState(state_stream(saved, "grow state").get()) == kResultOk, "grow restore");
    std::array<float, 1024> in{}, zero{}, left{}, right{};
    // All combinations of repeating activation and processing, including
    // neither. A stop before, during or after setup must break continuity.
    for (const bool activate : {false, true}) {
        for (const bool start : {false, true}) {
            for (const int stop : {-1, 0, 1, 2}) {
                in[16] = 1;
                int offset = 0;
                for (const int frames : {17, 63, 127, 257, 1023}) {
                    const bool boundary = frames == 127;
                    if (boundary && stop == 0)
                        p.setProcessing(false);
                    SpeakerArrangement stereo = SpeakerArr::kStereo;
                    ProcessSetup setup{kRealtime, kSample32, frames, 48000};
                    require(p.setupProcessing(setup) == kResultOk, "grow setup");
                    if (boundary && stop == 1)
                        p.setProcessing(false);
                    require(p.setBusArrangements(&stereo, 1, &stereo, 1) == kResultOk,
                            "grow buses");
                    if (!offset || activate)
                        require(p.setActive(true) == kResultOk, "grow activate");
                    if (boundary && stop == 2)
                        p.setProcessing(false);
                    if (!offset || start || (boundary && stop >= 0))
                        require(p.setProcessing(true) == kResultOk, "grow start");
                    FloatBlock<2> block({in.data(), zero.data()}, {left.data(), right.data()},
                                        frames);
                    require(p.process(block.data) == kResultOk, "grow process");
                    for (int i = 0; i < frames; ++i) {
                        const float expected = offset + i == 516 && stop < 0 ? 1.f : 0.f;
                        require(std::abs(right[static_cast<std::size_t>(i)] - expected) < 1e-5,
                                stop < 0 ? "grow lost the delayed impulse" : "stop kept the tail");
                    }
                    offset += frames;
                    in.fill(0);
                }
                p.setProcessing(false);
            }
        }
    }
    ProcessSetup bad{kRealtime, kSample32, 0, 48000};
    require(p.setupProcessing(bad) != kResultOk, "grow accepted zero maximum");
    FloatBlock<2> oversized({in.data(), zero.data()}, {left.data(), right.data()}, 1024);
    require(p.process(oversized.data) == kInvalidArgument, "grow accepted unannounced size");
    stop_and_terminate(p);
}

// VST3-43: a new largest block the processor playing cannot hold is refused
// with a line naming it and why, as every other refused setup is, and the
// old limit stays in force. Through VST3 that limit is out of reach (16
// channels of 2^20 frames is exactly it), so a hook stands in for it.
void refused_resize_logged() {
    const convolver::test_log::LogSince log(process_log);
    HostApplication context;
    Processor p;
    prepare(p, context, SpeakerArr::kStereo, "refused resize");
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    start_processing(p, setup, "refused resize start");
    struct Unhook { // A failed check below must not leave the hook set.
        ~Unhook() {
            refusing_max_frames_for_tests = nullptr;
        }
    } unhook;
    refusing_max_frames_for_tests = [] { return true; };
    ProcessSetup larger{kRealtime, kSample32, 1024, 48000};
    require(p.setupProcessing(larger) == kInvalidArgument, "refused resize accepted");
    require(log.text().find("Refused the host's processing settings (48000 Hz, blocks of up to "
                            "1024 samples): while the plug-in is active, its largest block can "
                            "change only to one the processor playing can hold, at most 16777216 "
                            "samples a block in all, counting each channel of its wider side "
                            "(inputs or outputs). Blocks of up to 512 samples stay in force.") !=
                std::string::npos,
            "refused resize not logged: " + log.text());
    std::array<float, 1024> in{}, left{}, right{};
    FloatBlock<2> block({in.data(), in.data()}, {left.data(), right.data()}, 1024);
    require(p.process(block.data) == kInvalidArgument, "refused resize: the new limit applied");
    refusing_max_frames_for_tests = nullptr;
    require(p.setupProcessing(larger) == kResultOk && p.process(block.data) == kResultOk,
            "a resize after a refused one was not taken");
    stop_and_terminate(p);
}

// EDGE-1 (jrp, 6 December 2026), in Audacity 4.0.2's order: a list chosen
// in the window before the host has played is kept whole, as a single
// filter is, and saved as the list (state version 6). Audacity's flush at
// its placeholder 44.1 kHz plays the 44.1 kHz entry; the host playing at
// 48 kHz plays the 48 kHz one, and handing back the state it read (as
// Audacity does at each playback start) keeps it. PLUG-40's list waiting for
// the host's settings and read again, which this replaces, is gone.
void list_follows_host() {
    HostApplication context;
    Handler handler;
    handler.offers_dirty = false; // Audacity 4.0.2.
    Processor p;
    Controller c;
    prepare_connected(context, handler, p, c, SpeakerArr::kMono, "list follows");
    ProcessSetup placeholder{kOffline, kSample32, 512, 44100};
    require(p.setupProcessing(placeholder) == kResultOk, "list follows: Audacity's setup");
    const auto folder = ::convolver::test::create_temp_folder("convolver-vst3-list-follows");
    write_impulse_wav(folder / "room.wav", 48000, 1, 8);
    write_impulse_wav(folder / "slow.wav", 44100, 1, 16);
    std::ofstream(folder / "room.cfg") << "48000 1 1 0\n0\n0\nroom.wav\n0\n0\n0\n";
    std::ofstream(folder / "slow.cfg") << "44100 1 1 0\n0\n0\nslow.wav\n0\n0\n0\n";
    std::ofstream(folder / "rates.txt") << "slow.cfg\nroom.cfg\n";
    require(c.load_file((folder / "rates.txt").string()) && !p.failure(),
            "list follows: a list chosen before the host played refused");
    const auto saved = [&] { return saved_state(p, "list follows: save"); };
    auto state = saved();
    require(state.list && state.list->size() == 2 && !state.configuration &&
                (*state.list)[1].label == "room.cfg",
            "list follows: the list is not what is saved");
    // FlushParameters at 44.1 kHz: the 44.1 kHz entry, the list still saved.
    require(p.setActive(true) == kResultOk, "list follows: the flush starts");
    play_block(p, 1, 1, 64);
    require(p.setActive(false) == kResultOk, "list follows: the flush stops");
    state = saved();
    require(state.list && state.list->size() == 2, "list follows: the flush lost the list");
    // The host plays at 48 kHz: the 48 kHz entry plays.
    ProcessSetup project{kRealtime, kSample32, 512, 48000};
    activate_processing(p, project, "list follows: the host starts at 48 kHz");
    play_block(p, 1, 1, 64);
    auto status = p.status();
    require(status.status == convolver::HostStatus::active &&
                status.text.find("Filter loaded: 48000 Hz, 1 in, 1 out") == 0,
            ("list follows: at 48 kHz, status " + status.text).c_str());
    const auto entry = [&] {
        const auto r = c.report();
        for (const auto& [label, value] : r ? r->reference : decltype(r->reference){})
            if (label == "List entry")
                return value;
        return std::string();
    };
    require(entry() == "room.cfg (entry 2; the list keeps 2 entries)",
            ("list follows: the window names " + entry()).c_str());
    // Audacity hands back the state it read, then starts again: unchanged.
    require(p.setActive(false) == kResultOk, "list follows: the host stops");
    MemoryStream own;
    require(p.getState(&own) == kResultOk, "list follows: Audacity reads the state");
    require(p.setState(rewound(own)) == kResultOk, "list follows: Audacity restores it");
    require(p.setActive(true) == kResultOk, "list follows: the host starts again");
    play_block(p, 1, 1, 64);
    status = p.status();
    require(!p.failure() && status.text.find("Filter loaded: 48000 Hz") == 0,
            ("list follows: after Audacity's restore, status " + status.text).c_str());
    state = saved();
    require(state.list && state.list->size() == 2, "list follows: the restore lost the list");
    p.setActive(false);
    std::filesystem::remove_all(folder);
    c.terminate();
    p.terminate();
}

// HOST-24: a mono 16-bit WAV of 0.5 at frame 0 and 0.25 at `echo`.
void write_echo_wav(const std::filesystem::path& path, int rate, int echo) {
    std::ofstream out(path, std::ios::binary);
    const auto put = [&](std::uint32_t value, int bytes) {
        for (int i = 0; i < bytes; ++i)
            out.put(static_cast<char>((value >> (8 * i)) & 0xff));
    };
    const auto frames = static_cast<std::uint32_t>(echo + 1);
    out.write("RIFF", 4);
    put(36 + 2 * frames, 4);
    out.write("WAVEfmt ", 8);
    put(16, 4);
    put(1, 2);
    put(1, 2);
    put(static_cast<std::uint32_t>(rate), 4);
    put(static_cast<std::uint32_t>(rate * 2), 4);
    put(2, 2);
    put(16, 2);
    out.write("data", 4);
    put(2 * frames, 4);
    for (std::uint32_t f = 0; f < frames; ++f)
        put(f == 0 ? 16384 : f == frames - 1 ? 8192 : 0, 2);
    require(static_cast<bool>(out), "could not write " + path.string());
}
// HOST-24: mono audio through process() in calls of `sizes` frames, in
// order, each after `before` (the host's calls ahead of it); the output.
std::vector<float> play_mono(Processor& p, const ProcessSetup& setup,
                             const std::vector<float>& input, const std::vector<int>& sizes,
                             const std::function<void(int)>& before = {}) {
    std::vector<float> output(input.size());
    std::size_t at = 0;
    for (std::size_t i = 0; at < input.size(); ++i) {
        const auto n = std::min<std::size_t>(static_cast<std::size_t>(sizes[i % sizes.size()]),
                                             input.size() - at);
        if (before)
            before(static_cast<int>(n));
        std::vector<float> in(input.begin() + static_cast<std::ptrdiff_t>(at),
                              input.begin() + static_cast<std::ptrdiff_t>(at + n));
        FloatBlock<1> block({in.data()}, {output.data() + at}, static_cast<int32>(n));
        block.data.processMode = setup.processMode;
        require(p.process(block.data) == kResultOk,
                "a call of " + std::to_string(n) + " frames refused");
        at += n;
    }
    return output;
}
// The worst difference from 0.5 at each impulse of `input` and 0.25 `echo`
// frames later (after the Latency), and nothing elsewhere.
float echo_error(const std::vector<float>& input, const std::vector<float>& output, int echo) {
    std::vector<float> expected(output.size());
    for (std::size_t i = 0; i < input.size(); ++i) {
        if (input[i] == 0)
            continue;
        for (const auto& [delay, level] : {std::pair{0, .5f}, std::pair{echo, .25f}})
            if (const auto at = i + static_cast<std::size_t>(L + delay); at < expected.size())
                expected[at] += input[i] * level;
    }
    float worst = 0;
    for (std::size_t i = 0; i < output.size(); ++i) {
        require(std::isfinite(output[i]), "non-finite sample in the echo");
        worst = std::max(worst, std::abs(output[i] - expected[i]));
    }
    return worst;
}
// HOST-24 (jrp's foobar2000 2.26.4 test of 1.4.14, 19 December 2026): its
// VST adapter starts each track's instance at 44100 Hz, restores the
// state, then sets the track's rate while the plug-in is active and plays
// without starting it again. Refused, the 44.1 kHz filter played at 48 and
// 96 kHz with every delay too short. The new rate now starts the plug-in
// again: a list's entry for it plays, and with none it is silent.
void rate_changed_while_active() {
    const auto folder = ::convolver::test::create_temp_folder("convolver-vst3-rate-while-active");
    write_echo_wav(folder / "slow.wav", 44100, 30);
    write_echo_wav(folder / "room.wav", 48000, 40);
    std::ofstream(folder / "slow.cfg") << "44100 1 1 0\n0\n0\nslow.wav\n0\n0\n0\n";
    std::ofstream(folder / "room.cfg") << "48000 1 1 0\n0\n0\nroom.wav\n0\n0\n0\n";
    std::ofstream(folder / "rates.txt") << "slow.cfg\nroom.cfg\n";
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    prepare_connected(context, handler, p, c, SpeakerArr::kMono, "rate while active");
    ProcessSetup setup{kOffline, kSample32, 512, 44100};
    start_processing(p, setup, "rate while active: start at 44.1 kHz");
    require(c.load_file((folder / "rates.txt").string()) && !p.failure(),
            "rate while active: the list refused");
    std::vector<float> impulse(2048);
    impulse[0] = impulse[1000] = 1;
    require(echo_error(impulse, play_mono(p, setup, impulse, {512}), 30) < 1e-6f,
            "rate while active: the 44.1 kHz entry does not play at 44.1 kHz");
    // The same settings again, while active (foobar2000's converter), or
    // another sample size: kept, with the filter's history (an echo across
    // the call).
    std::vector<float> late(1024);
    late[500] = 1;
    const auto across = play_mono(p, setup, late, {512}, [&](int) {
        require(p.setupProcessing(setup) == kResultOk,
                "rate while active: the same settings refused");
    });
    require(echo_error(late, across, 30) < 1e-6f,
            "rate while active: the same settings cut the echo");
    // Start an echo in a float block and finish it in a double block.
    auto switched =
        play_mono(p, setup, std::vector<float>(late.begin(), late.begin() + 512), {512});
    ProcessSetup doubles = setup;
    doubles.symbolicSampleSize = kSample64;
    std::array<double, 512> samples{};
    double* channel = samples.data();
    AudioBusBuffers input{}, output{};
    input.numChannels = output.numChannels = 1;
    input.channelBuffers64 = output.channelBuffers64 = &channel;
    auto data = process_data(input, output);
    data.symbolicSampleSize = doubles.symbolicSampleSize;
    data.processMode = doubles.processMode;
    data.numSamples = 512;
    require(p.setupProcessing(doubles) == kResultOk && p.process(data) == kResultOk,
            "rate while active: double block refused");
    for (const auto sample : samples)
        switched.push_back(static_cast<float>(sample));
    require(echo_error(late, switched, 30) < 1e-6f,
            "rate while active: changing sample size interrupted the echo");
    setup.sampleRate = 48000;
    require(p.setupProcessing(setup) == kResultOk, "rate while active: 48 kHz refused");
    auto status = p.status();
    require(status.status == convolver::HostStatus::active &&
                status.text.find("Filter loaded: 48000 Hz") == 0,
            "rate while active: at 48 kHz, status " + status.text);
    require(echo_error(impulse, play_mono(p, setup, impulse, {512}), 40) < 1e-6f,
            "rate while active: the 48 kHz entry does not play at 48 kHz");
    // A rate the list has no entry for: Mismatch's silence, not the 48 kHz
    // filter at 96 kHz.
    setup.sampleRate = 96000;
    require(p.setupProcessing(setup) == kResultOk, "rate while active: 96 kHz refused");
    status = p.status();
    require(status.status == convolver::HostStatus::mismatch,
            "rate while active: at 96 kHz, status " + status.text);
    const auto silent = play_mono(p, setup, impulse, {512});
    require(std::all_of(silent.begin(), silent.end(), [](float x) { return x == 0; }),
            "rate while active: a filter played at 96 kHz");
    require(c.diagnostics().find("Started at 96000 Hz") != std::string::npos,
            "rate while active: the log does not say the plug-in started at the new rate");
    // The host stops and starts at 48 kHz, as the SDK says: the entry plays.
    setup.sampleRate = 48000;
    require(p.setProcessing(false) == kResultOk && p.setActive(false) == kResultOk &&
                p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk &&
                p.setProcessing(true) == kResultOk,
            "rate while active: restart at 48 kHz");
    require(echo_error(impulse, play_mono(p, setup, impulse, {512}), 40) < 1e-6f,
            "rate while active: the 48 kHz entry after a restart");
    // A start again without a stop (JUCE's) keeps the processor playing,
    // with its history, including one built for a new Latency: an impulse
    // before the start is heard after it.
    require(c.setParamNormalized(latency_id, normalized_latency(256)) == kResultOk,
            "rate while active: Latency 256");
    std::vector<float> one(1024);
    one[300] = 1;
    bool started = false;
    const auto delayed = play_mono(p, setup, one, {512}, [&](int) {
        if (std::exchange(started, true))
            require(p.setActive(true) == kResultOk && p.getLatencySamples() == 256,
                    "rate while active: a start again lost the new Latency");
    });
    require(std::abs(delayed[300 + 256] - .5f) < 1e-6f &&
                std::abs(delayed[300 + 256 + 40] - .25f) < 1e-6f,
            "rate while active: a start again cut the filter's history");
    // New buses while active are still refused: process() reads them.
    SpeakerArrangement stereo = SpeakerArr::kStereo;
    require(p.setBusArrangements(&stereo, 1, &stereo, 1) == kResultFalse,
            "rate while active: new buses accepted while active");
    p.setActive(false);
    c.terminate();
    p.terminate();
    std::filesystem::remove_all(folder);
}
// HOST-24 (jrp's Pedalboard 0.9.26 tests of 1.4.14 on Windows and Ubuntu,
// 19 December 2026): Pedalboard's JUCE host starts the plug-in for the
// first call's frames and, when a later call is longer, sets the larger
// block and the same buses while the plug-in is active, starts it again
// without stopping it, and says processing started again. Refused, the
// first 17 frames were filtered, the rest passed through dry and the echo
// was lost. Now the processor plays on with its history, and plays the
// longer calls in parts.
void larger_blocks_while_active() {
    const auto folder = ::convolver::test::create_temp_folder("convolver-vst3-larger-blocks");
    write_echo_wav(folder / "room.wav", 48000, 300);
    std::ofstream(folder / "room.cfg") << "48000 1 1 0\n0\n0\nroom.wav\n0\n0\n0\n";
    std::vector<float> input(4096);
    input[0] = 1;
    input[200] = -.5f;
    input[1500] = .75f;
    const std::vector<int> growing{17, 63, 127, 257, 1023};
    for (const bool juce : {true, false}) {
        HostApplication context;
        Handler handler;
        Processor p;
        Controller c;
        SpeakerArrangement mono = SpeakerArr::kMono;
        prepare_connected(context, handler, p, c, mono, "larger blocks");
        ProcessSetup setup{kRealtime, kSample32, 17, 48000};
        start_processing(p, setup, "larger blocks: start with 17 frames");
        require(c.load_file((folder / "room.cfg").string()) && !p.failure(),
                "larger blocks: the filter refused");
        const auto output = play_mono(p, setup, input, growing, [&](int frames) {
            if (frames <= setup.maxSamplesPerBlock)
                return;
            setup.maxSamplesPerBlock = frames;
            require(p.setupProcessing(setup) == kResultOk,
                    "larger blocks: " + std::to_string(frames) + " frames refused");
            if (!juce) // foobar2000's order: the settings alone.
                return;
            require(p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk &&
                        p.setActive(true) == kResultOk && p.setProcessing(true) == kResultOk,
                    "larger blocks: JUCE's start again refused");
        });
        const auto error = echo_error(input, output, 300);
        require(error < 1e-6f, std::string("larger blocks") + (juce ? " (JUCE)" : "") +
                                   ": worst error " + std::to_string(error));
        const auto status = p.status();
        require(status.status == convolver::HostStatus::active,
                "larger blocks: status " + status.text);
        p.setActive(false);
        c.terminate();
        p.terminate();
    }
    std::filesystem::remove_all(folder);
}

// HOST-28: save the full four-rate Reservoir list, then play it through
// another processor with no file choice. Compare both channels of the tail.
void reservoir_reopen() {
    MemoryStream component, controller;
    const auto play = [&](bool reopen) {
        HostApplication context;
        Handler handler;
        Processor p;
        Controller c;
        prepare_connected(context, handler, p, c, SpeakerArr::kStereo, "Reservoir");
        if (reopen) {
            require(p.setState(rewound(component)) == kResultOk &&
                        c.setComponentState(rewound(component)) == kResultOk &&
                        c.setState(rewound(controller)) == kResultOk,
                    "restore Reservoir");
        } else {
            require(c.load_file(CONVOLVER_TRY_EXAMPLES_DIR "/reservoir.txt"), "load Reservoir");
        }
        ProcessSetup setup{kRealtime, kSample32, 512, 48000};
        start_processing(p, setup, "Reservoir start");
        Block block(2, 2, 512);
        block.in[0][0] = block.in[1][0] = 1;
        std::vector<float> audio;
        for (int n = 0; n < 48; ++n) {
            require(p.process(block.data) == kResultOk, "Reservoir render");
            block.in[0][0] = block.in[1][0] = 0;
            for (const auto& channel : block.out)
                audio.insert(audio.end(), channel.begin(), channel.end());
        }
        for (const auto& channel : block.out)
            require(std::any_of(channel.begin(), channel.end(),
                                [](float v) { return std::abs(v) > 1e-8f; }),
                    "Reservoir has no tail");
        if (!reopen)
            require(p.getState(&component) == kResultOk && c.getState(&controller) == kResultOk,
                    "save Reservoir");
        deactivate(p);
        disconnect_and_terminate(p, c);
        return audio;
    };
    const auto before = play(false);
    require(before == play(true), "reopened Reservoir audio changed");
}

// HOST-17 (2), in REAPER's order: the window's List entry line and name
// for a list chosen while the host plays, after a rate change and after
// reopening the project, without the list's files, on other channels. Each
// start names the entry it plays; the window keeps the list's own name.
void list_window_entry() {
    const auto folder = ::convolver::test::create_temp_folder("convolver-vst3-list-entry");
    write_impulse_wav(folder / "stereo-96000.wav", 96000, 2, 16);
    write_impulse_wav(folder / "stereo-48000.wav", 48000, 2, 8);
    write_impulse_wav(folder / "crossover.wav", 48000, 6, 8);
    std::ofstream(folder / "crossover.cfg") << "48000 2 6 0\n0 0\n0 0 0 0 0 0\n"
                                               "crossover.wav\n0\n0\n0\ncrossover.wav\n1\n0\n1\n"
                                               "crossover.wav\n2\n0\n2\ncrossover.wav\n3\n1\n3\n"
                                               "crossover.wav\n4\n1\n4\ncrossover.wav\n5\n1\n5\n";
    std::ofstream(folder / "formats.txt") << "stereo-96000.wav\nstereo-48000.wav\ncrossover.cfg\n";
    const auto entry = [](Controller& c) {
        // Named first: MSVC does not extend the life of a temporary whose
        // base class member a range-for walks.
        const auto report = shown(c.report());
        for (const auto& [label, value] : report.reference)
            if (label == "List entry")
                return value;
        return std::string();
    };
    const auto names = [&](Controller& c, const std::string& expected, const char* when) {
        const auto r = shown(c.report());
        require(
            r.filter_name == "formats.txt",
            ("list entry: " + std::string(when) + ", the window names " + r.filter_name).c_str());
        require(entry(c) == expected + "; the list keeps 3 entries)",
                ("list entry: " + std::string(when) + ", the window's List entry is " + entry(c))
                    .c_str());
    };
    MemoryStream component, controller;
    {
        HostApplication context;
        Handler handler;
        Processor p;
        Controller c;
        SpeakerArrangement stereo = SpeakerArr::kStereo;
        prepare_connected(context, handler, p, c, stereo, "list entry");
        ProcessSetup at48{kRealtime, kSample32, 512, 48000};
        activate_processing(p, at48, "list entry: the host starts at 48 kHz");
        play_block(p, 2, 2, 64);
        require(c.load_file((folder / "formats.txt").string()) && !p.failure(),
                "list entry: the list refused while the host plays");
        names(c, "stereo-48000.wav (entry 2", "chosen at 48 kHz");
        // The project's rate changes: the host stops, sets up, starts again.
        require(p.setActive(false) == kResultOk, "list entry: the host stops");
        ProcessSetup at96{kRealtime, kSample32, 512, 96000};
        activate_processing(p, at96, "list entry: the host starts at 96 kHz");
        play_block(p, 2, 2, 64);
        require(!p.failure() && p.status().text.find("Filter loaded: 96000 Hz, 2 in, 2 out") == 0,
                ("list entry: at 96 kHz, status " + p.status().text).c_str());
        names(c, "stereo-96000.wav (entry 1", "at 96 kHz");
        require(p.getState(&component) == kResultOk && c.getState(&controller) == kResultOk,
                "list entry: save the project");
        // HOST-28: the same instance goes silent at the missing rate,
        // recovers without a reload, then refuses another file while playing.
        require(p.setActive(false) == kResultOk, "list: stop at 96 kHz");
        ProcessSetup at44{kRealtime, kSample32, 512, 44100};
        activate_processing(p, at44, "list: start at the missing rate");
        const auto probe = [&](bool silent) {
            Block b(2, 2, 512);
            b.in[0][0] = b.in[1][0] = 1;
            require(p.process(b.data) == kResultOk, "list: render stereo impulse");
            for (const auto& channel : b.out)
                for (std::size_t i = 0; i < channel.size(); ++i)
                    require(std::abs(channel[i] - (!silent && i == 0 ? .5f : 0.f)) < 1e-5f,
                            silent ? "mismatch leaked audio" : "list lost its impulse");
        };
        probe(true);
        const auto mismatch = shown(c.report());
        require(mismatch.status_name == "Mismatch" &&
                    mismatch.status.text.find("48000") != std::string::npos &&
                    mismatch.status.text.find("96000") != std::string::npos,
                "list mismatch: " + mismatch.status.text);
        require(p.setActive(false) == kResultOk, "list: stop on mismatch");
        activate_processing(p, at48, "list: back to 48 kHz");
        probe(false);
        names(c, "stereo-48000.wav (entry 2", "back at 48 kHz");
        write_impulse_wav(folder / "wrong.wav", 44100, 2, 8);
        require(!c.load_file((folder / "wrong.wav").string()), "list accepted a wrong rate");
        probe(false);
        const auto refusal = shown(c.report());
        require(refusal.filter_refused.find("wrong.wav") != std::string::npos &&
                    refusal.filter_playing.find("stereo-48000.wav") != std::string::npos &&
                    refusal.explanation.find("48000") != std::string::npos,
                "list refusal: " + refusal.filter_refused + " " + refusal.filter_playing + " " +
                    refusal.explanation);
        p.setActive(false);
        disconnect_and_terminate(p, c);
    }
    std::filesystem::remove_all(folder);
    // Reopened on a track with two inputs and six outputs at 48 kHz, as
    // REAPER reopens: component state, then the controller's, then a start.
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    require(initialize_connected(context, handler, p, c), "list entry: reopen");
    SpeakerArrangement stereo = SpeakerArr::kStereo, surround = SpeakerArr::k51;
    require(p.setBusArrangements(&stereo, 1, &surround, 1) == kResultOk,
            "list entry: 2-in, 6-out buses");
    activate_audio_buses(p);
    component.seek(0, IBStream::kIBSeekSet, nullptr);
    controller.seek(0, IBStream::kIBSeekSet, nullptr);
    require(p.setState(&component) == kResultOk, "list entry: reopen the component");
    require(c.setComponentState(rewound(component)) == kResultOk &&
                c.setState(&controller) == kResultOk,
            "list entry: reopen the controller");
    ProcessSetup at48{kRealtime, kSample32, 512, 48000};
    activate_processing(p, at48, "list entry: the reopened project starts");
    play_block(p, 2, 6, 64);
    require(!p.failure() && p.status().text.find("Filter loaded: 48000 Hz, 2 in, 6 out") == 0,
            ("list entry: reopened, status " + p.status().text).c_str());
    names(c, "crossover.cfg (entry 3", "reopened on six outputs");
    const auto outputs = shown(c.report()).outputs;
    require(outputs.size() == 6, "list: six crossover outputs");
    for (std::size_t i = 0; i < outputs.size(); ++i)
        require(outputs[i].name == "Out " + std::to_string(i + 1) && outputs[i].speaker.empty(),
                "host speaker label on crossover output " + std::to_string(i + 1));
    p.setActive(false);
    disconnect_and_terminate(p, c);
}

// PLUG-27: Audacity 4.0.2's order for the copy behind its window. Until it
// first plays, it sets the copy up at 44.1 kHz whatever the project's rate,
// and starts it only for a moment, with one block of silence, to pass on a
// parameter edit (FlushParameters); exports run in other copies made from
// the state this one saves. A single filter chosen there is kept and checked
// when the host starts the plug-in, so the saved state holds it. While the
// host plays, a file that does not suit is refused, as before.
void chosen_before_host_plays() {
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    SpeakerArrangement mono = SpeakerArr::kMono;
    prepare_connected(context, handler, p, c, mono, "before play");
    ProcessSetup placeholder{kOffline, kSample32, 512, 44100};
    require(p.setupProcessing(placeholder) == kResultOk, "before play: Audacity's setup");
    const auto folder = ::convolver::test::create_temp_folder("convolver-vst3-before-play");
    write_impulse_wav(folder / "room.wav", 48000, 1, 8);
    write_impulse_wav(folder / "hall.wav", 48000, 1, 16);
    write_impulse_wav(folder / "slow.wav", 44100, 1, 8);
    std::ofstream(folder / "room.cfg") << "48000 1 1 0\n0\n0\nroom.wav\n0\n0\n0\n";
    std::ofstream(folder / "slow.cfg") << "44100 1 1 0\n0\n0\nslow.wav\n0\n0\n0\n";
    std::ofstream(folder / "rates.txt") << "slow.cfg\nroom.cfg\n";
    const auto saved_filter = [&](Processor& from) {
        return saved_state(from, "before play: save");
    };
    // jrp's Audacity run on 0.14.0 (20 November 2026): refused here, against
    // 44.1 kHz, and the failure was what the project saved.
    require(c.load_file((folder / "room.cfg").string()) && !p.failure(),
            "a 48 kHz .cfg chosen before the host played was refused");
    auto state = saved_filter(p);
    require(state.configuration && state.configuration->sample_rate == 48000 && !state.failed,
            "the chosen filter is not in the saved state");
    const std::string waiting = "Filter selected. Waiting for the host's audio settings.";
    const auto status_is = [&](const std::string& text, const char* when) {
        const auto s = p.status();
        require(s.text == text && s.status == convolver::HostStatus::unchecked,
                (std::string(when) + ": status " + s.text).c_str());
    };
    status_is(waiting, "chosen before the host played");
    // FlushParameters: started at 44.1 kHz with one block of silence, then
    // stopped. The filter is kept, silent there, and still saved.
    require(p.setActive(true) == kResultOk, "before play: Audacity's flush starts the copy");
    play_block(p, 1, 1, 64);
    require(p.setActive(false) == kResultOk, "before play: Audacity's flush stops the copy");
    state = saved_filter(p);
    require(state.configuration && state.configuration->sample_rate == 48000 && !state.failed,
            "a moment's start at 44.1 kHz lost the chosen filter");
    // jrp (20 November 2026): that start is too little evidence to say the
    // filter is wrong, so Status still says it is waiting.
    status_is(waiting, "after Audacity's flush at 44.1 kHz");
    // The window's report says the same, not Load failed against 44.1 kHz.
    // DIAG-38 (jrp's Audacity run on 1.2.19, 13 December 2026): nor does
    // the note under Mix or Bypass's help call the filter unsuited while
    // Status waits.
    {
        const auto r = c.report();
        require(r && r->status_name == "Waiting for host" && r->status.text == waiting &&
                    r->plays.find(waiting) == 0 &&
                    r->explanation.find("44100") == std::string::npos && r->mix_note.empty() &&
                    r->bypass_silence.empty(),
                ("after Audacity's flush, the window's report: " +
                 (r ? r->status_name + ": " + r->explanation + " Mix note: " + r->mix_note
                    : std::string("none")))
                    .c_str());
    }
    // Stopped: another file chosen is kept too.
    require(c.load_file((folder / "hall.wav").string()), "a second file chosen while stopped");
    state = saved_filter(p);
    require(state.configuration && state.configuration->paths.at(0).impulse.size() == 16,
            "the second file is not in the saved state");
    // A copy made from that state that plays at 48 kHz, as an export does.
    {
        Processor playing;
        prepare(playing, context, mono, "playing copy:");
        MemoryStream saved;
        require(p.getState(&saved) == kResultOk, "playing copy: save");
        saved.seek(0, IBStream::kIBSeekSet, nullptr);
        ProcessSetup project{kOffline, kSample32, 512, 48000};
        require(playing.setState(&saved) == kResultOk &&
                    playing.setupProcessing(project) == kResultOk &&
                    playing.setActive(true) == kResultOk,
                "playing copy: restore and start");
        play_block(playing, 1, 1, 64);
        require(playing.status().status == convolver::HostStatus::active && !playing.failure(),
                ("playing copy: " + playing.status().text).c_str());
        playing.setActive(false);
        playing.terminate();
    }
    // Played once at 48 kHz, then stopped: a list chosen now is kept whole
    // and plays its 48 kHz entry (EDGE-1).
    ProcessSetup project{kRealtime, kSample32, 512, 48000};
    activate_processing(p, project, "before play: the host starts at 48 kHz");
    play_block(p, 1, 1, 64);
    require(p.setActive(false) == kResultOk, "before play: playback stops");
    require(c.load_file((folder / "rates.txt").string()) && !p.failure(),
            "the list refused after the host played");
    state = saved_filter(p);
    require(state.list && state.list->size() == 2, "the list is not what is saved");
    // While the host plays, a 44.1 kHz file is refused and the list's filter
    // keeps playing.
    require(p.setActive(true) == kResultOk, "before play: playback starts again");
    play_block(p, 1, 1, 64);
    require(!c.load_file((folder / "slow.wav").string()), "a 44.1 kHz file accepted while playing");
    state = saved_filter(p);
    require(state.list && p.status().text.find("previous filter kept") != std::string::npos,
            ("a refused file replaced the playing filter: " + p.status().text).c_str());
    // Stopped, the 44.1 kHz file is kept, waiting; the window's read while
    // the host plays at 48 kHz says Silent with both rates, and Status still
    // does after it stops: that read confirmed the mismatch.
    require(p.setActive(false) == kResultOk, "before play: playback stops again");
    require(c.load_file((folder / "slow.wav").string()), "a 44.1 kHz file refused while stopped");
    status_is(waiting, "a 44.1 kHz file chosen while stopped");
    // jrp (21 November 2026): a start that processes several blocks and stops
    // with no Status read while it runs confirms nothing, however many blocks
    // it had, so the filter is still waiting.
    require(p.setActive(true) == kResultOk, "before play: a provisional start");
    for (int i = 0; i < 4; ++i)
        play_block(p, 1, 1, 64);
    require(p.setActive(false) == kResultOk, "before play: the provisional start stops");
    status_is(waiting, "after a start of several blocks with no Status read");
    require(p.setActive(true) == kResultOk, "before play: playback starts at 48 kHz");
    play_block(p, 1, 1, 64);
    play_block(p, 1, 1, 64);
    const auto silent = [&](const char* when) {
        const auto s = p.status();
        require(s.status == convolver::HostStatus::mismatch &&
                    s.text.find("Silent, waiting for ") == 0 &&
                    s.text.find("44100 Hz") != std::string::npos &&
                    s.text.find("48000 Hz") != std::string::npos,
                (std::string(when) + ": status " + s.text).c_str());
    };
    // The window reads its report while the host plays (Processor::view()):
    // that confirms the check.
    {
        const auto r = c.report();
        const auto summary = r ? r->status.text : std::string();
        // DIAG-38: once the host's own settings refuse the filter, the
        // note under Mix says so too.
        const auto unsuited = std::string("The filter does not suit the host's audio settings");
        require(r && r->status_name == "Mismatch" && summary.find("Silent, waiting for ") == 0 &&
                    summary.find("44100 Hz") != std::string::npos &&
                    summary.find("48000 Hz") != std::string::npos &&
                    r->mix_note.find(unsuited) == 0,
                ("the window's report while playing at 48 kHz: " + summary +
                 " Mix note: " + (r ? r->mix_note : std::string()))
                    .c_str());
    }
    // ROBUST-14 (the independent review): that read confirmed the mismatch,
    // so Status shows Mismatch, which comes before Audio fault; a fault met
    // now is not written to the Status parameter as Audio fault.
    {
        Block block(1, 1, 64);
        block.in[0][0] = std::numeric_limits<float>::quiet_NaN();
        ParameterChanges changes;
        block.data.outputParameterChanges = &changes;
        require(p.process(block.data) == kResultOk && changes.getParameterCount() == 0,
                "Audio fault written to Status while it shows Mismatch");
    }
    silent("a 44.1 kHz file played at 48 kHz");
    require(p.setActive(false) == kResultOk, "before play: playback stops at last");
    silent("stopped after playback confirmed the mismatch");
    std::filesystem::remove_all(folder);
    p.setActive(false);
    disconnect_and_terminate(p, c);
}
// EDGE-20: an edit the window makes to the outputs plays, is in the next
// report and marks the project changed, also for a host without setDirty; a
// solo does all but the last, and a refused edit nothing.
void window_output_edits(bool offers_dirty) {
    using Kind = convolver::OutputEdit::Kind;
    HostApplication context;
    Handler handler;
    handler.offers_dirty = offers_dirty;
    Processor p;
    Controller c;
    prepare_connected(context, handler, p, c, SpeakerArr::kStereo, "output edits");
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    activate_processing(p, setup, "output edits activate");
    const auto told = [&] { // Since the last call.
        const bool gesture = handler.edits.size() == 3 && handler.edits[1].id == latency_id;
        const bool heard = offers_dirty ? handler.dirty == 1 && handler.edits.empty() : gesture;
        require(heard || (handler.dirty == 0 && handler.edits.empty()), "an unexpected edit");
        handler.dirty = 0;
        handler.edits.clear();
        return heard;
    };
    static_cast<void>(c.report());
    told();
    require(c.edit_outputs({Kind::mute, 0, true}).empty() && told(), "a mute");
    const auto muted = [&] {
        const auto now = shown(c.report()).speaker_settings.settings;
        return now && now->front().muted;
    };
    require(muted(), "a mute is not in the report");
    require(saved_state(p, "save a mute").outputs->front().muted, "a mute is not saved");
    require(c.edit_outputs({Kind::solo, 1, true}).empty() && !told() &&
                shown(c.report()).speaker_settings.soloed == std::vector<std::size_t>{1},
            "a solo");
    require(!c.edit_outputs({Kind::trim, 1, false, 3}).empty() && !told(), "a trim that raises");
    require(c.edit_outputs({Kind::mute, 0, true}).empty() && !told(), "muted already");
    p.setActive(false);
    disconnect_and_terminate(p, c);
    require(!c.edit_outputs({Kind::mute, 0, false}).empty(), "an edit with no plug-in to reach");
}
// EDGE-20: an aligned copy saved from the window and then chosen: the host is
// told of Gain in Manual, and the project holds neutral settings; the audio
// thread's next block has both.
void window_aligned_copy() {
    using Kind = convolver::OutputEdit::Kind;
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    prepare_connected(context, handler, p, c, SpeakerArr::kStereo, "aligned copy");
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    activate_processing(p, setup, "aligned copy activate");
    const auto folder = ::convolver::test::create_temp_folder("convolver-vst3-aligned");
    write_impulse_wav(folder / "one.wav", 48000, 2, 8, 4);
    std::ofstream(folder / "main.cfg") << "48000 2 2 3\n0 0\n0 0\none.wav\n0\n0.0\n0.0\n"
                                          "one.wav\n1\n1.0\n1.0\n";
    const auto main = (folder / "main.cfg").string(), copy = (folder / "copy.cfg").string();
    std::array<float, 512> in{}, left{}, right{};
    in.fill(.25f);
    FloatBlock<2> block({in.data(), in.data()}, {left.data(), right.data()}, 512);
    const auto level = [&] {
        for (int i = 0; i < 20; ++i)
            require(p.process(block.data) == kResultOk, "aligned copy render");
        return std::pair{left.back(), right.back()};
    };
    require(!c.save_aligned_copy({}).empty(), "a copy of no filter");
    require(c.load_file(main), "main.cfg");
    c.setParamNormalized(gain_mode_id, normalized_gain_mode(convolver::GainMode::no_clipping));
    level();
    require(c.edit_outputs({Kind::trim, 0, false, -6}).empty() &&
                c.edit_outputs({Kind::polarity, 1, true}).empty(),
            "aligned");
    const auto before = level();
    require(before.first > .01f && before.second < -.01f, "the alignment does not play");
    static_cast<void>(c.report());
    handler.edits.clear();
    handler.dirty = 0;
    require(c.save_aligned_copy({}).empty() && c.save_aligned_copy(copy).empty() &&
                !c.save_aligned_copy(copy).empty() && handler.edits.empty() && !handler.dirty,
            "a copy saved, which is not an edit of the project");
    require(c.load_file(copy) && handler.dirty > 0 &&
                std::ranges::any_of(handler.edits, [](const auto& e) { return e.id == gain_id; }),
            "the host is not told of the copy's Gain");
    require(gain_mode(c.getParamNormalized(gain_mode_id)) == convolver::GainMode::set,
            "the copy does not play in Manual");
    const auto after = level();
    require(std::abs(after.first - before.first) < 1e-5f &&
                std::abs(after.second - before.second) < 1e-5f,
            "the copy plays at " + std::to_string(after.first) + " and " +
                std::to_string(after.second) + ", not " + std::to_string(before.first) + " and " +
                std::to_string(before.second));
    const auto saved = saved_state(p, "save a copy");
    require(saved.outputs && saved.outputs->front() == convolver::HostOutputSettings{} &&
                saved.settings && saved.settings->gain_mode == convolver::GainMode::set,
            "the project does not hold neutral settings");
    require(shown(c.report()).outputs_note.starts_with("The alignment is now in"), "the note");
    p.setActive(false);
    disconnect_and_terminate(p, c);
    require(!c.save_aligned_copy({}).empty(), "a copy with no plug-in to reach");
    std::filesystem::remove_all(folder);
}
// EDGE-4: a window's edits to the filters compared reach the processor from
// the controller, are saved and reported back, and tell the host that the
// project changed; one that changes nothing, or is refused, does not. The end
// of a comparison gives the host the new Gain and Gain mode.
void window_comparison_edits(bool offers_dirty) {
    using Kind = convolver::ComparisonEdit::Kind;
    HostApplication context;
    Handler handler;
    handler.offers_dirty = offers_dirty;
    Processor p;
    Controller c;
    prepare_connected(context, handler, p, c, SpeakerArr::kStereo, "comparison edits");
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    activate_processing(p, setup, "comparison edits activate");
    const auto folder = ::convolver::test::create_temp_folder("convolver-vst3-comparison");
    const auto one = folder / "one.wav", two = folder / "two.wav",
               other = folder / "other rate.wav";
    write_impulse_wav(one, 48000, 2, 8);
    write_impulse_wav(two, 48000, 2, 8, 4);
    write_impulse_wav(other, 44100, 2, 8);
    const auto told = [&] { // Since the last call.
        const bool heard = offers_dirty ? handler.dirty > 0 : !handler.edits.empty();
        handler.dirty = 0;
        handler.edits.clear();
        return heard;
    };
    const auto now = [&] { return shown(c.report()).comparison; };
    // Until audio plays, the host may still change its rate, so a file for
    // another is kept.
    std::array<float, 512> in{}, left{}, right{};
    FloatBlock<2> block({in.data(), in.data()}, {left.data(), right.data()}, 512);
    require(p.process(block.data) == kResultOk, "comparison edits render");
    const auto send = [&](convolver::ComparisonEdit edit) {
        edit.filters = now().filters; // What the window shows.
        return c.edit_comparison(edit);
    };
    require(!send({.kind = Kind::remove}).empty(), "an edit without a filter");
    require(c.load_file(one.string()) && told(), "the first filter");
    require(!now().active && now().can_compare, "one filter");
    require(!c.load_file(other.string(), convolver::FileLoad::beside) && !now().active,
            "one for another rate beside it");
    told();
    require(c.load_file(two.string(), convolver::FileLoad::beside) && told() && now().active &&
                now().sides[0].plays && now().sides[1].title == "two.wav",
            "the second filter");
    require(send({.kind = Kind::play, .letter = 1}).empty() && told() && now().sides[1].plays,
            "a switch");
    require(send({.kind = Kind::play, .letter = 1}).empty() && !told(),
            "a switch to the one that plays");
    // Chosen in a menu that was open while other filters came.
    require(!c.edit_comparison({.kind = Kind::remove, .filters = now().filters - 1}).empty() &&
                !told() && now().active,
            "an edit about other filters");
    require(send({.kind = Kind::rename, .letter = 1, .name = "Night"}).empty() && told() &&
                now().sides[1].title == "Night",
            "a name");
    require(!send({.kind = Kind::rename, .letter = 1, .name = "a\nb"}).empty() && !told() &&
                now().sides[1].title == "Night",
            "a name on two lines");
    const auto saved = saved_state(p, "save a comparison");
    require(saved.bank && saved.bank->slots.size() == 2 && saved.bank->playing == 1 &&
                saved.bank->slots[1].name == "Night",
            "the comparison is not saved");
    // Kept alone, the louder one stays as quiet as it was.
    const auto lower = now().sides[1].reduction_db;
    require(lower && *lower < -1, "the louder filter was not matched");
    handler.edits.clear();
    require(send({.kind = Kind::remove, .letter = 0}).empty() && !now().active &&
                now().put_back == "one.wav",
            "a removal");
    const auto gain = [&] { return gain_db(c.getParamNormalized(gain_id)); };
    require(std::abs(gain() - *lower) < 1e-3 &&
                std::ranges::any_of(handler.edits,
                                    [](const Handler::Edit& e) { return e.id == gain_id; }),
            "Gain did not take the level over: " + std::to_string(gain()));
    // EDGE-14: and the end of it gives Match loudness back as it was.
    require(c.setParamNormalized(match_loudness_id, 1) == kResultOk, "Match loudness");
    handler.edits.clear();
    require(
        send({.kind = Kind::put_back}).empty() && now().active && std::abs(gain()) < 1e-3 &&
            c.getParamNormalized(match_loudness_id) == 0 &&
            std::ranges::any_of(handler.edits,
                                [](const Handler::Edit& e) { return e.id == match_loudness_id; }),
        "Put Back: Gain " + std::to_string(gain()));
    // A blind comparison: each step reaches the processor, the report names
    // neither filter and the project, which holds both, says nothing of it.
    require(send({.kind = Kind::blind_start, .on = true}).empty() && now().blind &&
                now().sides[0].plays && now().sides[0].title == "1" && now().sides[1].title == "2",
            "a blind comparison");
    // The host's control tells no more than the window.
    const auto slot_is = [&](std::uint32_t slot, const std::string& name) {
        String128 value{};
        require(filter_slot(c.getParamNormalized(slot_id)) == slot &&
                    c.getParamStringByValue(slot_id, normalized_slot(slot), value) == kResultOk &&
                    utf8(value) == name,
                "Filter Slot is not at " + name + ": " + utf8(value));
    };
    slot_is(0, "A · Blind 1");
    require(p.process(block.data) == kResultOk, "comparison edits render in the silence");
    require(!send({.kind = Kind::rename, .letter = 1, .name = "Day"}).empty(),
            "a name during a blind comparison");
    require(!c.load_file({}, convolver::FileLoad::next) && now().blind,
            "a step through the folder during a blind comparison");
    require(send({.kind = Kind::play, .letter = 1}).empty() && now().sides[1].plays, "2");
    slot_is(1, "B · Blind 2");
    const auto during = saved_state(p, "save a blind comparison");
    require(during.bank && during.bank->slots.size() == 2 && during.bank->slots[1].name == "Night",
            "a blind comparison lost what the project holds");
    require(send({.kind = Kind::blind_prefer}).empty() && now().rounds == 1 && now().answered,
            "an answer");
    require(send({.kind = Kind::blind_reveal}).empty() && !now().blind &&
                now().revealed.starts_with("You preferred ") &&
                now().sides[0].was + now().sides[1].was == 3,
            "Reveal: " + now().revealed);
    if (now().sides[1].plays)
        slot_is(1, "B · Night");
    else
        slot_is(0, "A · one.wav");
    p.setActive(false);
    disconnect_and_terminate(p, c);
    require(!c.edit_comparison({.kind = Kind::remove, .letter = 0}).empty(),
            "an edit with no plug-in to reach");
    std::filesystem::remove_all(folder);
}
// EDGE-4: a file that Auto-Reload read again (FileLoad::follow) keeps the
// version before beside it. The host is told of each and is given only the one
// that plays, as loud as it is heard, which a new instance opens as one filter
// and this one takes back without losing the comparison.
void file_versions() {
    using Kind = convolver::ComparisonEdit::Kind;
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    prepare_connected(context, handler, p, c, SpeakerArr::kStereo, "file versions");
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    activate_processing(p, setup, "file versions activate");
    const auto folder = ::convolver::test::create_temp_folder("convolver-vst3-versions");
    const auto file = folder / "room.wav";
    write_impulse_wav(file, 48000, 2, 8);
    std::array<float, 512> in{}, left{}, right{};
    in.fill(.25f);
    FloatBlock<2> block({in.data(), in.data()}, {left.data(), right.data()}, 512);
    const auto heard = [&] {
        for (int i = 0; i < 40; ++i)
            require(p.process(block.data) == kResultOk, "file versions render");
        return left.back();
    };
    const auto now = [&] { return shown(c.report()).comparison; };
    require(c.load_file(file.string()), "the file");
    const auto alone = heard();
    write_impulse_wav(file, 48000, 2, 8, 4); // 12 dB louder.
    require(c.load_file(file.string(), convolver::FileLoad::reload) && !now().active, "Reload");
    write_impulse_wav(file, 48000, 2, 8);
    handler.dirty = 0;
    require(c.load_file(file.string(), convolver::FileLoad::follow) && handler.dirty > 0 &&
                now().versions && now().sides[1].plays,
            "Auto-Reload");
    require(std::abs(heard() - alone) < 1e-4f, "the version now");
    const auto after = saved_state(p, "save the version now");
    require(after.configuration && !after.bank, "the version now, which is as it was read");
    require(c.edit_comparison({.kind = Kind::play,
                               .letter = static_cast<std::uint32_t>(now().sides[0].letter),
                               .filters = now().filters})
                .empty(),
            "the version before");
    const auto matched = heard();
    require(matched > .1f && matched < .5f, "not matched: " + std::to_string(matched));
    MemoryStream state;
    require(p.getState(&state) == kResultOk, "save the version before");
    const auto before = saved_state(p, "save the version before");
    require(before.bank && before.bank->slots.size() == 1 && before.bank->slots[0].offset_db < -6 &&
                before.bank->playing == 0,
            "the version before, without its level");
    // Restored as a host undoes something else, while the other plays.
    require(c.edit_comparison({.kind = Kind::play,
                               .letter = static_cast<std::uint32_t>(now().sides[1].letter),
                               .filters = now().filters})
                .empty(),
            "the version now again");
    state.seek(0, IBStream::kIBSeekSet, nullptr);
    require(p.setState(&state) == kResultOk && now().versions && now().sides[0].plays &&
                std::abs(heard() - matched) < 1e-4f,
            "a restore of the version before");
    // A save that cannot be read is still told after a change to the comparison.
    std::ofstream(file, std::ios::binary | std::ios::trunc) << "not a sound file";
    require(!c.load_file(file.string(), convolver::FileLoad::follow) && p.failure(),
            "a damaged save");
    require(c.edit_comparison({.kind = Kind::play,
                               .letter = static_cast<std::uint32_t>(now().sides[1].letter),
                               .filters = now().filters})
                    .empty() &&
                now().versions && now().sides[1].plays && p.failure(),
            "a damaged save forgotten at the next edit");
    p.setActive(false);
    // And a project opened again.
    Processor again;
    Controller window;
    prepare_connected(context, handler, again, window, SpeakerArr::kStereo, "versions again");
    state.seek(0, IBStream::kIBSeekSet, nullptr);
    require(again.setState(&state) == kResultOk, "open the version before");
    activate_processing(again, setup, "versions again activate");
    for (int i = 0; i < 40; ++i)
        require(again.process(block.data) == kResultOk, "file versions render again");
    require(std::abs(left.back() - matched) < 1e-4f && !shown(window.report()).comparison.active,
            "opened again at " + std::to_string(left.back()));
    again.setActive(false);
    disconnect_and_terminate(again, window);
    disconnect_and_terminate(p, c);
    std::filesystem::remove_all(folder);
}

// EDGE-26 and EDGE-13 with a stereo filter, whose delay is the 100 frames of
// its one tap: Width arrives in process(), as Mix does; Report filter delay is
// in what the host reads and in the dry signal, played or stopped, and every
// file, comparison or state that changes the delay changes both at once.
void width_and_filter_delay() {
    using Kind = convolver::ComparisonEdit::Kind;
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    prepare_connected(context, handler, p, c, SpeakerArr::kStereo, "filter delay");
    const auto folder = ::convolver::test::create_temp_folder("convolver-vst3-filter-delay");
    const auto at_100 = folder / "at 100.wav", at_40 = folder / "at 40.wav";
    write_impulse_wav(at_100, 48000, 2, 101, 1, 100);
    write_impulse_wav(at_40, 48000, 2, 101, 1, 40);
    require(c.load_file(at_100.string()) && p.getLatencySamples() == 0, "the filter at 100");
    const auto report = [&](bool on) {
        require(c.setParamNormalized(report_filter_delay_id, on ? 1 : 0) == kResultOk,
                "Report filter delay");
    };
    std::vector<uint32> told;
    handler.on_restart = record_latency(p, told);
    // Stopped, the host reads what the next start will play.
    report(true);
    require(p.getLatencySamples() == 100 && told == std::vector<uint32>{100},
            "the delay a stopped plug-in tells: " + std::to_string(p.getLatencySamples()));
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    activate_processing(p, setup, "filter delay activate");
    require(p.getLatencySamples() == 100 && told.size() == 1, "the start changed the delay told");

    std::array<float, 512> in_left{}, in_right{}, left{}, right{};
    FloatBlock<2> block({in_left.data(), in_right.data()}, {left.data(), right.data()}, 512);
    const auto play = [&](ParameterChanges* changes = nullptr) {
        block.data.inputParameterChanges = changes;
        require(p.process(block.data) == kResultOk, "filter delay render");
        block.data.inputParameterChanges = nullptr;
    };
    // An impulse on the left alone, after silence: where it comes out.
    const auto probe = [&] {
        in_left.fill(0);
        play();
        play();
        in_left[0] = 1;
        play();
        in_left[0] = 0;
        const auto at = std::ranges::find_if(left, [](float v) { return std::abs(v) > 1e-6f; });
        return at - left.begin();
    };
    const auto edit = [&](ParamID id, ParamValue value) {
        ParameterChanges changes;
        add_edit(changes, id, value);
        play(&changes);
    };
    // The dry signal, which Bypass plays, comes with the filtered one.
    require(probe() == 100 && std::abs(left[100] - .5f) < 1e-6 && std::abs(right[100]) < 1e-6,
            "the filtered sound");
    edit(bypass_id, 1);
    require(probe() == 100, "Bypass is not as late as the filter");
    edit(bypass_id, 0);
    // Width: 0 gives both outputs the middle; 200% halves it.
    edit(width_id, 0);
    require(probe() == 100 && std::abs(left[100] - .25f) < 1e-6 &&
                std::abs(right[100] - .25f) < 1e-6 && p.settings().width == 0,
            "Width 0");
    edit(width_id, normalized_width(2));
    require(probe() == 100 && std::abs(left[100] - .375f) < 1e-6 &&
                std::abs(right[100] + .125f) < 1e-6,
            "Width 200%");
    require(saved_state(p, "save Width").settings.value_or(convolver::HostSettings{}).width == 2,
            "Width is not saved");
    edit(width_id, normalized_width(1));

    // While it plays: off and on, a file with another delay, and one beside it.
    told.clear();
    {
        const convolver::test_log::LogSince log(process_log);
        report(false);
        require(told == std::vector<uint32>{0} && probe() == 100 &&
                    contains(log.text(), "no longer"),
                "the delay no longer reported: " + log.text());
        edit(bypass_id, 1);
        require(probe() == 0, "Bypass is late without a delay reported");
        edit(bypass_id, 0);
        report(true);
        require(told == std::vector<uint32>{0, 100}, "the delay reported again");
    }
    require(c.load_file(at_40.string()) && p.getLatencySamples() == 40 && told.back() == 40 &&
                probe() == 40,
            "a file with another delay");
    // One that cannot be built is refused, and what plays plays on.
    told.clear();
    latency_preparation_for_tests = [] { throw std::runtime_error("no memory for the test"); };
    const bool refused = !c.load_file(at_100.string());
    latency_preparation_for_tests = nullptr;
    require(refused && told.empty() && p.getLatencySamples() == 40 && probe() == 40,
            "a file whose processor could not be built");
    // Two that differ have none to report; the last one alone has its own.
    require(c.load_file(at_100.string(), convolver::FileLoad::beside) &&
                p.getLatencySamples() == 0 && told.back() == 0 && probe() == 40,
            "two filters with different delays");
    // EDGE-4: a blind comparison lines them up, so they have one; the processor
    // built for it starts in the silence that hides which of them plays.
    const auto edit_pair = [&](Kind kind) {
        return c.edit_comparison({.kind = kind,
                                  .on = kind == Kind::blind_start,
                                  .filters = shown(c.report()).comparison.filters});
    };
    edit(gain_id, normalized_gain(-6));
    in_left.fill(.5f);
    play();
    FUnknownPtr<Presonus::IGainReductionInfo> meter(static_cast<IEditController*>(&c));
    require(meter != nullptr, "IGainReductionInfo not offered beside a comparison");
    const double metered = meter->getGainReductionValueInDb();
    require(edit_pair(Kind::blind_start).empty() && p.getLatencySamples() == 100,
            "a blind comparison lines the delays up: " + std::to_string(p.getLatencySamples()));
    require(metered < -5 && meter->getGainReductionValueInDb() == 0,
            "the host's meter in a blind comparison: " + std::to_string(metered));
    std::size_t silent = 0;
    for (; silent < 100; ++silent) {
        play();
        if (std::ranges::any_of(left, [](float v) { return v != 0; }))
            break;
    }
    require(silent >= 24000 / 512 && silent < 60,
            "the silence before a round: " + std::to_string(silent) + " blocks");
    require(edit_pair(Kind::blind_reveal).empty() && p.getLatencySamples() == 0, "Reveal");
    edit(gain_id, normalized_gain(0));
    const auto comparison = shown(c.report()).comparison;
    require(
        comparison.active &&
            c.edit_comparison({.kind = Kind::remove, .letter = 1, .filters = comparison.filters})
                .empty(),
        "the second filter removed");
    require(p.getLatencySamples() == 40 && told.back() == 40 && probe() == 40,
            "the filter left: " + std::to_string(p.getLatencySamples()));
    // A project without the setting brings the latency back with it.
    auto plain = saved_state(p, "save the delay");
    require(plain.settings && plain.settings->report_filter_delay, "the setting is not saved");
    plain.settings->report_filter_delay = false;
    require(p.setState(state_stream(plain, "encode the project").get()) == kResultOk &&
                p.getLatencySamples() == 0 && told.back() == 0 &&
                c.getParamNormalized(report_filter_delay_id) == 0,
            "a project without the setting");
    handler.on_restart = nullptr;
    p.setActive(false);
    disconnect_and_terminate(p, c);
    std::filesystem::remove_all(folder);
}
// VST3-17: a host without IComponentHandler2 (Audacity 4.0.2) stores the
// state only after the plug-in reports an edit, so an accepted file is
// reported as one edit of Latency that keeps its value: begin, perform with
// the current value, end. So is one for a host whose setDirty answers
// anything but kResultOk. Nothing else changes: no other parameter, no
// latency restart, no new Latency for the processor. A refused file reports
// nothing.
void load_without_set_dirty(bool offers_dirty) {
    HostApplication context;
    Handler handler;
    handler.offers_dirty = offers_dirty;
    handler.dirty_result = kResultFalse; // Used only when offered.
    Processor p;
    Controller c;
    prepare_connected(context, handler, p, c, SpeakerArr::kMono, "no-dirty");
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    activate_processing(p, setup, "no-dirty activate");
    // A Latency other than the default, so "keeps its value" is checked
    // against a value the user chose.
    const auto latency = normalized_latency(1024);
    require(c.setParamNormalized(latency_id, latency) == kResultOk, "no-dirty Latency");
    const auto gain = c.getParamNormalized(gain_id), mix = c.getParamNormalized(mix_id),
               bypass = c.getParamNormalized(bypass_id);
    const auto folder = ::convolver::test::create_temp_folder("convolver-vst3-no-dirty");
    const auto good = folder / "room.wav", wrong = folder / "other rate.wav";
    write_impulse_wav(good, 48000, 1, 8);
    write_impulse_wav(wrong, 44100, 1, 8);
    handler.edits.clear();
    handler.restarts.clear();
    require(c.load_file(good.string()) && handler.dirty == (offers_dirty ? 1 : 0),
            "no-dirty file not loaded");
    const bool one_gesture = handler.edits.size() == 3 && handler.edits[0].kind == 'b' &&
                             handler.edits[1].kind == 'p' && handler.edits[2].kind == 'e' &&
                             std::all_of(handler.edits.begin(), handler.edits.end(),
                                         [](const Handler::Edit& e) { return e.id == latency_id; });
    if (!one_gesture) {
        std::string seen;
        for (const auto& e : handler.edits)
            seen += std::string(1, e.kind) + " " + std::to_string(e.id) + " " +
                    std::to_string(e.value) + "; ";
        require(false, ("an accepted file was not reported as one Latency edit: " + seen).c_str());
    }
    require(handler.edits[1].value == latency && c.getParamNormalized(latency_id) == latency,
            "the reported Latency edit changed its value");
    require(c.getParamNormalized(gain_id) == gain && c.getParamNormalized(mix_id) == mix &&
                c.getParamNormalized(bypass_id) == bypass,
            "loading a file changed Gain, Mix or Bypass");
    require(handler.latency_restarts() == 0, "the reported edit asked for a latency restart");
    // The state a host stores after that edit holds the file's filter.
    const auto state = saved_state(p, "no-dirty save");
    require(state.configuration && state.configuration->sample_rate == 48000,
            "the state after the reported edit does not hold the file's filter");
    // What a host does with the edit: it hands the value back, in
    // setParamNormalized and in process(). Neither is a new Latency.
    require(c.setParamNormalized(latency_id, handler.edits[1].value) == kResultOk &&
                handler.latency_restarts() == 0,
            "the edit's value handed back read as a new Latency");
    ParameterChanges changes;
    add_edit(changes, latency_id, latency);
    require(flush_changes(p, &changes) == kResultOk, "no-dirty process");
    require(p.getLatencySamples() == 1024, "the edit's value in process() changed the latency");
    handler.edits.clear();
    play_block(p, 1, 1, 64); // PLUG-27: refused only while the host plays audio.
    require(!c.load_file(wrong.string()) && handler.edits.empty(),
            "a refused file reported an edit");
    std::filesystem::remove_all(folder);
    p.setActive(false);
    disconnect_and_terminate(p, c);
}
// One instance, mono at `rate`, its halves connected as hosts connect them.
struct NamedInstance {
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    explicit NamedInstance(double rate = 48000) {
        require(initialize_connected(context, handler, p, c), "name instance");
        SpeakerArrangement mono = SpeakerArr::kMono;
        ProcessSetup setup{kRealtime, kSample32, 512, rate};
        require(p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk &&
                    p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk,
                "name activate");
    }
    ~NamedInstance() {
        p.setActive(false);
        disconnect_and_terminate(p, c);
    }
};
// DIAG-43: a host may acknowledge the window edit but delay or omit the
// corresponding process() point. Measure an impulse and its echo independently
// of what either the controller or the saved state says.
void bypass_handoff() {
    NamedInstance pair;
    auto& [context, handler, p, c] = pair;
    activate_audio_buses(p);
    convolver::HostState state;
    std::vector<float> taps(301, 0);
    taps.front() = .5f;
    taps.back() = .25f;
    state.configuration =
        convolver::Configuration{48000, 1, 1, 0, {}, {}, {{taps, {{0, 1}}, {{0, 1}}}}};
    MemoryStream stream;
    write_rewound_state(stream, state, "handoff state");
    require(p.setState(&stream) == kResultOk && p.setProcessing(true) == kResultOk,
            "handoff start");
    std::array<float, 512> in{}, out{};
    FloatBlock<1> buffers({in.data()}, {out.data()}, 512);
    auto play = [&](ParameterChanges* changes = nullptr) {
        buffers.data.inputParameterChanges = changes;
        require(p.process(buffers.data) == kResultOk, "handoff render");
        buffers.data.inputParameterChanges = nullptr;
    };
    auto impulse = [&](bool dry, float scale = 1.f) {
        std::vector<float> samples;
        const auto delay = p.getLatencySamples();
        in[0] = 1;
        do {
            play();
            samples.insert(samples.end(), out.begin(), out.end());
            in[0] = 0;
        } while (samples.size() <= delay + 300);
        require(std::abs(samples[delay] - (dry ? 1.f : .5f * scale)) < 1e-5f &&
                    std::abs(samples[delay + 300] - (dry ? 0.f : .25f * scale)) < 1e-5f,
                dry ? "bypassed impulse or echo" : "filtered impulse or echo");
    };
    auto edit = [&](ParamID id, double value) {
        handler.edits.clear();
        require(c.beginEdit(id) == kResultOk &&
                    c.edit_from_window(id, value) == handler.edit_result &&
                    c.endEdit(id) == kResultOk && handler.kinds(id) == "bpe",
                "window edit");
        return handler.edits.at(1);
    };
    auto deliver = [&](Handler::Edit e, bool flush) {
        ParameterChanges changes;
        add_edit(changes, e.id, e.value);
        if (flush)
            require(flush_changes(p, &changes) == kResultOk, "handoff flush");
        else
            play(&changes);
    };
    auto check = [&](const char* expected) {
        const auto text = c.diagnostics();
        require(text.find(expected) != std::string::npos,
                std::string("missing ") + expected + "\n" + text);
    };
    check("Bypass: last edit none, received none, last audio none");
    check("Gain: last edit none, received none, last audio none, window 0 dB");
    check("audio segments rendered: 0)");
    play();
    check("audio segments rendered: 1)");
    impulse(false);
    // Without a component handler the SDK itself refuses window edits.
    const auto initial_gain = c.getParamNormalized(gain_id);
    require(c.setComponentHandler(nullptr) == kResultOk &&
                c.edit_from_window(bypass_id, 1) == kResultFalse &&
                c.edit_from_window(mix_id, 0) == kResultFalse &&
                c.edit_from_window(gain_id, normalized_gain(-6)) == kResultFalse &&
                c.getParamNormalized(bypass_id) == 0 && c.getParamNormalized(mix_id) == 1 &&
                c.getParamNormalized(gain_id) == initial_gain,
            "window kept an edit without a component handler");
    check("Gain: last edit -6 dB (failed), received none, last audio 0 dB, window 0 dB");
    require(c.setComponentHandler(&handler) == kResultOk, "restore component handler");
    // The host can reject an edit when its input queue is full.
    handler.edit_result = kResultFalse;
    edit(bypass_id, 1);
    require(c.getParamNormalized(bypass_id) == 0 && shown(c.report()).status_name == "Active",
            "rejected Bypass left the window bypassed");
    check("Bypass: last edit on (failed), received none, last audio off, window off");
    const auto gain = c.getParamNormalized(gain_id);
    edit(gain_id, normalized_gain(-6));
    require(c.getParamNormalized(gain_id) == gain, "rejected Gain still displayed");
    check("Gain: last edit -6 dB (failed), received none, last audio 0 dB, window 0 dB");
    require(c.diagnostics().find("Gain differs") == std::string::npos, "stale Gain warning");
    handler.edit_result = kResultOk;
    const auto cut = edit(gain_id, normalized_gain(-6.5));
    impulse(false);
    check("Gain: last edit -6.5 dB (OK), received none, last audio 0 dB, window -6.5 dB");
    check("Gain differs");
    deliver(cut, true);
    check("Gain: last edit -6.5 dB (OK), received -6.5 dB (1), last audio 0 dB");
    play();
    impulse(false, static_cast<float>(std::pow(10., -6.5 / 20.)));
    check("received -6.5 dB (1), last audio -6.5 dB, window -6.5 dB");
    require(c.diagnostics().find("Gain differs") == std::string::npos,
            "Gain warning after delivery");
    // Host automation can supersede a window edit. Only the final usable
    // point per queue is applied. A non-finite final point is ignored.
    ParameterChanges gains;
    int32 at = 0;
    auto* levels = gains.addParameterData(gain_id, at);
    levels->addPoint(0, normalized_gain(-12), at);
    levels->addPoint(64, normalized_gain(3), at);
    play(&gains);
    check("Gain: last edit -6.5 dB (OK), received 3 dB (2), last audio 3 dB, window -6.5 dB");
    check("Gain differs");
    levels->addPoint(128, std::numeric_limits<double>::quiet_NaN(), at);
    play(&gains);
    c.setParamNormalized(gain_id, normalized_gain(3));
    check("received 3 dB (2), last audio 3 dB, window 3 dB");
    deliver(edit(gain_id, normalized_gain(0)), false);
    check("Gain: last edit 0 dB (OK), received 0 dB (3), last audio 0 dB, window 0 dB");
    impulse(false);
    const auto on = edit(bypass_id, 1);
    require(shown(c.report()).status_name == "Bypassed", "window bypass");
    // A previous accepted edit can still be queued with the engine stopped.
    // A refusal must keep that value even though the last render was wet.
    handler.edit_result = kResultFalse;
    edit(bypass_id, 0);
    require(c.getParamNormalized(bypass_id) == 1 && shown(c.report()).status_name == "Bypassed",
            "lost pending Bypass on refusal");
    check("Bypass: last edit off (failed), received none, last audio off, window on");
    handler.edit_result = kResultOk;
    edit(bypass_id, 1);
    for (int i = 0; i < 100; ++i)
        play();
    impulse(false);
    require(!saved_state(p, "undelivered").bypass, "saved the unreceived edit");
    check("Bypass: last edit on (OK), received none, last audio off, window on");
    check("Bypass differs");
    // Withhold both editor parameters. Even with the window set to dry
    // the echo survives, whether Bypass is clear or checked. A host
    // bypass sent through the queue below removes the echo.
    edit(bypass_id, 0);
    edit(mix_id, 0);
    impulse(false);
    check("Mix: last edit 0% (OK), received none, last audio 100%, window 0%");
    check("Mix differs");
    edit(bypass_id, 1);
    impulse(false);
    edit(mix_id, 1);
    deliver(on, true);
    require(saved_state(p, "delivered").bypass, "missed bypass flush");
    check("Bypass: last edit on (OK), received on (1), last audio off");
    play();
    impulse(true);
    check("Bypass: last edit on (OK), received on (1), last audio on, window on");
    require(c.diagnostics().find("differs between the window and the last audio") ==
                std::string::npos,
            "reported a discrepancy after bypass arrived");
    const auto off = edit(bypass_id, 0);
    impulse(true);
    deliver(off, false);
    impulse(false);
    check("Bypass: last edit off (OK), received off (2), last audio off");
    // Host automation without an editor gesture. Ignore a malformed
    // point. A change exactly at the end affects only the next block.
    ParameterChanges automation;
    int32 index = 0;
    auto* queue = automation.addParameterData(bypass_id, index);
    queue->addPoint(16, std::numeric_limits<double>::quiet_NaN(), index);
    queue->addPoint(512, 1, index);
    play(&automation);
    check("Bypass: last edit off (OK), received on (3), last audio off");
    play();
    impulse(true);
    check("Bypass: last edit off (OK), received on (3), last audio on, window off");
    // A host that mirrors the change to the controller reconciles the
    // two even though the last editor request still says off.
    c.setParamNormalized(bypass_id, 1);
    check("Bypass: last edit off (OK), received on (3), last audio on, window on");
    require(c.diagnostics().find("Bypass differs") == std::string::npos,
            "compared audio with a historical edit");
    c.setParamNormalized(bypass_id, 0);
    deliver(off, false);
    impulse(false);
    handler.edit_result = kResultFalse;
    edit(mix_id, 0);
    impulse(false);
    check("Mix: last edit 0% (failed), received none, last audio 100%, window 100%");
    require(c.getParamNormalized(mix_id) == 1, "rejected Mix still displayed");
    handler.edit_result = kResultOk;
    edit(mix_id, .19);
    handler.edit_result = kResultFalse;
    edit(mix_id, 0);
    check("Mix: last edit 0% (failed), received none, last audio 100%, window 19%");
    handler.on_edit = [&] { c.setParamNormalized(mix_id, .75); };
    edit(mix_id, 0);
    handler.on_edit = nullptr;
    require(c.getParamNormalized(mix_id) == .75, "undid a host update during refusal");
    handler.edit_result = kResultOk;
    deliver(edit(mix_id, 0), false);
    impulse(true);
    check("Mix: last edit 0% (OK), received 0% (1), last audio 0%");
    // State can also change all three targets without a host parameter point.
    state.bypass = true;
    state.settings.emplace().gain_db = -12;
    MemoryStream restored;
    write_rewound_state(restored, state, "handoff restore");
    require(p.setState(&restored) == kResultOk, "restore bypass");
    play();
    check("Bypass: last edit off (OK), received off (4), last audio on");
    check("Mix: last edit 0% (OK), received 0% (1), last audio 100%");
    check("Gain: last edit 0 dB (OK), received 0 dB (3), last audio -12 dB");
    p.setProcessing(false);
}
// PLUG-22: the controller state keeps the chosen file's name, which the
// window shows again after the project is reopened, but only while the
// filter it belongs to plays; and Bypass from the controller reads as
// Bypassed at once.
void saved_filter_name() {
    // The format: anything not ours reads as no name.
    const ControllerState kept{"room (left).wav", "0123456789abcdef"};
    const auto encoded = encode_controller_state(kept);
    const auto back = decode_controller_state(encoded);
    require(back.name == kept.name && back.identity == kept.identity,
            "controller state round trip");
    for (const auto& bad :
         {std::string(), encoded.substr(0, encoded.size() - 1), std::string("CVCS"),
          std::string("CVCX") + encoded.substr(4), encode_controller_state({"", ""}).substr(0, 9),
          encode_controller_state({"room.wav", ""}), encode_controller_state({"", "1"})}) {
        const auto none = decode_controller_state(bad);
        require(none.name.empty() && none.identity.empty(), "damaged controller state read");
    }
    auto newer = encoded;
    newer[4] = 2;
    require(decode_controller_state(newer).name.empty(), "a newer controller state read");
    auto long_name =
        encode_controller_state({std::string(convolver::max_filter_name_bytes + 1, 'a'), "1"});
    require(decode_controller_state(long_name).name.empty(), "an over-long name read");

    // Before PLUG-22 the controller state was empty; it still is with no file.
    {
        NamedInstance fresh;
        MemoryStream empty;
        require(fresh.c.getState(&empty) == kResultOk && empty.getSize() == 0,
                "a controller state without a file");
        require(fresh.c.setState(rewound(empty)) == kResultOk &&
                    fresh.c.setState(nullptr) == kResultOk,
                "an empty controller state refused");
    }
    const auto folder = ::convolver::test::create_temp_folder("convolver-vst3-name");
    const auto good = folder / "room.wav", other = folder / "hall.wav";
    write_impulse_wav(good, 48000, 1, 8);
    write_impulse_wav(other, 48000, 1, 16);
    MemoryStream component, controller, hall;
    std::string identity;
    {
        NamedInstance first;
        require(first.c.load_file(good.string()), "name file not loaded");
        const auto report = first.c.report();
        identity = shown(report).filter_identity;
        require(identity.size() == 16, "no filter identity");
        // Bypass from the host or the window: Bypassed before audio runs.
        require(first.c.setParamNormalized(bypass_id, 1) == kResultOk &&
                    shown(first.c.report()).status_name == "Bypassed",
                "bypass not shown at once");
        require(first.c.setParamNormalized(bypass_id, 0) == kResultOk &&
                    shown(first.c.report()).status_name == "Active",
                "bypass off not shown at once");
        require(first.p.getState(&component) == kResultOk &&
                    first.c.getState(&controller) == kResultOk,
                "save with a file");
        controller.seek(0, IBStream::kIBSeekSet, nullptr);
        std::string bytes(static_cast<std::size_t>(controller.getSize()), '\0');
        int32 read = 0;
        controller.read(bytes.data(), static_cast<int32>(bytes.size()), &read);
        const auto saved = decode_controller_state(bytes);
        require(saved.name == "room.wav" && saved.identity == identity,
                "controller state does not hold the name");
        // ROBUST-14: IBStream may write fewer bytes than asked and still
        // succeed; the controller writes on until all are taken.
        struct Trickle : MemoryStream {
            tresult PLUGIN_API write(void* buffer, int32 bytes, int32* written) override {
                return MemoryStream::write(buffer, std::min<int32>(bytes, 7), written);
            }
        } trickled;
        require(first.c.getState(&trickled) == kResultOk &&
                    trickled.getSize() == controller.getSize(),
                "the controller's state was not written in short writes");
        // A write that counts every byte but reports an error failed: the
        // save fails, for the processor and the controller alike.
        struct Refusing : MemoryStream {
            tresult PLUGIN_API write(void* buffer, int32 bytes, int32* written) override {
                MemoryStream::write(buffer, bytes, written);
                return kInternalError;
            }
        } refused_controller, refused_component;
        require(first.c.getState(&refused_controller) != kResultOk,
                "the controller's save succeeded through a write that reported an error");
        require(first.p.getState(&refused_component) != kResultOk,
                "the processor's save succeeded through a write that reported an error");
        // Another filter's state, for the mismatch below.
        require(first.c.load_file(other.string()) && first.p.getState(&hall) == kResultOk,
                "second file");
        require(shown(first.c.report()).filter_identity != identity,
                "two filters with one identity");
    }
    {
        // Reopened as hosts do: component state, then the controller's.
        NamedInstance reopened;
        component.seek(0, IBStream::kIBSeekSet, nullptr);
        controller.seek(0, IBStream::kIBSeekSet, nullptr);
        require(reopened.p.setState(&component) == kResultOk, "reopen component");
        require(reopened.c.setComponentState(rewound(component)) == kResultOk &&
                    reopened.c.setState(&controller) == kResultOk,
                "reopen controller");
        auto report = reopened.c.report();
        require(shown(report).filter_name == "room.wav" && shown(report).filter_path.empty(),
                "name not shown after reopening");
        require(reopened.c.diagnostics().find("\nFilter: room.wav") != std::string::npos,
                "diagnostics do not name the file after reopening");
        // Saved again without choosing a file: the name is kept.
        MemoryStream again;
        require(reopened.c.getState(&again) == kResultOk && again.getSize() == controller.getSize(),
                "name lost when saved again");
        // A preset of another filter: the name no longer applies.
        require(reopened.p.setState(rewound(hall)) == kResultOk, "other preset");
        report = reopened.c.report();
        require(shown(report).filter_name == "Saved filter (no name)",
                "a saved name shown for another filter");
    }
    {
        // ROBUST-21: a stream whose last read brings the bytes left and
        // reports the end of the stream (kResultFalse) still gives the name,
        // as transfer() reads the processor's state.
        struct Ending : MemoryStream {
            tresult PLUGIN_API read(void* buffer, int32 bytes, int32* got) override {
                int64 at = 0;
                tell(&at);
                const auto result = MemoryStream::read(buffer, bytes, got);
                return result == kResultOk && at + bytes >= getSize() ? kResultFalse : result;
            }
        } ending;
        controller.seek(0, IBStream::kIBSeekSet, nullptr);
        std::vector<char> copy(static_cast<std::size_t>(controller.getSize()));
        int32 read = 0;
        controller.read(copy.data(), static_cast<int32>(copy.size()), &read);
        ending.write(copy.data(), read, nullptr);
        ending.seek(0, IBStream::kIBSeekSet, nullptr);
        NamedInstance reopened;
        require(reopened.p.setState(rewound(component)) == kResultOk &&
                    reopened.c.setState(&ending) == kResultOk,
                "reopen with a stream that ends on its last read");
        require(shown(reopened.c.report()).filter_name == "room.wav",
                "the name was lost from a stream that ends on its last read");
    }
    // A refused preset (jrp's v0.12.8 REAPER check): the host sends its
    // controller state too, which names a filter that never played. The
    // playing filter keeps its name in the window and in the saved state,
    // whichever order the host sends the two states in.
    const auto slow = folder / "slow.wav";
    write_impulse_wav(slow, 44100, 1, 8);
    MemoryStream slow_component, slow_controller, hall_controller;
    {
        NamedInstance at44(44100);
        require(at44.c.load_file(slow.string()) && at44.p.getState(&slow_component) == kResultOk &&
                    at44.c.getState(&slow_controller) == kResultOk,
                "44.1 kHz preset");
        play_block(at44.p, 1, 1, 64); // PLUG-27: refused only while the host plays audio.
        require(at44.c.load_file(other.string()) == false, "a 48 kHz file loaded at 44.1 kHz");
        // PLUG-84: restored state is refused only for itself, so the
        // component state that is refused has more inputs than the plug-in
        // takes; the controller state still names slow.wav.
        auto refused = read_state(rewound(slow_component));
        refused.configuration->input_channels = 17;
        refused.configuration->input_delays.assign(17, 0);
        slow_component.setSize(0);
        require(write_state(rewound(slow_component), refused), "encode the refused preset");
    }
    {
        NamedInstance hall48;
        require(hall48.c.load_file(other.string()) &&
                    hall48.c.getState(&hall_controller) == kResultOk,
                "hall preset's controller state");
    }
    const auto saved_name = [](Controller& c) {
        MemoryStream out;
        require(c.getState(&out) == kResultOk, "save the controller state");
        out.seek(0, IBStream::kIBSeekSet, nullptr);
        std::string bytes(static_cast<std::size_t>(out.getSize()), '\0');
        int32 read = 0;
        out.read(bytes.data(), static_cast<int32>(bytes.size()), &read);
        return decode_controller_state(bytes).name;
    };
    for (const bool controller_first : {false, true}) {
        NamedInstance playing;
        component.seek(0, IBStream::kIBSeekSet, nullptr);
        controller.seek(0, IBStream::kIBSeekSet, nullptr);
        require(playing.p.setState(&component) == kResultOk &&
                    playing.c.setState(&controller) == kResultOk,
                "restore room.wav");
        require(shown(playing.c.report()).filter_name == "room.wav", "room.wav not restored");
        play_block(playing.p, 1, 1, 512);
        slow_component.seek(0, IBStream::kIBSeekSet, nullptr);
        slow_controller.seek(0, IBStream::kIBSeekSet, nullptr);
        if (controller_first) {
            playing.c.setState(&slow_controller);
            playing.p.setState(&slow_component);
        } else {
            playing.p.setState(&slow_component);
            playing.c.setState(&slow_controller);
        }
        auto report = playing.c.report();
        require(shown(report).filter_identity == identity,
                "the refused preset replaced the playing filter");
        require(shown(report).filter_name == "room.wav",
                "a refused preset renamed the playing filter");
        require(saved_name(playing.c) == "room.wav",
                "a refused preset's name saved for the playing filter");
        // A preset that loads afterwards still takes its own name, in
        // either order.
        hall.seek(0, IBStream::kIBSeekSet, nullptr);
        hall_controller.seek(0, IBStream::kIBSeekSet, nullptr);
        if (controller_first) {
            require(playing.c.setState(&hall_controller) == kResultOk &&
                        playing.p.setState(&hall) == kResultOk,
                    "hall after the refusal");
        } else {
            require(playing.p.setState(&hall) == kResultOk &&
                        playing.c.setState(&hall_controller) == kResultOk,
                    "hall after the refusal");
        }
        require(shown(playing.c.report()).filter_name == "hall.wav" &&
                    saved_name(playing.c) == "hall.wav",
                "a preset after a refusal lost its name");
    }
    // VST3-31 (jrp's first-pass review of 0.18.27 to 0.18.34): a named
    // preset that kept no filter file name (PLUG-53, no 'Cont' chunk) gives
    // the playing filter no name to save. The name a reopened project or a
    // refused preset brought, for another filter, is not saved beside it.
    convolver::HostState echo;
    echo.configuration = convolver::Configuration{48000, 1, 1, 0, {}, {}, {}};
    echo.configuration->paths.push_back({{.5f, .25f, .125f}, {{0, 1}}, {{0, 1}}});
    echo.preset_name = "Echo";
    const auto echo_path = folder / "echo.vstpreset";
    {
        const auto bytes = convolver::presets::vst3_preset(echo);
        std::ofstream out(echo_path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
        require(static_cast<bool>(out), "write the named preset");
    }
    {
        NamedInstance reopened;
        component.seek(0, IBStream::kIBSeekSet, nullptr);
        controller.seek(0, IBStream::kIBSeekSet, nullptr);
        require(reopened.p.setState(&component) == kResultOk &&
                    reopened.c.setState(&controller) == kResultOk &&
                    shown(reopened.c.report()).filter_name == "room.wav",
                "restore room.wav before the named preset");
        require(reopened.c.load_file(echo_path.string()) &&
                    shown(reopened.c.report()).filter_name == "Echo",
                "the named preset did not load");
        require(saved_name(reopened.c).empty(),
                "a reopened project's filter name was saved beside a named preset's filter");
        // A refused preset for 44.1 kHz while it plays: its controller
        // state names slow.wav, which does not play.
        play_block(reopened.p, 1, 1, 512);
        slow_controller.seek(0, IBStream::kIBSeekSet, nullptr);
        slow_component.seek(0, IBStream::kIBSeekSet, nullptr);
        reopened.c.setState(&slow_controller);
        reopened.p.setState(&slow_component);
        require(shown(reopened.c.report()).filter_name == "Echo" && saved_name(reopened.c).empty(),
                "a refused preset's filter name was saved beside a named preset's filter");
    }
    std::filesystem::remove_all(folder);
}
// PLUG-31: a preset made by convolver-preset, loaded as the SDK's
// PresetFile::loadPreset does for a host (the component state, then the
// controller's), names its filter file in the window. An empty `expected`:
// a preset without a name (convolver-vst3-preset's), which must not gain one.
// PLUG-53: convolver-preset names the preset after its file, and that name
// heads the window, with the filter file's in the file details; both are
// saved again with the project.
void preset_filter_name(const std::filesystem::path& preset_path, const std::string& expected) {
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    require(initialize_connected(context, handler, p, c), "preset name instance");
    SpeakerArrangement mono = SpeakerArr::kMono;
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    require(p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk &&
                p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk,
            "preset name activate");
    std::ifstream file(preset_path, std::ios::binary);
    std::vector<char> bytes((std::istreambuf_iterator<char>(file)), {});
    MemoryStream preset(bytes.data(), static_cast<TSize>(bytes.size()));
    require(PresetFile::loadPreset(&preset, processor_id, &p, &c), "SDK preset loading");
    const auto report = shown(c.report());
    const auto& name = report.filter_name;
    const auto& identity = report.filter_identity;
    require(!identity.empty(), "a generated preset loaded no filter");
    const auto heading = convolver::detail::utf8_string(preset_path.stem());
    if (!expected.empty() && name != heading)
        throw std::runtime_error("a generated preset shows '" + name + "', not '" + heading + "'");
    if (!expected.empty()) {
        const auto source = std::ranges::find_if(
            report.reference, [](const auto& line) { return line.first == "Filter source"; });
        require(source != report.reference.end() &&
                    source->second.starts_with(expected + ", from "),
                "a generated preset's filter file is not in the file details");
        require(saved_state(p, "component save after a generated preset").preset_name == heading,
                "the preset's name lost when saved again");
    }
    // Saved again by the host: the name stays with the filter.
    MemoryStream again;
    require(c.getState(&again) == kResultOk, "save after a generated preset");
    std::string saved(static_cast<std::size_t>(again.getSize()), '\0');
    again.seek(0, IBStream::kIBSeekSet, nullptr);
    int32 read = 0;
    again.read(saved.data(), static_cast<int32>(saved.size()), &read);
    const auto kept = decode_controller_state(saved);
    if (expected.empty())
        require(saved.empty(), "a preset without a name saved with one");
    else
        require(kept.name == expected && kept.identity == identity, "name lost when saved again");
    p.setActive(false);
    disconnect_and_terminate(p, c);
    std::cout << "A generated preset shows: " << name << '\n';
}

// PLUG-53 (jrp, 26 November 2026), his three checks: a named preset heads
// the window with its own name, chosen in the window or loaded from the
// host's preset menu, with the filter file's name in the file details, and
// keeps it when the project is saved and reopened; an older or unnamed
// preset still loads, named by its filter as before; a filter file chosen
// after it is named by its own name, and the preset's name is gone, from
// the saved project too.
void preset_name_heading() {
    const auto expect = [](bool ok, const std::string& what) { require(ok, what.c_str()); };
    const auto folder = ::convolver::test::create_temp_folder("convolver-vst3-preset-name");
    const auto wav = folder / "room.wav";
    write_impulse_wav(wav, 48000, 1, 8);
    convolver::HostState echo;
    echo.configuration = convolver::Configuration{48000, 1, 1, 0, {}, {}, {}};
    echo.configuration->paths.push_back({{.5f, .25f}, {{0, 1}}, {{0, 1}}});
    echo.preset_name = "Stereo echo";
    const auto write = [&](const char* name, const convolver::HostState& state,
                           std::string_view filter) {
        const auto path = folder / name;
        const auto bytes = convolver::presets::vst3_preset(
            state, convolver::presets::vst3_filter_name(state, filter));
        std::ofstream out(path, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
        expect(static_cast<bool>(out), "preset name: write a preset");
        return path;
    };
    const auto file_line = [](const convolver::HostReport& r) {
        for (const auto& [label, value] : r.reference)
            if (label == "Filter source")
                return value;
        return std::string();
    };
    const auto from_menu = [&](NamedInstance& i, const std::filesystem::path& path) {
        std::ifstream file(path, std::ios::binary);
        std::vector<char> bytes((std::istreambuf_iterator<char>(file)), {});
        MemoryStream preset(bytes.data(), static_cast<TSize>(bytes.size()));
        expect(PresetFile::loadPreset(&preset, processor_id, &i.p, &i.c),
               "preset name: the host's preset menu");
        return shown(i.c.report());
    };
    const auto named = write("echo.vstpreset", echo, "impulse.wav");

    // Chosen in the window, then the project saved.
    MemoryStream component, controller;
    {
        NamedInstance chosen;
        expect(chosen.c.load_file(named.string()), "preset name: the chosen preset was refused");
        const auto r = shown(chosen.c.report());
        expect(r.filter_name == "Stereo echo" && r.status_name == "Active" &&
                   file_line(r) ==
                       "impulse.wav, from " + named.string() + " (request 1 in the log)",
               "a chosen named preset shows " + r.filter_name + " | " + file_line(r));
        expect(chosen.p.getState(&component) == kResultOk &&
                   chosen.c.getState(&controller) == kResultOk,
               "preset name: save");
    }
    // Reopened as hosts do: the name again, and saved again with it; then
    // a filter file chosen directly is named by its own name, and the
    // preset's name is no longer saved.
    {
        NamedInstance reopened;
        component.seek(0, IBStream::kIBSeekSet, nullptr);
        controller.seek(0, IBStream::kIBSeekSet, nullptr);
        expect(reopened.p.setState(&component) == kResultOk, "preset name: reopen component");
        expect(reopened.c.setComponentState(rewound(component)) == kResultOk &&
                   reopened.c.setState(&controller) == kResultOk,
               "preset name: reopen controller");
        auto r = shown(reopened.c.report());
        expect(r.filter_name == "Stereo echo" &&
                   file_line(r).starts_with("impulse.wav, from the project or preset"),
               "a reopened named preset shows " + r.filter_name + " | " + file_line(r));
        MemoryStream again;
        expect(reopened.p.getState(&again) == kResultOk, "preset name: save again");
        expect(read_state(rewound(again)).preset_name == "Stereo echo",
               "a named preset saved again lost its name");
        expect(reopened.c.load_file(wav.string()), "preset name: the filter file was refused");
        r = shown(reopened.c.report());
        expect(r.filter_name == "room.wav" && file_line(r).starts_with(wav.string()),
               "a filter file after a named preset shows " + r.filter_name + " | " + file_line(r));
        MemoryStream cleared;
        expect(reopened.p.getState(&cleared) == kResultOk, "preset name: save after the file");
        expect(read_state(rewound(cleared)).preset_name.empty(),
               "a filter file chosen after a named preset saved the preset's name");
    }
    // From the host's preset menu (the component state, then the
    // controller's): the same name and file details.
    {
        NamedInstance hosted;
        const auto r = from_menu(hosted, named);
        expect(r.filter_name == "Stereo echo" && file_line(r).starts_with("impulse.wav, from "),
               "a named preset from the host's menu shows " + r.filter_name + " | " + file_line(r));
    }
    // An older preset, without a preset name: named by its filter file, from
    // the host's menu, and by its own file name when chosen in the window,
    // as before; one that names no file at all is a restored filter.
    {
        auto older = echo;
        older.preset_name.clear();
        const auto older_path = write("older.vstpreset", older, "impulse.wav");
        const auto bare_path = write("bare.vstpreset", older, "");
        NamedInstance i;
        auto r = from_menu(i, older_path);
        expect(r.filter_name == "impulse.wav",
               "an older preset from the menu shows " + r.filter_name);
        {
            NamedInstance fresh; // The same filter keeps the name it shows (PLUG-22).
            const auto bare = from_menu(fresh, bare_path);
            expect(bare.filter_name == "Saved filter (no name)",
                   "an unnamed preset shows " + bare.filter_name);
        }
        expect(i.c.load_file(older_path.string()), "preset name: the older preset was refused");
        r = shown(i.c.report());
        expect(r.filter_name == "older.vstpreset",
               "an older preset chosen in the window shows " + r.filter_name);
    }
    std::filesystem::remove_all(folder);
}
// VST3-15: what a host may put between the components
// (IConnectionPoint): a proxy that passes each message on at once and
// returns the receiver's answer, as the SDK's ConnectionProxy does, or one
// that keeps the messages, answers kResultOk itself and delivers them later,
// as a host that runs the two components apart might.
class Proxy final : public IConnectionPoint {
  public:
    Proxy(IConnectionPoint& to, bool defer) : to_(to), defer_(defer) {}
    tresult PLUGIN_API connect(IConnectionPoint*) override {
        return kResultOk;
    }
    tresult PLUGIN_API disconnect(IConnectionPoint*) override {
        return kResultOk;
    }
    tresult PLUGIN_API notify(IMessage* message) override {
        if (!defer_)
            return to_.notify(message);
        kept_.emplace_back(message); // Holds a reference until delivered.
        return kResultOk;
    }
    // Delivers the oldest message kept, if any.
    bool deliver_one() {
        if (kept_.empty())
            return false;
        const auto message = kept_.front();
        kept_.pop_front();
        delivered_.push_back(message);
        to_.notify(message);
        return true;
    }
    // Delivers the messages kept so far, in order. Returns how many.
    std::size_t deliver() {
        std::size_t n = 0;
        while (deliver_one())
            ++n;
        return n;
    }
    // VST3-27: delivers the kept messages but those with this ID, in order.
    std::size_t deliver_except(std::string_view id) {
        std::deque<IPtr<IMessage>> held;
        std::size_t n = 0;
        while (!kept_.empty()) {
            const auto message = kept_.front();
            kept_.pop_front();
            if (message->getMessageID() && id == message->getMessageID()) {
                held.push_back(message);
                continue;
            }
            delivered_.push_back(message);
            to_.notify(message);
            ++n;
        }
        kept_ = std::move(held);
        return n;
    }
    // VST3-27: delivers the messages delivered so far once more, as a host
    // that passes a message twice. Returns how many.
    std::size_t deliver_again() {
        const auto again = std::exchange(delivered_, {});
        for (const auto& message : again)
            to_.notify(message);
        return again.size();
    }
    void forget() {
        delivered_.clear();
    }
    // The host loses the messages kept so far.
    void drop() {
        kept_.clear();
    }
    std::size_t size() const {
        return kept_.size();
    }
    tresult PLUGIN_API queryInterface(const TUID _iid, void** obj) override {
        QUERY_INTERFACE(_iid, obj, FUnknown::iid, IConnectionPoint)
        QUERY_INTERFACE(_iid, obj, IConnectionPoint::iid, IConnectionPoint)
        *obj = nullptr;
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override {
        return 1;
    }
    uint32 PLUGIN_API release() override {
        return 1;
    }

  private:
    IConnectionPoint& to_;
    const bool defer_;
    std::deque<IPtr<IMessage>> kept_, delivered_;
};
// What a host's message loop does later; nothing for forwarding proxies.
void deliver_all(Proxy& a, Proxy& b) {
    while (a.deliver() + b.deliver() > 0) {
    }
}
void disconnect_and_terminate(Processor& p, Controller& c, Proxy& to_controller,
                              Proxy& to_processor) {
    p.disconnect(&to_controller);
    c.disconnect(&to_processor);
    deliver_all(to_controller, to_processor);
    c.terminate();
    p.terminate();
}
auto proxy_check(const std::string& how) {
    return [&how](bool ok, const char* what) {
        if (!ok)
            throw std::runtime_error(what + how);
    };
}
bool initialize_two_processors(HostApplication& context, Handler& handler, Processor& a,
                               Processor& b, Controller& c) {
    return a.initialize(&context) == kResultOk && initialize_pair(context, handler, b, c);
}
// The controller has already disconnected from A and moved to B.
void disconnect_and_terminate(Processor& a, Processor& b, Controller& c, Proxy& a_to_c,
                              Proxy& b_to_c, Proxy& c_to_b) {
    c.disconnect(&c_to_b);
    b.disconnect(&b_to_c);
    a.disconnect(&a_to_c);
    c.terminate();
    b.terminate();
    a.terminate();
}
// The report, a chosen file and a new Latency through each proxy: whether a
// file was accepted, the project marked changed and the host asked to
// restart must not depend on the message arriving during sendMessage().
void messages_through_proxies() {
    const auto folder = ::convolver::test::create_temp_folder("convolver-vst3-proxies");
    const auto good = folder / "room.wav", wrong = folder / "other rate.wav";
    write_impulse_wav(good, 48000, 1, 8);
    write_impulse_wav(wrong, 44100, 1, 8);
    for (const bool defer : {false, true}) {
        const std::string how = defer ? " (deferring proxy)" : " (forwarding proxy)";
        const auto check = proxy_check(how);
        HostApplication context;
        Handler handler;
        Processor p;
        Controller c;
        check(initialize_pair(context, handler, p, c), "proxy initialize");
        Proxy to_controller(c, defer), to_processor(p, defer);
        check(p.connect(&to_controller) == kResultOk && c.connect(&to_processor) == kResultOk,
              "proxy connect");
        // What the host's message loop does later; nothing for a forwarding proxy.
        const auto deliver = [&] { deliver_all(to_controller, to_processor); };
        // The window asks twice a second, so a late answer shows at the next ask.
        const auto report = [&] {
            c.report();
            deliver();
            return c.report();
        };
        deliver();
        check(shown(report()).status_name == "No filter", "proxy report");
        SpeakerArrangement mono = SpeakerArr::kMono;
        handler.restarts.clear();
        check(p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk, "proxy buses");
        activate_audio_buses(p);
        ProcessSetup setup{kRealtime, kSample32, 512, 48000};
        check(p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk,
              "proxy activate");
        check(c.setParamNormalized(gain_id, normalized_gain(-6)) == kResultOk &&
                  handler.restarts.empty(),
              "proxy activation restarted the next edit");
        check(shown(report()).sample_rate == 48000, "proxy report after activation");
        // A new Latency: the host reads it when asked to restart, so it must
        // be asked only once the processor has it.
        std::vector<std::size_t> latency_at_restart;
        handler.on_restart = [&](int32 flags) {
            if (flags & kLatencyChanged)
                latency_at_restart.push_back(p.settings().latency);
        };
        check(c.setParamNormalized(latency_id, normalized_latency(1024)) == kResultOk,
              "proxy Latency");
        deliver();
        check(latency_at_restart == std::vector<std::size_t>{1024},
              "host asked to restart before the processor had the new Latency");
        // VST3-26: the controller gives each choice to the processor itself,
        // so even a proxy that delivers later cannot leave the host reading a
        // Latency that is about to change: each plays when it is read.
        latency_at_restart.clear();
        check(c.setParamNormalized(latency_id, normalized_latency(512)) == kResultOk &&
                  c.setParamNormalized(latency_id, normalized_latency(2048)) == kResultOk &&
                  c.setParamNormalized(latency_id, normalized_latency(512)) == kResultOk,
              "proxy Latency three times");
        check(latency_at_restart == std::vector<std::size_t>{512, 2048, 512} &&
                  p.getLatencySamples() == 512,
              "a Latency the host read was not the one in use");
        handler.on_restart = nullptr;
        // Accepted: the project is marked changed once, when the answer arrives.
        check(c.load_file(good.string()), "proxy file not loaded");
        deliver();
        auto seen = shown(report());
        check(handler.dirty == 1 && seen.filter_name == "room.wav",
              "proxy file not playing, or the project not marked changed");
        // Refused (the host plays audio, PLUG-27): never marked changed, and
        // answered at once through either proxy (VST3-26).
        play_block(p, 1, 1, 64);
        const bool refused_result = c.load_file(wrong.string());
        deliver();
        seen = shown(report());
        check(!refused_result, "a refused file reported as accepted");
        check(handler.dirty == 1, "a refused file marked the project changed");
        check(seen.filter_name == "room.wav" && !seen.filter_note().empty(),
              "refused file not explained in the report");
        p.setActive(false);
        disconnect_and_terminate(p, c, to_controller, to_processor);
    }
    std::filesystem::remove_all(folder);
}
// VST3-27 (jrp's review of 33971caf, 25 November 2026): a pairing message
// that a delaying host delivers after it connected the controller to another
// processor. jrp disconnected the controller from A, connected it to B and
// chose 512; A's queued pairing message then paired it with A again, and the
// next choice, 256, went to A, which saved it, while B kept 512. A key names
// a live processor, but only a reply to the controller's current connection
// names the processor the host connected it to. Each variant: the order the
// host connects A's halves in (the processor first, as the SDK's hosting
// code does; the controller first; the controller first through a proxy
// that drops the request because A is not connected yet); whether the
// controller had paired with A before the host moved it (jrp's; A's answer
// is then delivered again late, as a host that passes a message twice) or
// A's answer was still on its way; and when A's late answer arrives: while
// the controller is connected to nothing, before B's answer, or after it
// (jrp's).
void pairing_follows_connection() {
    enum class Order { processor_first, controller_first, request_dropped };
    enum class Late { unconnected, before_b, after_b };
    for (const auto order :
         {Order::processor_first, Order::controller_first, Order::request_dropped})
        for (const bool paired_with_a : {true, false})
            for (const auto late : {Late::unconnected, Late::before_b, Late::after_b}) {
                const std::string how =
                    std::string(order == Order::processor_first    ? " (processor first"
                                : order == Order::controller_first ? " (controller first"
                                                                   : " (request dropped") +
                    (paired_with_a ? ", paired with A" : ", A's answer late") +
                    (late == Late::unconnected ? ", delivered unconnected)"
                     : late == Late::before_b  ? ", delivered before B's answer)"
                                               : ", delivered after B's answer)");
                const auto check = proxy_check(how);
                HostApplication context;
                Handler handler;
                Processor a, b;
                Controller c;
                check(initialize_two_processors(context, handler, a, b, c),
                      "two processors: initialize");
                Proxy a_to_c(c, true), c_to_a(a, true), b_to_c(c, true), c_to_b(b, true);
                const auto latency_saved = [&](Processor& p) {
                    MemoryStream saved;
                    check(p.getState(&saved) == kResultOk, "two processors: save");
                    const auto settings = read_state(rewound(saved)).settings;
                    check(settings.has_value(), "two processors: saved no settings");
                    return settings->latency;
                };
                const auto choose = [&](std::size_t frames) {
                    check(c.setParamNormalized(latency_id, normalized_latency(frames)) == kResultOk,
                          "two processors: Latency");
                };
                switch (order) {
                case Order::processor_first:
                    check(a.connect(&a_to_c) == kResultOk && c.connect(&c_to_a) == kResultOk,
                          "two processors: connect A");
                    break;
                case Order::controller_first:
                    check(c.connect(&c_to_a) == kResultOk, "two processors: connect A");
                    c_to_a.deliver(); // Reaches A before A is connected.
                    check(a.connect(&a_to_c) == kResultOk, "two processors: connect A");
                    break;
                case Order::request_dropped:
                    check(c.connect(&c_to_a) == kResultOk, "two processors: connect A");
                    c_to_a.drop();
                    check(a.connect(&a_to_c) == kResultOk, "two processors: connect A");
                    break;
                }
                // Everything but A's answer, which the host holds.
                while (c_to_a.deliver() + a_to_c.deliver_except(pair_message) > 0) {
                }
                check(a_to_c.size() >= 1, "A did not answer the controller's request");
                if (paired_with_a) {
                    a_to_c.forget(); // Delivered again later: A's answers alone.
                    a_to_c.deliver();
                    choose(1024);
                    check(latency_saved(a) == 1024, "the controller did not pair with A");
                }
                const auto expected_a =
                    paired_with_a ? std::size_t{1024} : convolver::default_host_latency;
                const auto deliver_late = [&] {
                    const auto delivered =
                        paired_with_a ? a_to_c.deliver_again() : a_to_c.deliver();
                    check(delivered >= 1, "no late pairing message from A");
                };
                check(c.disconnect(&c_to_a) == kResultOk, "two processors: disconnect A");
                if (late == Late::unconnected)
                    deliver_late();
                check(b.connect(&b_to_c) == kResultOk && c.connect(&c_to_b) == kResultOk,
                      "two processors: connect B");
                if (late == Late::before_b)
                    deliver_late();
                deliver_all(c_to_b, b_to_c);
                choose(512);
                check(latency_saved(b) == 512, "the controller did not pair with B");
                if (late == Late::after_b)
                    deliver_late();
                check(c.getParamNormalized(latency_id) == normalized_latency(512),
                      "a late pairing message from A changed the controller's Latency");
                choose(256);
                check(latency_saved(b) == 256,
                      "a choice after a late pairing message from A did not reach B");
                check(latency_saved(a) == expected_a,
                      "a choice after a late pairing message from A changed what A saves");
                disconnect_and_terminate(a, b, c, a_to_c, b_to_c, c_to_b);
            }
    // A pair the host disconnects and connects again, the controller first,
    // through a proxy that drops the request because the processor is not
    // connected yet: the processor's answer to the earlier connection is
    // refused, and its ask brings a request for the new one.
    HostApplication context;
    Handler handler;
    Processor a;
    Controller c;
    require(initialize_pair(context, handler, a, c), "reconnected pair: initialize");
    Proxy a_to_c(c, true), c_to_a(a, true);
    const auto deliver = [&] { deliver_all(c_to_a, a_to_c); };
    const auto latency_saved = [&] {
        MemoryStream saved;
        require(a.getState(&saved) == kResultOk, "reconnected pair: save");
        const auto settings = read_state(rewound(saved)).settings;
        require(settings.has_value(), "reconnected pair: saved no settings");
        return settings->latency;
    };
    require(a.connect(&a_to_c) == kResultOk && c.connect(&c_to_a) == kResultOk,
            "reconnected pair: connect");
    deliver();
    require(c.setParamNormalized(latency_id, normalized_latency(1024)) == kResultOk &&
                latency_saved() == 1024,
            "reconnected pair: the first connection did not pair");
    require(c.disconnect(&c_to_a) == kResultOk && a.disconnect(&a_to_c) == kResultOk,
            "reconnected pair: disconnect");
    require(c.connect(&c_to_a) == kResultOk, "reconnected pair: connect again");
    c_to_a.drop();
    require(a.connect(&a_to_c) == kResultOk, "reconnected pair: connect again");
    deliver();
    require(c.setParamNormalized(latency_id, normalized_latency(512)) == kResultOk &&
                latency_saved() == 512,
            "a pair connected again, with the request dropped, did not pair");
    c.disconnect(&c_to_a);
    a.disconnect(&a_to_c);
    c.terminate();
    a.terminate();
}
// VST3-28 (jrp's review of 777299f3, 25 November 2026): a Latency or Gain
// mode chosen while the controller is connected to processor A but not yet
// paired (A's answer still on its way) belongs to A. jrp chose 256 then, and
// the host moved the controller to B before A's answer arrived: B, which had
// 1024 like A, saved 256 before any choice was made on it. A choice made
// before the controller was first connected, or while it is connected to
// nothing, still reaches the processor it pairs with next.
void pending_choice_follows_connection() {
    using convolver::GainMode;
    enum class Made { on_a, before_any, between };
    for (const auto made : {Made::on_a, Made::before_any, Made::between})
        for (const bool latency : {true, false}) {
            const std::string how =
                std::string(latency ? " (Latency" : " (Gain mode") +
                (made == Made::on_a         ? ", chosen while connected to A)"
                 : made == Made::before_any ? ", chosen before any connection)"
                                            : ", chosen while connected to nothing)");
            const auto check = proxy_check(how);
            HostApplication context;
            Handler handler;
            Processor a, b;
            Controller c;
            check(initialize_two_processors(context, handler, a, b, c),
                  "pending choice: initialize");
            for (auto* p : {&a, &b}) { // Both at 1024, as jrp's were.
                auto& link = static_cast<ProcessorLink&>(*p);
                link.chosen_latency(1024);
                link.chosen_gain_mode(GainMode::set);
            }
            Proxy a_to_c(c, true), c_to_a(a, true), b_to_c(c, true), c_to_b(b, true);
            const auto saved = [&](Processor& p) {
                MemoryStream stream;
                check(p.getState(&stream) == kResultOk, "pending choice: save");
                const auto settings = read_state(rewound(stream)).settings;
                check(settings.has_value(), "pending choice: saved no settings");
                return *settings;
            };
            const auto choose = [&] {
                check(latency
                          ? c.setParamNormalized(latency_id, normalized_latency(256)) == kResultOk
                          : c.setParamNormalized(gain_mode_id,
                                                 normalized_gain_mode(GainMode::estimate)) ==
                                kResultOk,
                      "pending choice: choose");
            };
            const auto chosen = [&](Processor& p) {
                const auto s = saved(p);
                return latency ? s.latency == 256 : s.gain_mode == GainMode::estimate;
            };
            if (made == Made::before_any)
                choose();
            // Connected to A; A's answer is held.
            check(a.connect(&a_to_c) == kResultOk && c.connect(&c_to_a) == kResultOk,
                  "pending choice: connect A");
            c_to_a.deliver();
            if (made == Made::on_a)
                choose();
            check(c.disconnect(&c_to_a) == kResultOk, "pending choice: disconnect A");
            if (made == Made::between)
                choose();
            check(b.connect(&b_to_c) == kResultOk && c.connect(&c_to_b) == kResultOk,
                  "pending choice: connect B");
            deliver_all(c_to_b, b_to_c);
            if (made == Made::on_a) {
                check(!chosen(b), "a choice made while connected to A reached B");
                check(saved(b).latency == 1024 && saved(b).gain_mode == GainMode::set,
                      "B's settings changed");
                const auto shown = c.getParamNormalized(latency ? latency_id : gain_mode_id);
                check(latency ? latency_frames(shown) == 1024 : gain_mode(shown) == GainMode::set,
                      "the controller does not show B's setting");
            } else {
                check(chosen(b), "a choice made before B's connection did not reach B");
            }
            check(!chosen(a), "a choice reached A after the controller left it");
            // A's answer, delivered at last, is refused (VST3-27) and sends
            // nothing anywhere.
            check(a_to_c.deliver() >= 1, "pending choice: A's answer was not held");
            check(!chosen(a) && chosen(b) == (made != Made::on_a),
                  "A's late answer moved a pending choice");
            disconnect_and_terminate(a, b, c, a_to_c, b_to_c, c_to_b);
        }
    // The same processor connected again: the controller cannot tell it from
    // another until it answers, so the choice made on the first connection is
    // dropped too, and the controller shows the processor's own Latency
    // rather than leaving the host to believe the choice was made.
    HostApplication context;
    Handler handler;
    Processor a;
    Controller c;
    require(initialize_pair(context, handler, a, c), "pending choice, reconnected: initialize");
    static_cast<ProcessorLink&>(a).chosen_latency(1024);
    Proxy a_to_c(c, true), c_to_a(a, true);
    require(a.connect(&a_to_c) == kResultOk && c.connect(&c_to_a) == kResultOk,
            "pending choice, reconnected: connect");
    c_to_a.deliver();
    require(c.setParamNormalized(latency_id, normalized_latency(256)) == kResultOk,
            "pending choice, reconnected: choose");
    require(c.disconnect(&c_to_a) == kResultOk && a.disconnect(&a_to_c) == kResultOk,
            "pending choice, reconnected: disconnect");
    a_to_c.drop(); // The host lost the first connection's messages.
    require(a.connect(&a_to_c) == kResultOk && c.connect(&c_to_a) == kResultOk,
            "pending choice, reconnected: connect again");
    deliver_all(c_to_a, a_to_c);
    const auto settings = saved_state(a, "pending choice, reconnected: save").settings;
    require(settings && settings->latency == 1024 &&
                latency_frames(c.getParamNormalized(latency_id)) == 1024,
            "a choice from an earlier connection reached the processor, or the controller "
            "does not show the processor's Latency");
    c.disconnect(&c_to_a);
    a.disconnect(&a_to_c);
    c.terminate();
    a.terminate();
}
// VST3-29 (jrp's review of main since v0.18.16, 25 November 2026): Gain, Mix
// or Bypass the host set while the controller was connected to processor A
// but not yet paired belong to that connection, as a pending Latency does
// (VST3-28). After the host moved the controller to B, which restored its
// own settings before the edit, the controller kept showing the edit
// instead of B's. Set while connected to nothing, before the first
// connection or between two, the host's value stays, as before.
std::unique_ptr<MemoryStream> settings_state(const convolver::HostSettings& settings,
                                             bool bypass = false) {
    convolver::HostState state;
    state.configuration = convolver::Configuration{48000, 1, 1, 0, {}, {}, {}};
    state.configuration->paths.push_back({{.5f}, {{0, 1}}, {{0, 1}}});
    state.settings = settings;
    state.bypass = bypass;
    return state_stream(state, "encode a state");
}
void edits_follow_connection() {
    enum class Made { on_a, before_any, between };
    for (const auto made : {Made::on_a, Made::before_any, Made::between})
        for (const ParamID id : {gain_id, mix_id, bypass_id}) {
            const std::string how =
                std::string(id == gain_id  ? " (Gain"
                            : id == mix_id ? " (Mix"
                                           : " (Bypass") +
                (made == Made::on_a         ? ", set while connected to A)"
                 : made == Made::before_any ? ", set before any connection)"
                                            : ", set while connected to nothing)");
            const auto check = proxy_check(how);
            HostApplication context;
            Handler handler;
            Processor a, b;
            Controller c;
            check(initialize_two_processors(context, handler, a, b, c), "edits: initialize");
            SpeakerArrangement mono = SpeakerArr::kMono;
            check(a.setBusArrangements(&mono, 1, &mono, 1) == kResultOk &&
                      b.setBusArrangements(&mono, 1, &mono, 1) == kResultOk,
                  "edits: buses");
            // B's own settings, restored before the host's edit.
            const ParamValue b_value = id == gain_id ? normalized_gain(-12) : id == mix_id ? .5 : 0;
            const ParamValue host_value = id == gain_id  ? normalized_gain(3)
                                          : id == mix_id ? .25
                                                         : 1;
            check(a.setState(settings_state({.gain_db = -6, .mix = .75}).get()) == kResultOk &&
                      b.setState(settings_state({.gain_db = -12, .mix = .5}).get()) == kResultOk,
                  "edits: restore A and B");
            Proxy a_to_c(c, true), c_to_a(a, true), b_to_c(c, true), c_to_b(b, true);
            const auto edit = [&] {
                check(c.setParamNormalized(id, host_value) == kResultOk, "edits: set");
            };
            if (made == Made::before_any)
                edit();
            // Connected to A; A's answer is held.
            check(a.connect(&a_to_c) == kResultOk && c.connect(&c_to_a) == kResultOk,
                  "edits: connect A");
            c_to_a.deliver();
            if (made == Made::on_a)
                edit();
            check(c.disconnect(&c_to_a) == kResultOk, "edits: disconnect A");
            if (made == Made::between)
                edit();
            check(b.connect(&b_to_c) == kResultOk && c.connect(&c_to_b) == kResultOk,
                  "edits: connect B");
            deliver_all(c_to_b, b_to_c);
            const auto shown = c.getParamNormalized(id);
            const auto expected = made == Made::on_a ? b_value : host_value;
            check(std::abs(shown - expected) < 1e-9,
                  made == Made::on_a
                      ? "an edit made while connected to A is shown after pairing with B"
                      : "an edit made while connected to nothing was replaced by B's value");
            disconnect_and_terminate(a, b, c, a_to_c, b_to_c, c_to_b);
        }
}
// VST3-32 (pre-1.0 review of 0.19.21): a host that delivers the processor's
// pairing answer on another thread than the UI thread. Pairing changes what
// the host's calls on the UI thread use (a Latency chosen while unpaired,
// the values the parameters show), so it finishes at the next call there:
// the choice reaches the processor, and the parameters show the processor's
// Gain, Mix and Bypass, though neither half's generation has moved since
// the controller was restored unpaired. A read asks the host for nothing;
// the next call that may ask tells it the new latency.
void pairing_off_ui_thread() {
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    require(initialize_pair(context, handler, p, c), "off-thread pairing: initialize");
    Proxy to_controller(c, true), to_processor(p, true);
    require(p.connect(&to_controller) == kResultOk && c.connect(&to_processor) == kResultOk,
            "off-thread pairing: connect");
    // Restored unpaired (a project the host restores the controller of
    // first), then a Latency chosen before the halves paired.
    require(c.setComponentState(
                settings_state(convolver::HostSettings{.gain_db = -6, .mix = .5}, true).get()) ==
                    kResultOk &&
                c.setParamNormalized(latency_id, normalized_latency(512)) == kResultOk,
            "off-thread pairing: unpaired restore and choice");
    while (to_processor.deliver() > 0) {
    }
    std::thread answer([&] { to_controller.deliver(); });
    answer.join();
    require(p.settings().latency == convolver::default_host_latency,
            "pairing sent the controller's choices off the UI thread, racing with its calls there");
    handler.restarts.clear();
    const auto shows = [&](ParamID id, ParamValue value) {
        return std::abs(c.getParamNormalized(id) - value) < 1e-9;
    };
    require(shows(gain_id, normalized_gain(0)) && shows(mix_id, 1) && shows(bypass_id, 0),
            "after pairing off the UI thread, the parameters do not show the processor's Gain, "
            "Mix and Bypass");
    require(p.settings().latency == 512,
            "the Latency chosen while unpaired never reached the processor");
    require(handler.restarts.empty(), "a parameter read asked the host to restart");
    c.report();
    require(handler.latency_restarts() == 1 &&
                latency_frames(c.getParamNormalized(latency_id)) == 512,
            "the host was not told the Latency chosen while unpaired");
    p.disconnect(&to_controller);
    c.disconnect(&to_processor);
    c.terminate();
    p.terminate();
}
// VST3-32 (Codex's review of #358): the host sets Gain on the controller
// while unpaired, after the processor's restore, then restores the
// controller and delivers the pairing answer, both on another thread. The
// next call on the UI thread finishes the pairing before it takes the
// restore, so the Gain the host set, newer than the processor's restore,
// is kept rather than replaced by the processor's older value.
void unpaired_edit_survives_off_thread_pairing() {
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    require(initialize_pair(context, handler, p, c), "unpaired edit: initialize");
    const convolver::HostSettings restored{.gain_db = -3, .mix = 1};
    require(p.setState(settings_state(restored).get()) == kResultOk &&
                c.setParamNormalized(gain_id, normalized_gain(-10)) == kResultOk,
            "unpaired edit: the processor's restore, then the host's Gain");
    Proxy to_controller(c, true), to_processor(p, true);
    require(p.connect(&to_controller) == kResultOk && c.connect(&to_processor) == kResultOk,
            "unpaired edit: connect");
    while (to_processor.deliver() > 0) {
    }
    std::thread elsewhere([&] {
        c.setComponentState(settings_state(restored).get());
        to_controller.deliver();
    });
    elsewhere.join();
    require(std::abs(c.getParamNormalized(gain_id) - normalized_gain(-10)) < 1e-9,
            "the Gain the host set while unpaired, after the processor's restore, was replaced "
            "by the processor's older Gain when the pairing finished");
    p.disconnect(&to_controller);
    c.disconnect(&to_processor);
    c.terminate();
    p.terminate();
}
// VST3-32: a controller the host connects to another processor starts
// afresh with it. Moved from A (Latency 0) to B (restored at 256), its
// first read after pairing takes B's values and only records B's latency,
// which the host reads when it activates B: it is not asked to restart for
// a latency it was never told, as if B's were a change from A's. Also when
// B's pairing answer arrives on another thread and the host's next call on
// the UI thread restores the controller with B's state (the independent
// review of #358): that call finishes the pairing first.
void reconnection_starts_afresh() {
    for (const bool deferred : {false, true}) {
        const std::string how = deferred ? " (answer off the UI thread, then a restore)" : "";
        HostApplication context;
        Handler handler;
        Processor a, b;
        Controller c;
        require(initialize_two_processors(context, handler, a, b, c),
                "reconnection: initialize" + how);
        const convolver::HostSettings settings{.gain_db = -3, .mix = 1, .latency = 256};
        require(b.setState(settings_state(settings, false).get()) == kResultOk,
                "reconnection: B's restore" + how);
        require(a.connect(&c) == kResultOk && c.connect(&a) == kResultOk,
                "reconnection: connect A" + how);
        c.report();
        require(latency_frames(c.getParamNormalized(latency_id)) == convolver::default_host_latency,
                "reconnection: the controller does not show A's Latency" + how);
        require(c.disconnect(&a) == kResultOk && a.disconnect(&c) == kResultOk,
                "reconnection: disconnect A" + how);
        handler.restarts.clear();
        Proxy to_controller(c, true), to_processor(b, true);
        if (deferred) {
            require(b.connect(&to_controller) == kResultOk && c.connect(&to_processor) == kResultOk,
                    "reconnection: connect B" + how);
            while (to_processor.deliver() > 0) {
            }
            std::thread answer([&] { to_controller.deliver(); });
            answer.join();
            require(c.setComponentState(settings_state(settings, false).get()) == kResultOk,
                    "reconnection: the controller's restore" + how);
        } else {
            require(b.connect(&c) == kResultOk && c.connect(&b) == kResultOk,
                    "reconnection: connect B" + how);
        }
        c.report();
        require(latency_frames(c.getParamNormalized(latency_id)) == 256 &&
                    std::abs(c.getParamNormalized(gain_id) - normalized_gain(-3)) < 1e-9,
                "after a reconnection the controller does not show the new processor's values" +
                    how);
        require(handler.latency_restarts() == 0,
                "after a reconnection the host was asked to restart for the new processor's "
                "latency" +
                    how);
        if (deferred) {
            c.disconnect(&to_processor);
            b.disconnect(&to_controller);
        } else {
            c.disconnect(&b);
            b.disconnect(&c);
        }
        c.terminate();
        b.terminate();
        a.terminate();
    }
}

// VST3-29: a host may restore the controller on another thread than the UI
// thread (an offline render), while the UI thread edits, reads and reports.
// The two must not race (ThreadSanitizer runs this test in CI), and once
// both are done the UI thread shows the last restore: the state's values
// while unpaired, the processor's when paired.
void component_state_off_ui_thread() {
    for (const bool paired : {false, true}) {
        const std::string how = paired ? " (paired)" : " (unpaired)";
        HostApplication context;
        Handler handler;
        Processor p;
        Controller c;
        require(initialize_pair(context, handler, p, c),
                ("off-thread restore: initialize" + how).c_str());
        SpeakerArrangement mono = SpeakerArr::kMono;
        require(p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk,
                ("off-thread restore: buses" + how).c_str());
        if (paired)
            require(connect_pair(p, c), ("off-thread restore: connect" + how).c_str());
        const convolver::HostSettings first{.gain_db = -3, .mix = .5, .latency = 256};
        const convolver::HostSettings last{
            .gain_db = -9, .mix = .75, .latency = 512, .gain_mode = convolver::GainMode::estimate};
        // The render restores both halves, as a host does, many times.
        const auto restore = [&](const convolver::HostSettings& settings, bool bypass) {
            if (paired)
                p.setState(settings_state(settings, bypass).get());
            c.setComponentState(settings_state(settings, bypass).get());
        };
        std::atomic<bool> done{false};
        std::thread render([&] {
            for (int i = 0; i < 200; ++i)
                restore(i % 2 ? first : last, i % 2 == 0);
            done.store(true);
        });
        for (int i = 0; !done.load() || i < 200; ++i) {
            c.setParamNormalized(gain_id, normalized_gain(i % 2 ? -1 : -2));
            c.getParamNormalized(mix_id);
            c.report();
        }
        render.join();
        // The last restore, on the render thread again; the UI thread then
        // shows it. VST3-31 (jrp's first-pass review of 0.18.27 to
        // 0.18.34): the host's first read after it, with no window open
        // (nothing calls report()), already gives the restored values, and
        // that read asks the host for nothing (restartComponent).
        const auto shows = [&](ParamID id, ParamValue value) {
            return std::abs(c.getParamNormalized(id) - value) < 1e-9;
        };
        const auto shows_last = [&] {
            return shows(gain_id, normalized_gain(-9)) && shows(mix_id, .75) &&
                   latency_frames(c.getParamNormalized(latency_id)) == 512 &&
                   gain_mode(c.getParamNormalized(gain_mode_id)) == convolver::GainMode::estimate &&
                   shows(bypass_id, 1);
        };
        // A different restore first on the UI thread, so the last one
        // changes every value.
        restore(first, false);
        c.report();
        std::thread again([&] { restore(last, true); });
        again.join();
        const auto restarts = handler.restarts.size();
        require(shows_last(),
                ("the host's first read after a restore made on another thread does not give "
                 "its values" +
                 how)
                    .c_str());
        require(handler.restarts.size() == restarts,
                ("the host's read after a restore made on another thread asked it to restart" + how)
                    .c_str());
        // The values and the new Latency that read did not tell, the next
        // call that refreshes only if something changed (getState) tells.
        MemoryStream saved;
        require(c.getState(&saved) == kResultOk, "controller state after a parameter read");
        const auto told = [&](int32 flag) {
            return std::any_of(handler.restarts.begin() + static_cast<std::ptrdiff_t>(restarts),
                               handler.restarts.end(),
                               [flag](int32 flags) { return (flags & flag) != 0; });
        };
        require(!paired || told(kLatencyChanged),
                ("the host was not told the Latency of a restore made on another thread" + how)
                    .c_str());
        require(
            !paired || told(kParamValuesChanged),
            ("the host was not asked to read the values of a restore made on another thread" + how)
                .c_str());
        c.report();
        require(
            shows_last(),
            ("the UI thread does not show the last restore made on another thread" + how).c_str());
        // DIAG-43: a host can restore the same value as a window edit it
        // refuses. A value comparison alone cannot identify the older edit.
        handler.edit_result = kResultFalse;
        const auto refused = [&](ParamID id, ParamValue value, bool elsewhere) {
            restore(first, false);
            handler.on_edit = [&] {
                if (elsewhere)
                    std::thread([&] { restore(last, true); }).join();
                else
                    restore(last, true);
            };
            require(c.edit_from_window(id, value) == kResultFalse, "expected a refused edit");
            require(shows_last(), ("refused edit undid a newer restore" + how).c_str());
            handler.on_edit = {};
        };
        for (const bool elsewhere : {false, true}) {
            refused(bypass_id, 1, elsewhere);
            refused(mix_id, last.mix, elsewhere);
            refused(gain_id, normalized_gain(last.gain_db), elsewhere);
        }
        if (paired) {
            c.disconnect(&p);
            p.disconnect(&c);
        }
        c.terminate();
        p.terminate();
    }
}
// PLUG-58 (jrp's review of 7bd024f, §2.2): the controller keeps only a
// restored state's settings and bypass, so it reads the filter past without
// decoding it, on the UI thread and off it: it shows the settings, leaves
// the stream at the state's end as before, and still refuses a state cut
// short, keeping what it showed. A state whose start is sound but whose
// filter is damaged gives an unpaired controller its settings; the
// processor, which checks the filter, refuses it.
void component_state_header_only() {
    using convolver::GainMode;
    using convolver::HostSettings;
    const auto encoded = [](const HostSettings& settings, bool bypass) {
        convolver::HostState state;
        state.configuration = convolver::Configuration{48000, 1, 1, 0, {}, {}, {}};
        state.configuration->paths.push_back(
            {std::vector<float>(100000, .25f), {{0, 1}}, {{0, 1}}});
        state.settings = settings;
        state.bypass = bypass;
        return convolver::encode_host_state(state);
    };
    const auto bytes = encoded(HostSettings{-9, .75, 512, GainMode::estimate}, true);
    // Half the filter is missing, and the length says so: the start is
    // whole.
    auto damaged = encoded(HostSettings{-3, .5, 256, GainMode::set}, false);
    damaged.resize(damaged.size() / 2);
    // `keep` bytes of `state` under a length word saying `length`, then
    // bytes that are not the state's.
    const auto stream_of = [](const std::vector<std::byte>& state, std::size_t keep,
                              std::size_t length) {
        auto stream = std::make_unique<MemoryStream>();
        std::array<std::byte, 4> word{};
        convolver::detail::write_le32(word, static_cast<std::uint32_t>(length));
        int32 written = 0;
        stream->write(word.data(), 4, &written);
        stream->write(const_cast<std::byte*>(state.data()), static_cast<int32>(keep), &written);
        const char after[] = "after";
        stream->write(const_cast<char*>(after), 5, &written);
        stream->seek(0, IBStream::kIBSeekSet, nullptr);
        return stream;
    };
    {
        HostApplication context;
        Processor p;
        require(p.initialize(&context) == kResultOk, "header-only restore: processor");
        const auto stream = stream_of(damaged, damaged.size(), damaged.size());
        require(p.setState(stream.get()) == kResultFalse,
                "the processor accepted a state whose filter is damaged");
        p.terminate();
    }
    for (const bool elsewhere : {false, true}) {
        const std::string how = elsewhere ? " (off the UI thread)" : " (UI thread)";
        HostApplication context;
        Handler handler;
        Controller c;
        require(c.initialize(&context) == kResultOk && c.setComponentHandler(&handler) == kResultOk,
                ("header-only restore: initialize" + how).c_str());
        const auto restore = [&](IBStream* stream) {
            tresult result = kResultFalse;
            if (elsewhere) {
                std::thread render([&] { result = c.setComponentState(stream); });
                render.join();
                c.report(); // The UI thread takes it.
            } else {
                result = c.setComponentState(stream);
            }
            return result;
        };
        const auto shows = [&](double gain, double mix, std::size_t latency, GainMode mode,
                               bool bypass) {
            return std::abs(c.getParamNormalized(gain_id) - normalized_gain(gain)) < 1e-9 &&
                   std::abs(c.getParamNormalized(mix_id) - mix) < 1e-9 &&
                   latency_frames(c.getParamNormalized(latency_id)) == latency &&
                   gain_mode(c.getParamNormalized(gain_mode_id)) == mode &&
                   c.getParamNormalized(bypass_id) == (bypass ? 1 : 0);
        };
        const auto whole = stream_of(bytes, bytes.size(), bytes.size());
        int64 at = 0;
        require(restore(whole.get()) == kResultOk &&
                    shows(-9, .75, 512, GainMode::estimate, true) &&
                    whole->tell(&at) == kResultOk && at == static_cast<int64>(4 + bytes.size()),
                ("a restored state's settings not shown, or the stream not left at its end" + how)
                    .c_str());
        const auto cut = stream_of(bytes, bytes.size() - 1, bytes.size());
        // Without "after", the cut state is one byte short of its length.
        cut->setSize(static_cast<int64>(4 + bytes.size() - 1));
        require(restore(cut.get()) == kResultFalse && shows(-9, .75, 512, GainMode::estimate, true),
                ("a state cut short was not refused, or changed what shows" + how).c_str());
        const auto broken = stream_of(damaged, damaged.size(), damaged.size());
        require(restore(broken.get()) == kResultOk && shows(-3, .5, 256, GainMode::set, false),
                ("an unpaired controller did not show the settings of a state whose filter is "
                 "damaged" +
                 how)
                    .c_str());
        c.terminate();
    }
}
// VST3-29 (independent review): a restore the host made on another thread
// while the controller waited for its processor's answer is newer than a
// Latency chosen or a Gain set before it. The answer, the next call on the
// UI thread, must not send that choice or keep that edit: the restore
// wins, as it does on the UI thread.
void restore_elsewhere_before_pairing() {
    for (const bool latency : {true, false}) {
        const std::string how = latency ? " (Latency chosen)" : " (Gain set)";
        const auto check = proxy_check(how);
        HostApplication context;
        Handler handler;
        Processor p;
        Controller c;
        check(initialize_pair(context, handler, p, c), "restore elsewhere: initialize");
        SpeakerArrangement mono = SpeakerArr::kMono;
        check(p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk, "restore elsewhere: buses");
        const convolver::HostSettings restored{.gain_db = -6, .mix = 1, .latency = 1024};
        check(p.setState(settings_state(restored).get()) == kResultOk,
              "restore elsewhere: restore the processor");
        Proxy p_to_c(c, true), c_to_p(p, true);
        check(p.connect(&p_to_c) == kResultOk && c.connect(&c_to_p) == kResultOk,
              "restore elsewhere: connect");
        c_to_p.deliver(); // The processor's answer is held.
        check(latency ? c.setParamNormalized(latency_id, normalized_latency(256)) == kResultOk
                      : c.setParamNormalized(gain_id, normalized_gain(3)) == kResultOk,
              "restore elsewhere: edit");
        std::thread render([&] { c.setComponentState(settings_state(restored).get()); });
        render.join();
        deliver_all(p_to_c, c_to_p);
        MemoryStream stream;
        check(p.getState(&stream) == kResultOk, "restore elsewhere: save");
        const auto saved = read_state(rewound(stream)).settings;
        check(saved && saved->latency == 1024,
              "a Latency chosen before a restore on another thread reached the processor");
        check(latency_frames(c.getParamNormalized(latency_id)) == 1024 &&
                  std::abs(c.getParamNormalized(gain_id) - normalized_gain(-6)) < 1e-9,
              "the controller does not show the restore made on another thread");
        c.disconnect(&c_to_p);
        p.disconnect(&p_to_c);
        c.terminate();
        p.terminate();
    }
}
// VST3-18 (jrp's review of 0.18.12, 23 November 2026): a host that delivers
// messages later. After a refused preset the user chose Latency 256 before
// the processor's answer to the restore arrived; both halves had 256, then
// that older answer set the controller back to the 1024 played at the
// refusal, and Gain, Mix and Gain mode to what played then, while the
// processor kept 256. A Latency or Gain mode the processor had not heard
// when it answered, and a Gain or Mix changed since the restore, keep their
// values; the others still follow what plays.
void edits_survive_late_answer() {
    HostApplication context;
    Handler handler;
    Processor p;
    Controller c;
    require(initialize_pair(context, handler, p, c), "late answer: initialize");
    Proxy to_controller(c, true), to_processor(p, true);
    require(p.connect(&to_controller) == kResultOk && c.connect(&to_processor) == kResultOk,
            "late answer: connect");
    const auto deliver = [&] { deliver_all(to_controller, to_processor); };
    SpeakerArrangement mono = SpeakerArr::kMono;
    require(p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk, "late answer: buses");
    activate_audio_buses(p);
    const auto state_at = [](int rate, convolver::HostSettings settings, std::size_t inputs = 1) {
        return tap_state(rate, .5f, settings, inputs);
    };
    // The SDK's order: the processor first, then the controller.
    const auto restore = [&](IBStream& stream) {
        const auto result = p.setState(rewound(stream));
        require(c.setComponentState(rewound(stream)) == kResultOk, "late answer: the controller's");
        return result;
    };
    auto playing = state_at(48000, {.gain_db = -6, .mix = 1, .latency = 1024});
    require(restore(*playing) == kResultOk, "late answer: the first filter");
    deliver();
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    activate_processing(p, setup, "late answer: activate");
    play_block(p, 1, 1, 64);
    deliver();
    // Gain and Mix reach the processor in process(), as hosts pass them.
    const auto host_sends = [&](ParamID id, ParamValue value) {
        ParameterChanges changes;
        add_edit(changes, id, value);
        std::vector<float> in(64), out(64);
        FloatBlock<1> buffers({in.data()}, {out.data()}, 64);
        auto& d = buffers.data;
        d.inputParameterChanges = &changes;
        require(p.process(d) == kResultOk, "late answer: a block with the host's edit");
    };
    const auto shown_latency = [&] { return latency_frames(c.getParamNormalized(latency_id)); };
    const auto apart = [&](const char* what) {
        return std::string("late answer: ") + what + ": the parameter shows Latency " +
               std::to_string(shown_latency()) + " while the processor plays " +
               std::to_string(p.getLatencySamples());
    };
    require(p.getLatencySamples() == 1024 && shown_latency() == 1024, apart("before").c_str());
    const auto edits = handler.edits.size();
    // A preset with 17 inputs from the host's menu: refused, but the
    // controller mirrors it until the processor's answer arrives.
    auto other_rate = state_at(
        48000, {.gain_db = 0, .mix = .25, .latency = 0, .gain_mode = convolver::GainMode::estimate},
        17);
    require(restore(*other_rate) != kResultOk, "late answer: the 17-input preset was accepted");
    // Before that answer, the user chooses Latency 256, Gain -12 dB and No
    // clipping, but leaves Mix.
    require(c.setParamNormalized(latency_id, normalized_latency(256)) == kResultOk &&
                c.setParamNormalized(gain_id, normalized_gain(-12)) == kResultOk &&
                c.setParamNormalized(gain_mode_id,
                                     normalized_gain_mode(convolver::GainMode::no_clipping)) ==
                    kResultOk,
            "late answer: the user's edits");
    host_sends(gain_id, normalized_gain(-12));
    // The processor reads the restore's request, then the edits; both
    // halves have 256. Then its answers arrive, the older first.
    to_processor.deliver();
    require(p.getLatencySamples() == 256 && shown_latency() == 256,
            apart("after the edit reached the processor").c_str());
    to_controller.deliver();
    require(p.getLatencySamples() == 256 && shown_latency() == 256,
            apart("after the older answer").c_str());
    require(c.getParamNormalized(gain_id) == normalized_gain(-12) &&
                std::abs(p.settings().gain_db + 12) < 1e-9,
            "late answer: the older answer set back the user's Gain");
    require(gain_mode(c.getParamNormalized(gain_mode_id)) == convolver::GainMode::no_clipping &&
                p.settings().gain_mode == convolver::GainMode::no_clipping,
            "late answer: the older answer set back the user's Gain mode");
    // Mix was not edited: it shows what plays, not the refused 25%.
    require(c.getParamNormalized(mix_id) == 1,
            "late answer: an unedited Mix does not show what plays");
    // Reading the Status again keeps them together.
    c.report();
    deliver();
    require(p.getLatencySamples() == 256 && shown_latency() == 256,
            apart("after reading the Status again").c_str());
    // A later refused restore follows again: edits count since the restore
    // they come after. Only Mix is edited this time.
    require(restore(*other_rate) != kResultOk, "late answer: refused again");
    require(c.setParamNormalized(mix_id, .5) == kResultOk, "late answer: the user's Mix");
    host_sends(mix_id, .5);
    deliver();
    require(p.getLatencySamples() == 256 && shown_latency() == 256,
            apart("after the second refusal").c_str());
    require(c.getParamNormalized(mix_id) == .5 && p.settings().mix == .5 &&
                gain_mode(c.getParamNormalized(gain_mode_id)) == convolver::GainMode::no_clipping,
            "late answer: after the second refusal, Mix or Gain mode not as edited or played");
    // jrp's review of PR #278: refused once more, the processor first, and
    // the processor answers at once (-12 dB, 50%) but the answer is late.
    // Host automation then sets Gain and Mix to the very values the refused
    // preset shows (0 dB, 25%), on both halves; they agree until the late
    // answer arrives, and must agree after it.
    require(restore(*other_rate) != kResultOk, "late answer: refused a third time");
    to_processor.deliver();
    require(c.setParamNormalized(gain_id, normalized_gain(0)) == kResultOk &&
                c.setParamNormalized(mix_id, .25) == kResultOk,
            "late answer: the host's automation");
    host_sends(gain_id, normalized_gain(0));
    host_sends(mix_id, .25);
    to_controller.deliver();
    c.report();
    deliver();
    require(c.getParamNormalized(gain_id) == normalized_gain(0) &&
                std::abs(p.settings().gain_db) < 1e-9,
            ("late answer: after automation to the shown Gain, the parameter shows " +
             std::to_string(c.getParamNormalized(gain_id)) + " while the processor plays " +
             std::to_string(p.settings().gain_db) + " dB")
                .c_str());
    require(c.getParamNormalized(mix_id) == .25 && p.settings().mix == .25,
            ("late answer: after automation to the shown Mix, the parameter shows " +
             std::to_string(c.getParamNormalized(mix_id)) + " while the processor plays " +
             std::to_string(p.settings().mix))
                .c_str());
    require(handler.edits.size() == edits, "late answer: following what plays is an edit");
    p.setActive(false);
    disconnect_and_terminate(p, c, to_controller, to_processor);
}
std::unique_ptr<MemoryStream> latency_state(int rate, float tap, std::size_t latency,
                                            std::size_t inputs = 1) {
    return tap_state(rate, tap, convolver::HostSettings{.latency = latency}, inputs);
}
// VST3-18 (its independent review): a host that gives the controller the
// state first, with the user's Latency and Gain mode chosen between the two
// calls, which the processor hears before it installs the state, which
// replaces them: the answer, which says it had heard them, is followed. A
// Latency set before the processor was connected, whose message was lost,
// does not keep it from following a refused preset later (the review).
// Either way the parameters show what plays.
void edits_before_controller_first_restore() {
    for (const bool defer : {false, true}) {
        const std::string how = defer ? " (deferring proxy)" : " (forwarding proxy)";
        const auto check = [&](bool v, const std::string& what) {
            if (!v)
                throw std::runtime_error("controller first: " + what + how);
        };
        HostApplication context;
        Handler handler;
        Processor p;
        Controller c;
        check(initialize_pair(context, handler, p, c), "initialize");
        // A host that sets Latency before connecting the halves: the
        // message reaches nobody.
        c.setParamNormalized(latency_id, normalized_latency(2048));
        Proxy to_controller(c, defer), to_processor(p, defer);
        check(p.connect(&to_controller) == kResultOk && c.connect(&to_processor) == kResultOk,
              "connect");
        const auto deliver = [&] { deliver_all(to_controller, to_processor); };
        SpeakerArrangement mono = SpeakerArr::kMono;
        check(p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk, "buses");
        activate_audio_buses(p);

        const auto controller_first = [&](IBStream& stream, const std::function<void()>& between) {
            check(c.setComponentState(rewound(stream)) == kResultOk, "the controller's restore");
            between();
            return p.setState(rewound(stream));
        };
        auto first = latency_state(48000, .5f, 1024);
        check(controller_first(*first, [] {}) == kResultOk, "the first filter");
        deliver();
        ProcessSetup setup{kRealtime, kSample32, 512, 48000};
        check(p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk, "activate");
        play_block(p, 1, 1, 64);
        deliver();
        // A preset with 17 inputs, the processor first: refused (PLUG-84:
        // restored state is refused only for itself), and the lost Latency
        // must not keep the refused preset's 0 on show.
        auto too_wide = latency_state(48000, .5f, 0, 17);
        check(p.setState(too_wide.get()) != kResultOk, "the 17-input preset was accepted");
        check(c.setComponentState(rewound(*too_wide)) == kResultOk, "the controller's 17-input");
        deliver();
        check(latency_frames(c.getParamNormalized(latency_id)) == 1024 &&
                  p.getLatencySamples() == 1024,
              "after a lost Latency message, a refused preset shows Latency " +
                  std::to_string(latency_frames(c.getParamNormalized(latency_id))) +
                  " while the processor plays " + std::to_string(p.getLatencySamples()));
        auto next = latency_state(48000, .5f, 512);
        check(controller_first(*next,
                               [&] {
                                   c.setParamNormalized(latency_id, normalized_latency(256));
                                   c.setParamNormalized(
                                       gain_mode_id,
                                       normalized_gain_mode(convolver::GainMode::no_clipping));
                                   to_processor.deliver(); // Before the processor's restore.
                               }) == kResultOk,
              "the second filter");
        deliver();
        c.report();
        deliver();
        const auto shown = latency_frames(c.getParamNormalized(latency_id));
        check(shown == p.getLatencySamples() && shown == 512,
              "the parameter shows Latency " + std::to_string(shown) +
                  " while the processor plays " + std::to_string(p.getLatencySamples()));
        check(gain_mode(c.getParamNormalized(gain_mode_id)) == p.settings().gain_mode,
              "the Gain mode shown is not the one that plays");
        p.setActive(false);
        disconnect_and_terminate(p, c, to_controller, to_processor);
    }
}
tresult restore_pair(Processor& p, Controller& c, IBStream& stream, bool controller_first,
                     const auto& check) {
    const auto rewind = [&] {
        check(stream.seek(0, IBStream::kIBSeekSet, nullptr) == kResultOk, "rewind state");
        return &stream;
    };
    if (controller_first) {
        check(c.setComponentState(rewind()) == kResultOk, "the controller's restore");
        return p.setState(rewind());
    }
    const auto result = p.setState(rewind());
    check(c.setComponentState(rewind()) == kResultOk, "the controller's restore");
    return result;
}
// VST3-19 (jrp's review of 0.18.14, 24 November 2026): the user chose
// Latency 256 and Clip-safe, then the host restored a preset with 512 and
// Set, which the processor accepted. A host that delivered the choices
// only after the restore had the processor play and save 256 while the
// window showed 512. A restore the processor accepts wins over a choice
// sent before it, in either order of restore, so what plays, what is shown
// and what is saved agree.
void accepted_restore_beats_queued_edit() {
    for (const bool defer : {false, true})
        for (const bool controller_first : {false, true}) {
            const std::string how =
                std::string(defer ? " (deferring proxy" : " (forwarding proxy") +
                (controller_first ? ", controller first)" : ")");
            const auto check = [&](bool v, const std::string& what) {
                if (!v)
                    throw std::runtime_error("accepted restore: " + what + how);
            };
            HostApplication context;
            Handler handler;
            Processor p;
            Controller c;
            check(initialize_pair(context, handler, p, c), "initialize");
            Proxy to_controller(c, defer), to_processor(p, defer);
            check(p.connect(&to_controller) == kResultOk && c.connect(&to_processor) == kResultOk,
                  "connect");
            const auto deliver = [&] { deliver_all(to_controller, to_processor); };
            SpeakerArrangement mono = SpeakerArr::kMono;
            check(p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk, "buses");
            activate_audio_buses(p);

            const auto restore = [&](IBStream& stream) {
                return restore_pair(p, c, stream, controller_first, check);
            };
            auto first = latency_state(48000, .5f, 1024);
            check(restore(*first) == kResultOk, "the first filter");
            deliver();
            ProcessSetup setup{kRealtime, kSample32, 512, 48000};
            check(p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk,
                  "activate");
            play_block(p, 1, 1, 64);
            deliver();
            // The user's choices, then the preset; a deferring host delivers
            // the choices only after the restore.
            c.setParamNormalized(latency_id, normalized_latency(256));
            c.setParamNormalized(gain_mode_id,
                                 normalized_gain_mode(convolver::GainMode::no_clipping));
            std::vector<std::size_t> latency_at_restart;
            handler.on_restart = record_latency(p, latency_at_restart);
            auto preset = latency_state(48000, .5f, 512);
            check(restore(*preset) == kResultOk, "the preset was refused");
            deliver();
            c.report();
            deliver();
            const auto shown = latency_frames(c.getParamNormalized(latency_id));
            MemoryStream saved_stream;
            check(p.getState(&saved_stream) == kResultOk, "getState");
            saved_stream.seek(0, IBStream::kIBSeekSet, nullptr);
            const auto saved =
                read_state(&saved_stream).settings.value_or(convolver::HostSettings{});
            check(shown == 512 && p.getLatencySamples() == 512 && saved.latency == 512,
                  "shown " + std::to_string(shown) + ", playing " +
                      std::to_string(p.getLatencySamples()) + ", saved " +
                      std::to_string(saved.latency));
            const auto shown_mode = gain_mode(c.getParamNormalized(gain_mode_id));
            check(shown_mode == convolver::GainMode::set &&
                      p.settings().gain_mode == convolver::GainMode::set &&
                      saved.gain_mode == convolver::GainMode::set,
                  "the Gain mode shown, played or saved is not the preset's");
            // The host read the latency that plays when last asked.
            check(latency_at_restart.empty() || latency_at_restart.back() == 512,
                  "the host last read Latency " +
                      std::to_string(latency_at_restart.empty() ? 0 : latency_at_restart.back()));
            // The same preset again (Audacity hands its state back at every
            // playback start): nothing to read again in the SDK's order with
            // a direct connection (the independent review).
            latency_at_restart.clear();
            check(restore(*preset) == kResultOk, "the preset again");
            deliver();
            c.report();
            deliver();
            check(defer || controller_first || latency_at_restart.empty(),
                  "the same preset again asked the host to read the latency " +
                      std::to_string(latency_at_restart.size()) + " times");
            // Another preset with no choice before it: in every order the
            // host last reads the latency that plays.
            latency_at_restart.clear();
            auto longer = latency_state(48000, .5f, 1024);
            check(restore(*longer) == kResultOk, "the 1024 preset");
            deliver();
            c.report();
            deliver();
            check(!latency_at_restart.empty() && latency_at_restart.back() == 1024 &&
                      p.getLatencySamples() == 1024 &&
                      latency_frames(c.getParamNormalized(latency_id)) == 1024,
                  "after a 1024 preset the host last read Latency " +
                      std::to_string(latency_at_restart.empty() ? 0 : latency_at_restart.back()) +
                      " while " + std::to_string(p.getLatencySamples()) + " plays");
            handler.on_restart = nullptr;
            p.setActive(false);
            disconnect_and_terminate(p, c, to_controller, to_processor);
        }
}
// VST3-19 (jrp's review of PR #279, 24 November 2026): two sequences in
// which the processor took an earlier restore for the one the controller's
// report request names.
// 1. A deferring host restores preset 1, the user chooses Latency 256, and
//    the host restores preset 2 (512). The request for preset 1 arrives
//    first and must not make the processor forget that it accepted preset
//    2, or the late 256 plays and is saved while 512 is shown.
// 2. A host restores the controller first, so the request for preset A
//    arrives before the processor accepts A, which leaves nothing to
//    compare later. The user then chooses Latency 256 and a filter file,
//    and the host restores A again. Before PLUG-84 the processor refused
//    it (A is for 44.1 kHz, the host now plays 48 kHz), and the refused
//    preset must not bring back A's 512 (VST3-18; sequence 5 keeps that
//    check). PLUG-84 keeps A, so A's 512 is what plays, shows and is saved.
// 3. A deferring host restores preset P (512), the user chooses 256, and
//    the host restores P again: the first request must not use up the
//    second's comparison (the independent review).
// 4. A deferring host restores P twice, then the user chooses 256 and the
//    host restores P a third time.
// 5. A deferring host: the user chooses 256, the host restores P (512),
//    then a preset with 17 inputs, which the processor refuses. The refusal
//    leaves P playing, so P's 512 wins over the earlier choice (jrp's
//    review of PR #279 at 13a6e1a: everything ended at 256).
// Each checks the action that should win: the filter the processor saves,
// as well as the Latency shown, played and saved.
void accepted_restore_follows_its_own_request() {
    const auto folder = ::convolver::test::create_temp_folder("convolver-vst3-own-request");
    const auto room = folder / "room.wav";
    write_impulse_wav(room, 48000, 1, 8);
    for (const bool controller_first : {false, true})
        for (const int sequence : {1, 2, 3, 4, 5}) {
            if (sequence == 2 && !controller_first)
                continue;
            const bool defer = sequence != 2;
            const std::string how = std::string(" (sequence ") + std::to_string(sequence) +
                                    (controller_first ? ", controller first)" : ")");
            const auto check = [&](bool v, const std::string& what) {
                if (!v)
                    throw std::runtime_error("own request: " + what + how);
            };
            HostApplication context;
            Handler handler;
            Processor p;
            Controller c;
            check(initialize_pair(context, handler, p, c), "initialize");
            Proxy to_controller(c, defer), to_processor(p, defer);
            check(p.connect(&to_controller) == kResultOk && c.connect(&to_processor) == kResultOk,
                  "connect");
            const auto deliver = [&] { deliver_all(to_controller, to_processor); };
            SpeakerArrangement mono = SpeakerArr::kMono;
            check(p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk, "buses");
            activate_audio_buses(p);

            const auto restore = [&](IBStream& stream) {
                return restore_pair(p, c, stream, controller_first, check);
            };
            const auto activate_first_filter = [&] {
                auto first = sequence == 2 ? latency_state(44100, .5f, 512)
                                           : latency_state(48000, .5f, 1024);
                check(restore(*first) == kResultOk,
                      sequence == 2 ? "preset A was refused before the host played"
                                    : "the first filter");
                deliver();
                ProcessSetup setup{kRealtime, kSample32, 512, 48000};
                check(p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk,
                      "activate");
                play_block(p, 1, 1, 64);
                deliver();
                return first;
            };
            if (sequence == 1) {
                auto first = activate_first_filter();
                auto one = latency_state(48000, .25f, 1024), two = latency_state(48000, .75f, 512);
                check(restore(*one) == kResultOk, "preset 1");
                c.setParamNormalized(latency_id, normalized_latency(256));
                check(restore(*two) == kResultOk, "preset 2");
            } else if (sequence == 3 || sequence == 4) {
                auto first = activate_first_filter();
                auto preset = latency_state(48000, .75f, 512);
                check(restore(*preset) == kResultOk, "preset P");
                if (sequence == 4) {
                    check(restore(*preset) == kResultOk, "preset P again");
                    deliver();
                }
                c.setParamNormalized(latency_id, normalized_latency(256));
                check(restore(*preset) == kResultOk, "preset P once more");
            } else if (sequence == 5) {
                auto first = activate_first_filter();
                c.setParamNormalized(latency_id, normalized_latency(256));
                auto preset = latency_state(48000, .75f, 512),
                     other = latency_state(48000, .25f, 0, 17);
                check(restore(*preset) == kResultOk, "preset P");
                check(restore(*other) != kResultOk, "the 17-input preset was accepted");
            } else {
                auto a = activate_first_filter();
                c.setParamNormalized(latency_id, normalized_latency(256));
                check(c.load_file(room.string()) && p.getLatencySamples() == 256,
                      "the chosen file");
                check(restore(*a) == kResultOk, "preset A was refused at 48 kHz");
            }
            deliver();
            c.report();
            deliver();
            const auto shown = latency_frames(c.getParamNormalized(latency_id));
            MemoryStream saved_stream;
            check(p.getState(&saved_stream) == kResultOk, "getState");
            const auto saved_state = read_state(rewound(saved_stream));
            const auto saved = saved_state.settings.value_or(convolver::HostSettings{});
            constexpr std::size_t expected = 512;
            check(shown == expected && p.getLatencySamples() == expected &&
                      saved.latency == expected,
                  "shown " + std::to_string(shown) + ", playing " +
                      std::to_string(p.getLatencySamples()) + ", saved " +
                      std::to_string(saved.latency) + ", expected " + std::to_string(expected));
            // The filter of the action that should win is the one saved.
            const float expected_tap = sequence == 2 ? .5f : .75f;
            const auto& config = saved_state.configuration;
            check(config && config->paths.size() == 1 &&
                      config->paths.front().impulse == std::vector<float>{expected_tap},
                  "the saved filter is not the preset that should win");
            p.setActive(false);
            disconnect_and_terminate(p, c, to_controller, to_processor);
        }
    std::filesystem::remove_all(folder);
}
// PLUG-13 (jrp's review of 276c7dc): a filter that fills the saved state at
// default settings loaded and saved, and after Gain changed to -6 dB
// getState() failed. Load, change a setting, save and restore, at the limit.
void settings_at_state_limit() {
    // One mono path takes 17 words besides its samples, and room is kept
    // free for the settings.
    constexpr std::size_t at_limit =
        (convolver::max_host_state_bytes - convolver::host_settings_room_bytes) / 4 - 17;
    const auto state = [](std::size_t samples) {
        convolver::Configuration c{48000, 1, 1, 0, {}, {}, {}};
        c.paths.push_back({std::vector<float>(samples, 0.f), {{0, 1}}, {{0, 1}}});
        c.paths[0].impulse[0] = 1;
        return state_stream(convolver::HostState{std::move(c)}, "encode a filter near the limit");
    };
    HostApplication context;
    Processor p;
    require(p.initialize(&context) == kResultOk, "limit initialize");
    SpeakerArrangement mono = SpeakerArr::kMono;
    require(p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk, "limit buses");
    require(p.setState(state(at_limit + 1).get()) == kResultFalse,
            "a filter with no room for the settings was accepted");
    require(p.setState(state(at_limit).get()) == kResultOk, "the filter at the limit was refused");
    // The host changes Gain to -6 dB, as in the review.
    ParameterChanges gain;
    add_edit(gain, gain_id, normalized_gain(-6));
    require(flush_changes(p, &gain) == kResultOk && p.settings().gain_db != 0, "limit gain");
    MemoryStream saved;
    require(p.getState(&saved) == kResultOk, "the filter at the limit did not save with Gain");
    saved.seek(0, IBStream::kIBSeekSet, nullptr);
    Processor reopened;
    require(reopened.initialize(&context) == kResultOk &&
                reopened.setBusArrangements(&mono, 1, &mono, 1) == kResultOk,
            "limit reopen");
    require(reopened.setState(&saved) == kResultOk &&
                std::abs(reopened.settings().gain_db - p.settings().gain_db) < 1e-9,
            "the saved filter and Gain were not restored");
    reopened.terminate();
    p.terminate();
}
void controller_conversions() {
    HostApplication context;
    Controller c;
    require(c.initialize(&context) == kResultOk, "controller initialize");
    for (ParamValue v : {0.0, 1.0}) {
        String128 text{};
        require(c.getParamStringByValue(bypass_id, v, text) == kResultOk, "bypass text");
        ParamValue back = -1;
        require(c.getParamValueByString(bypass_id, text, back) == kResultOk && back == v,
                "bypass text does not convert back");
    }
    String128 upper{'O', 'N', 0}, number{'0', 0}, other{'m', 'a', 'y', 'b', 'e', 0};
    ParamValue value = -1;
    require(c.getParamValueByString(bypass_id, upper, value) == kResultOk && value == 1,
            "ON not accepted");
    require(c.getParamValueByString(bypass_id, number, value) == kResultOk && value == 0,
            "0 not accepted");
    String128 one{'1', 0}, fraction{'0', '.', '5', 0};
    require(c.getParamValueByString(bypass_id, one, value) == kResultOk && value == 1,
            "1 not accepted");
    // The SDK's own conversion reads any text as 0 on macOS.
    require(c.getParamValueByString(bypass_id, fraction, value) != kResultOk,
            "a fraction accepted");
    require(c.getParamValueByString(bypass_id, other, value) != kResultOk,
            "unrelated text accepted");
    require(c.getParamValueByString(bypass_id, nullptr, value) == kInvalidArgument,
            "no text accepted");
    MemoryStream state;
    require(c.getState(&state) == kResultOk, "controller getState");
    int64 size = -1;
    state.tell(&size);
    require(size == 0, "controller wrote state");
    require(c.setState(rewound(state)) == kResultOk, "controller setState");
    c.terminate();
}
// VST3-35: text reaches the host as UTF-16, whole characters only. A
// String128 holds 127 units and its terminator; a character outside the
// Basic Multilingual Plane takes two units and is kept or dropped whole.
void string128_text() {
    const auto units = [](const std::string& text) {
        String128 out;
        std::fill(std::begin(out), std::end(out), TChar{0x7777}); // Not a terminator.
        to_string128(text, out);
        std::u16string result;
        for (std::size_t i = 0; i < std::size(out) && out[i]; ++i)
            result += static_cast<char16_t>(out[i]);
        return result;
    };
    require(units("Plays.") == u"Plays.", "ASCII text changed");
    // The byte-for-byte widening this replaced gave "Ã©" for "é".
    require(units("Caf\xC3\xA9 \xCE\xA9") == u"Caf\u00E9 \u03A9", "accented letters changed");
    const std::string note = "\xF0\x9F\x8E\xB5"; // U+1F3B5, four bytes, two units.
    require(units(note) == u"\U0001F3B5", "a character beyond the BMP changed");
    const std::string ascii(127, 'a');
    require(units(ascii) == std::u16string(127, u'a'), "127 units not kept whole");
    require(units(ascii + "b") == std::u16string(127, u'a'), "128 units not cut to 127");
    // The pair fits exactly, in units 126 and 127.
    require(units(std::string(125, 'a') + note) == std::u16string(125, u'a') + u"\U0001F3B5",
            "a pair ending at unit 127 was not kept");
    // One unit short: the whole pair goes, never half of it.
    require(units(std::string(126, 'a') + note) == std::u16string(126, u'a'),
            "a pair that does not fit was split");
    const std::string two_bytes = "\xC3\xA9"; // One unit.
    require(units(std::string(126, 'a') + two_bytes + "z") == std::u16string(126, u'a') + u"\u00E9",
            "a two-byte character at unit 127 was not kept");
    // Bytes that are not UTF-8 show as U+FFFD instead of losing the text.
    require(units(std::string("a\xFF") + "b\xC3") == u"a\uFFFDb\uFFFD", "bytes that are not UTF-8");
    require(units("").empty(), "empty text");
    // And back, for the text a host gives: the SDK's conversion is exact.
    const auto echo = std::string("\xC3\x89") + "cho \xCE\xA9 " + note;
    String128 out{};
    to_string128(echo, out);
    require(Steinberg::Vst::StringConvert::convert(out) == echo,
            "UTF-16 text does not convert back");
    // Convolver's own way back, for a parameter's value text in the Linux
    // window: the same, with half a pair on its own shown as U+FFFD.
    require(from_string128(out) == echo, "UTF-16 text does not come back as UTF-8");
    String128 halves{u'a', static_cast<TChar>(0xD83C), u'b', static_cast<TChar>(0xDFB5), 0};
    require(from_string128(halves) == "a\xEF\xBF\xBD"
                                      "b\xEF\xBF\xBD",
            "half a surrogate pair");
    String128 full;
    std::fill(std::begin(full), std::end(full), TChar{u'a'}); // No terminator.
    require(from_string128(full) == std::string(128, 'a'), "text without a terminator");
    // The host's state type counts as a project's only when it is exactly
    // "Project" (project_state() in processor.cpp).
    const std::string_view project = StateType::kProject;
    for (const auto& [type, expected] :
         {std::pair{u"Project", true}, std::pair{u"Projects", false}, std::pair{u"Projec", false},
          std::pair{u"project", false}, std::pair{u"", false}}) {
        String128 text{};
        std::copy(type, type + std::char_traits<char16_t>::length(type), text);
        require(is_token(text, project) == expected, "state type compared wrongly");
    }
}
// The identity filter, or the preset given on the command line, through
// 32-bit and 64-bit processing and a state round trip.
void processing(const std::filesystem::path& preset_path) {
    HostApplication context;
    Processor p;
    require(p.initialize(&context) == kResultOk, "initialize");
    SpeakerArrangement mono = SpeakerArr::kMono, stereo = SpeakerArr::kStereo;
    require(p.setBusArrangements(&mono, 1, &stereo, 1) == kResultOk, "mono to stereo buses");
    require(p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk, "mono buses");
    if (!preset_path.empty()) {
        std::ifstream file(preset_path, std::ios::binary);
        std::vector<char> bytes((std::istreambuf_iterator<char>(file)), {});
        MemoryStream preset(bytes.data(), static_cast<TSize>(bytes.size()));
        require(PresetFile::loadPreset(&preset, processor_id, &p), "SDK preset loading");
    }
    activate_audio_buses(p);
    auto expected = [&](int sample) {
        return preset_path.empty() ? (sample == L ? 1. : 0.)
                                   : (sample == L       ? .5
                                      : sample == L + 1 ? .25
                                                        : 0.);
    };
    ProcessSetup setup{kRealtime, kSample32, 73, 48000};
    activate_processing(p, setup, "activate");
    require(p.setProcessing(true) == kResultOk && p.getLatencySamples() == latency_samples,
            "start latency");
    std::array<float, 73> samples{};
    float* channels[] = {samples.data()};
    AudioBusBuffers input{}, output{};
    input.numChannels = output.numChannels = 1;
    input.channelBuffers32 = output.channelBuffers32 = channels;
    auto d = process_data(input, output);
    for (int k = 0; k < 8; ++k) {
        samples.fill(0);
        if (k == 0)
            samples[0] = 1;
        d.numSamples = 73;
        require(p.process(d) == kResultOk, "process");
        for (std::size_t i = 0; i < 73; ++i)
            require(std::abs(samples[i] - expected(k * 73 + static_cast<int>(i))) < 1e-5,
                    "adapter identity latency");
    }
    MemoryStream state;
    require(p.getState(&state) == kResultOk, "save state");
    require(p.setState(rewound(state)) == kResultOk, "restore while active");
    ProcessData flush{};
    require(p.process(flush) == kResultOk, "parameter-only flush");
    require(p.setProcessing(false) == kResultOk && p.setActive(false) == kResultOk, "stop");
    setup.symbolicSampleSize = kSample64;
    activate_processing(p, setup, "64-bit setup");
    require(p.canProcessSampleSize(kSample64) == kResultOk, "64-bit negotiation");
    p.setProcessing(true);
    std::array<double, 73> doubles{};
    double* ptr[] = {doubles.data()};
    input.channelBuffers64 = output.channelBuffers64 = ptr;
    d.symbolicSampleSize = kSample64;
    for (int k = 0; k < 8; ++k) {
        doubles.fill(0);
        if (k == 0)
            doubles[0] = 1;
        require(p.process(d) == kResultOk, "double process");
        for (std::size_t i = 0; i < 73; ++i)
            require(std::abs(doubles[i] - expected(k * 73 + static_cast<int>(i))) < 1e-5,
                    "double identity");
    }
    stop_and_terminate(p);
}
// VST3-41: a host's plug-in instance, built before the adapter's own static
// objects exist and released after static destruction (an exit handler that
// closes its plug-ins late): closing it then still finds the table of
// processors (Bridges) whole. A host cannot open one that late: the SDK's own
// text converter, which the controller's parameters use, is gone by then.
struct LateHost {
    struct Pair {
        HostApplication context;
        Handler handler;
        Processor processor;
        Controller controller;
        Pair() {
            require(initialize_connected(context, handler, processor, controller), "connect");
            require(controller.report().has_value(), "the controller reads its processor");
        }
    };
    std::unique_ptr<Pair> pair;
    LateHost() = default;
    LateHost(const LateHost&) = delete;
    LateHost& operator=(const LateHost&) = delete;
    ~LateHost() {
        if (!pair)
            return;
        try {
            require(pair->processor.disconnect(&pair->controller) == kResultOk &&
                        pair->controller.disconnect(&pair->processor) == kResultOk,
                    "disconnect");
            require(pair->controller.terminate() == kResultOk &&
                        pair->processor.terminate() == kResultOk,
                    "terminate");
            pair.reset();
        } catch (const std::exception& e) {
            std::cerr << "after static destruction: " << e.what() << '\n';
            std::_Exit(1);
        }
    }
};
LateHost late_host; // NOLINT(cert-err58-cpp): built before main, on purpose.
void released_after_exit() {
    late_host.pair = std::make_unique<LateHost::Pair>();
}
int run(const std::filesystem::path& preset_path, const std::optional<std::string>& preset_name,
        const std::vector<std::string>& names) {
    std::vector<convolver::test::Case> list{
        {"streamed_state", streamed_state},
        {"edge_cases", edge_cases},
        {"fractional_rates", fractional_rates},
        {"controller_conversions", controller_conversions},
        {"string128_text", string128_text},
        {"settings_parameters", settings_parameters},
        {"gain_modes", gain_modes},
        {"gain_reduction_meter", gain_reduction_meter},
        {"silent_follows_mix", silent_follows_mix},
        {"silent_mix_set_before_pairing", silent_mix_set_before_pairing},
        {"estimate_waits", estimate_waits},
        {"log_written_on_return", log_written_on_return},
        {"skipped_blocks_logged", skipped_blocks_logged},
        {"refusal_figures_are_the_calls", refusal_figures_are_the_calls},
        {"same_filter_keeps_history", [] { same_filter_restore(false); }},
        {"same_filter_as_project_starts_clean", [] { same_filter_restore(true); }},
        {"save_overlapping_replacement", save_overlapping_replacement},
        {"latency_while_playing", latency_while_playing},
        {"restore_latency_prepared_once", restore_latency_prepared_once},
        {"restored_settings_before_handover", restored_settings_before_handover},
        {"latency_handover_does_not_wait", latency_handover_does_not_wait},
        {"reopened_equal_count_crossover", reopened_equal_count_crossover},
        {"bypassed_log_lines", bypassed_log_lines},
        {"report_and_files", report_and_files},
        {"chosen_file_on_wider_bus", chosen_file_on_wider_bus},
        {"chosen_preset", [] { chosen_preset(true); }},
        {"chosen_preset_without_set_dirty", [] { chosen_preset(false); }},
        {"chosen_preset_before_activation", chosen_preset_before_activation},
        {"chosen_before_host_plays", chosen_before_host_plays},
        {"active_track_rate", active_track_rate},
        {"activation_callbacks", activation_callbacks},
        {"status_copy_told", status_copy_told},
        {"growing_blocks", growing_blocks},
        {"refused_resize_logged", refused_resize_logged},
        {"list_follows_host", list_follows_host},
        {"rate_changed_while_active", rate_changed_while_active},
        {"larger_blocks_while_active", larger_blocks_while_active},
        {"list_window_entry", list_window_entry},
        {"reservoir_reopen", reservoir_reopen},
        {"refused_state_keeps_parameters", refused_state_keeps_parameters},
        {"window_output_edits", [] { window_output_edits(true); }},
        {"window_output_edits_without_set_dirty", [] { window_output_edits(false); }},
        {"window_aligned_copy", window_aligned_copy},
        {"window_comparison_edits", [] { window_comparison_edits(true); }},
        {"window_comparison_edits_without_set_dirty", [] { window_comparison_edits(false); }},
        {"file_versions", file_versions},
        {"width_and_filter_delay", width_and_filter_delay},
        {"load_without_set_dirty", [] { load_without_set_dirty(false); }},
        {"load_with_failing_set_dirty", [] { load_without_set_dirty(true); }},
        {"bypass_handoff", bypass_handoff},
        {"saved_filter_name", saved_filter_name},
        {"messages_through_proxies", messages_through_proxies},
        {"pairing_follows_connection", pairing_follows_connection},
        {"pending_choice_follows_connection", pending_choice_follows_connection},
        {"edits_follow_connection", edits_follow_connection},
        {"component_state_off_ui_thread", component_state_off_ui_thread},
        {"pairing_off_ui_thread", pairing_off_ui_thread},
        {"unpaired_edit_survives_off_thread_pairing", unpaired_edit_survives_off_thread_pairing},
        {"reconnection_starts_afresh", reconnection_starts_afresh},
        {"component_state_header_only", component_state_header_only},
        {"restore_elsewhere_before_pairing", restore_elsewhere_before_pairing},
        {"edits_survive_late_answer", edits_survive_late_answer},
        {"edits_before_controller_first_restore", edits_before_controller_first_restore},
        {"accepted_restore_beats_queued_edit", accepted_restore_beats_queued_edit},
        {"accepted_restore_follows_its_own_request", accepted_restore_follows_its_own_request},
        {"settings_at_state_limit", settings_at_state_limit},
        {"tail_measured_at_output", tail_measured_at_output},
        {"output_silence_flags", output_silence_flags},
        {"output_silence_flags_64", output_silence_flags_64},
        {"multichannel", multichannel},
        {"restored_while_host_settles", restored_while_host_settles},
        {"version1_presets", version1_presets},
        {"speaker_arrangements", speaker_arrangements},
        {"placeholder_setup", placeholder_setup},
        {"restart_mid_transition", restart_mid_transition},
        {"kept_until_channels_fit", kept_until_channels_fit},
        {"chosen_file_kept_until_it_fits", chosen_file_kept_until_it_fits},
        {"failed_first_loads", failed_first_loads},
        {"pair_state", pair_state},
        {"filter_slot_automation", filter_slot_automation},
        {"filter_slot_names", filter_slot_names},
        {"filter_slot_after_a_project", filter_slot_after_a_project},
        {"output_settings_state", output_settings_state},
        {"failure_records", failure_records},
        {"preset_name_heading", preset_name_heading},
        {"status_and_log", status_and_log},
        {"released_after_exit", released_after_exit}, // Judged once main has returned.
    };
    // CI-78: with a preset (vst3.preset), only the cases that use it run;
    // the rest take no input, and vst3.adapter runs them.
    if (!preset_path.empty())
        list.clear();
    if (preset_name)
        list.insert(list.begin(),
                    {"preset_filter_name", [&] { preset_filter_name(preset_path, *preset_name); }});
    list.push_back({"processing", [&] { processing(preset_path); }});
    // TEST-4: the cases `names` gives (select_cases()), or all of them.
    std::vector<const char*> arguments{"convolver_vst3_tests"};
    for (const auto& name : names)
        arguments.push_back(name.c_str());
    if (convolver::test::run_selected(list, static_cast<int>(arguments.size()), arguments.data()))
        return 1;
    std::cout << "VST3 adapter compatibility passed\n";
    return 0;
}

#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    // CI-28: the log CTest names in the build folder, set once before any
    // instance exists and never removed, so it is evidence after a crash.
    process_log = convolver::test_log::use_test_log("convolver-adapter-tests.log");
    const auto text = [&](int i) {
        const auto bytes = std::filesystem::path(argv[i]).u8string();
        return std::string(bytes.begin(), bytes.end());
    };
    // --preset: a preset to load, and the filter name it should show
    // (PLUG-31; empty for none). Then the names of the cases to run
    // (TEST-4), all of them when none is given.
    std::filesystem::path preset_path;
    std::optional<std::string> preset_name;
    int first = 1;
    if (argc >= 4 && text(1) == "--preset") {
        preset_path = argv[2];
        preset_name = text(3);
        first = 4;
    }
    std::vector<std::string> names;
    for (int i = first; i < argc; ++i)
        names.push_back(text(i));
    return run(preset_path, preset_name, names);
}
