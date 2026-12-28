// SPDX-License-Identifier: GPL-2.0-or-later
// A minimal Audio Unit host for the AU tests. The adapter is registered in
// this process with AudioComponentRegister, under the component's permanent
// codes, and driven only through the public Audio Unit API (properties,
// AudioUnitInitialize, AudioUnitRender, AudioUnitReset), as a host would.
#pragma once
#include "convolver/host.hpp"
#include "convolver_identities.hpp"
#include "effect.hpp"
#include "host_report.hpp"
#include "host_report_codec.hpp"
#include "plugins/test_log.hpp"
#include "presets.hpp"
#include <AudioToolbox/AudioToolbox.h>
#include <AudioUnitSDK/AUPlugInDispatch.h>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace convolver::au_test {
inline void check(OSStatus status, const std::string& what) {
    if (status != noErr)
        throw std::runtime_error("AU " + what + " failed with status " + std::to_string(status));
}

inline AudioComponentDescription description() {
    return {identity::four_char(identity::au_type), identity::four_char(identity::au_subtype),
            identity::four_char(identity::au_manufacturer), 0, 0};
}

// Registered once per process. The returned component is used directly, so an
// installed copy of the real bundle with the same codes cannot be picked instead.
inline AudioComponent component() {
    static const AudioComponent registered = [] {
        const auto d = description();
        auto c = au::EffectFactory<au::Effect>::Register(
            d.componentType, d.componentSubType, d.componentManufacturer,
            CFSTR("Convolver: Convolver (test)"), 0x00010000);
        if (!c)
            throw std::runtime_error("AudioComponentRegister failed");
        return c;
    }();
    return registered;
}

inline AudioStreamBasicDescription format(double rate, UInt32 channels) {
    AudioStreamBasicDescription f{};
    f.mSampleRate = rate;
    f.mFormatID = kAudioFormatLinearPCM;
    f.mFormatFlags = static_cast<AudioFormatFlags>(kAudioFormatFlagsNativeFloatPacked) |
                     static_cast<AudioFormatFlags>(kAudioFormatFlagIsNonInterleaved);
    f.mBytesPerPacket = f.mBytesPerFrame = sizeof(float);
    f.mFramesPerPacket = 1;
    f.mChannelsPerFrame = channels;
    f.mBitsPerChannel = 32;
    return f;
}

// The ClassInfo dictionary that a .aupreset from convolver-preset holds,
// with `filter_file` as its filter file name when not empty.
inline CFPropertyListRef class_info(const HostState& state, const std::string& name = "test",
                                    const std::string& filter_file = {}) {
    const auto text = presets::au_preset(state, name, filter_file);
    const auto data = CFDataCreate(nullptr, reinterpret_cast<const UInt8*>(text.data()),
                                   static_cast<CFIndex>(text.size()));
    const auto plist =
        CFPropertyListCreateWithData(nullptr, data, kCFPropertyListImmutable, nullptr, nullptr);
    CFRelease(data);
    if (!plist)
        throw std::runtime_error("the .aupreset text is not a property list");
    return plist;
}

inline CFStringRef state_key() {
    return CFStringCreateWithBytes(
        nullptr, reinterpret_cast<const UInt8*>(presets::au_state_key.data()),
        static_cast<CFIndex>(presets::au_state_key.size()), kCFStringEncodingUTF8, false);
}

// One instance, configured and rendered through the Audio Unit API.
class Unit {
  public:
    Unit() {
        check(AudioComponentInstanceNew(component(), &unit_), "instantiation");
        AURenderCallbackStruct callback{&Unit::pull, this};
        check(AudioUnitSetProperty(unit_, kAudioUnitProperty_SetRenderCallback,
                                   kAudioUnitScope_Input, 0, &callback, sizeof callback),
              "render callback");
        // The host provides the input buffers, so in-place blocks really share memory.
        UInt32 allocate = 0;
        check(AudioUnitSetProperty(unit_, kAudioUnitProperty_ShouldAllocateBuffer,
                                   kAudioUnitScope_Input, 0, &allocate, sizeof allocate),
              "input buffer ownership");
    }
    ~Unit() {
        if (unit_) {
            AudioUnitUninitialize(unit_);
            AudioComponentInstanceDispose(unit_);
        }
    }
    Unit(const Unit&) = delete;
    Unit& operator=(const Unit&) = delete;
    AudioUnit get() const {
        return unit_;
    }

    OSStatus configure(double rate, UInt32 inputs, UInt32 outputs, UInt32 max_frames) {
        auto in = format(rate, inputs), out = format(rate, outputs);
        if (auto s = AudioUnitSetProperty(unit_, kAudioUnitProperty_StreamFormat,
                                          kAudioUnitScope_Input, 0, &in, sizeof in))
            return s;
        if (auto s = AudioUnitSetProperty(unit_, kAudioUnitProperty_StreamFormat,
                                          kAudioUnitScope_Output, 0, &out, sizeof out))
            return s;
        return AudioUnitSetProperty(unit_, kAudioUnitProperty_MaximumFramesPerSlice,
                                    kAudioUnitScope_Global, 0, &max_frames, sizeof max_frames);
    }
    OSStatus initialize() {
        return AudioUnitInitialize(unit_);
    }
    void uninitialize() {
        check(AudioUnitUninitialize(unit_), "uninitialization");
    }
    OSStatus restore(CFPropertyListRef plist) {
        return AudioUnitSetProperty(unit_, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0,
                                    &plist, sizeof plist);
    }
    OSStatus load(const HostState& state, const std::string& name = "test",
                  const std::string& filter_file = {}) {
        const auto plist = class_info(state, name, filter_file);
        const auto status = restore(plist);
        CFRelease(plist);
        return status;
    }
    // The ClassInfo dictionary; the caller releases it.
    CFPropertyListRef class_info_now() {
        CFPropertyListRef plist = nullptr;
        UInt32 size = sizeof plist;
        check(AudioUnitGetProperty(unit_, kAudioUnitProperty_ClassInfo, kAudioUnitScope_Global, 0,
                                   &plist, &size),
              "ClassInfo");
        return plist;
    }
    HostState saved() {
        return state_in(class_info_now());
    }
    // The state a ClassInfo dictionary holds; releases the dictionary.
    static HostState state_in(CFPropertyListRef plist) {
        const auto key = state_key();
        const auto value = CFDictionaryGetValue(static_cast<CFDictionaryRef>(plist), key);
        CFRelease(key);
        if (!value || CFGetTypeID(value) != CFDataGetTypeID()) {
            CFRelease(plist);
            throw std::runtime_error("ClassInfo has no convolver-state entry");
        }
        const auto data = static_cast<CFDataRef>(value);
        const auto bytes = std::span(reinterpret_cast<const std::byte*>(CFDataGetBytePtr(data)),
                                     static_cast<std::size_t>(CFDataGetLength(data)));
        HostState state;
        try {
            state = decode_host_state(bytes);
        } catch (...) {
            CFRelease(plist);
            throw;
        }
        CFRelease(plist);
        return state;
    }
    Float64 seconds(AudioUnitPropertyID id) {
        Float64 value = -1;
        UInt32 size = sizeof value;
        check(AudioUnitGetProperty(unit_, id, kAudioUnitScope_Global, 0, &value, &size),
              "timing property");
        return value;
    }
    // The PLUG-8 failure record, through the unit's test-only property.
    au::TestFailure failure() {
        au::TestFailure value;
        UInt32 size = sizeof value;
        check(AudioUnitGetProperty(unit_, au::test_failure_property, kAudioUnitScope_Global, 0,
                                   &value, &size),
              "test failure property");
        if (size != sizeof value)
            throw std::runtime_error("the test failure property has the wrong size");
        return value;
    }
    void set_bypass(bool on) {
        const UInt32 value = on ? 1 : 0;
        check(AudioUnitSetProperty(unit_, kAudioUnitProperty_BypassEffect, kAudioUnitScope_Global,
                                   0, &value, sizeof value),
              "bypass");
    }
    bool bypass() {
        UInt32 value = 2, size = sizeof value;
        check(AudioUnitGetProperty(unit_, kAudioUnitProperty_BypassEffect, kAudioUnitScope_Global,
                                   0, &value, &size),
              "bypass");
        return value != 0;
    }
    void reset() {
        check(AudioUnitReset(unit_, kAudioUnitScope_Global, 0), "reset");
    }
    // Called inside the input callback, during the unit's Render, as a
    // host's own code there might call back into the unit.
    std::function<void()> while_pulling;
    // One render: planar host buffers (inputs and outputs may be the same
    // memory). `silent_input` marks the pulled input with OutputIsSilence.
    // Returns the status; `silent_output` tells whether the unit flagged its output.
    OSStatus render(std::span<const float* const> in, std::span<float* const> out, UInt32 frames,
                    bool silent_input, bool& silent_output) {
        inputs_ = in;
        frames_ = frames;
        silent_input_ = silent_input;
        // The list's storage is allocated once, so a render allocates nothing
        // in the host either (the no-allocation test counts the whole process).
        if (out.size() > au::max_channels)
            return kAudio_ParamError;
        auto* list = reinterpret_cast<AudioBufferList*>(list_storage_.data());
        list->mNumberBuffers = static_cast<UInt32>(out.size());
        for (std::size_t c = 0; c < out.size(); ++c)
            list->mBuffers[c] = {1, frames * static_cast<UInt32>(sizeof(float)), out[c]};
        AudioTimeStamp time{};
        time.mSampleTime = sample_time_;
        time.mFlags = kAudioTimeStampSampleTimeValid;
        sample_time_ += frames;
        AudioUnitRenderActionFlags flags = 0;
        const auto status = AudioUnitRender(unit_, &flags, &time, 0, frames, list);
        silent_output = (flags & kAudioUnitRenderAction_OutputIsSilence) != 0;
        return status;
    }

  private:
    static OSStatus pull(void* self, AudioUnitRenderActionFlags* flags, const AudioTimeStamp*,
                         UInt32, UInt32 frames, AudioBufferList* list) {
        auto& unit = *static_cast<Unit*>(self);
        if (frames != unit.frames_ || list->mNumberBuffers != unit.inputs_.size())
            return kAudio_ParamError;
        for (UInt32 c = 0; c < list->mNumberBuffers; ++c) {
            // The adapter only reads its input.
            list->mBuffers[c].mData = const_cast<float*>(unit.inputs_[c]);
            list->mBuffers[c].mDataByteSize = frames * sizeof(float);
            list->mBuffers[c].mNumberChannels = 1;
        }
        if (unit.silent_input_)
            *flags |= kAudioUnitRenderAction_OutputIsSilence;
        if (unit.while_pulling)
            unit.while_pulling();
        return noErr;
    }
    AudioUnit unit_ = nullptr;
    alignas(AudioBufferList)
        std::array<std::byte, offsetof(AudioBufferList, mBuffers) +
                                  sizeof(AudioBuffer) * au::max_channels> list_storage_{};
    std::span<const float* const> inputs_;
    UInt32 frames_ = 0;
    bool silent_input_ = false;
    Float64 sample_time_ = 0;
};

// A global parameter's value, set and read as a host does.
inline AudioUnitParameterValue parameter(Unit& unit, AudioUnitParameterID id,
                                         const std::string& what = "parameter value") {
    AudioUnitParameterValue v = -1;
    check(AudioUnitGetParameter(unit.get(), id, kAudioUnitScope_Global, 0, &v), what);
    return v;
}
inline void set_parameter(Unit& unit, AudioUnitParameterID id, AudioUnitParameterValue v,
                          const std::string& what = "set parameter") {
    check(AudioUnitSetParameter(unit.get(), id, kAudioUnitScope_Global, 0, v, 0), what);
}
inline HostStatus status_value(Unit& unit) {
    return static_cast<HostStatus>(
        std::lround(parameter(unit, au::status_parameter, "Status value")));
}

// PLUG-39 step 5: the report property holds encode_report()'s bytes.
inline HostReport report(Unit& unit) {
    CFTypeRef value = nullptr;
    UInt32 size = sizeof value;
    check(AudioUnitGetProperty(unit.get(), au::report_property, kAudioUnitScope_Global, 0, &value,
                               &size),
          "report property");
    if (!value || CFGetTypeID(value) != CFDataGetTypeID())
        throw std::runtime_error("the report is not data");
    const auto data = static_cast<CFDataRef>(value);
    auto decoded =
        decode_report(std::string_view(reinterpret_cast<const char*>(CFDataGetBytePtr(data)),
                                       static_cast<std::size_t>(CFDataGetLength(data))));
    CFRelease(value);
    if (!decoded)
        throw std::runtime_error("the report property does not decode");
    return std::move(*decoded);
}

// The test process's Convolver log, shared with the VST3 tests (CI-28).
using test_log::LogSince;
using test_log::use_test_log;
} // namespace convolver::au_test
