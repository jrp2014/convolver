// SPDX-License-Identifier: GPL-2.0-or-later
// Audio Unit specifics that the shared PLUG-2 harness does not cover: channel
// capabilities and formats, latency and tail in seconds with change
// notifications, ClassInfo contents and .aupreset loading, foreign and
// malformed presets, bypass as a property, the output silence flag, and no
// allocation while rendering.
#include "../native/cases.hpp"
#include "../native/require.hpp"
#include "../native/riff_wave.hpp"
#include "../native/temp_path.hpp"
#include "../plugins/wide_filter.hpp"
#include "au/au_host.hpp"
#include "host_log.hpp"
#include "host_report.hpp"
#include "host_report_codec.hpp"
#include "response_codec.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <csignal>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <future>
#include <initializer_list>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <mutex>
#include <new>
#include <optional>
#include <pthread.h>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {
// Allocations are counted only on a thread that sets `counting`, so the
// unit's own Latency queue (a Latency change) is not counted with a render.
thread_local bool counting = false;
std::atomic<std::size_t> allocations{0};
// When positive, the allocation that brings it to 0 fails, on a thread that
// has not set `never_fail` (the test's own) while it runs the Latency work's
// locked part (`in_latency_work`, set by the start and locked hooks in
// main()). Only there: after it, the work logs and notifies through
// AudioToolbox, which allocates now and then, and a failure forced in
// Apple's code, or on another of its threads, most likely ended the test
// once with an uncaught std::bad_alloc (FFT-7's first PFFFT run, 28
// November 2026; the re-run passed).
std::atomic<int> fail_countdown{0};
thread_local bool never_fail = false;
thread_local bool in_latency_work = false;
} // namespace
void* operator new(std::size_t n) {
    if (counting)
        allocations.fetch_add(1, std::memory_order_relaxed);
    if (in_latency_work && !never_fail && fail_countdown.load(std::memory_order_relaxed) > 0 &&
        fail_countdown.fetch_sub(1) == 1)
        throw std::bad_alloc();
    if (auto p = std::malloc(n ? n : 1))
        return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t n) {
    return ::operator new(n);
}
void operator delete(void* p) noexcept {
    std::free(p);
}
void operator delete[](void* p) noexcept {
    std::free(p);
}
void operator delete(void* p, std::size_t) noexcept {
    std::free(p);
}
void operator delete[](void* p, std::size_t) noexcept {
    std::free(p);
}

using namespace convolver;
using au_test::check;
using au_test::parameter;
using au_test::set_parameter;
using au_test::status_value;
using au_test::Unit;

// Defined with the parameter tests below.
std::string status_text(Unit& unit);

namespace {
using ::convolver::test::require;

// Two inputs to six outputs, a distinct response on every route, as a crossover.
Configuration crossover(int rate) {
    Configuration c{rate, 2, 6, 0, {}, {}, {}};
    for (std::size_t o = 0; o < 6; ++o) {
        std::vector<float> taps(300 + 40 * o);
        for (std::size_t t = 0; t < taps.size(); ++t)
            taps[t] = static_cast<float>(
                std::sin(0.01 * static_cast<double>(t + 1) * static_cast<double>(o + 1)) /
                static_cast<double>(t + 1));
        c.paths.push_back({taps, {{o % 2, 1}}, {{o, 1}}});
    }
    return c;
}
Configuration stereo(int rate, std::size_t length = 1000) {
    Configuration c{rate, 2, 2, 0, {}, {}, {}};
    for (std::size_t ch = 0; ch < 2; ++ch) {
        std::vector<float> taps(length);
        for (std::size_t t = 0; t < taps.size(); ++t)
            taps[t] =
                static_cast<float>(std::exp(-0.01 * static_cast<double>(t)) * (ch ? -0.5 : 0.5));
        c.paths.push_back({taps, {{ch, 1}}, {{ch, 1}}});
    }
    return c;
}
// More inputs than the unit takes: refused whatever the host's formats, where
// a well-formed filter for another rate or layout is kept (PLUG-84).
Configuration too_wide(int rate) {
    auto c = stereo(rate);
    c.input_channels = au::max_channels + 1;
    return c;
}
HostState state_of(const Configuration& c) {
    HostState s;
    s.configuration = c;
    return s;
}

// Planar buffers for one channel layout.
struct Buffers {
    std::vector<std::vector<float>> in, out;
    std::vector<const float*> ins;
    std::vector<float*> outs;
    Buffers(std::size_t inputs, std::size_t outputs, std::size_t frames)
        : in(inputs, std::vector<float>(frames)), out(outputs, std::vector<float>(frames)) {
        for (auto& b : in)
            ins.push_back(b.data());
        for (auto& b : out)
            outs.push_back(b.data());
    }
    void noise(std::uint32_t& seed) {
        for (auto& b : in)
            for (auto& v : b) {
                seed = seed * 1664525U + 1013904223U;
                v = static_cast<float>(seed >> 8) / 16777216.f - .5f;
            }
    }
    void silence() {
        for (auto& b : in)
            std::fill(b.begin(), b.end(), 0.f);
    }
    bool output_silent() const {
        for (auto& b : out)
            for (auto v : b)
                if (v != 0)
                    return false;
        return true;
    }
};

OSStatus render(Unit& unit, Buffers& b, UInt32 frames, bool silent_input, bool& silent_output) {
    return unit.render(b.ins, b.outs, frames, silent_input, silent_output);
}

void channel_capabilities() {
    Unit unit;
    UInt32 size = 0;
    Boolean writable = false;
    check(AudioUnitGetPropertyInfo(unit.get(), kAudioUnitProperty_SupportedNumChannels,
                                   kAudioUnitScope_Global, 0, &size, &writable),
          "SupportedNumChannels size");
    std::vector<AUChannelInfo> infos(size / sizeof(AUChannelInfo));
    check(AudioUnitGetProperty(unit.get(), kAudioUnitProperty_SupportedNumChannels,
                               kAudioUnitScope_Global, 0, infos.data(), &size),
          "SupportedNumChannels");
    const auto lo = identity::min_channels, hi = identity::max_channels;
    const auto expected = identity::unequal_counts ? (hi - lo + 1) * (hi - lo + 1) : hi - lo + 1;
    require(static_cast<int>(infos.size()) == expected,
            "SupportedNumChannels lists " + std::to_string(infos.size()) + " pairs, expected " +
                std::to_string(expected));
    bool crossover_listed = false;
    for (auto& i : infos) {
        require(i.inChannels >= lo && i.inChannels <= hi && i.outChannels >= lo &&
                    i.outChannels <= hi,
                "a channel pair outside the registry's range");
        crossover_listed = crossover_listed || (i.inChannels == 2 && i.outChannels == 6);
    }
    require(crossover_listed, "2 to 6 channels is not offered");

    // Formats the plug-in cannot take are refused when the host proposes them.
    auto oversized = au_test::format(48000, 17);
    require(AudioUnitSetProperty(unit.get(), kAudioUnitProperty_StreamFormat,
                                 kAudioUnitScope_Output, 0, &oversized, sizeof oversized) != noErr,
            "17 channels accepted");
    auto fractional = au_test::format(44100.5, 2);
    require(AudioUnitSetProperty(unit.get(), kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input,
                                 0, &fractional, sizeof fractional) != noErr,
            "a fractional sample rate accepted");
    auto interleaved = au_test::format(48000, 2);
    interleaved.mFormatFlags &= ~kAudioFormatFlagIsNonInterleaved;
    interleaved.mBytesPerFrame = interleaved.mBytesPerPacket = 2 * sizeof(float);
    require(AudioUnitSetProperty(unit.get(), kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input,
                                 0, &interleaved, sizeof interleaved) != noErr,
            "interleaved stereo accepted");
    // Restore the saved ClassInfo in a fresh instance before rendering all outputs.
    for (UInt32 channels : {12U, 16U}) {
        Unit source, wide;
        check(source.configure(48000, channels, channels, 512), "wide source formats");
        check(source.load(convolver::test::wide_filter(channels)), "load wide filter");
        check(wide.configure(48000, channels, channels, 512), "wide formats");
        const auto saved = source.class_info_now();
        const auto status = wide.restore(saved);
        CFRelease(saved);
        check(status, "restore wide filter");
        check(wide.initialize(), "wide initialization");
        Buffers audio(channels, channels, 512);
        for (UInt32 c = 0; c < channels; ++c)
            audio.in[c][0] = static_cast<float>(c + 1) / 16;
        bool silent = false;
        check(render(wide, audio, 512, false, silent), "wide render");
        for (UInt32 c = 0; c < channels; ++c)
            convolver::test::check_wide_output(audio.out[c], c, channels);
    }
    // Different input and output rates: Convolver does not resample.
    auto in = au_test::format(44100, 2), out = au_test::format(48000, 2);
    check(AudioUnitSetProperty(unit.get(), kAudioUnitProperty_StreamFormat, kAudioUnitScope_Input,
                               0, &in, sizeof in),
          "input format");
    check(AudioUnitSetProperty(unit.get(), kAudioUnitProperty_StreamFormat, kAudioUnitScope_Output,
                               0, &out, sizeof out),
          "output format");
    require(unit.initialize() != noErr, "initialized with different input and output rates");
    // 2 to 6 initializes and renders.
    check(unit.configure(48000, 2, 6, 512), "2 to 6 formats");
    check(unit.initialize(), "2 to 6 initialization");
    Buffers b(2, 6, 512);
    std::uint32_t seed = 1;
    b.noise(seed);
    bool silent = false;
    check(render(unit, b, 512, false, silent), "2 to 6 render");
    // An empty instance with unequal counts plays silence (shared adapter contract).
    require(b.output_silent(), "an empty 2 to 6 instance is not silent");
}

// Counts property notifications, and those that arrived off the main thread
// (AU-17: the unit sends its own on the main thread, which the test's main
// run loop serves; see run_main()).
struct Notifications {
    std::mutex lock;
    std::map<AudioUnitPropertyID, int> counts;
    int off_main = 0;
    static void listener(void* self, AudioUnit, AudioUnitPropertyID id, AudioUnitScope,
                         AudioUnitElement) {
        auto& n = *static_cast<Notifications*>(self);
        std::lock_guard guard(n.lock);
        ++n.counts[id];
        if (!pthread_main_np())
            ++n.off_main;
    }
    int of(AudioUnitPropertyID id) {
        std::lock_guard guard(lock);
        return counts[id];
    }
    int called_off_main() {
        std::lock_guard guard(lock);
        return off_main;
    }
    void clear() {
        std::lock_guard guard(lock);
        counts.clear();
    }
};

// Runs the main run loop for up to `seconds`, as a host's main thread does,
// which serves the main queue; returns whether it ran anything.
bool run_main(CFTimeInterval seconds) {
    return CFRunLoopRunInMode(kCFRunLoopDefaultMode, seconds, true) == kCFRunLoopRunHandledSource;
}

// Runs what the main queue holds now: the notices a unit has posted (AU-17).
void drain_main() {
    while (run_main(0.01)) {
    }
}

// Waits up to five seconds for `done`, as a host waits for a notification,
// running the main queue meanwhile.
template <class Done> bool eventually(Done done) {
    // By the clock: a run of the main loop can return at once.
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (std::chrono::steady_clock::now() < until) {
        if (done())
            return true;
        run_main(0.001);
    }
    return done();
}

// AU-14: each unit's Latency requests and finished runs, as the unit reports
// them (au::latency_progress_for_tests, set in main()). Fixed slots and a
// mutex, so that a report from a render callback never allocates; a slot is
// started afresh by a unit's first request, as a new unit may reuse a closed
// one's address. A new unit takes a settled slot; if every slot has work
// outstanding, one is reused and progress_lost makes every wait fail, so a
// lost record can never read as settled.
struct LatencyProgress {
    AudioComponentInstance unit = nullptr;
    std::uint64_t requested = 0, done = 0;
};
std::mutex progress_mutex;
std::array<LatencyProgress, 64> progress{};
std::size_t next_slot = 0;
bool progress_lost = false;
LatencyProgress* progress_of(AudioComponentInstance unit) { // Under progress_mutex.
    for (auto& p : progress)
        if (p.unit == unit)
            return &p;
    return nullptr;
}
LatencyProgress& free_slot() { // Under progress_mutex.
    for (std::size_t i = 0; i < progress.size(); ++i) {
        auto& p = progress[(next_slot + i) % progress.size()];
        if (p.done >= p.requested) {
            next_slot = (next_slot + i + 1) % progress.size();
            return p;
        }
    }
    progress_lost = true;
    auto& p = progress[next_slot];
    next_slot = (next_slot + 1) % progress.size();
    return p;
}
void record_progress(AudioComponentInstance unit, std::uint64_t requested,
                     std::uint64_t done) noexcept {
    std::lock_guard lock(progress_mutex);
    auto* p = progress_of(unit);
    if (!p || requested == 1) {
        if (!p)
            p = &free_slot();
        *p = {unit, 0, 0};
    }
    p->requested = std::max(p->requested, requested);
    p->done = std::max(p->done, done);
}
// Waits until a run of `unit`'s Latency work that saw every request made to
// it so far has finished, logged and posted its notices: a completion witness
// rather than a sleep. The default deadline only catches a deadlock.
bool latency_finished(const Unit& unit,
                      std::chrono::milliseconds deadline = std::chrono::seconds(10)) {
    const auto done = [&] {
        std::lock_guard lock(progress_mutex);
        require(!progress_lost, "more units had Latency work outstanding than there are "
                                "progress slots; enlarge them");
        const auto* p = progress_of(unit.get());
        return !p || p->done >= p->requested;
    };
    const auto until = std::chrono::steady_clock::now() + deadline;
    while (!done()) {
        if (std::chrono::steady_clock::now() > until)
            return false;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return true;
}

// As latency_finished, then runs the main queue, where the runs posted their
// notices (AU-17): once settled, the notification counts are final.
bool latency_settled(const Unit& unit,
                     std::chrono::milliseconds deadline = std::chrono::seconds(10)) {
    if (!latency_finished(unit, deadline))
        return false;
    drain_main();
    return true;
}

void timing_in_seconds() {
    Unit unit;
    Notifications seen;
    const std::array<AudioUnitPropertyID, 3> ids{kAudioUnitProperty_Latency,
                                                 kAudioUnitProperty_TailTime, au::report_property};
    for (const auto id : ids)
        check(AudioUnitAddPropertyListener(unit.get(), id, &Notifications::listener, &seen),
              "property listener");
    const auto filter = crossover(48000);
    const auto tail = configuration_tail_frames(filter);
    check(unit.configure(48000, 2, 6, 512), "formats");
    // 256 frames (index 3), so the rate visibly changes the seconds.
    check(AudioUnitSetParameter(unit.get(), au::latency_parameter, kAudioUnitScope_Global, 0, 3, 0),
          "set Latency");
    require(latency_settled(unit), "the Latency work for 256 frames did not finish");
    require(unit.seconds(kAudioUnitProperty_Latency) == 256.0 / 48000,
            "latency at 48 kHz is not 256 frames in seconds");
    check(unit.load(state_of(filter)), "load before initialization");
    require(seen.of(kAudioUnitProperty_TailTime) > 0, "no tail notification after a load");
    // AU-19 (jrp's review, 21 November 2026): uninitialized, a new Latency is
    // the one the next initialization uses, never "not in use yet", even
    // before the Latency work has run, and the window is told once it has.
    require(latency_settled(unit), "the Latency work the load woke did not finish");
    seen.clear(); // The load's notices.
    for (const auto index : {2, 3}) {
        set_parameter(unit, au::latency_parameter, static_cast<float>(index));
        require(status_text(unit).find("not in use yet") == std::string::npos,
                "Status uninitialized after a Latency change: " + status_text(unit));
        require(latency_settled(unit), "the Latency work did not finish uninitialized");
        require(status_text(unit).find("not in use yet") == std::string::npos,
                "Status uninitialized once the Latency work ran: " + status_text(unit));
        require(seen.of(au::report_property) > 0,
                "the window was not told of a Latency change uninitialized");
        seen.clear();
    }
    require(unit.seconds(kAudioUnitProperty_TailTime) == static_cast<double>(tail) / 48000,
            "tail before initialization is not the filter's tail in seconds");
    check(unit.initialize(), "initialization");
    require(unit.seconds(kAudioUnitProperty_TailTime) == static_cast<double>(tail) / 48000,
            "tail after initialization is not the filter's tail in seconds");
    // PLUG-39 step 6: a shorter filter keeps the longer tail while
    // initialized; uninitialized, nothing rings on, so the tail is the
    // accepted filter's.
    auto shorter = filter;
    for (auto& path : shorter.paths)
        path.impulse.resize(10);
    const auto short_tail = configuration_tail_frames(shorter);
    require(short_tail < tail, "the shorter filter's tail is not shorter");
    check(unit.load(state_of(shorter)), "load a shorter filter while initialized");
    require(unit.seconds(kAudioUnitProperty_TailTime) == static_cast<double>(tail) / 48000,
            "a shorter filter shortened the tail while initialized");
    unit.uninitialize();
    require(unit.seconds(kAudioUnitProperty_TailTime) == static_cast<double>(short_tail) / 48000,
            "the tail uninitialized is not the accepted filter's");
    seen.clear();
    // A new rate changes both values in seconds, and the host is told.
    check(unit.configure(96000, 2, 6, 512), "formats at 96 kHz");
    require(seen.of(kAudioUnitProperty_Latency) > 0 && seen.of(kAudioUnitProperty_TailTime) > 0,
            "no timing notifications after a sample-rate change");
    require(unit.seconds(kAudioUnitProperty_Latency) == 256.0 / 96000,
            "latency at 96 kHz is not 256 frames in seconds");
    // jrp's review, 21 November 2026: uninitialized, the tail is the 48 kHz
    // filter's own, so the host's new rate does not halve it, also after a
    // start at 96 kHz and a stop.
    require(unit.seconds(kAudioUnitProperty_TailTime) == static_cast<double>(short_tail) / 48000,
            "at 96 kHz the uninitialized tail is not the 48 kHz filter's in seconds");
    check(unit.initialize(), "initialization at 96 kHz");
    unit.uninitialize();
    require(unit.seconds(kAudioUnitProperty_TailTime) == static_cast<double>(short_tail) / 48000,
            "after a start at 96 kHz and a stop, the tail is not the 48 kHz filter's in seconds");
}

std::string string_value(CFDictionaryRef dict, const char* key) {
    const auto name = CFStringCreateWithCString(nullptr, key, kCFStringEncodingUTF8);
    const auto value = CFDictionaryGetValue(dict, name);
    CFRelease(name);
    if (!value || CFGetTypeID(value) != CFStringGetTypeID())
        return {};
    char text[256] = {};
    CFStringGetCString(static_cast<CFStringRef>(value), text, sizeof text, kCFStringEncodingUTF8);
    return text;
}
std::optional<SInt64> number_value(CFDictionaryRef dict, const char* key) {
    const auto name = CFStringCreateWithCString(nullptr, key, kCFStringEncodingUTF8);
    const auto value = CFDictionaryGetValue(dict, name);
    CFRelease(name);
    SInt64 n = 0;
    if (!value || CFGetTypeID(value) != CFNumberGetTypeID() ||
        !CFNumberGetValue(static_cast<CFNumberRef>(value), kCFNumberSInt64Type, &n))
        return std::nullopt;
    return n;
}

// Render the same noise through two units and require identical output.
void same_output(Unit& a, Unit& b, std::size_t inputs, std::size_t outputs) {
    Buffers x(inputs, outputs, 300), y(inputs, outputs, 300);
    std::uint32_t seed = 7;
    for (int block = 0; block < 20; ++block) {
        x.noise(seed);
        y.in = x.in;
        bool s = false;
        check(render(a, x, 300, false, s), "render");
        check(render(b, y, 300, false, s), "render");
        // Exact although both live at once (PERF-55): at Latency 0 the filter is too
        // short to use a block larger than the first, so neither is staggered.
        require(x.out == y.out, "restored unit sounds different from the original");
    }
}

void class_info() {
    const auto filter = stereo(48000);
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "formats");
    check(unit.load(state_of(filter), "Living room"), "loading a .aupreset dictionary");
    const auto plist = unit.class_info_now();
    const auto dict = static_cast<CFDictionaryRef>(plist);
    const auto d = au_test::description();
    require(number_value(dict, kAUPresetVersionKey) == 0, "ClassInfo version is not 0");
    require(number_value(dict, kAUPresetTypeKey) == static_cast<SInt32>(d.componentType) &&
                number_value(dict, kAUPresetSubtypeKey) ==
                    static_cast<SInt32>(d.componentSubType) &&
                number_value(dict, kAUPresetManufacturerKey) ==
                    static_cast<SInt32>(d.componentManufacturer),
            "ClassInfo does not carry the component's codes");
    require(string_value(dict, kAUPresetNameKey) == "Living room",
            "the preset name was not restored");
    CFRelease(plist);
    const auto saved = unit.saved();
    require(saved.configuration && !saved.failed && !saved.bypass,
            "ClassInfo does not hold the loaded filter");
    require(encode_host_state(saved) == encode_host_state(state_of(filter)),
            "ClassInfo's filter differs from the loaded one");

    // A host saving and restoring the project: ClassInfo into a new instance.
    Unit copy;
    check(copy.configure(48000, 2, 2, 512), "formats");
    const auto again = unit.class_info_now();
    check(copy.restore(again), "restoring ClassInfo");
    CFRelease(again);
    check(unit.initialize(), "initialization");
    check(copy.initialize(), "initialization");
    same_output(unit, copy, 2, 2);
}

void rejected_presets() {
    const auto filter = stereo(48000);
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "formats");
    check(unit.initialize(), "initialization");
    check(unit.load(state_of(filter)), "first filter");
    require(!unit.failure().present, "a valid first filter left a failure");
    // PLUG-8: what failed, which request, and whether the unit plays silence.
    // `request` 0: any request number.
    const auto recorded = [&](HostFailureKind kind, UInt64 request, bool silent, const char* what) {
        const auto f = unit.failure();
        require(f.present && f.kind == static_cast<UInt32>(kind) &&
                    (!request || f.request == request) && (f.silent != 0) == silent &&
                    f.problem[0] != 0,
                std::string(what) + " not recorded as its failure");
    };
    const auto keep = encode_host_state(state_of(filter));
    const auto still_kept = [&](const char* what) {
        require(encode_host_state(unit.saved()) == keep,
                std::string(what) + " replaced the running filter");
    };
    const auto modified = [&](auto&& change) {
        const auto original = au_test::class_info(state_of(stereo(48000, 50)));
        const auto copy =
            CFDictionaryCreateMutableCopy(nullptr, 0, static_cast<CFDictionaryRef>(original));
        CFRelease(original);
        change(copy);
        const auto status = unit.restore(copy);
        CFRelease(copy);
        return status;
    };
    const auto set_number = [](CFMutableDictionaryRef dict, const char* key, SInt32 value) {
        const auto name = CFStringCreateWithCString(nullptr, key, kCFStringEncodingUTF8);
        const auto number = CFNumberCreate(nullptr, kCFNumberSInt32Type, &value);
        CFDictionarySetValue(dict, name, number);
        CFRelease(number);
        CFRelease(name);
    };
    require(modified([&](CFMutableDictionaryRef d) {
                set_number(d, kAUPresetSubtypeKey, 0x41424344);
            }) != noErr,
            "another plug-in's preset accepted");
    still_kept("another plug-in's preset");
    recorded(HostFailureKind::state_unreadable, 2, false, "another plug-in's preset");
    // The state of one part of a multi-part instrument, not of the whole unit.
    require(modified([&](CFMutableDictionaryRef d) { set_number(d, kAUPresetPartKey, 0); }) !=
                noErr,
            "a part preset accepted");
    still_kept("a part preset");
    require(modified([&](CFMutableDictionaryRef d) { set_number(d, kAUPresetVersionKey, 1); }) !=
                noErr,
            "a preset of an unknown version accepted");
    still_kept("a preset of an unknown version");
    require(modified([&](CFMutableDictionaryRef d) {
                const auto key = au_test::state_key();
                CFDictionaryRemoveValue(d, key);
                CFRelease(key);
            }) != noErr,
            "a preset without convolver-state accepted");
    still_kept("a preset without convolver-state");
    require(modified([&](CFMutableDictionaryRef d) {
                const auto key = au_test::state_key();
                const UInt8 junk[] = {'C', 'N', 'V', 'S', 1, 0};
                const auto data = CFDataCreate(nullptr, junk, sizeof junk);
                CFDictionarySetValue(d, key, data);
                CFRelease(data);
                CFRelease(key);
            }) != noErr,
            "a truncated convolver-state accepted");
    still_kept("a truncated convolver-state");
    recorded(HostFailureKind::state_unreadable, 0, false, "a truncated convolver-state");
    require(modified([&](CFMutableDictionaryRef d) {
                const auto key = au_test::state_key();
                const UInt8 newer[] = {'C', 'N', 'V', 'S', 9, 0, 0, 0, 0, 0, 0, 0};
                const auto data = CFDataCreate(nullptr, newer, sizeof newer);
                CFDictionarySetValue(d, key, data);
                CFRelease(data);
                CFRelease(key);
            }) != noErr,
            "state from a newer Convolver accepted");
    still_kept("state from a newer Convolver");
    recorded(HostFailureKind::state_newer, 0, false, "state from a newer Convolver");
    // AUBase reads "data" (parameter values) without bounds checks; this unit
    // reads it itself with them, so a damaged one is harmless.
    require(modified([&](CFMutableDictionaryRef d) {
                const UInt8 junk[] = {0, 0, 0, 0, 0xff, 0xff, 0xff};
                const auto data = CFDataCreate(nullptr, junk, sizeof junk);
                CFDictionarySetValue(d, CFSTR(kAUPresetDataKey), data);
                CFRelease(data);
            }) == noErr,
            "a preset with unreadable parameter data rejected");
    require(encode_host_state(unit.saved()) == encode_host_state(state_of(stereo(48000, 50))),
            "the preset with unreadable parameter data did not load");
    require(!unit.failure().present, "a successful load did not clear the failure");
    // Not a dictionary at all.
    const auto text = CFSTR("not a preset");
    require(unit.restore(text) != noErr, "a string accepted as ClassInfo");

    // PLUG-42 (jrp, 21 November 2026): with nothing playing, a first filter
    // for another rate is kept rather than refused, silent with the reason,
    // and saved as the filter, so reopening the project still plays silence
    // at 48 kHz, and the filter plays once the host runs at its rate.
    Unit failed;
    check(failed.configure(48000, 2, 2, 512), "formats");
    check(failed.initialize(), "initialization");
    require(failed.load(state_of(stereo(44100))) == noErr,
            "a 44.1 kHz first filter refused at 48 kHz with nothing playing");
    {
        const auto f = failed.failure();
        require(f.present && f.kind == static_cast<UInt32>(HostFailureKind::sample_rate) &&
                    f.request == 1 && f.silent && f.sample_rate == 44100 &&
                    std::string(f.problem).find("44100 Hz") != std::string::npos,
                "a kept first load not recorded as a sample-rate failure");
    }
    const auto saved = failed.saved();
    require(!saved.failed && saved.configuration && saved.configuration->sample_rate == 44100,
            "a kept first load was not saved as the filter");
    Unit reopened;
    check(reopened.configure(48000, 2, 2, 512), "formats");
    check(reopened.load(saved), "restoring a kept first load");
    check(reopened.initialize(), "initialization");
    require(reopened.failure().present &&
                reopened.failure().kind == static_cast<UInt32>(HostFailureKind::sample_rate) &&
                reopened.failure().silent,
            "a reopened kept load not recorded as a sample-rate failure");
    Buffers b(2, 2, 512);
    std::uint32_t seed = 3;
    b.noise(seed);
    bool silent = false;
    check(render(reopened, b, 512, false, silent), "render");
    require(b.output_silent(), "a reopened kept load is not silent at 48 kHz");
}

void bypass_property() {
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "formats");
    check(unit.load(state_of(stereo(48000))), "load");
    require(!unit.bypass(), "a new unit is bypassed");
    unit.set_bypass(true);
    require(unit.bypass(), "bypass does not read back");
    // The host owns bypass in Audio Units: ClassInfo does not record it, and
    // restoring a preset (even one whose state says bypassed) leaves it alone.
    require(!unit.saved().bypass, "bypass was saved in ClassInfo");
    auto bypassed = state_of(stereo(48000));
    bypassed.bypass = true;
    unit.set_bypass(false);
    check(unit.load(bypassed), "load a state that says bypassed");
    require(!unit.bypass(), "restoring a preset switched bypass on");
    unit.set_bypass(true);
    check(unit.load(state_of(stereo(48000))), "load a state that says not bypassed");
    require(unit.bypass(), "restoring a preset switched bypass off");
    unit.set_bypass(false);
    check(unit.initialize(), "initialization");
    // Filtered and dry signals are crossfaded with weights that sum to one, so
    // no output can exceed the larger of the filter's gain bound (the sum of
    // its absolute taps, times the input's peak of 0.5) and the dry peak.
    float bound = 0.5f;
    for (const auto& path : stereo(48000).paths) {
        double sum = 0;
        for (auto tap : path.impulse)
            sum += std::abs(tap);
        bound = std::max(bound, static_cast<float>(0.5 * sum));
    }
    bound *= 1.001f;
    // Hosts switch bypass from their own threads while audio runs.
    std::atomic<bool> done{false};
    std::thread toggler([&] {
        for (int i = 0; !done.load(); ++i) {
            unit.set_bypass(i % 2 == 0);
            std::this_thread::yield();
        }
    });
    Buffers b(2, 2, 256);
    std::uint32_t seed = 11;
    try {
        for (int block = 0; block < 400; ++block) {
            b.noise(seed);
            bool silent = false;
            check(render(unit, b, 256, false, silent), "render while bypass changes");
            for (auto& channel : b.out)
                for (auto v : channel)
                    require(std::isfinite(v) && std::abs(v) <= bound,
                            "bypass switching broke the output");
        }
    } catch (...) {
        done = true;
        toggler.join();
        throw;
    }
    done = true;
    toggler.join();
}

// The output is flagged silent only once the filter's tail has drained.
void silence_flag() {
    const auto filter = stereo(48000, 2000);
    const auto tail = configuration_tail_frames(filter);
    Unit unit;
    check(unit.configure(48000, 2, 2, 256), "formats");
    check(unit.load(state_of(filter)), "load");
    check(unit.initialize(), "initialization");
    Buffers b(2, 2, 256);
    std::uint32_t seed = 5;
    b.noise(seed);
    bool silent = true;
    check(render(unit, b, 256, false, silent), "render");
    require(!silent, "output with signal flagged silent");
    b.silence();
    std::size_t frames = 0;
    for (; frames < tail + 4 * 256; frames += 256) {
        check(render(unit, b, 256, true, silent), "render");
        if (silent) {
            require(b.output_silent(), "output flagged silent but not silent");
            break;
        }
    }
    require(silent, "silent input never gave a silent output flag");
    require(frames + 256 >= tail, "the output was flagged silent before the tail drained");
}

void no_allocation_while_rendering() {
    Unit unit;
    check(unit.configure(48000, 2, 6, 512), "formats");
    check(unit.load(state_of(crossover(48000))), "load");
    check(unit.initialize(), "initialization");
    Buffers b(2, 6, 512);
    std::uint32_t seed = 9;
    bool silent = false;
    for (int block = 0; block < 4; ++block) { // Warm up.
        b.noise(seed);
        check(render(unit, b, 512, false, silent), "render");
    }
    unit.set_bypass(true);
    unit.reset();
    allocations = 0;
    counting = true;
    OSStatus status = noErr;
    for (int block = 0; block < 50 && status == noErr; ++block) {
        b.noise(seed);
        status = render(unit, b, block % 2 ? 512 : 61, false, silent);
    }
    counting = false;
    check(status, "render");
    require(allocations == 0,
            std::to_string(allocations.load()) + " C++ allocations while rendering");
}

// JUCE hosts initialize and uninitialize at the default 44.1 kHz to try a
// channel layout, then restore the project, then prepare at its real rate.
// The probe must not make a 48 kHz project's filter a failed first load.
void layout_probe_before_restore() {
    const auto filter = crossover(48000);
    Unit unit;
    check(unit.configure(44100, 2, 6, 512), "probe formats");
    check(unit.initialize(), "probe initialization");
    unit.uninitialize();
    check(unit.load(state_of(filter)), "restoring a 48 kHz project after a 44.1 kHz probe");
    check(unit.configure(48000, 2, 6, 512), "formats");
    check(unit.initialize(), "initialization");
    Buffers b(2, 6, 512);
    std::uint32_t seed = 13;
    b.noise(seed);
    bool silent = false;
    check(render(unit, b, 512, false, silent), "render");
    require(!b.output_silent(), "a layout probe turned the project's filter into a failed load");
    require(unit.saved().configuration.has_value(), "the project's filter was not kept");

    // PLUG-84 (jrp, 6 December 2026): after audio has rendered too, a
    // restore that does not fit the formats is kept, judged at once, and
    // saved; only state the unit can never take is refused, keeping the
    // filter. (This retires jrp's zero-frame probe case of 21 November 2026:
    // what audio rendered no longer decides whether a restore is refused.)
    unit.uninitialize();
    require(unit.load(state_of(crossover(44100))) == noErr,
            "a 44.1 kHz filter refused after rendering at 48 kHz");
    require(encode_host_state(unit.saved()) == encode_host_state(state_of(crossover(44100))),
            "the kept 44.1 kHz restore is not the saved state");
    require(unit.failure().present &&
                unit.failure().kind == static_cast<UInt32>(HostFailureKind::sample_rate),
            "the kept 44.1 kHz restore was not judged against the 48 kHz formats");
    check(unit.load(state_of(filter)), "restoring the 48 kHz project again");
    require(unit.load(state_of(too_wide(48000))) != noErr, "a 17-input filter accepted");
    require(encode_host_state(unit.saved()) == encode_host_state(state_of(filter)),
            "a rejected restore replaced the filter");
}

// PLUG-8: a processor that cannot be built at initialization is recorded as an
// activation failure, and the unit refuses to initialize.
void failed_initialization() {
    Unit unit;
    const UInt32 too_many = (1U << 20) + 1; // More frames per slice than HostProcessor takes.
    check(unit.configure(48000, 2, 2, too_many), "formats with too many frames per slice");
    require(unit.initialize() == kAudioUnitErr_FailedInitialization,
            "initialized with more frames per slice than the processor takes");
    const auto f = unit.failure();
    require(f.present && f.kind == static_cast<UInt32>(HostFailureKind::activation) && f.silent &&
                f.request == 0 &&
                std::string(f.problem).find("could not be started") != std::string::npos,
            "a failed initialization was not recorded as an activation failure");
}

// The Convolver log, a file of this test's own in the build folder (au.bundle
// and au.harness share another), set once in main() (CI-22, CI-27).
std::filesystem::path process_log;

// PLUG-39 step 4: with bypass on, the log lines say what bypass plays, not
// the filter: a refused replacement and the start line (Initialize).
void bypassed_log_lines() {
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "formats");
    check(unit.initialize(), "initialization");
    check(unit.load(state_of(stereo(48000))), "filter");
    unit.set_bypass(true);
    const au_test::LogSince log(process_log);
    // PLUG-84: refused for itself (more inputs than the unit takes), since a
    // wrong-rate one would be kept.
    require(unit.load(state_of(too_wide(48000))) != noErr, "a 17-input filter accepted");
    require(log.text().find("the previous filter is kept (bypass is on)") != std::string::npos &&
                log.text().find("keeps playing") == std::string::npos,
            "a refused replacement while bypassed is logged as playing: " + log.text());
    unit.uninitialize();
    check(unit.initialize(), "second initialization");
    require(log.text().find("Bypass is on: the input plays unfiltered. Loaded: ") !=
                std::string::npos,
            "a start while bypassed is logged as playing the filter: " + log.text());
}

// CI-27: tests/au/log_evidence_tests.py runs this to check that the log
// survives an abrupt end. One load writes a line (each line is written and
// closed at once), then the process ends without any of its own clean-up:
// "abort" as a sanitizer report or failed assertion does, "kill" as a
// forced end does.
int log_then_end(const std::string& how) {
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "formats");
    check(unit.load(state_of(stereo(48000))), "load");
    std::cout << "logged\n" << std::flush;
    if (how == "abort")
        std::abort();
    if (how == "kill")
        raise(SIGKILL);
    std::cerr << "unknown end: " << how << '\n';
    return 2;
}
} // namespace

// Renders constant input 0.5 on both channels for `blocks` blocks of 512 and
// returns the last sample of the left output.
float steady_output(Unit& unit, int blocks) {
    Buffers b(2, 2, 512);
    for (auto& channel : b.in)
        channel.assign(channel.size(), .5f);
    bool silent = false;
    for (int k = 0; k < blocks; ++k)
        check(render(unit, b, 512, false, silent), "settings render");
    return b.out[0].back();
}
std::string value_name(Unit& unit, AudioUnitParameterID id,
                       std::optional<AudioUnitParameterValue> value);
// The parameter's info; its name is released, so not to be read.
AudioUnitParameterInfo parameter_info(Unit& unit, AudioUnitParameterID id) {
    AudioUnitParameterInfo info{};
    UInt32 size = sizeof info;
    check(AudioUnitGetProperty(unit.get(), kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global,
                               id, &info, &size),
          "info of parameter " + std::to_string(id));
    if (info.flags & kAudioUnitParameterFlag_CFNameRelease)
        CFRelease(info.cfNameString);
    info.cfNameString = nullptr;
    return info;
}

// AU-7: PLUG-10's settings as global parameters. Ranges and defaults, what
// they do to the audio, and saving and restoring them with ClassInfo.
void settings_parameters() {
    struct Expected {
        AudioUnitParameterID id;
        AudioUnitParameterUnit unit;
        float min, max, def;
    };
    for (const auto& e :
         {Expected{au::gain_parameter, kAudioUnitParameterUnit_Decibels, -100, 24, 0},
          Expected{au::mix_parameter, kAudioUnitParameterUnit_Percent, 0, 100, 100},
          Expected{au::match_loudness_parameter, kAudioUnitParameterUnit_Boolean, 0, 1, 0},
          Expected{au::width_parameter, kAudioUnitParameterUnit_Percent, 0, 200, 100},
          Expected{au::report_filter_delay_parameter, kAudioUnitParameterUnit_Boolean, 0, 1, 0}}) {
        Unit unit;
        const auto info = parameter_info(unit, e.id);
        require(info.unit == e.unit && info.minValue == e.min && info.maxValue == e.max &&
                    info.defaultValue == e.def &&
                    (info.flags & kAudioUnitParameterFlag_IsReadable) &&
                    (info.flags & kAudioUnitParameterFlag_IsWritable),
                "parameter " + std::to_string(e.id) + " info");
        require(parameter(unit, e.id) == e.def, "parameter " + std::to_string(e.id) + " default");
        // Values outside the range are stored within it.
        set_parameter(unit, e.id, e.max + 1000);
        require(parameter(unit, e.id) == e.max, "parameter not clamped above");
        set_parameter(unit, e.id, e.min - 1000);
        require(parameter(unit, e.id) == e.min, "parameter not clamped below");
    }

    // Gain and Mix act on the audio: a one-tap filter of 0.5 on each channel.
    Configuration half{48000, 2, 2, 0, {}, {}, {}};
    for (std::size_t ch = 0; ch < 2; ++ch)
        half.paths.push_back({{.5f}, {{ch, 1}}, {{ch, 1}}});
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "settings formats");
    check(unit.load(state_of(half)), "settings filter");
    check(unit.initialize(), "settings initialization");
    require(std::abs(steady_output(unit, 2) - .25f) < 1e-5, "default settings changed the sound");
    set_parameter(unit, au::gain_parameter, -6);
    const double gain = std::pow(10.0, -6.0 / 20);
    require(std::abs(steady_output(unit, 2) - .25 * gain) < 1e-5, "Gain not applied");
    set_parameter(unit, au::mix_parameter, 50);
    require(std::abs(steady_output(unit, 2) - (.5 * .25 * gain + .25)) < 1e-5, "Mix not applied");
    // PLUG-10: Gain mode, a non-real-time menu. Clip-safe and Estimated
    // play the filter's own figure (6 dB for one tap of 0.5, so the wet
    // share is .5; PLUG-87: Estimated's comes with the filter, so no search
    // is waited for); Set plays Gain again.
    {
        const auto info = parameter_info(unit, au::gain_mode_parameter);
        require(info.unit == kAudioUnitParameterUnit_Indexed && info.minValue == 0 &&
                    info.maxValue == 2 && info.defaultValue == 0 &&
                    (info.flags & kAudioUnitParameterFlag_IsWritable) &&
                    (info.flags & kAudioUnitParameterFlag_ValuesHaveStrings) &&
                    (info.flags & kAudioUnitParameterFlag_NonRealTime),
                "Gain mode is not an indexed, non-real-time parameter from 0 to 2, default 0");
        require(value_name(unit, au::gain_mode_parameter, 1) == "Auto (Estimated)" &&
                    value_name(unit, au::gain_mode_parameter, 2) == "Clip-safe (Static)",
                "Gain mode names: " + value_name(unit, au::gain_mode_parameter, 2));
        const auto plays = [&](double expected) {
            return eventually([&] { return std::abs(steady_output(unit, 2) - expected) < 1e-4; });
        };
        set_parameter(unit, au::gain_mode_parameter, 2);
        require(plays(.5 * .5 + .25), "Clip-safe does not play the filter's figure");
        set_parameter(unit, au::gain_mode_parameter, 1.4f); // Rounded to Estimated.
        require(parameter(unit, au::gain_mode_parameter) == 1 && plays(.5 * .5 + .25),
                "Estimated does not play the filter's figure");
        set_parameter(unit, au::gain_mode_parameter, 0);
        require(plays(.5 * .25 * gain + .25), "Set does not play Gain again");
    }

    // Saved with ClassInfo, restored into a new instance before it is
    // initialized, and applied when it is. The log line for the restore lists
    // them, since hosts may start the unit before restoring a project.
    const auto saved = unit.class_info_now();
    Unit copy;
    check(copy.configure(48000, 2, 2, 512), "copy formats");
    {
        const au_test::LogSince log(process_log);
        check(copy.restore(saved), "restore with settings");
        require(log.text().find("Restored settings: gain -6 dB, mix 50% wet, latency 0 "
                                "frames.") != std::string::npos,
                "the restore's log line does not list the settings");
    }
    require(parameter(copy, au::gain_parameter) == -6 && parameter(copy, au::mix_parameter) == 50,
            "settings not restored");
    check(copy.initialize(), "copy initialization");
    require(std::abs(steady_output(copy, 3) - (.5 * .25 * gain + .25)) < 1e-5,
            "restored settings not applied");
    // A preset from convolver-preset has no parameter values: settings keep theirs.
    check(copy.load(state_of(half)), "preset without settings");
    require(parameter(copy, au::gain_parameter) == -6 && parameter(copy, au::mix_parameter) == 50,
            "a preset without settings reset them");
    // Nor does one whose Convolver state carries settings (a VST3 state's):
    // the unit's settings are its parameters (PLUG-39 step 1b).
    auto carrying = state_of(half);
    carrying.settings = HostSettings{-20, .1, 0, GainMode::estimate};
    check(copy.load(carrying), "preset carrying another format's settings");
    require(parameter(copy, au::gain_parameter) == -6 && parameter(copy, au::mix_parameter) == 50 &&
                parameter(copy, au::gain_mode_parameter) == 0,
            "settings carried in the Convolver state were applied");
    // Malformed parameter data: the filter loads, the settings keep their values.
    const auto mutable_copy =
        CFDictionaryCreateMutableCopy(nullptr, 0, static_cast<CFDictionaryRef>(saved));
    const UInt8 truncated[] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 9, 0, 0};
    const auto bad = CFDataCreate(nullptr, truncated, sizeof truncated);
    CFDictionarySetValue(mutable_copy, CFSTR(kAUPresetDataKey), bad);
    CFRelease(bad);
    set_parameter(copy, au::gain_parameter, 3);
    check(copy.restore(mutable_copy), "restore with malformed parameter data");
    require(parameter(copy, au::gain_parameter) == 3, "malformed data changed a setting");
    CFRelease(mutable_copy);
    // A rejected preset (PLUG-84: more inputs than the unit takes) leaves the
    // settings as they were.
    const auto wrong = au_test::class_info(state_of(too_wide(48000)));
    const auto wrong_copy =
        CFDictionaryCreateMutableCopy(nullptr, 0, static_cast<CFDictionaryRef>(wrong));
    const auto good_data =
        CFDictionaryGetValue(static_cast<CFDictionaryRef>(saved), CFSTR(kAUPresetDataKey));
    CFDictionarySetValue(wrong_copy, CFSTR(kAUPresetDataKey), good_data);
    require(copy.restore(wrong_copy) != noErr, "a 17-input preset accepted");
    require(parameter(copy, au::gain_parameter) == 3, "a rejected preset changed a setting");
    CFRelease(wrong_copy);
    CFRelease(wrong);
    CFRelease(saved);
    copy.uninitialize();
    unit.uninitialize();
}

// PLUG-39 step 3c: counts the processors the Audio Unit frees after a
// Latency replaced them (convolver::freeing_processor_for_tests).
std::atomic<int> replaced_freed{0};
void note_replaced_freed() {
    ++replaced_freed;
}

// The frame at which a unit with a one-tap filter of 1 plays an impulse
// given at frame 0, rendering blocks of 512 frames; -1 if it never does.
long impulse_delay(Unit& unit) {
    Buffers b(2, 2, 512);
    bool silent = false;
    for (int block = 0; block < 20; ++block) {
        b.silence();
        if (block == 0)
            b.in[0][0] = b.in[1][0] = 1;
        check(render(unit, b, 512, false, silent), "latency render");
        for (std::size_t t = 0; t < 512; ++t)
            if (std::abs(b.out[0][t]) > .5f)
                return block * 512 + static_cast<long>(t);
    }
    return -1;
}

// The text a host shows for `value`, or for the current value if none is given.
std::string value_name(Unit& unit, AudioUnitParameterID id,
                       std::optional<AudioUnitParameterValue> value) {
    AudioUnitParameterStringFromValue request{id, value ? &*value : nullptr, nullptr};
    UInt32 bytes = sizeof request;
    check(AudioUnitGetProperty(unit.get(), kAudioUnitProperty_ParameterStringFromValue,
                               kAudioUnitScope_Global, 0, &request, &bytes),
          "parameter value name");
    require(request.outString != nullptr, "parameter value name missing");
    char text[256] = {};
    CFStringGetCString(request.outString, text, sizeof text, kCFStringEncodingUTF8);
    CFRelease(request.outString);
    return text;
}

// PLUG-10, AU-7: Latency, a menu of block sizes from 64 to 4096 frames, which
// takes effect at once (jrp, 1 November 2026). Uninitialized, the reported
// latency follows the choice. Initialized, a new processor with the chosen
// block size replaces the running one at the next render, and the host is
// told. Whatever thread sets it, the unit's own Latency queue applies it. A
// restored Latency applies even when the host started the unit first, as
// GarageBand does. Saved with the settings.
void latency_parameter() {
    Unit unit;
    const auto info = parameter_info(unit, au::latency_parameter);
    require(info.unit == kAudioUnitParameterUnit_Indexed && info.minValue == 0 &&
                info.maxValue == 7 && info.defaultValue == 0 &&
                (info.flags & kAudioUnitParameterFlag_IsWritable) &&
                (info.flags & kAudioUnitParameterFlag_ValuesHaveStrings) &&
                (info.flags & kAudioUnitParameterFlag_NonRealTime),
            "Latency is not an indexed, non-real-time parameter from 0 to 7, default 0");
    CFArrayRef names = nullptr;
    UInt32 size = sizeof names;
    check(AudioUnitGetProperty(unit.get(), kAudioUnitProperty_ParameterValueStrings,
                               kAudioUnitScope_Global, au::latency_parameter, &names, &size),
          "Latency value strings");
    require(names && CFArrayGetCount(names) == 8, "Latency value strings");
    char first[32] = {};
    CFStringGetCString(static_cast<CFStringRef>(CFArrayGetValueAtIndex(names, 0)), first,
                       sizeof first, kCFStringEncodingUTF8);
    CFRelease(names);
    require(std::string(first) == "0 frames", std::string("first Latency name: ") + first);
    require(value_name(unit, au::latency_parameter, 5) == "1024 frames",
            "Latency 5 reads " + value_name(unit, au::latency_parameter, 5));
    require(parameter(unit, au::latency_parameter) == 0, "Latency default");
    // Stored as a whole index within range.
    set_parameter(unit, au::latency_parameter, 99);
    require(parameter(unit, au::latency_parameter) == 7, "Latency not clamped above");
    set_parameter(unit, au::latency_parameter, -5);
    require(parameter(unit, au::latency_parameter) == 0, "Latency not clamped below");
    set_parameter(unit, au::latency_parameter, 2.4f);
    require(parameter(unit, au::latency_parameter) == 2, "Latency not rounded");

    Notifications seen;
    check(AudioUnitAddPropertyListener(unit.get(), kAudioUnitProperty_Latency,
                                       &Notifications::listener, &seen),
          "latency listener");
    const auto one = unfiltered_configuration(HostLayout{48000, 2, 2}, false);
    check(unit.configure(48000, 2, 2, 512), "latency formats");
    check(unit.load(state_of(one)), "latency filter");
    const auto reports = [](Unit& u, double frames) {
        return eventually([&] { return u.seconds(kAudioUnitProperty_Latency) == frames / 48000; });
    };
    // The unit's Latency queue applies a choice: uninitialized, the reported latency
    // follows it, and the host is told once. The choices above woke the queue
    // too, and its runs for them may notify after the listener is added: wait
    // for them first, so that the count is this choice's alone (on 7 November
    // 2026 a slow macOS Intel runner never saw exactly one). A run posts its
    // notices before it reports itself finished, and latency_settled() then
    // runs the main queue that delivers them, so once settled the count is
    // final.
    require(latency_settled(unit), "the Latency work for the earlier choices did not finish");
    seen.clear();
    set_parameter(unit, au::latency_parameter, 4);
    require(latency_settled(unit), "the Latency work for a new choice did not finish");
    require(seen.of(kAudioUnitProperty_Latency) == 1,
            "a new Latency notified " + std::to_string(seen.of(kAudioUnitProperty_Latency)) +
                " times, not once");
    require(reports(unit, 512), "uninitialized latency is not the chosen 512 frames");
    set_parameter(unit, au::latency_parameter, 4);
    // The work for that choice has finished, so a notification would have come.
    require(latency_settled(unit), "the Latency work for an unchanged choice did not finish");
    require(seen.of(kAudioUnitProperty_Latency) == 1, "a notification without a change");
    check(unit.initialize(), "initialization at 512 frames");
    // PLUG-44: initialized, a Latency value also reads as the time it adds.
    require(value_name(unit, au::latency_parameter, 5) == "1024 frames (21.3 ms)",
            "Latency 5 at 48000 Hz reads " + value_name(unit, au::latency_parameter, 5));
    require(impulse_delay(unit) == 512, "the audio is not delayed by 512 frames");

    // Chosen while initialized: applied at once, the host is told, and the
    // log says so.
    seen.clear();
    {
        const au_test::LogSince log(process_log);
        set_parameter(unit, au::latency_parameter, 1);
        require(eventually([&] {
                    return log.text().find("Latency changed from 512 to 64 frames") !=
                           std::string::npos;
                }),
                "no log line for the Latency change: " + log.text());
    }
    require(reports(unit, 64) &&
                eventually([&] { return seen.of(kAudioUnitProperty_Latency) == 1; }),
            "a Latency chosen while running was not applied and reported");
    require(impulse_delay(unit) == 64, "the audio is not delayed by the new 64 frames");

    // Set from a pre-render callback on a new audio thread (john's review of
    // 1e0b045 found 63 allocations there): the render allocates nothing on
    // that thread, and the Latency queue applies the change.
    struct PreRender {
        AudioUnit unit;
        AudioUnitParameterValue index;
        OSStatus set = noErr;
        static OSStatus callback(void* self, AudioUnitRenderActionFlags* flags,
                                 const AudioTimeStamp*, UInt32, UInt32, AudioBufferList*) {
            auto& p = *static_cast<PreRender*>(self);
            if (*flags & kAudioUnitRenderAction_PreRender)
                p.set = AudioUnitSetParameter(p.unit, au::latency_parameter, kAudioUnitScope_Global,
                                              0, p.index, 0);
            return noErr;
        }
    } pre{unit.get(), 4};
    check(AudioUnitAddRenderNotify(unit.get(), &PreRender::callback, &pre), "render notify");
    OSStatus rendered = noErr;
    std::size_t counted = 0;
    std::thread([&] {
        Buffers r(2, 2, 512);
        bool silent = false;
        const auto before = allocations.load();
        counting = true;
        rendered = render(unit, r, 512, false, silent);
        counting = false;
        counted = allocations.load() - before;
    }).join();
    check(AudioUnitRemoveRenderNotify(unit.get(), &PreRender::callback, &pre),
          "remove render notify");
    check(rendered, "render with a pre-render Latency change");
    check(pre.set, "Latency set before a render");
    require(counted == 0,
            std::to_string(counted) + " C++ allocations on an audio thread that set the Latency");
    require(reports(unit, 512), "a Latency set before a render was not applied");
    require(impulse_delay(unit) == 512, "the audio is not delayed by 512 frames again");

    // Set from the input callback while this (the main) thread renders
    // (john's review found a deadlock there): the render finishes, and the
    // Latency queue applies the change.
    OSStatus set_inside = noErr;
    unit.while_pulling = [&] {
        set_inside = AudioUnitSetParameter(unit.get(), au::latency_parameter,
                                           kAudioUnitScope_Global, 0, 1, 0);
    };
    {
        Buffers r(2, 2, 512);
        bool silent = false;
        const auto status = render(unit, r, 512, false, silent);
        unit.while_pulling = nullptr;
        check(status, "render with a Latency change inside it");
    }
    check(set_inside, "Latency set inside a render");
    require(reports(unit, 64), "a Latency set inside a render was not applied");
    require(impulse_delay(unit) == 64, "the audio is not delayed by 64 frames after a render");

    // PLUG-39 step 3c: while a render holds the processor (its input
    // callback waits), a new Latency is applied without waiting for it, and
    // the host reads the new latency at once; the old processor stays alive
    // while the render holds it, even through another control call; once
    // the render lets go the next control call frees it, and the next render
    // plays the new one.
    {
        std::atomic<bool> inside{false}, leave{false};
        unit.while_pulling = [&] {
            inside = true;
            while (!leave.load())
                std::this_thread::yield();
        };
        struct Unhook { // A failed check must not leave the hook set.
            ~Unhook() {
                convolver::freeing_processor_for_tests = nullptr;
            }
        } unhook;
        // The render above held the processor its Latency replaced, which
        // the next control call frees: free it now, so that only this
        // handover's processor is counted.
        require(latency_settled(unit), "the Latency work before the handover did not finish");
        CFRelease(unit.class_info_now());
        replaced_freed = 0;
        convolver::freeing_processor_for_tests = note_replaced_freed;
        OSStatus held = noErr;
        std::thread audio([&] {
            Buffers r(2, 2, 512);
            bool silent = false;
            held = render(unit, r, 512, false, silent);
        });
        struct Release { // A failed check must not leave the render waiting.
            std::atomic<bool>& leave;
            std::thread& audio;
            ~Release() {
                leave = true;
                if (audio.joinable())
                    audio.join();
            }
        } release{leave, audio};
        while (!inside.load())
            std::this_thread::yield();
        seen.clear();
        set_parameter(unit, au::latency_parameter, 5);
        // The Latency work finishes, and the host is told, while the render
        // still holds the old processor: work that waited for the render to
        // let go would not finish until it did.
        const bool applied = reports(unit, 1024);
        const bool finished = latency_settled(unit, std::chrono::seconds(5));
        const auto told = seen.of(kAudioUnitProperty_Latency);
        CFRelease(unit.class_info_now()); // Another control call meanwhile.
        const int freed_while_held = replaced_freed.load();
        leave = true;
        audio.join();
        unit.while_pulling = nullptr;
        check(held, "the held render");
        require(applied, "a Latency chosen while a render held the processor was not reported");
        require(finished && told == 1,
                "the Latency work waited for the render, or the host was not told at once");
        require(freed_while_held == 0, "a replaced processor was freed while a render held it");
        CFRelease(unit.class_info_now());
        require(replaced_freed.load() == 1,
                "the replaced processor was not freed by the next control call");
        require(impulse_delay(unit) == 1024,
                "the render after the handover did not play the new processor");
        set_parameter(unit, au::latency_parameter, 1);
        require(reports(unit, 64), "Latency back to 64 frames");
        // The Latency work reads the hook: let it finish before the hook is
        // cleared (ThreadSanitizer saw the two race).
        require(latency_settled(unit), "the Latency work after the handover did not finish");
    }

    // Choices from two threads at once while this one renders (john's review
    // reproduced 1024 frames of delay reported as 64): once they stop, the
    // reported latency is the last choice, and the audio has it. Render
    // never uses a processor after it is freed (the sanitizer job runs this
    // under ASan, which catches it when the timing hits it).
    std::atomic<bool> done{false};
    const auto chooser = [&](int seed) {
        return std::thread([&, seed] {
            for (int i = seed; !done.load(); ++i) {
                set_parameter(unit, au::latency_parameter, static_cast<float>(i % 5));
                std::this_thread::yield();
            }
        });
    };
    std::thread left = chooser(0), right = chooser(3);
    Buffers b(2, 2, 512);
    std::uint32_t seed = 5;
    const auto stop = [&] {
        done = true;
        left.join();
        right.join();
    };
    try {
        for (int block = 0; block < 300; ++block) {
            b.noise(seed);
            bool silent = false;
            check(render(unit, b, 512, false, silent), "render while Latency changes");
            for (auto& channel : b.out)
                for (auto v : channel)
                    require(std::isfinite(v) && std::abs(v) <= .5f,
                            "Latency switching broke the output");
        }
    } catch (...) {
        stop();
        throw;
    }
    stop();
    // Runs queued for earlier choices may still apply one of them after the
    // reported latency first equals the last choice (an earlier run may have
    // applied that value too): wait for every run to finish before measuring
    // (the ThreadSanitizer job on PR #237, 20 November 2026).
    require(latency_settled(unit), "the Latency work for the concurrent choices did not finish");
    const auto last =
        host_latencies[static_cast<std::size_t>(parameter(unit, au::latency_parameter))];
    require(reports(unit, static_cast<double>(last)),
            "after concurrent choices the reported latency is not the last choice, " +
                std::to_string(last) + " frames");
    require(impulse_delay(unit) == static_cast<long>(last),
            "after concurrent choices the audio is not delayed by the reported " +
                std::to_string(last) + " frames");

    // Out of memory at each allocation the Latency work makes for a change: the
    // reported latency is always the one the audio has, and a change is
    // never logged as failed once it plays (john's review: a failure while
    // formatting the log line reported a successful change as failed).
    never_fail = true;
    set_parameter(unit, au::latency_parameter, 3);
    require(reports(unit, 256), "Latency 256 before the allocation failures");
    // Runs still queued from the concurrent choices above would otherwise
    // meet the first forced failure and log it, and the loop's own run would
    // then apply the change (seen under ThreadSanitizer on 10 November 2026).
    require(latency_settled(unit),
            "the Latency work before the allocation failures did not finish");
    bool completed = false;
    for (int k = 1; k <= 400 && !completed; ++k) {
        const auto before = std::lround(unit.seconds(kAudioUnitProperty_Latency) * 48000);
        const AudioUnitParameterValue target = before == 256 ? 1 : 3;
        const long frames = target == 1 ? 64 : 256;
        const au_test::LogSince log(process_log);
        fail_countdown = k;
        set_parameter(unit, au::latency_parameter, target);
        // Done when the change is logged, or when an allocation failed. The
        // Latency work changes what plays only while it holds the unit's lock,
        // which saving the state waits for.
        eventually([&] {
            return fail_countdown.load() == 0 ||
                   log.text().find("Latency changed") != std::string::npos;
        });
        completed = fail_countdown.exchange(0) > 0; // No allocation failed.
        CFRelease(unit.class_info_now());
        // The work logs after releasing the lock that saving waits for, so
        // wait for the run itself to finish before reading the log.
        require(latency_settled(unit),
                "allocation failure " + std::to_string(k) + ": the Latency work did not finish");
        const auto reported = std::lround(unit.seconds(kAudioUnitProperty_Latency) * 48000);
        require(reported == before || reported == frames, "allocation failure " +
                                                              std::to_string(k) + ": reported " +
                                                              std::to_string(reported) + " frames");
        require(impulse_delay(unit) == reported, "allocation failure " + std::to_string(k) +
                                                     ": reported " + std::to_string(reported) +
                                                     " frames, but the audio has another latency");
        require(reported == before || log.text().find("could not be applied") == std::string::npos,
                "allocation failure " + std::to_string(k) +
                    ": a change that plays was logged as failed: " + log.text());
        if (reported == before) {
            // A refused choice stays until chosen again; choosing it again
            // without failures applies it.
            set_parameter(unit, au::latency_parameter, target);
            require(reports(unit, static_cast<double>(frames)),
                    "allocation failure " + std::to_string(k) + ": choosing again did not apply");
        }
    }
    never_fail = false;
    require(completed, "every one of 400 allocations failed");
    set_parameter(unit, au::latency_parameter, 1);
    require(reports(unit, 64), "Latency 64 again");

    // Saved with the state and restored, before initialization, as reported.
    const auto saved = unit.class_info_now();
    Unit copy;
    check(copy.configure(48000, 2, 2, 512), "copy formats");
    check(copy.restore(saved), "restore with Latency");
    require(parameter(copy, au::latency_parameter) == 1 && reports(copy, 64),
            "Latency not restored");
    check(copy.initialize(), "copy initialization");
    require(impulse_delay(copy) == 64, "restored Latency not applied");
    copy.uninitialize();

    // GarageBand's order: the unit starts with the defaults, then the
    // project is restored. The saved Latency plays at once.
    Unit late;
    check(late.configure(48000, 2, 2, 512), "late formats");
    check(late.initialize(), "late initialization at the default zero latency");
    require(late.seconds(kAudioUnitProperty_Latency) == 0, "late default latency");
    check(late.restore(saved), "restore after initialization");
    require(reports(late, 64), "a Latency restored after initialization is not reported");
    require(impulse_delay(late) == 64, "a Latency restored after initialization does not play");
    late.uninitialize();

    // PERF-2: state from before 0 frames led the menu holds a position in the
    // earlier menu (64 to 4096 frames) and no frames entry. Each position
    // reopens at the frames it meant, except the earlier default, 256, which
    // reopens at the new default, 0, as in VST3 (jrp, 8 November 2026). State with the frames entry
    // follows the frames, whatever the position says; frames not in the menu leave Latency as it
    // was.
    const auto latency_key = CFStringCreateWithBytes(
        nullptr, reinterpret_cast<const UInt8*>(au::latency_frames_key.data()),
        static_cast<CFIndex>(au::latency_frames_key.size()), kCFStringEncodingUTF8, false);
    require(CFDictionaryContainsKey(static_cast<CFDictionaryRef>(saved), latency_key),
            "saved state has no Latency in frames");
    // ClassInfo whose "data" holds Latency `position` alone, with `frames`
    // under the frames key, or no frames entry when negative.
    const auto state_with = [&](float position, long long frames) {
        const auto d =
            CFDictionaryCreateMutableCopy(nullptr, 0, static_cast<CFDictionaryRef>(saved));
        std::vector<UInt8> blob;
        const auto word = [&](UInt32 w) {
            for (int shift = 24; shift >= 0; shift -= 8)
                blob.push_back(static_cast<UInt8>(w >> shift));
        };
        word(kAudioUnitScope_Global);
        word(0);
        word(1);
        word(au::latency_parameter);
        word(std::bit_cast<UInt32>(position));
        const auto data = CFDataCreate(nullptr, blob.data(), static_cast<CFIndex>(blob.size()));
        CFDictionarySetValue(d, CFSTR(kAUPresetDataKey), data);
        CFRelease(data);
        CFDictionaryRemoveValue(d, latency_key);
        if (frames >= 0) {
            const auto n = CFNumberCreate(nullptr, kCFNumberLongLongType, &frames);
            CFDictionarySetValue(d, latency_key, n);
            CFRelease(n);
        }
        return d;
    };
    const auto restored = [&](CFDictionaryRef state, std::size_t frames, const std::string& what) {
        Unit older;
        check(older.configure(48000, 2, 2, 512), what + " formats");
        set_parameter(older, au::latency_parameter, 5); // 1024, to see what changes.
        check(older.restore(state), what);
        CFRelease(state);
        require(reports(older, static_cast<double>(frames)),
                what + " does not reopen at " + std::to_string(frames) + " frames");
        require(host_latencies[static_cast<std::size_t>(parameter(older, au::latency_parameter))] ==
                    frames,
                what + ": the Latency parameter is not " + std::to_string(frames) + " frames");
        check(older.initialize(), what + " initialization");
        require(impulse_delay(older) == static_cast<long>(frames), what + " does not play it");
        older.uninitialize();
    };
    constexpr std::array<std::size_t, 7> earlier{64, 128, 0, 512, 1024, 2048, 4096};
    for (std::size_t i = 0; i < earlier.size(); ++i)
        restored(state_with(static_cast<float>(i), -1), earlier[i],
                 "older state at position " + std::to_string(i));
    restored(state_with(1, 2048), 2048, "state with 2048 frames at position 1");
    restored(state_with(1, 0), 0, "state with 0 frames at position 1");
    restored(state_with(1, 100), 1024, "state with 100 frames");
    // PLUG-39 step 0, the Latency row of the contract's scope of each change
    // (VST3's harness case same-filter-new-latency): while a filter plays,
    // restored state holding that same filter with another Latency builds a
    // new processor, so the host is told the new latency and the audio has it.
    {
        Unit playing;
        check(playing.configure(48000, 2, 2, 512), "same-filter formats");
        check(playing.restore(saved), "the filter at 64 frames");
        check(playing.initialize(), "same-filter initialization");
        require(impulse_delay(playing) == 64, "the filter does not play at 64 frames");
        const auto state = state_with(3, 256);
        check(playing.restore(state), "the same filter with Latency 256");
        CFRelease(state);
        require(reports(playing, 256),
                "the same filter restored with Latency 256 is not reported at 256 frames");
        require(impulse_delay(playing) == 256,
                "the same filter restored with Latency 256 does not play at 256 frames");
        playing.uninitialize();
    }
    CFRelease(latency_key);
    CFRelease(saved);
    unit.uninitialize();
}

// PERF-72: restored state with another filter and another Latency, while
// the unit renders, prepares its filter once, for the new Latency (it used
// to be prepared at the old Latency, then again by the Latency queue), and
// the new Latency is reported as soon as the restore returns.
int preparations = 0;
void count_preparation() {
    ++preparations;
}
void restore_latency_prepared_once() {
    const auto one = unfiltered_configuration(HostLayout{48000, 2, 2}, false);
    auto other = one;
    for (auto& path : other.paths)
        path.impulse = {.75f};
    // The state to restore: `other` at Latency 1024 frames (position 5).
    Unit source;
    check(source.configure(48000, 2, 2, 512), "prepared-once source formats");
    check(source.load(state_of(other)), "prepared-once source filter");
    set_parameter(source, au::latency_parameter, 5);
    require(latency_settled(source), "the source's Latency work did not finish");
    const auto saved = source.class_info_now();
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "prepared-once formats");
    check(unit.load(state_of(one)), "prepared-once filter");
    set_parameter(unit, au::latency_parameter, 3);
    require(latency_settled(unit), "the Latency work for 256 frames did not finish");
    check(unit.initialize(), "prepared-once initialization");
    require(impulse_delay(unit) == 256, "the first filter does not play at 256 frames");
    preparing_filter_for_tests = count_preparation;
    preparations = 0;
    const auto restored = unit.restore(saved);
    const double reported = unit.seconds(kAudioUnitProperty_Latency);
    const bool settled = latency_settled(unit); // The queue's run, which finds nothing to build.
    const int prepared = preparations;
    preparing_filter_for_tests = nullptr;
    CFRelease(saved);
    check(restored, "restore another filter at 1024 frames");
    require(settled, "the restore's Latency work did not finish");
    require(prepared == 1, "a restore that changes Latency prepared its filter " +
                               std::to_string(prepared) + " times");
    require(reported == 1024.0 / 48000,
            "the restored Latency was not reported as soon as the restore returned");
    require(impulse_delay(unit) == 1024 && unit.saved().configuration &&
                unit.saved().configuration->paths[0].impulse[0] == .75f,
            "the restored filter does not play at 1024 frames");
    // The new Latency's processor cannot be built: the filter is prepared
    // at the Latency playing, which stays reported and played.
    check(source.load(state_of(one)), "prepared-once second source filter");
    set_parameter(source, au::latency_parameter, 6);
    require(latency_settled(source), "the second source's Latency work did not finish");
    const auto failing = source.class_info_now();
    au::latency_preparation_for_tests = [] { throw std::runtime_error("no memory for the test"); };
    preparing_filter_for_tests = count_preparation;
    preparations = 0;
    const auto kept = unit.restore(failing);
    const bool kept_settled = latency_settled(unit);
    const int kept_prepared = preparations;
    preparing_filter_for_tests = nullptr;
    au::latency_preparation_for_tests = nullptr;
    CFRelease(failing);
    check(kept, "restore another filter at 2048 frames");
    require(kept_settled, "the failed Latency's work did not finish");
    require(kept_prepared == 1, "a restore whose Latency could not be built prepared its filter " +
                                    std::to_string(kept_prepared) + " times");
    require(unit.seconds(kAudioUnitProperty_Latency) == 1024.0 / 48000 &&
                impulse_delay(unit) == 1024 && unit.saved().configuration &&
                unit.saved().configuration->paths[0].impulse[0] == 1.f,
            "a Latency that could not be built did not leave the filter playing at 1024 frames");
    unit.uninitialize();
}

// PERF-72 (jrp's review of PR 696): a restore that brings another Latency
// offers its new processor to Render only once the restored Gain is stored.
// A slice rendered on another thread the moment it is offered
// (au::offered_for_tests) plays the new filter at the restored −20 dB, never
// at the old 0 dB.
namespace offered {
Unit* unit = nullptr;
float heard = -1;
void render_now() {
    std::thread audio([] {
        Buffers b(2, 2, 512);
        b.in[0][100] = 1; // Past any gain ramp at the processor's start.
        bool silent = false;
        if (render(*unit, b, 512, false, silent) == noErr)
            heard = b.out[0][100];
    });
    audio.join();
}
} // namespace offered
void restored_settings_before_handover() {
    const auto one = unfiltered_configuration(HostLayout{48000, 2, 2}, false);
    // The state to restore: the same filter at −20 dB and Latency 0.
    Unit source;
    check(source.configure(48000, 2, 2, 512), "handover source formats");
    check(source.load(state_of(one)), "handover source filter");
    set_parameter(source, au::gain_parameter, -20);
    set_parameter(source, au::latency_parameter, 0);
    require(latency_settled(source), "the source's Latency work did not finish");
    const auto quieter = source.class_info_now();
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "handover formats");
    check(unit.load(state_of(one)), "handover filter");
    set_parameter(unit, au::latency_parameter, 3);
    require(latency_settled(unit), "the Latency work for 256 frames did not finish");
    check(unit.initialize(), "handover initialization");
    require(impulse_delay(unit) == 256, "the first filter does not play at 256 frames");
    offered::unit = &unit;
    offered::heard = -1;
    au::offered_for_tests = offered::render_now;
    const auto restored = unit.restore(quieter);
    au::offered_for_tests = nullptr;
    const bool settled = latency_settled(unit);
    CFRelease(quieter);
    check(restored, "restore the quieter state at Latency 0");
    require(settled, "the restore's Latency work did not finish");
    require(std::abs(offered::heard - .1f) < 1e-4,
            "the slice rendered as the processor was offered heard " +
                std::to_string(offered::heard) + ", not the restored Gain's 0.1");
    unit.uninitialize();
}

// The text a host shows for the Status parameter's current value.
std::string status_text(Unit& unit) {
    return value_name(unit, au::status_parameter, std::nullopt);
}

// PLUG-23: a host may give more inputs than the filter has (REAPER gives
// VST3 plug-ins equal counts on a six-channel track). The 2-in, 6-out filter
// on 6 inputs reads inputs 1-2: its output matches a 2-in unit's exactly,
// whatever plays on 3-6, also at Mix 0% (no dry signal, so fully wet);
// bypass plays silence; the saved filter keeps its own two inputs. Then,
// bypassed, replacements between filters with and without a dry signal
// fade, never jump.
void wider_inputs() {
    const auto filter = crossover(48000);
    Unit wide, narrow;
    check(wide.configure(48000, 6, 6, 512), "6 to 6 formats");
    check(narrow.configure(48000, 2, 6, 512), "2 to 6 formats");
    check(wide.load(state_of(filter)), "a 2 to 6 filter on 6 inputs");
    check(narrow.load(state_of(filter)), "a 2 to 6 filter on 2 inputs");
    check(wide.initialize(), "6 to 6 initialization");
    check(narrow.initialize(), "2 to 6 initialization");
    Buffers x(6, 6, 512), y(2, 6, 512);
    std::uint32_t seed = 23;
    const auto compare = [&](const std::string& what) {
        bool heard = false;
        for (int block = 0; block < 8; ++block) {
            x.noise(seed);
            for (std::size_t c = 0; c < 2; ++c)
                std::copy(x.in[c].begin(), x.in[c].end(), y.in[c].begin());
            bool s = false;
            check(render(wide, x, 512, false, s), "6 to 6 render");
            check(render(narrow, y, 512, false, s), "2 to 6 render");
            // Exact although both live at once (PERF-55): at Latency 0 the filter is too
            // short to use a block larger than the first, so neither is staggered.
            require(x.out == y.out, what + ": inputs 3-6 changed the output");
            heard = heard || !x.output_silent();
        }
        require(heard, what + ": the filter played nothing");
    };
    compare("a 2 to 6 filter on 6 inputs");
    set_parameter(wide, au::mix_parameter, 0);
    set_parameter(narrow, au::mix_parameter, 0);
    compare("Mix 0% on a 2 to 6 filter");
    wide.set_bypass(true);
    for (int block = 0; block < 2; ++block) {
        x.noise(seed);
        bool s = false;
        check(render(wide, x, 512, false, s), "bypassed render");
    }
    require(x.output_silent(), "bypass on 6 inputs passes input to a 2 to 6 filter's outputs");
    const auto saved = wide.saved();
    require(saved.configuration && saved.configuration->input_channels == 2 &&
                saved.configuration->output_channels == 6,
            "a 2 to 6 filter on 6 inputs saved with other channel counts");

    Unit p;
    check(p.configure(48000, 6, 6, 512), "6 to 6 formats");
    check(p.initialize(), "6 to 6 initialization");
    p.set_bypass(true);
    Buffers b(6, 6, 512);
    for (auto& channel : b.in)
        channel.assign(channel.size(), 1.f);
    bool s = false;
    for (int block = 0; block < 2; ++block)
        check(render(p, b, 512, false, s), "bypassed render");
    float previous = b.out[0].back();
    require(previous == 1, "bypass on an empty instance does not pass the input");
    auto equal = unfiltered_configuration(HostLayout{48000, 6, 6}, false);
    for (auto& path : equal.paths)
        for (auto& v : path.impulse)
            v *= .5f;
    const std::array<std::pair<const Configuration*, float>, 3> steps{
        {{&filter, 0.f}, {&equal, 1.f}, {&filter, 0.f}}};
    for (const auto& [next, want] : steps) {
        check(p.load(state_of(*next)), "bypassed replacement");
        float step = 0;
        std::vector<float> last(6, previous);
        for (int block = 0; block < 4; ++block) { // Warm-up and crossfade: 512 frames.
            check(render(p, b, 512, false, s), "bypassed render");
            for (std::size_t c = 0; c < 6; ++c)
                for (auto v : b.out[c]) {
                    step = std::max(step, std::abs(v - last[c]));
                    last[c] = v;
                }
        }
        require(step <= 1.f / 200,
                "a bypassed replacement jumped by " + std::to_string(step) + " in one frame");
        for (std::size_t c = 0; c < 6; ++c)
            require(b.out[c].back() == want,
                    "a bypassed replacement ends at " + std::to_string(b.out[c].back()));
        previous = want;
    }
}

using ::convolver::test::write_impulse_wav;

bool choose(Unit& unit, const std::string& path, AudioUnitPropertyID property = au::load_property) {
    const auto value =
        CFStringCreateWithBytes(nullptr, reinterpret_cast<const UInt8*>(path.data()),
                                static_cast<CFIndex>(path.size()), kCFStringEncodingUTF8, false);
    check(value ? noErr : -1, "file path string");
    const auto status =
        AudioUnitSetProperty(unit.get(), property, kAudioUnitScope_Global, 0, &value, sizeof value);
    CFRelease(value);
    return status == noErr;
}

// PLUG-42, jrp's review of #258: an IR file chosen in the window while the
// host renders, with no filter that suits it playing, is kept as a preset
// is (it was refused and saved as a failed load); one chosen while a
// suiting filter plays is still refused, and that filter stays.
void chosen_file_kept() {
    const auto folder = ::convolver::test::create_temp_folder("convolver-au-chosen-kept");
    const auto wav = (folder / "slow.wav").string();
    write_impulse_wav(wav, 44100, 2, 8);
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "formats");
    check(unit.initialize(), "initialization");
    static_cast<void>(steady_output(unit, 1)); // The host renders: settled.
    require(choose(unit, wav), "a 44.1 kHz WAV chosen with nothing playing refused");
    {
        const auto f = unit.failure();
        require(f.present && f.silent &&
                    f.kind == static_cast<UInt32>(HostFailureKind::sample_rate),
                "the kept WAV not silent with its reason");
        const auto saved = unit.saved();
        require(saved.configuration && saved.configuration->sample_rate == 44100 && !saved.failed,
                "the kept WAV not saved as the filter");
    }
    check(unit.load(state_of(stereo(48000))), "a suiting filter");
    static_cast<void>(steady_output(unit, 1));
    require(!choose(unit, wav), "a 44.1 kHz WAV accepted while a suiting filter played");
    const auto saved = unit.saved();
    require(saved.configuration && saved.configuration->sample_rate == 48000,
            "the refused WAV replaced the playing filter");
    unit.uninitialize();
    std::filesystem::remove_all(folder);
}

// AU-21 (second audit of 0.22.0): a file chosen off the main thread, as an
// out-of-process host's XPC queue may set the window's property, tells the
// host's listeners of the new ClassInfo and present preset on the main
// thread (AU-17), as the unit's other notices are; chosen on the main
// thread, they arrive at once.
void chosen_file_notices() {
    const auto folder = ::convolver::test::create_temp_folder("convolver-au-chosen-notices");
    const auto wav = (folder / "room.wav").string();
    write_impulse_wav(wav, 48000, 2, 8);
    Unit unit;
    Notifications seen;
    // AUBase's own notice that the property was set (au::load_property) too.
    for (const AudioUnitPropertyID id : std::initializer_list<AudioUnitPropertyID>{
             kAudioUnitProperty_ClassInfo, kAudioUnitProperty_PresentPreset, au::load_property})
        check(AudioUnitAddPropertyListener(unit.get(), id, &Notifications::listener, &seen),
              "property listener");
    check(unit.configure(48000, 2, 2, 512), "formats");
    drain_main();
    seen.clear();
    bool accepted = false;
    std::thread([&] { accepted = choose(unit, wav); }).join();
    require(accepted, "a 48 kHz WAV chosen off the main thread was refused");
    require(eventually([&] {
                return seen.of(kAudioUnitProperty_ClassInfo) > 0 &&
                       seen.of(kAudioUnitProperty_PresentPreset) > 0 &&
                       seen.of(au::load_property) > 0;
            }),
            "a file chosen off the main thread: ClassInfo, the present preset and the chosen "
            "file not told");
    require(seen.called_off_main() == 0,
            "a file chosen off the main thread told listeners off the main thread");
    seen.clear();
    require(choose(unit, wav), "a 48 kHz WAV chosen on the main thread was refused");
    require(seen.of(kAudioUnitProperty_ClassInfo) > 0 &&
                seen.of(kAudioUnitProperty_PresentPreset) > 0 && seen.of(au::load_property) > 0,
            "a file chosen on the main thread: ClassInfo, the present preset and the chosen file "
            "not told at once");
    std::filesystem::remove_all(folder);
}

// ROBUST-18: ClassInfo restored off the main thread, as a host may restore a
// project from a loading thread, tells listeners of the present preset
// (AUBase::RestoreState's notice) on the main thread, as the unit's other
// notices are.
void restored_state_notices() {
    Unit unit;
    Notifications seen;
    check(AudioUnitAddPropertyListener(unit.get(), kAudioUnitProperty_PresentPreset,
                                       &Notifications::listener, &seen),
          "present preset listener");
    check(unit.configure(48000, 2, 2, 512), "formats");
    drain_main();
    const auto off_main_before = seen.called_off_main();
    seen.clear();
    const auto saved = au_test::class_info(state_of(stereo(48000, 50)));
    OSStatus status = -1;
    std::thread([&] { status = unit.restore(saved); }).join();
    CFRelease(saved);
    check(status, "ClassInfo restored off the main thread");
    require(eventually([&] { return seen.of(kAudioUnitProperty_PresentPreset) > 0; }),
            "ClassInfo restored off the main thread: the present preset not told");
    require(seen.called_off_main() == off_main_before,
            "ClassInfo restored off the main thread told listeners off the main thread");
}

// Writes a preset file and returns its path.
std::string write_bytes(const std::filesystem::path& path, const std::vector<std::byte>& bytes) {
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(bytes.data()),
              static_cast<std::streamsize>(bytes.size()));
    require(static_cast<bool>(out), "could not write " + path.string());
    return path.string();
}

// PLUG-26: a Convolver .vstpreset chosen in the window (load_property) loads
// its filter with the Gain, Mix and Latency it holds, as the host's preset
// menu brings them (jrp, 8 November 2026); one without settings (from
// convolver-preset) leaves them; another plug-in's preset, a damaged one and
// one with no filter are refused, saying what to do, and change nothing.
void chosen_preset() {
    const auto folder = ::convolver::test::create_temp_folder("convolver-au-chosen-preset");
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "formats");
    check(unit.initialize(), "initialization");
    auto hall = state_of(stereo(48000, 50));
    hall.settings = HostSettings{-6, .5, 512};
    require(choose(unit, write_bytes(folder / "hall.vstpreset", presets::vst3_preset(hall))),
            "a chosen Convolver preset was refused");
    require(!unit.failure().present, "a chosen preset left a failure");
    // Latency 512 frames is position 4 of the menu.
    const auto settings_kept = [&](const std::string& what) {
        require(parameter(unit, au::gain_parameter) == -6 &&
                    parameter(unit, au::mix_parameter) == 50 &&
                    parameter(unit, au::latency_parameter) == 4,
                what + ": Gain, Mix and Latency are not the preset's");
    };
    settings_kept("a chosen preset");
    require(encode_host_state(unit.saved()) == encode_host_state(state_of(stereo(48000, 50))),
            "a chosen preset: the saved filter is not the preset's");
    const auto plain = state_of(stereo(48000, 80));
    require(choose(unit, write_bytes(folder / "plain.VSTPRESET", presets::vst3_preset(plain))),
            "a preset without settings was refused");
    settings_kept("a preset without settings");
    const auto keep = encode_host_state(plain);
    require(encode_host_state(unit.saved()) == keep,
            "a preset without settings: the saved filter is not the preset's");
    const auto refused = [&](const std::string& path, const char* says, const std::string& what) {
        require(!choose(unit, path), what + " was accepted");
        const auto f = unit.failure();
        const std::string message = std::string(f.problem) + "\n" + f.cause;
        require(f.present && f.kind == static_cast<UInt32>(HostFailureKind::state_unreadable) &&
                    message.find(says) != std::string::npos && f.fix[0] != 0,
                what + " not refused as it should be: " + message);
        require(encode_host_state(unit.saved()) == keep, what + " replaced the running filter");
        settings_kept(what);
    };
    auto foreign = presets::vst3_preset(hall);
    foreign[8] = static_cast<std::byte>(foreign[8] == std::byte{'0'} ? '1' : '0');
    refused(write_bytes(folder / "other.vstpreset", foreign), "another plug-in",
            "another plug-in's preset");
    auto damaged = presets::vst3_preset(hall);
    damaged.resize(60);
    refused(write_bytes(folder / "damaged.vstpreset", damaged), "damaged.vstpreset",
            "a damaged preset");
    refused(write_bytes(folder / "empty.vstpreset", presets::vst3_preset({})), "holds no filter",
            "a preset with no filter");
    std::filesystem::remove_all(folder);
}

// PLUG-119: a file chosen in the window that is far too loud for the default
// 0 dB turns the Gain mode parameter to Auto (Estimated); the same file read
// again, a Gain or Gain mode of the user's own and a preset with its own
// settings leave it.
void chosen_loud_file() {
    const auto folder = ::convolver::test::create_temp_folder("convolver-au-chosen-loud");
    const auto wav = (folder / "loud.wav").string();
    write_impulse_wav(wav, 48000, 2, 400, 400); // 46 dB at 0 Hz.
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "formats");
    check(unit.initialize(), "initialization");
    static_cast<void>(steady_output(unit, 1));
    const auto expect = [&](float gain, float mode, const std::string& what) {
        const auto now = parameter(unit, au::gain_parameter);
        const auto plays = parameter(unit, au::gain_mode_parameter);
        require(now == gain && plays == mode,
                what + ": Gain " + std::to_string(now) + " dB, Gain mode " + std::to_string(plays));
    };
    require(choose(unit, wav), "a loud file was refused");
    expect(0, 1, "a loud file");
    const auto note = au_test::report(unit).gain_note;
    require(note.starts_with("Set to Auto: this filter would play about "),
            "a loud file: the note says \"" + note + "\"");
    set_parameter(unit, au::gain_mode_parameter, 0);
    require(choose(unit, wav, au::reload_property), "the loud file read again was refused");
    expect(0, 0, "the loud file read again");
    set_parameter(unit, au::gain_parameter, -40);
    require(choose(unit, wav), "a loud file with a Gain set was refused");
    expect(-40, 0, "a loud file with a Gain set");
    set_parameter(unit, au::gain_parameter, 0);
    set_parameter(unit, au::gain_mode_parameter, 2);
    require(choose(unit, wav), "a loud file in Clip-safe was refused");
    expect(0, 2, "a loud file in Clip-safe");
    auto preset = unit.saved();
    preset.settings = HostSettings{};
    require(choose(unit, write_bytes(folder / "loud.vstpreset", presets::vst3_preset(preset))),
            "a loud preset was refused");
    expect(0, 0, "a preset with its own settings");
    preset.settings.reset();
    require(choose(unit, write_bytes(folder / "plain.vstpreset", presets::vst3_preset(preset))),
            "a loud preset without settings was refused");
    expect(0, 1, "a preset without settings");
    std::filesystem::remove_all(folder);
}

// PERF-64: the window reads report_count_property twice a second, and the
// report only when the count moved. It stays while nothing changes and
// moves at once for a change from the host (Gain), a load and initialization
// (au.editor checks that the window then reads the report).
void report_count() {
    Unit unit;
    const auto count = [&] {
        CFTypeRef value = nullptr;
        UInt32 size = sizeof value;
        check(AudioUnitGetProperty(unit.get(), au::report_count_property, kAudioUnitScope_Global, 0,
                                   &value, &size),
              "report count property");
        require(value && CFGetTypeID(value) == CFNumberGetTypeID(),
                "the report count is not a number");
        SInt64 number = 0;
        const bool read =
            CFNumberGetValue(static_cast<CFNumberRef>(value), kCFNumberSInt64Type, &number);
        CFRelease(value);
        require(read, "the report count is not a 64-bit integer");
        return number;
    };
    const auto idle = [&](SInt64 last, const std::string& after) {
        for (int i = 0; i < 4; ++i)
            require(count() == last, "the report count moved with nothing changed " + after);
    };
    check(unit.configure(48000, 2, 2, 512), "formats");
    require(latency_settled(unit), "the Latency work did not finish");
    auto last = count();
    require(last != 0, "a report count of 0");
    idle(last, "while empty");
    const auto moved = [&](const std::string& what) {
        const auto next = count();
        require(next != last, "the report count stayed after " + what);
        last = next;
        idle(last, "after " + what);
    };
    set_parameter(unit, au::gain_parameter, -6);
    moved("a Gain change");
    check(unit.load(state_of(stereo(48000))), "load");
    require(latency_settled(unit), "the Latency work the load woke did not finish");
    moved("a load");
    check(unit.initialize(), "initialization");
    require(latency_settled(unit), "the Latency work after initialization did not finish");
    moved("initialization");
}
// PLUG-10: the window reads the meters property, empty until the host
// starts the unit, and writes Clear Peaks.
void meters_property() {
    Unit unit;
    const auto read = [&]() -> std::optional<convolver::HostMeters> {
        CFTypeRef value = nullptr;
        UInt32 size = sizeof value;
        check(AudioUnitGetProperty(unit.get(), au::meters_property, kAudioUnitScope_Global, 0,
                                   &value, &size),
              "meters property");
        require(value && CFGetTypeID(value) == CFDataGetTypeID(), "the meters are not data");
        const auto data = static_cast<CFDataRef>(value);
        const std::string bytes(reinterpret_cast<const char*>(CFDataGetBytePtr(data)),
                                static_cast<std::size_t>(CFDataGetLength(data)));
        CFRelease(value);
        if (bytes.empty())
            return std::nullopt;
        auto m = convolver::decode_meters(bytes);
        require(m.has_value(), "the meters did not decode");
        return m;
    };
    check(unit.configure(48000, 2, 2, 512), "formats");
    check(unit.load(state_of(stereo(48000))), "load");
    require(latency_settled(unit), "the Latency work the load woke did not finish");
    require(!read(), "meters before initialization");
    check(unit.initialize(), "initialization");
    require(latency_settled(unit), "the Latency work after initialization did not finish");
    Buffers b(2, 2, 512);
    std::uint32_t seed = 5;
    bool silent = false;
    for (int i = 0; i < 8; ++i) {
        b.noise(seed);
        check(render(unit, b, 512, false, silent), "render");
    }
    auto m = read();
    require(m && m->outputs.size() == 2 && m->frames == 8 * 512 && m->sample_rate == 48000 &&
                m->outputs[0].peak > 0 && m->outputs[1].peak > 0,
            "meters after rendering");
    // EDGE-20: the input as it came in.
    require(m->inputs.size() == 2 && m->inputs[0].peak > 0 && m->inputs[1].peak > 0,
            "the input's peak after rendering");
    // EDGE-23: each render was timed, against the largest slice (512 frames).
    require(m->processing.calls == 8 && m->processing.frames == 8 * 512 &&
                m->processing.block == 512 && !m->processing.offline &&
                m->processing.longest <= m->processing.nanoseconds,
            "processing time after rendering: " + std::to_string(m->processing.calls) + " calls");
    // Copy Diagnostics carries them, between the report and the log lines.
    const auto diagnostics = [&] {
        CFTypeRef value = nullptr;
        UInt32 size = sizeof value;
        check(AudioUnitGetProperty(unit.get(), au::diagnostics_property, kAudioUnitScope_Global, 0,
                                   &value, &size),
              "diagnostics property");
        require(value && CFGetTypeID(value) == CFStringGetTypeID(), "the diagnostics are not text");
        const auto string = static_cast<CFStringRef>(value);
        std::string text(static_cast<std::size_t>(CFStringGetMaximumSizeForEncoding(
                             CFStringGetLength(string), kCFStringEncodingUTF8)) +
                             1,
                         '\0');
        CFStringGetCString(string, text.data(), static_cast<CFIndex>(text.size()),
                           kCFStringEncodingUTF8);
        CFRelease(value);
        text.resize(std::strlen(text.c_str()));
        return text;
    };
    {
        const auto text = diagnostics();
        require(text.find("Output meters, since") != std::string::npos &&
                    text.find("Out 2: peak ") != std::string::npos &&
                    text.find("overrun count use the host's largest block (512 frames") !=
                        std::string::npos,
                "Copy Diagnostics without the meters:\n" + text);
    }
    const UInt32 any = 1;
    check(AudioUnitSetProperty(unit.get(), au::reset_meters_property, kAudioUnitScope_Global, 0,
                               &any, sizeof any),
          "Clear Peaks");
    m = read();
    require(m && m->frames == 0 && m->outputs[0].peak == 0 && m->outputs[1].overs == 0 &&
                m->inputs[0].peak == 0 && m->processing.calls == 0,
            "meters after Clear Peaks");
    // EDGE-23: the time spent pulling the input (the host's graph before the
    // unit) is not Convolver's.
    unit.while_pulling = [] { std::this_thread::sleep_for(std::chrono::milliseconds(50)); };
    check(render(unit, b, 512, false, silent), "render with a slow input");
    unit.while_pulling = nullptr;
    m = read();
    require(m && m->processing.calls == 1 && m->processing.longest < 50'000'000,
            "the input's time counted as Convolver's: " +
                std::to_string(m ? m->processing.longest : 0) + " ns");
    // An offline render (the host's kAudioUnitProperty_OfflineRender) is
    // noted, not timed.
    UInt32 offline = 1;
    check(AudioUnitSetProperty(unit.get(), kAudioUnitProperty_OfflineRender, kAudioUnitScope_Global,
                               0, &offline, sizeof offline),
          "offline render on");
    offline = 0;
    UInt32 size = sizeof offline;
    check(AudioUnitGetProperty(unit.get(), kAudioUnitProperty_OfflineRender, kAudioUnitScope_Global,
                               0, &offline, &size),
          "offline render property");
    require(offline == 1, "the offline render property was not kept");
    check(render(unit, b, 512, false, silent), "offline render");
    m = read();
    require(m && m->processing.calls == 1 && m->processing.offline &&
                diagnostics().find("\nOffline render: not measured") != std::string::npos,
            "an offline render timed, or not said");
    offline = 0;
    check(AudioUnitSetProperty(unit.get(), kAudioUnitProperty_OfflineRender, kAudioUnitScope_Global,
                               0, &offline, sizeof offline),
          "offline render off");
    check(render(unit, b, 512, false, silent), "real-time render");
    m = read();
    require(m && m->processing.calls == 2, "a real-time render after an offline one not timed");
}
// PLUG-53 (jrp, 26 November 2026): a named preset's own name heads the
// window, from the host's preset menu or Choose Filter, and survives saving
// and reopening the project; the filter file's name stays in the file
// details. An older preset still shows the name saved with it, and a filter
// file chosen directly shows its own name and clears the preset's.
void preset_name_heading() {
    const auto folder = ::convolver::test::create_temp_folder("convolver-au-preset-name");
    const auto expect = [](Unit& unit, const std::string& heading, const std::string& file,
                           const std::string& what) {
        const auto report = au_test::report(unit);
        require(report.filter_name == heading && report.filter_saved_name == file,
                what + ": the window shows \"" + report.filter_name + "\" with \"" +
                    report.filter_saved_name + "\"");
    };
    auto echo = state_of(stereo(48000));
    echo.preset_name = "Stereo echo";

    // From the host's preset menu: an .aupreset from convolver-preset.
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "formats");
    check(unit.load(echo, "Stereo echo", "impulse.wav"), "a named .aupreset");
    expect(unit, "Stereo echo", "impulse.wav", "a named preset from the menu");
    // Saving and reopening the project.
    const auto plist = unit.class_info_now();
    const auto dict = static_cast<CFDictionaryRef>(plist);
    require(string_value(dict, presets::au_filter_name_key.data()) == "impulse.wav",
            "ClassInfo does not keep the filter file's name");
    require(unit.saved().preset_name == "Stereo echo", "ClassInfo does not keep the preset name");
    Unit reopened;
    check(reopened.configure(48000, 2, 2, 512), "formats");
    check(reopened.restore(plist), "restoring ClassInfo");
    CFRelease(plist);
    expect(reopened, "Stereo echo", "impulse.wav", "a named preset after reopening");

    // VST3-31 (jrp's first-pass review of 0.18.27 to 0.18.34): a named
    // preset that kept no filter file name, which the host saved as a user
    // preset under another name. The host's name is the preset's, not the
    // filter file's.
    Unit renamed;
    check(renamed.configure(48000, 2, 2, 512), "formats");
    check(renamed.load(echo, "My Loud Echo"), "a renamed named .aupreset");
    expect(renamed, "Stereo echo", "", "a host-renamed named preset without a filter file name");

    // A filter file chosen directly clears the preset's name.
    const auto wav = (folder / "room.wav").string();
    write_impulse_wav(wav, 48000, 2, 8);
    require(choose(reopened, wav), "a WAV chosen after a named preset was refused");
    expect(reopened, "room.wav", "room.wav", "a WAV chosen after a named preset");
    require(reopened.saved().preset_name.empty(), "a chosen WAV kept the preset's name");

    // Choose Filter: a named .vstpreset, then the same preset with no name.
    require(choose(reopened, write_bytes(folder / "echo.vstpreset",
                                         presets::vst3_preset(echo, presets::vst3_filter_name(
                                                                        echo, "impulse.wav")))),
            "a chosen named preset was refused");
    expect(reopened, "Stereo echo", "impulse.wav", "a named preset from Choose Filter");
    require(reopened.saved().preset_name == "Stereo echo",
            "a chosen named preset: the preset name is not saved");
    require(choose(reopened, write_bytes(folder / "older.vstpreset",
                                         presets::vst3_preset(state_of(stereo(48000))))),
            "a chosen older preset was refused");
    expect(reopened, "older.vstpreset", "older.vstpreset", "an older preset from Choose Filter");

    // An older preset from the menu shows the name saved with it.
    Unit older;
    check(older.configure(48000, 2, 2, 512), "formats");
    check(older.load(state_of(stereo(48000)), "Living room"), "an older .aupreset");
    expect(older, "Living room", "Living room", "an older preset from the menu");
    std::filesystem::remove_all(folder);
}

// EDGE-4: ClassInfo keeps two filters (state version 7), matched from the first
// render, and a preset with the other one playing only switches to it.
void pair_state() {
    const auto play = [](Unit& unit) {
        Buffers b(2, 2, 512);
        for (auto& channel : b.in)
            std::fill(channel.begin(), channel.end(), 1.f);
        bool silent = false;
        check(render(unit, b, 512, false, silent), "pair render");
        return b.out[0].back();
    };
    const auto expect = [](float value, float expected, const std::string& what) {
        require(std::abs(value - expected) < 1e-3f, what + ": plays " + std::to_string(value));
    };
    HostBank bank;
    bank.playing = 0;
    bank.partner = 1;
    bank.match_levels = true;
    bank.slots.resize(2);
    bank.slots[1].letter = 1;
    for (auto& [slot, gain] : {std::pair{&bank.slots[0], 1.f}, std::pair{&bank.slots[1], -.25f}})
        slot->filter = std::make_shared<const Configuration>(Configuration{
            48000, 2, 2, 0, {}, {}, {{{gain}, {{0, 1}}, {{0, 1}}}, {{gain}, {{1, 1}}, {{1, 1}}}}});
    bank.slots[0].source = "reference.cfg";
    HostState pair;
    pair.preset_name = "Living room";
    pair.bank = std::make_shared<const HostBank>(bank);
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "pair formats");
    check(unit.load(pair), "a preset with two filters");
    check(unit.initialize(), "pair initialization");
    expect(play(unit), .25f, "the louder of a pair");
    const auto plist = unit.class_info_now();
    Unit reopened;
    check(reopened.configure(48000, 2, 2, 512), "pair formats");
    const auto restored = reopened.restore(plist);
    CFRelease(plist);
    check(restored, "restoring a pair");
    check(reopened.initialize(), "pair initialization");
    expect(play(reopened), .25f, "a reopened project with a pair");
    const auto saved = reopened.saved();
    require(saved.bank && saved.bank->slots.size() == 2 && saved.preset_name == "Living room" &&
                saved.bank->slots[0].source == "reference.cfg",
            "ClassInfo does not keep both filters");
    std::swap(bank.playing, *bank.partner);
    pair.bank = std::make_shared<const HostBank>(bank);
    check(reopened.load(pair), "the same pair with the other filter playing");
    expect(play(reopened), -.25f, "the other filter, one crossfade later");
    unit.uninitialize();
    reopened.uninitialize();
}

// EDGE-4: Filter Slot switches a bank from the next render on, crossfaded, and
// names its filters. A slot that cannot be chosen leaves what plays, and what
// ClassInfo records plays when it is restored, with the parameter following.
void filter_slot() {
    constexpr std::array<float, 3> gains{1.f, .5f, -.25f};
    HostBank bank;
    bank.playing = 0;
    bank.partner = 1;
    for (std::uint32_t letter = 0; letter < gains.size(); ++letter) {
        HostSlot s;
        s.letter = letter;
        s.source = "filter " + std::to_string(letter + 1) + ".cfg";
        const auto gain = gains[letter];
        s.filter = std::make_shared<const Configuration>(Configuration{
            48000, 2, 2, 0, {}, {}, {{{gain}, {{0, 1}}, {{0, 1}}}, {{gain}, {{1, 1}}, {{1, 1}}}}});
        bank.slots.push_back(std::move(s));
    }
    HostState state;
    state.bank = std::make_shared<const HostBank>(bank);
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "bank formats");
    const auto info = parameter_info(unit, au::filter_slot_parameter);
    require(info.unit == kAudioUnitParameterUnit_Indexed && info.minValue == 0 &&
                info.maxValue == 7 && info.defaultValue == 0 &&
                (info.flags & kAudioUnitParameterFlag_IsWritable) &&
                (info.flags & kAudioUnitParameterFlag_ValuesHaveStrings) &&
                !(info.flags & kAudioUnitParameterFlag_NonRealTime),
            "Filter Slot's range and flags");
    const auto name = [&](std::optional<AudioUnitParameterValue> value) {
        return value_name(unit, au::filter_slot_parameter, value);
    };
    require(name(std::nullopt) == "A · (empty)", "Filter Slot without a filter: " + name({}));
    Notifications seen;
    check(AudioUnitAddPropertyListener(unit.get(), kAudioUnitProperty_ParameterValueStrings,
                                       &Notifications::listener, &seen),
          "names listener");
    check(unit.load(state), "a bank of three");
    drain_main();
    require(seen.of(kAudioUnitProperty_ParameterValueStrings) > 0, "nobody was told of the names");
    require(name(2) == "C · filter 3.cfg" && name(3) == "D · (empty)", "names: " + name(2));
    check(unit.initialize(), "bank initialization");
    const auto plays = [&](std::size_t slot, const std::string& what) {
        const auto level = steady_output(unit, 4);
        require(std::abs(level - .5f * gains[slot]) < 1e-3f, what + ": " + std::to_string(level));
    };
    const auto shown = [&] { return parameter(unit, au::filter_slot_parameter); };
    plays(0, "as saved");
    set_parameter(unit, au::filter_slot_parameter, 2);
    {
        // One crossfade of 256 frames, from the render's first frame.
        Buffers b(2, 2, 512);
        for (auto& channel : b.in)
            channel.assign(channel.size(), .5f);
        bool silent = false;
        allocations = 0;
        counting = true;
        const auto status = render(unit, b, 512, false, silent);
        counting = false;
        check(status, "a switch");
        require(allocations == 0, "a switch allocates while rendering");
        require(b.out[0][0] > .49f && b.out[0][255] < -.12f, "not one crossfade from the start");
        float before = .5f;
        for (const auto v : b.out[0])
            require(std::abs(std::exchange(before, v) - v) < .005f, "a switch clicked");
    }
    plays(2, "slot C");
    require(shown() == 2 && unit.saved().bank->playing == 2, "slot C is not recorded");
    set_parameter(unit, au::filter_slot_parameter, 6);
    plays(2, "an empty slot was chosen");
    require(shown() == 6 && unit.saved().bank->playing == 2, "the empty slot is recorded");
    // A report read while the Latency queue holds the lock is the one before,
    // and the window reads again when that work notifies it.
    require(eventually([&] {
                return report(unit).note.find("Filter Slot chose G, which is empty; C plays") !=
                       std::string::npos;
            }),
            "the empty slot: " + report(unit).note);
    // Chosen while the unit does not run, it plays from the first render.
    unit.uninitialize();
    set_parameter(unit, au::filter_slot_parameter, 1);
    check(unit.initialize(), "bank initialization");
    plays(1, "chosen while uninitialized");
    const auto project = unit.class_info_now();
    set_parameter(unit, au::filter_slot_parameter, 0);
    plays(0, "slot A");
    const auto restored = unit.restore(project);
    CFRelease(project);
    check(restored, "restoring a bank");
    require(shown() == 1, "Filter Slot does not follow the restored project");
    plays(1, "the restored project");
    unit.uninitialize();
}

// EDGE-14, EDGE-26 and EDGE-13, on a stereo file of one tap of a half on each
// channel, 100 frames into it (at 40 in the other).
void width_match_and_delay() {
    const auto folder = ::convolver::test::create_temp_folder("convolver-au-filter-delay");
    const auto at_100 = (folder / "at 100.wav").string(), at_40 = (folder / "at 40.wav").string();
    write_impulse_wav(at_100, 48000, 2, 101, 1, 100);
    write_impulse_wav(at_40, 48000, 2, 101, 1, 40);
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "filter delay formats");
    // An impulse on the left alone, after silence: the frame it comes out at, and
    // the two channels there.
    const auto heard = [](Unit& u, std::size_t at, float left, float right,
                          const std::string& what) {
        Buffers b(2, 2, 512);
        bool silent = false;
        for (int block = 0; block < 4; ++block) {
            b.in[0][0] = block == 3 ? 1.f : 0.f;
            check(render(u, b, 512, false, silent), "filter delay render");
        }
        std::size_t t = 0;
        while (t < 511 && std::abs(b.out[0][t]) < 1e-6f && std::abs(b.out[1][t]) < 1e-6f)
            ++t;
        require(t == at && std::abs(b.out[0][t] - left) < 1e-4f &&
                    std::abs(b.out[1][t] - right) < 1e-4f,
                what + " played " + std::to_string(b.out[0][t]) + ", " +
                    std::to_string(b.out[1][t]) + " at frame " + std::to_string(t));
    };
    const auto told = [](Unit& u, double frames, const std::string& what) {
        const auto seconds = u.seconds(kAudioUnitProperty_Latency);
        require(seconds == frames / 48000,
                what + ": the latency is " + std::to_string(seconds * 48000) + " frames");
    };
    const auto set = [](Unit& u, AudioUnitParameterID id, float value) {
        set_parameter(u, id, value);
        require(latency_settled(u), "the Latency work did not finish");
    };
    require(choose(unit, at_100), "the filter at 100");
    // Uninitialized, the host reads what the next start will play.
    set(unit, au::report_filter_delay_parameter, 1);
    told(unit, 100, "uninitialized");
    set(unit, au::report_filter_delay_parameter, 0);
    told(unit, 0, "uninitialized, turned off");
    check(unit.initialize(), "filter delay initialization");
    heard(unit, 100, .5f, 0, "the defaults");
    set(unit, au::width_parameter, 0);
    heard(unit, 100, .25f, .25f, "Width 0%");
    set(unit, au::width_parameter, 200);
    heard(unit, 100, .375f, -.125f, "Width 200%");
    set(unit, au::width_parameter, 100);
    // One tap of a half on each channel is 6.02 dB quieter than its input.
    {
        const au_test::LogSince log(process_log);
        set(unit, au::match_loudness_parameter, 1);
        heard(unit, 100, 1, 0, "Match loudness");
        require(log.text().find("Match loudness turned on: ") != std::string::npos,
                "Match loudness is not logged: " + log.text());
        // From the window: Manual with a Gain and Match loudness at once.
        set(unit, au::gain_mode_parameter, 2);
        const au::ManualLevel level{-20, 0};
        check(AudioUnitSetProperty(unit.get(), au::manual_level_property, kAudioUnitScope_Global, 0,
                                   &level, sizeof level),
              "Manual from the window");
        require(latency_settled(unit), "the window's Manual did not settle");
        require(parameter(unit, au::gain_parameter) == -20 &&
                    parameter(unit, au::gain_mode_parameter) == 0 &&
                    parameter(unit, au::match_loudness_parameter) == 0,
                "the window's Manual did not reach the parameters");
        heard(unit, 100, .05f, 0, "Manual from the window");
        set(unit, au::gain_parameter, 0);
    }
    // Reported: the dry sound, which bypass plays, comes with the filtered one.
    Notifications seen;
    check(AudioUnitAddPropertyListener(unit.get(), kAudioUnitProperty_Latency,
                                       &Notifications::listener, &seen),
          "latency listener");
    {
        const au_test::LogSince log(process_log);
        set(unit, au::report_filter_delay_parameter, 1);
        told(unit, 100, "reported");
        require(seen.of(kAudioUnitProperty_Latency) == 1 &&
                    log.text().find("filter's own delay, 100 frames, is now reported") !=
                        std::string::npos,
                "the host or the log was not told: " + log.text());
    }
    heard(unit, 100, .5f, 0, "with the delay reported, the filter");
    unit.set_bypass(true);
    heard(unit, 100, 1, 0, "with the delay reported, bypass");
    unit.set_bypass(false);
    require(status_text(unit).find("not in use yet") == std::string::npos,
            "Status with the delay reported: " + status_text(unit));
    set(unit, au::latency_parameter, 3);
    told(unit, 356, "with Latency 256");
    set(unit, au::latency_parameter, 0);
    require(choose(unit, at_40), "a file with another delay");
    told(unit, 40, "a file with another delay");
    heard(unit, 40, .5f, 0, "a file with another delay");
    // One that cannot be built is refused, and what plays plays on.
    au::latency_preparation_for_tests = [] { throw std::runtime_error("no memory for the test"); };
    const bool taken = choose(unit, at_100);
    au::latency_preparation_for_tests = nullptr;
    require(!taken, "a file whose processor could not be built was taken");
    told(unit, 40, "after a refused file");
    heard(unit, 40, .5f, 0, "after a refused file");
    // Two that differ have none to report.
    require(choose(unit, at_100, au::compare_property), "a second filter");
    told(unit, 0, "two filters with different delays");
    heard(unit, 40, .5f, 0, "two filters with different delays");
    // The one that plays, at 40, gives way to one with the other's delay.
    require(choose(unit, at_100), "two filters with one delay");
    told(unit, 100, "two filters with one delay");

    // Saved and restored; a project from before the three has them at their
    // defaults, and a preset without settings leaves them.
    set(unit, au::width_parameter, 50);
    set(unit, au::match_loudness_parameter, 1);
    const auto saved = unit.class_info_now();
    Unit copy;
    check(copy.configure(48000, 2, 2, 512), "copy formats");
    check(copy.restore(saved), "restore the three settings");
    const auto settings = [&] {
        return std::array{parameter(copy, au::match_loudness_parameter),
                          parameter(copy, au::width_parameter),
                          parameter(copy, au::report_filter_delay_parameter)};
    };
    require(settings() == std::array{1.f, 50.f, 1.f}, "the three settings are not restored");
    told(copy, 100, "restored before the start");
    check(copy.initialize(), "copy initialization");
    require(copy.load(unit.saved()) == noErr && settings() == std::array{1.f, 50.f, 1.f},
            "a preset without settings changed the three");
    const auto older =
        CFDictionaryCreateMutableCopy(nullptr, 0, static_cast<CFDictionaryRef>(saved));
    std::vector<UInt8> blob;
    for (const UInt32 word : {UInt32{kAudioUnitScope_Global}, UInt32{0}, UInt32{1},
                              UInt32{au::gain_parameter}, std::bit_cast<UInt32>(-6.f)})
        for (int shift = 24; shift >= 0; shift -= 8)
            blob.push_back(static_cast<UInt8>(word >> shift));
    const auto data = CFDataCreate(nullptr, blob.data(), static_cast<CFIndex>(blob.size()));
    CFDictionarySetValue(older, CFSTR(kAUPresetDataKey), data);
    CFRelease(data);
    const auto status = copy.restore(older);
    CFRelease(older);
    CFRelease(saved);
    check(status, "restore an older project");
    require(latency_settled(copy), "the older project did not settle");
    require(settings() == std::array{0.f, 100.f, 0.f} && parameter(copy, au::gain_parameter) == -6,
            "an older project did not set the three to their defaults");
    told(copy, 0, "an older project");
    copy.uninitialize();
    unit.uninitialize();
    std::filesystem::remove_all(folder);
}

// EDGE-20: ClassInfo keeps the speaker settings and "Never play unfiltered
// sound" (state version 7), and a preset without them leaves them alone.
void output_settings_state() {
    const auto play = [](Unit& unit) {
        Buffers b(2, 2, 512);
        for (auto& channel : b.in)
            std::fill(channel.begin(), channel.end(), 1.f);
        bool silent = false;
        for (int block = 0; block < 32; ++block)
            check(render(unit, b, 512, false, silent), "output settings render");
        return std::pair{b.out[0].back(), b.out[1].back()};
    };
    const auto one = unfiltered_configuration(HostLayout{48000, 2, 2}, false);
    auto speakers = state_of(one);
    speakers.outputs = {{"Woofer", -20, 0, true, false}, {"Tweeter", 0, 0, false, true}};
    speakers.never_unfiltered = true;
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "output settings formats");
    check(unit.load(speakers), "a preset with output settings");
    check(unit.initialize(), "output settings initialization");
    const auto expect = [&](Unit& playing, const std::string& what) {
        const auto [left, right] = play(playing);
        require(std::abs(left + .1f) < 1e-4f && right == 0,
                what + ": plays " + std::to_string(left) + " and " + std::to_string(right));
    };
    expect(unit, "trimmed, inverted and muted");
    unit.set_bypass(true);
    const auto bypassed = play(unit);
    require(bypassed.first == 0 && bypassed.second == 0,
            "Bypass plays the input under Never play unfiltered sound");
    unit.set_bypass(false);
    check(unit.load(state_of(one)), "a preset without output settings");
    expect(unit, "a preset without output settings");
    const auto plist = unit.class_info_now();
    Unit reopened;
    check(reopened.configure(48000, 2, 2, 512), "output settings formats");
    const auto restored = reopened.restore(plist);
    CFRelease(plist);
    check(restored, "restoring output settings");
    check(reopened.initialize(), "output settings initialization");
    expect(reopened, "a reopened project");
    require(reopened.saved().outputs == speakers.outputs &&
                reopened.saved().never_unfiltered == true,
            "ClassInfo does not keep the output settings");
    unit.uninitialize();
    reopened.uninitialize();
}

// EDGE-20: an edit the window makes to the outputs (edit_outputs_property)
// plays, is in the next report, and tells the host that the project changed; a
// solo does all but the last, and a refused or damaged edit nothing.
void window_output_edits() {
    using Kind = OutputEdit::Kind;
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "output edit formats");
    check(unit.load(state_of(unfiltered_configuration(HostLayout{48000, 2, 2}, false))),
          "output edit filter");
    check(unit.initialize(), "output edit initialization");
    Notifications seen;
    check(AudioUnitAddPropertyListener(unit.get(), kAudioUnitProperty_ClassInfo,
                                       &Notifications::listener, &seen),
          "property listener");
    const auto send = [&](const std::string& bytes) {
        const auto data = CFDataCreate(nullptr, reinterpret_cast<const UInt8*>(bytes.data()),
                                       static_cast<CFIndex>(bytes.size()));
        const auto status = AudioUnitSetProperty(unit.get(), au::edit_outputs_property,
                                                 kAudioUnitScope_Global, 0, &data, sizeof data);
        CFRelease(data);
        return status == noErr;
    };
    const auto edit = [&](const OutputEdit& e) {
        drain_main();
        seen.clear();
        const bool taken = send(encode_output_edit(e));
        drain_main();
        return taken;
    };
    const auto told = [&] { return seen.of(kAudioUnitProperty_ClassInfo) > 0; };
    require(edit({Kind::mute, 0, true}) && told(), "a mute");
    const auto shown = [&] { return report(unit).speaker_settings; };
    require(shown().settings->front().muted, "a mute is not in the report");
    require(unit.saved().outputs->front().muted, "a mute is not saved");
    require(edit({Kind::solo, 1, true}) && !told() && shown().soloed == std::vector<std::size_t>{1},
            "a solo");
    Buffers b(2, 2, 512);
    for (auto& channel : b.in)
        std::fill(channel.begin(), channel.end(), 1.f);
    bool silent = false;
    for (int block = 0; block < 8; ++block)
        check(render(unit, b, 512, false, silent), "output edit render");
    require(b.out[0].back() == 0 && std::abs(b.out[1].back() - 1) < 1e-4f, "the edits play");
    require(!edit({Kind::trim, 1, false, 3}) && !told(), "a trim that raises");
    require(!send("not an edit"), "a damaged edit");
    unit.uninitialize();
}

// EDGE-20: an aligned copy saved from the window (save_aligned_copy_property)
// and then chosen: it plays as the settings did, Gain is in the parameters in
// Manual, and the settings saved are neutral; the reason for a refusal is read
// back.
void window_aligned_copy() {
    using Kind = OutputEdit::Kind;
    const auto folder = ::convolver::test::create_temp_folder("convolver-au-aligned");
    write_impulse_wav(folder / "one.wav", 48000, 2, 400, 4);
    std::ofstream(folder / "main.cfg") << "48000 2 2 3\n0 0\n0 0\none.wav\n0\n0.0\n0.0\n"
                                          "one.wav\n1\n1.0\n1.0\n";
    const auto copy = (folder / "copy.cfg").string();
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "aligned copy formats");
    check(unit.initialize(), "aligned copy initialization");
    const auto why = [&] {
        CFStringRef text = nullptr;
        UInt32 size = sizeof text;
        check(AudioUnitGetProperty(unit.get(), au::save_aligned_copy_property,
                                   kAudioUnitScope_Global, 0, &text, &size),
              "aligned copy: the reason");
        std::array<char, 1024> bytes{};
        require(text && CFStringGetCString(text, bytes.data(), bytes.size(), kCFStringEncodingUTF8),
                "aligned copy: the reason's text");
        CFRelease(text);
        return std::string(bytes.data());
    };
    require(!choose(unit, "", au::save_aligned_copy_property) &&
                why().starts_with("there is no .cfg to copy\n"),
            "a copy of no filter: " + why());
    require(choose(unit, (folder / "main.cfg").string()), "main.cfg");
    for (const auto& edit :
         {OutputEdit{Kind::trim, 0, false, -6}, OutputEdit{Kind::polarity, 1, true}}) {
        const auto bytes = encode_output_edit(edit);
        const auto data = CFDataCreate(nullptr, reinterpret_cast<const UInt8*>(bytes.data()),
                                       static_cast<CFIndex>(bytes.size()));
        check(AudioUnitSetProperty(unit.get(), au::edit_outputs_property, kAudioUnitScope_Global, 0,
                                   &data, sizeof data),
              "aligned copy: an edit");
        CFRelease(data);
    }
    check(AudioUnitSetParameter(unit.get(), au::gain_mode_parameter, kAudioUnitScope_Global, 0,
                                static_cast<AudioUnitParameterValue>(GainMode::no_clipping), 0),
          "aligned copy: Clip-safe");
    drain_main();
    const auto before = steady_output(unit, 40);
    require(before > .01f, "the alignment does not play");
    require(choose(unit, "", au::save_aligned_copy_property) &&
                choose(unit, copy, au::save_aligned_copy_property) && why() == "\n\n" &&
                !choose(unit, copy, au::save_aligned_copy_property) &&
                why().find("already exists") != std::string::npos,
            "a copy saved once: " + why());
    require(choose(unit, copy), "the copy was refused");
    drain_main();
    require(parameter(unit, au::gain_mode_parameter) ==
                static_cast<AudioUnitParameterValue>(GainMode::set),
            "the copy does not play in Manual");
    const auto after = steady_output(unit, 40);
    require(std::abs(after - before) < 1e-5f,
            "the copy plays at " + std::to_string(after) + ", not " + std::to_string(before));
    require(unit.saved().outputs->front() == HostOutputSettings{},
            "ClassInfo does not hold neutral settings");
    unit.uninitialize();
    std::filesystem::remove_all(folder);
}

// EDGE-19: the window's Previous and Next (previous_property, next_property):
// the other filters of the folder in turn, past what does not suit the unit,
// and from its first for a folder given; a pair and a folder of rates by
// their paths.
void window_steps() {
    const auto folder = ::convolver::test::create_temp_folder("convolver-au-steps");
    const auto make = [&](const std::string& name, int rate, int channels) {
        const auto path = folder / name;
        std::filesystem::create_directories(path.parent_path());
        write_impulse_wav(path, rate, channels, 400);
        return path.string();
    };
    const auto one = make("Halls/a.wav", 48000, 2);
    make("Halls/b.wav", 44100, 2);
    make("Halls/c.wav", 48000, 2);
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "steps formats");
    check(unit.initialize(), "steps initialization");
    require(!choose(unit, "", au::next_property), "stepped with nothing loaded");
    require(choose(unit, one), "a.wav");
    static_cast<void>(steady_output(unit, 1)); // Settled.
    const auto shows = [&](const std::string& name, std::uint64_t position, std::size_t skipped) {
        const auto now = report(unit);
        require(now.filter_name == name && now.step.position == position &&
                    now.step.skipped.size() == skipped && now.step_refused.empty(),
                "a step to " + name + " shows " + now.filter_name + ", " +
                    std::to_string(now.step.position) + " of " + std::to_string(now.step.count) +
                    ", " + std::to_string(now.step.skipped.size()) + " skipped, " +
                    now.step_refused);
    };
    require(choose(unit, "", au::next_property), "Next");
    shows("c.wav", 3, 1);
    require(choose(unit, "", au::next_property), "Next, round to the first");
    shows("a.wav", 1, 0);
    require(choose(unit, "", au::previous_property), "Previous");
    shows("c.wav", 3, 0);
    require(choose(unit, (folder / "Halls").string(), au::next_property), "the folder's first");
    shows("a.wav", 1, 0);
    // ROBUST-66: with nothing else that suits, the window hears why at once.
    const auto alone = make("Alone/a.wav", 48000, 2);
    make("Alone/b.wav", 44100, 2);
    require(choose(unit, alone), "the only one that suits");
    require(!choose(unit, "", au::next_property), "stepped to a filter that does not suit");
    shows("a.wav", 1, 1);
    make("Room/Room 44k.wav", 44100, 2);
    make("Room/Room 48k.wav", 48000, 2);
    require(choose(unit, (folder / "Room").string()), "a folder of rates");
    const auto now = report(unit);
    require(now.filter_name == "Room" && now.list.size() == 2 && now.list[1].plays &&
                !now.step_refused.empty() && !choose(unit, "", au::next_property) &&
                report(unit).filter_name == "Room",
            "a folder of rates shows " + now.filter_name + ", " + now.step_refused);
    unit.uninitialize();
    std::filesystem::remove_all(folder);
}

// EDGE-4: a file the window gives to compare with the filter that plays
// (compare_property), and what it does to the two (edit_comparison_property):
// the first plays on until the other is chosen, removing one leaves the other
// as loud, with its Gain in the parameters, and a file that cannot be read or
// a damaged edit changes nothing.
void window_comparison() {
    using Kind = ComparisonEdit::Kind;
    const auto folder = ::convolver::test::create_temp_folder("convolver-au-comparison");
    const auto one = (folder / "one.wav").string(), two = (folder / "two.wav").string();
    write_impulse_wav(one, 48000, 2, 400);
    write_impulse_wav(two, 48000, 2, 400, 4); // 12 dB louder at 0 Hz.
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "comparison formats");
    check(unit.initialize(), "comparison initialization");
    Notifications seen;
    for (const auto id : {AudioUnitPropertyID{kAudioUnitProperty_ClassInfo},
                          AudioUnitPropertyID{au::load_property}})
        check(AudioUnitAddPropertyListener(unit.get(), id, &Notifications::listener, &seen),
              "comparison listener");
    const auto send = [&](const std::string& bytes) {
        const auto data = CFDataCreate(nullptr, reinterpret_cast<const UInt8*>(bytes.data()),
                                       static_cast<CFIndex>(bytes.size()));
        const auto status = AudioUnitSetProperty(unit.get(), au::edit_comparison_property,
                                                 kAudioUnitScope_Global, 0, &data, sizeof data);
        CFRelease(data);
        return status == noErr;
    };
    const auto compared = [&] { return report(unit).comparison; };
    const auto edit = [&](ComparisonEdit e) {
        e.filters = compared().filters; // What the window shows.
        drain_main();
        seen.clear();
        const bool taken = send(encode_comparison_edit(e));
        drain_main();
        return taken;
    };
    const auto level = [&] { return steady_output(unit, 40); };
    require(choose(unit, one, au::compare_property) && !compared().active,
            "a file to compare with nothing is chosen as any");
    const auto alone = level();
    require(std::abs(alone - .25f) < 1e-4f, "the first plays " + std::to_string(alone));
    const auto name = report(unit).filter_name;
    drain_main();
    seen.clear();
    require(choose(unit, two, au::compare_property), "a file to compare with was refused");
    drain_main();
    require(seen.of(kAudioUnitProperty_ClassInfo) > 0 && seen.of(au::load_property) > 0,
            "nobody was told of the second filter");
    auto now = compared();
    require(now.active && now.sides[0].plays && now.sides[1].title == "two.wav" &&
                report(unit).filter_name == name,
            "the second filter plays, or renamed the first");
    require(edit({.kind = Kind::match_levels, .on = false}), "Match levels off");
    require(edit({.kind = Kind::play, .letter = 1}) && seen.of(kAudioUnitProperty_ClassInfo) > 0 &&
                compared().sides[1].plays,
            "the second side");
    const auto louder = level();
    require(std::abs(louder - 1) < 1e-3f, "the second plays " + std::to_string(louder));
    require(edit({.kind = Kind::match_levels, .on = true}), "Match levels on");
    const auto matched = level();
    require(matched < louder - .1f, "the louder one is not matched");
    // Kept: as loud alone, its Gain now the parameter's.
    require(edit({.kind = Kind::remove, .letter = 0}) && !compared().active, "Remove");
    const auto kept = level();
    const auto gain = parameter(unit, au::gain_parameter);
    require(std::abs(kept - matched) < 1e-3f && gain < -1,
            "kept at " + std::to_string(kept) + ", matched at " + std::to_string(matched) +
                ", Gain " + std::to_string(gain) + " dB");
    require(edit({.kind = Kind::put_back}) && compared().active &&
                parameter(unit, au::gain_parameter) == 0,
            "Put Back");
    const auto before = compared();
    require(!choose(unit, (folder / "none.wav").string(), au::compare_property) &&
                compared() == before,
            "a missing file changed the comparison");
    require(!send("not an edit") && compared() == before, "a damaged edit");
    require(!send(encode_comparison_edit(
                {.kind = Kind::remove, .letter = 0, .filters = before.filters - 1})) &&
                compared() == before,
            "an edit about other filters");
    // A blind comparison: the report names neither filter until Reveal.
    require(edit({.kind = Kind::blind_start, .on = true}) && compared().blind &&
                compared().sides[0].plays && compared().sides[0].title == "1" &&
                compared().sides[1].title == "2",
            "a blind comparison");
    // The host's control tells no more than the window.
    const auto slot_is = [&](AudioUnitParameterValue slot, const std::string& expected) {
        const auto called = value_name(unit, au::filter_slot_parameter, slot);
        require(parameter(unit, au::filter_slot_parameter) == slot && called == expected,
                "Filter Slot is not at " + expected + ": " + called);
    };
    slot_is(0, "A · Blind 1");
    require(!edit({.kind = Kind::match_levels, .on = false}) && compared().blind,
            "another edit during a blind comparison");
    require(!choose(unit, "", au::next_property) && compared().blind,
            "a step through the folder during a blind comparison");
    require(edit({.kind = Kind::play, .letter = 1}) && compared().sides[1].plays, "2");
    slot_is(1, "B · Blind 2");
    require(edit({.kind = Kind::blind_prefer}) && compared().rounds == 1 && compared().answered,
            "an answer");
    require(edit({.kind = Kind::blind_reveal}) && !compared().blind &&
                compared().revealed.starts_with("You preferred ") &&
                compared().sides[0].was + compared().sides[1].was == 3,
            "Reveal: " + compared().revealed);
    unit.uninitialize();
    std::filesystem::remove_all(folder);
}

// EDGE-4: a file that Auto-Reload read again (follow_property) keeps the
// version before beside it. ClassInfo holds only the one that plays, as loud as
// it is heard, which another unit opens as one filter and this one takes back
// without losing the comparison.
void file_versions() {
    using Kind = ComparisonEdit::Kind;
    const auto folder = ::convolver::test::create_temp_folder("convolver-au-versions");
    const auto file = (folder / "room.wav").string();
    write_impulse_wav(file, 48000, 2, 400, 4); // 12 dB louder at 0 Hz.
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "versions formats");
    check(unit.initialize(), "versions initialization");
    Notifications seen;
    check(AudioUnitAddPropertyListener(unit.get(), au::load_property, &Notifications::listener,
                                       &seen),
          "versions listener");
    const auto compared = [&] { return report(unit).comparison; };
    const auto play = [&](std::size_t side) {
        const auto now = compared();
        const auto bytes =
            encode_comparison_edit({.kind = Kind::play,
                                    .letter = static_cast<std::uint32_t>(now.sides.at(side).letter),
                                    .filters = now.filters});
        const auto data = CFDataCreate(nullptr, reinterpret_cast<const UInt8*>(bytes.data()),
                                       static_cast<CFIndex>(bytes.size()));
        const auto status = AudioUnitSetProperty(unit.get(), au::edit_comparison_property,
                                                 kAudioUnitScope_Global, 0, &data, sizeof data);
        CFRelease(data);
        check(status, "versions: a switch");
    };
    require(choose(unit, file), "the file was refused");
    write_impulse_wav(file, 48000, 2, 400);
    drain_main();
    seen.clear();
    require(choose(unit, file, au::follow_property) && compared().versions &&
                compared().sides[1].plays,
            "Auto-Reload kept no version");
    drain_main();
    require(seen.of(au::load_property) > 0, "nobody was told of the new version");
    const auto now = steady_output(unit, 40);
    require(std::abs(now - .25f) < 1e-4f, "the version now plays " + std::to_string(now));
    // The window reads the analyses of both as data (Response).
    const auto bytes_of = [&](AudioUnitPropertyID id) {
        CFDataRef data = nullptr;
        UInt32 bytes = sizeof data;
        std::string read;
        if (AudioUnitGetProperty(unit.get(), id, kAudioUnitScope_Global, 0, &data, &bytes) ==
                noErr &&
            data) {
            read.assign(reinterpret_cast<const char*>(CFDataGetBytePtr(data)),
                        static_cast<std::size_t>(CFDataGetLength(data)));
            CFRelease(data);
        }
        return read;
    };
    ResponseAnalysis::Answer response;
    std::string reads;
    const auto look = [&] {
        response = read_answer(response, bytes_of(au::response_state_property), [&](bool other) {
            reads += other ? 'o' : 'p';
            return bytes_of(other ? au::other_response_property : au::response_property);
        });
    };
    for (int i = 0; i < 6000 && !response.other.response; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        look();
    }
    require(response.response && response.other.response && reads == "po" &&
                response.identity != response.other.identity,
            "the analyses of both: " + reads);
    play(0);
    const auto before = steady_output(unit, 40);
    require(before > .05f && before < .5f, // Matched, from 1.
            "the version before plays " + std::to_string(before));
    const auto was = response;
    look();
    require(response.identity == was.other.identity && response.response == was.other.response &&
                response.other.response == was.response && reads == "po",
            "a switch read them again: " + reads);
    CFPropertyListRef saved = nullptr;
    UInt32 size = sizeof saved;
    check(AudioUnitGetProperty(unit.get(), kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0,
                               &saved, &size),
          "versions: save");
    const auto open = [&](Unit& in) {
        check(AudioUnitSetProperty(in.get(), kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global,
                                   0, &saved, sizeof saved),
              "versions: open");
    };
    play(1);
    open(unit);
    require(compared().versions && compared().sides[0].plays &&
                std::abs(steady_output(unit, 40) - before) < 1e-4f,
            "a restore of the version before");
    Unit again;
    check(again.configure(48000, 2, 2, 512), "versions formats again");
    open(again);
    check(again.initialize(), "versions initialization again");
    const auto opened = steady_output(again, 40);
    require(!report(again).comparison.active && std::abs(opened - before) < 1e-4f,
            "opened again at " + std::to_string(opened));
    CFRelease(saved);
    again.uninitialize();
    unit.uninitialize();
    std::filesystem::remove_all(folder);
}

// PERF-26 (jrp's review of 7bd024f): SaveState encodes outside the lock,
// from a snapshot taken under it. A restore on another thread between the
// two must not reach the ClassInfo being saved: its taps, preset name and
// filter file name all come from the one moment the snapshot was taken,
// and the next save has the restored state. (The settings are Audio Unit
// parameters, which AUBase saves itself, outside the snapshot.)
namespace saving {
Unit* unit = nullptr;
HostState* replacement = nullptr;
std::atomic<int> calls{0};
std::atomic<OSStatus> restored{-1};
void restore_mid_save() noexcept {
    if (calls++ == 0) {
        std::thread other([] { restored = unit->load(*replacement, "Second", "second.wav"); });
        other.join();
    }
}
} // namespace saving
void save_overlapping_replacement() {
    auto first = state_of(stereo(48000));
    first.preset_name = "First";
    auto second = state_of(stereo(48000, 2000));
    second.preset_name = "Second";
    // What each state saves on its own, for comparison.
    // VST3-31: a named preset's filter file name comes only from
    // convolver-filter-name, not from the host's preset name.
    const auto saved_alone = [](const HostState& state, const char* file_name) {
        Unit unit;
        check(unit.configure(48000, 2, 2, 512), "overlapping save: formats");
        check(unit.load(state, state.preset_name, file_name), "overlapping save: load");
        const auto plist = unit.class_info_now();
        const auto file =
            string_value(static_cast<CFDictionaryRef>(plist), presets::au_filter_name_key.data());
        return std::pair(file, encode_host_state(Unit::state_in(plist)));
    };
    const auto alone_first = saved_alone(first, "first.wav");
    const auto alone_second = saved_alone(second, "second.wav");
    require(alone_first.first != alone_second.first && alone_first.second != alone_second.second,
            "overlapping save: the two states save the same filter file name or state");

    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "overlapping save: formats");
    check(unit.load(first, "First", "first.wav"), "overlapping save: first load");
    saving::unit = &unit;
    saving::replacement = &second;
    saving::calls = 0;
    au::saving_for_tests = saving::restore_mid_save;
    const auto plist = unit.class_info_now();
    au::saving_for_tests = nullptr;
    require(saving::calls == 1 && saving::restored == noErr,
            "overlapping save: the restore did not land during the save");
    const auto file =
        string_value(static_cast<CFDictionaryRef>(plist), presets::au_filter_name_key.data());
    const auto during = std::pair(file, encode_host_state(Unit::state_in(plist)));
    require(during == alone_first,
            "overlapping save: taps, preset name and filter file name not from one snapshot");
    const auto next = unit.class_info_now();
    const auto next_file =
        string_value(static_cast<CFDictionaryRef>(next), presets::au_filter_name_key.data());
    require(std::pair(next_file, encode_host_state(Unit::state_in(next))) == alone_second,
            "overlapping save: the next save is not the restored state");
}

// jrp's review of 0.5.5, reproduced through the Audio Unit API: with no
// filter at Gain -20 dB an input of 0.5 played as 0.05 while Status said
// "audio passes unchanged", and after a refused first load at Mix 50% it
// played as 0.25 while Status said "Silent". Status and the start line now
// say what is heard.
void settings_in_diagnostics() {
    const auto contains = [](const std::string& text, const char* part) {
        return text.find(part) != std::string::npos;
    };
    {
        const au_test::LogSince log(process_log);
        Unit unit;
        check(unit.configure(48000, 2, 2, 512), "gain status formats");
        set_parameter(unit, au::gain_parameter, -20);
        check(unit.initialize(), "gain status initialization");
        require(std::abs(steady_output(unit, 3) - .05f) < 1e-5, "Gain -20 dB without a filter");
        const auto shown = status_text(unit);
        require(shown == "No filter: audio passes at -20.0 dB (Gain and Mix). Choose a filter or "
                         "load a Convolver preset.",
                "no filter at Gain -20 dB: " + shown);
        require(contains(log.text(), "No filter. Audio passes at -20.0 dB, set by Gain and "
                                     "Mix. Settings: gain -20 dB, mix 100% wet, latency 0 "
                                     "frames."),
                "start line at Gain -20 dB: " + log.text());
        // Changed while it plays: the next read of Status follows.
        set_parameter(unit, au::gain_parameter, 0);
        require(contains(status_text(unit), "audio passes unchanged"),
                "Status after Gain returned to 0 dB: " + status_text(unit));
        unit.uninitialize();
    }
    const au_test::LogSince log(process_log);
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "mix status formats");
    set_parameter(unit, au::mix_parameter, 50);
    check(unit.initialize(), "mix status initialization");
    // PLUG-42 (jrp, 21 November 2026): the 44.1 kHz preset is kept rather
    // than refused. PLUG-84 (jrp, 6 December 2026): a kept filter that does
    // not suit the host has no dry share, so Mix 50% is silent too, and
    // Status says so (native.host_report's "wrong rate, Mix 50%").
    require(unit.load(state_of(stereo(44100))) == noErr, "a wrong-rate first preset refused");
    require(std::abs(steady_output(unit, 3)) < 1e-6, "Mix 50% after a kept first load");
    const auto shown = status_text(unit);
    // PLUG-44: Status says it waits for settings that suit the kept filter.
    require(shown == "Silent, waiting for 44100 Hz: the host runs at 48000 Hz. Details in the "
                     "Convolver log.",
            "kept first load at Mix 50%: " + shown);
    // Started again, the start line says it is silent, with no dry share.
    unit.uninitialize();
    check(unit.initialize(), "mix status restart");
    require(contains(log.text(), "Convolver plays silence.") &&
                !contains(log.text(), "only the dry signal plays"),
            "start line after a kept first load at Mix 50%: " + log.text());
    require(std::abs(steady_output(unit, 3)) < 1e-6, "Mix 50% after a restart");
    // At Mix 100% it is silent, and Status says so.
    set_parameter(unit, au::mix_parameter, 100);
    require(std::abs(steady_output(unit, 3)) < 1e-6, "Mix 100% after a kept first load");
    require(contains(status_text(unit), "Silent, waiting for 44100 Hz"),
            "Status at Mix 100%: " + status_text(unit));
    unit.uninitialize();
}

// DIAG-1: the read-only Status parameter says in one line why the unit is
// silent or refused a preset, and the Convolver log explains in full.
void status_parameter() {
    const auto contains = [](const std::string& text, const char* part) {
        return text.find(part) != std::string::npos;
    };
    const au_test::LogSince log(process_log);
    Unit unit;
    const auto au = unit.get();
    AudioUnitParameterID ids[9]{};
    UInt32 size = sizeof ids;
    check(AudioUnitGetProperty(au, kAudioUnitProperty_ParameterList, kAudioUnitScope_Global, 0, ids,
                               &size),
          "parameter list");
    // AU-7: the settings first, as generic views list them, then Status.
    require(size == sizeof ids && ids[0] == au::gain_parameter &&
                ids[1] == au::gain_mode_parameter && ids[2] == au::mix_parameter &&
                ids[3] == au::latency_parameter && ids[4] == au::filter_slot_parameter &&
                ids[5] == au::match_loudness_parameter && ids[6] == au::width_parameter &&
                ids[7] == au::report_filter_delay_parameter && ids[8] == au::status_parameter,
            "the parameters should be Gain, Gain mode, Mix, Latency, Filter Slot, Match loudness, "
            "Width, Report filter delay and Status");
    const auto info = parameter_info(unit, au::status_parameter);
    require(info.unit == kAudioUnitParameterUnit_Indexed && info.minValue == 0 &&
                info.maxValue == 7 &&
                (info.flags & kAudioUnitParameterFlag_IsReadable) && // DIAG-40
                !(info.flags & kAudioUnitParameterFlag_IsWritable) &&
                (info.flags & kAudioUnitParameterFlag_ValuesHaveStrings),
            "Status parameter not a read-only indexed parameter");
    CFArrayRef names = nullptr;
    size = sizeof names;
    check(AudioUnitGetProperty(au, kAudioUnitProperty_ParameterValueStrings, kAudioUnitScope_Global,
                               au::status_parameter, &names, &size),
          "Status value strings");
    require(names && CFArrayGetCount(names) == 8, "Status value strings");
    CFRelease(names);
    const auto value = [&] { return status_value(unit); };
    const auto shown = [&] { return status_text(unit); };
    // PLUG-33: the window chooses filter files, so Status names that first.
    require(shown() == "No filter loaded. Choose a filter or load a Convolver preset." &&
                value() == HostStatus::no_filter,
            "status before initialization: " + shown());
    check(unit.configure(48000, 2, 2, 512), "status formats");
    check(unit.initialize(), "status initialization");
    require(contains(shown(), "audio passes unchanged") && contains(log.text(), "Audio Unit #") &&
                contains(log.text(), "Started at 48000 Hz, 2 in, 2 out, blocks of up to 512 "
                                     "frames. No filter. Audio passes unchanged."),
            "empty start not shown or logged: " + shown());
    // A preset for another rate as the first load: silence, said and
    // explained. It is kept rather than refused, and the log says it waits
    // for settings that suit it (PLUG-42, PLUG-84).
    require(unit.load(state_of(stereo(44100))) == noErr, "wrong-rate first preset refused");
    // PLUG-44: Mismatch (DIAG-28), not Load failed, since nothing was refused.
    require(shown() == "Silent, waiting for 44100 Hz: the host runs at 48000 Hz. Details in "
                       "the Convolver log." &&
                value() == HostStatus::mismatch,
            "kept first load not shown: " + shown());
    // PLUG-62: worded as every format words it.
    require(contains(log.text(), "The filter does not suit the host's present audio settings, "
                                 "so Convolver keeps it until they do. Convolver plays silence. "
                                 "The saved filter is for "
                                 "44100 Hz, and the host runs at 48000 Hz.") &&
                contains(log.text(), convolver::kept_restored_sentence),
            "kept first load not logged: " + log.text());
    check(unit.load(state_of(stereo(48000))), "status good preset");
    require(shown() == "Filter loaded: 48000 Hz, 2 in, 2 out." && value() == HostStatus::active,
            "good load not shown: " + shown());
    // A host cannot write the status.
    check(AudioUnitSetParameter(au, au::status_parameter, kAudioUnitScope_Global, 0, 3, 0),
          "Status write");
    require(value() == HostStatus::active, "a host write changed the status");
    // PLUG-22: the host's bypass shows as Bypassed, and switching it off
    // brings Active back. The load just woke the Latency work: while its run
    // holds the lock, the Latency work shows the bypass instead of
    // SetProperty, so the check waits for it (AU-16, the CI failure of 2f3cb80).
    unit.set_bypass(true);
    require(latency_settled(unit), "the Latency work did not finish after bypass");
    require(value() == HostStatus::bypassed && shown() == "Bypassed: the input plays unfiltered.",
            "bypass not shown: " + shown());
    unit.set_bypass(false);
    require(latency_settled(unit), "the Latency work did not finish after bypass off");
    require(value() == HostStatus::active && shown() == "Filter loaded: 48000 Hz, 2 in, 2 out.",
            "bypass off not shown: " + shown());
    // DIAG-40: a filter whose taps are all zero is Silent, at Mix 50% too, as
    // no input feeds its outputs (PLUG-130).
    auto zero = stereo(48000);
    for (auto& path : zero.paths)
        std::fill(path.impulse.begin(), path.impulse.end(), 0.f);
    check(unit.load(state_of(zero)), "status zero preset");
    require(latency_settled(unit), "the Latency work did not finish after the zero preset");
    require(value() == HostStatus::silent && contains(shown(), "The filter plays as silence"),
            "a silent filter at Mix 100% is not Silent: " + shown());
    set_parameter(unit, au::mix_parameter, 50);
    require(latency_settled(unit), "the Latency work did not finish after Mix 50%");
    require(value() == HostStatus::silent && !contains(shown(), "dry signal"),
            "a silent filter at Mix 50% is not Silent: " + shown());
    set_parameter(unit, au::mix_parameter, 100);
    // One whose taps are too large for a gain is silent in Clip-safe at Mix
    // 100%, and Active while Mix lets the dry signal through. A Mix that
    // crosses 100% wakes the Latency work, which updates the Status value.
    Configuration no_gain{48000, 2, 2, 0, {}, {}, {}};
    for (std::size_t ch = 0; ch < 2; ++ch)
        for (int twice = 0; twice < 2; ++twice)
            no_gain.paths.push_back({{3e38f}, {{ch, 1}}, {{ch, 1}}});
    check(unit.load(state_of(no_gain)), "status loud preset");
    set_parameter(unit, au::gain_mode_parameter, 2); // Clip-safe.
    require(latency_settled(unit), "the Latency work did not finish after Clip-safe");
    require(value() == HostStatus::silent && contains(shown(), "no gain for this filter"),
            "a filter without a gain at Mix 100% is not Silent: " + shown());
    set_parameter(unit, au::mix_parameter, 50);
    require(latency_settled(unit), "the Latency work did not finish after Mix 50% without a gain");
    require(value() == HostStatus::active && contains(shown(), "only the dry signal plays"),
            "a filter without a gain at Mix 50% is not Active: " + shown());
    set_parameter(unit, au::mix_parameter, 100);
    require(latency_settled(unit), "the Latency work did not finish after Mix 100%");
    require(value() == HostStatus::silent, "Mix back to 100% is not Silent: " + shown());
    set_parameter(unit, au::gain_mode_parameter, 0);
    check(unit.load(state_of(stereo(48000))), "status good preset again");
    require(latency_settled(unit), "the Latency work did not finish after the good preset");
    require(value() == HostStatus::active, "the good preset again is not Active: " + shown());
    // A preset refused while a filter plays (PLUG-84: for itself, here more
    // inputs than the unit takes): it keeps playing, and both say so.
    require(unit.load(state_of(too_wide(48000))) != noErr, "a 17-input replacement accepted");
    require(contains(shown(), "Load failed, previous filter kept: the filter has 17 in") &&
                contains(log.text(),
                         "Not loaded; the previous filter keeps playing: the filter has 17 inputs"),
            "refused replacement not shown or logged: " + shown());
    // A state refused before it reaches the filter is logged too, with why.
    require(unit.restore(CFSTR("not a preset")) != noErr, "a string accepted as ClassInfo");
    require(
        contains(log.text(), "the saved project or preset is not an Audio Unit preset dictionary."),
        "refused state not logged");
    // Another value reads as its name.
    require(value_name(unit, au::status_parameter, 0) == "Active", "Status value name");
    // DIAG-1, jrp's reproduction: extreme but finite input and filter values
    // overflow the output. It is silenced, Render sets Status to Fault, and
    // the host's request for its text explains in the log.
    auto loud = stereo(48000, 8);
    for (auto& path : loud.paths)
        for (auto& v : path.impulse)
            v = std::numeric_limits<float>::max() / 4;
    check(unit.load(state_of(loud)), "loud preset");
    {
        Buffers b(2, 2, 512);
        bool silent = false;
        for (int block = 0; block < 3; ++block) {
            for (auto& channel : b.in)
                channel.assign(channel.size(), std::numeric_limits<float>::max() / 4);
            check(render(unit, b, 512, false, silent), "overflowing render");
            for (const auto& channel : b.out)
                for (auto v : channel)
                    require(std::isfinite(v), "overflowing output not silenced");
        }
    }
    require(value() == HostStatus::fault, "Render did not set Status to Fault");
    require(!contains(log.text(), "too large to represent"), "fault logged while rendering");
    require(shown() ==
                "Audio fault: output too large, silenced and the filter restarted. Details in "
                "the Convolver log.",
            "fault not shown: " + shown());
    require(contains(log.text(), "the output became too large to represent (") &&
                contains(log.text(), "Lower the level going into Convolver"),
            "fault not logged");
    check(unit.load(state_of(stereo(48000))), "load after a fault");
    require(value() == HostStatus::active && contains(shown(), "Filter loaded"),
            "a load does not clear Audio fault: " + shown());
    // ROBUST-8: a Latency whose processor cannot be built leaves the status
    // as it was. The processor that counted the fault keeps playing, and the
    // load just made cleared it, so Fault does not come back. The load woke
    // the Latency work, so the hook is set only once that has finished.
    require(latency_settled(unit), "the Latency work did not finish after the load");
    au::latency_preparation_for_tests = [] { throw std::runtime_error("no memory for the test"); };
    set_parameter(unit, au::latency_parameter, 5);
    const bool refused = latency_settled(unit);
    au::latency_preparation_for_tests = nullptr;
    require(refused && std::lround(unit.seconds(kAudioUnitProperty_Latency) * 48000) == 0 &&
                contains(log.text(), "Latency 1024 frames could not be applied, so the plug-in "
                                     "keeps 0 frames: no memory for the test"),
            "a Latency that could not be built changed the latency or was not logged");
    require(value() == HostStatus::active && contains(shown(), "Filter loaded"),
            "a Latency that could not be built brought back the Fault a load had cleared: " +
                shown());
    // DIAG-10: Status says the chosen Latency is not in use, as the window does.
    require(contains(shown(), " Latency 1024 frames not in use yet."),
            "Status after a Latency that could not be built: " + shown());
    set_parameter(unit, au::latency_parameter, 0);
    require(latency_settled(unit), "the Latency work did not finish for the default Latency");
    // jrp's review of 0.4.43: Render must not write Fault over Load failed,
    // which comes first; an accepted load releases the signal.
    const auto render_invalid = [&] {
        Buffers b(2, 2, 512);
        bool silent = false;
        for (auto& channel : b.in)
            channel.assign(channel.size(), 0.f);
        b.in[0][0] = std::numeric_limits<float>::quiet_NaN();
        check(render(unit, b, 512, false, silent), "invalid-input render");
    };
    require(unit.load(state_of(too_wide(48000))) != noErr && value() == HostStatus::load_failed,
            "refused replacement before invalid input");
    render_invalid();
    require(value() == HostStatus::load_failed, "Render wrote Fault over Load failed");
    check(unit.load(state_of(stereo(48000))), "good after refusal");
    render_invalid();
    require(value() == HostStatus::fault, "Render did not write Fault after an accepted load");
    unit.uninitialize();
}

// AU-17: a host adds and removes property listeners on its main thread while
// the unit's Latency queue applies choices. The unit tells listeners of its
// own changes on the main thread, so AUBase's unlocked listener list is only
// read where the host changes it (ThreadSanitizer saw the race on main, CI
// run 42512164144 on 8af5efd, when the queue notified itself), and no
// listener is called on another thread, also for a restore made on a worker
// thread. A notice still pending when the unit closes is dropped, not
// delivered to a closed unit.
void listeners_on_main_thread() {
    Notifications kept, churn;
    {
        Unit unit;
        check(AudioUnitAddPropertyListener(unit.get(), kAudioUnitProperty_Latency,
                                           &Notifications::listener, &kept),
              "kept listener");
        // Uninitialized, each new choice changes the reported latency, so
        // each Latency run notifies. The choices skip the default, 0 frames
        // (position 0), and the last differs from it: runs may coalesce, and
        // one that ends where the unit started has nothing to tell.
        for (int i = 0; i < 50; ++i) {
            set_parameter(unit, au::latency_parameter, static_cast<float>(1 + i % 7));
            check(AudioUnitAddPropertyListener(unit.get(), kAudioUnitProperty_Latency,
                                               &Notifications::listener, &churn),
                  "added listener");
            check(AudioUnitRemovePropertyListenerWithUserData(
                      unit.get(), kAudioUnitProperty_Latency, &Notifications::listener, &churn),
                  "removed listener");
        }
        require(latency_settled(unit), "the Latency work for the choices did not finish");
        require(kept.of(kAudioUnitProperty_Latency) > 0, "no Latency notification arrived");
        require(kept.called_off_main() == 0 && churn.called_off_main() == 0,
                "a listener was called off the main thread");

        // A host restores the state on a worker thread, as GarageBand may and
        // the editor tests' responsive() does: the tail and report notices the
        // restore raises reach the listeners afterwards, on the main thread,
        // not on the worker during the call (they did before eb2b4cb). The
        // host changes no listener meanwhile: the Audio Unit SDK's own
        // PresentPreset notice for the restore still runs on the worker.
        Notifications restored;
        const std::array<AudioUnitPropertyID, 2> restore_ids{kAudioUnitProperty_TailTime,
                                                             au::report_property};
        for (const auto id : restore_ids)
            check(AudioUnitAddPropertyListener(unit.get(), id, &Notifications::listener, &restored),
                  "restore listener");
        check(unit.configure(48000, 2, 2, 512), "restore formats");
        drain_main();
        restored.clear();
        OSStatus loaded = noErr;
        std::thread worker([&] { loaded = unit.load(state_of(stereo(48000))); });
        worker.join();
        check(loaded, "restore on a worker thread");
        require(restored.of(kAudioUnitProperty_TailTime) == 0 &&
                    restored.of(au::report_property) == 0,
                "a restore on a worker thread told listeners during the call");
        require(latency_settled(unit), "the restore's Latency run did not finish");
        require(restored.of(kAudioUnitProperty_TailTime) > 0 &&
                    restored.of(au::report_property) > 0,
                "a restore on a worker thread sent no tail or report notification");
        require(restored.called_off_main() == 0,
                "a restore on a worker thread told a listener off the main thread");
        for (const auto id : restore_ids)
            check(AudioUnitRemovePropertyListenerWithUserData(unit.get(), id,
                                                              &Notifications::listener, &restored),
                  "restore listener removed");

        // A run that finishes but whose notice is not yet delivered when the
        // unit closes.
        kept.clear();
        set_parameter(unit, au::latency_parameter, 5);
        require(latency_finished(unit), "the last Latency run did not finish");
    }
    drain_main();
    require(kept.of(kAudioUnitProperty_Latency) == 0, "a notice reached a closed unit's listener");
}

// AU-13: when the Latency work's semaphore, queue or dispatch source cannot be
// created, opening the unit fails cleanly (no crash, hang or inactive source
// released). Closing a unit while Latency work is queued or running finishes.
void latency_queue_lifetime() {
    for (int which = 1; which <= 3; ++which) {
        AudioComponentInstance unit = nullptr;
        au::latency_queue_failure_for_tests = which;
        const auto status = AudioComponentInstanceNew(au_test::component(), &unit);
        au::latency_queue_failure_for_tests = 0;
        if (status == noErr && unit)
            AudioComponentInstanceDispose(unit);
        require(status != noErr, "the unit opened although dispatch object " +
                                     std::to_string(which) + " could not be created");
    }
    const auto one = unfiltered_configuration(HostLayout{48000, 2, 2}, false);
    for (int round = 0; round < 20; ++round) {
        Unit unit;
        check(unit.configure(48000, 2, 2, 512), "formats before closing");
        check(unit.load(state_of(one)), "filter before closing");
        if (round % 2)
            check(unit.initialize(), "initialization before closing");
        // Each choice wakes the Latency work; the unit closes while it is
        // queued or running.
        for (int i = 0; i < 4; ++i)
            set_parameter(unit, au::latency_parameter, static_cast<float>((round + i) % 8));
    }
}

// PLUG-21 (jrp's reviews of db54160 and 5f47ecb): the Latency work held for
// one chosen unit, rather than left to chance as above: at the start of a
// run (au::latency_started_for_tests), or at the end of its locked part
// (au::latency_locked_for_tests, AU-16). A watchdog stops the test, naming
// the step, if one never finishes.
struct LatencyHold {
    enum class At { start, locked };
    std::mutex mutex;
    std::condition_variable changed;
    AudioComponentInstance unit = nullptr; // The unit whose runs are held.
    At at = At::start;                     // Where its runs are held.
    bool released = false, closing = false;
    int runs = 0; // Of that unit.
    // The same count, for a test that waits for a held run without
    // synchronising with it (relaxed: no happens-before edge for
    // ThreadSanitizer, unlike the mutex), formats_while_latency_work_runs.
    std::atomic<int> reached{0};
};
// AU-3: the hooks below are set once in main(), before any unit exists, and
// a test publishes the hold here (HoldScope) only once it is set up. A test that
// set a hook or a plain pointer just before waking the Latency work relied
// on the dispatch source's wake-up to order it before the run, an ordering
// ThreadSanitizer does not see (four reports at 3c57325). The component never
// relies on that wake-up for its own data: the Latency work reads what the
// host thread wrote under the control lock or from atomics.
std::atomic<LatencyHold*> latency_hold{nullptr};
void hold_latency(AudioComponentInstance unit, LatencyHold::At at) noexcept {
    auto* const h = latency_hold.load();
    if (!h)
        return;
    std::unique_lock lock(h->mutex);
    if (unit != h->unit || at != h->at)
        return;
    ++h->runs;
    h->reached.fetch_add(1, std::memory_order_relaxed);
    h->changed.notify_all();
    h->changed.wait(lock, [&] { return h->released; });
}
void closing_latency(AudioComponentInstance unit) noexcept {
    auto* const h = latency_hold.load();
    if (!h)
        return;
    std::lock_guard lock(h->mutex);
    if (unit == h->unit)
        h->closing = true;
    h->changed.notify_all();
}
void release(LatencyHold& hold) {
    {
        std::lock_guard lock(hold.mutex);
        hold.released = true;
    }
    hold.changed.notify_all();
}
// One hold with static storage, so that no run of the Latency work can
// outlive it, published for one test's scope. Leaving the scope, also when a
// check fails, releases a held run before withdrawing the hold, so that
// closing the unit afterwards does not wait for that run for ever.
LatencyHold the_hold;
class HoldScope {
  public:
    HoldScope(AudioComponentInstance unit, LatencyHold::At at) {
        {
            std::lock_guard lock(hold.mutex);
            hold.unit = unit;
            hold.at = at;
            hold.released = hold.closing = false;
            hold.runs = 0;
            hold.reached.store(0, std::memory_order_relaxed);
        }
        latency_hold = &hold;
    }
    ~HoldScope() {
        release(hold);
        latency_hold = nullptr;
    }
    HoldScope(const HoldScope&) = delete;
    HoldScope& operator=(const HoldScope&) = delete;
    LatencyHold& hold = the_hold;
};
void finish_within(std::future<void>&& step, const std::string& what) {
    if (step.wait_for(std::chrono::seconds(60)) != std::future_status::ready) {
        std::cerr << what << " did not finish within 60 s (deadlock)" << std::endl;
        std::_Exit(1);
    }
    step.get();
}
// Returns once `condition` holds for `hold`, within the watchdog.
template <class Condition>
void wait_for_hold(LatencyHold& hold, Condition condition, const std::string& what) {
    finish_within(std::async(std::launch::async,
                             [&] {
                                 std::unique_lock lock(hold.mutex);
                                 hold.changed.wait(lock, condition);
                             }),
                  what);
}
std::unique_ptr<Unit> latency_unit() {
    auto unit = std::make_unique<Unit>();
    check(unit->configure(48000, 2, 2, 512), "formats");
    check(unit->load(state_of(stereo(48000))), "filter");
    check(unit->initialize(), "initialization");
    // The restore wakes the Latency work too; only later changes are held.
    require(latency_settled(*unit), "the restore's Latency run did not finish");
    return unit;
}

// AU-14 (jrp's review of 5f47ecb, his reproduction): one unit's finished
// Latency work does not satisfy another's completion check. A's run is held
// before it reads the settings; B's change finishes; A is still not settled
// until its run is released.
void latency_witness_per_unit() {
    auto a = latency_unit(), b = latency_unit();
    const HoldScope scope(a->get(), LatencyHold::At::start);
    auto& hold = scope.hold;
    set_parameter(*a, au::latency_parameter, 3.f);
    wait_for_hold(hold, [&] { return hold.runs > 0; }, "A's Latency run starting");
    set_parameter(*b, au::latency_parameter, 3.f);
    require(latency_settled(*b), "B's Latency work did not finish while A's was held");
    // A's run is held, so it cannot have finished: a short wait is enough.
    require(!latency_settled(*a, std::chrono::milliseconds(20)),
            "A's held Latency work counted as finished (by B's)");
    release(hold);
    require(latency_settled(*a), "A's Latency work did not finish once released");
}

// Closing a unit at each stage of its Latency work: a run in progress, and a
// run in progress with another change queued behind it. The held run is
// released only once closing has signalled, from inside, that it has
// cancelled the work and is about to wait for the run (jrp's review of
// 5f47ecb: otherwise the run could finish before closing began). So closing
// must wait for the run, and the queued run never starts.
void latency_staged_closing() {
    for (const bool queued : {false, true}) {
        const std::string label = std::string("closing with a Latency run held") +
                                  (queued ? " and one queued" : "") + ": ";
        auto unit = latency_unit();
        const HoldScope scope(unit->get(), LatencyHold::At::start);
        auto& hold = scope.hold;
        set_parameter(*unit, au::latency_parameter, 3.f);
        wait_for_hold(hold, [&] { return hold.runs > 0; }, label + "the Latency run starting");
        if (queued)
            set_parameter(*unit, au::latency_parameter, 5.f);
        auto closed = std::async(std::launch::async, [&] { unit.reset(); });
        wait_for_hold(hold, [&] { return hold.closing; }, label + "closing reaching the held run");
        require(closed.wait_for(std::chrono::seconds(0)) != std::future_status::ready,
                label + "closing finished while a Latency run was held");
        release(hold);
        finish_within(std::move(closed), label + "closing");
        require(hold.runs == 1, label + std::to_string(hold.runs) +
                                    " runs of the Latency work (a queued run started after "
                                    "the work was cancelled)");
    }
}

// AU-16: the CI failure of 2f3cb80 (au.adapter at "bypass not shown"), made
// deterministic. A load wakes the Latency work; its run, with the Latency
// unchanged, is held while it holds the control lock, and the host switches
// bypass meanwhile. SetProperty cannot take the lock and must not wait for
// it; the Status must still follow once the run lets the lock go, though
// that run sets no status of its own.
void bypass_while_latency_work_holds_lock() {
    auto unit = latency_unit();
    for (const bool on : {true, false}) {
        const std::string label = std::string("bypass switched ") + (on ? "on" : "off") +
                                  " while the Latency work held the lock: ";
        const HoldScope scope(unit->get(), LatencyHold::At::locked);
        auto& hold = scope.hold;
        // The held run has already looked for a bypass change, so only a
        // later run, which the setter must ask for, can show this one.
        check(unit->load(state_of(stereo(48000))), "filter");
        wait_for_hold(hold, [&] { return hold.runs > 0; }, label + "the Latency run starting");
        finish_within(std::async(std::launch::async, [&] { unit->set_bypass(on); }),
                      label + "switching bypass");
        release(hold);
        require(latency_settled(*unit), label + "the Latency work did not finish");
        const auto value = status_value(*unit);
        const auto text = status_text(*unit);
        require(on ? value == HostStatus::bypassed &&
                         text == "Bypassed: the input plays unfiltered."
                   : value == HostStatus::active && text == "Filter loaded: 48000 Hz, 2 in, 2 out.",
                label + "the Status says \"" + text + "\"");
    }
}

// AU-20 (pre-1.0 review of 0.19.21): as above with no filter, where the
// Status value is No filter whichever way bypass is set. Its text says
// whether bypass is on, and so does the window's report, so the run that
// shows the bypass tells the host and the window (the report listener here);
// it used to compare the Status values and tell neither.
void bypass_without_filter_while_latency_work_holds_lock() {
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "formats");
    check(unit.initialize(), "initialization");
    Notifications seen;
    check(AudioUnitAddPropertyListener(unit.get(), au::report_property, &Notifications::listener,
                                       &seen),
          "report listener");
    // A Gain mode run with nothing of its own to tell: the mode the unit
    // already plays (one run here first, so a later change to the default
    // or to start-up could not make the held runs below tell anything).
    const auto mode = parameter(unit, au::gain_mode_parameter);
    set_parameter(unit, au::gain_mode_parameter, mode);
    require(latency_settled(unit), "the first Gain mode run did not finish");
    const std::string load = " Choose a filter or load a Convolver preset.";
    for (const bool on : {true, false}) {
        const std::string label = std::string("no filter, bypass switched ") + (on ? "on" : "off") +
                                  " while the Latency work held the lock: ";
        const HoldScope scope(unit.get(), LatencyHold::At::locked);
        auto& hold = scope.hold;
        seen.clear();
        set_parameter(unit, au::gain_mode_parameter, mode);
        wait_for_hold(hold, [&] { return hold.runs > 0; }, label + "the Gain mode run starting");
        finish_within(std::async(std::launch::async, [&] { unit.set_bypass(on); }),
                      label + "switching bypass");
        release(hold);
        require(latency_settled(unit), label + "the Latency work did not finish");
        require(seen.of(au::report_property) > 0,
                label + "neither the host nor the window was told");
        require(status_value(unit) == HostStatus::no_filter, label + "the Status value changed");
        const auto text = status_text(unit);
        require(text == (on ? "No filter. Bypass is on: audio passes unchanged." + load
                            : "No filter: audio passes unchanged." + load),
                label + "the Status says \"" + text + "\"");
    }
}

// AU-23 (the outside review of 19 December 2026): a call that only tries
// the control lock, so as not to wait for a load, must not wait for it when
// it then tells the host and the window either, and must not leave the
// Status stale. The bypass takes the free lock and lets it go; just then
// (au::status_notifying_for_tests) a load takes it and wakes the Latency
// work, which is held while it has the lock, as a load preparing a filter
// would hold it; and the log stops being writable, so the notification has
// a Status change to make that it cannot make without the lock. Switching
// bypass must still return at once, and the Latency work then show that
// the log could not be written. The held run itself, with the Latency
// unchanged, notifies nothing, so only the run the notification asked for
// can show it.
// The hook is set once in main() (AU-3) and acts only on the thread the test
// names, which it names before it starts the call.
std::atomic<std::thread::id> notifying_thread{};
std::promise<void>* notifying = nullptr;
std::shared_future<void> lock_taken;
void hold_notification(AudioComponentInstance) noexcept {
    if (std::this_thread::get_id() != notifying_thread.load())
        return;
    notifying_thread = std::thread::id{};
    notifying->set_value();
    lock_taken.wait();
}
void bypass_while_lock_taken_before_notifying() {
    auto unit = latency_unit();
    require(au_test::report(*unit).log_written, "before the test the log was not written");
    const HoldScope scope(unit->get(), LatencyHold::At::locked);
    auto& hold = scope.hold;
    std::promise<void> reached, taken;
    auto has_reached = reached.get_future();
    notifying = &reached;
    lock_taken = taken.get_future().share();
    // Destroyed after `switching` has joined its thread, so no pointer to
    // `reached` outlives the test.
    struct Forget {
        ~Forget() {
            notifying_thread = std::thread::id{};
            notifying = nullptr;
            lock_taken = {};
        }
    } forget;
    auto switching = std::async(std::launch::async, [&] {
        notifying_thread = std::this_thread::get_id();
        unit->set_bypass(true);
    });
    // Whatever happens below, nothing is left waiting, and the log is
    // writable again (a line written to it says so to host_log_written()).
    namespace fs = std::filesystem;
    const auto permissions = fs::status(process_log).permissions();
    struct Undo {
        std::promise<void>& taken;
        LatencyHold& hold;
        fs::perms permissions;
        ~Undo() {
            try {
                taken.set_value();
            } catch (const std::future_error&) { // Already set.
            }
            release(hold);
            std::error_code ignored;
            fs::permissions(process_log, permissions, ignored);
            convolver::host_log("AU-23 test", "The log is writable again.", false);
        }
    } undo{taken, hold, permissions};
    finish_within(std::async(std::launch::async, [&] { has_reached.wait(); }),
                  "switching bypass reaching its notification");
    // A load, which wakes the Latency work; its run takes the lock and is held.
    check(unit->load(state_of(stereo(48000))), "filter");
    wait_for_hold(hold, [&] { return hold.runs > 0; }, "the Latency run holding the lock");
    // As a log that a full disk or a changed folder stops: read-only, so the
    // next line fails (the runners do not run tests as root).
    fs::permissions(process_log,
                    fs::perms::owner_read | fs::perms::group_read | fs::perms::others_read);
    convolver::host_log("AU-23 test", "This line cannot be written.", false);
    require(!convolver::host_log_written(), "a read-only log could still be written");
    taken.set_value();
    const bool prompt = switching.wait_for(std::chrono::seconds(10)) == std::future_status::ready;
    release(hold);
    finish_within(std::move(switching), "switching bypass");
    require(prompt, "switching bypass waited, in its notification, for the Latency work that "
                    "took the control lock after it");
    require(latency_settled(*unit), "the Latency work did not finish");
    require(!au_test::report(*unit).log_written,
            "the log could not be written while the notification found the lock taken, but "
            "neither it nor the Latency work said so");
    require(status_value(*unit) == HostStatus::bypassed,
            "bypass with the lock taken before notifying: the Status value is not Bypassed");
}

// AU-23: the host sets the stream formats while the Latency work holds the
// control lock, having read the formats, as a host may set a rate while a
// Latency change it made is applied. AUBase stores the formats unguarded, so
// the work must read the copy made under the control lock, never AUBase's.
// Each read of AUBase's formats is recorded
// (au::stream_formats_read_for_tests): only the test's own threads, which set
// them, may make one, and the unfixed component failed here with one read on
// the Latency work's thread (Audio Unit run 50668320253). The test waits for
// the held run through a relaxed counter, so that ThreadSanitizer (au.yml runs
// au.adapter under it) sees nothing but the component order the work's read
// and the host's write; it did not report the unfixed race all the same (run
// 50666853906), so the recorded reads are the check. Every build also checks
// that the formats then take effect.
std::atomic<AudioComponentInstance> formats_unit{nullptr};
std::mutex formats_readers_lock;
std::vector<std::thread::id> formats_readers; // Under formats_readers_lock.
void note_formats_read(AudioComponentInstance unit) noexcept {
    if (unit != formats_unit.load())
        return;
    try {
        const std::lock_guard lock(formats_readers_lock);
        formats_readers.push_back(std::this_thread::get_id());
    } catch (...) {
    }
}
void formats_while_latency_work_runs() {
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "formats");
    check(unit.load(state_of(stereo(48000))), "filter");
    require(latency_settled(unit), "the load's Latency run did not finish");
    {
        const std::lock_guard lock(formats_readers_lock);
        formats_readers.clear();
    }
    formats_unit = unit.get();
    struct Stop {
        ~Stop() {
            formats_unit = nullptr;
        }
    } stop;
    const HoldScope scope(unit.get(), LatencyHold::At::locked);
    auto& hold = scope.hold;
    set_parameter(unit, au::latency_parameter, 3.f);
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
    while (hold.reached.load(std::memory_order_relaxed) == 0) {
        if (std::chrono::steady_clock::now() > deadline) {
            std::cerr << "the Latency run did not reach its hold within 60 s" << std::endl;
            std::_Exit(1);
        }
        std::this_thread::yield();
    }
    // The host's call writes AUBase's formats, then waits for the lock the
    // held run has.
    std::exception_ptr failed;
    std::atomic<std::thread::id> host_id{};
    std::thread host([&] {
        host_id = std::this_thread::get_id();
        try {
            check(unit.configure(44100, 2, 2, 512), "formats while the work holds the lock");
        } catch (...) {
            failed = std::current_exception();
        }
    });
    release(hold);
    host.join();
    if (failed)
        std::rethrow_exception(failed);
    require(latency_settled(unit), "the Latency work did not finish");
    {
        const std::lock_guard lock(formats_readers_lock);
        const auto main_id = std::this_thread::get_id();
        const auto others =
            std::count_if(formats_readers.begin(), formats_readers.end(), [&](std::thread::id id) {
                return id != main_id && id != host_id.load();
            });
        require(others == 0, std::to_string(others) +
                                 " reads of AUBase's stream formats on a thread that does not "
                                 "set them (the Latency work's)");
    }
    check(unit.initialize(), "initialization at the new rate");
    const auto text = status_text(unit);
    require(text.find("44100") != std::string::npos,
            "after formats set while the Latency work held the lock: " + text);
    unit.uninitialize();
}

// PLUG-39 step 4a (PLUG-30): the window's report while the Latency work
// holds the control lock comes at once from the diagnostics snapshot, with
// the bypass set now, instead of waiting for the lock or a cached copy from
// before the last change.
void report_while_latency_work_holds_lock() {
    auto unit = latency_unit();
    const auto report = [&] {
        const auto current = au_test::report(*unit);
        return std::pair(current.status_name, current.filter_rate);
    };
    const HoldScope scope(unit->get(), LatencyHold::At::locked);
    auto& hold = scope.hold;
    check(unit->load(state_of(stereo(48000))), "filter");
    wait_for_hold(hold, [&] { return hold.runs > 0; }, "the Latency run starting");
    std::future<std::pair<std::string, std::string>> active =
        std::async(std::launch::async, report);
    require(active.wait_for(std::chrono::seconds(10)) == std::future_status::ready,
            "the report waited for the held lock");
    const auto [status, rate] = active.get();
    require(status == "Active" && rate == "48000 Hz",
            "the report while the lock was held: " + status + ", " + rate);
    finish_within(std::async(std::launch::async, [&] { unit->set_bypass(true); }),
                  "switching bypass");
    auto bypassed = std::async(std::launch::async, report);
    require(bypassed.wait_for(std::chrono::seconds(10)) == std::future_status::ready,
            "the report waited for the held lock after bypass");
    require(bypassed.get().first == "Bypassed",
            "the report while the lock was held does not follow bypass");
    release(hold);
    require(latency_settled(*unit), "the Latency work did not finish");
}

// ROBUST-17: renders answered without playing the filter are logged, with
// how many and why. One before initialization, which the SDK refuses with
// no processor to count a fault, is logged at the next start. One with more
// frames than the slice, which the SDK refuses before Render and the unit
// sees through Effect::render_entry() even before any render was accepted,
// shows Audio fault, and the next save logs it with its frames; one whose
// buffers do not match the output format, likewise, with its buffers; and
// one Render refuses itself, as its input could not be pulled, with the
// source's error.
void refused_renders_logged() {
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "refused renders: formats");
    Buffers b(2, 2, 1024);
    bool silent = false;
    const au_test::LogSince log(process_log);
    const auto contains = [](const std::string& text, const std::string& part) {
        return text.find(part) != std::string::npos;
    };
    require(render(unit, b, 64, false, silent) == kAudioUnitErr_Uninitialized,
            "refused renders: rendered without initialization");
    check(unit.initialize(), "refused renders: initialization");
    require(contains(log.text(),
                     "The host asked Convolver to process 1 block while it was not running (not "
                     "started, or starting it failed), and Convolver refused them, writing no "
                     "output."),
            "refused renders: a render before initialization was not logged: " + log.text());
    check(unit.load(state_of(stereo(48000))), "refused renders: filter");
    // Before any render the SDK accepted, as with a host whose every render
    // is refused.
    require(render(unit, b, 1024, false, silent) == kAudioUnitErr_TooManyFramesToProcess,
            "refused renders: a render of more frames than the slice was not refused");
    require(status_value(unit) == HostStatus::fault,
            "refused renders: a refused render did not show Audio fault");
    static_cast<void>(unit.saved()); // SaveState explains the faults.
    require(contains(log.text(), "audio that does not match its setup") &&
                contains(log.text(), "The last render it refused had 1024 frames; the host had "
                                     "set up slices of up to 512."),
            "refused renders: the oversized render was not logged with its frames: " + log.text());
    {
        const au_test::LogSince after(process_log);
        check(render(unit, b, 512, false, silent), "refused renders: a good render");
        static_cast<void>(unit.saved());
        require(!contains(after.text(), "The last render it refused"),
                "refused renders: a good render was logged as refused: " + after.text());
    }
    const std::array<float*, 1> one{b.outs[0]};
    require(unit.render(b.ins, one, 512, false, silent) != noErr,
            "refused renders: a render with one output buffer for two channels was played");
    static_cast<void>(unit.saved());
    require(contains(log.text(), "The last render it refused had 1 output buffer, or buffers "
                                 "too small for its 512 frames"),
            "refused renders: the render with too few buffers was not logged: " + log.text());
    // Render's own refusal: the test host's source fails a pull for one
    // input buffer where the format has two.
    const std::array<const float*, 1> one_in{b.ins[0]};
    require(unit.render(one_in, b.outs, 512, false, silent) == kAudio_ParamError,
            "refused renders: a render whose input could not be pulled was played");
    static_cast<void>(unit.saved());
    require(contains(log.text(), "The last render it refused could not get its input: the "
                                 "host's source returned error -50."),
            "refused renders: the render without its input was not logged: " + log.text());
    unit.uninitialize();
}

int main(int argc, char** argv) {
    process_log = au_test::use_test_log("convolver-adapter-tests.log");
    // AU-23: a run that ended while bypass_while_lock_taken_before_notifying
    // had made the log read-only leaves it so; make it writable again.
    {
        std::error_code ignored;
        std::filesystem::permissions(process_log, std::filesystem::perms::owner_write,
                                     std::filesystem::perm_options::add, ignored);
    }
    au::latency_progress_for_tests = record_progress;
    // The holds' hooks (AU-3: set before any unit exists; idle until a test
    // publishes a hold in latency_hold).
    au::latency_started_for_tests = [](AudioComponentInstance unit) noexcept {
        in_latency_work = true;
        hold_latency(unit, LatencyHold::At::start);
    };
    au::latency_locked_for_tests = [](AudioComponentInstance unit) noexcept {
        in_latency_work = false;
        hold_latency(unit, LatencyHold::At::locked);
    };
    au::latency_closing_for_tests = closing_latency;
    au::status_notifying_for_tests = hold_notification; // AU-23, idle until a test names a thread.
    au::stream_formats_read_for_tests = note_formats_read; // AU-23, idle until a test names a unit.
    if (argc == 3 && std::string(argv[1]) == "--end-abruptly")
        return log_then_end(argv[2]);
    const auto failed = convolver::test::run_selected(
        {
            {"channel_capabilities", channel_capabilities},
            {"timing_in_seconds", timing_in_seconds},
            {"class_info", class_info},
            {"bypassed_log_lines", bypassed_log_lines},
            {"rejected_presets", rejected_presets},
            {"bypass_property", bypass_property},
            {"silence_flag", silence_flag},
            {"no_allocation_while_rendering", no_allocation_while_rendering},
            {"layout_probe_before_restore", layout_probe_before_restore},
            {"refused_renders_logged", refused_renders_logged},
            {"failed_initialization", failed_initialization},
            {"status_parameter", status_parameter},
            {"settings_parameters", settings_parameters},
            {"latency_parameter", latency_parameter},
            {"restore_latency_prepared_once", restore_latency_prepared_once},
            {"restored_settings_before_handover", restored_settings_before_handover},
            {"listeners_on_main_thread", listeners_on_main_thread},
            {"latency_queue_lifetime", latency_queue_lifetime},
            {"latency_witness_per_unit", latency_witness_per_unit},
            {"latency_staged_closing", latency_staged_closing},
            {"bypass_while_latency_work_holds_lock", bypass_while_latency_work_holds_lock},
            {"bypass_without_filter_while_latency_work_holds_lock",
             bypass_without_filter_while_latency_work_holds_lock},
            {"bypass_while_lock_taken_before_notifying", bypass_while_lock_taken_before_notifying},
            {"formats_while_latency_work_runs", formats_while_latency_work_runs},
            {"report_while_latency_work_holds_lock", report_while_latency_work_holds_lock},
            {"settings_in_diagnostics", settings_in_diagnostics},
            {"wider_inputs", wider_inputs},
            {"chosen_preset", chosen_preset},
            {"chosen_loud_file", chosen_loud_file},
            {"preset_name_heading", preset_name_heading},
            {"pair_state", pair_state},
            {"filter_slot", filter_slot},
            {"width_match_and_delay", width_match_and_delay},
            {"output_settings_state", output_settings_state},
            {"window_output_edits", window_output_edits},
            {"window_aligned_copy", window_aligned_copy},
            {"window_comparison", window_comparison},
            {"window_steps", window_steps},
            {"file_versions", file_versions},
            {"report_count", report_count},
            {"meters_property", meters_property},
            {"save_overlapping_replacement", save_overlapping_replacement},
            {"chosen_file_kept", chosen_file_kept},
            {"chosen_file_notices", chosen_file_notices},
            {"restored_state_notices", restored_state_notices},
        },
        argc, argv, [] {
            counting = false;
            never_fail = false;
            fail_countdown = 0;
        });
    if (failed)
        return 1;
    std::cout << "Audio Unit adapter checks passed\n";
    return 0;
}
