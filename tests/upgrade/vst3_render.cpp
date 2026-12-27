// SPDX-License-Identifier: GPL-2.0-or-later
// COMPAT-1: render audio through a VST3 bundle as a host does. The bundle is
// loaded from its file, so the same program renders with a published
// package's plug-in (to capture a release's expected audio) and with the
// plug-in just built (to check it against that capture).
//
// Usage: convolver_vst3_render BUNDLE PRESET RATE INPUTS OUTPUTS IN.f32 OUT.f32 FRAMES
//
// IN.f32 holds the input as interleaved 32-bit floats in native byte order.
// The program restores PRESET (a .vstpreset), plays the input followed by
// silence in host blocks of irregular sizes, drops the latency the plug-in
// reports and writes FRAMES interleaved output frames to OUT.f32. It prints
// the reported latency on stdout.
//
// Usage: convolver_vst3_render --unload-leaked BUNDLE PRESET PRESET2
//
// ROBUST-20: plays PRESET (48 kHz stereo) in real time, restores PRESET2
// while it plays, so that the plug-in's freeing thread runs, and then
// unloads the bundle as a host does (ExitDll or ModuleExit, then FreeLibrary
// or dlclose) without releasing that instance, as a host that leaked it
// would. On Windows, where the library then stays loaded while that thread
// runs, it lets the thread finish and waits for the library to unload on
// it. It fails if this does not finish within 60 s, or the process ends.
#include "../native/require.hpp"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/vstpresetfile.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

using namespace Steinberg;
using namespace Steinberg::Vst;

namespace {
using ::convolver::test::require;

std::vector<char> read_file(const std::string& path) {
    std::ifstream file(path, std::ios::binary);
    require(file.good(), "cannot open " + path);
    return {std::istreambuf_iterator<char>(file), {}};
}

// Discrete channels: the adapter accepts any arrangement with the right count.
SpeakerArrangement arrangement(int channels) {
    return (SpeakerArrangement(1) << channels) - 1;
}

// Host blocks of irregular sizes, so the capture does not depend on one size.
constexpr std::array<int, 8> block_sizes{1, 73, 137, 3, 129, 512, 64, 137};
constexpr int max_block = 512;

int render(const std::vector<std::string>& args) {
    const std::string& bundle = args[0];
    const std::string& preset_path = args[1];
    const int rate = std::stoi(args[2]);
    const int inputs = std::stoi(args[3]);
    const int outputs = std::stoi(args[4]);
    const std::string& input_path = args[5];
    const std::string& output_path = args[6];
    const long long frames = std::stoll(args[7]);
    require(inputs > 0 && inputs <= 32 && outputs > 0 && outputs <= 32 && frames > 0 && rate > 0,
            "invalid rate, channel counts or frame count");

    std::string error;
    auto module = VST3::Hosting::Module::create(bundle, error);
    require(module != nullptr, "cannot load " + bundle + ": " + error);
    const auto factory = module->getFactory();
    const auto classes = factory.classInfos();
    const auto info = std::find_if(classes.begin(), classes.end(), [](const auto& c) {
        return c.category() == kVstAudioEffectClass;
    });
    require(info != classes.end(), "the bundle has no audio processor class");
    auto component = factory.createInstance<IComponent>(info->ID());
    require(component != nullptr, "cannot create the processor");
    FUnknownPtr<IAudioProcessor> processor(component);
    require(processor != nullptr, "the processor has no IAudioProcessor");

    HostApplication host;
    require(component->initialize(&host) == kResultOk, "initialize");
    SpeakerArrangement in_layout = arrangement(inputs), out_layout = arrangement(outputs);
    require(processor->setBusArrangements(&in_layout, 1, &out_layout, 1) == kResultOk,
            "the plug-in refused the channel counts");

    auto preset_bytes = read_file(preset_path);
    MemoryStream preset(preset_bytes.data(), static_cast<TSize>(preset_bytes.size()));
    require(PresetFile::loadPreset(&preset, FUID::fromTUID(info->ID().data()), component),
            "the plug-in refused the preset");

    require(component->activateBus(kAudio, kInput, 0, true) == kResultOk &&
                component->activateBus(kAudio, kOutput, 0, true) == kResultOk,
            "activateBus");
    ProcessSetup setup{kOffline, kSample32, max_block, static_cast<double>(rate)};
    require(processor->setupProcessing(setup) == kResultOk, "setupProcessing");
    require(component->setActive(true) == kResultOk, "the plug-in did not activate");
    require(processor->setProcessing(true) == kResultOk, "setProcessing");
    const long long latency = processor->getLatencySamples();

    const auto input_bytes = read_file(input_path);
    require(input_bytes.size() % (sizeof(float) * static_cast<std::size_t>(inputs)) == 0,
            "the input is not a whole number of frames");
    std::vector<float> input(input_bytes.size() / sizeof(float));
    std::copy(input_bytes.begin(), input_bytes.end(), reinterpret_cast<char*>(input.data()));
    const long long input_frames = static_cast<long long>(input.size()) / inputs;

    const auto ins = static_cast<std::size_t>(inputs), outs = static_cast<std::size_t>(outputs);
    std::vector<std::vector<float>> in_channels(ins, std::vector<float>(max_block));
    std::vector<std::vector<float>> out_channels(outs, std::vector<float>(max_block));
    std::vector<float*> in_pointers, out_pointers;
    for (auto& c : in_channels)
        in_pointers.push_back(c.data());
    for (auto& c : out_channels)
        out_pointers.push_back(c.data());
    AudioBusBuffers in{}, out{};
    in.numChannels = inputs;
    out.numChannels = outputs;
    in.channelBuffers32 = in_pointers.data();
    out.channelBuffers32 = out_pointers.data();
    ProcessData data{};
    data.processMode = kOffline;
    data.symbolicSampleSize = kSample32;
    data.numInputs = data.numOutputs = 1;
    data.inputs = &in;
    data.outputs = &out;

    std::vector<float> result;
    result.reserve(static_cast<std::size_t>(frames * outputs));
    const long long total = latency + frames;
    long long position = 0;
    for (std::size_t b = 0; position < total; ++b) {
        const int block = block_sizes[b % block_sizes.size()];
        const auto block_frames = static_cast<std::size_t>(block);
        bool silent = true;
        for (std::size_t i = 0; i < block_frames; ++i)
            for (std::size_t c = 0; c < ins; ++c) {
                const long long frame = position + static_cast<long long>(i);
                const float v =
                    frame < input_frames ? input[static_cast<std::size_t>(frame) * ins + c] : 0.f;
                in_channels[c][i] = v;
                silent = silent && v == 0.f;
            }
        in.silenceFlags = silent ? (uint64(1) << inputs) - 1 : 0;
        data.numSamples = block;
        require(processor->process(data) == kResultOk, "process");
        for (std::size_t i = 0; i < block_frames; ++i) {
            const long long frame = position + static_cast<long long>(i);
            if (frame >= latency && frame < total)
                for (std::size_t c = 0; c < outs; ++c)
                    result.push_back(out_channels[c][i]);
        }
        position += block;
    }
    processor->setProcessing(false);
    component->setActive(false);
    component->terminate();

    std::ofstream file(output_path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(result.data()),
               static_cast<std::streamsize>(result.size() * sizeof(float)));
    require(file.good(), "cannot write " + output_path);
    std::cout << "latency " << latency << '\n';
    return 0;
}
// Ends the process at once: a thread hung under the Windows loader lock
// would also hang exit(), which takes that lock.
[[noreturn]] void end_now(int code) {
    std::cerr.flush();
#ifdef _WIN32
    TerminateProcess(GetCurrentProcess(), static_cast<UINT>(code));
#endif
    std::_Exit(code);
}

#ifdef _WIN32
// Whether the bundle's library is still loaded in this process.
bool library_loaded(const std::string& bundle) {
    const auto name = std::filesystem::path(bundle).filename().wstring();
    return GetModuleHandleW(name.c_str()) != nullptr;
}
#endif

// The audio a leaked instance's audio thread might still play.
struct Playing {
    std::array<std::vector<float>, 2> in, out;
    std::array<float*, 2> in_pointers{}, out_pointers{};
    AudioBusBuffers in_bus{}, out_bus{};
    ProcessData data{};
    Playing() {
        for (auto& c : in)
            c.assign(max_block, .25f);
        for (auto& c : out)
            c.assign(max_block, 0.f);
        in_pointers = {in[0].data(), in[1].data()};
        out_pointers = {out[0].data(), out[1].data()};
        in_bus.numChannels = out_bus.numChannels = 2;
        in_bus.channelBuffers32 = in_pointers.data();
        out_bus.channelBuffers32 = out_pointers.data();
        data.processMode = kRealtime;
        data.symbolicSampleSize = kSample32;
        data.numInputs = data.numOutputs = 1;
        data.inputs = &in_bus;
        data.outputs = &out_bus;
        data.numSamples = max_block;
    }
    void blocks(IAudioProcessor* processor, int count) {
        for (int b = 0; b < count; ++b)
            require(processor->process(data) == kResultOk, "process");
    }
};

int unload_leaked(const std::vector<std::string>& args) {
    const std::string& bundle = args[0];
    std::string error;
    auto module = VST3::Hosting::Module::create(bundle, error);
    require(module != nullptr, "cannot load " + bundle + ": " + error);
    // Leaked with the instance: never released, as by a host that leaks it.
    IAudioProcessor* leaked = nullptr;
    auto* playing = new Playing;
    {
        const auto factory = module->getFactory();
        const auto classes = factory.classInfos();
        const auto info = std::find_if(classes.begin(), classes.end(), [](const auto& c) {
            return c.category() == kVstAudioEffectClass;
        });
        require(info != classes.end(), "the bundle has no audio processor class");
        auto component = factory.createInstance<IComponent>(info->ID());
        require(component != nullptr, "cannot create the processor");
        FUnknownPtr<IAudioProcessor> processor(component);
        require(processor != nullptr, "the processor has no IAudioProcessor");
        auto* host = new HostApplication;
        require(component->initialize(host) == kResultOk, "initialize");
        SpeakerArrangement stereo = SpeakerArr::kStereo;
        require(processor->setBusArrangements(&stereo, 1, &stereo, 1) == kResultOk, "stereo");
        const auto restore = [&](const std::string& path) {
            auto bytes = read_file(path);
            MemoryStream preset(bytes.data(), static_cast<TSize>(bytes.size()));
            require(PresetFile::loadPreset(&preset, FUID::fromTUID(info->ID().data()), component),
                    "the plug-in refused " + path);
        };
        restore(args[1]);
        require(component->activateBus(kAudio, kInput, 0, true) == kResultOk &&
                    component->activateBus(kAudio, kOutput, 0, true) == kResultOk,
                "activateBus");
        ProcessSetup setup{kRealtime, kSample32, max_block, 48000};
        require(processor->setupProcessing(setup) == kResultOk &&
                    component->setActive(true) == kResultOk &&
                    processor->setProcessing(true) == kResultOk,
                "the plug-in did not start");
        playing->blocks(processor, 8);
        // Silence for longer than the 3 s a replacement can wait for its tail
        // (EDGE-4), so that the few blocks after the unloading are enough to
        // adopt the next filter and finish its crossfade.
        for (auto& c : playing->in)
            c.assign(max_block, 0.f);
        playing->blocks(processor, 4 * 48000 / max_block);
        // A replacement while audio plays, not yet adopted: the plug-in's
        // freeing thread keeps looking for the filter it will retire.
        restore(args[2]);
        component->addRef();
        leaked = processor.get();
        leaked->addRef();
    }
    std::mutex mutex;
    std::condition_variable done;
    bool finished = false;
    std::thread watchdog([&] {
        std::unique_lock lock(mutex);
        if (!done.wait_for(lock, std::chrono::seconds(60), [&] { return finished; })) {
            std::cerr << "error: unloading " << bundle
                      << " with a leaked instance did not finish within 60 s (ROBUST-20)\n";
            end_now(1);
        }
    });
    module.reset(); // ExitDll or ModuleExit, then FreeLibrary or dlclose.
#ifdef _WIN32
    // The C runtime that started the freeing thread holds the library while
    // the thread runs. The thread then ends, and the library unloads, on
    // that thread: forced here by playing the leaked instance on, so that
    // the replacement is adopted and its crossfade retires the filter the
    // thread frees before it returns (a host's own audio thread, or a filter
    // already retired when the host unloads, gives the same order). Before
    // ROBUST-20 the library's closer then joined the thread from itself, and
    // std::thread::join threw, ending the process.
    if (library_loaded(bundle)) {
        playing->blocks(leaked, 8);
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        while (library_loaded(bundle)) {
            if (std::chrono::steady_clock::now() >= until) {
                // Not thrown: the watchdog's thread still runs.
                std::cerr << "error: the library stayed loaded 30 s after its freeing thread had "
                             "nothing left\n";
                end_now(1);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        std::cout << "the library unloaded on its freeing thread\n";
    } else {
        std::cout << "the library unloaded at once: its freeing thread was not running\n";
    }
#endif
    {
        const std::lock_guard lock(mutex);
        finished = true;
    }
    done.notify_one();
    watchdog.join();
    // The process then exits with the instance still alive, as such a host's
    // does; a hang there is CTest's timeout.
    std::cout << "unloaded with a leaked instance\n";
    return 0;
}
} // namespace

int main(int argc, char** argv) {
    if (argc == 5 && std::string(argv[1]) == "--unload-leaked") {
        try {
            return unload_leaked(std::vector<std::string>(argv + 2, argv + argc));
        } catch (const std::exception& e) {
            std::cerr << "error: " << e.what() << '\n';
            return 1;
        }
    }
    if (argc != 9) {
        std::cerr << "usage: " << argv[0]
                  << " BUNDLE PRESET RATE INPUTS OUTPUTS IN.f32 OUT.f32 FRAMES\n"
                  << "       " << argv[0] << " --unload-leaked BUNDLE PRESET PRESET2\n";
        return 2;
    }
    try {
        return render(std::vector<std::string>(argv + 1, argv + argc));
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 1;
    }
}
