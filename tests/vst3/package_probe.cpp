// SPDX-License-Identifier: GPL-2.0-or-later
// The packaged examples through the plug-in, after their filter files are
// gone (tests/release/package_smoke.py): a preset the packaged converter
// wrote is loaded and played against an independent oracle, the instance's
// own saved state is restored into a second instance, and that plays the
// same. With BUNDLE, on Linux, the instances come from the packaged plug-in
// itself, loaded as a host loads it, and the probe then stands in for a
// machine with no desktop (VST3-13): at no point may its process hold a
// desktop library or have started another program.
//
// Usage: convolver_vst3_package_probe PRESET RATE CHANNELS KIND [BUNDLE]
#include "../native/require.hpp"
#include "processor.hpp"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/vstpresetfile.h"
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef CONVOLVER_PROBE_LOADS_BUNDLE
#include "public.sdk/source/vst/hosting/module.h"
#include <regex>
#include <sstream>
#endif
using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace convolver::vst3;
namespace {
using ::convolver::test::require;
struct Tap {
    int position;
    float gain;
};
// The examples' taps (scripts/release/generate_examples.py): identity; the
// echo, half at once and three repeats 0.3 s apart, each half the one before;
// the repeat, half at once and a quarter a quarter of a second later.
std::vector<Tap> taps_of(const std::string& kind, int rate) {
    require(kind == "identity" || kind == "echo" || kind == "repeat",
            "unknown example kind: the probe knows identity, echo and repeat");
    if (kind == "identity")
        return {{0, 1.f}};
    if (kind == "repeat")
        return {{0, .5f}, {rate / 4, .25f}};
    const int step = rate * 3 / 10;
    return {{0, .5f}, {step, .25f}, {2 * step, .125f}, {3 * step, .0625f}};
}

#ifdef CONVOLVER_PROBE_LOADS_BUNDLE
// What a machine with no desktop could not give this process: a desktop
// library mapped into it (tests/window/headless_module.py holds the same
// list for the dynamic linker's own record), or another program started.
void require_no_desktop(const std::filesystem::path& bundle, const std::string& when) {
    static const std::regex desktop(
        "^lib(xcb|X11|Xext|Xau|Xdmcp|Xrender|Xi|Xcursor|Xrandr|xkb|Qt|gtk|gdk|wayland|glib|gobject"
        "|gio|cairo|pango|atk|atspi|dbus|GL|EGL).*");
    std::ifstream maps("/proc/self/maps");
    bool loaded = false;
    for (std::string line; std::getline(maps, line);) {
        const auto slash = line.find('/');
        if (slash == std::string::npos)
            continue;
        const std::filesystem::path mapped(line.substr(slash));
        loaded = loaded || mapped.string().rfind(bundle.string() + "/", 0) == 0;
        require(!std::regex_match(mapped.filename().string(), desktop),
                when + ", the process holds a desktop library: " + mapped.string());
    }
    require(loaded,
            when + ", no library of the packaged plug-in is in the process: " + bundle.string());
    for (const auto& thread : std::filesystem::directory_iterator("/proc/self/task")) {
        std::ifstream children(thread.path() / "children");
        require(children.is_open(), when + ", the list of programs started cannot be read: " +
                                        (thread.path() / "children").string());
        std::string started;
        std::getline(children, started);
        require(started.empty(), when + ", the plug-in has started other programs: " + started);
    }
}
#endif

// One instance from start to finish: given its filter by `restore`, played
// against the oracle, and asked for its state, which is returned.
std::vector<char> played(IComponent& component, HostApplication& context, int rate, int count,
                         const std::string& kind, const std::function<bool(IComponent&)>& restore,
                         const std::string& which) {
    require(component.initialize(&context) == kResultOk, which + ": initialize");
    FUnknownPtr<IAudioProcessor> audio(&component);
    require(audio != nullptr, which + ": the component does not process audio");
    SpeakerArrangement layout = count == 1 ? SpeakerArr::kMono : SpeakerArr::kStereo;
    require(audio->setBusArrangements(&layout, 1, &layout, 1) == kResultOk, which + ": buses");
    require(restore(component), which + ": the filter was not restored");
    component.activateBus(kAudio, kInput, 0, true);
    component.activateBus(kAudio, kOutput, 0, true);
    // The default Latency (zero since PERF-2): a packaged preset holds no settings.
    const int latency = static_cast<int>(convolver::default_host_latency);
    ProcessSetup setup{kOffline, kSample32, 137, static_cast<double>(rate)};
    require(audio->setupProcessing(setup) == kResultOk && component.setActive(true) == kResultOk,
            which + ": activate matching rate/layout");
    require(audio->setProcessing(true) == kResultOk &&
                audio->getLatencySamples() == static_cast<uint32>(latency),
            which + ": latency");
    std::array<float, 137> left{}, right{};
    float* channels[] = {left.data(), right.data()};
    AudioBusBuffers in{}, out{};
    in.numChannels = out.numChannels = count;
    in.channelBuffers32 = out.channelBuffers32 = channels;
    ProcessData data{};
    data.symbolicSampleSize = kSample32;
    data.numInputs = data.numOutputs = 1;
    data.inputs = &in;
    data.outputs = &out;
    // Independent time-domain oracle: channel impulses of 1 and -0.5.
    const auto taps = taps_of(kind, rate);
    const int delay = taps.back().position;
    constexpr std::array<int, 8> blocks{1, 73, 137, 3, 129, 137, 137, 137};
    int position = 0;
    // Past the last tap (for the echo, 0.9 s).
    for (std::size_t b = 0; b < blocks.size() || position <= latency + delay + 137; ++b) {
        const int block = blocks[b % blocks.size()];
        left.fill(0);
        right.fill(0);
        if (position == 0) {
            left[0] = 1;
            right[0] = -.5f;
        }
        in.silenceFlags = position ? static_cast<uint64>((1 << count) - 1) : 0;
        data.numSamples = block;
        require(audio->process(data) == kResultOk, which + ": process");
        for (int i = 0; i < block; ++i) {
            const int sample = position + i;
            float expected = 0.f;
            for (const auto& tap : taps)
                if (sample == latency + tap.position)
                    expected = tap.gain;
            for (int c = 0; c < count; ++c)
                require(std::isfinite(channels[c][i]) &&
                            std::abs(channels[c][i] - expected * (c == 0 ? 1.f : -.5f)) < 1e-5f,
                        which + " disagrees with the independent oracle");
        }
        position += block;
    }
    MemoryStream saved;
    require(component.getState(&saved) == kResultOk, which + ": save state");
    audio->setProcessing(false);
    component.setActive(false);
    require(component.terminate() == kResultOk, which + ": terminate");
    return {saved.getData(), saved.getData() + saved.getSize()};
}

int probe(const std::filesystem::path& path, int rate, int count, const std::string& kind,
          const std::filesystem::path& bundle) {
    try {
        require(count == 1 || count == 2, "mono/stereo only");
        // Before the instances, which hold it until they are released.
        HostApplication context;
        std::function<IPtr<IComponent>()> instance = [] {
            return IPtr<IComponent>(new Processor, false);
        };
        std::function<void(const std::string&)> headless = [](const std::string&) {};
#ifdef CONVOLVER_PROBE_LOADS_BUNDLE
        VST3::Hosting::Module::Ptr module;
        if (!bundle.empty()) {
            std::string error;
            module = VST3::Hosting::Module::create(bundle.string(), error);
            require(module != nullptr, "the packaged plug-in did not load: " + error);
            instance = [&module] {
                return module->getFactory().createInstance<IComponent>(
                    VST3::UID::fromTUID(processor_id.toTUID()));
            };
            const auto folder = std::filesystem::canonical(bundle);
            headless = [folder](const std::string& when) { require_no_desktop(folder, when); };
        }
#else
        require(bundle.empty(), "this build of the probe cannot load a bundle");
#endif
        headless("After the plug-in was loaded");
        std::ifstream file(path, std::ios::binary);
        std::vector<char> bytes((std::istreambuf_iterator<char>(file)), {});
        const auto first = instance();
        require(first != nullptr, "the plug-in gave no processor");
        auto state = played(
            *first, context, rate, count, kind,
            [&bytes](IComponent& component) {
                MemoryStream preset(bytes.data(), static_cast<TSize>(bytes.size()));
                return PresetFile::loadPreset(&preset, processor_id, &component);
            },
            "the packaged preset");
        headless("After the preset was played");
        // The project as a host saves it: the state of the instance that
        // played, restored into a new instance, with the filter's files gone.
        const auto second = instance();
        require(second != nullptr, "the plug-in gave no second processor");
        played(
            *second, context, rate, count, kind,
            [&state](IComponent& component) {
                MemoryStream saved(state.data(), static_cast<TSize>(state.size()));
                return component.setState(&saved) == kResultOk;
            },
            "the saved state in a new instance");
        headless("After the saved state was played");
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
} // namespace
#ifdef _WIN32
int wmain(int argc, wchar_t** argv) {
#else
int main(int argc, char** argv) {
#endif
    if (argc != 5 && argc != 6)
        return 2;
    return probe(argv[1], std::stoi(argv[2]), std::stoi(argv[3]),
                 std::filesystem::path(argv[4]).string(),
                 argc == 6 ? std::filesystem::path(argv[5]) : std::filesystem::path());
}
