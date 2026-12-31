// SPDX-License-Identifier: GPL-2.0-or-later
// AU-6: Convolver's window and the properties it reads, through the Audio
// Unit API with the unit registered in-process: the report, Copy
// diagnostics and filter file properties, their change notifications, a
// report read that does not wait for a slow load, and the AppKit view
// that the factory makes, attached to an off-screen window, showing the
// status and the full explanation, with working Copy diagnostics and Show
// log buttons. jrp's first GarageBand run is the main case: a stereo preset
// on a mono track plays silence, and the window must say why.
#import <AppKit/AppKit.h>
#import <AudioToolbox/AudioUnitUtilities.h>
#if __has_include(<AudioToolbox/AUCocoaUIView.h>)
#import <AudioToolbox/AUCocoaUIView.h>
#else
#import <AudioUnit/AUCocoaUIView.h>
#endif
#include "../native/editor_log.hpp"
#include "../native/freed_window.h"
#include "../native/require.hpp"
#include "../native/riff_wave.hpp"
#include "../native/temp_path.hpp"
#include "../native/usable_sizes.hpp"
#include "au/au_host.hpp"
#import "diagnostic_view.h"
#include "filter_file.hpp"
#include "host_log.hpp"
#include "host_report.hpp"
#include "window_model.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#define CONVOLVER_TEXT_OF(x) #x
#define CONVOLVER_TEXT(x) CONVOLVER_TEXT_OF(x)

// An off-screen host retaining and showing the same view again.
@interface RetainedHostWindow : NSWindow
@property(nonatomic) BOOL showing;
@end
@implementation RetainedHostWindow
- (BOOL)isVisible {
    return self.showing;
}
- (NSWindowOcclusionState)occlusionState {
    return self.showing ? NSWindowOcclusionStateVisible : 0;
}
@end

using namespace convolver;
using au_test::check;
using au_test::parameter;
using au_test::report;
using au_test::set_parameter;
using au_test::status_value;
using au_test::Unit;

namespace {
using ::convolver::test::require;
using ::convolver::test::rows_text;
using ::convolver::view::response_view_name;
using ::convolver::view::ResponseView;
std::string text(NSString* s) {
    return s ? std::string(s.UTF8String) : std::string();
}
bool contains(NSString* s, const char* part) {
    return s && [s rangeOfString:@(part)].location != NSNotFound;
}
std::string text(const std::string& s) {
    return s;
}
bool contains(const std::string& s, const char* part) {
    return s.find(part) != std::string::npos;
}

Configuration identity(int rate, std::size_t channels) {
    Configuration c{rate, channels, channels, 0, {}, {}, {}};
    for (std::size_t ch = 0; ch < channels; ++ch)
        c.paths.push_back({{1.f, .5f, .25f}, {{ch, 1}}, {{ch, 1}}});
    return c;
}
HostState state_of(const Configuration& c) {
    HostState s;
    s.configuration = c;
    return s;
}

// The Audio facts (label, value, note, "problem" or empty, help, between
// tabs) and reference lines as text, to search.
std::string facts_text(const HostReport& r) {
    std::string text;
    for (const auto& f : r.audio)
        text += f.label + "\t" + f.value + "\t" + f.note + "\t" + (f.problem ? "problem" : "") +
                "\t" + f.help + "\n";
    return text;
}
std::string reference_text(const HostReport& r) {
    std::string text;
    for (const auto& [label, value] : r.reference)
        text += label + ": " + value + "\n";
    return text;
}
NSString* diagnostics(Unit& unit) {
    CFTypeRef value = nullptr;
    UInt32 size = sizeof value;
    check(AudioUnitGetProperty(unit.get(), au::diagnostics_property, kAudioUnitScope_Global, 0,
                               &value, &size),
          "diagnostics property");
    id text = CFBridgingRelease(value);
    require([text isKindOfClass:[NSString class]], "the diagnostics are not a string");
    return text;
}

std::size_t count(const std::string& text, const std::string& part) {
    std::size_t n = 0;
    for (auto at = text.find(part); at != std::string::npos; at = text.find(part, at + 1))
        ++n;
    return n;
}

using ::convolver::test::write_impulse_wav;

// A folder of this process's own for filter files, removed afterwards.
class TemporaryFolder {
  public:
    TemporaryFolder() : path_(::convolver::test::create_temp_folder("convolver-au-files")) {}
    TemporaryFolder(const TemporaryFolder&) = delete;
    TemporaryFolder& operator=(const TemporaryFolder&) = delete;
    ~TemporaryFolder() {
        std::error_code ignored;
        std::filesystem::remove_all(path_, ignored);
    }
    std::filesystem::path operator/(const char* name) const {
        return path_ / name;
    }

  private:
    std::filesystem::path path_;
};

std::string loaded_path(Unit& unit) {
    CFStringRef value = nullptr;
    UInt32 size = sizeof value;
    check(AudioUnitGetProperty(unit.get(), au::load_property, kAudioUnitScope_Global, 0, &value,
                               &size),
          "filter file property");
    NSString* path = CFBridgingRelease(value);
    return text(path);
}

// The reader the unit was built with (CONVOLVER_AU_FILE_READER).
const detail::SoundFiles& unit_reader() {
#if defined(CONVOLVER_AU_READER_LIBSNDFILE)
    return detail::libsndfile_files();
#else
    return detail::audio_toolbox_files();
#endif
}

// One block of silence through an initialized unit, as a host renders.
// PLUG-27: a chosen file that does not suit the unit is refused only once
// the host renders through it; before that it is kept and checked when the
// host initializes the unit.
void render_block(Unit& unit, std::size_t inputs, std::size_t outputs) {
    std::vector<std::vector<float>> in(inputs, std::vector<float>(512)),
        out(outputs, std::vector<float>(512));
    std::vector<const float*> ins;
    std::vector<float*> outs;
    for (auto& b : in)
        ins.push_back(b.data());
    for (auto& b : out)
        outs.push_back(b.data());
    bool silent = false;
    check(unit.render(ins, outs, 512, false, silent), "render");
}

// A file chosen as the window chooses one, without the window.
OSStatus choose(Unit& unit, const std::string& path) {
    NSString* name = @(path.c_str()); // Held for the call.
    CFStringRef value = (__bridge CFStringRef)name;
    return AudioUnitSetProperty(unit.get(), au::load_property, kAudioUnitScope_Global, 0, &value,
                                sizeof value);
}

std::atomic<int> report_changes{0};
void report_changed(void*, AudioUnit, AudioUnitPropertyID id, AudioUnitScope, AudioUnitElement) {
    if (id == au::report_property)
        ++report_changes;
}

// The state notifications hosts may use to mark the project changed.
std::atomic<int> class_info_changes{0}, preset_changes{0};
void state_changed(void*, AudioUnit, AudioUnitPropertyID id, AudioUnitScope, AudioUnitElement) {
    if (id == kAudioUnitProperty_ClassInfo)
        ++class_info_changes;
    if (id == kAudioUnitProperty_PresentPreset)
        ++preset_changes;
}
std::string present_preset(Unit& unit) {
    AUPreset preset{};
    UInt32 size = sizeof preset;
    check(AudioUnitGetProperty(unit.get(), kAudioUnitProperty_PresentPreset, kAudioUnitScope_Global,
                               0, &preset, &size),
          "present preset");
    NSString* name = CFBridgingRelease(preset.presetName);
    return preset.presetNumber == -1 ? text(name) : "factory preset " + text(name);
}

// The properties: types, read-only, notifications, and what they say for a
// stereo preset on a mono track.
void properties(const au_test::LogSince& log) {
    Unit unit;
    for (const auto id : {au::report_property, au::diagnostics_property}) {
        UInt32 size = 0;
        Boolean writable = true;
        check(AudioUnitGetPropertyInfo(unit.get(), id, kAudioUnitScope_Global, 0, &size, &writable),
              "property info " + std::to_string(id));
        require(size == sizeof(CFTypeRef) && !writable, "property info " + std::to_string(id));
    }
    {
        UInt32 size = 0;
        Boolean writable = false;
        check(AudioUnitGetPropertyInfo(unit.get(), au::load_property, kAudioUnitScope_Global, 0,
                                       &size, &writable),
              "filter file property info");
        require(size == sizeof(CFStringRef) && writable, "filter file property info");
        require(loaded_path(unit).empty(), "a filter file before any was chosen");
    }
    // Registered without its bundle, the unit offers no window rather than a
    // bundle it cannot name; auval checks the installed component's.
    UInt32 size = 0;
    require(AudioUnitGetPropertyInfo(unit.get(), kAudioUnitProperty_CocoaUI, kAudioUnitScope_Global,
                                     0, &size, nullptr) != noErr,
            "a window offered without the component bundle");

    auto r = report(unit);
    require(r.status_name == "No filter", "empty: " + text(r.status_name));
    require(contains(r.explanation, "load a Convolver preset"), "empty: " + text(r.explanation));
    require(contains(r.title, "Audio Unit #"), "title: " + text(r.title));

    check(AudioUnitAddPropertyListener(unit.get(), au::report_property, report_changed, nullptr),
          "report listener");
    // A stereo preset, restored before the host sets a mono track's formats,
    // as GarageBand does.
    check(unit.load(state_of(identity(44100, 2))), "stereo preset");
    require(report_changes.load() > 0, "no report change after a load");
    r = report(unit);
    require(r.status_name == "Waiting for host", "before start: " + text(r.status_name));
    check(unit.configure(44100, 1, 1, 512), "mono formats");
    const auto before = report_changes.load();
    check(unit.initialize(), "mono initialization");
    require(report_changes.load() > before, "no report change after initialization");
    r = report(unit);
    // PLUG-44: kept, not refused, so Mismatch (DIAG-28), with the same explanation.
    require(r.status.status == HostStatus::mismatch && r.status_name == "Mismatch" &&
                r.status.text.rfind("Silent, waiting for 2 in, 2 out: the host has 1 in, 1 out.",
                                    0) == 0,
            "mono track: " + text(r.status_name) + ": " + text(r.status.text));
    for (const char* part : {"plays silence", "Put Convolver on a stereo track",
                             "routing settings for stereo input and output"})
        require(contains(r.explanation, part), "mono track explanation lacks \"" +
                                                   std::string(part) +
                                                   "\": " + text(r.explanation));
    require(contains(facts_text(r),
                     "Host channels\t1 in → 1 out\tthe filter has 2 in → 2 out\tproblem\t") &&
                contains(reference_text(r), "Host block size: up to 512 frames"),
            "mono track Audio facts: " + text(facts_text(r)));
    require(contains(reference_text(r), "Software: Convolver "),
            "mono track reference: " + text(reference_text(r)));
    require(r.log_path == log.path().string(), "log path " + text(r.log_path));

    // Copy diagnostics: the report and this instance's log lines, including
    // the start line that explains the silence.
    const auto copied = diagnostics(unit);
    require(contains(copied, "Convolver diagnostics") &&
                contains(copied, "Put Convolver on a stereo track") &&
                contains(copied, "Recent Convolver log lines for Audio Unit #") &&
                contains(copied, "Started at 44100 Hz, 1 in, 1 out"),
            "diagnostics:\n" + text(copied));
    // GarageBand restored the same preset five times in a second on a mono
    // track: the identical failure is logged once, not once per request.
    // PLUG-84: each restore keeps the stereo filter rather than being
    // refused: "Request N: Loaded … Convolver keeps a restored project or
    // preset whatever the host's audio settings, …".
    const char* kept = convolver::kept_restored_sentence;
    const auto before_repeats = count(log.text(), kept);
    for (int i = 0; i < 4; ++i)
        static_cast<void>(unit.load(state_of(identity(44100, 2))));
    // Exactly one: the first repeat follows the start line, whose text
    // differs, and the rest repeat it but for the request's number.
    require(count(log.text(), kept) == before_repeats + 1,
            "repeated identical failures logged:\n" + log.text());
    AudioUnitRemovePropertyListenerWithUserData(unit.get(), au::report_property, report_changed,
                                                nullptr);
    unit.uninitialize();
}

// The view the factory makes for a unit, at no size offered by the host.
CONVOLVER_DIAGNOSTIC_VIEW* open_view(Unit& unit) {
    Class factory_class = NSClassFromString(@CONVOLVER_TEXT(CONVOLVER_AU_VIEW_FACTORY));
    id<AUCocoaUIBase> factory = [[factory_class alloc] init];
    NSView* view = [factory uiViewForAudioUnit:unit.get() withSize:NSZeroSize];
    require(view != nil, "the factory made no view");
    return static_cast<CONVOLVER_DIAGNOSTIC_VIEW*>(view);
}
// An off-screen host window of the view's size, holding the view.
template <class Window = NSWindow>
Window* host_window(NSView* view, NSWindowStyleMask style = NSWindowStyleMaskTitled) {
    Window* host = [[Window alloc] initWithContentRect:view.frame
                                             styleMask:style
                                               backing:NSBackingStoreBuffered
                                                 defer:NO];
    host.releasedWhenClosed = NO;
    [host.contentView addSubview:view];
    return host;
}
// The view opened, within a point, at the size remembered as this screen allows it.
void require_opening_size(CONVOLVER_DIAGNOSTIC_VIEW* view, view::FrameSize remembered,
                          const std::string& what) {
    const NSRect screen = NSScreen.mainScreen.visibleFrame;
    const auto expected = view::opening_size(remembered, {NSWidth(screen), NSHeight(screen)},
                                             [view sizeWithin:NSMakeSize(560, 0)].height);
    require(std::abs(NSWidth(view.frame) - expected.width) <= 1 &&
                std::abs(NSHeight(view.frame) - expected.height) <= 1,
            what + ": the window opened at " + text(NSStringFromRect(view.frame)));
}

// The window the factory makes, as a host would ask for it.
void window() {
    Unit unit;
    Class factory_class = NSClassFromString(@CONVOLVER_TEXT(CONVOLVER_AU_VIEW_FACTORY));
    require(factory_class != nil,
            "no view factory class " CONVOLVER_TEXT(CONVOLVER_AU_VIEW_FACTORY));
    require([factory_class conformsToProtocol:@protocol(AUCocoaUIBase)],
            "the factory is not an AUCocoaUIBase");
    id<AUCocoaUIBase> factory = [[factory_class alloc] init];
    NSView* made = [factory uiViewForAudioUnit:unit.get() withSize:NSMakeSize(0, 0)];
    require([made isKindOfClass:[CONVOLVER_DIAGNOSTIC_VIEW class]], "no Convolver view");
    CONVOLVER_DIAGNOSTIC_VIEW* view = static_cast<CONVOLVER_DIAGNOSTIC_VIEW*>(made);
    // PLUG-110: the opening size, 560 by 640 with no size remembered,
    // whatever size the host offers (jrp's GarageBand run: the first version
    // filled a large window and left it mostly blank); shorter only on a
    // screen with no room for 640 and the host's frame (PLUG-120), as CI's
    // Macs have.
    const double screen_room =
        NSHeight(NSScreen.mainScreen.visibleFrame) - convolver::view::host_frame.height;
    require(NSWidth(view.frame) == 560 && NSHeight(view.frame) <= convolver::view::opening_height &&
                NSHeight(view.frame) >=
                    std::min(convolver::view::opening_height, screen_room) - 0.5,
            "empty window size " + std::to_string(NSWidth(view.frame)) + " x " +
                std::to_string(NSHeight(view.frame)));
    NSView* offered = [factory uiViewForAudioUnit:unit.get() withSize:NSMakeSize(1270, 1120)];
    require(NSEqualSizes(offered.frame.size, view.frame.size), "the host's size was used");
    // AU-26: a host that sizes its window to the view through Auto Layout,
    // as Apple's view hosting does for a unit in another process
    // (GarageBand), with the view in a view controller's view and resizing
    // with it (autoresizingMask). The fitting size is the opening size
    // (the 1.4.68 candidate's was the top line's, 560 by 46, everything
    // under it hidden), and a window made from the controller opens at it
    // and keeps each size given to it afterwards, the view taking that
    // size (at 750, the top line's width held the window 800 wide).
    {
        const NSSize opening = offered.frame.size;
        NSViewController* controller = [[NSViewController alloc] init];
        controller.view = [[NSView alloc] initWithFrame:offered.frame];
        [controller.view addSubview:offered];
        const NSSize fitting = controller.view.fittingSize;
        if (!NSEqualSizes(fitting, opening)) {
            std::string holding; // What decides the height, for the log.
            for (NSLayoutConstraint* c in [offered constraintsAffectingLayoutForOrientation:
                                                       NSLayoutConstraintOrientationVertical])
                holding += "\n  " + text(c.description);
            require(false, "fitted to the view, the window would be " +
                               text(NSStringFromSize(fitting)) + ", not " +
                               text(NSStringFromSize(opening)) +
                               "; vertical constraints:" + holding);
        }
        NSWindow* fitted = [NSWindow windowWithContentViewController:controller];
        fitted.styleMask |= NSWindowStyleMaskResizable;
        fitted.releasedWhenClosed = NO;
        [fitted layoutIfNeeded];
        require(NSEqualSizes(fitted.contentLayoutRect.size, opening),
                "the fitted window opened at " +
                    text(NSStringFromSize(fitted.contentLayoutRect.size)));
        for (const NSSize given : {NSMakeSize(800, 900), NSMakeSize(600, 500)}) {
            [fitted setContentSize:given];
            [fitted layoutIfNeeded];
            require(NSEqualSizes(fitted.contentLayoutRect.size, given) &&
                        NSEqualSizes(offered.frame.size, given),
                    "given " + text(NSStringFromSize(given)) + ", the fitted window is " +
                        text(NSStringFromSize(fitted.contentLayoutRect.size)) + " and the view " +
                        text(NSStringFromSize(offered.frame.size)));
        }
        [fitted close];
        [offered removeFromSuperview];
    }

    auto* host = host_window(view);
    // Light and dark come from the host's window: the view sets no
    // appearance of its own (jrp's GarageBand run showed it dark with macOS
    // set to Light, as GarageBand's own window is).
    NSArray<NSAppearanceName>* both = @[ NSAppearanceNameAqua, NSAppearanceNameDarkAqua ];
    for (NSAppearanceName name in both) {
        host.appearance = [NSAppearance appearanceNamed:name];
        require([[view.effectiveAppearance bestMatchFromAppearancesWithNames:both]
                    isEqualToString:name] &&
                    view.appearance == nil,
                "the window does not follow the host's appearance " + text(name));
    }
    host.appearance = nil;

    // Empty, then the mono-track failure, then a mono filter that plays.
    require([view.statusField.stringValue isEqualToString:@"No filter"],
            "window status " + text(view.statusField.stringValue));
    check(unit.load(state_of(identity(44100, 2))), "stereo preset");
    check(unit.configure(44100, 1, 1, 512), "mono formats");
    check(unit.initialize(), "mono initialization");
    [view refresh];
    // PERF-64 (jrp's review of 6c675f6): the window reads the report's count
    // twice a second and the report only when it moved. Idle refreshes
    // build no report; a Gain the host changed builds exactly one at the
    // next refresh, and the refresh after it none. First until a refresh
    // builds none, at most for a few seconds: the Latency work initialization
    // started may still change what the report says.
    for (int i = 0; i < 50; ++i) {
        const auto before = convolver::host_reports_built();
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        [view refresh];
        if (convolver::host_reports_built() == before)
            break;
    }
    const auto built = convolver::host_reports_built();
    for (int i = 0; i < 4; ++i)
        [view refresh];
    require(convolver::host_reports_built() == built,
            "four idle refreshes built " + std::to_string(convolver::host_reports_built() - built) +
                " reports");
    for (const AudioUnitParameterValue gain : {-6.0F, 0.0F}) {
        const auto before = convolver::host_reports_built();
        set_parameter(unit, au::gain_parameter, gain, "Gain from the host");
        [view refresh];
        require(convolver::host_reports_built() == before + 1,
                "the refresh after a Gain change built " +
                    std::to_string(convolver::host_reports_built() - before) + " reports, not one");
        [view refresh];
        require(convolver::host_reports_built() == before + 1,
                "the refresh after that built a report");
    }
    const auto r = report(unit);
    require([view.statusField.stringValue isEqualToString:@"Mismatch"],
            "window status " + text(view.statusField.stringValue));
    // DIAG-2, PLUG-102: the problems area shows the problem whole: its
    // headline, then what plays, its Cause and Fix as labelled rows and its
    // note, and the button for its fix: a filter for the track's channels
    // puts it right.
    require([view.problemHeadlineField.stringValue isEqualToString:@(r.problem.c_str())] &&
                !r.problem.empty() && !view.problemsArea.hidden &&
                contains(view.explanationView.string, text(r.plays).c_str()) &&
                contains(view.explanationView.string, ("Cause:\t" + text(r.cause)).c_str()) &&
                contains(view.explanationView.string, ("Fix:\t" + text(r.fix)).c_str()) &&
                // DIAG-39: the stereo track in the Fix, the routing settings in the note.
                contains(text(r.fix), "Put Convolver on a stereo track") &&
                contains(view.explanationView.string, "track or routing settings"),
            "window text:\n" + text(view.problemHeadlineField.stringValue) + "\n" +
                text(view.explanationView.string));
    // jrp, 7 November 2026: one button for the fix, in the problems area.
    require(r.action == "choose filter" &&
                [view.problemFixButton.title isEqualToString:@"Choose File…"] &&
                !view.problemFixButton.hidden && view.problemFixButton.isEnabled,
            "fix button: " + text(r.action) + " " + text(view.problemFixButton.title));
    // The Audio facts in plain words, the mismatch marked in words too. The
    // sign is U+26A0 with its text-style selector U+FE0E: NSString matches
    // whole composed characters, so the sign alone would not be found.
    const auto fact = [&](const char* name) -> NSTextField* {
        for (NSUInteger i = 0; i < view.audioLabels.count; ++i)
            if ([view.audioLabels[i].stringValue isEqualToString:@(name)])
                return view.audioValues[i];
        return nil;
    };
    require(
        view.audioLabels.count >= 4 &&
            [view.audioLabels[0].stringValue isEqualToString:@"Host sample rate"] &&
            [fact("Host sample rate").stringValue hasPrefix:@"44100 Hz"] &&
            contains(fact("Host channels").stringValue, "1 in → 1 out") &&
            contains(fact("Host channels").stringValue, "\u26A0\uFE0E") &&
            contains(fact("Host channels").stringValue, "the filter has 2 in → 2 out") &&
            fact("Host channels").toolTip.length > 0 && fact("Routing") != nil &&
            fact("Added delay") == nil,
        "Audio facts: " +
            text([[view.audioLabels valueForKey:@"stringValue"] componentsJoinedByString:@", "]) +
            "\n" +
            text([[view.audioValues valueForKey:@"stringValue"] componentsJoinedByString:@"\n"]));
    require([view.filterNameField.stringValue isEqualToString:@(r.filter_name.c_str())] &&
                [view.filterNameField.stringValue isEqualToString:@"test"],
            "Filter row: " + text(view.filterNameField.stringValue));
    require(contains(view.titleField.stringValue, "Audio Unit #"),
            "window title " + text(view.titleField.stringValue));
    // PLUG-102, EDGE-2: the window opens on Response (decision 24);
    // Speakers has a row for each of the filter's outputs before anything
    // plays; Details hold the Audio facts and Technical details. The
    // problem is in the problems area only, not repeated in Details. The
    // bar says Outputs while no output has a speaker's name (jrp's review
    // of #675).
    const bool named = std::ranges::any_of(
        report(unit).outputs, [](const convolver::HostOutput& o) { return !o.speaker.empty(); });
    require(view.workspaceBar.segmentCount == 4 &&
                [[view.workspaceBar labelForSegment:0] isEqualToString:@"Response"] &&
                [[view.workspaceBar labelForSegment:1]
                    isEqualToString:named ? @"Speakers" : @"Outputs"] &&
                [[view.workspaceBar labelForSegment:3] isEqualToString:@"Details"] &&
                [view.workspaceBar widthForSegment:0] == [view.workspaceBar widthForSegment:1] &&
                [view.workspaceBar widthForSegment:1] == [view.workspaceBar widthForSegment:2] &&
                [view.workspaceBar widthForSegment:0] > 0 &&
                view.workspaceBar.selectedSegment == 0 && !view.responseWorkspace.hidden &&
                view.speakersWorkspace.hidden && view.detailsWorkspace.hidden,
            "the workspace bar");
    [view showWorkspace:1];
    require(view.workspaceBar.selectedSegment == 1 && !view.speakersWorkspace.hidden &&
                view.detailsWorkspace.hidden && contains(rows_text(view), "Out 1") &&
                contains(rows_text(view), "Out 2") &&
                view.speakersWorkspace.lineField.stringValue.length > 0 &&
                view.speakersWorkspace.lineField.stringValue.length <
                    view.speakersWorkspace.lineField.toolTip.length,
            "Speakers shows the outputs: " + rows_text(view));
    const auto in_view = [&](NSView* v) { return [view convertRect:v.bounds fromView:v]; };
    const auto bottom_inside = [&](const char* where) {
        // PLUG-102: the last setting ends inside the view, 12 points above
        // its bottom edge (decision 20), whatever the workspace shows.
        const NSRect last = NSUnionRect(in_view(view.settingMenus.lastObject),
                                        in_view(view.settingValues.lastObject));
        require(NSMaxY(last) <= NSHeight(view.frame) - 12 + 1 &&
                    NSMaxY(last) >= NSHeight(view.frame) - 12 - 8,
                std::string(where) + ": the last setting " + text(NSStringFromRect(last)) +
                    " in a view " + text(NSStringFromRect(view.frame)));
    };
    bottom_inside("Speakers");
    // PLUG-110: the frame, the bar and playback stay where they are as the
    // workspace changes.
    const NSRect on_speakers = view.frame;
    const NSRect bar_then = in_view(view.workspaceBar);
    const NSRect gain_then = in_view(view.settingSliders[0]);
    [view showWorkspace:3];
    require(view.detailsWorkspace.superview && !view.detailsWorkspace.hidden &&
                view.speakersWorkspace.hidden && view.responseWorkspace.hidden &&
                NSEqualRects(view.frame, on_speakers) &&
                NSEqualRects(in_view(view.workspaceBar), bar_then) &&
                NSEqualRects(in_view(view.settingSliders[0]), gain_then),
            "Details replace Speakers in the same frame: " + text(NSStringFromRect(view.frame)));
    bottom_inside("Details");
    // Everything sits inside the view, top to bottom: the top line, the
    // problems area with its text, then in Details the Audio facts and
    // Technical details with its buttons, then playback. Frames in the
    // view's own (flipped) coordinates, as the controls sit in stack views.
    const NSRect copy = in_view(view.diagnosticsButton), log_button = in_view(view.logButton),
                 explained = in_view(view.explanationView.enclosingScrollView),
                 audio = in_view(view.audioValues.lastObject),
                 disclosure = in_view(view.referenceButton), area = in_view(view.problemsArea),
                 name = in_view(view.filterNameField), status = in_view(view.statusField),
                 gain_row = in_view(view.settingSliders[0]);
    // PLUG-110: Details may be longer than the workspace, which scrolls:
    // playback is under the workspace, whatever it holds.
    const NSRect shown_workspace = in_view(view.detailsWorkspace.enclosingScrollView);
    const auto frames = [&] {
        return "view " + text(NSStringFromRect(view.frame)) + ", area " +
               text(NSStringFromRect(area)) + ", text " + text(NSStringFromRect(explained)) +
               ", last fact " + text(NSStringFromRect(audio)) + ", Copy Diagnostics " +
               text(NSStringFromRect(copy)) + ", Show Log " + text(NSStringFromRect(log_button)) +
               ", workspace " + text(NSStringFromRect(shown_workspace)) + ", Gain " +
               text(NSStringFromRect(gain_row));
    };
    require(view.isFlipped && NSMaxX(log_button) <= NSWidth(view.frame) &&
                NSMinX(copy) > NSWidth(view.frame) / 3 && NSMinY(name) >= 0 &&
                std::abs(NSMidY(name) - NSMidY(status)) < 6 && NSMinX(status) > NSMaxX(name) &&
                NSMinY(area) >= NSMaxY(name) && NSMinY(explained) > NSMinY(area) &&
                NSMaxY(explained) <= NSMaxY(area) && NSMaxX(explained) <= NSMaxX(area) &&
                NSMinY(audio) > NSMaxY(area) && NSMinY(copy) > NSMaxY(audio) &&
                NSMinY(gain_row) > NSMaxY(shown_workspace) &&
                NSMaxY(gain_row) <= NSHeight(view.frame) &&
                std::abs(NSMidY(copy) - NSMidY(disclosure)) < 8,
            "layout: " + frames());
    // The file, software and log lines are folded away. PLUG-110: opening
    // them makes the workspace longer, which scrolls, and moves neither the
    // frame, the disclosure nor playback; closing gives the room back.
    NSScrollView* workspace = view.detailsWorkspace.enclosingScrollView;
    const NSRect folded = view.frame, disclosure_then = in_view(view.referenceButton);
    const CGFloat folded_content = NSHeight(workspace.documentView.frame);
    require(view.referenceField.hidden && view.referenceButton.state == NSControlStateValueOff,
            "the reference lines are not folded away");
    [view showReference:YES];
    require(workspace.hasVerticalScroller && workspace.scrollerStyle == NSScrollerStyleLegacy &&
                view.referenceField.enclosingScrollView == workspace,
            "Technical details scroll with the workspace, with a visible scroll bar");
    require(!view.referenceField.hidden && NSEqualRects(view.frame, folded) &&
                NSHeight(workspace.documentView.frame) > folded_content + 20 &&
                NSEqualRects(in_view(view.referenceButton), disclosure_then) &&
                NSEqualRects(in_view(view.settingSliders[0]), gain_then) &&
                contains(view.referenceField.stringValue, "Software\tConvolver ") &&
                contains(view.referenceField.stringValue, "Log\t"),
            "opened reference: " + text(NSStringFromRect(view.frame)) + ": " +
                text(view.referenceField.stringValue));
    [view showReference:NO];
    require(NSEqualRects(view.frame, folded) &&
                NSHeight(workspace.documentView.frame) == folded_content,
            "closing the reference lines left the workspace " +
                std::to_string(NSHeight(workspace.documentView.frame)) + " high");

    // Accessibility: named controls (VoiceOver reads the label or title).
    // AppKit supplies the buttons' role itself, and on a CI runner with no
    // accessibility client it need not report one, so only names are checked.
    require([view.statusField.accessibilityLabel isEqualToString:@"Status"], "status label");
    require([view.diagnosticsButton.title isEqualToString:@"Copy Diagnostics"] &&
                [view.logButton.title isEqualToString:@"Show Log in Finder"] &&
                // PLUG-99: one size smaller so Choose Filter stands out.
                view.diagnosticsButton.controlSize == NSControlSizeSmall &&
                view.logButton.controlSize == NSControlSizeSmall &&
                view.chooseButton.controlSize == NSControlSizeRegular,
            "button titles/sizes: " + text(view.diagnosticsButton.title) + ", " +
                text(view.logButton.title));
    require(view.explanationView.accessibilityLabel.length > 0 && !view.explanationView.editable &&
                view.explanationView.selectable &&
                view.problemHeadlineField.accessibilityLabel.length > 0 &&
                [view.workspaceBar.accessibilityLabel isEqualToString:@"Show"],
            "explanation text");

    // PLUG-84 (jrp, 6 December 2026): Mismatch plays silence with no dry
    // share, so Mix is dimmed and its note says why. Then the track becomes
    // stereo again and the filter plays, with a dry signal, for the
    // settings below.
    require(!view.mixNoteField.superview.hidden &&
                contains(view.mixNoteField.stringValue, "Mix has no effect"),
            "no Mix note in Mismatch: " + text(view.mixNoteField.stringValue));
    unit.uninitialize();
    check(unit.configure(44100, 2, 2, 512), "stereo formats");
    check(unit.initialize(), "stereo initialization");
    [view refresh];
    require([view.statusField.stringValue isEqualToString:@"Loaded"],
            "window status on stereo " + text(view.statusField.stringValue));

    // Gain and Mix as sliders with their values typed beside them (jrp's
    // GarageBand run: a host that shows this window no longer shows its
    // generic sliders). Moving one or typing sets the parameter; a change
    // from the host moves the slider; resetting (Option-click) restores the
    // default.
    require(view.settingSliders.count == 2 && view.settingMenus.count == 2 &&
                view.settingValues.count == 4,
            "setting rows: " + std::to_string(view.settingSliders.count) + " sliders, " +
                std::to_string(view.settingMenus.count) + " menus, " +
                std::to_string(view.settingValues.count) + " values");
    // PLUG-65: each menu explains itself with the help every window shares.
    require([view.settingMenus[0].toolTip
                isEqualToString:@(convolver::view::choice_help("Gain mode").c_str())] &&
                [view.settingMenus[1].toolTip
                    isEqualToString:@(convolver::view::choice_help("Latency").c_str())],
            "menu tooltips");
    NSSlider* gain = view.settingSliders[0];
    NSSlider* mix = view.settingSliders[1];
    // PLUG-52: the Gain slider runs from 0 to 1 along its taper; the
    // setting, the box and VoiceOver stay in decibels.
    const auto at = [](double db) { return convolver::view::gain_position(db); };
    const auto close_to = [](double a, double b) { return std::abs(a - b) < 1e-4; };
    require(gain.minValue == 0 && gain.maxValue == 1 && gain.doubleValue == at(0) &&
                mix.minValue == 0 && mix.maxValue == 100 && mix.doubleValue == 100,
            "slider ranges or values");
    // PLUG-23: equal counts have a dry signal, so Mix applies and no note;
    // its slot stays (PLUG-110).
    require(mix.enabled && view.settingValues[2].enabled && !view.mixNoteField.superview.hidden &&
                view.mixNoteField.stringValue.length == 0,
            "a mix note with a dry signal");
    require([view.settingValues[0].stringValue isEqualToString:@"0"] &&
                [view.settingValues[2].stringValue isEqualToString:@"100"] &&
                view.settingValues[0].editable && view.settingValues[2].editable &&
                [view.settingValues[0].accessibilityLabel isEqualToString:@"Gain (dB)"],
            "setting values " + text(view.settingValues[0].stringValue) + ", " +
                text(view.settingValues[2].stringValue));
    require([gain.accessibilityLabel isEqualToString:@"Gain"], "Gain slider label");
    // PLUG-52: each change is bracketed by the Audio Unit's gesture events,
    // as Apple's generic view does, so a host records it as one edit (its
    // automation and undo). A click without the mouse is a whole edit.
    struct Gestures {
        int began = 0, ended = 0;
    } gestures;
    AUEventListenerRef listener = nullptr;
    check(AUEventListenerCreate(
              [](void* to, void*, const AudioUnitEvent* event, UInt64, AudioUnitParameterValue) {
                  auto* seen = static_cast<Gestures*>(to);
                  if (event->mEventType == kAudioUnitEvent_BeginParameterChangeGesture)
                      ++seen->began;
                  else if (event->mEventType == kAudioUnitEvent_EndParameterChangeGesture)
                      ++seen->ended;
              },
              &gestures, CFRunLoopGetCurrent(), kCFRunLoopDefaultMode, 0, 0, &listener),
          "gesture listener");
    for (const auto type :
         {kAudioUnitEvent_BeginParameterChangeGesture, kAudioUnitEvent_EndParameterChangeGesture}) {
        AudioUnitEvent event{};
        event.mEventType = type;
        event.mArgument.mParameter = {unit.get(), au::gain_parameter, kAudioUnitScope_Global, 0};
        check(AUEventListenerAddEventType(listener, nullptr, &event), "gesture event type");
    }
    gain.doubleValue = at(-12);
    [gain sendAction:gain.action to:gain.target];
    CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.2, false); // Delivers the events.
    AUListenerDispose(listener);
    require(gestures.began == 1 && gestures.ended == 1,
            "Gain gestures: " + std::to_string(gestures.began) + " began, " +
                std::to_string(gestures.ended) + " ended");
    AudioUnitParameterValue now = parameter(unit, au::gain_parameter, "Gain value");
    require(close_to(now, -12) && [view.settingValues[0].stringValue isEqualToString:@"-12"] &&
                [gain.accessibilityValueDescription isEqualToString:@"-12 dB"],
            "the Gain slider did not set Gain: " + std::to_string(now));
    // Typed through the box's field editor, as a user types: AppKit marks
    // the first change, and only changed text sets the setting. Return keeps
    // the box's focus, as in any Mac text field.
    NSTextField* typing = view.settingValues[0];
    const auto start_typing = [&](NSString* typed) {
        require([host makeFirstResponder:typing] && typing.currentEditor != nil,
                "the Gain field did not start editing");
        auto* editor = static_cast<NSTextView*>(typing.currentEditor);
        [editor selectAll:nil];
        [editor insertText:typed replacementRange:editor.selectedRange];
    };
    const auto type = [&](NSString* typed, const char* what) {
        start_typing(typed);
        [static_cast<NSTextView*>(typing.currentEditor) insertNewline:nil];
        now = parameter(unit, au::gain_parameter, what);
        require(typing.currentEditor != nil, std::string(what) + ": Return left the box");
    };
    // With a minus sign as the window writes it; beyond the range it stops
    // at the end; text that is not a number changes nothing.
    type(@"\u22126.5", "typed Gain");
    require(now == -6.5f && gain.doubleValue == at(-6.5), "typed Gain: " + std::to_string(now));
    // A decimal comma, as in a German or French locale, and a unit after it,
    // shown afterwards as the window writes it.
    type(@"-3,5 dB", "typed Gain with a comma");
    require(now == -3.5f && [typing.stringValue isEqualToString:@"-3.5"],
            "typed Gain with a comma: " + std::to_string(now) + ", shown " +
                text(typing.stringValue));
    type(@"40", "typed Gain beyond the range");
    require(now == 24, "typed Gain beyond the range: " + std::to_string(now));
    type(@"loud", "typed text");
    require(now == 24 && [typing.stringValue isEqualToString:@"24"],
            "typed text changed Gain: " + std::to_string(now));
    [host makeFirstResponder:nil];
    [view resetSetting:0];
    now = parameter(unit, au::gain_parameter, "reset Gain");
    require(now == 0 && gain.doubleValue == at(0), "reset Gain: " + std::to_string(now));
    // PLUG-115: the AU gets native field-editor events, without the
    // VST3 host's key offer. Escape must not apply text on later focus loss.
    const auto escapeKey = [&](NSTextField* field) {
        auto* edit = static_cast<NSTextView*>(field.currentEditor);
        require(edit != nil, "Escape: lost the field editor");
        NSEvent* escape = [NSEvent keyEventWithType:NSEventTypeKeyDown
                                           location:NSZeroPoint
                                      modifierFlags:0
                                          timestamp:NSProcessInfo.processInfo.systemUptime
                                       windowNumber:host.windowNumber
                                            context:nil
                                         characters:@"\033"
                        charactersIgnoringModifiers:@"\033"
                                          isARepeat:NO
                                            keyCode:53];
        [NSApp postEvent:escape atStart:YES];
        [edit keyDown:[NSApp nextEventMatchingMask:NSEventMaskKeyDown
                                         untilDate:NSDate.distantPast
                                            inMode:NSDefaultRunLoopMode
                                           dequeue:YES]];
    };
    const auto cancel = [&](NSTextField* field, NSString* typed, NSString* restored) {
        require([host makeFirstResponder:field] && field.currentEditor, "Escape: no field editor");
        auto* edit = static_cast<NSTextView*>(field.currentEditor);
        [edit selectAll:nil];
        [edit insertText:typed replacementRange:edit.selectedRange];
        require([edit.string isEqualToString:typed], "Escape: no pending text");
        // A host change between refreshes must survive cancellation,
        // including the precision not shown in the Gain box.
        if (field == typing)
            set_parameter(unit, au::gain_parameter, -6.46f, "automated Gain during typing");
        escapeKey(field);
        require([field.stringValue isEqualToString:restored] &&
                    [field.currentEditor.string isEqualToString:restored],
                "Escape left the unfinished text in " + text(field.accessibilityLabel));
    };
    cancel(typing, @"17", @"-6.5");
    require(close_to(gain.doubleValue, at(-6.46f)), "Escape left the Gain slider behind");
    [host makeFirstResponder:nil];
    now = parameter(unit, au::gain_parameter, "Gain after Escape");
    require(now == -6.46f, "leaving the box after Escape changed Gain");
    [view resetSetting:0];
    NSTextField* wet = view.settingValues[2];
    cancel(wet, @"abc", @"100");
    auto* again = static_cast<NSTextView*>(wet.currentEditor);
    require(host.firstResponder == again && mix.doubleValue == 100,
            "Escape moved focus or changed Mix");
    [again insertText:@"45" replacementRange:again.selectedRange];
    [again insertNewline:nil];
    now = parameter(unit, au::mix_parameter, "Mix after typing again");
    require(now == 45, "typing after Escape did not set Mix on Return");
    cancel(wet, @"27", @"45");
    escapeKey(wet);
    require([wet.currentEditor.string isEqualToString:@"45"] && mix.doubleValue == 45,
            "a second Escape disturbed Mix");
    [host makeFirstResponder:nil];
    [view resetSetting:2];
    // jrp's GarageBand run (1 November 2026): with a value half typed in the
    // field, Option-click reset the slider, and leaving the field then put
    // the typed value back. A reset or a slider move drops the typing.
    start_typing(@"-3.5");
    [view resetSetting:0];
    require(typing.currentEditor == nil && [typing.stringValue isEqualToString:@"0"],
            "a reset left the typed value: " + text(typing.stringValue));
    [host makeFirstResponder:nil];
    now = parameter(unit, au::gain_parameter, "Gain after a reset while typing");
    require(now == 0 && gain.doubleValue == at(0),
            "leaving the field undid the reset: " + std::to_string(now));
    start_typing(@"-3.5");
    gain.doubleValue = at(-20);
    [gain sendAction:gain.action to:gain.target];
    [host makeFirstResponder:nil];
    now = parameter(unit, au::gain_parameter, "Gain after a slider move while typing");
    require(close_to(now, -20) && [typing.stringValue isEqualToString:@"-20"],
            "leaving the field undid the slider move: " + std::to_string(now));
    // Moving the other slider keeps what is typed in this box; and after
    // Return, typing again in the same box (no new click) still counts.
    start_typing(@"-9");
    mix.doubleValue = 60;
    [mix sendAction:mix.action to:mix.target];
    auto* editor = static_cast<NSTextView*>(typing.currentEditor);
    require(editor != nil, "moving Mix ended typing in the Gain box");
    [editor insertNewline:nil];
    now = parameter(unit, au::gain_parameter, "Gain typed while Mix moved");
    require(now == -9, "moving Mix dropped the Gain typed beside it: " + std::to_string(now));
    editor = static_cast<NSTextView*>(typing.currentEditor);
    require(editor != nil, "Return left the Gain box");
    [editor selectAll:nil];
    [editor insertText:@"-8" replacementRange:editor.selectedRange];
    [editor insertNewline:nil];
    now = parameter(unit, au::gain_parameter, "Gain typed again after Return");
    require(now == -8, "typing again after Return set nothing: " + std::to_string(now));
    [host makeFirstResponder:nil];
    // Clicking in the box and leaving it unchanged sets nothing: not the
    // rounded text ("-6.5" for -6.46 dB), and not the value from before a
    // host change made while the box was being edited (automation).
    const auto leave_unchanged = [&](float host_value, const char* what) {
        require([host makeFirstResponder:typing], "the Gain field did not start editing");
        set_parameter(unit, au::gain_parameter, host_value, what);
        [view refresh];
        [host makeFirstResponder:nil];
        now = parameter(unit, au::gain_parameter, what);
        require(now == host_value && close_to(gain.doubleValue, at(host_value)),
                std::string(what) + ": leaving the box set " + std::to_string(now));
    };
    set_parameter(unit, au::gain_parameter, -6.46f, "Gain from the host");
    [view refresh];
    require([typing.stringValue isEqualToString:@"-6.5"],
            "rounded Gain " + text(typing.stringValue));
    leave_unchanged(-6.46f, "a rounded value");
    leave_unchanged(-7.77f, "a host change while the box is being edited");
    require([typing.stringValue isEqualToString:@"-7.8"],
            "the box does not show the host's value: " + text(typing.stringValue));
    gain.doubleValue = at(-12);
    [gain sendAction:gain.action to:gain.target];
    set_parameter(unit, au::mix_parameter, 50, "Mix from the host");
    [view refresh];
    require(mix.doubleValue == 50 && [view.settingValues[2].stringValue isEqualToString:@"50"],
            "the Mix slider did not follow the host");
    require([mix.accessibilityValueDescription isEqualToString:@"50% wet"],
            "Mix slider's VoiceOver value: " + text(mix.accessibilityValueDescription));
    require(contains(diagnostics(unit), "gain -12 dB, mix 50% wet"),
            "Copy Diagnostics does not give the settings:\n" + text(diagnostics(unit)));
    // Near an end of the range, the text does not round onto it.
    set_parameter(unit, au::mix_parameter, 99.96f, "Mix near 100");
    [view refresh];
    require([view.settingValues[2].stringValue hasPrefix:@"99.9"],
            "Mix near 100 reads " + text(view.settingValues[2].stringValue));
    set_parameter(unit, au::gain_parameter, 0, "Gain back");
    set_parameter(unit, au::mix_parameter, 100, "Mix back");
    [view refresh];

    // PLUG-10: the Gain mode menu, which leads the Gain row (PLUG-50). A
    // choice sets the parameter; the unit's worker thread applies it, and
    // the Gain slider then dims and its box (or the note under the row)
    // says the gain it plays. Set brings the Gain slider back.
    const auto mode_note = [&](bool shown) {
        for (int i = 0; i < 500; ++i) {
            [view refresh];
            const BOOL says = (view.settingValues[0].stringValue.length > 0 &&
                               ![view.settingValues[0].stringValue isEqualToString:@"…"]) ||
                              view.settingValues[1].stringValue.length > 0;
            if (shown ? !view.settingSliders[0].enabled && !view.settingValues[0].editable && says
                      : view.settingSliders[0].enabled &&
                            view.settingValues[1].stringValue.length == 0)
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return false;
    };
    NSPopUpButton* mode = view.settingMenus[0];
    require(mode.numberOfItems == 3 && [mode.itemTitles[0] isEqualToString:@"Manual"] &&
                [mode.itemTitles[1] isEqualToString:@"Auto (Estimated)"] &&
                [mode.itemTitles[2] isEqualToString:@"Clip-safe (Static)"] &&
                mode.indexOfSelectedItem == 0 &&
                [mode.accessibilityLabel isEqualToString:@"Gain mode"] &&
                [mode isDescendantOf:view.settingSliders[0].superview] &&
                view.settingValues[1].stringValue.length == 0,
            "Gain mode menu: " + text([mode.itemTitles componentsJoinedByString:@", "]) + "; " +
                text(view.settingValues[1].stringValue));
    [mode selectItemAtIndex:2];
    [mode sendAction:mode.action to:mode.target];
    now = parameter(unit, au::gain_mode_parameter, "Gain mode value");
    require(now == 2, "the Gain mode menu did not set Gain mode: " + std::to_string(now));
    require(mode_note(true), "no gain beside Clip-safe");
    set_parameter(unit, au::gain_mode_parameter, 0, "Gain mode from the host");
    require(mode_note(false) && mode.indexOfSelectedItem == 0,
            "the Gain mode menu did not follow the host: " +
                text(view.settingValues[1].stringValue));

    // Latency as a menu of block sizes (PLUG-10). A choice sets the
    // parameter, the unit's worker thread applies it at once, and the
    // Latency row shows the time it adds, without "not in use yet" once the
    // unit uses it.
    const auto shows = [&](NSString* time) {
        for (int i = 0; i < 500; ++i) {
            [view refresh];
            if ([view.settingValues[3].stringValue isEqualToString:time])
                return true;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        return false;
    };
    NSPopUpButton* latency = view.settingMenus[1];
    require(latency.numberOfItems == 8 && [latency.itemTitles[0] isEqualToString:@"0 frames"] &&
                [latency.itemTitles[7] isEqualToString:@"4096 frames"] &&
                latency.indexOfSelectedItem == 0 &&
                [latency.accessibilityLabel isEqualToString:@"Latency"] &&
                [view.settingValues[3].stringValue isEqualToString:@"No added delay"],
            "Latency menu: " + text([latency.itemTitles componentsJoinedByString:@", "]));
    [latency selectItemAtIndex:4];
    [latency sendAction:latency.action to:latency.target];
    now = parameter(unit, au::latency_parameter, "Latency value");
    require(now == 4, "the Latency menu did not set Latency: " + std::to_string(now));
    require(shows(@"Adds 11.6 ms") && !contains(view.explanationView.string, "is chosen") &&
                !contains(view.problemHeadlineField.stringValue, "is chosen"),
            "the window does not show the new Latency in use:\n" +
                text(view.explanationView.string) + "\n" + text(view.settingValues[3].stringValue));
    set_parameter(unit, au::latency_parameter, 3, "Latency from the host");
    require(shows(@"Adds 5.8 ms") && latency.indexOfSelectedItem == 3 &&
                !contains(view.explanationView.string, "is chosen"),
            "the Latency menu did not follow the host");

    // Back on the mono track: the stereo filter is kept, Mismatch again.
    unit.uninitialize();
    check(unit.configure(44100, 1, 1, 512), "mono formats again");
    check(unit.initialize(), "mono initialization again");
    [view refresh];
    require([view.statusField.stringValue isEqualToString:@"Mismatch"],
            "window status back on mono " + text(view.statusField.stringValue));

    // Copy diagnostics, to a pasteboard of the test's own (PLUG-118: the button
    // keeps its name and place; confirmation shows beside it).
    NSPasteboard* board = [NSPasteboard pasteboardWithUniqueName];
    const NSRect diagnostics_before = in_view(view.diagnosticsButton);
    view.pasteboard = nil;
    [view.diagnosticsButton performClick:nil];
    [view layoutSubtreeIfNeeded];
    require([view.diagnosticsButton.title isEqualToString:@"Copy Diagnostics"] &&
                [view.diagnosticsCopiedField.stringValue isEqualToString:@"Copy failed"] &&
                NSEqualRects(in_view(view.diagnosticsButton), diagnostics_before),
            "false clipboard success: button " + text(view.diagnosticsButton.title) + ", status " +
                text(view.diagnosticsCopiedField.stringValue));
    view.pasteboard = board;
    require(view.diagnosticsButton.enabled, "Copy diagnostics disabled");
    [view.diagnosticsButton performClick:nil];
    [view layoutSubtreeIfNeeded];
    require([view.diagnosticsButton.title isEqualToString:@"Copy Diagnostics"] &&
                [view.diagnosticsCopiedField.stringValue isEqualToString:@"Copied"] &&
                NSEqualRects(in_view(view.diagnosticsButton), diagnostics_before),
            "copy retry was not acknowledged: button " + text(view.diagnosticsButton.title) +
                ", status " + text(view.diagnosticsCopiedField.stringValue));
    NSString* pasted = [board stringForType:NSPasteboardTypeString];
    require(contains(pasted, "Convolver diagnostics") &&
                contains(pasted, "Put Convolver on a stereo track") &&
                contains(pasted, "Recent Convolver log lines"),
            "copied:\n" + text(pasted));
    [board releaseGlobally];
    require(view.logButton.enabled, "Show log disabled with a log file");

    // Corrected: a mono filter plays.
    unit.uninitialize();
    check(unit.load(state_of(identity(44100, 1))), "mono preset");
    check(unit.initialize(), "mono initialization with a mono filter");
    [view refresh];
    require([view.statusField.stringValue isEqualToString:@"Loaded"],
            "window status after the fix " + text(view.statusField.stringValue));

    // PLUG-82: a host change while typing keeps the unfinished text. After
    // Return the same focused box follows a restored preset immediately.
    const auto wetPreset = unit.class_info_now();
    NSTextField* mixField = view.settingValues[2];
    require([host makeFirstResponder:mixField] && mixField.currentEditor != nil,
            "the Mix field did not start editing");
    auto* mixEditor = static_cast<NSTextView*>(mixField.currentEditor);
    [mixEditor selectAll:nil];
    [mixEditor insertText:@"4" replacementRange:mixEditor.selectedRange];
    set_parameter(unit, au::mix_parameter, 75, "Mix from the host while typing");
    [view refresh];
    require(mix.doubleValue == 75 && [mixEditor.string isEqualToString:@"4"] &&
                host.firstResponder == mixEditor,
            "the host change interrupted the unfinished Mix");
    [mixEditor insertText:@"2" replacementRange:mixEditor.selectedRange];
    [mixEditor insertNewline:nil];
    now = parameter(unit, au::mix_parameter, "Mix committed with Return");
    require(now == 42 && mixField.currentEditor != nil, "Return did not commit Mix in place");
    mixEditor = static_cast<NSTextView*>(mixField.currentEditor);
    const auto restored = unit.restore(wetPreset);
    CFRelease(wetPreset);
    check(restored, "100% wet mono preset");
    [view refresh];
    require(mix.doubleValue == 100 && [mixEditor.string isEqualToString:@"100"] &&
                host.firstResponder == mixEditor,
            "focused Mix after restoring the preset: " + text(mixEditor.string) + ", field " +
                text(mixField.stringValue) + ", slider " + std::to_string(mix.doubleValue) +
                ", focused " + std::to_string(host.firstResponder == mixEditor));

    // Aborting an edit bypasses the field's action. The next host change
    // must refresh the box just as it does after an ordinary commit.
    [mixEditor selectAll:nil];
    [mixEditor insertText:@"8" replacementRange:mixEditor.selectedRange];
    require([mixField abortEditing] && mixField.currentEditor == nil,
            "the unfinished Mix edit did not abort");
    set_parameter(unit, au::mix_parameter, 65, "Mix from the host after aborting the edit");
    [view refresh];
    require(mix.doubleValue == 65 && [mixField.stringValue isEqualToString:@"65"],
            "Mix after aborting the edit: " + text(mixField.stringValue));

    // A host may close the window and keep the view in it: the twice-a-second
    // read stops, so the unit can be disposed of (the independent review).
    cancel(mixField, @"17", @"65");
    [host close];
    now = parameter(unit, au::mix_parameter, "Mix after closing");
    require(now == 65, "closing after Escape changed Mix");
    require(![view refreshIfShown], "a closed window still reads the unit");
    [view removeFromSuperview];
    unit.uninitialize();
}

// PLUG-102: delay delivery to the window, not the worker. The AU can
// already report the new parameter before its worker runs.
void delayed_gain_report(bool loaded) {
    Unit unit;
    if (loaded)
        check(unit.load(state_of(identity(44100, 2))), "preset for delayed Gain");
    check(unit.configure(44100, 2, 2, 512), "delayed Gain formats");
    check(unit.initialize(), "delayed Gain initialization");
    const auto before = loaded ? GainMode::estimate : GainMode::no_clipping;
    const auto next = loaded ? GainMode::no_clipping : GainMode::estimate;
    set_parameter(unit, au::gain_mode_parameter, static_cast<AudioUnitParameterValue>(before),
                  "initial Gain mode");

    auto* view = open_view(unit);
    auto* host = host_window<RetainedHostWindow>(view);
    host.showing = YES;
    // Only the menu's one-shot refresh can fetch the matching report.
    NSTimer* timer = [view valueForKey:@"timer_"];
    require(timer.valid, "missing AU refresh timer");
    [timer invalidate];
    ConvolverReportSource source = [view valueForKey:@"report_"];
    require(source != nil, "missing AU report source");
    const auto held = source();
    NSTextField* box = view.settingValues[0];
    NSTextField* note = view.settingValues[1];
    NSSlider* slider = view.settingSliders[0];
    NSPopUpButton* mode = view.settingMenus[0];
    require(held && held->reported_gain_mode == before &&
                (loaded ? !held->gain_played.empty() && text(box.stringValue) == held->gain_played
                        : !held->gain_note.empty() && text(note.stringValue) == held->gain_note &&
                              !note.hidden),
            "missing initial AU Gain number or note");
    // PLUG-110: the note has a slot of its own, so a change of Gain mode
    // moves no control and leaves the frame as it was.
    const auto in_view = [&](NSView* v) { return [view convertRect:v.bounds fromView:v]; };
    const NSRect frame_then = view.frame, slider_then = in_view(slider),
                 latency_then = in_view(view.settingMenus.lastObject),
                 mix_then = in_view(view.settingSliders.lastObject);
    const auto unmoved = [&] {
        return NSEqualRects(view.frame, frame_then) && NSEqualRects(in_view(slider), slider_then) &&
               NSEqualRects(in_view(view.settingMenus.lastObject), latency_then) &&
               NSEqualRects(in_view(view.settingSliders.lastObject), mix_then);
    };
    // Keep the factory's real parameter callbacks. Only the synchronous
    // read in the menu action sees the previous report.
    ConvolverReportSource delayed = ^{
      return held;
    };
    [view setValue:[delayed copy] forKey:@"report_"];
    [mode selectItemAtIndex:static_cast<NSInteger>(next)];
    [mode sendAction:mode.action to:mode.target];
    [view setValue:source forKey:@"report_"];
    require(mode.indexOfSelectedItem == static_cast<NSInteger>(next) &&
                [box.stringValue isEqualToString:@"…"] && box.enabled && !box.editable &&
                !slider.enabled && !note.hidden && note.stringValue.length == 0 &&
                text(slider.accessibilityValueDescription) == convolver::view::pending_gain_help &&
                unmoved(),
            "pending AU Gain: " + text(box.stringValue) + " | " + text(note.stringValue));

    const auto current = report(unit);
    require(current.reported_gain_mode == next &&
                !(loaded ? current.gain_played : current.gain_note).empty(),
            "missing matching AU Gain report");
    // Pump the main queue without refreshing the view ourselves. The
    // deadline bounds a missing callback, not the time it takes on CI.
    NSDate* deadline = [NSDate dateWithTimeIntervalSinceNow:5];
    while ([box.stringValue isEqualToString:@"…"] && deadline.timeIntervalSinceNow > 0)
        [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.01]];
    const auto spoken = loaded ? current.gain_played + " dB" : current.gain_note;
    require(text(box.stringValue) == current.gain_played &&
                text(note.stringValue) == current.gain_note && !note.hidden && unmoved() &&
                !timer.valid && text(slider.accessibilityValueDescription) == spoken,
            "AU Gain after the menu's follow-up: " + text(box.stringValue) + " | " +
                text(note.stringValue) + " | " + text(slider.accessibilityValueDescription));
    [host close];
    [view removeFromSuperview];
    unit.uninitialize();
}

// PLUG-119: Manual chosen in the window takes over the gain that plays and
// names the one it replaces until Gain changes; the host's own Manual, and a
// file read again, leave Gain and Gain mode.
void gain_from_the_window() {
    const auto folder = ::convolver::test::create_temp_folder("convolver-au-window-gain");
    const auto loud = folder / "loud.wav";
    write_impulse_wav(loud, 44100, 2, 400, 400); // 46 dB at 0 Hz.
    Unit unit;
    check(unit.configure(44100, 2, 2, 512), "window Gain formats");
    check(unit.initialize(), "window Gain initialization");
    auto* view = open_view(unit);
    auto* host = host_window<RetainedHostWindow>(view);
    host.showing = YES;
    NSTextField* note = view.settingValues[1];
    NSPopUpButton* mode = view.settingMenus[0];
    require([view loadFile:@(loud.c_str())], "window Gain: the loud file was refused");
    [view refresh];
    require(mode.indexOfSelectedItem == 1 &&
                [note.stringValue hasPrefix:@"Set to Auto: this filter would play about "],
            "window Gain: a loud file: " + text(note.stringValue));
    set_parameter(unit, au::gain_parameter, -6, "Manual's Gain");
    const auto take = [&](const char* expected) {
        const auto played = report(unit).gain_played_db;
        require(played && *played < -12, "window Gain: no calculated gain");
        [mode selectItemAtIndex:0];
        [mode sendAction:mode.action to:mode.target];
        const auto gain = parameter(unit, au::gain_parameter, "Gain taken over");
        require(std::abs(gain - *played) < 1e-4 && gain <= *played &&
                    parameter(unit, au::gain_mode_parameter, "Manual") == 0 &&
                    text(note.stringValue) == expected && view.settingSliders[0].enabled,
                "window Gain: Manual took " + std::to_string(gain) + " of " +
                    std::to_string(*played) + ": " + text(note.stringValue));
    };
    take("Taken from Auto. Your earlier Manual gain was \u22126.0 dB.");
    [mode sendAction:mode.action to:mode.target]; // Manual again: no change.
    require(text(note.stringValue).starts_with("Taken from Auto."),
            "window Gain: Manual chosen again: " + text(note.stringValue));
    set_parameter(unit, au::gain_parameter, 0, "a new Gain");
    [view refresh];
    require(note.stringValue.length == 0,
            "window Gain: the note outlived its Gain: " + text(note.stringValue));
    // Read again at Manual and 0 dB: the user's choice stands.
    [NSApp sendAction:view.reloadItem.action to:view.reloadItem.target from:nil];
    [view refresh];
    require(mode.indexOfSelectedItem == 0 && note.stringValue.length == 0,
            "window Gain: Reload: " + text(note.stringValue));
    // The host's own Gain mode leaves Gain alone.
    set_parameter(unit, au::gain_mode_parameter, 2, "Clip-safe from the host");
    set_parameter(unit, au::gain_mode_parameter, 0, "Manual from the host");
    [view refresh];
    require(parameter(unit, au::gain_parameter, "Gain kept") == 0 && note.stringValue.length == 0,
            "window Gain: the host's Manual changed Gain");
    [host close];
    [view removeFromSuperview];
    unit.uninitialize();
    std::filesystem::remove_all(folder);
}

// EDGE-14, EDGE-26, EDGE-13: Reverb's box and slider, and the box beside
// Latency, set the unit's parameters and say what each does.
void reverb_from_the_window() {
    const auto folder = ::convolver::test::create_temp_folder("convolver-au-window-reverb");
    const auto loud = folder / "loud.wav";
    write_impulse_wav(loud, 44100, 2, 400, 400); // Centred between frames 199 and 200.
    Unit unit;
    check(unit.configure(44100, 2, 2, 512), "Reverb formats");
    check(unit.initialize(), "Reverb initialization");
    auto* view = open_view(unit);
    auto* host = host_window<RetainedHostWindow>(view);
    host.showing = YES;
    CONVOLVER_SETTING_ROWS* rows = view.settingRows;
    [view showWorkspace:2];
    require(!view.reverbWorkspace.hidden && view.detailsWorkspace.hidden &&
                [[view.workspaceBar labelForSegment:2] isEqualToString:@"Reverb"],
            "Reverb is not the third view");
    require([view loadFile:@(loud.c_str())], "Reverb: the loud file was refused");
    set_parameter(unit, au::gain_parameter, -6, "an earlier Gain");
    set_parameter(unit, au::gain_mode_parameter, 2, "Clip-safe");
    [view refresh];
    NSButton* match = rows.matchButton;
    const auto click = [&](NSButton* box) {
        [box performClick:nil];
        [view refresh];
    };
    const auto value = [&](AudioUnitParameterID id) { return parameter(unit, id, "Reverb"); };
    const auto level = std::optional(report(unit).reverb.match_gain.keeps_db);
    require(*level < -12 && match.state == NSControlStateValueOff && match.enabled,
            "Reverb: no level to match, or the box is ticked");
    const auto placed = [&](NSView* v) { return [view convertRect:v.bounds fromView:v]; };
    const NSRect width_then = placed(rows.widthSlider), gain_then = placed(view.settingSliders[0]);

    click(match);
    NSTextField* note = view.settingValues[1];
    require(value(au::match_loudness_parameter) == 1 && value(au::gain_parameter) == 0 &&
                value(au::gain_mode_parameter) == 0 && match.state == NSControlStateValueOn,
            "Reverb: ticking the box did not make Gain Manual at 0 dB");
    require(text(note.stringValue) == "Match loudness set Gain to 0 dB. It was set to Clip-safe." &&
                contains(rows.matchNoteField.stringValue, "to play as loud as the sound going in"),
            "Reverb: ticked: " + text(note.stringValue) + " | " +
                text(rows.matchNoteField.stringValue));
    require(NSEqualRects(placed(rows.widthSlider), width_then) &&
                NSEqualRects(placed(view.settingSliders[0]), gain_then),
            "Reverb: ticking the box moved what is under it");
    // A Gain half typed is older than what clearing the box sets.
    [host makeFirstResponder:view.settingValues[0]];
    [view.settingValues[0].currentEditor insertText:@"12"];
    click(match);
    require(std::abs(value(au::gain_parameter) - *level) < 1e-3 &&
                value(au::match_loudness_parameter) == 0 &&
                text(note.stringValue).starts_with("Gain is \u2212"),
            "Reverb: clearing the box did not keep the level: " + text(note.stringValue));
    [host makeFirstResponder:nil];
    require(std::abs(value(au::gain_parameter) - *level) < 1e-3,
            "Reverb: the typed Gain came back");
    // The host's own control leaves Gain alone.
    set_parameter(unit, au::match_loudness_parameter, 1, "Match loudness from the host");
    [view refresh];
    require(match.state == NSControlStateValueOn &&
                std::abs(value(au::gain_parameter) - *level) < 1e-3,
            "Reverb: the host's Match loudness changed Gain");
    set_parameter(unit, au::gain_parameter, -100, "minimum Gain");
    [view refresh];
    click(match);
    require(match.state == NSControlStateValueOn && value(au::match_loudness_parameter) == 1 &&
                value(au::gain_parameter) == -100 &&
                contains(note.stringValue, "Match loudness stays on"),
            "Reverb: removing attenuation at minimum Gain: " + text(note.stringValue));
    set_parameter(unit, au::gain_parameter, static_cast<float>(*level), "restore Gain");
    set_parameter(unit, au::match_loudness_parameter, 0, "Match loudness off again");

    require(rows.widthSlider.enabled && rows.widthSlider.doubleValue == 100 &&
                text(rows.widthField.stringValue) == "100" &&
                text(view.reverbWorkspace.widthNoteField.stringValue) ==
                    convolver::view::words::dry_unchanged,
            "Reverb: Width at its default");
    rows.widthSlider.doubleValue = 140;
    [rows.widthSlider sendAction:rows.widthSlider.action to:rows.widthSlider.target];
    [view refresh];
    require(std::abs(value(au::width_parameter) - 140) < 1e-3 &&
                text(rows.widthField.stringValue) == "140",
            "Reverb: Width's slider: " + text(rows.widthField.stringValue));

    NSButton* reports = rows.reportDelayButton;
    const NSRect box_then = placed(reports);
    require(NSMaxX(box_then) <= NSWidth(view.frame) - 20 + 1 &&
                !NSIntersectsRect(box_then, placed(view.settingValues[3])),
            "the box beside Latency at " + text(NSStringFromRect(box_then)));
    require(text(view.settingValues[3].stringValue) == "No added delay", "Latency's note");
    click(reports);
    for (int i = 0; i < 50 && !report(unit).reverb.delay_ms; ++i)
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.02, false);
    [view refresh];
    require(value(au::report_filter_delay_parameter) == 1 &&
                text(view.settingValues[3].stringValue).starts_with("Reports 4.5 ms") &&
                rows.filterDelayNoteField.stringValue.length == 0 &&
                NSEqualRects(placed(reports), box_then),
            "the filter's delay beside Latency: " + text(view.settingValues[3].stringValue) +
                " | " + text(rows.filterDelayNoteField.stringValue));
    [view showWorkspace:0];
    [host close];
    [view removeFromSuperview];
    unit.uninitialize();
    std::filesystem::remove_all(folder);
}

// EDGE-20: what a user does in Speakers reaches the unit through its property
// and is saved; a refusal keeps the value and says why beside it. The panel
// itself is checked with the VST3's window.
void outputs_from_the_window() {
    Unit unit;
    check(unit.configure(48000, 2, 2, 512), "Speakers formats");
    check(unit.load(state_of(identity(48000, 2))), "Speakers filter");
    check(unit.initialize(), "Speakers initialize");
    auto* view = open_view(unit);
    NSWindow* host = [[NSWindow alloc] initWithContentRect:view.frame
                                                 styleMask:NSWindowStyleMaskTitled
                                                   backing:NSBackingStoreBuffered
                                                     defer:NO];
    host.releasedWhenClosed = NO;
    [host.contentView addSubview:view];
    [view showWorkspace:1];
    CONVOLVER_OUTPUTS_WORKSPACE* speakers = view.speakersWorkspace;
    require(speakers.rows.count == 2, "Speakers' rows: " + rows_text(view));
    [speakers.rows[1].muteButton performClick:nil];
    const auto saved = [&] { return unit.saved().outputs; };
    require(saved() && saved()->size() == 2 && (*saved())[1].muted &&
                speakers.rows[1].muteButton.state == NSControlStateValueOn &&
                contains(rows_text(view), "muted"),
            "a mute in the window: " + rows_text(view));
    [speakers.rows[1].selectButton performClick:nil];
    NSTextField* trim = speakers.trimField;
    const auto type = [&](NSString* typed) {
        require([host makeFirstResponder:trim] && trim.currentEditor != nil,
                "Trim did not start editing");
        auto* editor = static_cast<NSTextView*>(trim.currentEditor);
        [editor selectAll:nil];
        [editor insertText:typed replacementRange:editor.selectedRange];
        [static_cast<NSTextView*>(trim.currentEditor) insertNewline:nil];
    };
    type(@"-6");
    require((*saved())[1].trim_db == -6, "a trim in the window: " + text(trim.stringValue));
    type(@"3");
    require((*saved())[1].trim_db == -6 && [trim.stringValue isEqualToString:@"\u22126.0"] &&
                contains(speakers.lineField.stringValue, "Trim only lowers a speaker"),
            "a trim above 0 in the window: " + text(speakers.lineField.stringValue));
    [host close];
    unit.uninitialize();
}

// PLUG-110: long Technical details scroll with the workspace, which keeps
// the reader's place whatever a refresh brings, and each workspace keeps
// its own place. Opening them near the bottom of the screen, as PLUG-109
// found in GarageBand, changes neither the view's frame nor the host's
// window: the room comes from the workspace, which scrolls.
void details_scroll() {
    __block HostReport current;
    current.reference.assign(40, {"File", "room.wav"});
    auto* view = [[CONVOLVER_DIAGNOSTIC_VIEW alloc] initWithFrame:NSZeroRect
        report:^std::optional<HostReport> {
          return current;
        }
        diagnostics:^NSString* {
          return @"";
        }
        settings:@[]
        bypass:nil
        loader:nil];
    const NSSize opened = view.frame.size;
    [view showWorkspace:3]; // PLUG-102: Technical details are in Details.
    [view showReference:YES];
    NSTextField* field = view.referenceField;
    NSScrollView* workspace = field.enclosingScrollView;
    NSClipView* clip = workspace.contentView;
    require(workspace == view.detailsWorkspace.enclosingScrollView &&
                NSHeight(workspace.documentView.frame) > NSHeight(clip.bounds) &&
                NSMinY(clip.bounds) < 1 && NSEqualSizes(view.frame.size, opened),
            "long details did not open in the workspace, at its top, in the same frame");
    // As a reader scrolls: never past the document's end.
    const auto scroll_to = [&](CGFloat y) {
        NSRect bounds = clip.bounds;
        bounds.origin = NSMakePoint(0, y);
        [clip scrollToPoint:[clip constrainBoundsRect:bounds].origin];
        [workspace reflectScrolledClipView:clip];
    };
    const auto where = [&] {
        return std::to_string(NSMinY(clip.bounds)) + " in a document " +
               std::to_string(NSHeight(workspace.documentView.frame)) + " shown " +
               std::to_string(NSHeight(clip.bounds)) + " high";
    };
    scroll_to(100);
    const CGFloat place = NSMinY(clip.bounds);
    const std::string before = where();
    current.filter_name = "another.wav";
    [view refresh];
    require(NSMinY(clip.bounds) == place && place > 0,
            "an unrelated update moved the reader from " + before + " to " + where());
    current.reference.insert(current.reference.begin(), {"Refused file", "other.wav"});
    [view refresh];
    require(NSMinY(clip.bounds) == place && [field.stringValue hasPrefix:@"Refused file"],
            "new details moved the reader");
    // Each workspace has its own place: Speakers opens at its top and
    // Details comes back where the reader left it.
    [view showWorkspace:1];
    require(NSMinY(clip.bounds) < 1, "Speakers opened at Details' place");
    [view showWorkspace:3];
    require(NSMinY(clip.bounds) == place, "Details lost the reader's place");

    // PLUG-109's case: a refusal, then the details opened in a window near
    // the bottom of the screen.
    [view showReference:NO];
    current.status.status = HostStatus::load_failed;
    current.filter_refused = "Could not load “Downloads/filter.cfg”.";
    current.filter_playing = "Still playing “Music/filter.cfg”.";
    current.problem = "macOS prevents this Audio Unit from reading Downloads.";
    current.fix = "Copy the whole filter folder, including its audio files, to Music/Convolver.";
    [view refresh];
    const NSSize closed = view.frame.size;
    const NSRect screen = NSScreen.mainScreen.visibleFrame;
    auto* host =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(NSMinX(screen) + 10, NSMinY(screen) + 150,
                                                         closed.width, closed.height + 32)
                                    styleMask:NSWindowStyleMaskTitled
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    host.releasedWhenClosed = NO;
    [host.contentView addSubview:view];
    [view setFrameOrigin:NSMakePoint(0, 32)];
    [host orderFrontRegardless];
    const NSRect frame = host.frame;
    [view showReference:YES];
    require(NSEqualSizes(view.frame.size, closed) && NSEqualRects(frame, host.frame) &&
                NSHeight(workspace.documentView.frame) > NSHeight(clip.bounds) &&
                workspace.scrollerStyle == NSScrollerStyleLegacy && workspace.verticalScroller &&
                !workspace.verticalScroller.hidden,
            "expanded details changed the frame or the host window, or have no visible scroll "
            "cue: view " +
                text(NSStringFromRect(view.frame)));
    [view removeFromSuperview];
    [host close];
}

// PLUG-102 (jrp's review of #675, 19 December 2026): the meters change
// only Speakers' words. A refresh as audio plays never fits the window,
// never sets the problems area's text (a selection in it stays, and the fix
// button's "Copied" stays its copied_ms), and samples going over full
// scale move nothing. PLUG-110: many outputs scroll with the workspace and
// a long message in its own area, inside the view, and a host that gives
// the window less than its least height still has everything in reach,
// the top line with Bypass in view.
void meters_never_move_the_window() {
    __block HostReport current;
    current.status.status = HostStatus::load_failed;
    current.status_name = "Load failed";
    current.filter_name = "room.wav";
    current.filter_refused = "Could not load “hall-96k.wav”.";
    current.filter_playing = "Still playing “room.wav”.";
    current.problem = "The new filter is for 96000 Hz. The host is running at 48000 Hz.";
    current.cause = "The file was made for another sample rate.";
    current.fix = "Choose a filter made for 48000 Hz.";
    current.action = "copy diagnostics";
    current.outputs = {{"Out 1", "Front left", "In 1"}, {"Out 2", "Front right", "In 2"}};
    // Technical details have lines, as in a host, so there is text to
    // select there (with none, the macOS run found it could not be selected).
    current.reference = {{"File", "room.wav"}, {"Software", "Convolver"}};
    const auto held = std::make_shared<convolver::HostMeters>();
    auto& meters = *held;
    meters.sample_rate = 48000;
    meters.frames = 48000;
    meters.outputs = {{.peak = .5f, .level = .25f, .overs = 0},
                      {.peak = .1f, .level = .1f, .overs = 0}};
    auto* view = [[CONVOLVER_DIAGNOSTIC_VIEW alloc] initWithFrame:NSZeroRect
        report:^std::optional<HostReport> {
          return current;
        }
        diagnostics:^NSString* {
          return @"diagnostics";
        }
        settings:@[]
        bypass:nil
        loader:nil];
    view.meterSource = ^std::optional<convolver::HostMeters> {
        return *held;
    };
    view.meterReset = ^BOOL {
      held->outputs.assign(held->outputs.size(), {});
      held->frames = 0;
      return YES;
    };
    NSWindow* host = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 560, 600)
                                                 styleMask:NSWindowStyleMaskTitled
                                                   backing:NSBackingStoreBuffered
                                                     defer:NO];
    host.releasedWhenClosed = NO;
    [host.contentView addSubview:view];
    [view showWorkspace:1];
    [view refresh];
    const auto in_view = [&](NSView* v) { return [view convertRect:v.bounds fromView:v]; };
    const auto all_inside = [&](const char* where) {
        for (NSView* v in @[ view.bypassButton, view.problemsArea, view.workspaceBar ])
            require(NSMinY(in_view(v)) >= 0 && NSMaxY(in_view(v)) <= NSHeight(view.frame),
                    std::string(where) + ": a control outside the view");
        NSView* workspace = view.speakersWorkspace.enclosingScrollView;
        require(NSMaxY(in_view(workspace)) <= NSHeight(view.frame) - 12 + 1,
                std::string(where) + ": the workspace ends at " +
                    std::to_string(NSMaxY(in_view(workspace))) + " in a view " +
                    std::to_string(NSHeight(view.frame)) + " high");
    };
    all_inside("a refusal");
    require(
        [view.problemHeadlineField.stringValue isEqualToString:@"Could not load “hall-96k.wav”."] &&
            [view.explanationView.string hasPrefix:@"Still playing “room.wav”.\nThe new filter"] &&
            contains(view.explanationView.string, "Cause:\tThe file was made") &&
            contains(view.explanationView.string, "Fix:\tChoose a filter made for 48000 Hz.") &&
            [view.problemFixButton.title isEqualToString:@"Copy Diagnostics"] &&
            contains(rows_text(view), "Front left") && contains(rows_text(view), "In 2"),
        "the refusal whole, and the outputs: " + text(view.explanationView.string) + " | " +
            rows_text(view));

    // A selection in the problem's text, and "Copied" beside its fix (PLUG-118).
    [view.explanationView setSelectedRange:NSMakeRange(0, 6)];
    view.pasteboard = [NSPasteboard pasteboardWithUniqueName];
    [view.problemFixButton performClick:nil];
    require([view.problemFixButton.title isEqualToString:@"Copy Diagnostics"] &&
                [view.problemFixCopiedField.stringValue isEqualToString:@"Copied"],
            "the fix did not copy or renamed the button: " + text(view.problemFixButton.title) +
                " / " + text(view.problemFixCopiedField.stringValue));
    const NSRect frame = view.frame;
    const NSUInteger fits = view.fitCount;
    CONVOLVER_OUTPUTS_WORKSPACE* speakers = view.speakersWorkspace;
    NSString* summary = speakers.summaryField.stringValue;
    const auto tick = [&](float level, std::uint64_t overs) {
        meters.frames += 48000;
        meters.outputs[0].level = level;
        meters.outputs[0].peak = std::max(meters.outputs[0].peak, level);
        meters.outputs[0].overs = overs;
        [view refresh];
    };
    for (int i = 0; i < 3; ++i)
        tick(.2f + .1f * static_cast<float>(i), 0);
    require(view.fitCount == fits && NSEqualRects(view.frame, frame) &&
                view.explanationView.selectedRange.length == 6 &&
                [view.problemFixButton.title isEqualToString:@"Copy Diagnostics"] &&
                [view.problemFixCopiedField.stringValue isEqualToString:@"Copied"] &&
                ![speakers.summaryField.stringValue isEqualToString:summary],
            "a meter refresh fitted the window (" + std::to_string(view.fitCount - fits) +
                " times), moved it to " + text(NSStringFromRect(view.frame)) + " from " +
                text(NSStringFromRect(frame)) + ", dropped the selection (" +
                std::to_string(view.explanationView.selectedRange.length) + ") or Copied (" +
                text(view.problemFixCopiedField.stringValue) + ")");
    // The summary, whose words change at every refresh, offers no selection
    // to lose.
    require(!speakers.summaryField.selectable, "the Speakers summary can be selected");

    // Samples over full scale: the summary, the slot and the bar say so;
    // nothing moves, from Speakers or Details; Clear Peaks puts it back.
    NSString* help = speakers.lineField.stringValue;
    tick(2.f, 3);
    require(view.fitCount == fits && NSEqualRects(view.frame, frame) &&
                [speakers.summaryField.stringValue hasPrefix:@"⚠︎"] &&
                contains(speakers.lineField.stringValue, "Clip-safe") &&
                [[view.workspaceBar labelForSegment:1] hasPrefix:@"⚠︎"] &&
                [[view.workspaceBar labelForSegment:3] isEqualToString:@"Details"],
            "clipping moved the window to " + text(NSStringFromRect(view.frame)) +
                " or was not shown: " + text(speakers.summaryField.stringValue));
    // Long words on a row are cut, not wrapped: still no move.
    tick(2.f, 1234567890);
    require(view.fitCount == fits && NSEqualRects(view.frame, frame),
            "a long level wrapped: " + text(NSStringFromRect(view.frame)));
    // A selection in Technical details stays too (EDGE-23 holds its
    // Processing time lines back meanwhile), and nothing is fitted.
    [view showWorkspace:3];
    [view showReference:YES];
    // On screen, as in a host: AppKit gave a selectable (not editable)
    // field the focus but no field editor in a window that was never shown.
    [host orderFrontRegardless];
    require([host makeFirstResponder:view.referenceField],
            "Technical details refused the focus: " + text(view.referenceField.stringValue));
    if (view.referenceField.currentEditor == nil)
        [view.referenceField selectText:nil];
    require(view.referenceField.currentEditor != nil,
            std::string("Technical details have no field editor: the focus is on ") +
                text(NSStringFromClass([host.firstResponder class])) + ", the field is " +
                (view.referenceField.hiddenOrHasHiddenAncestor ? "hidden" : "shown") +
                ", visible " + text(NSStringFromRect(view.referenceField.visibleRect)));
    view.referenceField.currentEditor.selectedRange = NSMakeRange(0, 4);
    const NSUInteger details_fits = view.fitCount;
    meters.processing.calls = 10;
    meters.processing.nanoseconds = 1'000'000;
    meters.processing.longest = 200'000;
    meters.processing.frames = 4800;
    meters.processing.block = 480;
    tick(.5f, 0);
    tick(.5f, 0);
    require(view.fitCount == details_fits &&
                view.referenceField.currentEditor.selectedRange.length == 4,
            "a meter refresh dropped the selection in Technical details or fitted the window");
    [host makeFirstResponder:nil];
    // Shown once nothing is selected, and still not laid out again: the
    // details scroll with the workspace (decision 25, PLUG-110).
    const NSRect details_frame = view.frame;
    tick(.5f, 0);
    const CGFloat details_needs =
        ceil([view.referenceField.cell
                 cellSizeForBounds:NSMakeRect(0, 0, view.referenceField.preferredMaxLayoutWidth,
                                              CGFLOAT_MAX)]
                 .height);
    require(view.fitCount == details_fits && NSEqualRects(view.frame, details_frame) &&
                contains(view.referenceField.stringValue, "Average block") &&
                NSHeight(view.referenceField.frame) >= details_needs,
            "Processing time after the selection moved the window or lost a line: " +
                text(view.referenceField.stringValue));
    // Its last line can be scrolled to (jrp's and Codex's review of
    // 10e6c7d7: the frame stayed 294 points while the text needed 342).
    {
        NSTextField* details = view.referenceField;
        // A point in the middle of the line: the field's frame reaches 2
        // points left of the workspace (its alignment inset), where the
        // workspace clips nothing of the text.
        const NSRect last = NSMakeRect(
            NSMidX(details.bounds),
            details.isFlipped ? details_needs - 1 : NSHeight(details.frame) - details_needs, 1, 1);
        [details scrollRectToVisible:last];
        require(NSContainsRect(details.visibleRect, last),
                "the last line of Technical details cannot be scrolled to: frame " +
                    text(NSStringFromRect(details.frame)) + ", text " +
                    std::to_string(details_needs) + ", visible " +
                    text(NSStringFromRect(details.visibleRect)));
    }
    // "Copied" beside the fix gives way when Copy Diagnostics in Details is
    // pressed, rather than staying beside it (PLUG-118).
    [view.diagnosticsButton performClick:nil];
    require([view.diagnosticsButton.title isEqualToString:@"Copy Diagnostics"] &&
                [view.problemFixButton.title isEqualToString:@"Copy Diagnostics"] &&
                [view.diagnosticsCopiedField.stringValue isEqualToString:@"Copied"] &&
                view.problemFixCopiedField.stringValue.length == 0,
            "Copied stayed on the fix: " + text(view.problemFixCopiedField.stringValue) + " / " +
                text(view.diagnosticsCopiedField.stringValue));
    [host makeFirstResponder:nil];
    [view showReference:NO];
    [view showWorkspace:1];
    [view showWorkspace:3];
    const NSRect on_details = view.frame;
    [view clearPeaks:nil];
    tick(.25f, 0);
    tick(2.f, 2);
    require(NSEqualRects(view.frame, on_details) &&
                [[view.workspaceBar labelForSegment:1] hasPrefix:@"⚠︎"],
            "clipping seen from Details moved the window");
    [view showWorkspace:1];
    [view clearPeaks:nil];
    tick(.25f, 0);
    require(NSEqualRects(view.frame, frame) &&
                [[view.workspaceBar labelForSegment:1] isEqualToString:@"Speakers"] &&
                [speakers.lineField.stringValue isEqualToString:help],
            "after Clear Peaks: " + text(speakers.lineField.stringValue));
    // EDGE-20: a box shows what the report says, not what was clicked: this
    // view's plug-in takes no edit.
    [speakers.rows[0].muteButton performClick:nil];
    require(speakers.rows[0].muteButton.state == NSControlStateValueOff,
            "a mute the report does not have stayed ticked");

    // Many outputs and a long problem scroll; everything stays inside.
    for (std::size_t i = 3; i <= 24; ++i)
        current.outputs.push_back({"Out " + std::to_string(i), "", "In 1 delayed 1 frame"});
    std::string longer;
    for (int i = 0; i < 40; ++i)
        longer += "The new filter is for 96000 Hz, which this host is not running at. ";
    current.problem = longer;
    meters.outputs.assign(24, {.peak = .5f, .level = .25f, .overs = 0});
    [view refresh];
    const auto scrolls = [](NSView* document) {
        return NSHeight(document.frame) > NSHeight(document.enclosingScrollView.frame) + 1;
    };
    NSScrollView* workspace = view.speakersWorkspace.enclosingScrollView;
    // EDGE-20: the list scrolls its own rows.
    require(scrolls(view.explanationView) && scrolls(speakers.list.documentView) &&
                speakers.rows.count == 24 && NSEqualRects(view.frame, frame),
            "the long problem and 24 outputs do not scroll, or the frame changed: " +
                text(NSStringFromRect(view.frame)));
    all_inside("24 outputs and a long problem");

    // A host that forces the window below its least height: everything
    // under the top line scrolls as one, the workspace whole inside it, the
    // top line with Bypass at the top; a size the host gives is not the
    // user's, so it is not remembered.
    NSScrollView* body = view.workspaceBar.enclosingScrollView;
    const NSSize least = [view sizeWithin:NSMakeSize(560, 100)];
    require(least.height > 300 && least.height < 640,
            "the least height: " + std::to_string(least.height));
    [view takeSize:NSMakeSize(560, least.height - 150) user:NO];
    require(NSHeight(view.frame) == least.height - 150 && scrolls(body.documentView) &&
                NSHeight(workspace.frame) >= NSHeight(workspace.documentView.frame) - 1 &&
                NSMinY(in_view(view.bypassButton)) >= 0,
            "a forced short window: " + std::to_string(NSHeight(view.frame)));
    [view takeSize:frame.size user:NO];
    require(NSEqualRects(view.frame, frame) && !scrolls(body.documentView) &&
                NSHeight(body.documentView.frame) <= NSHeight(body.contentView.bounds) + 1,
            "the window did not return to the size given");
    all_inside("the size given back");
    [host close];
}

// Filter files: the Choose Filter menu and the drop registration (the
// file dialog and a real drag need a user), then the view's load step both
// use. A sound file loads through the load property with the step
// convolver-preset uses, so the saved state is the one that step gives for
// the same rate and channels; a file that does not suit the unit is refused
// with its name and the reason, the previous filter still playing, and an
// empty unit keeps it, silent, until the host's channels suit it (PLUG-42).
// A mono file plays on each channel of a stereo unit (EDGE-3), so the file
// that does not suit has three channels.
// A dialog that answers after its window closed, or after a newer one
// opened, loads nothing.
void files() {
    TemporaryFolder folder;
    const auto stereo = folder / "stereo.wav", mono = folder / "mono.wav",
               three = folder / "three.wav";
    write_impulse_wav(stereo, 44100, 2, 8);
    write_impulse_wav(mono, 44100, 1, 8);
    write_impulse_wav(three, 44100, 3, 8);
    Unit unit;
    check(unit.configure(44100, 2, 2, 512), "stereo formats");
    check(unit.initialize(), "stereo initialization");
    auto* view = open_view(unit);
    // PLUG-50: one Choose Filter pull-down holds every file action.
    require(!view.chooseButton.hidden && view.chooseButton.pullsDown &&
                [view.chooseButton.itemArray.firstObject.title isEqualToString:@"Choose Filter"] &&
                [view.chooseButton.itemArray[1].title isEqualToString:@"Choose File…"] &&
                [view.chooseButton.accessibilityLabel isEqualToString:@"Choose Filter"] &&
                !view.reloadItem.enabled && [view.reloadItem.title isEqualToString:@"Reload"],
            "Choose Filter menu: " + text(view.chooseButton.itemArray.firstObject.title));
    require([view.registeredDraggedTypes containsObject:NSPasteboardTypeFileURL],
            "the window takes no dropped files");

    for (const auto id : {kAudioUnitProperty_ClassInfo, kAudioUnitProperty_PresentPreset})
        check(AudioUnitAddPropertyListener(unit.get(), id, state_changed, nullptr),
              "state listener");
    require([view loadFile:@(stereo.c_str())], "the stereo file was refused");
    // The project must be marked changed: GarageBand 10.4.14 ignored the
    // ClassInfo notification alone (jrp's run of d1dc0a2), so an accepted
    // file is also the present preset, a user preset named after it, with
    // its extension (PLUG-22).
    require(class_info_changes > 0 && preset_changes > 0,
            "a chosen file sent no ClassInfo or PresentPreset notification");
    require(present_preset(unit) == "stereo.wav", "present preset: " + present_preset(unit));
    auto r = report(unit);
    require(r.status_name == "Active" && [view.statusField.stringValue isEqualToString:@"Loaded"] &&
                [view.statusField.toolTip containsString:@"bypass"],
            "after the stereo file: " + text(r.status_name) + ": " + text(r.explanation));
    require(contains(reference_text(r), stereo.c_str()) &&
                [view.filterNameField.stringValue isEqualToString:@"stereo.wav"],
            "the window does not name the file:\n" + text(reference_text(r)) + "\n" +
                text(view.filterNameField.stringValue));
    // PLUG-102: the filter described under the top line (here the same as
    // the host's).
    require(!view.descriptionField.superview.hidden &&
                [view.descriptionField.stringValue hasPrefix:@"2 in → 2 out · 44100 Hz · "] &&
                [view.descriptionField.stringValue hasSuffix:@" long"],
            "the filter described: " + text(view.descriptionField.stringValue));
    require(loaded_path(unit) == stereo.string(), "filter file property " + loaded_path(unit));
    require(encode_host_state(unit.saved()) ==
                encode_host_state(filter_file_state(stereo, {44100, 2, 2}, unit_reader())),
            "the saved state differs from the shared file step's (native.audio_toolbox checks "
            "that it matches convolver-preset's)");

    render_block(unit, 2, 2); // PLUG-27: refused only while the host renders.
    require(![view loadFile:@(three.c_str())], "a three-channel file accepted by a stereo unit");
    r = report(unit);
    // PLUG-52: the message names the file; its path is in the reference lines.
    require(contains(r.explanation, "three.wav cannot be used with this host") &&
                !contains(r.explanation, three.c_str()) &&
                contains(reference_text(r), ("Refused file: " + three.string()).c_str()),
            "three-channel file refusal: " + text(r.explanation));
    require([view.filterNameField.stringValue isEqualToString:@"stereo.wav"] &&
                [view.problemHeadlineField.stringValue
                    isEqualToString:@"Could not load “three.wav”."] &&
                [view.explanationView.string hasPrefix:@"Still playing “stereo.wav”.\n"],
            "Filter row after a refused file: " + text(view.filterNameField.stringValue) + " / " +
                text(view.problemHeadlineField.stringValue) + " / " +
                text(view.explanationView.string));
    // The short summary (Status, Copy diagnostics) gives the refused file's
    // own counts (jrp's GarageBand run: it read "0 in, 0 out"), and the
    // explanation speaks of Convolver and the host, not command-line options.
    require(contains(r.status.text, "the filter has 3 in, 3 out, the host 2 in, 2 out") &&
                !contains(r.status.text, "0 in, 0 out"),
            "three-channel file summary: " + text(r.status.text));
    require(!contains(r.explanation, "--") &&
                contains(r.explanation, "Use an IR file with one channel per input channel (2)"),
            "three-channel file advice: " + text(r.explanation));
    require(loaded_path(unit) == stereo.string(), "the refused file replaced the stereo one");
    require(present_preset(unit) == "stereo.wav", "a refused file renamed the present preset");
    {
        // The saved state carries the preset name, and restoring it in
        // another unit (a reopened project) brings the name back, and the
        // window names the filter by it (PLUG-22).
        const auto plist = unit.class_info_now();
        const auto saved_name = static_cast<CFStringRef>(
            CFDictionaryGetValue(static_cast<CFDictionaryRef>(plist), CFSTR(kAUPresetNameKey)));
        const bool named = saved_name && CFGetTypeID(saved_name) == CFStringGetTypeID() &&
                           text((__bridge NSString*)saved_name) == "stereo.wav";
        Unit reopened;
        check(reopened.configure(44100, 2, 2, 512), "reopened formats");
        check(reopened.initialize(), "reopened initialization");
        const auto restored = reopened.restore(plist);
        CFRelease(plist);
        require(named, "the saved state does not name the preset \"stereo.wav\"");
        check(restored, "restoring the saved state");
        require(present_preset(reopened) == "stereo.wav",
                "restored present preset: " + present_preset(reopened));
        const auto reopened_report = report(reopened);
        require((reopened_report.filter_name == "stereo.wav") &&
                    reopened_report.filter_path.empty(),
                "reopened filter name: " + text(reopened_report.filter_name));
        reopened.uninitialize();
    }
    const auto kept = unit.failure();
    require(kept.present && !kept.silent && unit.saved().configuration,
            "after a refused file the stereo filter must still play and be saved");
    const auto missing = folder / "missing.cfg";
    require(![view loadFile:@(missing.c_str())], "a missing file accepted");
    require(contains(report(unit).explanation, "missing.cfg") &&
                contains(reference_text(report(unit)), missing.c_str()),
            "missing file: " + text(report(unit).explanation));
    // PLUG-102: Choose Filter, the name, the Status and Bypass share the
    // top line; the watch note ends the description's line, under it. A
    // refusal opens the problems area under the bar, and on recovery it
    // closes and nothing above it moves.
    const auto in_view = [&](NSView* v) { return [view convertRect:v.bounds fromView:v]; };
    const auto long_named =
        folder / "very-long-room-correction-filter-name-for-listening-room-44100.wav";
    write_impulse_wav(long_named, 44100, 2, 8);
    require([view loadFile:@(long_named.c_str())], "long-named stereo file refused");
    const CGFloat active_height = NSHeight(view.frame);
    // PLUG-110: the frame, the description and the workspace bar (above the
    // problem, so one coming or going moves them not at all) and every playback
    // control, which nothing the window shows may move (stays_put below).
    const NSRect frame_then = view.frame;
    NSMutableArray<NSView*>* playback = [NSMutableArray arrayWithObject:view.workspaceBar];
    [playback addObject:view.descriptionField.superview];
    [playback addObjectsFromArray:view.settingSliders];
    [playback addObjectsFromArray:view.settingMenus];
    [playback addObjectsFromArray:view.settingValues];
    std::vector<NSRect> playback_then;
    for (NSView* v in playback)
        playback_then.push_back(in_view(v));
    const auto stays_put = [&](const char* when) {
        bool same = NSEqualRects(view.frame, frame_then);
        for (NSUInteger i = 0; i < playback.count; ++i)
            same = same && NSEqualRects(in_view(playback[i]), playback_then[i]);
        require(same, std::string(when) + ": the frame, the bar or playback moved: view " +
                          text(NSStringFromRect(view.frame)) + ", Gain " +
                          text(NSStringFromRect(in_view(view.settingSliders[0]))));
    };
    const NSRect name_then = in_view(view.filterNameField);
    const NSRect chooser_then = in_view(view.chooseButton);
    const NSRect status_then = in_view(view.statusField);
    const NSRect description_frame = in_view(view.descriptionField);
    const NSRect watch_frame = in_view(view.watchNoteField);
    NSString* expected_watch =
        @"Reloads when very-long-room-correction-filter-name-for-listening-room-44100.wav changes.";
    // PLUG-137: in the line only the name is cut; the tooltip and VoiceOver,
    // through the field's cell, have all of it.
    const auto watch_shown = [&] {
        NSString* words = view.watchNoteField.stringValue;
        id heard = view.watchNoteField.cell.accessibilityValue;
        return [words hasPrefix:@"Reloads when very"] && [words hasSuffix:@".wav changes."] &&
               contains(words, "\u2026") && [heard isEqual:expected_watch] &&
               [view.watchNoteField.toolTip isEqualToString:expected_watch];
    };
    require(
        report(unit).status_name == "Active" &&
            std::abs(NSMidY(chooser_then) - NSMidY(name_then)) <= 4 &&
            NSMinX(name_then) > NSMaxX(chooser_then) && NSMinX(status_then) > NSMaxX(name_then) &&
            NSMaxX(in_view(view.bypassButton)) <= NSWidth(view.frame) &&
            NSMinY(description_frame) >= NSMaxY(chooser_then) &&
            NSMinY(playback_then.front()) >= NSMaxY(description_frame) &&
            NSMinX(watch_frame) > NSMaxX(description_frame) &&
            std::abs(NSMidY(watch_frame) - NSMidY(description_frame)) <= 4 && watch_shown() &&
            view.watchNoteField.accessibilityLabel.length == 0 &&
            // The long name is cut in its middle, whole in its tooltip.
            [view.filterNameField.toolTip isEqualToString:@(long_named.filename().c_str())] &&
            view.problemsArea.hidden,
        "active layout with long-named watch note: chooser " +
            text(NSStringFromRect(chooser_then)) + ", name " + text(NSStringFromRect(name_then)) +
            ", watch " + text(view.watchNoteField.stringValue));
    // PLUG-77, PLUG-110: the Mix note's slot is 4 points under Mix and as
    // tall as its longest note, whether or not one shows. EDGE-13: 2 points
    // under it is the slot of the filter delay's note, which takes the place
    // of the gap over Latency.
    {
        const NSRect mix_row = in_view(view.settingSliders[1].superview.superview);
        const NSRect latency_row = in_view(view.settingMenus[1].superview);
        const NSRect slot = in_view(view.mixNoteField);
        const NSRect delay_slot = in_view(view.settingRows.filterDelayNoteField);
        const CGFloat gap = NSMinY(latency_row) - NSMaxY(mix_row);
        require(view.mixNoteField.stringValue.length == 0 && !view.mixNoteField.hidden &&
                    NSHeight(slot) >= 12 && std::abs(NSMinY(slot) - NSMaxY(mix_row) - 4) <= 1 &&
                    std::abs(gap - (4 + NSHeight(slot) + 2 + NSHeight(delay_slot) + 2)) <= 2,
                "Mix to Latency with the note's slot: gap " + std::to_string(gap) + ", slot " +
                    text(NSStringFromRect(slot)) + ", the filter delay's " +
                    text(NSStringFromRect(delay_slot)));
    }
    // Refuse a replacement while watching: the top line stays put, the watch
    // note still names the watched file, and the problems area says what was
    // refused, what still plays, why and the fix.
    require(![view loadFile:@(three.c_str())], "three-channel replacement accepted");
    const CGFloat refused_height = NSHeight(view.frame);
    const NSRect area_frame = in_view(view.problemsArea);
    const NSRect name_now = in_view(view.filterNameField);
    NSString* expected_still =
        [NSString stringWithFormat:@"Still playing “%@”.", @(long_named.filename().c_str())];
    require(report(unit).status_name == "Load failed" &&
                [view.statusField.stringValue isEqualToString:@"Loaded"] &&
                !report(unit).problem.empty() &&
                [view.problemHeadlineField.stringValue
                    isEqualToString:@"Could not load “three.wav”."] &&
                [view.explanationView.string hasPrefix:expected_still] &&
                // DIAG-28: the reason, and the quickest fix.
                contains(view.explanationView.string, report(unit).problem.c_str()) &&
                contains(view.explanationView.string,
                         "Choose a mono, stereo or true-stereo filter for this stereo track.") &&
                [view.problemFixButton.title isEqualToString:@"Choose File…"] &&
                refused_height == active_height &&
                std::abs(NSMinX(name_now) - NSMinX(name_then)) <= 1 &&
                std::abs(NSMinY(name_now) - NSMinY(name_then)) <= 1 &&
                NSEqualRects(in_view(view.chooseButton), chooser_then) && watch_shown() &&
                !view.problemsArea.hidden && NSMinY(area_frame) > NSMaxY(chooser_then),
            "refusal layout: height " + std::to_string(refused_height) + " vs " +
                std::to_string(active_height) + ", name " + text(NSStringFromRect(name_now)) +
                " vs " + text(NSStringFromRect(name_then)) + ", chooser " +
                text(NSStringFromRect(in_view(view.chooseButton))) + " vs " +
                text(NSStringFromRect(chooser_then)) + ", area " +
                text(NSStringFromRect(area_frame)) + ": " +
                text(view.problemHeadlineField.stringValue) + " / " +
                text(view.explanationView.string));
    stays_put("a refusal");
    {
        // The review of #709: the refusal reads in the ordinary text colour,
        // in semibold, which keeps its contrast in Light mode; the symbol
        // carries the red.
        NSFont* strong = [NSFont systemFontOfSize:[NSFont systemFontSize]
                                           weight:NSFontWeightSemibold];
        require([view.problemHeadlineField.font isEqual:strong] &&
                    [view.problemHeadlineField.textColor isEqual:[NSColor labelColor]],
                "refusal emphasis: " + text(view.problemHeadlineField.font.description));
        // DIAG-45: "Still playing" under it in the same weight and colour.
        NSTextStorage* message = view.explanationView.textStorage;
        const NSRange still = [message.string rangeOfString:@"Still playing"];
        require(still.location != NSNotFound &&
                    [[message attribute:NSFontAttributeName
                                atIndex:still.location
                         effectiveRange:nullptr] isEqual:strong] &&
                    [[message attribute:NSForegroundColorAttributeName
                                atIndex:still.location
                         effectiveRange:nullptr] isEqual:[NSColor labelColor]],
                "Still playing emphasis: " + text(message.string));
    }
    // Recover: the problems area closes, the window shrinks back to its
    // active height, and Choose Filter and the filter name stay put.
    require([view loadFile:@(long_named.c_str())], "recovery load refused");
    require(report(unit).status_name == "Active" && NSHeight(view.frame) == active_height &&
                NSEqualRects(in_view(view.filterNameField), name_then) &&
                NSEqualRects(in_view(view.chooseButton), chooser_then) && view.problemsArea.hidden,
            "recovery did not collapse empty message space: " +
                std::to_string(NSHeight(view.frame)) + " vs " + std::to_string(active_height));
    // Toggling watching clears and restores the watch note without moving anything.
    NSMenuItem* watch = view.watchItem; // On, as a window opens.
    [NSApp sendAction:watch.action to:watch.target from:watch];
    require(view.watchNoteField.stringValue.length == 0 && view.watchNoteField.toolTip == nil &&
                NSHeight(view.frame) == active_height &&
                NSEqualRects(in_view(view.chooseButton), chooser_then),
            "watch note while off: " + text(view.watchNoteField.stringValue));
    [NSApp sendAction:watch.action to:watch.target from:watch];
    require(watch_shown() && NSHeight(view.frame) == active_height, "watch note back on");
    // Ordinary stereo bypass keeps the problems area closed and the height
    // steady, while copied diagnostics still say what plays. PLUG-116
    // (jrp's review of 1.4.70): Loaded, Bypassed and Loaded again move
    // nothing on the top line.
    const NSRect bypass_then = in_view(view.bypassButton);
    const auto top_line_unmoved = [&](NSString* word) {
        [view layoutSubtreeIfNeeded];
        require([view.statusField.stringValue isEqualToString:word] &&
                    NSEqualRects(in_view(view.statusField), status_then) &&
                    NSEqualRects(in_view(view.filterNameField), name_then) &&
                    NSEqualRects(in_view(view.chooseButton), chooser_then) &&
                    NSEqualRects(in_view(view.bypassButton), bypass_then),
                "status " + text(view.statusField.stringValue) + " moved the top line: status " +
                    text(NSStringFromRect(in_view(view.statusField))) + " vs " +
                    text(NSStringFromRect(status_then)));
    };
    top_line_unmoved(@"Loaded");
    unit.set_bypass(true);
    [view refresh];
    require(report(unit).status_name == "Bypassed" &&
                [view.statusField.stringValue isEqualToString:@"Bypassed"] &&
                NSHeight(view.frame) == active_height && view.problemsArea.hidden &&
                contains(diagnostics(unit), "Bypassed: the input plays unfiltered."),
            "ordinary stereo bypass: height " + std::to_string(NSHeight(view.frame)) + " vs " +
                std::to_string(active_height));
    top_line_unmoved(@"Bypassed");
    unit.set_bypass(false);
    [view refresh];
    top_line_unmoved(@"Loaded");
    stays_put("recovery, watching and bypass");
    // PLUG-110 (jrp, 21 December 2026): changing workspaces, opening the
    // disclosures and changing Gain mode move neither the frame nor any
    // playback control.
    for (NSInteger segment : {1, 2, 3, 0, 3}) {
        [view showWorkspace:segment];
        stays_put("a workspace");
    }
    [view showReference:YES];
    stays_put("Technical details opened");
    [view showReference:NO];
    for (const auto mode : {GainMode::estimate, GainMode::no_clipping, GainMode::set}) {
        set_parameter(unit, au::gain_mode_parameter, static_cast<AudioUnitParameterValue>(mode),
                      "Gain mode from the host");
        for (int i = 0; i < 20 && report(unit).reported_gain_mode != mode; ++i)
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.02, false);
        [view refresh];
        stays_put("a Gain mode");
    }
    [view showWorkspace:0];
    // Reload stereo.wav for the subsequent choose-request test.
    require([view loadFile:@(stereo.c_str())], "the stereo file was refused after recovery");

    // Choose Filter's dialog answers later, perhaps after the window has
    // closed and the host has begun disposing of the unit (jrp's review).
    // Only the pending request loads its file, once, while the view is in
    // an open window. Driven without a dialog or the mouse.
    const auto again = folder / "again.wav", late = folder / "late.wav";
    write_impulse_wav(again, 44100, 2, 8);
    write_impulse_wav(late, 44100, 2, 8);
    const auto url = [](const std::filesystem::path& path) {
        return [NSURL fileURLWithPath:@(path.c_str())];
    };
    require(![view finishChoosing:[view startChoosing] URL:url(again)],
            "a file was loaded for a view in no window");
    auto* host = host_window<RetainedHostWindow>(view);
    const auto older = [view startChoosing], newer = [view startChoosing];
    require(![view finishChoosing:older URL:url(late)] && loaded_path(unit) == stereo.string(),
            "a request replaced by a newer one loaded its file");
    require([view finishChoosing:newer URL:url(again)] && loaded_path(unit) == again.string(),
            "the pending request did not load its file: " + loaded_path(unit));
    require(![view finishChoosing:newer URL:url(late)] && loaded_path(unit) == again.string(),
            "a request loaded a second file");
    require(![view finishChoosing:[view startChoosing] URL:nil], "a cancelled dialog loaded");
    // With both pickers open, refusing one leaves the other instance and its
    // pending choice alone, even if the first window then closes.
    Unit other;
    check(other.configure(44100, 2, 2, 512), "second stereo instance");
    check(other.initialize(), "second initialization");
    auto* second = open_view(other);
    auto* other_host = host_window(second);
    require([second loadFile:@(stereo.c_str())], "second instance load");
    render_block(other, 2, 2);
    const auto first_pick = [view startChoosing], second_pick = [second startChoosing];
    require(![view finishChoosing:first_pick URL:url(three)],
            "first instance accepted the incompatible file");
    [second refresh];
    require([view.statusField.stringValue isEqualToString:@"Loaded"] &&
                [second.statusField.stringValue isEqualToString:@"Loaded"] &&
                [view.problemHeadlineField.stringValue containsString:@"three.wav"] &&
                second.problemsArea.hidden && loaded_path(unit) == again.string() &&
                loaded_path(other) == stereo.string(),
            "refusal crossed between windows");
    const auto pending = [view startChoosing];
    [host close]; // The host keeps the closed window and the view in it.
    require([second finishChoosing:second_pick URL:url(mono)] &&
                loaded_path(other) == mono.string(),
            "closing the first window cancelled the second choice");
    // EDGE-20: Save Aligned Copy… reaches the unit, whose reason comes back.
    auto why = second.alignedCopy(@"");
    require(why.problem == "there is no .cfg to copy" && !why.fix.empty(),
            "a copy of an IR file: " + why.problem);
    const auto original = folder / "main.cfg", copy = folder / "main aligned.cfg";
    std::ofstream(original) << "44100 2 2 0\n0 0\n0 0\nagain.wav\n0\n0.0\n0.0\n"
                               "again.wav\n1\n1.0\n1.0\n";
    require([second loadFile:@(original.c_str())], "the .cfg to copy was refused");
    require(second.outputEdit({OutputEdit::Kind::trim, 0, false, -6}).empty(), "a trim");
    require(second.alignedCopy(@(copy.c_str())).empty() && std::filesystem::exists(copy),
            "the copy was not saved");
    why = second.alignedCopy(@(copy.c_str()));
    require(why.cause.find("already exists") != std::string::npos,
            "a copy over a file: " + why.problem + ": " + why.cause);
    [other_host close];
    [second removeFromSuperview];
    other.uninitialize();
    require(view.window == host, "the closed window no longer holds the view");
    require(![view finishChoosing:pending URL:url(late)] && loaded_path(unit) == again.string(),
            "a dialog answered after the window closed loaded its file");
    const auto visibility = [&] {
        [[NSNotificationCenter defaultCenter]
            postNotificationName:NSWindowDidChangeOcclusionStateNotification
                          object:host];
    };
    visibility();
    require(![view valueForKey:@"timer_"], "closed window resumed polling");
    host.showing = YES;
    visibility();
    NSTimer* resumed = [view valueForKey:@"timer_"];
    visibility();
    require(resumed.valid && resumed == [view valueForKey:@"timer_"],
            "retained window did not resume exactly one refresh timer");
    host.showing = NO;
    [view removeFromSuperview];
    unit.uninitialize();

    // PLUG-42: on an empty unit a file that does not suit the host's
    // channels is kept while the host renders, silent with its reason, and
    // saved as the filter, as a first preset that does not fit is
    // (docs/use/plugins.md); once a suiting filter plays, it is refused.
    Unit empty;
    check(empty.configure(44100, 2, 2, 512), "stereo formats");
    check(empty.initialize(), "stereo initialization");
    render_block(empty, 2, 2);
    check(choose(empty, three.string()), "a three-channel file chosen on an empty unit");
    const auto first = empty.failure();
    const auto first_saved = empty.saved();
    require(first.present && first.silent &&
                first.kind == static_cast<UInt32>(HostFailureKind::channels) &&
                contains(report(empty).explanation, "The filter is kept and waits"),
            "a kept first file must leave the unit silent and say why: " +
                text(report(empty).explanation));
    require(first_saved.configuration && first_saved.configuration->input_channels == 3 &&
                !first_saved.failed,
            "the kept three-channel file not saved as the filter");
    check(choose(empty, stereo.string()), "the stereo file after the kept three-channel one");
    render_block(empty, 2, 2);
    require(choose(empty, three.string()) != noErr,
            "a three-channel file accepted while a suiting filter played");
    require(empty.saved().configuration && empty.saved().configuration->input_channels == 2,
            "the refused three-channel file replaced the playing filter");
    // EDGE-3: a mono file replaces it and plays on each channel, saved as
    // the one-channel filter it is.
    check(choose(empty, mono.string()), "a mono file chosen on a stereo unit");
    const auto each = empty.failure();
    require(!each.present && empty.saved().configuration &&
                empty.saved().configuration->input_channels == 1 &&
                contains(report(empty).status.text, "on each of 2 channels"),
            "a mono file on a stereo unit: " + text(report(empty).status.text));
    empty.uninitialize();

    // PLUG-33: a chosen file follows the rule a preset follows (PLUG-23):
    // the 2-in, 6-out crossover chosen on 6 inputs and 6 outputs plays,
    // reading inputs 1-2, and is saved with its own counts; a filter for
    // other outputs is still refused.
    const auto band = folder / "band.wav", crossover = folder / "filter.cfg",
               fewer = folder / "fewer outputs.cfg";
    write_impulse_wav(band, 48000, 1, 8);
    std::ofstream(crossover)
        << "48000 2 6 0\n0 0\n0 0 0 0 0 0\nband.wav\n0\n0\n0\nband.wav\n0\n1\n5\n";
    std::ofstream(fewer) << "48000 2 2 0\n0 0\n0 0\nband.wav\n0\n0\n0\n";
    Unit wide;
    check(wide.configure(48000, 6, 6, 512), "6 to 6 formats");
    check(wide.initialize(), "6 to 6 initialization");
    check(choose(wide, crossover.string()), "the crossover chosen on 6 inputs");
    const auto wide_report = report(wide);
    require((wide_report.status_name == "Active"),
            "the chosen crossover on 6 inputs: " + text(wide_report.explanation));
    const auto wide_saved = wide.saved();
    require(wide_saved.configuration && wide_saved.configuration->input_channels == 2 &&
                wide_saved.configuration->output_channels == 6,
            "the chosen crossover saved with other channel counts");
    render_block(wide, 6, 6);
    // PLUG-76: bypassing a crossover with no dry signal keeps the visible
    // silence message in the window.
    {
        auto* wide_view = open_view(wide);
        wide.set_bypass(true);
        [wide_view refresh];
        // PLUG-102: it is not a problem, so it takes the problems area's
        // place as a notice.
        require(report(wide).status_name == "Bypassed" && !wide_view.problemsArea.hidden &&
                    contains(wide_view.problemHeadlineField.stringValue, "The outputs are silent"),
                "crossover bypass message: " + text(wide_view.problemHeadlineField.stringValue));
        // PLUG-102: Speakers lists all six outputs, each with its route,
        // the unfed one too, inside the view.
        [wide_view showWorkspace:1];
        const std::string rows = rows_text(wide_view);
        NSScrollView* pane = wide_view.speakersWorkspace.enclosingScrollView;
        const NSRect rows_frame = [wide_view convertRect:pane.bounds fromView:pane];
        require(contains(rows, "Out 1") && contains(rows, "Out 6") &&
                    contains(rows, "nothing: silent") &&
                    NSMaxY(rows_frame) <= NSHeight(wide_view.frame),
                "six outputs in Speakers: " + rows);
        wide.set_bypass(false);
    }
    require(choose(wide, fewer.string()) != noErr, "a 2-out filter chosen on 6 outputs");
    const auto still = wide.failure();
    require(still.present && !still.silent && loaded_path(wide) == crossover.string(),
            "the refused file replaced the crossover");
    wide.uninitialize();
}

// HOST-28: exercise the Audio Unit's own ClassInfo path near the state limit.
void reservoir_reopen() {
    CFPropertyListRef state = nullptr;
    const auto play = [&](bool reopen) {
        Unit unit;
        check(unit.configure(44100, 2, 2, 512), "Reservoir format");
        if (reopen)
            check(unit.restore(state), "restore Reservoir");
        else
            check(choose(unit, CONVOLVER_TRY_EXAMPLES_DIR "/reservoir.txt"), "load Reservoir");
        check(unit.initialize(), "Reservoir initialize");
        std::vector<float> input(512), left(512), right(512), audio;
        input.front() = 1;
        const float* ins[] = {input.data(), input.data()};
        float* outs[] = {left.data(), right.data()};
        for (int n = 0; n < 48; ++n) {
            bool silent = false;
            check(unit.render(ins, outs, 512, false, silent), "Reservoir render");
            input.front() = 0;
            for (auto* out : outs)
                audio.insert(audio.end(), out, out + 512);
        }
        for (auto* out : outs)
            require(std::any_of(out, out + 512, [](float v) { return std::abs(v) > 1e-8f; }),
                    "Reservoir has no tail");
        if (!reopen)
            state = unit.class_info_now();
        unit.uninitialize();
        return audio;
    };
    const auto before = play(false);
    const auto after = play(true);
    CFRelease(state);
    require(before == after, "reopened Reservoir audio changed");
}

// EDGE-1 (jrp, 6 December 2026), as vst3.adapter list_follows_host: a list
// chosen before the unit has rendered is kept whole and saved as the list;
// each initialization plays the entry for its formats, and the window names
// it. PLUG-40's list waiting for the formats and read again, which this
// replaces, is gone.
void list_follows_host() {
    TemporaryFolder folder;
    write_impulse_wav(folder / "room.wav", 48000, 2, 8);
    write_impulse_wav(folder / "slow.wav", 44100, 2, 16);
    std::ofstream(folder / "slow.cfg") << "44100 2 2 0\n0 0\n0 0\nslow.wav\n0\n0\n0\n"
                                       << "slow.wav\n1\n1\n1\n";
    std::ofstream(folder / "room.cfg") << "48000 2 2 0\n0 0\n0 0\nroom.wav\n0\n0\n0\n"
                                       << "room.wav\n1\n1\n1\n";
    std::ofstream(folder / "rates.txt") << "slow.cfg\nroom.cfg\n";
    Unit unit;
    // Initialized at 44.1 kHz and uninitialized with nothing rendered (a
    // JUCE host's probe).
    check(unit.configure(44100, 2, 2, 512), "44.1 kHz formats for the list");
    check(unit.initialize(), "44.1 kHz initialization for the list");
    unit.uninitialize();
    check(choose(unit, (folder / "rates.txt").string()), "a list chosen before rendering");
    auto saved = unit.saved();
    require(saved.list && saved.list->size() == 2 && !saved.configuration && !saved.failed,
            "the list is not what is saved");
    const auto entry = [](const HostReport& r) {
        for (const auto& [label, value] : r.reference)
            if (label == "List entry")
                return value;
        return std::string();
    };
    for (const auto& [rate, named] :
         {std::pair{48000.0, "room.cfg (entry 2; the list keeps 2 entries)"},
          std::pair{44100.0, "slow.cfg (entry 1; the list keeps 2 entries)"}}) {
        check(unit.configure(rate, 2, 2, 512), "formats for the list's entry");
        check(unit.initialize(), "initialization for the list's entry");
        render_block(unit, 2, 2);
        const auto r = report(unit);
        require(r.status_name == "Active" && entry(r) == named,
                "the list at " + std::to_string(static_cast<int>(rate)) +
                    " Hz: " + text(r.status_name) + ": " + entry(r));
        unit.uninitialize();
    }
    saved = unit.saved();
    require(saved.list && saved.list->size() == 2, "a start changed what is saved");
}

// PLUG-27, as vst3.adapter chosen_before_host_plays: a single filter chosen
// before the host renders is kept and saved, and checked when the host
// initializes the unit; a list is kept whole (EDGE-1); while the host
// renders, a file that does not suit is refused and the playing filter
// stays.
void chosen_before_rendering() {
    TemporaryFolder folder;
    write_impulse_wav(folder / "room.wav", 48000, 2, 8);
    write_impulse_wav(folder / "hall.wav", 48000, 2, 16);
    write_impulse_wav(folder / "slow.wav", 44100, 2, 8);
    std::ofstream(folder / "slow.cfg") << "44100 2 2 0\n0 0\n0 0\nslow.wav\n0\n0\n0\n"
                                       << "slow.wav\n1\n1\n1\n";
    std::ofstream(folder / "room.cfg") << "48000 2 2 0\n0 0\n0 0\nroom.wav\n0\n0\n0\n"
                                       << "room.wav\n1\n1\n1\n";
    std::ofstream(folder / "rates.txt") << "slow.cfg\nroom.cfg\n";
    const auto rate_of = [](Unit& unit) {
        const auto saved = unit.saved();
        return saved.configuration && !saved.failed ? saved.configuration->sample_rate : 0;
    };
    Unit unit;
    // A JUCE host's probe, or a host that has not played yet: initialized
    // at 44.1 kHz, nothing rendered.
    check(unit.configure(44100, 2, 2, 512), "44.1 kHz formats");
    check(unit.initialize(), "44.1 kHz initialization");
    check(choose(unit, (folder / "room.cfg").string()), "a 48 kHz .cfg chosen before rendering");
    require(rate_of(unit) == 48000, "the chosen filter is not in the saved state");
    // jrp (20 November 2026): an unrendered start at 44.1 kHz is too little
    // evidence to say the filter is wrong.
    auto r = report(unit);
    require(r.status_name == "Waiting for host" &&
                r.status.text == "Filter selected. Waiting for the host's audio settings.",
            "chosen before rendering: " + text(r.status_name) + ": " + text(r.status.text));
    unit.uninitialize();
    // Nothing rendered: a list is kept whole, as a single filter is.
    check(choose(unit, (folder / "rates.txt").string()), "a list chosen before the host rendered");
    require(unit.saved().list != nullptr, "the list chosen before rendering is not what is saved");
    // Stopped: another single filter is kept too.
    check(choose(unit, (folder / "hall.wav").string()), "a second file chosen while stopped");
    auto saved = unit.saved();
    require(saved.configuration && saved.configuration->paths.at(0).impulse.size() == 16,
            "the second file is not in the saved state");
    // jrp (21 November 2026): rendered at 44.1 kHz but stopped before
    // anything read the result: still waiting.
    check(unit.initialize(), "44.1 kHz initialization again");
    render_block(unit, 2, 2);
    unit.uninitialize();
    r = report(unit);
    require(r.status_name == "Waiting for host",
            "rendered, stopped, unread: " + text(r.status_name) + ": " + text(r.status.text));
    // A report read while the host renders at 44.1 kHz confirms the
    // mismatch: the kept file waits for 48 kHz (PLUG-44), with both rates.
    check(unit.initialize(), "44.1 kHz initialization for the read");
    render_block(unit, 2, 2);
    r = report(unit);
    const std::string silent = text(r.status.text);
    require(r.status_name == "Mismatch" &&
                silent.find("Silent, waiting for 48000 Hz: the host runs at 44100 Hz") == 0,
            "read while rendering a 48 kHz file at 44.1 kHz: " + text(r.status_name) + ": " +
                silent);
    unit.uninitialize();
    // Rendered at 48 kHz, then stopped: the list is kept whole again.
    check(unit.configure(48000, 2, 2, 512), "48 kHz formats");
    check(unit.initialize(), "48 kHz initialization");
    render_block(unit, 2, 2);
    unit.uninitialize();
    check(choose(unit, (folder / "rates.txt").string()), "the list refused after rendering");
    require(unit.saved().list != nullptr, "the list chosen after rendering is not what is saved");
    // While the host renders, a 44.1 kHz file is refused; the list's filter
    // stays.
    check(unit.initialize(), "48 kHz initialization again");
    render_block(unit, 2, 2);
    require(choose(unit, (folder / "slow.wav").string()) != noErr,
            "a 44.1 kHz file accepted while rendering");
    const auto f = unit.failure();
    require(f.present && !f.silent && unit.saved().list,
            "a refused file replaced the playing filter: " + std::string(f.problem));
    unit.uninitialize();

    // jrp's review (21 November 2026): a render of zero frames is not the
    // host playing, so a 44.1 kHz file chosen after one is kept and waits.
    Unit fresh;
    check(fresh.configure(48000, 2, 2, 512), "48 kHz formats for a zero-frame render");
    check(fresh.initialize(), "48 kHz initialization for a zero-frame render");
    std::vector<float> in(512), out(512), in2(512), out2(512);
    const std::array<const float*, 2> ins{in.data(), in2.data()};
    const std::array<float*, 2> outs{out.data(), out2.data()};
    bool zero_silent = false;
    check(fresh.render(ins, outs, 0, false, zero_silent), "a zero-frame render");
    check(choose(fresh, (folder / "slow.wav").string()),
          "a 44.1 kHz file chosen after a zero-frame render");
    r = report(fresh);
    require(r.status_name == "Waiting for host" && rate_of(fresh) == 44100,
            "chosen after a zero-frame render: " + text(r.status_name) + ": " +
                text(r.status.text));
    fresh.uninitialize();
}

// TODO AU-6: a report read while a load holds the unit's control lock on
// another thread returns at once, with the last report, instead of waiting
// for the load; the window then rereads when the load is done. The load is
// held open at its start (load_started_for_tests) rather than timed, so a
// busy runner cannot fail the test (jrp's review: the timed version failed
// once at 50.3 ms against 50 ms).
std::promise<void>* load_started = nullptr;
std::shared_future<void> load_released;
void responsive() {
    Unit unit;
    check(unit.configure(44100, 2, 2, 512), "stereo formats");
    check(unit.initialize(), "stereo initialization");
    const auto before = text(report(unit).status_name); // What the window shows.
    require(before == "No filter", "before the load: " + before);

    std::promise<void> started, release;
    auto load_has_started = started.get_future();
    load_started = &started;
    load_released = release.get_future().share();
    au::load_started_for_tests = []() noexcept {
        load_started->set_value();
        load_released.wait();
    };
    const auto plist = au_test::class_info(state_of(identity(44100, 2)), "held");
    OSStatus loaded = noErr;
    std::thread loader([&] { loaded = unit.restore(plist); });
    load_has_started.wait(); // The load holds the control lock until released.
    auto reading = std::async(std::launch::async, [&] { return text(report(unit).status_name); });
    const bool prompt = reading.wait_for(std::chrono::seconds(10)) == std::future_status::ready;
    release.set_value(); // Whatever happened, so that nothing is left waiting.
    loader.join();
    au::load_started_for_tests = nullptr;
    CFRelease(plist);
    const auto during = reading.get();
    check(loaded, "held load");
    require(prompt, "a report read waited for a load that holds the control lock");
    require(during == before, "a read during the load gave '" + during + "', not the last report");
    // The restore also wakes the Latency worker, which takes the lock for a
    // moment; a read then still gets the last report, as the window's next
    // timed read would put right. So the result is read until it shows, for
    // up to 10 s (CI-22: one read failed on a busy runner).
    std::string after;
    for (int i = 0; i < 1000; ++i) {
        after = text(report(unit).status_name);
        if (after == "Active")
            break;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    require(after == "Active", "after the load: " + after);
    std::cout << "report read during a held load: '" << during << "', then '" << after << "'\n";
    unit.uninitialize();
}

// The child inherits CTest's private preferences location. Ask the real
// factory for a view before any other window can supply an in-memory size.
void reopened_size(int height) {
    Unit unit;
    auto* view = open_view(unit);
    require_opening_size(view, {760, static_cast<double>(height)}, "in a fresh process");
}

void replace_analysis() {
    Unit unit;
    check(unit.configure(44100, 2, 2, 512), "analysis format");
    check(unit.initialize(), "analysis start");
    const auto open = [&] {
        auto* view = open_view(unit);
        require(view.responseSource != nil, "analysis editor not connected");
        [view showWorkspace:0];
        return view;
    };
    check(choose(unit, CONVOLVER_TRY_EXAMPLES_DIR "/reservoir.txt"), "choose Reservoir");
    @autoreleasepool {
        auto* view = open();
        [view refresh];
        require(view.responseSource().state != ResponseAnalysis::State::none, "no analysis");
        check(choose(unit, CONVOLVER_TRY_EXAMPLES_DIR "/echo.txt"), "switch to Echo");
        [view refresh];
        check(choose(unit, CONVOLVER_TRY_EXAMPLES_DIR "/reservoir.txt"), "switch back");
        [view refresh];
    }
    // A late result from either long filter must never replace the
    // final identity plot. Both channels should be flat at 0 dB.
    auto flat = identity(44100, 2);
    for (auto& path : flat.paths)
        path.impulse = {1.f};
    check(unit.load(state_of(flat)), "restore identity");
    auto* reopened = open();
    auto* response = reopened.responseWorkspace;
    [response chooseView:ResponseView::frequency];
    for (int i = 0; i < 200 && !response.content.message.empty(); ++i) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        [reopened refresh];
    }
    const auto& c = response.content;
    require(c.message.empty() && !c.panels.empty() && !c.panels.front().curves.empty(),
            "reopened editor has no plot: " + c.message);
    const auto& curve = c.panels.front().curves.front();
    require(!curve.y.empty() && std::all_of(curve.y.begin(), curve.y.end(),
                                            [](double v) { return std::abs(v) < 0.001; }),
            "a stale response replaced the flat identity");
    unit.uninitialize();
}

// PLUG-125: a speaker chosen in Response's legend keeps its button, and so
// the keyboard focus on it, though the entries change their words and rows:
// with more than eight speakers the one selected is always drawn, and the one
// it replaces says that it is not.
void response_legend_focus() {
    Unit unit;
    Configuration c{44100, 2, 10, 0, {}, {}, {}};
    for (std::size_t o = 0; o < 10; ++o)
        c.paths.push_back({{1.f}, {{0, 1}}, {{o, 1}}});
    check(unit.load(state_of(c)), "ten speakers");
    check(unit.configure(44100, 2, 10, 512), "ten speakers: formats");
    check(unit.initialize(), "ten speakers: initialization");
    auto* view = open_view(unit);
    auto* host = host_window(view);
    [view showWorkspace:0];
    CONVOLVER_RESPONSE_WORKSPACE* response = view.responseWorkspace;
    for (int i = 0; i < 200 && !response.content.message.empty(); ++i) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        [view refresh];
    }
    NSArray<NSButton*>* buttons = response.legendButtons;
    require(response.content.message.empty() && buttons.count == 10,
            "ten speakers: '" + response.content.message + "', " + std::to_string(buttons.count) +
                " legend buttons");
    NSButton* last = buttons[9];
    NSView* row = last.superview.superview;
    const std::string before = text(last.title);
    require(before != "Out 10", "ten speakers: the last is drawn at first");
    require([host makeFirstResponder:last] && host.firstResponder == last,
            "ten speakers: the legend's button takes no focus");
    [last sendAction:last.action to:last.target];
    std::size_t selected = 0;
    for (NSButton* b in response.legendButtons)
        selected += b.state == NSControlStateValueOn;
    require(response.content.output == 9 && selected == 1 && last.state == NSControlStateValueOn &&
                text(last.title) == "Out 10",
            "ten speakers: chose Out " + std::to_string(response.content.output + 1) + ", " +
                std::to_string(selected) + " selected, titled " + text(last.title));
    require(last.superview.superview != row, "ten speakers: the choice moved no row");
    require([response.legendButtons isEqualToArray:buttons] && last.window == host &&
                host.firstResponder == last,
            "ten speakers: the chosen speaker's button lost the focus to " +
                text(NSStringFromClass([host.firstResponder class])));
    [host close];
    unit.uninitialize();
}

// EDGE-2 step 7: Response, the workspace the window opens on, reads the
// unit's analysis through its properties (64006 to 64008) and shows the
// plot, the legend, the finding and the Routing table from the shared
// model; the plot gives VoiceOver its audio graph; Copy Data copies what is
// shown.
void response_workspace() {
    Unit unit;
    check(unit.load(state_of(identity(44100, 2))), "stereo preset");
    check(unit.configure(44100, 2, 2, 512), "stereo formats");
    check(unit.initialize(), "stereo initialization");
    auto* view = open_view(unit);
    auto* host = host_window(view);
    [view showWorkspace:0];
    CONVOLVER_RESPONSE_WORKSPACE* response = view.responseWorkspace;
    // The analysis runs on its own thread: up to 10 s for it.
    for (int i = 0; i < 200 && !response.content.message.empty(); ++i) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        [view refresh];
    }
    const auto c = response.content;
    require(c.message.empty() && !c.panels.empty() && c.view == ResponseView::frequency &&
                c.legend.size() == 1 && c.inputs.size() == 2,
            "Response after the analysis: '" + c.message + "', " + std::to_string(c.panels.size()) +
                " panels");
    require(!response.plot.hidden && response.routingTable.enclosingScrollView.hidden &&
                [response.plot.accessibilityLabel hasPrefix:@"Frequency response, In 1 to"] &&
                [response.headlineField.stringValue hasPrefix:@"Out 1: "] &&
                response.captionField.hidden && response.moreButton.superview.window != nil,
            "the plot and its words: " + text(response.plot.accessibilityLabel) + " / " +
                text(response.headlineField.stringValue));
    // VoiceOver's audio graph: one series a drawn curve.
    AXChartDescriptor* chart = response.plot.accessibilityChartDescriptor;
    require(chart != nil && chart.series.count == c.panels.front().curves.size() &&
                chart.series.firstObject.dataPoints.count > 100,
            "the audio graph");
    // In 2 reaches Out 2 only: the input menu chooses it, and the speaker follows.
    [response.inputMenu selectItemAtIndex:1];
    [response.inputMenu sendAction:response.inputMenu.action to:response.inputMenu.target];
    require(response.content.input == 1 && response.content.output == 1 &&
                [response.headlineField.stringValue hasPrefix:@"Out 2: "],
            "Input 2: " + text(response.headlineField.stringValue));
    // Routing is a table of inputs by outputs, in the plot's place.
    [response chooseView:ResponseView::routing];
    require(response.plot.hidden && !response.routingTable.enclosingScrollView.hidden &&
                response.routingTable.numberOfRows == 2 &&
                response.routingTable.numberOfColumns == 3,
            "the Routing table");
    // Every view draws, or says why not.
    for (const auto v : {ResponseView::impulse, ResponseView::phase, ResponseView::decay,
                         ResponseView::frequency}) {
        [response chooseView:v];
        require(response.content.view == v && !response.content.panels.empty() &&
                    !response.plot.hidden,
                std::string("the ") + response_view_name(v) + " view");
    }
    // PLUG-111: Plot options is a menu with its four items in every view,
    // greyed where they do not apply.
    require(response.optionsMenu.pullsDown && !response.optionsMenu.hidden &&
                response.smoothingItem.enabled && response.cursorItem.enabled &&
                response.dataCopyItem.enabled &&
                [response.smoothingItem.title isEqualToString:@"Smoothing: 1/6 octave"] &&
                response.smoothingItem.submenu.numberOfItems == 4,
            "Plot options in Frequency: " + text(response.smoothingItem.title));
    // VoiceOver hears a menu button named Plot options, whatever its title
    // shows.
    const auto spoken = [&] {
        id<NSAccessibility> element = NSAccessibilityUnignoredDescendant(response.optionsMenu);
        NSString* role = element.accessibilityRole;
        return text(element.accessibilityLabel) +
               ([role isEqualToString:NSAccessibilityMenuButtonRole] ||
                        [role isEqualToString:NSAccessibilityPopUpButtonRole]
                    ? ", menu button"
                    : ", " + text(role));
    };
    require(spoken() == "Plot options, menu button", "VoiceOver hears " + spoken());
    // Choosing a smoothing names it in the item and in the plot's note.
    [response chooseOption:[response.smoothingItem.submenu itemAtIndex:3]];
    require([response.smoothingItem.title isEqualToString:@"Smoothing: 1/3 octave"] &&
                [response.smoothingItem.submenu itemAtIndex:3].state == NSControlStateValueOn &&
                response.content.note == "Smoothing: 1/3 octave.",
            "Smoothing: " + text(response.smoothingItem.title));
    [response chooseOption:[response.smoothingItem.submenu itemAtIndex:2]];
    require(response.content.note == "Smoothing: 1/6 octave.", "Smoothing back to 1/6 octave");
    // PLUG-110: Show Cursor moves neither Plot options nor the plot: the
    // readout has its line whether it shows or not.
    NSScrollView* response_scroll = response.enclosingScrollView;
    const auto in_scroll = [&](NSView* v) {
        return [v convertRect:v.bounds toView:response_scroll];
    };
    const NSRect options_then = in_scroll(response.optionsMenu);
    const NSRect plot_then = in_scroll(response.plot);
    const auto cursor_moved = [&] {
        return !NSEqualRects(in_scroll(response.optionsMenu), options_then) ||
               !NSEqualRects(in_scroll(response.plot), plot_then);
    };
    require(response.cursorField.stringValue.length == 0 && !response.cursorField.hidden,
            "the cursor's line has no room while the cursor is hidden");
    [response chooseOption:response.cursorItem];
    require(response.plot.showsCursor && response.cursorField.stringValue.length > 0 &&
                response.cursorItem.state == NSControlStateValueOn,
            "Show Cursor");
    require(!cursor_moved(), "Show Cursor moved Plot options or the plot: " +
                                 text(NSStringFromRect(in_scroll(response.optionsMenu))) +
                                 " from " + text(NSStringFromRect(options_then)));
    [response chooseOption:response.cursorItem];
    require(!response.plot.showsCursor && response.cursorField.stringValue.length == 0 &&
                response.cursorItem.state == NSControlStateValueOff && !cursor_moved(),
            "Show Cursor off");
    // Routing greys all but Copy Data, and a greyed item does nothing.
    [response chooseView:ResponseView::routing];
    require(!response.optionsMenu.hidden && !response.smoothingItem.enabled &&
                !response.cursorItem.enabled && !response.pathsItem.enabled &&
                response.dataCopyItem.enabled,
            "Plot options in Routing");
    [response chooseOption:response.cursorItem];
    require(response.cursorItem.state == NSControlStateValueOff, "a greyed Show Cursor acted");
    [response chooseView:ResponseView::frequency];
    // Copy Data names the mode first, then the curves with their units.
    NSPasteboard* board = [NSPasteboard pasteboardWithUniqueName];
    response.pasteboard = board;
    // Where the button is now: a view chosen since may have moved its line.
    const NSRect options_before = in_scroll(response.optionsMenu);
    [response copyData:nil];
    NSString* copied = [board stringForType:NSPasteboardTypeString];
    require([copied hasPrefix:@(response.content.caption.c_str())] &&
                contains(copied, "Frequency (Hz)\t"),
            "Copy Data: " + text(copied.length > 80 ? [copied substringToIndex:80] : copied));
    // PLUG-118: Plot options keeps its visible title, accessible name and place;
    // Copy Data's answer shows beside it.
    [response layoutSubtreeIfNeeded];
    require([[response.optionsMenu itemAtIndex:0].title isEqualToString:@"Plot options"] &&
                [response.dataCopiedField.stringValue isEqualToString:@"Copied"] &&
                spoken() == "Plot options, menu button",
            "Copy Data's answer: the button shows " +
                text([response.optionsMenu itemAtIndex:0].title) + ", status shows " +
                text(response.dataCopiedField.stringValue) + ", VoiceOver hears " + spoken());
    require(NSEqualRects(in_scroll(response.optionsMenu), options_before),
            "Copy Data's answer moved Plot options: " +
                text(NSStringFromRect(in_scroll(response.optionsMenu))) + " from " +
                text(NSStringFromRect(options_before)));
    for (const auto v : {ResponseView::impulse, ResponseView::phase, ResponseView::decay,
                         ResponseView::routing, ResponseView::frequency}) {
        [response chooseView:v];
        [response copyData:nil];
        const auto expected = convolver::view::copy_data(response.content);
        require(expected.size() > response.content.caption.size() + 1 &&
                    text([board stringForType:NSPasteboardTypeString]) == expected,
                "clipboard differs from the visible response");
    }
    [board releaseGlobally];
    // Another workspace stops reading; Response comes back as it was.
    [view showWorkspace:3];
    require(response.hidden, "Response hidden in Details");
    [view showWorkspace:0];
    require(!response.hidden && response.content.view == ResponseView::frequency, "Response again");
    // EDGE-2, PLUG-110: the view resizes with its host's window and lays
    // itself out for whatever size it is given, never setting its own frame
    // (pluginval's host follows the view's frame: a view that answered a
    // frame with another fed each change back). A size gives the view its
    // width, Plot options stays at the end of the first row (PLUG-111),
    // and the plot takes the height. Only a size the user drags to is
    // remembered.
    {
        require(view.autoresizingMask == (NSViewWidthSizable | NSViewHeightSizable),
                "the view does not resize with the host's window");
        // From 560 by 640, as on a screen with room for it and the host's
        // frame (CI's is shorter, so the view opened shorter: PLUG-120).
        [view takeSize:NSMakeSize(560, convolver::view::opening_height) user:NO];
        const NSRect opened = view.frame;
        const NSRect plot_opened = response.plot.frame;
        require(NSWidth(opened) == 560, "resizing: at 560 points");
        const NSUInteger fits = view.fitCount;
        [view setFrameSize:opened.size];
        require(view.fitCount == fits, "resizing: the same size laid the view out again");
        [view takeSize:NSMakeSize(760, NSHeight(opened) + 200) user:NO];
        require(NSWidth(view.frame) == 760 && NSHeight(view.frame) == NSHeight(opened) + 200 &&
                    std::abs(NSWidth(response.plot.frame) - NSWidth(plot_opened) - 200) < 1 &&
                    NSHeight(response.plot.frame) > NSHeight(plot_opened) + 150 &&
                    !response.optionsMenu.hidden,
                "resizing: at 760, view " + text(NSStringFromRect(view.frame)) + ", plot " +
                    text(NSStringFromRect(response.plot.frame)));
        // Impulse keeps Plot options, Smoothing greyed (PLUG-111).
        [response chooseView:ResponseView::impulse];
        require(!response.optionsMenu.hidden && !response.smoothingItem.enabled &&
                    response.cursorItem.enabled,
                "resizing: Impulse's Plot options");
        // The Routing table, shown before, takes another width.
        [response chooseView:ResponseView::routing];
        [view takeSize:NSMakeSize(900, NSHeight(view.frame)) user:NO];
        require(!response.routingTable.enclosingScrollView.hidden &&
                    response.routingTable.numberOfRows == 2 &&
                    response.routingTable.numberOfColumns == 3 &&
                    [response.routingTable.tableColumns[1].title isEqualToString:@"Out 1"],
                "resizing: the Routing table at 900 points");
        // AU-26: the top line still stretches across a wide view, its
        // width constraint now weaker than a window's size: the status ends
        // at the right margin (the Audio Unit's view has no Bypass), within
        // 3 points: a label's frame reaches 2 past its text (882 on CI).
        [view layoutSubtreeIfNeeded];
        const NSRect status = [view convertRect:view.statusField.bounds fromView:view.statusField];
        require(std::abs(NSMaxX(status) - (900 - convolver::view::layout::margin)) <= 3,
                "resizing: at 900 points the status ends at " + std::to_string(NSMaxX(status)));
        [response chooseView:ResponseView::frequency];
        // Narrower than the least: laid out at 560 points; the frame stays
        // the host's.
        [view takeSize:NSMakeSize(300, NSHeight(view.frame)) user:NO];
        require(NSWidth(view.frame) == 300 && NSWidth(response.optionsMenu.frame) > 0,
                "resizing: at 300 points, view " + text(NSStringFromRect(view.frame)) +
                    ", held by " +
                    text([view constraintsAffectingLayoutForOrientation:
                                   NSLayoutConstraintOrientationHorizontal]
                             .description));
        // PLUG-110: narrower than the least width, the body scrolls sideways.
        [view takeSize:NSMakeSize(420, NSHeight(opened)) user:NO];
        [view layoutSubtreeIfNeeded];
        NSScrollView* body = view.workspaceBar.enclosingScrollView;
        // What the top line has no room for is hidden, for VoiceOver too:
        // the name with the status.
        require(view.filterNameField.hidden == view.statusField.superview.hidden,
                "resizing: at 420 points the name stays without the status");
        require(NSWidth(body.documentView.frame) >= 560 && body.hasHorizontalScroller,
                "resizing: at 420 points, the body does not scroll sideways");
        // EDGE-2: Speakers beside Response, across the width where both fit as
        // the host goes through sizes of its own: the frame stays the host's,
        // what is shown fits it, and the same size again lays nothing out.
        CONVOLVER_OUTPUTS_WORKSPACE* speakers = view.speakersWorkspace;
        const NSSize wide = NSMakeSize(1200, NSHeight(opened) + 100);
        [view takeSize:wide user:NO];
        require(!view.besideButton.hidden && speakers.hidden, "resizing: beside not offered");
        [view.besideButton performClick:nil];
        const NSUInteger besides = view.fitCount;
        [view setFrameSize:wide];
        require(NSEqualSizes(view.frame.size, wide) && view.fitCount == besides &&
                    !response.hidden && !speakers.hidden,
                "resizing: Speakers beside Response in " + text(NSStringFromRect(view.frame)));
        for (const CGFloat width : {1100., 1000., 700., 560., 420., 900., 1040., 1200., 2400.}) {
            [view setFrameSize:NSMakeSize(width, wide.height)];
            [view layoutSubtreeIfNeeded];
            const BOOL beside = !speakers.hidden;
            NSScrollView* pane = response.enclosingScrollView;
            const auto end = [&](NSView* v) {
                return NSMaxX([pane.documentView convertRect:v.bounds fromView:v]);
            };
            require(NSWidth(view.frame) == width && NSHeight(view.frame) == wide.height &&
                        !response.hidden && beside == !view.besideButton.hidden &&
                        view.workspaceBar.segmentCount == (beside ? 3 : 4) &&
                        (width >= 1200 ? beside : width > 900 || !beside) &&
                        end(beside ? static_cast<NSView*>(speakers) : response) <=
                            NSWidth(pane.documentView.frame) + 1,
                    "resizing: through " + std::to_string(width) + " points: " +
                        text(NSStringFromRect(view.frame)) + (beside ? ", beside" : ", alone"));
        }
        [view takeSize:wide user:NO];
        [view.besideButton performClick:nil];
        require(speakers.hidden && NSEqualSizes(view.frame.size, wide), "resizing: beside again");
        [view takeSize:opened.size user:NO];
    }
    [host close];
    {
        const auto remembered = convolver::view::read_response_preferences(
            convolver::view::response_preferences_path());
        require(remembered.window_width == 0 && remembered.window_height == 0,
                "resizing: the host's size was remembered as the user's");
    }
    // The user drags the edge of the next window the host opens: AppKit
    // tells each view in the window when the live resize starts and ends,
    // and the view takes the sizes between as the user's: its width, the
    // plot the extra height, and the size remembered for the next window.
    {
        auto* resized = host_window(view, NSWindowStyleMaskTitled | NSWindowStyleMaskResizable);
        const NSRect before = view.frame;
        [view viewWillStartLiveResize];
        [view setFrameSize:NSMakeSize(760, NSHeight(before) + 200)];
        [view viewDidEndLiveResize];
        require(NSWidth(view.frame) == 760 && NSHeight(view.frame) >= NSHeight(before) + 200 - 0.5,
                "resizing: the user's drag to 760 gave " + text(NSStringFromRect(view.frame)));
        // After the drag, a frame is the host's: taken, not remembered.
        const NSSize dragged = view.frame.size;
        [view setFrameSize:NSMakeSize(900, NSHeight(before))];
        require(NSWidth(view.frame) == 900,
                "resizing: a frame after the drag became " + text(NSStringFromRect(view.frame)));
        [resized close];
        auto remembered = convolver::view::read_response_preferences(
            convolver::view::response_preferences_path());
        require(remembered.window_width == 760 &&
                    std::abs(remembered.window_height - dragged.height) <= 1,
                "resizing: the user's size remembered as " +
                    std::to_string(remembered.window_width) + " x " +
                    std::to_string(remembered.window_height));
        // The next window opens at it.
        auto* next = open_view(unit);
        require_opening_size(next, {760, dragged.height}, "resizing: the next");
        NSTask* child = [[NSTask alloc] init];
        child.executableURL =
            [NSURL fileURLWithPath:NSProcessInfo.processInfo.arguments.firstObject];
        // A manual run has a temporary base. Let the child recognise its
        // inherited test log just as it would under CTest.
        const auto base = test::editor_test_base(host_log_path());
        child.currentDirectoryURL = [NSURL fileURLWithPath:@(base.c_str()) isDirectory:YES];
        child.arguments = @[ @"--reopened-height", @(remembered.window_height).stringValue ];
        NSError* error = nil;
        require([child launchAndReturnError:&error], "start fresh editor process");
        [child waitUntilExit];
        require(child.terminationStatus == 0, "editor size lost across processes");
        // The next tests open the window at the first size.
        remembered.window_width = remembered.window_height = 0;
        require(convolver::view::write_response_preferences(
                    convolver::view::response_preferences_path(), remembered),
                "resizing: the preferences were not put back");
    }
    unit.uninitialize();
}

// TEST-8 (jrp's review of 1.4.70): the window is usable, not only the
// right size, at 560 by 640, 760 by 680, 1280 by 800 and 3440 by 1440 and
// in a window a host forces smaller (420 by 360), through no filter, a
// filter, Bypass, a refusal and each workspace. In a window made from a view
// controller, as GarageBand's view hosting makes it (the 1.4.68 candidate's
// showed only its top line there): Choose Filter, the whole status word,
// Bypass, the workspace bar, the workspace and playback are in view, and
// no part of the problem's notice reaches its box's edge (1.4.71's no-filter
// hint sat on the border). Forced smaller, Bypass stays in view; the rest
// scrolls (PLUG-110). AppKit lays the window out in points, the same at 1x
// and 2x, and CI's Macs have a 1x screen, so this runs at 1x.
void usable_everywhere() {
    TemporaryFolder folder;
    const auto stereo = folder / "stereo.wav", three = folder / "three.wav";
    write_impulse_wav(stereo, 44100, 2, 64);
    write_impulse_wav(three, 44100, 3, 64);
    Unit unit;
    check(unit.configure(44100, 2, 2, 512), "usable: formats");
    check(unit.initialize(), "usable: initialization");
    auto* view = open_view(unit);
    NSViewController* controller = [[NSViewController alloc] init];
    controller.view = [[NSView alloc] initWithFrame:view.frame];
    [controller.view addSubview:view];
    NSWindow* window = [NSWindow windowWithContentViewController:controller];
    window.styleMask |= NSWindowStyleMaskResizable;
    window.releasedWhenClosed = NO;
    [window layoutIfNeeded];
    const auto in_view = [&](NSView* v) { return [view convertRect:v.bounds fromView:v]; };
    const auto usable = [&](const std::string& state) {
        for (const auto& s : convolver::test::usable_sizes) {
            [window setContentSize:NSMakeSize(s.width, s.height)];
            [window layoutIfNeeded];
            [view layoutSubtreeIfNeeded];
            const std::string at = "usable: " + state + " at " +
                                   std::to_string(static_cast<int>(s.width)) + " x " +
                                   std::to_string(static_cast<int>(s.height));
            require(std::abs(NSWidth(view.frame) - s.width) <= 0.5 &&
                        std::abs(NSHeight(view.frame) - s.height) <= 0.5,
                    at + ": the view is " + text(NSStringFromRect(view.frame)));
            const NSRect bounds = NSInsetRect(view.bounds, -0.5, -0.5);
            // In the view and not clipped by any scroll view on the way
            // (visibleRect), so that a control scrolled under the top line
            // fails.
            const auto shown = [&](NSView* v) {
                return v != nil && !v.isHiddenOrHasHiddenAncestor &&
                       NSContainsRect(bounds, in_view(v)) &&
                       NSWidth(v.visibleRect) >= NSWidth(v.bounds) - 0.5 &&
                       NSHeight(v.visibleRect) >= NSHeight(v.bounds) - 0.5;
            };
            // The Audio Unit has no Bypass of its own: hosts bypass it.
            require(view.bypassButton.hidden || shown(view.bypassButton),
                    at + ": Bypass at " + text(NSStringFromRect(in_view(view.bypassButton))));
            if (s.forced)
                continue;
            require(shown(view.chooseButton) && shown(view.statusField),
                    at + ": Choose Filter at " +
                        text(NSStringFromRect(in_view(view.chooseButton))) + ", the status at " +
                        text(NSStringFromRect(in_view(view.statusField))));
            require(view.statusField.fittingSize.width <= NSWidth(view.statusField.frame) + 0.5,
                    at + ": the status word is cut: " + text(view.statusField.stringValue));
            require(shown(view.workspaceBar),
                    at + ": the workspace bar at " +
                        text(NSStringFromRect(in_view(view.workspaceBar))));
            NSArray<NSView*>* workspaces = @[
                view.responseWorkspace, view.speakersWorkspace, view.reverbWorkspace,
                view.detailsWorkspace
            ];
            const NSInteger chosen = view.workspaceBar.selectedSegment;
            require(chosen >= 0 && chosen < static_cast<NSInteger>(workspaces.count),
                    at + ": no workspace chosen");
            NSView* workspace = workspaces[static_cast<NSUInteger>(chosen)];
            NSView* pane =
                workspace.enclosingScrollView ? workspace.enclosingScrollView : workspace;
            require(!workspace.isHiddenOrHasHiddenAncestor && shown(pane) &&
                        NSHeight(in_view(pane)) >= 40,
                    at + ": the workspace at " + text(NSStringFromRect(in_view(pane))));
            // Playback: Gain's and Mix's sliders and the Gain mode and
            // Latency menus, each shown in the window, never hidden.
            require(view.settingSliders.count == 2 && view.settingMenus.count == 2,
                    at + ": " + std::to_string(view.settingSliders.count) + " sliders and " +
                        std::to_string(view.settingMenus.count) + " menus in playback");
            for (NSView* v in [static_cast<NSArray<NSView*>*>(view.settingSliders)
                     arrayByAddingObjectsFromArray:view.settingMenus])
                require(shown(v),
                        at + ": playback hidden or at " + text(NSStringFromRect(in_view(v))));
            NSBox* box = view.problemsArea;
            if (box.isHiddenOrHasHiddenAncestor)
                continue;
            const NSRect inside = NSInsetRect(box.bounds, box.borderWidth + 1, box.borderWidth + 1);
            NSScrollView* scroll = view.explanationView.enclosingScrollView;
            for (NSView* v in @[ view.problemHeadlineField, scroll, view.problemFixButton ]) {
                const NSRect r = [box convertRect:v.bounds fromView:v];
                require(v.isHiddenOrHasHiddenAncestor || NSContainsRect(inside, r),
                        at + ": the notice's " + text(NSStringFromClass([v class])) + " at " +
                            text(NSStringFromRect(r)) + " reaches its box's edge, " +
                            text(NSStringFromRect(box.bounds)) + " (fitting " +
                            text(NSStringFromSize(box.fittingSize)) + ", row " +
                            text(NSStringFromRect(box.contentView.subviews.firstObject.frame)) +
                            ", headline " +
                            text(NSStringFromRect([box convertRect:view.problemHeadlineField.bounds
                                                          fromView:view.problemHeadlineField])) +
                            ", in the view " + text(NSStringFromRect(in_view(box))) +
                            "): " + text(view.problemHeadlineField.stringValue));
            }
            const CGFloat headline =
                [view.problemHeadlineField.cell
                    cellSizeForBounds:NSMakeRect(0, 0, NSWidth(view.problemHeadlineField.frame),
                                                 CGFLOAT_MAX)]
                    .height;
            require(headline <= NSHeight(view.problemHeadlineField.frame) + 0.5,
                    at + ": the headline is cut: " + text(view.problemHeadlineField.stringValue));
            if (!scroll.isHiddenOrHasHiddenAncestor) {
                NSLayoutManager* layout = view.explanationView.layoutManager;
                [layout ensureLayoutForTextContainer:view.explanationView.textContainer];
                const CGFloat used =
                    NSHeight([layout usedRectForTextContainer:view.explanationView.textContainer]);
                const bool scrolls = scroll.hasVerticalScroller && !scroll.verticalScroller.hidden;
                require(used <= NSHeight(scroll.contentView.bounds) + 0.5 || scrolls,
                        at + ": the notice's text needs " + std::to_string(used) + " points, has " +
                            std::to_string(NSHeight(scroll.contentView.bounds)) +
                            " and does not scroll: " + text(view.explanationView.string));
            }
        }
    };
    [view refresh];
    usable("no filter");
    require([view loadFile:@(stereo.c_str())], "usable: the stereo file was refused");
    [view refresh];
    usable("a filter");
    unit.set_bypass(true);
    [view refresh];
    usable("Bypass");
    unit.set_bypass(false);
    render_block(unit, 2, 2); // PLUG-27: refused only while the host renders.
    require(![view loadFile:@(three.c_str())], "usable: the three-channel file was accepted");
    [view refresh];
    usable("a refusal");
    for (NSInteger segment : {1, 2, 3, 0}) {
        [view showWorkspace:segment];
        [view refresh];
        usable("workspace " + std::to_string(segment));
    }
    [window close];
    unit.uninitialize();
}

// AU-28 (1.4.71 in GarageBand): in AUHostingService, where Apple's view
// hosting runs GarageBand's plug-ins and keeps the window at the size it
// opens at, the window opens at the first size, not at the size the user
// last gave a window in another host (REAPER's 1469 by 982 ran off a
// laptop's screen); in this program it opens at the remembered size.
void hosting_service_size() {
    namespace view = convolver::view;
    const auto file = view::response_preferences_path();
    require(!file.empty(), "no Response preferences file");
    auto p = view::read_response_preferences(file);
    p.window_width = 1200;
    p.window_height = 900;
    require(view::write_response_preferences(file, p), "remember 1200 by 900");
    Unit unit;
    // setprogname() keeps the pointer it is given, not a copy, so the
    // original stays the one getprogname() gave (argv[0]'s, for the life of
    // the process).
    const char* const program = getprogname();
    for (const bool service : {true, false}) {
        setprogname(service ? "AUHostingServiceXPC_arrow" : program);
        auto* opened = open_view(unit);
        require_opening_size(opened, service ? view::FrameSize{} : view::FrameSize{1200, 900},
                             service ? "in AUHostingService" : "in this program");
    }
    setprogname(program);
    p.window_width = p.window_height = 0;
    require(view::write_response_preferences(file, p), "forget the size");
}

// Faults Render counts: the report explains them and keeps Render's Fault,
// and an open window polling it logs them once, not on every read.
void faults(const au_test::LogSince& log) {
    Unit unit;
    check(unit.load(state_of(identity(44100, 2))), "stereo preset");
    check(unit.configure(44100, 2, 2, 512), "stereo formats");
    check(unit.initialize(), "stereo initialization");
    std::vector<std::vector<float>> in(2, std::vector<float>(512, 0.f)),
        out(2, std::vector<float>(512, 0.f));
    in[0][0] = std::numeric_limits<float>::quiet_NaN();
    const float* ins[] = {in[0].data(), in[1].data()};
    float* outs[] = {out[0].data(), out[1].data()};
    const auto render = [&] {
        bool silent = false;
        check(unit.render(ins, outs, 512, false, silent), "invalid-input render");
    };
    const char* logged = "host sent invalid samples";
    render();
    require(status_value(unit) == HostStatus::fault, "Render did not signal Fault");
    // PLUG-39 step 4a: a read while another call holds the lock (here the
    // Latency run Initialize queued) gets the snapshot at once, which does
    // not know Render's faults yet; the window's next read, half a second
    // later, explains them.
    auto r = report(unit);
    for (int i = 0; i < 200 && r.status_name != "Audio fault"; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        r = report(unit);
    }
    require(r.status_name == "Audio fault" && contains(r.explanation, logged),
            "fault report: " + text(r.status_name) + ": " + text(r.explanation));
    require(status_value(unit) == HostStatus::fault, "reading the report cleared Fault");
    require(count(log.text(), logged) == 1, "fault not logged once");
    // Faults that go on, read as an open window does.
    for (int i = 0; i < 6; ++i) {
        render();
        r = report(unit);
    }
    require(r.status_name == "Audio fault" && status_value(unit) == HostStatus::fault,
            "Fault lost while faults go on");
    require(count(log.text(), logged) == 1,
            "polling logged the faults again: " + std::to_string(count(log.text(), logged)));
    require(contains(r.plays, "The filter keeps playing."),
            "a fault while rendering: " + text(r.plays));
    // jrp's review of PR #236: stopped after rendering, the unit keeps the
    // formats it rendered with, but no processor runs.
    unit.uninitialize();
    r = report(unit);
    require(r.status_name == "Audio fault" &&
                contains(r.plays, "The filter is kept and plays when the host starts again.") &&
                !contains(r.plays, "keeps playing"),
            "a fault, then stopped: " + text(r.status_name) + ": " + text(r.plays));
}
} // namespace

int main() {
    @autoreleasepool {
        try {
            convolver::test::isolate_editor_preferences("au.editor");
            [NSApplication sharedApplication];
            NSArray<NSString*>* arguments = NSProcessInfo.processInfo.arguments;
            if (arguments.count == 3 && [arguments[1] isEqualToString:@"--reopened-height"]) {
                reopened_size(arguments[2].intValue);
                return 0;
            }
            // CI-27: the log CTest names, set once, kept as evidence.
            const au_test::LogSince log(convolver::host_log_path());
            // EDGE-2: the Response view's remembered choices start afresh, whatever
            // an earlier run left.
            {
                std::error_code ignored;
                std::filesystem::remove(convolver::view::response_preferences_path(), ignored);
            }
            properties(log);
            test::window_freed_with_the_view_in_it();
            window();
            delayed_gain_report(false);
            delayed_gain_report(true);
            gain_from_the_window();
            reverb_from_the_window();
            outputs_from_the_window();
            details_scroll();
            meters_never_move_the_window();
            files();
            chosen_before_rendering();
            list_follows_host();
            reservoir_reopen();
            responsive();
            response_workspace();
            response_legend_focus();
            replace_analysis();
            usable_everywhere();
            hosting_service_size();
            faults(log);
        } catch (const std::exception& e) {
            std::cerr << e.what() << '\n';
            return 1;
        }
    }
    std::cout << "Audio Unit window checks passed\n";
    return 0;
}
