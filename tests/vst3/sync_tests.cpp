// SPDX-License-Identifier: GPL-2.0-or-later
// VST3-25: generated sequences that check the two halves of the VST3 plug-in
// end up agreeing with each other, with the host and with what the user did
// last.
//
// The processor and the edit controller are separate objects that the host
// restores separately, in either order, and that talk through messages a
// host may pass on at once or later (VST3-15). Each fix from PLUG-48 to
// VST3-24 was found by jrp's sequence matrix, not by a test written for it.
// This runner generates those sequences instead: every sequence of up to two
// steps in every delivery schedule, and seeded random longer ones, each
// judged by one oracle rather than by expectations written per case.
//
// Steps (one letter each, so a failure prints a sequence to paste back):
//   L  the host's generic view chooses the next Latency
//   M  the host's generic view chooses the next Gain mode
//   G  host automation of Gain; m  of Mix; B  of Bypass (setParamNormalized,
//      then the same value in the next process() call, as hosts do)
//   T  the host's generic view turns Match loudness on or off (EDGE-14)
//   W  the window chooses preset W (.vstpreset with settings, PLUG-26)
//   w  the window chooses a file that does not exist (refused)
//   R  the host restores state R (accepted); X  state with 17 inputs, more
//      than the plug-in takes, so refused (another rate would be kept and
//      judged at the next start, PLUG-84)
// and, in the random sequences and the earlier rows only:
//   F  the window chooses preset F, a filter without settings
//   l  the host's generic view chooses Latency 64, X's
//   Q  the host restores state Q (accepted), another filter and Latency
//   D  the host's generic view turns Report filter delay on or off (EDGE-13),
//      which the filters of F, R and Q have
//   d  host automation of Width (EDGE-26)
//
// Variations: the connection (direct, a proxy that forwards at once, one
// that delivers later), and for the delaying proxy what is delivered after
// each step (nothing, the processor's queue, the controller's, both) and
// whether messages are delivered between the two calls of a restore; the
// restore order (processor first, as the SDK requires, or controller
// first); whether the host plays a block after every step or only at the
// end; and, for a stopped host without a delaying proxy, whether automation
// queued before a restore reaches the processor before the restore or after
// it (judged only in sequences whose restores are refused: after an
// accepted one, the late automation is the host's mistake).
//
// The oracle, once the host has delivered everything (messages, and its
// queued parameter changes in a process() call): the model's result of the
// latest step that succeeded (a refusal changes nothing) is what
// - the controller's parameters show, and the window's report says;
// - the host's own view of the parameters holds (its sets, the edits the
//   plug-in reported, and what it reads back when asked to restart);
// - the processor plays: its settings, the latency it reports, and its
//   impulse response, compared with a fresh processor restored from the
//   model's state;
// - the host last read as the latency, when asked to restart;
// - the processor saves, and a fresh processor restored from that save plays.
// And every host callback came on the thread that made the host call (the
// UI thread here), and none inside another restartComponent. Gain, Mix and
// Bypass reach the processor in process(), so they are judged only after
// the host has delivered them (jrp's review of the shared-processor
// proposal, 24 November 2026); the save between an edit and its delivery is
// its own case with its own expectation.
//
// The earlier rows are the sequences of PR #281's `latest_action_wins`,
// which jrp's reviews since VST3-19 found, each in every variant
// with one delivery schedule per proxy, and also with a host that has no
// setDirty and hands every edit straight back to setParamNormalized
// (Audacity 4.0.2, VST3-17).
//
// Named cases cover what sequences of one pair cannot: two instances at
// once and closing one while the other plays, a processor with no
// controller, a restore made on another thread (an offline render),
// choices, automation and a controller state's filter name before the
// halves have paired, the Status parameter following Bypass, and a host
// that holds values as float and passes them back (Ardour).
//
// Usage: convolver_vst3_sync [--random N] [--seed S] [--length K] [--tsv FILE]
// (defaults 300 random sequences of 3 to 5 steps, seed 1). Each run prints
// how many sequences ran and which checks failed.
#include "../native/require.hpp"
#include "../native/temp_path.hpp"
#include "../plugins/test_log.hpp"
#include "gain_rules.hpp"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "presets.hpp"
#include "processor.hpp"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>
using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace convolver::vst3;
using convolver::GainMode;
using convolver::HostSettings;
using convolver::HostState;

namespace {
constexpr int rate = 48000;
constexpr int block = 512;

// What the user and the host have asked for, as the model keeps it: the
// filter (a single tap, which identifies it, `at` frames late, its delay) and
// the settings.
struct Model {
    float tap = 1;
    HostSettings settings{};
    bool bypass = false;
    std::size_t at = 0;
    std::vector<float> taps() const {
        std::vector<float> all(at + 1);
        all.back() = tap;
        return all;
    }
    std::size_t latency() const {
        return settings.latency + (settings.report_filter_delay ? at : 0);
    }
};

// The steps' values. Each L, M, G, m and B takes the next value in its list,
// so the latest choice can be told from earlier ones.
constexpr std::size_t latencies[] = {256, 1024, 64};
constexpr GainMode modes[] = {GainMode::no_clipping, GainMode::estimate, GainMode::set};
constexpr double gains[] = {-6, -12, 3};
constexpr double mixes[] = {.5, .25, .75};
constexpr double widths[] = {1.5, 0, 2};

HostState state_with(int at_rate, float tap, const HostSettings& settings, bool bypass,
                     std::size_t at = 0) {
    HostState state;
    state.configuration = convolver::Configuration{at_rate, 1, 1, 0, {}, {}, {}};
    state.configuration->paths.push_back({Model{.tap = tap, .at = at}.taps(), {{0, 1}}, {{0, 1}}});
    state.settings = settings;
    state.bypass = bypass;
    return state;
}
HostState state_with(const Model& m) {
    return state_with(rate, m.tap, m.settings, m.bypass, m.at);
}
// State X: well formed, but with 17 inputs, more than any bus takes, so it is
// refused whatever the host's settings (PLUG-84 keeps another rate).
HostState refused_state(const HostSettings& settings) {
    HostState state;
    state.configuration = convolver::Configuration{rate, 17, 1, 0, {}, {}, {}};
    state.configuration->paths.push_back({{.75f}, {{0, 1}}, {{0, 1}}});
    state.settings = settings;
    return state;
}
HostSettings settings_of(double gain, double mix, std::size_t latency, GainMode mode) {
    HostSettings s;
    s.gain_db = gain;
    s.mix = mix;
    s.latency = latency;
    s.gain_mode = mode;
    return s;
}
// Preset W (chosen in the window), state R (restored) and state X (refused).
const Model preset_w{.125f, settings_of(-3, .75, 2048, GainMode::estimate), false};
const Model state_r{.5f, settings_of(-9, 1, 512, GainMode::set), false, 100};
const Model state_q{.375f,
                    {.gain_db = -4,
                     .latency = 128,
                     .match_loudness = true,
                     .width = 1.25,
                     .report_filter_delay = true},
                    false,
                    40};
// Preset F holds no settings.
constexpr float preset_f_tap = .0625f;
constexpr std::size_t preset_f_at = 30;
const Model initial{1, HostSettings{}, false};

std::unique_ptr<MemoryStream> stream_of(const HostState& state) {
    auto stream = std::make_unique<MemoryStream>();
    if (!write_state(stream.get(), state))
        throw std::runtime_error("encode a state");
    stream->seek(0, IBStream::kIBSeekSet, nullptr);
    return stream;
}

// A proxy between the halves: forwards each message at once, or keeps it
// until the test delivers it (VST3-15).
class Proxy final : public IConnectionPoint {
  public:
    Proxy(IConnectionPoint& to, bool delay) : to_(to), delay_(delay) {}
    tresult PLUGIN_API connect(IConnectionPoint*) override {
        return kResultOk;
    }
    tresult PLUGIN_API disconnect(IConnectionPoint*) override {
        return kResultOk;
    }
    tresult PLUGIN_API notify(IMessage* message) override {
        if (!delay_)
            return to_.notify(message);
        kept_.emplace_back(message);
        return kResultOk;
    }
    std::size_t deliver() {
        std::size_t n = 0;
        while (!kept_.empty()) {
            const auto message = kept_.front();
            kept_.pop_front();
            to_.notify(message);
            ++n;
        }
        return n;
    }
    void drop() {
        kept_.clear();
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
    const bool delay_;
    std::deque<IPtr<IMessage>> kept_;
};

// The host: its view of the parameters, the changes it will pass to the
// next process() call, the latencies it read when asked to restart, and
// whether every callback came on the UI thread.
class Host final : public IComponentHandler, public IComponentHandler2 {
  public:
    tresult PLUGIN_API beginEdit(ParamID id) override {
        note_thread();
        gesture('b', id);
        return kResultOk;
    }
    tresult PLUGIN_API performEdit(ParamID id, ParamValue value) override {
        note_thread();
        if (id == refused)
            return kResultFalse;
        values[id] = value;
        queue(id, value);
        if (hand_back && controller)
            controller->setParamNormalized(id, value);
        if (id == gain_id && during_gain_edit)
            std::exchange(during_gain_edit, nullptr)();
        return kResultOk;
    }
    tresult PLUGIN_API endEdit(ParamID id) override {
        note_thread();
        gesture('e', id);
        return kResultOk;
    }
    tresult PLUGIN_API restartComponent(int32 flags) override {
        note_thread();
        // Ardour 8 waits forever in a restartComponent made inside another.
        if (restarting)
            reentered = true;
        if (++restarts > 10000) { // Called without end: stop, and fail the sequence.
            runaway = true;
            return kResultOk;
        }
        ++restarting;
        if ((flags & kLatencyChanged) && processor)
            latency_read = processor->getLatencySamples();
        if ((flags & kParamValuesChanged) && controller)
            rescan();
        --restarting;
        return kResultOk;
    }
    tresult PLUGIN_API setDirty(TBool) override {
        note_thread();
        return kResultOk;
    }
    tresult PLUGIN_API requestOpenEditor(FIDString) override {
        return kNotImplemented;
    }
    tresult PLUGIN_API startGroupEdit() override {
        note_thread();
        gestures += "( ";
        return kResultOk;
    }
    tresult PLUGIN_API finishGroupEdit() override {
        note_thread();
        gestures += ") ";
        return kResultOk;
    }
    tresult PLUGIN_API queryInterface(const TUID _iid, void** obj) override {
        QUERY_INTERFACE(_iid, obj, FUnknown::iid, IComponentHandler)
        QUERY_INTERFACE(_iid, obj, IComponentHandler::iid, IComponentHandler)
        if (!hand_back)
            QUERY_INTERFACE(_iid, obj, IComponentHandler2::iid, IComponentHandler2)
        *obj = nullptr;
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override {
        return 1;
    }
    uint32 PLUGIN_API release() override {
        return 1;
    }
    // What the host reads from the controller: all settings parameters.
    // `float_values`: as Ardour 8 and 9, which hold values as float and pass
    // a value that changed back to the controller when they next read it.
    void rescan() {
        for (const auto id : {gain_id, mix_id, latency_id, gain_mode_id, match_loudness_id,
                              width_id, report_filter_delay_id, bypass_id}) {
            const auto value = controller->getParamNormalized(id);
            const auto held = static_cast<ParamValue>(static_cast<float>(value));
            values[id] = float_values ? held : value;
            if (float_values && held != value)
                controller->setParamNormalized(id, held);
        }
    }
    // An automatable parameter the host sets: in the controller now, and in
    // the processor at the next process() call.
    void automate(ParamID id, ParamValue value) {
        controller->setParamNormalized(id, value);
        values[id] = value;
        queue(id, value);
    }
    void queue(ParamID id, ParamValue value) {
        if (id == gain_id || id == mix_id || id == width_id || id == bypass_id)
            pending[id] = value;
    }
    void note_thread() {
        if (std::this_thread::get_id() != ui_thread)
            off_thread = true;
    }
    Processor* processor = nullptr;
    Controller* controller = nullptr;
    std::map<ParamID, ParamValue> values, pending;
    // Appended in parts: GCC 12.3 warns falsely of "b" + a temporary.
    void gesture(char kind, ParamID id) {
        gestures += kind;
        gestures += std::to_string(id);
        gestures += ' ';
    }
    std::string gestures; // "b1 e1 ": begin and end of parameter 1; "( " and ") ": a group.
    std::optional<uint32> latency_read;
    std::thread::id ui_thread = std::this_thread::get_id();
    bool off_thread = false;
    bool float_values = false;
    // Audacity 4.0.2 (VST3-17): no IComponentHandler2, so no setDirty, and
    // every edit handed straight back to setParamNormalized.
    bool hand_back = false;
    ParamID refused = kNoParamId;           // The host refuses edits of it, as with a full queue.
    std::function<void()> during_gain_edit; // What it does before the next one returns.
    int restarting = 0, restarts = 0;
    bool reentered = false, runaway = false;
};

// One block through `p`: silence, or `input`, with the parameter changes
// the host has queued. Returns the output.
std::vector<float> process(Processor& p, std::map<ParamID, ParamValue>* changes,
                           const std::vector<float>& input = {}) {
    std::vector<float> in(block), out(block);
    std::copy_n(input.begin(), std::min<std::size_t>(input.size(), block), in.begin());
    float* ins[] = {in.data()};
    float* outs[] = {out.data()};
    AudioBusBuffers input_bus{}, output_bus{};
    input_bus.numChannels = output_bus.numChannels = 1;
    input_bus.channelBuffers32 = ins;
    output_bus.channelBuffers32 = outs;
    ParameterChanges parameters(8);
    if (changes) {
        for (const auto& [id, value] : *changes) {
            int32 index = 0;
            if (auto* queue = parameters.addParameterData(id, index)) {
                int32 point = 0;
                queue->addPoint(0, value, point);
            }
        }
        changes->clear();
    }
    ProcessData d{};
    d.processMode = kRealtime;
    d.symbolicSampleSize = kSample32;
    d.numInputs = d.numOutputs = 1;
    d.inputs = &input_bus;
    d.outputs = &output_bus;
    d.numSamples = block;
    d.inputParameterChanges = &parameters;
    if (p.process(d) != kResultOk)
        throw std::runtime_error("process() failed");
    return out;
}
// The impulse response of what `p` plays now: silence until any ramp,
// crossfade or new Latency has settled, then a unit impulse, long enough to
// cover the longest Latency.
std::vector<float> impulse_response(Processor& p) {
    for (int i = 0; i < 4; ++i)
        process(p, nullptr);
    std::vector<float> response, impulse(block);
    impulse[0] = 1;
    for (int i = 0; i < 10; ++i) {
        const auto out = process(p, nullptr, i == 0 ? impulse : std::vector<float>{});
        response.insert(response.end(), out.begin(), out.end());
    }
    return response;
}
void prepare(Processor& p, ProcessModes mode = kRealtime) {
    SpeakerArrangement mono = SpeakerArr::kMono;
    if (p.setBusArrangements(&mono, 1, &mono, 1) != kResultOk)
        throw std::runtime_error("mono buses");
    p.activateBus(kAudio, kInput, 0, true);
    p.activateBus(kAudio, kOutput, 0, true);
    ProcessSetup setup{mode, kSample32, block, rate};
    if (p.setupProcessing(setup) != kResultOk)
        throw std::runtime_error("setupProcessing");
}
// What a fresh processor with no controller plays after restoring `stream`.
std::vector<float> fresh_response(IBStream& stream) {
    HostApplication context;
    Processor p;
    if (p.initialize(&context) != kResultOk)
        throw std::runtime_error("initialize a fresh processor");
    prepare(p);
    stream.seek(0, IBStream::kIBSeekSet, nullptr);
    if (p.setState(&stream) != kResultOk)
        throw std::runtime_error("a fresh processor refused the state");
    if (p.setActive(true) != kResultOk)
        throw std::runtime_error("activate a fresh processor");
    auto response = impulse_response(p);
    p.setActive(false);
    p.terminate();
    return response;
}
std::vector<float> model_response(const Model& m) {
    auto stream = stream_of(state_with(m));
    return fresh_response(*stream);
}
bool same_response(const std::vector<float>& a, const std::vector<float>& b) {
    if (a.size() != b.size())
        return false;
    float peak = 0;
    for (const auto v : b)
        peak = std::max(peak, std::abs(v));
    for (std::size_t i = 0; i < a.size(); ++i)
        if (!(std::abs(a[i] - b[i]) <= 1e-5f * std::max(peak, 1e-3f))) // Nor NaN.
            return false;
    return true;
}
bool same_settings(const HostSettings& a, const HostSettings& b) {
    return std::abs(a.gain_db - b.gain_db) < 1e-3 && std::abs(a.mix - b.mix) < 1e-6 &&
           a.latency == b.latency && a.gain_mode == b.gain_mode &&
           a.match_loudness == b.match_loudness && std::abs(a.width - b.width) < 1e-6 &&
           a.report_filter_delay == b.report_filter_delay;
}
std::string describe(const HostSettings& s) {
    return "Gain " + std::to_string(s.gain_db) + " dB, Mix " + std::to_string(s.mix) +
           ", Latency " + std::to_string(s.latency) + ", Gain mode " +
           std::to_string(static_cast<int>(s.gain_mode)) + ", Match loudness " +
           (s.match_loudness ? "on" : "off") + ", Width " + std::to_string(s.width) +
           ", Report filter delay " + (s.report_filter_delay ? "on" : "off");
}
// The settings parameters as the controller or the host holds them.
HostSettings settings_from(const std::function<ParamValue(ParamID)>& value) {
    auto s = settings_of(gain_db(value(gain_id)), value(mix_id), latency_frames(value(latency_id)),
                         gain_mode(value(gain_mode_id)));
    s.match_loudness = switched_on(value(match_loudness_id));
    s.width = width(value(width_id));
    s.report_filter_delay = switched_on(value(report_filter_delay_id));
    return s;
}

enum class Connection { direct, forwarding, delaying };
// After a step, with a delaying proxy: what is delivered.
enum Delivery : int { none = 0, processor_queue = 1, controller_queue = 2, both_queues = 3 };
struct Variant {
    Connection connection = Connection::direct;
    bool controller_first = false;
    bool playing = true;         // A process() block after every step.
    bool split_delivery = false; // Deliver between the two calls of a restore.
    std::vector<Delivery> after; // After each step but the last (delaying only).
    bool flush = true;           // Queued automation reaches the processor before a restore.
    bool hand_back = false;      // The host has no setDirty and hands edits back.
};
std::string describe(const Variant& v, std::string_view steps) {
    std::string text = v.connection == Connection::direct       ? "direct"
                       : v.connection == Connection::forwarding ? "forwarding proxy"
                                                                : "delaying proxy";
    text += v.controller_first ? ", controller first" : ", processor first";
    text += v.playing ? ", playing" : ", stopped";
    if (v.split_delivery)
        text += ", delivered mid-restore";
    if (!v.flush)
        text += ", automation after restores";
    if (v.hand_back)
        text += ", host without setDirty";
    text += ": ";
    static const char* const names[] = {"none", "processor's", "controller's", "both"};
    for (std::size_t i = 0; i < steps.size(); ++i) {
        text += steps[i];
        if (i + 1 < steps.size())
            text += v.connection == Connection::delaying && i < v.after.size()
                        ? std::string(" [") + names[v.after[i]] + "] "
                        : std::string(" ");
    }
    return text;
}

// One processor and controller pair as a host holds them.
struct Pair {
    explicit Pair(Connection connection, ProcessModes mode = kRealtime, bool hand_back = false)
        : delaying(connection == Connection::delaying), to_controller(c, delaying),
          to_processor(p, delaying) {
        host.processor = &p;
        host.controller = &c;
        host.hand_back = hand_back;
        if (p.initialize(&context) != kResultOk || c.initialize(&context) != kResultOk ||
            c.setComponentHandler(&host) != kResultOk)
            throw std::runtime_error("initialize");
        direct = connection == Connection::direct;
        if (p.connect(direct ? static_cast<IConnectionPoint*>(&c) : &to_controller) != kResultOk ||
            c.connect(direct ? static_cast<IConnectionPoint*>(&p) : &to_processor) != kResultOk)
            throw std::runtime_error("connect");
        prepare(p, mode);
    }
    ~Pair() {
        close();
    }
    Pair(const Pair&) = delete;
    Pair& operator=(const Pair&) = delete;
    void close() {
        if (closed)
            return;
        closed = true;
        p.setActive(false);
        p.disconnect(direct ? static_cast<IConnectionPoint*>(&c) : &to_controller);
        c.disconnect(direct ? static_cast<IConnectionPoint*>(&p) : &to_processor);
        to_controller.drop();
        to_processor.drop();
        c.terminate();
        p.terminate();
    }
    std::size_t deliver(Delivery what = both_queues) {
        std::size_t n = 0;
        if (what & processor_queue)
            n += to_processor.deliver();
        if (what & controller_queue)
            n += to_controller.deliver();
        return n;
    }
    // A restore of `state` in the host's order; true if the processor took it.
    bool restore(const HostState& state, bool controller_first, bool split_delivery,
                 bool flush = true) {
        auto stream = stream_of(state);
        tresult result = kResultFalse;
        // A host should pass automation queued before a restore before it,
        // not after it (the race JUCE's host fixed in a37f5f23).
        if (flush && !host.pending.empty())
            play();
        if (!controller_first)
            result = p.setState(stream.get());
        if (split_delivery)
            while (deliver() > 0) {
            }
        stream->seek(0, IBStream::kIBSeekSet, nullptr);
        c.setComponentState(stream.get());
        host.rescan(); // The SDK: the host reads the parameters again.
        if (controller_first) {
            if (split_delivery)
                while (deliver() > 0) {
                }
            stream->seek(0, IBStream::kIBSeekSet, nullptr);
            result = p.setState(stream.get());
        }
        return result == kResultOk;
    }
    void play() {
        process(p, &host.pending);
    }
    // Everything the host and the proxies still hold, delivered.
    void settle() {
        for (int i = 0; i < 20; ++i) {
            const auto delivered = deliver();
            const bool queued = !host.pending.empty();
            play();
            if (!delivered && !queued && deliver() == 0)
                break;
        }
        c.report();
        while (deliver() > 0) {
        }
    }
    void start(const Model& first) {
        restore(state_with(first), false, false);
        while (deliver() > 0) {
        }
        if (p.setActive(true) != kResultOk)
            throw std::runtime_error("activate");
        host.latency_read = p.getLatencySamples(); // What a host reads at activation.
        play(); // The host has played audio with its configuration (PLUG-39 step 2).
        while (deliver() > 0) {
        }
        host.rescan();
    }

    HostApplication context;
    Host host;
    Processor p;
    Controller c;
    bool delaying = false, direct = true, closed = false;
    Proxy to_controller, to_processor;
};

// What a pair that only ever restored the model's state shows and plays:
// the window's settings line and the impulse response. Cached: sequences
// end in few distinct models.
struct Reference {
    std::string report_settings;
    std::vector<float> response;
};
// The checks of the oracle; each failure names one.
struct Failures {
    std::map<std::string, std::size_t> counts;
    std::vector<std::string> examples;
    void add(const std::string& check, const std::string& detail) {
        if (counts[check]++ < 3)
            examples.push_back(check + ": " + detail);
    }
};
const Reference& reference(const Model& m) {
    static std::map<std::string, Reference> cache;
    const auto key = std::to_string(m.tap) + " " + std::to_string(m.at) + " " +
                     describe(m.settings) + (m.bypass ? " bypassed" : "");
    if (const auto found = cache.find(key); found != cache.end())
        return found->second;
    Pair pair(Connection::direct);
    pair.start(m);
    pair.settle();
    const auto report = pair.c.report();
    Reference r{report ? report->settings : std::string(), impulse_response(pair.p)};
    if (!same_response(r.response, model_response(m)))
        throw std::runtime_error("the reference pair plays something other than its state");
    return cache.emplace(key, std::move(r)).first->second;
}
std::vector<std::string> judge(Pair& pair, const Model& m) {
    std::vector<std::string> failed;
    const auto fail = [&](const std::string& check, const std::string& detail) {
        failed.push_back(check + " (" + detail + ")");
    };
    const auto& want = m.settings;
    const auto shown = settings_from([&](ParamID id) { return pair.c.getParamNormalized(id); });
    if (!same_settings(shown, want) || (pair.c.getParamNormalized(bypass_id) >= .5) != m.bypass)
        fail("shown", "controller shows " + describe(shown));
    const auto host_view = settings_from([&](ParamID id) { return pair.host.values[id]; });
    if (!same_settings(host_view, want) || (pair.host.values[bypass_id] >= .5) != m.bypass)
        fail("host", "host holds " + describe(host_view));
    const auto& expected = reference(m);
    const auto report = pair.c.report();
    if (!report || report->settings != expected.report_settings)
        fail("report", report ? "window reports \"" + report->settings + "\", not \"" +
                                    expected.report_settings + "\""
                              : "no report");
    const auto playing = pair.p.settings();
    if (!same_settings(playing, want) || pair.p.getLatencySamples() != m.latency())
        fail("playing", "processor has " + describe(playing) + ", reports latency " +
                            std::to_string(pair.p.getLatencySamples()));
    if (pair.host.latency_read != pair.p.getLatencySamples())
        fail("host latency",
             "host last read " + (pair.host.latency_read ? std::to_string(*pair.host.latency_read)
                                                         : std::string("nothing")));
    if (pair.host.off_thread)
        fail("thread", "a host callback came off the UI thread");
    if (pair.host.reentered)
        fail("thread", "restartComponent was called inside restartComponent");
    if (pair.host.runaway)
        fail("thread", "restartComponent was called without end");
    MemoryStream saved;
    if (pair.p.getState(&saved) != kResultOk) {
        fail("saved", "getState failed");
        return failed;
    }
    saved.seek(0, IBStream::kIBSeekSet, nullptr);
    const auto state = read_state(&saved);
    const auto& config = state.configuration;
    const bool saved_filter =
        config && config->paths.size() == 1 && config->paths.front().impulse == m.taps();
    const auto saved_settings = state.settings.value_or(HostSettings{});
    if (!saved_filter || !same_settings(saved_settings, want) || state.bypass != m.bypass)
        fail("saved",
             std::string(saved_filter ? "" : "another filter, ") + describe(saved_settings));
    if (!same_response(impulse_response(pair.p), expected.response))
        fail("audio", "the impulse response differs from tap " + std::to_string(m.tap) + " with " +
                          describe(want));
    if (!same_response(fresh_response(saved), expected.response))
        fail("reopened", "a processor restored from the save plays something else");
    return failed;
}

// Runs one sequence; returns the failed checks.
struct Files {
    std::filesystem::path preset;      // W
    std::filesystem::path bare_preset; // F
    std::string missing;               // w
};
std::vector<std::string> run(std::string_view steps, const Variant& v, const Files& files) {
    Pair pair(v.connection, kRealtime, v.hand_back);
    pair.start(initial);
    Model m = initial;
    std::size_t next_latency = 0, next_mode = 0, next_gain = 0, next_mix = 0, next_width = 0;
    // As a host's own on and off control.
    const auto toggle = [&](ParamID id, bool& on) {
        on = !on;
        pair.c.setParamNormalized(id, on ? 1 : 0);
        pair.host.values[id] = on ? 1 : 0;
    };
    // Bypass is the host's and a refused state does not correct it (the
    // contract's PLUG-48 paragraph), so X leaves Bypass as it is.
    const auto x_state = refused_state(settings_of(-1, .5, 64, GainMode::set));
    for (std::size_t i = 0; i < steps.size(); ++i) {
        switch (steps[i]) {
        case 'L': {
            const auto frames = latencies[next_latency++ % std::size(latencies)];
            pair.c.setParamNormalized(latency_id, normalized_latency(frames));
            pair.host.values[latency_id] = normalized_latency(frames);
            m.settings.latency = frames;
            break;
        }
        case 'M': {
            const auto mode = modes[next_mode++ % std::size(modes)];
            pair.c.setParamNormalized(gain_mode_id, normalized_gain_mode(mode));
            pair.host.values[gain_mode_id] = normalized_gain_mode(mode);
            m.settings.gain_mode = mode;
            break;
        }
        case 'G': {
            const auto gain = gains[next_gain++ % std::size(gains)];
            pair.host.automate(gain_id, normalized_gain(gain));
            m.settings.gain_db = gain;
            break;
        }
        case 'm': {
            const auto mix = mixes[next_mix++ % std::size(mixes)];
            pair.host.automate(mix_id, mix);
            m.settings.mix = mix;
            break;
        }
        case 'T':
            toggle(match_loudness_id, m.settings.match_loudness);
            break;
        case 'D':
            toggle(report_filter_delay_id, m.settings.report_filter_delay);
            break;
        case 'd':
            m.settings.width = widths[next_width++ % std::size(widths)];
            pair.host.automate(width_id, normalized_width(m.settings.width));
            break;
        case 'B':
            m.bypass = !m.bypass;
            pair.host.automate(bypass_id, m.bypass ? 1 : 0);
            break;
        case 'W':
            if (!pair.c.load_file(files.preset.string()))
                return {"step (the window's preset was refused)"};
            m.tap = preset_w.tap;
            m.at = preset_w.at;
            m.settings = preset_w.settings;
            break;
        case 'F':
            if (!pair.c.load_file(files.bare_preset.string()))
                return {"step (preset F was refused)"};
            m.tap = preset_f_tap;
            m.at = preset_f_at;
            break;
        case 'w':
            pair.c.load_file(files.missing);
            break;
        case 'l':
            pair.c.setParamNormalized(latency_id, normalized_latency(64));
            pair.host.values[latency_id] = normalized_latency(64);
            m.settings.latency = 64;
            break;
        case 'Q':
            if (!pair.restore(state_with(state_q), v.controller_first, v.split_delivery, v.flush))
                return {"step (state Q was refused)"};
            m = state_q;
            break;
        case 'R':
            if (!pair.restore(state_with(state_r), v.controller_first, v.split_delivery, v.flush))
                return {"step (state R was refused)"};
            m = state_r;
            break;
        case 'X':
            if (pair.restore(x_state, v.controller_first, v.split_delivery, v.flush))
                return {"step (the 17-input state X was accepted)"};
            break;
        default:
            throw std::runtime_error("unknown step");
        }
        if (v.playing)
            pair.play();
        if (pair.delaying && i < v.after.size())
            pair.deliver(v.after[i]);
    }
    pair.settle();
    return judge(pair, m);
}

constexpr std::string_view alphabet = "LMGmBWwRX";
constexpr std::string_view random_alphabet = "LMGmBWwRXFlQTDd";
// PR #281's latest_action_wins rows (its K, Mix, is m here).
constexpr std::string_view earlier_rows[] = {
    "WL", "WR", "LRX", "LW", "RW", "WX", "LWL", "Ww", "WLR", "WRL", "RWL", "RLW", "WRX", "WXL",
    "WwR", "RQWR", "RWR", "WRR", "WM", "MW", "MWM", "LFw", "FL", "WF", "WG", "GW", "WGX", "GR",
    "RG", "GX", "WGR", "WGRX", "WmRX", "Wm", "mW", "WmX", "Rm", "BW", "WBX", "BR", "BX", "Xl",
    "WmXX", "WGXX",
    // EDGE-14, EDGE-26 and EDGE-13.
    "T", "TW", "WT", "TX", "TG", "TM", "TR", "d", "dW", "Wd", "dR", "D", "DF", "FD", "DR", "RD",
    "DL", "RDL", "DW", "DX", "Q", "QD", "QF", "QW", "QDX", "DFR", "QT", "Qd", "QB", "DFL"};

// Every variant of a sequence of `length` steps.
std::vector<Variant> every_variant(std::size_t length) {
    std::vector<Variant> all;
    for (const auto connection : {Connection::direct, Connection::forwarding, Connection::delaying})
        for (const bool controller_first : {false, true})
            for (const bool playing : {true, false}) {
                if (connection != Connection::delaying) {
                    all.push_back({connection, controller_first, playing, false, {}});
                    if (!playing) // Playing, nothing is queued at a restore.
                        all.push_back({connection, controller_first, playing, false, {}, false});
                    continue;
                }
                std::size_t schedules = 1;
                for (std::size_t i = 1; i < length; ++i)
                    schedules *= 4;
                for (const bool split : {false, true})
                    for (std::size_t s = 0; s < schedules; ++s) {
                        Variant v{connection, controller_first, playing, split, {}};
                        for (std::size_t i = 1, t = s; i < length; ++i, t /= 4)
                            v.after.push_back(static_cast<Delivery>(t % 4));
                        all.push_back(v);
                    }
            }
    return all;
}

// --- Named cases -----------------------------------------------------------

using ::convolver::test::require;
// Two instances at once, each with its own filter and settings; closing one
// while the other plays leaves the other working.
void two_instances(const std::filesystem::path& preset) {
    auto a = std::make_unique<Pair>(Connection::direct);
    Pair b(Connection::direct);
    a->start(initial);
    b.start(initial);
    require(a->c.load_file(preset.string()), "two instances: A's preset");
    b.restore(state_with(state_r), false, false);
    a->settle();
    b.settle();
    auto failed = judge(*a, preset_w);
    auto failed_b = judge(b, state_r);
    failed.insert(failed.end(), failed_b.begin(), failed_b.end());
    require(failed.empty(), "two instances: " + (failed.empty() ? "" : failed.front()));
    a->close();
    a.reset();
    b.play();
    b.c.setParamNormalized(latency_id, normalized_latency(1024));
    b.host.values[latency_id] = normalized_latency(1024);
    b.settle();
    auto still = state_r;
    still.settings.latency = 1024;
    failed = judge(b, still);
    require(failed.empty(), "the instance left open: " + (failed.empty() ? "" : failed.front()));
}
// A processor with no controller (a render that loads the processor only)
// restores, plays and saves.
void headless_processor() {
    HostApplication context;
    Processor p;
    require(p.initialize(&context) == kResultOk, "headless: initialize");
    prepare(p);
    auto stream = stream_of(state_with(state_r));
    require(p.setState(stream.get()) == kResultOk, "headless: restore");
    require(p.setActive(true) == kResultOk, "headless: activate");
    require(same_response(impulse_response(p), model_response(state_r)), "headless: what plays");
    MemoryStream saved;
    require(p.getState(&saved) == kResultOk, "headless: save");
    require(same_response(fresh_response(saved), model_response(state_r)),
            "headless: what the save plays");
    p.setActive(false);
    p.terminate();
}
// An offline render restores the processor on its processing thread
// (Steinberg's processing FAQ). The host's callbacks still come on the UI
// thread, and the halves agree once the host has delivered everything.
void offline_restore() {
    for (const auto connection : {Connection::direct, Connection::delaying}) {
        Pair pair(connection, kOffline);
        pair.start(initial);
        std::thread render([&] {
            auto stream = stream_of(state_with(state_r));
            pair.p.setState(stream.get());
        });
        render.join();
        auto stream = stream_of(state_with(state_r));
        pair.c.setComponentState(stream.get());
        pair.host.rescan();
        pair.settle();
        const auto failed = judge(pair, state_r);
        require(failed.empty(), std::string("offline restore (") +
                                    (connection == Connection::direct ? "direct" : "delaying") +
                                    "): " + (failed.empty() ? "" : failed.front()));
    }
}
// A save between a Gain edit and the block that delivers it saves the Gain
// that plays; the save after that block saves the new one.
void save_before_delivery() {
    Pair pair(Connection::direct);
    pair.start(initial);
    pair.host.automate(gain_id, normalized_gain(-6));
    MemoryStream early;
    require(pair.p.getState(&early) == kResultOk, "save before delivery: save");
    early.seek(0, IBStream::kIBSeekSet, nullptr);
    require(std::abs(read_state(&early).settings.value_or(HostSettings{}).gain_db) < 1e-3,
            "save before delivery: the save holds a Gain the processor does not play yet");
    pair.settle();
    auto m = initial;
    m.settings.gain_db = -6;
    const auto failed = judge(pair, m);
    require(failed.empty(), "save after delivery: " + (failed.empty() ? "" : failed.front()));
}
// A Latency or Gain mode chosen before the controller has paired with the
// processor (a proxy that has not yet delivered the processor's messages)
// plays once they pair, unless the host restored a state after it, in
// either order.
void choice_before_pairing() {
    for (const bool controller_first : {false, true}) {
        Pair pair(Connection::delaying);
        pair.c.setParamNormalized(latency_id, normalized_latency(1024));
        pair.host.values[latency_id] = normalized_latency(1024);
        pair.restore(state_with(state_r), controller_first, !controller_first);
        require(pair.p.setActive(true) == kResultOk, "restore after a choice: activate");
        pair.host.latency_read = pair.p.getLatencySamples();
        pair.settle();
        pair.host.rescan();
        const auto failed = judge(pair, state_r);
        require(failed.empty(), std::string("a restore after a choice made before pairing (") +
                                    (controller_first ? "controller" : "processor") +
                                    " first): " + (failed.empty() ? "" : failed.front()));
    }
    // Gain automation after the processor's restore, before pairing: the
    // controller and the host keep it, and it plays.
    {
        Pair pair(Connection::delaying);
        auto stream = stream_of(state_with(state_r));
        pair.p.setState(stream.get());
        pair.host.automate(gain_id, normalized_gain(-6));
        while (pair.deliver() > 0) {
        }
        stream->seek(0, IBStream::kIBSeekSet, nullptr);
        pair.c.setComponentState(stream.get());
        require(pair.p.setActive(true) == kResultOk, "Gain before pairing: activate");
        pair.host.latency_read = pair.p.getLatencySamples();
        pair.settle();
        auto m = state_r;
        m.settings.gain_db = -6;
        const auto failed = judge(pair, m);
        require(failed.empty(), "Gain automation after a restore, before pairing: " +
                                    (failed.empty() ? "" : failed.front()));
    }
    // Gain automation that played before pairing, then a refused restore
    // (the 17-input state X, Gain -1), in either order: the refused state's
    // Gain is not shown once they pair; what plays is (review of
    // VST3-26's fix for edits before pairing).
    for (const bool controller_first : {false, true}) {
        Pair pair(Connection::delaying);
        auto stream = stream_of(state_with(state_r));
        pair.p.setState(stream.get());
        require(pair.p.setActive(true) == kResultOk, "Gain then a refusal: activate");
        pair.host.latency_read = pair.p.getLatencySamples();
        pair.host.automate(gain_id, normalized_gain(-6));
        pair.play();
        const auto refused = refused_state(settings_of(-1, .5, 64, GainMode::set));
        require(!pair.restore(refused, controller_first, false),
                "Gain then a refusal: the 17-input state was accepted");
        pair.settle();
        auto m = state_r;
        m.settings.gain_db = -6;
        const auto failed = judge(pair, m);
        require(failed.empty(), std::string("Gain automation, then a refused restore, before "
                                            "pairing (") +
                                    (controller_first ? "controller" : "processor") +
                                    " first): " + (failed.empty() ? "" : failed.front()));
    }
    // The name a restored controller state gives the filter (PLUG-22) reaches
    // the window once the halves pair.
    {
        // The identity of R's filter, as a paired controller reports it.
        std::string identity;
        {
            Pair named(Connection::direct);
            named.start(state_r);
            named.settle();
            const auto report = named.c.report();
            identity = report ? report->filter_identity : std::string();
        }
        require(!identity.empty(), "name before pairing: no filter identity");
        Pair pair(Connection::delaying);
        pair.restore(state_with(state_r), false, false);
        const auto bytes = encode_controller_state({"Room.wav", identity});
        MemoryStream controller_state;
        int32 written = 0;
        controller_state.write(const_cast<char*>(bytes.data()), static_cast<int32>(bytes.size()),
                               &written);
        controller_state.seek(0, IBStream::kIBSeekSet, nullptr);
        pair.c.setState(&controller_state);
        require(pair.p.setActive(true) == kResultOk, "name before pairing: activate");
        pair.settle();
        const auto report = pair.c.report();
        require(report && report->filter_saved_name == "Room.wav",
                "the restored filter name before pairing: the window names " +
                    (report ? "\"" + report->filter_saved_name + "\"" : std::string("nothing")));
    }
    // Latency before the processor's restore, Gain mode after it: only Gain
    // mode is newer than the restore.
    {
        Pair pair(Connection::delaying);
        pair.c.setParamNormalized(latency_id, normalized_latency(1024));
        pair.host.values[latency_id] = normalized_latency(1024);
        auto stream = stream_of(state_with(state_r));
        pair.p.setState(stream.get());
        pair.c.setParamNormalized(gain_mode_id, normalized_gain_mode(GainMode::estimate));
        pair.host.values[gain_mode_id] = normalized_gain_mode(GainMode::estimate);
        while (pair.deliver() > 0) {
        }
        stream->seek(0, IBStream::kIBSeekSet, nullptr);
        pair.c.setComponentState(stream.get());
        require(pair.p.setActive(true) == kResultOk, "choices around a restore: activate");
        pair.host.latency_read = pair.p.getLatencySamples();
        pair.settle();
        pair.host.rescan();
        auto m = state_r;
        m.settings.gain_mode = GainMode::estimate;
        const auto failed = judge(pair, m);
        require(failed.empty(), "choices before and after a restore, before pairing: " +
                                    (failed.empty() ? "" : failed.front()));
    }
    for (const auto id : {latency_id, gain_mode_id, match_loudness_id, report_filter_delay_id}) {
        Pair pair(Connection::delaying);
        const Model first{.25f, HostSettings{}, false, 50};
        pair.restore(state_with(first), false, false);
        auto m = first;
        const auto choose = [&](ParamValue value) {
            pair.c.setParamNormalized(id, value);
            pair.host.values[id] = value;
        };
        if (id == latency_id) {
            m.settings.latency = 1024;
            choose(normalized_latency(1024));
        } else if (id == gain_mode_id) {
            m.settings.gain_mode = GainMode::estimate;
            choose(normalized_gain_mode(GainMode::estimate));
        } else {
            (id == match_loudness_id ? m.settings.match_loudness : m.settings.report_filter_delay) =
                true;
            choose(1);
        }
        require(pair.p.setActive(true) == kResultOk, "choice before pairing: activate");
        pair.host.latency_read = pair.p.getLatencySamples();
        pair.settle();
        pair.host.rescan();
        const auto failed = judge(pair, m);
        require(failed.empty(), "choice before pairing (" + std::to_string(id) +
                                    "): " + (failed.empty() ? "" : failed.front()));
    }
}
// The host's Status parameter follows Bypass without the window open
// (PLUG-22): hosts show it in their generic view.
void bypass_status() {
    Pair pair(Connection::direct);
    pair.start(initial);
    pair.settle();
    for (const bool bypass : {true, false}) {
        pair.host.automate(bypass_id, bypass ? 1 : 0);
        pair.play();
        const auto shown = status_index(pair.c.getParamNormalized(status_id));
        const auto want = static_cast<long>(bypass ? convolver::HostStatus::bypassed
                                                   : convolver::HostStatus::active);
        require(shown == want, std::string("Status after Bypass ") + (bypass ? "on" : "off") +
                                   ": " + std::to_string(shown) + ", not " + std::to_string(want));
    }
}
// Ardour 8 and 9 hold parameter values as float: reading the parameters
// when asked to restart, they pass each value that differs back to the
// controller, which must not take it for a new choice and restart again.
void float_host() {
    Pair pair(Connection::direct);
    pair.host.float_values = true;
    pair.start(initial);
    auto m = initial;
    for (const auto frames : {std::size_t{1024}, std::size_t{256}}) {
        const auto value = static_cast<ParamValue>(static_cast<float>(normalized_latency(frames)));
        pair.c.setParamNormalized(latency_id, value);
        pair.host.values[latency_id] = value;
        m.settings.latency = frames;
        pair.settle();
    }
    const auto mode =
        static_cast<ParamValue>(static_cast<float>(normalized_gain_mode(GainMode::estimate)));
    pair.c.setParamNormalized(gain_mode_id, mode);
    pair.host.values[gain_mode_id] = mode;
    m.settings.gain_mode = GainMode::estimate;
    pair.settle();
    const auto failed = judge(pair, m);
    require(failed.empty(), "float host: " + (failed.empty() ? "" : failed.front()));
}

// PLUG-119: Manual chosen in the window takes over Clip-safe's or
// Estimated's gain with no block at another level, although the host has
// not passed the new Gain on yet, and the host is told of one step.
void manual_from_window() {
    const auto host_level = [](Pair& pair, bool passes_edits) {
        const std::vector<float> ones(block, 1.f);
        return process(pair.p, passes_edits ? &pair.host.pending : nullptr, ones);
    };
    for (const auto connection : {Connection::direct, Connection::delaying})
        for (const auto mode : {GainMode::estimate, GainMode::no_clipping})
            for (const bool hand_back : {false, true}) {
                const std::string what = std::string("Manual from the window (") +
                                         convolver::gain_mode_name(mode) +
                                         (hand_back ? ", handed back): " : "): ");
                Pair pair(connection, kRealtime, hand_back);
                Model m{40, settings_of(-3, 1, 0, mode), false};
                pair.start(m);
                pair.settle();
                for (int i = 0; i < 4; ++i)
                    host_level(pair, true);
                const float before = host_level(pair, true).back();
                const auto report = pair.c.report();
                require(report && report->gain_played_db && *report->gain_played_db < -20,
                        what + "the report gives no gain to take over");
                const auto chosen = convolver::manual_gain(mode, report->gain_played_db, -3);
                require(chosen.gain_db.has_value(), what + "nothing to take over");
                pair.host.gestures.clear();
                require(pair.c.manual_from_window(*chosen.gain_db) == kResultOk, what + "refused");
                const auto gain = std::to_string(gain_id), other = std::to_string(gain_mode_id);
                const auto edits = "b" + gain + " e" + gain + " b" + other + " e" + other + " ";
                require(pair.host.gestures == (hand_back ? edits : "( " + edits + ") "),
                        what + "the host saw " + pair.host.gestures);
                // First the blocks before the host's queue reaches process().
                for (int i = 0; i < 6; ++i)
                    for (const float v : host_level(pair, i >= 3))
                        require(std::abs(v - before) < before * 1e-5f,
                                what + "a sample played " + std::to_string(v) + ", not " +
                                    std::to_string(before));
                m.settings.gain_mode = GainMode::set;
                m.settings.gain_db = *chosen.gain_db;
                pair.settle();
                const auto failed = judge(pair, m);
                require(failed.empty(), what + (failed.empty() ? "" : failed.front()));
                // A Gain the host automates afterwards wins as ever.
                pair.host.automate(gain_id, normalized_gain(-6));
                m.settings.gain_db = -6;
                pair.settle();
                const auto after = judge(pair, m);
                require(after.empty(),
                        what + "automation: " + (after.empty() ? "" : after.front()));
            }
    // A host that refuses the Gain, as with a full queue, keeps the earlier
    // one: nothing changes, and handing that Gain back is not heard either.
    for (const bool hand_back : {false, true}) {
        const std::string what = "Manual from the window, Gain refused by the host: ";
        Pair pair(Connection::direct, kRealtime, hand_back);
        Model m{40, settings_of(-3, 1, 0, GainMode::estimate), false};
        pair.start(m);
        pair.settle();
        for (int i = 0; i < 4; ++i)
            host_level(pair, true);
        const float before = host_level(pair, true).back();
        pair.host.gestures.clear();
        pair.host.refused = gain_id;
        require(pair.c.manual_from_window(-32) != kResultOk, what + "accepted");
        pair.host.refused = kNoParamId;
        const auto gain = std::to_string(gain_id);
        const auto edits = "b" + gain + " e" + gain + " ";
        require(pair.host.gestures == (hand_back ? edits : "( " + edits + ") "),
                what + "the host saw " + pair.host.gestures);
        pair.host.automate(gain_id, normalized_gain(-3));
        for (int i = 0; i < 6; ++i)
            for (const float v : host_level(pair, i >= 3))
                require(std::abs(v - before) < before * 1e-5f, what + "a sample played " +
                                                                   std::to_string(v) + ", not " +
                                                                   std::to_string(before));
        pair.settle();
        const auto failed = judge(pair, m);
        require(failed.empty(), what + (failed.empty() ? "" : failed.front()));
    }
    // What the host does before the Gain edit returns is newer than the
    // choice: a Gain it plays stays, and a project it restores plays as saved.
    for (const auto connection : {Connection::direct, Connection::delaying})
        for (const int during : {0, 1, 2, 3}) {
            const std::string what =
                std::string("Manual from the window, during the Gain edit ") +
                std::array{"a louder Gain", "a quieter Gain", "a project at Manual",
                           "a project at Clip-safe"}[static_cast<std::size_t>(during)] +
                (connection == Connection::direct ? ": " : ", delayed: ");
            Pair pair(connection);
            Model m{40, settings_of(-3, 1, 0, GainMode::no_clipping), false};
            pair.start(m);
            pair.settle();
            m.settings = std::array{
                settings_of(-10, 1, 0, GainMode::set), settings_of(-50, 1, 0, GainMode::set),
                settings_of(-60, 1, 0, GainMode::set),
                settings_of(-5, 1, 0, GainMode::no_clipping)}[static_cast<std::size_t>(during)];
            pair.host.during_gain_edit = [&] {
                if (during < 2) {
                    pair.host.automate(gain_id, normalized_gain(m.settings.gain_db));
                    pair.play();
                } else {
                    require(pair.restore(state_with(rate, m.tap, m.settings, false), false, false),
                            what + "not restored");
                }
            };
            const auto result = pair.c.manual_from_window(-32);
            require((result == kResultOk) == (during < 2),
                    what + "answered " + std::to_string(result));
            pair.settle();
            const auto failed = judge(pair, m);
            require(failed.empty(), what + (failed.empty() ? "" : failed.front()));
        }
    // Chosen while the halves are apart, both wait for the next pairing.
    {
        Pair pair(Connection::direct);
        Model m{40, settings_of(-3, 1, 0, GainMode::no_clipping), false};
        pair.start(m);
        pair.settle();
        pair.p.disconnect(&pair.c);
        pair.c.disconnect(&pair.p);
        require(pair.c.manual_from_window(-32) == kResultOk &&
                    gain_mode(pair.c.getParamNormalized(gain_mode_id)) == GainMode::set,
                "Manual from the window while unpaired: refused");
        require(pair.p.connect(&pair.c) == kResultOk && pair.c.connect(&pair.p) == kResultOk,
                "Manual from the window: connected again");
        m.settings = settings_of(-32, 1, 0, GainMode::set);
        pair.settle();
        const auto failed = judge(pair, m);
        require(failed.empty(),
                "Manual from the window while unpaired: " + (failed.empty() ? "" : failed.front()));
    }
    // The same where the halves are apart and only the controller is restored.
    {
        Pair pair(Connection::direct);
        pair.start({40, settings_of(-3, 1, 0, GainMode::estimate), false});
        pair.settle();
        pair.p.disconnect(&pair.c);
        pair.c.disconnect(&pair.p);
        pair.host.during_gain_edit = [&] {
            const auto stream = stream_of(
                state_with(rate, 40, settings_of(-5, 1, 0, GainMode::no_clipping), false));
            require(pair.c.setComponentState(stream.get()) == kResultOk,
                    "Manual from the window while unpaired: not restored");
        };
        require(pair.c.manual_from_window(-32) != kResultOk &&
                    gain_mode(pair.c.getParamNormalized(gain_mode_id)) == GainMode::no_clipping &&
                    pair.c.getParamNormalized(gain_id) == normalized_gain(-5),
                "Manual from the window while unpaired: a restore during the Gain edit lost");
        require(pair.p.connect(&pair.c) == kResultOk && pair.c.connect(&pair.p) == kResultOk,
                "Manual from the window: connected again after a restore");
    }
    // The host's own menu leaves Gain alone.
    Pair pair(Connection::direct);
    Model m{40, settings_of(-3, 1, 0, GainMode::no_clipping), false};
    pair.start(m);
    pair.c.setParamNormalized(gain_mode_id, normalized_gain_mode(GainMode::set));
    pair.host.values[gain_mode_id] = normalized_gain_mode(GainMode::set);
    m.settings.gain_mode = GainMode::set;
    pair.settle();
    const auto failed = judge(pair, m);
    require(failed.empty(), "Manual from the host: " + (failed.empty() ? "" : failed.front()));
}
// EDGE-14: Match loudness ticked in the window sets Manual and 0 dB with it, and
// cleared leaves what it added in Gain. No block between plays another level,
// although the host has not passed the new Gain on yet, and the host is told of
// one step.
void match_from_window() {
    for (const auto connection : {Connection::direct, Connection::delaying})
        for (const bool hand_back : {false, true}) {
            const std::string what = std::string("Match loudness from the window") +
                                     (hand_back ? ", handed back: " : ": ");
            Pair pair(connection, kRealtime, hand_back);
            Model m{40, settings_of(-20, 1, 0, GainMode::set), false};
            pair.start(m);
            pair.settle();
            const std::vector<float> ones(block, 1.f);
            const auto level = [&](bool passes_edits) {
                return process(pair.p, passes_edits ? &pair.host.pending : nullptr, ones);
            };
            for (int i = 0; i < 4; ++i)
                level(true);
            const float first = level(true).back();
            // One tap is matched at one: ticked, the level goes there from 4
            // and nowhere else; cleared, it stays.
            for (const bool on : {true, false, true}) {
                const auto report = pair.c.report();
                require(report.has_value(), what + "no report");
                m.settings =
                    convolver::with_match_loudness(m.settings, report->reverb.match_gain, on);
                require(on ? m.settings.gain_db == 0 : std::abs(m.settings.gain_db + 32.04) < .01,
                        what + "Gain " + std::to_string(m.settings.gain_db));
                const float before = level(true).back();
                pair.host.gestures.clear();
                require(pair.c.manual_from_window(m.settings.gain_db, on) == kResultOk,
                        what + "refused");
                std::string edits;
                for (const auto id : {gain_id, gain_mode_id, match_loudness_id})
                    edits.append("b")
                        .append(std::to_string(id))
                        .append(" e")
                        .append(std::to_string(id))
                        .append(" ");
                require(pair.host.gestures == (hand_back ? edits : "( " + edits + ") "),
                        what + "the host saw " + pair.host.gestures);
                const auto [low, high] = std::minmax({before, 1.f}); // By value.
                std::vector<float> played;
                for (int i = 0; i < 6; ++i)
                    for (const float v : played = level(i >= 3))
                        require(v > low - 1e-5f && v < high + 1e-5f,
                                what + "a sample played " + std::to_string(v) + ", from " +
                                    std::to_string(before));
                require(std::abs(played.back() - 1) < 1e-5f && first > 3.9f,
                        what + "played " + std::to_string(played.back()) + " after " +
                            std::to_string(first));
                pair.settle();
                const auto failed = judge(pair, m);
                require(failed.empty(), what + (failed.empty() ? "" : failed.front()));
            }
        }
    // Chosen while the halves are apart, all three wait for the next pairing.
    Pair pair(Connection::direct);
    Model m{40, settings_of(-3, 1, 0, GainMode::no_clipping), false};
    pair.start(m);
    pair.settle();
    pair.p.disconnect(&pair.c);
    pair.c.disconnect(&pair.p);
    require(pair.c.manual_from_window(0, true) == kResultOk, "Match loudness while unpaired");
    require(pair.p.connect(&pair.c) == kResultOk && pair.c.connect(&pair.p) == kResultOk,
            "Match loudness: connected again");
    m.settings = settings_of(0, 1, 0, GainMode::set);
    m.settings.match_loudness = true;
    pair.settle();
    const auto failed = judge(pair, m);
    require(failed.empty(),
            "Match loudness while unpaired: " + (failed.empty() ? "" : failed.front()));
}
// PLUG-119: a file chosen in the window that is far too loud for the default
// Gain turns Gain mode to Estimated, and the host's parameter with it.
void loud_file_from_window(const std::filesystem::path& folder) {
    constexpr float loud = 100;
    const auto file = folder / "loud.vstpreset";
    {
        auto state = state_with(rate, loud, HostSettings{}, false);
        state.settings.reset();
        const auto bytes = convolver::presets::vst3_preset(state);
        std::ofstream out(file, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
    }
    const auto check = [](Pair& pair, const Model& m, const std::string& what) {
        pair.settle();
        const auto failed = judge(pair, m);
        require(failed.empty(),
                "loud file, " + what + ": " + (failed.empty() ? "" : failed.front()));
    };
    for (const auto connection : {Connection::direct, Connection::delaying})
        for (const bool hand_back : {false, true}) {
            Pair pair(connection, kRealtime, hand_back);
            pair.start(initial);
            pair.settle();
            pair.host.gestures.clear();
            require(pair.c.load_file(file.string()), "loud file: refused");
            const auto id = std::to_string(gain_mode_id);
            require(pair.host.gestures.find("b" + id + " e" + id + " ") == 0,
                    "loud file: the host was not told of Gain mode: " + pair.host.gestures);
            Model m{loud, settings_of(0, 1, 0, GainMode::estimate), false};
            const auto report = pair.c.report();
            require(report &&
                        report->gain_note.find("Set to Auto: this filter would play about") == 0,
                    "loud file: the note says " + (report ? report->gain_note : std::string()));
            check(pair, m, "chosen");
            // Manual and 0 dB, then Reload: the user's choice stands.
            pair.c.setParamNormalized(gain_mode_id, normalized_gain_mode(GainMode::set));
            pair.host.values[gain_mode_id] = normalized_gain_mode(GainMode::set);
            require(pair.c.load_file(file.string(), convolver::FileLoad::reload),
                    "loud file: reload refused");
            m.settings.gain_mode = GainMode::set;
            require(pair.c.report()->gain_note.empty(), "loud file: a note in Manual");
            check(pair, m, "read again");
        }
    // A Gain just set, which has not reached the processor yet, stands.
    Pair pair(Connection::direct);
    pair.start(initial);
    require(pair.c.edit_from_window(gain_id, normalized_gain(-50)) == kResultOk &&
                pair.p.settings().gain_db == 0,
            "loud file: the edit reached the processor at once");
    require(pair.c.load_file(file.string()), "loud file: refused after an edit");
    check(pair, {loud, settings_of(-50, 1, 0, GainMode::set), false}, "after an edit of Gain");
    // A project or the host's preset plays as it was saved.
    Pair restored(Connection::direct);
    restored.start(initial);
    const Model saved{loud, HostSettings{}, false};
    restored.restore(state_with(rate, loud, saved.settings, false), false, false);
    check(restored, saved, "restored");
}

} // namespace

int main(int argc, char** argv) {
    convolver::test_log::use_test_log("convolver-vst3-sync.log");
    std::size_t random_count = 300, max_length = 5;
    std::uint32_t seed = 1;
    std::optional<std::filesystem::path> tsv;
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string_view flag = argv[i];
        if (flag == "--random")
            random_count = std::stoul(argv[i + 1]);
        else if (flag == "--seed")
            seed = static_cast<std::uint32_t>(std::stoul(argv[i + 1]));
        else if (flag == "--length")
            max_length = std::max<std::size_t>(3, std::stoul(argv[i + 1]));
        else if (flag == "--tsv")
            tsv = argv[i + 1];
    }
    const auto folder = ::convolver::test::create_temp_folder("convolver-vst3-sync");
    const auto preset = folder / "W.vstpreset";
    {
        const auto bytes = convolver::presets::vst3_preset(
            state_with(rate, preset_w.tap, preset_w.settings, preset_w.bypass));
        std::ofstream out(preset, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
    }
    const auto bare_preset = folder / "F.vstpreset";
    {
        auto state = state_with(rate, preset_f_tap, HostSettings{}, false, preset_f_at);
        state.settings.reset();
        const auto bytes = convolver::presets::vst3_preset(state);
        std::ofstream out(bare_preset, std::ios::binary);
        out.write(reinterpret_cast<const char*>(bytes.data()),
                  static_cast<std::streamsize>(bytes.size()));
    }
    const Files files{preset, bare_preset, (folder / "missing.cfg").string()};

    Failures failures;
    std::size_t runs = 0, failed_runs = 0;
    std::ofstream table;
    if (tsv) {
        table.open(*tsv);
        table << "sequence\tresult\n";
    }
    const auto judged = [](std::string_view steps, const Variant& v) {
        // Late automation over an accepted restore: the host's mistake.
        return v.flush || steps.find_first_of("RQ") == std::string_view::npos;
    };
    const auto one = [&](std::string_view steps, const Variant& v) {
        if (!judged(steps, v))
            return;
        const auto how = describe(v, steps);
        std::vector<std::string> failed;
        try {
            failed = run(steps, v, files);
        } catch (const std::exception& e) {
            failed = {std::string("exception (") + e.what() + ")"};
        }
        ++runs;
        if (!failed.empty()) {
            ++failed_runs;
            for (const auto& f : failed)
                failures.add(f.substr(0, f.find(" (")), how + ": " + f);
        }
        if (table.is_open()) {
            std::string result = failed.empty() ? "pass" : "";
            for (const auto& f : failed)
                result += (result.empty() ? "" : "; ") + f;
            table << how << '\t' << result << '\n';
        }
    };
    // Every sequence of one and two steps, in every variant.
    for (std::size_t length = 1; length <= 2; ++length) {
        const auto variants = every_variant(length);
        std::string steps(length, ' ');
        std::size_t combinations = 1;
        for (std::size_t i = 0; i < length; ++i)
            combinations *= alphabet.size();
        for (std::size_t n = 0; n < combinations; ++n) {
            for (std::size_t i = 0, t = n; i < length; ++i, t /= alphabet.size())
                steps[i] = alphabet[t % alphabet.size()];
            for (const auto& v : variants)
                one(steps, v);
        }
    }
    // Seeded random longer sequences, each in a random variant.
    std::mt19937 random(seed);
    for (std::size_t n = 0; n < random_count; ++n) {
        const auto length = 3 + random() % (max_length - 2);
        std::string steps;
        for (std::size_t i = 0; i < length; ++i)
            steps += random_alphabet[random() % random_alphabet.size()];
        const auto variants = every_variant(1);
        auto v = variants[random() % variants.size()];
        // Late automation over an accepted restore is not judged (`one`):
        // draw again, so that every sequence counted here is run.
        while (!judged(steps, v))
            v = variants[random() % variants.size()];
        if (v.connection == Connection::delaying)
            for (std::size_t i = 1; i < length; ++i)
                v.after.push_back(static_cast<Delivery>(random() % 4));
        v.hand_back = random() % 4 == 0;
        one(steps, v);
    }
    // The earlier rows, in every variant: a delaying proxy delivers nothing
    // between steps, or both queues after each; each with both hosts.
    for (const auto steps : earlier_rows)
        for (auto v : every_variant(1))
            for (const bool hand_back : {false, true}) {
                v.hand_back = hand_back;
                one(steps, v);
                if (v.connection == Connection::delaying) {
                    auto both = v;
                    both.after.assign(steps.size() - 1, both_queues);
                    one(steps, both);
                }
            }
    // The named cases.
    const std::pair<const char*, std::function<void()>> cases[] = {
        {"two_instances", [&] { two_instances(preset); }},
        {"headless_processor", headless_processor},
        {"offline_restore", offline_restore},
        {"save_before_delivery", save_before_delivery},
        {"choice_before_pairing", choice_before_pairing},
        {"float_host", float_host},
        {"manual_from_window", manual_from_window},
        {"match_from_window", match_from_window},
        {"loud_file_from_window", [&] { loud_file_from_window(folder); }},
        {"bypass_status", bypass_status},
    };
    std::size_t failed_cases = 0;
    for (const auto& [name, test] : cases) {
        try {
            test();
            std::cout << "PASS " << name << '\n';
        } catch (const std::exception& e) {
            ++failed_cases;
            std::cout << "FAIL " << name << ": " << e.what() << '\n';
        }
    }
    std::filesystem::remove_all(folder);
    std::cout << runs << " sequences, " << failed_runs << " failed (seed " << seed << ")\n";
    for (const auto& [check, count] : failures.counts)
        std::cout << "  " << check << ": " << count << '\n';
    for (const auto& example : failures.examples)
        std::cout << "  - " << example << '\n';
    return failed_runs || failed_cases ? 1 : 0;
}
