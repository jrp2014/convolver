// SPDX-License-Identifier: GPL-2.0-or-later
// AU-6: the Cocoa view factory that kAudioUnitProperty_CocoaUI names. Hosts
// load it from the component bundle and ask it for Convolver's window, which
// uses the unit only through the Audio Unit API (properties by value, as
// Apple asks, and the Gain, Mix and Latency parameters), so it also works when the
// host runs the unit in another process (GarageBand does).
#include "convolver_identities.hpp"
#import "diagnostic_view.h"
#include "host_report_codec.hpp"
#include "response_codec.hpp"
#include "view_properties.hpp"
#import <AudioToolbox/AudioUnitUtilities.h>
#include <cmath>
#include <memory>
#include <optional>
#if __has_include(<AudioToolbox/AUCocoaUIView.h>)
#import <AudioToolbox/AUCocoaUIView.h>
#else
#import <AudioUnit/AUCocoaUIView.h>
#endif

#ifndef CONVOLVER_AU_VIEW_FACTORY
#error "CONVOLVER_AU_VIEW_FACTORY names the factory class; plugins/au/CMakeLists.txt defines it."
#endif

namespace {
// A Core Foundation value from one of the unit's custom properties, which
// the caller owns; nullptr if the unit cannot give it.
CFTypeRef property_value(AudioUnit unit, AudioUnitPropertyID id) {
    CFTypeRef value = nullptr;
    UInt32 size = sizeof value;
    if (AudioUnitGetProperty(unit, id, kAudioUnitScope_Global, 0, &value, &size) != noErr)
        return nullptr;
    return value;
}

// One of the unit's settings as the window's slider: its range from the
// unit, with its default (Option-click), its value read and changed through
// the Audio Unit API. AUParameterSet
// tells the host and its other views of each change. PLUG-52: begin and end
// send the parameter's change gestures (AUEventListenerNotify), as Apple asks
// of a view, so a host records a drag as one automation move and Logic's
// Touch and Latch modes know when the user lets go.
CONVOLVER_SETTING* setting(AudioUnit unit, AudioUnitParameterID parameter_id,
                           ConvolverSettingKind kind) {
    AudioUnitParameterInfo info{};
    UInt32 size = sizeof info;
    if (AudioUnitGetProperty(unit, kAudioUnitProperty_ParameterInfo, kAudioUnitScope_Global,
                             parameter_id, &info, &size) != noErr)
        return nil;
    if (info.flags & kAudioUnitParameterFlag_CFNameRelease && info.cfNameString)
        CFRelease(info.cfNameString);
    ConvolverSettingGetter get = ^double(void) {
      AudioUnitParameterValue value = 0;
      return AudioUnitGetParameter(unit, parameter_id, kAudioUnitScope_Global, 0, &value) == noErr
                 ? value
                 : NAN;
    };
    ConvolverSettingSetter set = ^(double value) {
      const AudioUnitParameter parameter{unit, parameter_id, kAudioUnitScope_Global, 0};
      AUParameterSet(nullptr, nullptr, &parameter, static_cast<AudioUnitParameterValue>(value), 0);
    };
    const auto gesture = [unit, parameter_id](AudioUnitEventType type) -> ConvolverSettingGesture {
        return ^(void) {
          AudioUnitEvent event{};
          event.mEventType = type;
          event.mArgument.mParameter = {unit, parameter_id, kAudioUnitScope_Global, 0};
          AUEventListenerNotify(nullptr, nullptr, &event);
        };
    };
    ConvolverSettingGesture begin = gesture(kAudioUnitEvent_BeginParameterChangeGesture);
    ConvolverSettingGesture end = gesture(kAudioUnitEvent_EndParameterChangeGesture);
    CONVOLVER_SETTING* entry = [CONVOLVER_SETTING new];
    entry.kind = kind;
    entry.minimum = info.minValue;
    entry.maximum = info.maxValue;
    entry.initialValue = info.defaultValue;
    entry.readValue = get;
    entry.writeValue = set;
    entry.beginEdit = begin;
    entry.endEdit = end;
    return entry;
}

// A setting chosen from a list, as the window's menu: the item names from
// the unit (kAudioUnitProperty_ParameterValueStrings), the value an item's
// index.
CONVOLVER_SETTING* choice(AudioUnit unit, AudioUnitParameterID parameter_id,
                          ConvolverSettingKind kind) {
    CONVOLVER_SETTING* entry = setting(unit, parameter_id, kind);
    CFArrayRef names = nullptr;
    UInt32 size = sizeof names;
    if (!entry ||
        AudioUnitGetProperty(unit, kAudioUnitProperty_ParameterValueStrings, kAudioUnitScope_Global,
                             parameter_id, &names, &size) != noErr)
        return nil;
    NSArray* titles = CFBridgingRelease(names);
    if (![titles isKindOfClass:[NSArray class]] || titles.count == 0)
        return nil;
    entry.choices = titles;
    return entry;
}
} // namespace

@interface CONVOLVER_AU_VIEW_FACTORY : NSObject <AUCocoaUIBase>
@end

@implementation CONVOLVER_AU_VIEW_FACTORY
- (unsigned)interfaceVersion {
    return 0;
}

// The view opens at its own size (PLUG-110: the user's last, or 560 by
// 640); the host's preferred size is not used (GarageBand offers a large
// one, which left most of the window blank).
- (NSView*)uiViewForAudioUnit:(AudioUnit)unit withSize:(NSSize)size {
    static_cast<void>(size);
    if (!unit)
        return nil;
    const NSRect frame = NSZeroRect;
    // PERF-64: the report read last and its count. The window asks twice a
    // second; while the count stays, the report is neither built, sent nor
    // decoded again. The count is read first, so a change while the report
    // is read gives a new count, and the next read gets the report again.
    struct ReadLast {
        SInt64 count = 0;
        std::optional<convolver::HostReport> report;
    };
    auto last = std::make_shared<ReadLast>();
    ConvolverReportSource report = ^std::optional<convolver::HostReport>(void) {
        SInt64 count = 0;
        id number = CFBridgingRelease(property_value(unit, convolver::au::report_count_property));
        const bool counted =
            [number isKindOfClass:[NSNumber class]] &&
            CFNumberGetValue((__bridge CFNumberRef)number, kCFNumberSInt64Type, &count);
        if (counted && last->report && count == last->count)
            return last->report;
        last->report.reset();
        id value = CFBridgingRelease(property_value(unit, convolver::au::report_property));
        if (![value isKindOfClass:[NSData class]])
            return std::nullopt;
        NSData* data = value;
        try {
            auto read = convolver::decode_report(
                std::string_view(static_cast<const char*>(data.bytes), data.length));
            if (counted) {
                last->report = read;
                last->count = count;
            }
            return read;
        } catch (...) { // Out of memory: no report this time.
            return std::nullopt;
        }
    };
    ConvolverDiagnosticsSource diagnostics = ^NSString*(void) {
      id value = CFBridgingRelease(property_value(unit, convolver::au::diagnostics_property));
      return [value isKindOfClass:[NSString class]] ? value : nil;
    };
    NSMutableArray<CONVOLVER_SETTING*>* settings = [NSMutableArray array];
    if (CONVOLVER_SETTING* gain =
            setting(unit, convolver::identity::au_gain_parameter_id, ConvolverSettingKind::gain))
        [settings addObject:gain];
    if (CONVOLVER_SETTING* mode = choice(unit, convolver::identity::au_gain_mode_parameter_id,
                                         ConvolverSettingKind::gainMode))
        [settings addObject:mode];
    if (CONVOLVER_SETTING* mix =
            setting(unit, convolver::identity::au_mix_parameter_id, ConvolverSettingKind::mix))
        [settings addObject:mix];
    if (CONVOLVER_SETTING* latency = choice(unit, convolver::identity::au_latency_parameter_id,
                                            ConvolverSettingKind::latency))
        [settings addObject:latency];
    // EDGE-14, EDGE-26, EDGE-13: Reverb's, and the box beside Latency.
    if (CONVOLVER_SETTING* match =
            setting(unit, convolver::identity::au_match_loudness_parameter_id,
                    ConvolverSettingKind::matchLoudness)) {
        match.takeMatchedGain = ^(double gain, BOOL on) {
          const convolver::au::ManualLevel level{gain, on ? 1U : 0U};
          AudioUnitSetProperty(unit, convolver::au::manual_level_property, kAudioUnitScope_Global,
                               0, &level, sizeof level);
        };
        [settings addObject:match];
    }
    if (CONVOLVER_SETTING* width =
            setting(unit, convolver::identity::au_width_parameter_id, ConvolverSettingKind::width))
        [settings addObject:width];
    if (CONVOLVER_SETTING* reports =
            setting(unit, convolver::identity::au_report_filter_delay_parameter_id,
                    ConvolverSettingKind::reportFilterDelay))
        [settings addObject:reports];
    // A chosen or dropped file goes to the unit by path, as a property: the
    // unit reads it, so this also works when the host runs it in another process.
    ConvolverFileLoader loader = ^BOOL(NSString* path, BOOL reloaded) {
      CFStringRef value = (__bridge CFStringRef)path;
      return AudioUnitSetProperty(
                 unit, reloaded ? convolver::au::reload_property : convolver::au::load_property,
                 kAudioUnitScope_Global, 0, &value, sizeof value) == noErr;
    };
    // No Bypass checkbox: Audio Unit hosts show their own bypass button
    // (kAudioUnitProperty_BypassEffect).
    CONVOLVER_DIAGNOSTIC_VIEW* view = [[CONVOLVER_DIAGNOSTIC_VIEW alloc] initWithFrame:frame
                                                                                report:report
                                                                           diagnostics:diagnostics
                                                                              settings:settings
                                                                                bypass:nil
                                                                                loader:loader];
    // EDGE-2, PLUG-110: the host's window follows the view's opening size;
    // a host that lets the user resize its window resizes the view with it,
    // and the view lays itself out for whatever size it is given, never
    // setting its own frame again (setFrameSize:), so a host that follows
    // the view's frame gets nothing back from it.
    view.autoresizingMask = NSViewWidthSizable | NSViewHeightSizable;
    // PLUG-10: the Output section reads the meters property each refresh;
    // while a load holds the unit (an error), it shows what it read last.
    auto meters = std::make_shared<std::optional<convolver::HostMeters>>();
    view.meterSource = ^std::optional<convolver::HostMeters>(void) {
        id value = CFBridgingRelease(property_value(unit, convolver::au::meters_property));
        if (![value isKindOfClass:[NSData class]])
            return *meters;
        NSData* data = value;
        try {
            *meters = data.length ? convolver::decode_meters(std::string_view(
                                        static_cast<const char*>(data.bytes), data.length))
                                  : std::nullopt;
        } catch (...) { // Out of memory: what was read last.
        }
        return *meters;
    };
    // Refused while a load holds the unit: the view asks again.
    view.meterReset = ^BOOL {
      const UInt32 any = 1;
      return AudioUnitSetProperty(unit, convolver::au::reset_meters_property,
                                  kAudioUnitScope_Global, 0, &any, sizeof any) == noErr;
    };
    // EDGE-20: what the user does to the outputs goes to the unit as bytes, so
    // this works with the unit in another process too. The reason for a
    // refusal is found here first, since the property's answer has no words.
    view.outputEdit = ^convolver::Advice(const convolver::OutputEdit& edit) {
        auto refused = convolver::output_edit_error(edit);
        if (!refused.empty())
            return refused;
        const std::string bytes = convolver::encode_output_edit(edit);
        NSData* data = [NSData dataWithBytes:bytes.data() length:bytes.size()];
        CFDataRef value = (__bridge CFDataRef)data;
        if (AudioUnitSetProperty(unit, convolver::au::edit_outputs_property, kAudioUnitScope_Global,
                                 0, &value, sizeof value) == noErr)
            return {};
        return {.problem = "The plug-in could not make this change",
                .fix = "Reload the filter and try again."};
    };
    // By path too; the unit is then asked why it was refused.
    view.alignedCopy = ^convolver::Advice(NSString* path) {
        CFStringRef value = (__bridge CFStringRef)path;
        if (AudioUnitSetProperty(unit, convolver::au::save_aligned_copy_property,
                                 kAudioUnitScope_Global, 0, &value, sizeof value) == noErr)
            return {};
        id why = CFBridgingRelease(property_value(unit, convolver::au::save_aligned_copy_property));
        NSArray<NSString*>* parts =
            [why isKindOfClass:[NSString class]] ? [why componentsSeparatedByString:@"\n"] : @[];
        const auto part = [&](NSUInteger i) {
            const char* text = i < parts.count ? parts[i].UTF8String : nullptr;
            return std::string(text ? text : "");
        };
        convolver::Advice refused{.problem = part(0), .cause = part(1), .fix = part(2)};
        if (refused.empty())
            refused.problem = "the plug-in could not write it";
        return refused;
    };
    // EDGE-4: a file to compare with the filter, by path as above, and what the
    // user does to the two, as bytes. The report says beforehand what the unit
    // would refuse, so its answer needs no words here either.
    view.compareLoader = ^BOOL(NSString* path) {
      CFStringRef value = (__bridge CFStringRef)path;
      return AudioUnitSetProperty(unit, convolver::au::compare_property, kAudioUnitScope_Global, 0,
                                  &value, sizeof value) == noErr;
    };
    view.comparisonEdit = ^convolver::Advice(const convolver::ComparisonEdit& edit) {
        const std::string bytes = convolver::encode_comparison_edit(edit);
        NSData* data = [NSData dataWithBytes:bytes.data() length:bytes.size()];
        CFDataRef value = (__bridge CFDataRef)data;
        if (AudioUnitSetProperty(unit, convolver::au::edit_comparison_property,
                                 kAudioUnitScope_Global, 0, &value, sizeof value) == noErr)
            return {};
        return {.problem = "The plug-in could not make this change",
                .fix = "Reload the filter and try again."};
    };
    // EDGE-2 step 7: Response reads the analysis's state each refresh
    // (response_state_property), and the response itself only when it is
    // ready for a filter it has not read (response_property), as values, so
    // this works with the unit in another process too. While a load holds
    // the unit it shows what it read last.
    auto response = std::make_shared<convolver::ResponseAnalysis::Answer>();
    view.responseSource = ^convolver::ResponseAnalysis::Answer(void) {
        id value = CFBridgingRelease(property_value(unit, convolver::au::response_state_property));
        if (![value isKindOfClass:[NSData class]])
            return *response;
        NSData* data = value;
        try {
            auto state = convolver::decode_response_state(
                std::string_view(static_cast<const char*>(data.bytes), data.length));
            if (!state)
                return *response;
            auto& kept = *response;
            const bool same = kept.state == convolver::ResponseAnalysis::State::ready &&
                              kept.response && kept.identity == state->identity;
            if (state->state == convolver::ResponseAnalysis::State::ready && !same) {
                id bytes =
                    CFBridgingRelease(property_value(unit, convolver::au::response_property));
                if (![bytes isKindOfClass:[NSData class]])
                    return kept;
                NSData* body = bytes;
                std::uint64_t identity = 0;
                auto read = convolver::decode_response(
                    std::string_view(static_cast<const char*>(body.bytes), body.length), &identity);
                if (read && identity != state->identity)
                    return kept; // Another filter's: the filter changed between the reads.
                if (!read) {
                    state->state = convolver::ResponseAnalysis::State::failed;
                    state->failure = "Convolver could not read this filter's analysis from the "
                                     "plug-in. It still plays.";
                } else {
                    state->response =
                        std::make_shared<const convolver::FilterResponse>(std::move(*read));
                }
            } else if (same) {
                state->response = kept.response;
            }
            kept = std::move(*state);
        } catch (...) { // Out of memory: what was read last.
        }
        return *response;
    };
    view.responseStop = ^{
      const UInt32 any = 1;
      AudioUnitSetProperty(unit, convolver::au::stop_response_property, kAudioUnitScope_Global, 0,
                           &any, sizeof any);
    };
    [view refresh];
    return view;
}
@end
