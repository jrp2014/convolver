// SPDX-License-Identifier: GPL-2.0-or-later
// VST3-11: Convolver's window in VST3 on macOS, as a host opens it: the
// controller's createView("editor") gives an IPlugView for NSView, which is
// sized (getSize), attached to an off-screen window's content view and
// removed again. Checks that it is the shared Convolver view, that it shows
// the processor's report, that its settings edit the parameters as the SDK
// asks (beginEdit, performEdit, endEdit), Bypass too, that a Latency choice reaches the
// processor and asks the host to restart, that a chosen file loads, marks
// the project changed, joins the Recent menu and is reloaded by hand and
// when it or the chosen list entry's filter changes (not when the filter was
// replaced meanwhile), and (PLUG-110) that nothing it shows changes its size
// or asks the host for another: only the user or the host resizes it.
#include "../native/editor_log.hpp"
#include "../native/freed_window.h"
#import "diagnostic_view.h"
#include "example_paths.hpp"
#include "processor.hpp"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "recent_files.hpp"
#include "view_host.hpp"
#import "view_layout.h"
#include "window_model.hpp"
#import <AppKit/AppKit.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <unistd.h>
#include <vector>

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace convolver::vst3;

namespace {
using namespace convolver::vst3::test;
// Says which part begins, and when, for a run that stops part-way.
void step(const char* part) {
    static const auto begun = std::chrono::steady_clock::now();
    const std::chrono::duration<double> at = std::chrono::steady_clock::now() - begun;
    std::cout << "At " << std::lround(at.count()) << " s: " << part << '\n';
}

std::string text(NSString* s) {
    return s ? std::string(s.UTF8String) : std::string();
}

// The label in `view` (searched through its subviews) that reads `words`.
NSTextField* label_reading(NSView* view, NSString* words) {
    if ([view isKindOfClass:[NSTextField class]] &&
        [static_cast<NSTextField*>(view).stringValue isEqualToString:words])
        return static_cast<NSTextField*>(view);
    for (NSView* child in view.subviews)
        if (NSTextField* found = label_reading(child, words))
            return found;
    return nil;
}

// PLUG-67 (jrp's first-pass review of 0.18.27 to 0.18.34): the window's
// secondary text (with_alpha(), which the message box's tint uses too)
// follows the appearance it is drawn in, not the one it was made in: made
// under Dark and drawn in a light host window it reads dark, and the other
// way round. The expression it replaced, [[NSColor labelColor]
// colorWithAlphaComponent:0.7], stayed in the appearance it was made in
// (checked on the macOS CI runner, 27 November 2026).
void colours_follow_appearance(NSTextField* automaticGain) {
    const auto made_in = [](NSAppearanceName name, NSColor* (^make)(void)) {
        __block NSColor* made = nil;
        [[NSAppearance appearanceNamed:name] performAsCurrentDrawingAppearance:^{
          made = make();
        }];
        return made;
    };
    const auto drawn_in = [](NSAppearanceName name, NSColor* colour) {
        __block NSColor* drawn = nil;
        [[NSAppearance appearanceNamed:name] performAsCurrentDrawingAppearance:^{
          drawn = [colour colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
        }];
        return drawn;
    };
    for (NSAppearanceName made : {NSAppearanceNameAqua, NSAppearanceNameDarkAqua}) {
        NSColor* secondary = made_in(made, ^{
          return convolver::view::secondary_text();
        });
        NSColor* light = drawn_in(NSAppearanceNameAqua, secondary);
        NSColor* dark = drawn_in(NSAppearanceNameDarkAqua, secondary);
        require(light && dark && light.redComponent < 0.2 && dark.redComponent > 0.8 &&
                    std::abs(light.alphaComponent - 0.7) < 0.01 &&
                    std::abs(dark.alphaComponent - 0.7) < 0.01,
                "secondary text does not follow the appearance it is drawn in");
    }
    // PLUG-102 (jrp, 19 December 2026): the status colours are at least
    // 4.5:1 against the window's background in Light and in Dark, and
    // orange and red differ.
    const auto luminance = [](NSColor* c) {
        const auto channel = [](CGFloat v) {
            return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
        };
        return 0.2126 * channel(c.redComponent) + 0.7152 * channel(c.greenComponent) +
               0.0722 * channel(c.blueComponent);
    };
    const auto contrast = [&](NSColor* a, NSColor* b) {
        const double x = luminance(a), y = luminance(b);
        return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
    };
    for (NSAppearanceName name : {NSAppearanceNameAqua, NSAppearanceNameDarkAqua}) {
        const double ratio = contrast(drawn_in(name, automaticGain.textColor),
                                      drawn_in(name, automaticGain.backgroundColor));
        std::cout << "Automatic Gain contrast in " << text(name) << ": " << ratio << ":1\n";
        require(ratio >= 4.5, "automatic gain is too faint in " + text(name));
        NSColor* background = drawn_in(name, [NSColor windowBackgroundColor]);
        NSColor* failure = drawn_in(name, convolver::view::failure_colour());
        NSColor* warning = drawn_in(name, convolver::view::warning_colour());
        for (NSColor* colour in @[
                 failure, warning, drawn_in(name, convolver::view::positive_colour()),
                 drawn_in(name, convolver::view::notice_colour())
             ])
            require(contrast(colour, background) >= 4.5,
                    "a status colour is " + std::to_string(contrast(colour, background)) +
                        ":1 against the background in " + text(name));
        require(std::abs(failure.greenComponent - warning.greenComponent) > 0.15,
                "orange and red look alike in " + text(name));
    }
}

CONVOLVER_DIAGNOSTIC_VIEW* find_view(NSView* parent) {
    for (NSView* child in parent.subviews)
        if ([child isKindOfClass:[CONVOLVER_DIAGNOSTIC_VIEW class]])
            return static_cast<CONVOLVER_DIAGNOSTIC_VIEW*>(child);
    return nil;
}

// PLUG-110: what of a window `shown` high each part takes, in the test's log
// for jrp's question of 22 December 2026, what the notes' full-height slots
// cost: playback, each slot with what of it stands blank, the workspace,
// the plot and the problem's explanation.
void print_heights(CONVOLVER_DIAGNOSTIC_VIEW* shown, const std::string& when) {
    const auto blank = [](NSTextField* note) {
        const CGFloat room = NSHeight(note.bounds);
        if (note.stringValue.length == 0)
            return room;
        return room -
               std::min(room, [note.cell cellSizeForBounds:NSMakeRect(0, 0, NSWidth(note.bounds),
                                                                      CGFLOAT_MAX)]
                                  .height);
    };
    NSScrollView* workspace = shown.responseWorkspace.enclosingScrollView;
    const NSRect room = [shown convertRect:workspace.bounds fromView:workspace];
    std::cout << "window heights, " << when << ": window " << NSHeight(shown.frame) << ", problem "
              << (shown.problemsArea.hidden ? 0 : NSHeight(shown.problemsArea.frame))
              << ", workspace " << NSHeight(room) << " (holds "
              << NSHeight(workspace.documentView.frame) << "), plot "
              << NSHeight(shown.responseWorkspace.plot.frame) << ", playback "
              << NSHeight(shown.frame) - NSMaxY(room);
    // Latency's slot is its row's height, the menu's too: only the notes
    // under Gain and Mix can stand blank.
    std::cout << ", Latency row " << NSHeight(shown.settingValues[3].superview.bounds);
    for (const auto& [name, note] :
         {std::pair{"Gain", shown.settingValues[1]}, std::pair{"Mix", shown.mixNoteField}})
        std::cout << ", " << name << " note " << NSHeight(note.bounds) << " (" << blank(note)
                  << " blank)";
    std::cout << '\n';
}

// The view as it is drawn, on the window's background, as a .png at twice
// its size in points.
void keep_picture(NSView* view, const std::filesystem::path& file) {
    const NSRect all = view.bounds;
    const auto canvas = [&] {
        NSBitmapImageRep* made = [[NSBitmapImageRep alloc]
            initWithBitmapDataPlanes:nullptr
                          pixelsWide:static_cast<NSInteger>(2 * NSWidth(all))
                          pixelsHigh:static_cast<NSInteger>(2 * NSHeight(all))
                       bitsPerSample:8
                     samplesPerPixel:4
                            hasAlpha:YES
                            isPlanar:NO
                      colorSpaceName:NSDeviceRGBColorSpace
                         bytesPerRow:0
                        bitsPerPixel:0];
        made.size = all.size;
        return made;
    };
    NSBitmapImageRep* drawn = canvas();
    [view cacheDisplayInRect:all toBitmapImageRep:drawn];
    NSBitmapImageRep* picture = canvas();
    [NSGraphicsContext saveGraphicsState];
    NSGraphicsContext.currentContext =
        [NSGraphicsContext graphicsContextWithBitmapImageRep:picture];
    [view.effectiveAppearance performAsCurrentDrawingAppearance:^{
      [[NSColor windowBackgroundColor] setFill];
      NSRectFill(NSMakeRect(0, 0, NSWidth(all), NSHeight(all)));
    }];
    [drawn drawInRect:NSMakeRect(0, 0, NSWidth(all), NSHeight(all))
              fromRect:NSZeroRect
             operation:NSCompositingOperationSourceOver
              fraction:1
        respectFlipped:NO
                 hints:nil];
    [NSGraphicsContext restoreGraphicsState];
    NSData* png = [picture representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    require([png writeToFile:@(file.c_str()) atomically:YES],
            "could not write the picture " + file.string());
    std::cout << "the window's picture: " << file.string() << '\n';
}

// PLUG-110: Tab through a window too short for what `scroll` holds (its
// workspace, or below the least height its body): each control the focus
// reaches scrolls into view, twice round, so also from the
// last back to the first. Tab reaches buttons and menus only with Keyboard
// navigation on in System Settings, as the VST3 workflow has it; without it,
// the plot and the typed boxes: CI runs both. The key is sent as the
// application takes one from its queue. macOS 27 acts on Tab only in the
// active window (found on jrp's Mac, 22 December 2026), and this one never
// takes the desktop's focus: where a Tab leaves the focus, the test moves it
// as the window would, and says how often and from which controls. CI's
// macOS 26 needs no help, and its workflow fails if it does, so a control
// that swallows Tab is still caught there.
void tab_reveals(CONVOLVER_DIAGNOSTIC_VIEW* shown, NSScrollView* scrolled) {
    NSWindow* window = shown.window;
    NSScrollView* workspace = shown.responseWorkspace.enclosingScrollView;
    require(NSHeight(scrolled.documentView.frame) > NSHeight(scrolled.contentView.bounds) + 20,
            "Tab: nothing to scroll");
    // On the desktop, as a host shows it: a window that is not there takes
    // no keys.
    [window orderFrontRegardless];
    [window recalculateKeyViewLoop];
    // From a control Tab reaches whatever the setting.
    require([window makeFirstResponder:shown.settingValues[0]], "Tab: Gain took no focus");
    const auto in_focus = [&]() -> NSView* {
        NSResponder* first = window.firstResponder;
        // A box being typed in is edited by the window's field editor.
        if ([first isKindOfClass:[NSText class]] && static_cast<NSText*>(first).isFieldEditor)
            first = static_cast<NSResponder*>(static_cast<NSText*>(first).delegate);
        return [first isKindOfClass:[NSView class]] ? static_cast<NSView*>(first) : nil;
    };
    std::vector<NSView*> met;
    std::string lost;
    std::size_t inside = 0, moved = 0;
    std::set<std::string> moved_from;
    for (int i = 0; i < 80; ++i) {
        [NSApp postEvent:[NSEvent keyEventWithType:NSEventTypeKeyDown
                                                location:NSZeroPoint
                                           modifierFlags:0
                                               timestamp:NSProcessInfo.processInfo.systemUptime
                                            windowNumber:window.windowNumber
                                                 context:nil
                                              characters:@"\t"
                             charactersIgnoringModifiers:@"\t"
                                               isARepeat:NO
                                                 keyCode:48]
                 atStart:YES];
        NSEvent* tab = [NSApp nextEventMatchingMask:NSEventMaskKeyDown
                                          untilDate:NSDate.distantPast
                                             inMode:NSDefaultRunLoopMode
                                            dequeue:YES];
        require(tab != nil, "Tab: no key event");
        NSView* before = in_focus();
        [window sendEvent:tab];
        if (before && in_focus() == before) {
            ++moved;
            moved_from.insert(text(before.className));
            [window selectKeyViewFollowingView:before];
        }
        NSView* focused = in_focus();
        if (!focused)
            continue;
        met.push_back(focused);
        if ([focused isDescendantOf:workspace.documentView])
            ++inside;
        // In each scroll view it is in: whole, or taller than the room from
        // its top, under its focus ring. The problem's text is its own
        // scroll view's document: that view counts.
        NSView* wanted = focused;
        for (NSScrollView* scroll = focused.enclosingScrollView; [scroll isDescendantOf:shown];
             scroll = scroll.enclosingScrollView) {
            if (wanted == scroll.documentView) {
                wanted = scroll;
                continue;
            }
            const NSRect room = scroll.contentView.bounds;
            const NSRect at = [scroll.contentView convertRect:wanted.bounds fromView:wanted];
            if (NSHeight(NSIntersectionRect(at, room)) <
                std::min(NSHeight(at), NSHeight(room) - 4) - 1)
                lost += "\n  " + text(focused.className) + " \"" +
                        text(focused.accessibilityLabel) + "\" at " + text(NSStringFromRect(at)) +
                        " in " + text(NSStringFromRect(room));
        }
    }
    require(lost.empty(), "Tab: the focus went out of sight:" + lost);
    const BOOL buttons = NSApp.isFullKeyboardAccessEnabled;
    const auto reached = [&](NSView* v) { return std::ranges::count(met, v) >= 2; };
    std::string kinds;
    for (const auto& kind : moved_from)
        kinds += " " + kind;
    const std::string stops =
        std::to_string(met.size()) + " stops, " + std::to_string(inside) +
        " in the workspace, keyboard navigation " + (buttons ? "on" : "off") +
        (moved ? ", " + std::to_string(moved) + " moved by the test, from" + kinds : "");
    require(reached(shown.responseWorkspace.plot) && reached(shown.settingValues[0]) &&
                (!buttons ||
                 (reached(shown.responseWorkspace.viewMenu) &&
                  reached(shown.responseWorkspace.optionsMenu) && reached(shown.bypassButton))),
            "Tab: not every control twice: " + stops);
    std::cout << "Tab brought each control into view: " << stops << '\n';
    // A focus no key moved scrolls nothing: the last event a click.
    [NSApp postEvent:[NSEvent mouseEventWithType:NSEventTypeLeftMouseUp
                                        location:NSZeroPoint
                                   modifierFlags:0
                                       timestamp:NSProcessInfo.processInfo.systemUptime
                                    windowNumber:window.windowNumber
                                         context:nil
                                     eventNumber:0
                                      clickCount:1
                                        pressure:0]
             atStart:YES];
    require([NSApp nextEventMatchingMask:NSEventMaskLeftMouseUp
                               untilDate:NSDate.distantPast
                                  inMode:NSDefaultRunLoopMode
                                 dequeue:YES] != nil,
            "Tab: no click");
    [window makeFirstResponder:nil];
    NSClipView* clip = scrolled.contentView;
    for (const CGFloat y : {CGFloat(0), CGFLOAT_MAX}) {
        const CGFloat most = NSHeight(scrolled.documentView.frame) - NSHeight(clip.bounds);
        [clip scrollToPoint:NSMakePoint(0, std::min(y, most))];
        const NSRect then = clip.bounds;
        for (NSView* v in @[ shown.settingValues[0], shown.responseWorkspace.plot ])
            require([window makeFirstResponder:v] && NSEqualRects(clip.bounds, then),
                    "a focus no key moved scrolled the window");
    }
}

// Whether all of the plot is in the workspace, clear of the cue at its lower
// edge that there is more (PLUG-134).
bool plot_in_view(CONVOLVER_RESPONSE_WORKSPACE* r) {
    NSScrollView* pane = r.enclosingScrollView;
    const NSRect room = pane.contentView.bounds;
    const NSRect at = [r.plot convertRect:r.plot.bounds toView:pane.documentView];
    const bool more = NSHeight(pane.documentView.frame) > NSMaxY(room) + 1;
    return NSMinY(at) >= NSMinY(room) &&
           NSMaxY(at) <= NSMaxY(room) - (more ? convolver::view::more_fade : 0) + 1;
}

void window(const std::filesystem::path& picture) {
    HostApplication context;
    Handler handler; // Outlive the controller and the view, which hold them.
    Frame frame;
    Processor p;
    Controller c;
    require(p.initialize(&context) == kResultOk && c.initialize(&context) == kResultOk &&
                c.setComponentHandler(&handler) == kResultOk,
            "initialize");
    require(p.connect(&c) == kResultOk && c.connect(&p) == kResultOk, "connect");
    SpeakerArrangement mono = SpeakerArr::kMono;
    require(p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk, "buses");
    p.activateBus(kAudio, kInput, 0, true);
    p.activateBus(kAudio, kOutput, 0, true);
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    require(p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk, "activate");

    // The recent files beside this test's isolated log.
    convolver::forget_recent_files();
    // EDGE-2: the Response view's remembered choices start afresh, whatever
    // an earlier run left.
    {
        std::error_code ignored;
        std::filesystem::remove(convolver::view::response_preferences_path(), ignored);
    }
    require(c.createView("other") == nullptr, "a view for another name");
    IPlugView* view = c.createView(ViewType::kEditor);
    require(view != nullptr, "no editor view");
    require(view->isPlatformTypeSupported(kPlatformTypeNSView) == kResultTrue &&
                view->isPlatformTypeSupported(kPlatformTypeHWND) != kResultTrue,
            "platform types");
    require(view->canResize() == kResultTrue, "the view says it cannot be resized");
    ViewRect size;
    // PLUG-110: it opens at 560 by 640 points with no size remembered;
    // shorter only on a screen with no room for 640 and the host's frame
    // (PLUG-120), as CI's Macs have.
    const double screen_room =
        NSHeight(NSScreen.mainScreen.visibleFrame) - convolver::view::host_frame.height;
    require(view->getSize(&size) == kResultTrue && size.getWidth() == 560 &&
                size.getHeight() <= convolver::view::opening_height &&
                size.getHeight() >= std::min(convolver::view::opening_height, screen_room) - 1,
            "view size " + std::to_string(size.getWidth()) + " x " +
                std::to_string(size.getHeight()));
    require(view->setFrame(&frame) == kResultTrue, "set frame");

    NSWindow* host =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, size.getWidth(), size.getHeight())
                                    styleMask:NSWindowStyleMaskTitled
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    host.releasedWhenClosed = NO;
    require(view->attached((__bridge void*)host.contentView, kPlatformTypeNSView) == kResultOk,
            "attach");
    CONVOLVER_DIAGNOSTIC_VIEW* shown = find_view(host.contentView);
    require(shown != nil, "the Convolver view is not in the host's view");
    require(text(NSStringFromClass([shown class])).rfind("ConvolverVST3View_", 0) == 0,
            "view class " + text(NSStringFromClass([shown class])));
    [shown refresh];
    require([shown.statusField.stringValue isEqualToString:@"No filter"],
            "status " + text(shown.statusField.stringValue));
    // PLUG-67, PLUG-102: without a filter the description is empty and
    // shows no tooltip over the blank space. PLUG-110: its line keeps its
    // room, so loading a filter moves the bar under it not at all.
    const NSRect bar_opened = [shown convertRect:shown.workspaceBar.bounds
                                        fromView:shown.workspaceBar];
    require(shown.descriptionField.stringValue.length == 0 && shown.descriptionField.toolTip == nil,
            "a description without a filter: " + text(shown.descriptionField.stringValue));
    require([shown.titleField.stringValue rangeOfString:@"VST3 #"].location != NSNotFound,
            "title " + text(shown.titleField.stringValue));
    require(shown.settingSliders.count == 2 && shown.settingMenus.count == 2 &&
                shown.settingMenus[1].numberOfItems == 8 &&
                [shown.settingMenus[1].titleOfSelectedItem isEqualToString:@"0 frames"],
            "settings rows");
    // PLUG-65: each menu explains itself with the help every window shares.
    require([shown.settingMenus[0].toolTip
                isEqualToString:@(convolver::view::choice_help("Gain mode").c_str())] &&
                [shown.settingMenus[1].toolTip
                    isEqualToString:@(convolver::view::choice_help("Latency").c_str())],
            "menu tooltips");
    // PLUG-50: the Gain mode menu leads the Gain row, with a note under the
    // row only when the Gain box cannot say what plays. PLUG-110: the note
    // has its own slot, empty when there is nothing to say, so the rows
    // below never move.
    NSPopUpButton* mode = shown.settingMenus[0];
    require(mode.numberOfItems == 3 && [mode.titleOfSelectedItem isEqualToString:@"Manual"] &&
                [mode isDescendantOf:shown.settingSliders[0].superview.superview] &&
                shown.settingValues[1].stringValue.length == 0 && !shown.settingValues[1].hidden &&
                shown.settingSliders[0].enabled,
            "Gain mode in the Gain row " + text(shown.settingValues[1].stringValue));
    handler.edits.clear();
    [mode selectItemAtIndex:2];
    [mode sendAction:mode.action to:mode.target];
    [shown refresh];
    require(handler.kinds(gain_mode_id) == "bpe" &&
                p.settings().gain_mode == convolver::GainMode::no_clipping &&
                [shown.settingValues[1].stringValue
                    isEqualToString:@"Each filter gets its own gain when it loads."] &&
                !shown.settingValues[1].hidden && !shown.settingSliders[0].enabled &&
                !shown.settingValues[0].enabled && shown.settingValues[0].stringValue.length == 0,
            "Gain mode choice: " + handler.kinds(gain_mode_id) + ", " +
                text(shown.settingValues[1].stringValue));
    const auto check_delay = [&](convolver::GainMode next) {
        const auto refresh = [&] { [shown refresh]; };
        const auto current = delayed_gain_report(p, c, next, refresh, [&] {
            refresh();
            require(mode.indexOfSelectedItem == static_cast<NSInteger>(next) &&
                        [shown.settingValues[0].stringValue isEqualToString:@"…"] &&
                        !shown.settingValues[0].editable && !shown.settingSliders[0].enabled &&
                        !shown.settingValues[1].hidden &&
                        shown.settingValues[1].stringValue.length == 0 &&
                        text(shown.settingSliders[0].accessibilityValueDescription) ==
                            convolver::view::pending_gain_help,
                    "pending Gain: " + text(shown.settingValues[0].stringValue) + " | " +
                        text(shown.settingValues[1].stringValue));
        });
        require(text(shown.settingValues[0].stringValue) == current.gain_played &&
                    text(shown.settingValues[1].stringValue) == current.gain_note &&
                    !shown.settingValues[1].hidden,
                "Gain did not follow the matching report: " +
                    text(shown.settingValues[0].stringValue));
    };
    check_delay(convolver::GainMode::estimate); // Hide the old note until the report arrives.
    [mode selectItemAtIndex:0];
    [mode sendAction:mode.action to:mode.target];
    [shown refresh];
    require(p.settings().gain_mode == convolver::GainMode::set && shown.settingSliders[0].enabled &&
                shown.settingValues[0].enabled &&
                [shown.settingValues[0].stringValue isEqualToString:@"0"],
            "Gain mode back to Manual: " + text(shown.settingValues[0].stringValue));

    // A Gain the host set shows in the window; Option-click's reset is one
    // edit of the parameter, as the SDK asks of an editor.
    c.setParamNormalized(gain_id, normalized_gain(-6));
    [shown refresh];
    // PLUG-52: the slider sits on Gain's taper; the box reads decibels.
    require(std::abs(shown.settingSliders[0].doubleValue - convolver::view::gain_position(-6)) <
                    1e-6 &&
                [shown.settingValues[0].stringValue isEqualToString:@"-6"],
            "Gain from the host: " + text(shown.settingValues[0].stringValue));
    handler.edits.clear();
    [shown resetSetting:0];
    require(handler.kinds(gain_id) == "bpe" &&
                std::abs(handler.edits[1].value - normalized_gain(0)) < 1e-12 &&
                std::abs(c.getParamNormalized(gain_id) - normalized_gain(0)) < 1e-12,
            "Gain reset edits: " + handler.kinds(gain_id));

    // A Latency choice: one edit, the processor plays it at once (VST3-16)
    // and reports it, the host is asked to restart, and the window shows the
    // time it adds.
    handler.edits.clear();
    NSPopUpButton* latency = shown.settingMenus[1];
    [latency selectItemAtIndex:5];
    [latency sendAction:latency.action to:latency.target];
    require(handler.kinds(latency_id) == "bpe" && p.settings().latency == 1024 &&
                p.getLatencySamples() == 1024 && handler.latency_restarts() == 1,
            "Latency choice: " + handler.kinds(latency_id));
    [shown refresh];
    require([shown.settingValues[3].stringValue isEqualToString:@"Adds 21.3 ms"],
            "Latency note " + text(shown.settingValues[3].stringValue));
    // A choice whose processor cannot be built is not in use yet; the next
    // activation builds it. The latency the host reads has not changed, so
    // the host is not asked to restart until then (VST3-26).
    latency_preparation_for_tests = [] { throw std::runtime_error("test"); };
    [latency selectItemAtIndex:6];
    [latency sendAction:latency.action to:latency.target];
    latency_preparation_for_tests = nullptr;
    require(p.settings().latency == 2048 && p.getLatencySamples() == 1024 &&
                handler.latency_restarts() == 1,
            "failed Latency choice: " + std::to_string(handler.latency_restarts()) + " restarts");
    [shown refresh];
    require([shown.settingValues[3].stringValue
                rangeOfString:@"pending: the previous latency still plays"]
                    .location != NSNotFound,
            "Latency note after a failed choice " + text(shown.settingValues[3].stringValue));
    require(p.setActive(false) == kResultOk && p.setActive(true) == kResultOk &&
                p.getLatencySamples() == 2048 && handler.latency_restarts() == 1,
            "latency restart inside activation");
    [shown refresh];
    require(handler.latency_restarts() == 2, "missing latency restart after activation");
    require([shown.settingValues[3].stringValue isEqualToString:@"Adds 42.7 ms"],
            "Latency note after the restart " + text(shown.settingValues[3].stringValue));

    // Bypass: a click is one edit of the bypass parameter, and the host's
    // own bypass shows in the checkbox.
    require(!shown.bypassButton.hidden && shown.bypassButton.enabled &&
                shown.bypassButton.state == NSControlStateValueOff &&
                [shown.bypassButton.title isEqualToString:@"Bypass"],
            "Bypass checkbox");
    // DIAG-2 (jrp, 5 November 2026): Bypass sits at the end of the title
    // line, not on the window's bottom edge; PLUG-102 (decision 20): on
    // the top line, after the status.
    const NSRect bypass_frame = [shown convertRect:shown.bypassButton.bounds
                                          fromView:shown.bypassButton];
    const NSRect status_frame = [shown convertRect:shown.statusField.bounds
                                          fromView:shown.statusField];
    require(std::abs(NSMidY(bypass_frame) - NSMidY(status_frame)) < 6 &&
                NSMinX(bypass_frame) > NSMaxX(status_frame) &&
                NSMinX(bypass_frame) > NSWidth(shown.frame) / 2,
            "Bypass is not at the end of the title line: " + text(NSStringFromRect(bypass_frame)));
    handler.edits.clear();
    [shown.bypassButton performClick:nil];
    require(handler.kinds(bypass_id) == "bpe" && handler.edits[1].value == 1.0 &&
                c.getParamNormalized(bypass_id) == 1.0 &&
                shown.bypassButton.state == NSControlStateValueOn,
            "Bypass click edits: " + handler.kinds(bypass_id));
    c.setParamNormalized(bypass_id, 0.0);
    [shown refresh];
    require(shown.bypassButton.state == NSControlStateValueOff, "Bypass from the host");

    // A file chosen in the window loads in the processor and marks the
    // project changed.
    const auto folder = std::filesystem::temp_directory_path() /
                        ("convolver-vst3-editor-" + std::to_string(std::random_device{}()));
    std::filesystem::create_directories(folder);
    const auto file = folder / "room.wav";
    write_impulse_wav(file, 48000, 1, 8);
    require([shown loadFile:@(file.c_str())] && handler.dirty == 1, "file not loaded");
    require(
        [shown.statusField.stringValue isEqualToString:@"Active"] &&
            [shown.filterNameField.stringValue isEqualToString:@"room.wav"] &&
            [shown.watchNoteField.stringValue isEqualToString:@"Reloads when room.wav changes."],
        "after loading: " + text(shown.statusField.stringValue) + ", " +
            text(shown.filterNameField.stringValue) + ", " +
            text(shown.watchNoteField.stringValue));
    // A menu action must update the box before the next polling tick.
    [mode selectItemAtIndex:1];
    [mode sendAction:mode.action to:mode.target];
    const auto calculated = c.report();
    require(calculated && !calculated->gain_played.empty() &&
                text(shown.settingValues[0].stringValue) == calculated->gain_played &&
                shown.settingValues[0].enabled && !shown.settingValues[0].editable &&
                !shown.settingSliders[0].enabled,
            "Auto gain must be readable, read-only and current on selection");
    colours_follow_appearance(shown.settingValues[0]);
    check_delay(convolver::GainMode::no_clipping); // Hide Estimated's number this time.
    const auto safe = c.report();
    require(safe && safe->gain_played_db, "Clip-safe reports no gain");
    handler.edits.clear();
    [mode selectItemAtIndex:0];
    [mode sendAction:mode.action to:mode.target];
    // PLUG-119: Manual starts from the gain that played, one edit of each
    // parameter, and says so until Gain changes.
    require(shown.settingValues[0].editable && shown.settingSliders[0].enabled &&
                std::abs(gain_db(c.getParamNormalized(gain_id)) - *safe->gain_played_db) < 1e-4 &&
                p.settings().gain_mode == convolver::GainMode::set &&
                handler.kinds(gain_id) == "bpe" && handler.kinds(gain_mode_id) == "bpe" &&
                [shown.settingValues[1].stringValue isEqualToString:@"Taken from Clip-safe."],
            "the menu did not make the calculated gain editable immediately: " +
                text(shown.settingValues[0].stringValue) + ", " +
                text(shown.settingValues[1].stringValue) + ", " + handler.kinds(gain_id));
    c.setParamNormalized(gain_id, normalized_gain(0));
    [shown refresh];
    require([shown.settingValues[0].stringValue isEqualToString:@"0"] &&
                shown.settingValues[1].stringValue.length == 0,
            "a new Gain kept the note: " + text(shown.settingValues[1].stringValue));
    // A file far too loud for 0 dB plays in Auto, and Reload leaves Manual.
    {
        const auto loud = folder / "loud.wav";
        write_impulse_wav(loud, 48000, 1, 400, 400); // 46 dB at 0 Hz.
        const int dirty = handler.dirty;
        require([shown loadFile:@(loud.c_str())], "the loud file was refused");
        [shown refresh];
        require(mode.indexOfSelectedItem == 1 &&
                    p.settings().gain_mode == convolver::GainMode::estimate &&
                    [shown.settingValues[1].stringValue
                        hasPrefix:@"Set to Auto: this filter would play about "],
                "a loud file: " + text(shown.settingValues[1].stringValue));
        c.setParamNormalized(gain_mode_id, 0.0);
        [NSApp sendAction:shown.reloadItem.action to:shown.reloadItem.target from:nil];
        [shown refresh];
        require(mode.indexOfSelectedItem == 0 &&
                    p.settings().gain_mode == convolver::GainMode::set &&
                    c.getParamNormalized(gain_id) == normalized_gain(0),
                "Reload changed Gain mode: " + text(shown.settingValues[1].stringValue));
        require([shown loadFile:@(file.c_str())], "room.wav was refused");
        [shown refresh];
        std::filesystem::remove(loud); // From Recent Filters too.
        handler.dirty = dirty;
    }
    // PLUG-76: ordinary stereo bypass keeps the message collapsed and height
    // steady, Response's caption included, once the analysis has drawn it.
    {
        for (int i = 0; i < 200 && !shown.responseWorkspace.content.message.empty(); ++i) {
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
            [shown refresh];
        }
        const CGFloat active_h = NSHeight(shown.frame);
        c.setParamNormalized(bypass_id, 1.0);
        [shown refresh];
        require([shown.statusField.stringValue isEqualToString:@"Bypassed"] &&
                    NSHeight(shown.frame) == active_h && shown.problemsArea.hidden,
                "VST3 ordinary stereo bypass moved the window or showed a message");
        c.setParamNormalized(bypass_id, 0.0);
        [shown refresh];
        // PLUG-119: Mix and Bypass bring Response's caption, whose room the
        // plot gives, in the view the window opens on and in Impulse; it
        // keeps its room while either changes, and goes with them.
        CONVOLVER_RESPONSE_WORKSPACE* response = shown.responseWorkspace;
        const auto mix_before = c.getParamNormalized(mix_id);
        const auto first = response.content.view;
        std::optional<CGFloat> first_height;
        // At the opening size whatever the screen, so that the plot has
        // height to give.
        const NSSize had = shown.frame.size;
        [shown setFrameSize:NSMakeSize(560, convolver::view::opening_height)];
        for (const auto chosen : {first, convolver::view::ResponseView::impulse, first}) {
            [response chooseView:chosen];
            [shown refresh];
            [shown layoutSubtreeIfNeeded];
            const auto headline = [&] {
                return NSMinY([shown convertRect:response.headlineField.bounds
                                        fromView:response.headlineField]);
            };
            const CGFloat headline_then = headline(), plot_then = NSHeight(response.plot.frame);
            require(response.captionField.hidden, "Response has a caption with nothing to say");
            c.setParamNormalized(mix_id, 0.7);
            [shown refresh];
            [shown layoutSubtreeIfNeeded];
            const CGFloat steady = NSHeight(response.captionField.frame);
            require(!response.captionField.hidden && steady > 0 &&
                        std::abs(headline() - headline_then) <= 1 &&
                        NSHeight(response.plot.frame) < plot_then,
                    "Mix's caption moved the finding from " + std::to_string(headline_then) +
                        " to " + std::to_string(headline()));
            if (!first_height)
                first_height = steady;
            else if (chosen == first)
                require(steady == *first_height,
                        "the caption kept another view's room: " + std::to_string(steady) +
                            " for " + std::to_string(*first_height));
            for (const auto& [mix, bypassed] :
                 {std::pair{0.5, 0.0}, std::pair{0.5, 1.0}, std::pair{0.01, 0.0}}) {
                c.setParamNormalized(mix_id, mix);
                c.setParamNormalized(bypass_id, bypassed);
                [shown refresh];
                [shown layoutSubtreeIfNeeded];
                require(NSHeight(response.captionField.frame) == steady &&
                            std::abs(headline() - headline_then) <= 1,
                        "Mix " + std::to_string(mix) + ", Bypass " + std::to_string(bypassed) +
                            " moved Response: " + text(response.captionField.stringValue));
            }
            c.setParamNormalized(mix_id, mix_before);
            [shown refresh];
            [shown layoutSubtreeIfNeeded];
            require(response.captionField.hidden &&
                        std::abs(NSHeight(response.plot.frame) - plot_then) <= 1,
                    "the caption stayed: " + text(response.captionField.stringValue));
        }
        [shown setFrameSize:had];
    }
    // PLUG-116 (jrp's review of 1.4.70): a change of status moves nothing
    // on the top line. Choose Filter, the filter's name, the status and
    // Bypass keep their places, at the opening width and in a window a host
    // keeps narrower than the least width, the width kept between words.
    {
        const auto place = [&](NSView* v) { return [shown convertRect:v.bounds fromView:v]; };
        const auto places = [&] {
            return std::array{place(shown.chooseButton), place(shown.filterNameField),
                              place(shown.statusField), place(shown.bypassButton)};
        };
        const auto same = [](const auto& a, const auto& b) {
            return std::ranges::equal(a, b, [](NSRect x, NSRect y) { return NSEqualRects(x, y); });
        };
        const NSSize opened = shown.frame.size;
        for (const CGFloat width : {opened.width, std::round(opened.width * 5 / 7)}) {
            [shown setFrameSize:NSMakeSize(width, opened.height)];
            c.setParamNormalized(bypass_id, 0.0);
            [shown refresh];
            [shown layoutSubtreeIfNeeded];
            const auto active = places();
            require(!shown.statusField.isHiddenOrHasHiddenAncestor && !shown.chooseButton.hidden,
                    "the top line at " + std::to_string(width) +
                        " hid the status or Choose Filter");
            const auto unmoved = [&](NSString* word) {
                [shown refresh];
                [shown layoutSubtreeIfNeeded];
                require([shown.statusField.stringValue isEqualToString:word] &&
                            same(places(), active),
                        "status " + text(shown.statusField.stringValue) +
                            " moved the top line at " + std::to_string(width));
            };
            require(p.setActive(false) == kResultOk, "inactive");
            unmoved(@"Waiting for host"); // The widest.
            require(p.setActive(true) == kResultOk, "active again");
            unmoved(@"Active");
            c.setParamNormalized(bypass_id, 1.0);
            unmoved(@"Bypassed");
            c.setParamNormalized(bypass_id, 0.0);
            unmoved(@"Active");
        }
        [shown setFrameSize:opened];
        [shown layoutSubtreeIfNeeded];
    }
    // PERF-33: a refresh with the report unchanged sets no control the
    // report fills (text put in the title and Status stays), and one with
    // a changed report shows it. Nothing plays here, so nothing in the
    // report changes between the two refreshes on its own; a test host
    // that processed audio would need its report held still.
    {
        shown.titleField.stringValue = @"kept";
        shown.statusField.stringValue = @"kept";
        [shown refresh];
        require([shown.titleField.stringValue isEqualToString:@"kept"] &&
                    [shown.statusField.stringValue isEqualToString:@"kept"],
                "an unchanged report was shown again: " + text(shown.statusField.stringValue));
        c.setParamNormalized(bypass_id, 1.0);
        [shown refresh];
        require([shown.statusField.stringValue isEqualToString:@"Bypassed"] &&
                    [shown.titleField.stringValue rangeOfString:@"VST3 #"].location != NSNotFound,
                "a changed report was not shown: " + text(shown.titleField.stringValue) + ", " +
                    text(shown.statusField.stringValue));
        c.setParamNormalized(bypass_id, 0.0);
        [shown refresh];
        require([shown.statusField.stringValue isEqualToString:@"Active"],
                "after bypass: " + text(shown.statusField.stringValue));
    }
    require(NSEqualRects([shown convertRect:shown.workspaceBar.bounds fromView:shown.workspaceBar],
                         bar_opened),
            "the first filter moved the bar");
    // PLUG-102: with a filter, the description says what it is, and its
    // tooltip how long its longest path is.
    require(shown.descriptionField.stringValue.length > 0 &&
                label_reading(shown, shown.descriptionField.stringValue) ==
                    shown.descriptionField &&
                [shown.descriptionField.toolTip hasSuffix:@" taps"],
            "the description with a filter loaded: " + text(shown.descriptionField.stringValue) +
                " / " + text(shown.descriptionField.toolTip));

    // PLUG-50: the file is now first under Recent in the Choose Filter menu
    // (after its title, Choose File…, EDGE-19's folder, Previous and Next, Try
    // an Example (PLUG-45), Reload, the
    // automatic reload and what can be compared), and Reload, named for it, reads it
    // again.
    [shown updateFilterMenu];
    NSMenu* menu = shown.chooseButton.menu;
    const NSInteger heading = [menu indexOfItemWithTitle:@"Recent Filters"];
    require(heading > 5 && menu.numberOfItems > heading + 1 &&
                [menu itemWithTitle:@"Compare With Another Filter…"] &&
                [menu.itemArray[1].title isEqualToString:@"Choose File…"] &&
                menu.itemArray[2] == shown.folderItem && menu.itemArray[5] == shown.tryItem &&
                [[menu itemAtIndex:heading + 1].title hasPrefix:@"room.wav — "] &&
                [[menu itemAtIndex:heading + 1].toolTip isEqualToString:@(file.c_str())] &&
                [menu.itemArray.lastObject.title isEqualToString:@"Clear Recent Filters"],
            "Choose Filter menu: " + text(menu.itemArray.lastObject.title));
    require(shown.reloadItem.enabled &&
                [shown.reloadItem.title isEqualToString:@"Reload room.wav"] &&
                shown.watchItem.enabled && shown.watchItem.state == NSControlStateValueOn,
            "Reload items: " + text(shown.reloadItem.title));
    [menu performActionForItemAtIndex:[menu indexOfItem:shown.reloadItem]];
    require(handler.dirty == 2, "Reload did not load the file again");

    // A change to the file reloads it once the change has settled for one
    // check; a missing file does not.
    const auto await_baseline = [&] {
        for (int i = 0; i < 2000 && ![shown fileWatchReady]; ++i)
            [NSThread sleepForTimeInterval:0.001];
        require([shown fileWatchReady], "automatic reload did not start");
    };
    require([shown fileWatchReady], "reload did not supply the file's original stamp");
    NSString* room = @(file.c_str());
    NSFileManager* files = [NSFileManager defaultManager];
    require([files
                setAttributes:@{NSFileModificationDate : [NSDate dateWithTimeIntervalSinceNow:60]}
                 ofItemAtPath:room
                        error:nil],
            "touch the file");
    const auto await_check = [&](bool replaced_by_host) {
        for (int i = 0; i < 2000; ++i) {
            [NSThread sleepForTimeInterval:0.001];
            if ([shown checkForChanges])
                return !replaced_by_host;
            if (replaced_by_host &&
                [shown.filterNameField.stringValue isEqualToString:@"other.wav"])
                return true;
        }
        return false;
    };
    require(![shown checkForChanges] && await_check(false) && handler.dirty == 3,
            "a changed file was not reloaded");
    require(![shown checkForChanges], "reloaded again without a change");
    [menu performActionForItemAtIndex:[menu indexOfItem:shown.watchItem]]; // Off.
    require([files
                setAttributes:@{NSFileModificationDate : [NSDate dateWithTimeIntervalSinceNow:120]}
                 ofItemAtPath:room
                        error:nil] &&
                ![shown checkForChanges] && ![shown checkForChanges],
            "reloaded with the item unticked");
    require(![shown fileWatchReady] && shown.watchItem.state == NSControlStateValueOff,
            "the automatic reload is still ticked");
    // On again: the change made while off is not reloaded.
    [menu performActionForItemAtIndex:[menu indexOfItem:shown.watchItem]];
    await_baseline();
    std::filesystem::remove(file);
    require(![shown checkForChanges] && ![shown checkForChanges] && handler.dirty == 3,
            "a missing file was reloaded");

    // A list whose unused entry names a filter that is not installed (jrp's
    // review of fb0f549): a change to the entry that plays still reloads it.
    // EDGE-1: unused means no host would play it (after an entry for the
    // same rate and channels); an entry some host would play must have its
    // IRs, or the list is refused.
    write_impulse_wav(file, 48000, 1, 8);
    {
        std::ofstream shadowed(folder / "slow.cfg");
        shadowed << "48000 1 1 0\n0\n0\nmissing.wav\n0\n0\n0\n";
        std::ofstream room_cfg(folder / "room.cfg");
        room_cfg << "48000 1 1 0\n0\n0\nroom.wav\n0\n0\n0\n";
        std::ofstream list(folder / "list.txt");
        list << "room.cfg\nslow.cfg\n";
    }
    const int listed = handler.dirty;
    require([shown loadFile:@((folder / "list.txt").c_str())] && handler.dirty == listed + 1,
            "list not loaded: " + text(shown.explanationView.string));
    require([shown fileWatchReady], "no load-time stamps for the list");
    require([files
                setAttributes:@{NSFileModificationDate : [NSDate dateWithTimeIntervalSinceNow:180]}
                 ofItemAtPath:room
                        error:nil] &&
                ![shown checkForChanges] && await_check(false) && handler.dirty == listed + 2,
            "a list with a missing unused filter was not reloaded");

    // The filter replaced without the window reading the report (a preset
    // restored while the window was covered): a change to the file the
    // window loaded does not bring that file back.
    require([shown fileWatchReady], "automatic reload lost the list stamps");
    const auto other = folder / "other.wav";
    write_impulse_wav(other, 48000, 1, 8);
    require(c.load_file(other.string()), "other.wav not loaded");
    const int replaced = handler.dirty;
    require([files
                setAttributes:@{NSFileModificationDate : [NSDate dateWithTimeIntervalSinceNow:240]}
                 ofItemAtPath:room
                        error:nil] &&
                ![shown checkForChanges] && await_check(true) && handler.dirty == replaced &&
                [shown.filterNameField.stringValue isEqualToString:@"other.wav"],
            "a change to the old file replaced the newer filter: " +
                text(shown.filterNameField.stringValue));
    // PLUG-96: a fresh view reads the playing filter for sizing before the
    // host attaches it. The first scan must still see an edit in that gap.
    IPlugView* second = c.createView(ViewType::kEditor);
    require(second && second->getSize(&size) == kResultTrue, "size the second view");
    std::filesystem::last_write_time(other, std::filesystem::last_write_time(other) +
                                                std::chrono::minutes(1));
    NSWindow* another = [[NSWindow alloc] initWithContentRect:host.frame
                                                    styleMask:NSWindowStyleMaskTitled
                                                      backing:NSBackingStoreBuffered
                                                        defer:NO];
    another.releasedWhenClosed = NO;
    require(second->attached((__bridge void*)another.contentView, kPlatformTypeNSView) == kResultOk,
            "attach the second view");
    auto* opened = find_view(another.contentView);
    require(opened && ![opened checkForChanges], "reloaded before the edit settled");
    for (int i = 0; i < 2000 && ![opened checkForChanges]; ++i)
        [NSThread sleepForTimeInterval:0.001];
    require(handler.dirty == replaced + 1 && ![opened checkForChanges],
            "lost or repeated an edit between sizing and first attachment");
    require(second->removed() == kResultOk, "remove the second view");
    second->release();
    [another close];
    std::filesystem::remove(other);
    std::filesystem::remove(file);
    std::filesystem::remove(folder / "list.txt");

    [shown updateFilterMenu];
    require([menu.itemArray.lastObject.title isEqualToString:@"No Recent Filters"] &&
                !menu.itemArray.lastObject.enabled,
            "a missing file in the Choose Filter menu");

    // This test runs outside a bundle, so the view has no folder to name.
    shown.examplesFolder = nil;
    [shown updateFilterMenu];
    require(!shown.tryItem.hidden && !shown.tryItem.enabled &&
                [shown.tryItem.title containsString:@"Try an Example"] &&
                [shown.tryItem.title containsString:@"Folder unavailable"] &&
                !shown.tryItem.submenu,
            "no examples folder: " + text(shown.tryItem.title));
    // REL-46: one copy serves both installed formats and the extracted ZIP.
    const auto library = folder / "Library";
    const auto shared = library / "Application Support/Convolver/examples/try";
    // A manual installation without the shared examples must show the
    // exact folder in the menu. Reopening it after installation recovers.
    shown.examplesFolder = @(shared.c_str());
    [shown updateFilterMenu];
    require(!shown.tryItem.hidden && !shown.tryItem.enabled && !shown.tryItem.submenu &&
                [shown.tryItem.title containsString:@"Try an Example"] &&
                [shown.tryItem.title containsString:@(shared.c_str())],
            "missing shared examples: " + text(shown.tryItem.title));
    for (const auto* bundle : {"VST3/Convolver.vst3", "Components/Convolver.component"}) {
        require(convolver::view::mac_examples_folder(library / "Audio/Plug-Ins" / bundle) == shared,
                "the plug-in uses another Library for examples");
        require(convolver::view::mac_examples_folder(folder / bundle) == folder / "examples/try",
                "the plug-in misses the ZIP's examples");
    }
    const auto bundled = folder / "Convolver.vst3/Contents/Resources/Examples";
    std::filesystem::create_directories(bundled);
    require(convolver::view::mac_examples_folder(folder / "Convolver.vst3") == bundled,
            "standalone bundle lost its examples");
    std::filesystem::remove_all(folder / "Convolver.vst3");
    // PLUG-45: the chosen list plays its mono 48 kHz entry and stays out
    // of Recent Filters.
    std::filesystem::create_directories(shared.parent_path());
    std::filesystem::copy(CONVOLVER_TRY_EXAMPLES_DIR, shared,
                          std::filesystem::copy_options::recursive);
    [shown updateFilterMenu];
    NSMenu* examples = shown.tryItem.submenu;
    require(
        !shown.tryItem.hidden && shown.tryItem.enabled &&
            [shown.tryItem.title isEqualToString:@"Try an Example"] &&
            examples.numberOfItems == 9 &&
            [examples.itemArray.firstObject.title isEqualToString:@"Echo — three fading repeats"] &&
            [examples.itemArray.lastObject.title hasPrefix:@"Identity — "],
        "Try an Example: " + text(examples.itemArray.firstObject.title));
    const auto recent = convolver::recent_files();
    const int tried = handler.dirty;
    [examples performActionForItemAtIndex:0];
    require(handler.dirty == tried + 1 && [shown.statusField.stringValue isEqualToString:@"Active"],
            "Echo not loaded: " + text(shown.explanationView.string));
    require(convolver::recent_files() == recent, "an example joined Recent Filters");
    // PLUG-94: the bundled list never changes, so it is neither watched nor
    // reloaded.
    require(!shown.reloadItem.enabled && !shown.watchItem.enabled &&
                [shown.reloadItem.title isEqualToString:@"Reload"] &&
                shown.watchNoteField.stringValue.length == 0,
            "an example is watched: " + text(shown.watchNoteField.stringValue));
    std::filesystem::remove_all(shared);
    [shown updateFilterMenu];
    require(!shown.tryItem.enabled && !shown.tryItem.submenu &&
                [shown.tryItem.title containsString:@(shared.c_str())],
            "stale examples after the folder disappeared");
    std::filesystem::remove_all(folder);

    // EDGE-2 step 7: Response, the workspace the window opens on, shows the
    // playing filter's analysis, which the controller asks the processor
    // for: Echo's three repeats, on the view a short filter opens on.
    CONVOLVER_RESPONSE_WORKSPACE* response = shown.responseWorkspace;
    for (int i = 0; i < 200 && !response.content.message.empty(); ++i) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        [shown refresh];
    }
    require(shown.workspaceBar.selectedSegment == 0 && !response.hidden &&
                response.content.message.empty() && !response.content.panels.empty() &&
                [response.plot.accessibilityLabel hasSuffix:@"response, In 1 to Out 1"] &&
                response.plot.accessibilityChartDescriptor != nil &&
                response.headlineField.stringValue.length > 0,
            "Response for Echo: '" + response.content.message + "' " +
                text(response.plot.accessibilityLabel));

    // PLUG-99 & PLUG-118: Copy Diagnostics and Show Log in Finder are one size
    // smaller than Choose Filter; copying keeps button names and shows Copied
    // beside the button without moving it.
    require(shown.diagnosticsButton.controlSize == NSControlSizeSmall &&
                shown.logButton.controlSize == NSControlSizeSmall &&
                shown.chooseButton.controlSize == NSControlSizeRegular,
            "VST3 diagnostic button sizes");
    shown.pasteboard = [NSPasteboard pasteboardWithUniqueName];
    [shown.diagnosticsButton performClick:nil];
    NSString* copied = [shown.pasteboard stringForType:NSPasteboardTypeString];
    require([copied rangeOfString:@"Recent Convolver log lines for VST3 #"].location !=
                    NSNotFound &&
                [shown.diagnosticsButton.title isEqualToString:@"Copy Diagnostics"] &&
                [shown.diagnosticsCopiedField.stringValue isEqualToString:@"Copied"],
            "diagnostics: " + text(copied) + " | button " + text(shown.diagnosticsButton.title) +
                " | status " + text(shown.diagnosticsCopiedField.stringValue));
    response.pasteboard = shown.pasteboard;
    [response copyData:nil];
    require([[response.optionsMenu itemAtIndex:0].title isEqualToString:@"Plot options"] &&
                [response.dataCopiedField.stringValue isEqualToString:@"Copied"],
            "VST3 Copy Data: button " + text([response.optionsMenu itemAtIndex:0].title) +
                " | status " + text(response.dataCopiedField.stringValue));

    // PLUG-110: showing the reference lines (in Details) never changes the
    // view's size or asks the host for another; the workspace scrolls, with
    // a scroll bar in sight (PLUG-109), and nothing outside it moves.
    [shown showWorkspace:3];
    frame.asked.clear();
    const NSRect before_reference = shown.frame;
    const NSRect gain_before = [shown convertRect:shown.settingSliders[0].bounds
                                         fromView:shown.settingSliders[0]];
    NSScrollView* details = shown.referenceField.enclosingScrollView;
    const CGFloat document_before = NSHeight(details.documentView.frame);
    [shown showReference:YES];
    require(frame.asked.empty() && NSEqualRects(shown.frame, before_reference) &&
                NSEqualRects([shown convertRect:shown.settingSliders[0].bounds
                                       fromView:shown.settingSliders[0]],
                             gain_before) &&
                NSHeight(details.documentView.frame) > document_before + 20,
            "the reference lines moved the window: view " + text(NSStringFromRect(shown.frame)) +
                ", " + std::to_string(frame.asked.size()) + " resize requests");
    require(details.scrollerStyle == NSScrollerStyleLegacy && details.verticalScroller &&
                !details.verticalScroller.hidden,
            "the VST3 Details workspace has no visible scrollbar");
    ViewRect now;
    require(view->getSize(&now) == kResultTrue && now.getHeight() == NSHeight(before_reference),
            "the view's size changed: " + std::to_string(now.getHeight()));
    [shown showReference:NO];
    require(frame.asked.empty() && NSEqualRects(shown.frame, before_reference) &&
                std::abs(NSHeight(details.documentView.frame) - document_before) < 1,
            "hiding the reference lines: " + text(NSStringFromRect(shown.frame)));

    // EDGE-2: the user resizes the window. The host asks
    // checkSizeConstraint() for each size while the edge is dragged, then
    // gives it (onSize): a width of 560 points or more and a height no
    // shorter than the least the controls need (PLUG-110: never the
    // content's); the plot takes the extra height and width; Plot options
    // stays at the end of the first row at every width (PLUG-111); the
    // user's size is remembered for the next window, a host's is not.
    {
        [shown showWorkspace:0];
        // From 560 by 640, as on a screen with room for it and the host's
        // frame (CI's is shorter, so the view opened shorter: PLUG-120).
        ViewRect full_height(0, 0, 560, static_cast<int32>(convolver::view::opening_height));
        require(view->onSize(&full_height) == kResultTrue, "resizing: 560 by 640");
        const NSRect opened_frame = shown.frame;
        const NSRect plot_opened = response.plot.frame;
        // PLUG-110: the plot as tall as the opening size leaves it, no
        // shorter than its least.
        require(NSHeight(plot_opened) >= convolver::view::least_plot - 1,
                "resizing: at 560 points, plot " + std::to_string(NSHeight(plot_opened)));
        // PLUG-110 (jrp, 22 December 2026): at the smallest width, every
        // note under Gain and Mix and beside Latency shows whole in its slot.
        const auto in_window = [](NSView* v) { return [v convertRect:v.bounds toView:nil]; };
        const NSRect latency_then = in_window(shown.settingMenus[1]);
        const auto whole = [&](NSTextField* note, const std::vector<std::string>& texts) {
            NSString* before = note.stringValue;
            for (const auto& words : texts) {
                note.stringValue = @(words.c_str());
                [shown layoutSubtreeIfNeeded];
                const NSSize need = [note.cell
                    cellSizeForBounds:NSMakeRect(0, 0, NSWidth(note.bounds), CGFLOAT_MAX)];
                require(note.maximumNumberOfLines == 0 &&
                            note.lineBreakMode == NSLineBreakByWordWrapping &&
                            need.width <= NSWidth(note.bounds) + 0.5 &&
                            need.height <= NSHeight(note.bounds) + 0.5 &&
                            NSMinY(note.frame) >= -0.5 &&
                            NSMaxY(note.frame) <= NSHeight(note.superview.bounds) + 0.5 &&
                            NSEqualRects(in_window(shown.settingMenus[1]), latency_then),
                        "a note is cut at 560 points: " + words + ": needs " +
                            text(NSStringFromSize(need)) + " in " +
                            text(NSStringFromRect(note.bounds)));
            }
            note.stringValue = before;
            [shown layoutSubtreeIfNeeded];
        };
        // Gain's and Latency's labels, and Latency's note of one line, stand
        // level with the menus, whatever room the notes have.
        const auto level = [&](NSView* v, NSView* menu) {
            return v && std::abs(NSMidY(in_window(v)) - NSMidY(in_window(menu))) <= 2;
        };
        require(level(label_reading(shown, @"Gain:"), shown.settingMenus[0]) &&
                    level(label_reading(shown, @"Latency:"), shown.settingMenus[1]) &&
                    level(shown.settingValues[3], shown.settingMenus[1]),
                "Gain's or Latency's row is out of line");
        require(NSWidth(shown.frame) == 560, "the notes' width: not the smallest window");
        whole(shown.settingValues[1], convolver::view::gain_note_texts());
        whole(shown.mixNoteField, convolver::view::mix_note_texts());
        whole(shown.settingValues[3], convolver::view::latency_note_texts());
        ViewRect narrow(0, 0, 300, 100);
        require(view->checkSizeConstraint(&narrow) == kResultTrue && narrow.getWidth() == 560 &&
                    narrow.getHeight() > 100 && narrow.getHeight() < NSHeight(opened_frame),
                "resizing: too small became " + std::to_string(narrow.getWidth()) + " x " +
                    std::to_string(narrow.getHeight()));
        ViewRect huge(0, 0, 5000, 900); // No widest (jrp, 21 December 2026).
        require(view->checkSizeConstraint(&huge) == kResultTrue && huge.getWidth() == 5000 &&
                    huge.getHeight() == 900,
                "resizing: 5,000 points became " + std::to_string(huge.getWidth()));
        ViewRect larger(0, 0, 760, static_cast<int32>(NSHeight(opened_frame)) + 200);
        require(view->checkSizeConstraint(&larger) == kResultTrue && larger.getWidth() == 760,
                "resizing: 760 refused");
        require(view->onSize(&larger) == kResultTrue, "resizing: onSize");
        const NSRect plot_wide = response.plot.frame;
        require(NSWidth(shown.frame) == 760 && NSHeight(shown.frame) == larger.getHeight() &&
                    std::abs(NSWidth(plot_wide) - NSWidth(plot_opened) - 200) < 1 &&
                    NSHeight(plot_wide) >= NSHeight(plot_opened) + 199,
                "resizing: at 760, view " + text(NSStringFromRect(shown.frame)) + ", plot " +
                    text(NSStringFromRect(plot_wide)));
        // PLUG-111, PLUG-119: Plot options at the end of View's line, its
        // items in it, as at 560 points.
        const auto on_screen = [&](NSView* v) { return [v convertRect:v.bounds toView:nil]; };
        require(
            !response.optionsMenu.hidden && response.optionsMenu.pullsDown &&
                std::abs(NSMidY(on_screen(response.optionsMenu)) -
                         NSMidY(on_screen(response.viewMenu))) <= 2 &&
                response.showsItem.menu == response.optionsMenu.menu &&
                response.showsItem.submenu.numberOfItems == 2 &&
                NSMaxX(on_screen(response.optionsMenu)) <= NSMaxX(on_screen(response.plot)) + 1 &&
                NSMaxX(on_screen(response.optionsMenu)) >= NSMaxX(on_screen(response.plot)) - 1 &&
                response.cursorItem.menu == response.optionsMenu.menu &&
                response.dataCopyItem.menu == response.optionsMenu.menu &&
                response.smoothingItem.submenu.numberOfItems == 4,
            "resizing: Plot options at the end of View's line, at 760 points: " +
                text(NSStringFromRect(on_screen(response.optionsMenu))));
        // PLUG-110: Show Cursor, and the focus on the plot, move neither the
        // plot nor Plot options: the readout's line keeps its room.
        const NSRect plot_then = on_screen(response.plot);
        const NSRect options_then = on_screen(response.optionsMenu);
        const auto cursor_line = [&](const char* what, bool reads) {
            require((response.cursorField.stringValue.length > 0) == reads &&
                        NSEqualRects(on_screen(response.plot), plot_then) &&
                        NSEqualRects(on_screen(response.optionsMenu), options_then),
                    std::string("resizing: ") + what + ": reads \"" +
                        text(response.cursorField.stringValue) + "\", plot " +
                        text(NSStringFromRect(on_screen(response.plot))) + ", Plot options " +
                        text(NSStringFromRect(on_screen(response.optionsMenu))));
        };
        [response chooseOption:response.cursorItem];
        require(response.cursorItem.state == NSControlStateValueOn, "Show Cursor is not ticked");
        cursor_line("Show Cursor on", true);
        [response chooseOption:response.cursorItem];
        require(response.cursorItem.state == NSControlStateValueOff, "Show Cursor stays ticked");
        cursor_line("Show Cursor off", false);
        [shown.window makeFirstResponder:response.plot];
        cursor_line("the focus on the plot", true);
        [shown.window makeFirstResponder:nil];
        cursor_line("the focus off the plot", false);
        // PLUG-110: another view, chosen above the plot, fills the plot's
        // room again: no blank under Response, and nothing to scroll.
        NSScrollView* response_scroll = response.enclosingScrollView;
        for (const auto v :
             {convolver::view::ResponseView::impulse, convolver::view::ResponseView::frequency}) {
            [response chooseView:v];
            require(std::abs(NSHeight(response.frame) -
                             NSHeight(response_scroll.contentView.bounds)) <= 1,
                    "resizing: another view is " + std::to_string(NSHeight(response.frame)) +
                        " high in " + std::to_string(NSHeight(response_scroll.contentView.bounds)));
        }
        // At the least height the plot gives up height first; the workspace
        // scrolls only once the plot is at its least. It is the same
        // whatever the workspace shows.
        ViewRect shortest(0, 0, 760, 10);
        require(view->checkSizeConstraint(&shortest) == kResultTrue &&
                    view->onSize(&shortest) == kResultTrue,
                "resizing: shortest");
        const CGFloat plot_short = NSHeight(response.plot.frame);
        const BOOL whole_response = NSHeight(response.frame) <=
                                    NSHeight(response.enclosingScrollView.contentView.bounds) + 1;
        require(plot_short > convolver::view::least_plot - 1 &&
                    plot_short < NSHeight(plot_opened) &&
                    (whole_response || plot_short < convolver::view::least_plot + 1) &&
                    std::abs(NSHeight(shown.frame) - shortest.getHeight()) < 1,
                "resizing: at the least height, view " + text(NSStringFromRect(shown.frame)) +
                    ", plot " + text(NSStringFromRect(response.plot.frame)));
        // Wider, as on a laptop, a desktop and an ultrawide screen: never
        // harder to read or operate (jrp, 21 December 2026). The plot takes
        // the width; prose and the Gain row keep a readable width, its
        // slider and value together; buttons keep their own size; nothing
        // leaves the window.
        const auto in_view = [&](NSView* v) { return [v convertRect:v.bounds toView:shown]; };
        CGFloat plot_width = 0, least_slider = 0, least_prose = 0, least_choose = 0,
                least_bypass = 0;
        for (const int32 w : {560, 760, 1280, 1920, 3440}) {
            ViewRect at(0, 0, w, 900);
            require(view->checkSizeConstraint(&at) == kResultTrue &&
                        view->onSize(&at) == kResultTrue,
                    "resizing: to " + std::to_string(w));
            [shown layoutSubtreeIfNeeded];
            const NSRect slider = in_view(shown.settingSliders[0]);
            const NSRect value = in_view(shown.settingValues[0]);
            const CGFloat prose = response.headlineField.preferredMaxLayoutWidth;
            const CGFloat choose = NSWidth(shown.chooseButton.frame);
            const CGFloat bypass = NSWidth(shown.bypassButton.frame);
            if (w == 560) {
                least_slider = NSWidth(slider);
                least_prose = prose;
                least_choose = choose;
                least_bypass = bypass;
            }
            const std::string at_w = " at " + std::to_string(w);
            const CGFloat plot_now = NSWidth(response.plot.frame);
            require(std::abs(plot_now - NSWidth(plot_opened) - (w - 560)) < 1 &&
                        plot_now > plot_width,
                    "resizing: the plot " + std::to_string(plot_now) + " wide" + at_w);
            require(NSWidth(slider) <= least_slider + 100 && NSMinX(value) - NSMaxX(slider) <= 16 &&
                        prose <= std::max<CGFloat>(least_prose, 640),
                    "resizing: Gain's slider " + std::to_string(NSWidth(slider)) +
                        ", the headline wraps at " + std::to_string(prose) + at_w);
            require(std::abs(choose - least_choose) < 1 && std::abs(bypass - least_bypass) < 1,
                    "resizing: buttons resized" + at_w);
            for (NSView* v in @[
                     response.plot, shown.chooseButton, shown.bypassButton, shown.settingValues[0],
                     response.optionsMenu, shown.workspaceBar
                 ])
                require(v.hidden || NSMaxX(in_view(v)) <= NSWidth(shown.frame) + 0.5,
                        "resizing: " + text(v.className) + " outside the window" + at_w);
            // Prose and the settings' notes: within a readable width, and
            // none cut off (each as tall as its text at the width it has).
            NSMutableArray<NSTextField*>* readable = [NSMutableArray arrayWithArray:@[
                response.headlineField, response.captionField, shown.mixNoteField
            ]];
            [readable addObjectsFromArray:shown.settingValues];
            for (NSTextField* field in readable) {
                if (field.hidden || field.window == nil || field.editable ||
                    field.stringValue.length == 0)
                    continue; // The Gain box is a typed value, not a note.
                const NSRect r = in_view(field);
                const CGFloat needs =
                    [field.cell cellSizeForBounds:NSMakeRect(0, 0, NSWidth(r), CGFLOAT_MAX)].height;
                require(NSMaxX(r) <= 20 + 660 && needs <= NSHeight(r) + 1,
                        "resizing: \"" + text(field.stringValue) + "\" in " +
                            text(NSStringFromRect(r)) + ", needing " + std::to_string(needs) +
                            " high" + at_w);
            }
            plot_width = plot_now;
        }
        ViewRect kept_size(0, 0, 960, 800);
        require(view->checkSizeConstraint(&kept_size) == kResultTrue &&
                    view->onSize(&kept_size) == kResultTrue,
                "resizing: 960");
        // A size the host gives without asking first (a host or screen
        // limit) is taken, never remembered.
        ViewRect hosts(0, 0, 1000, 700);
        require(view->onSize(&hosts) == kResultTrue && NSWidth(shown.frame) == 1000 &&
                    NSHeight(shown.frame) == 700,
                "resizing: the host's size became " + text(NSStringFromRect(shown.frame)));

        // PLUG-110: the size the window opens at, with Response, playing and
        // then with a file refused: what each part of the height gets, and
        // the pictures CI keeps. The description and the bar stand still.
        ViewRect opening(0, 0, 560, 640);
        require(view->onSize(&opening) == kResultTrue && shown.problemsArea.hidden,
                "the opening size");
        const NSRect bar_then = in_view(shown.workspaceBar);
        const NSRect described_then = in_view(shown.descriptionField);
        print_heights(shown, "no problem");
        require([response.plot.axisLabels isEqualToArray:@[
                    @"20 Hz", @"50 Hz", @"100 Hz", @"200 Hz", @"500 Hz", @"1 kHz", @"2 kHz",
                    @"5 kHz", @"10 kHz", @"20 kHz"
                ]],
                "the frequencies under the plot at 560: " +
                    text([response.plot.axisLabels componentsJoinedByString:@", "]));
        if (!picture.empty())
            keep_picture(shown, picture);
        const auto refused_folder = std::filesystem::temp_directory_path() /
                                    ("convolver-refused-" + std::to_string(std::random_device{}()));
        std::filesystem::create_directories(refused_folder);
        const auto broken = refused_folder / "broken.wav";
        std::ofstream(broken) << "not a sound file";
        require(![shown loadFile:@(broken.c_str())] && !shown.problemsArea.hidden,
                "a broken file was taken");
        [shown layoutSubtreeIfNeeded];
        require(NSEqualRects(in_view(shown.workspaceBar), bar_then) &&
                    NSEqualRects(in_view(shown.descriptionField), described_then) &&
                    NSMinY(bar_then) >= NSMaxY(described_then) &&
                    NSMinY(in_view(shown.problemsArea)) >= NSMaxY(bar_then) &&
                    NSHeight(response.plot.frame) >= response.shortestPlot - 1 &&
                    plot_in_view(response),
                "a refusal at 560 x 640: the bar " + text(NSStringFromRect(bar_then)) + " then " +
                    text(NSStringFromRect(in_view(shown.workspaceBar))) + ", the problem " +
                    text(NSStringFromRect(in_view(shown.problemsArea))) + ", plot " +
                    std::to_string(NSHeight(response.plot.frame)));
        // What is cut short has a scroll bar that stays (PLUG-109).
        for (NSScrollView* cut in
             @[ shown.explanationView.enclosingScrollView, response.enclosingScrollView ])
            require(NSHeight(cut.documentView.frame) > NSHeight(cut.contentView.bounds) + 1 &&
                        cut.scrollerStyle == NSScrollerStyleLegacy && cut.verticalScroller &&
                        !cut.verticalScroller.hidden,
                    "a refusal at 560 x 640: no scroll bar beside " +
                        text(NSStringFromRect(cut.documentView.frame)) + " in " +
                        text(NSStringFromRect(cut.contentView.bounds)));
        print_heights(shown, "a refused file");
        if (!picture.empty()) {
            auto refused = picture;
            refused.replace_filename(picture.stem().string() + "-refused" +
                                     picture.extension().string());
            keep_picture(shown, refused);
        }
        std::filesystem::remove_all(refused_folder);

        // PLUG-110: at the least height, the workspace scrolls and Tab
        // brings each control into view.
        ViewRect low(0, 0, 560, static_cast<int32>([shown sizeWithin:NSMakeSize(560, 100)].height));
        require(view->onSize(&low) == kResultTrue, "Tab: the least height");
        tab_reveals(shown, response.enclosingScrollView);
        // Shorter than the least, where the host forces it: the body scrolls.
        ViewRect forced(0, 0, 560, low.getHeight() - 150);
        require(view->onSize(&forced) == kResultTrue, "Tab: a forced short window");
        tab_reveals(shown, shown.workspaceBar.enclosingScrollView);
        require(view->onSize(&low) == kResultTrue, "Tab: the least height again");
        [shown.window makeFirstResponder:nil];
        [shown.window orderOut:nil];
        require(frame.asked.empty(), "resizing asked the host for a size");
    }

    require(view->removed() == kResultOk && find_view(host.contentView) == nil, "remove");
    view->setFrame(nullptr);
    view->release();
    [host close];
    // EDGE-2: the size the user gave is the next window's.
    {
        const auto remembered = convolver::view::read_response_preferences(
            convolver::view::response_preferences_path());
        require(remembered.window_width == 960 && remembered.window_height == 800,
                "resizing: remembered " + std::to_string(remembered.window_width) + " x " +
                    std::to_string(remembered.window_height));
        // Within the screen, which a CI runner's may be shorter than 800
        // (PLUG-110); the least height can only make it taller.
        const NSRect screen = NSScreen.mainScreen.visibleFrame;
        const auto expected =
            convolver::view::opening_size({960, 800}, {NSWidth(screen), NSHeight(screen)}, 0);
        IPlugView* next = c.createView(ViewType::kEditor);
        ViewRect next_size;
        require(next && next->getSize(&next_size) == kResultTrue &&
                    std::abs(next_size.getWidth() - expected.width) <= 1 &&
                    next_size.getHeight() >= expected.height - 1,
                "resizing: the next window opens at " + std::to_string(next_size.getWidth()) +
                    " x " + std::to_string(next_size.getHeight()));
        next->release();
        std::error_code ignored;
        std::filesystem::remove(convolver::view::response_preferences_path(), ignored);
    }
    p.setActive(false);
    p.disconnect(&c);
    c.disconnect(&p);
    c.terminate();
    p.terminate();
}
// The view of the scroll cue at the workspace's top or bottom edge, or nil
// while it has nothing to say.
NSView* cue_in(NSView* view, bool above) {
    for (NSView* v in view.subviews) {
        if ([v.className containsString:@"EdgeCue"] && !v.hidden &&
            [[v valueForKey:@"above"] boolValue] == above)
            return v;
        if (NSView* found = cue_in(v, above))
            return found;
    }
    return nil;
}
// How solid the cue is at its top row and at its bottom one, 0 to 1.
std::pair<double, double> cue_ends(NSView* cue) {
    NSBitmapImageRep* drawn = [cue bitmapImageRepForCachingDisplayInRect:cue.bounds];
    [cue cacheDisplayInRect:cue.bounds toBitmapImageRep:drawn];
    const auto alpha = [&](NSInteger row) {
        return static_cast<double>([drawn colorAtX:drawn.pixelsWide / 2 y:row].alphaComponent);
    };
    return {alpha(0), alpha(drawn.pixelsHigh - 1)};
}

// PLUG-119: the window with nothing loaded, then Response's first view of a
// hall reverb: the words on what is heard only while it differs from the
// plot, the cues where the workspace has more, a disclosure's first lines
// scrolled into view, Latency's quiet line at the foot, and the notice of
// late blocks.
void first_view(const std::filesystem::path& picture) {
    std::error_code ignored;
    std::filesystem::remove(convolver::view::response_preferences_path(), ignored);
    HostApplication context;
    Handler handler;
    Frame frame;
    Processor p;
    Controller c;
    require(p.initialize(&context) == kResultOk && c.initialize(&context) == kResultOk &&
                c.setComponentHandler(&handler) == kResultOk && p.connect(&c) == kResultOk &&
                c.connect(&p) == kResultOk,
            "first view: initialize");
    SpeakerArrangement stereo = SpeakerArr::kStereo;
    require(p.setBusArrangements(&stereo, 1, &stereo, 1) == kResultOk, "first view: buses");
    p.activateBus(kAudio, kInput, 0, true);
    p.activateBus(kAudio, kOutput, 0, true);
    // One frame a block at 96 kHz, so that blocks run late on a fast computer
    // too: each has 10 us, and the hall has twice the taps of its 48 kHz one.
    ProcessSetup setup{kRealtime, kSample32, 1, 96000};
    require(p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk,
            "first view: activate");
    IPlugView* view = c.createView(ViewType::kEditor);
    require(view && view->setFrame(&frame) == kResultTrue, "first view: view");
    NSWindow* host =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 560, convolver::view::opening_height)
                                    styleMask:NSWindowStyleMaskTitled
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    host.releasedWhenClosed = NO;
    require(view->attached((__bridge void*)host.contentView, kPlatformTypeNSView) == kResultOk,
            "first view: attach");
    CONVOLVER_DIAGNOSTIC_VIEW* shown = find_view(host.contentView);
    require(shown != nil, "first view: no view");
    // Everything that is wrong at once: a run on CI's machines is slow.
    std::string wrong;
    const auto expect = [&](bool right, const std::string& what) {
        if (right)
            return;
        std::cerr << what << std::endl; // At once: a check after it may end the test.
        wrong += "\n  " + what;
    };
    // The opening size, on a screen with room for it.
    [shown setFrameSize:NSMakeSize(560, convolver::view::opening_height)];
    const auto in_view = [&](NSView* v) { return [shown convertRect:v.bounds fromView:v]; };
    const auto kept = [&](const char* part) {
        [shown layoutSubtreeIfNeeded];
        if (picture.empty())
            return;
        auto file = picture;
        file.replace_filename(picture.stem().string() + part + picture.extension().string());
        keep_picture(shown, file);
    };
    CONVOLVER_RESPONSE_WORKSPACE* response = shown.responseWorkspace;

    // Nothing loaded: what to do first, its two buttons in a row under the
    // words, and nothing to choose in Response.
    shown.examplesFolder = @(CONVOLVER_TRY_EXAMPLES_DIR);
    [shown refresh];
    [shown layoutSubtreeIfNeeded];
    {
        const NSRect words = in_view(shown.explanationView.enclosingScrollView);
        const NSRect first = in_view(shown.problemFixButton), second = in_view(shown.exampleButton);
        const NSRect box = in_view(shown.problemsArea);
        expect(
            [shown.problemHeadlineField.stringValue isEqualToString:@"Choose a filter to start."] &&
                [shown.problemFixButton.title isEqualToString:@"Choose File…"] &&
                !shown.exampleButton.hiddenOrHasHiddenAncestor &&
                response.viewMenu.hiddenOrHasHiddenAncestor &&
                response.optionsMenu.hiddenOrHasHiddenAncestor && !response.plot.hidden,
            "nothing loaded: " + text(shown.problemHeadlineField.stringValue) + " | " +
                text(shown.explanationView.string) + " | " + text(shown.problemFixButton.title));
        expect(NSMinY(first) >= NSMaxY(words) && NSMaxX(first) < NSMinX(second) &&
                   std::abs(NSMidY(first) - NSMidY(second)) <= 2 && NSMaxY(second) <= NSMaxY(box) &&
                   NSWidth(words) > NSWidth(box) - 60,
               "nothing loaded: the words " + text(NSStringFromRect(words)) + ", the buttons " +
                   text(NSStringFromRect(first)) + " and " + text(NSStringFromRect(second)));
        NSMenu* examples = shown.exampleButton.menu;
        [examples.delegate menuNeedsUpdate:examples];
        expect(examples.numberOfItems == 10 &&
                   [examples.itemArray[1].title isEqualToString:@"Echo — three fading repeats"],
               "Try an Example's button lists " + std::to_string(examples.numberOfItems - 1));
        kept("-empty");

        // A first file refused: the reason, and both ways to start stay.
        const BOOL loaded =
            [shown loadFile:[NSTemporaryDirectory()
                                stringByAppendingPathComponent:@"convolver-no-such-filter.wav"]];
        [shown refresh];
        expect(!loaded && [shown.statusField.stringValue isEqualToString:@"Load failed"] &&
                   [shown.problemHeadlineField.stringValue
                       containsString:@"convolver-no-such-filter.wav"] &&
                   !shown.problemFixButton.hiddenOrHasHiddenAncestor &&
                   !shown.exampleButton.hiddenOrHasHiddenAncestor,
               "first view: a first file refused: " + text(shown.statusField.stringValue) + " | " +
                   text(shown.problemHeadlineField.stringValue));
        // Without the examples, Try an Example names the folder it checked.
        shown.examplesFolder = @"/no/such/folder";
        [examples.delegate menuNeedsUpdate:examples];
        expect(examples.numberOfItems == 2 && !examples.itemArray[1].enabled &&
                   [examples.itemArray[1].title
                       isEqualToString:@"No examples found in /no/such/folder"],
               "without examples, Try an Example says " + text(examples.itemArray[1].title));
        shown.examplesFolder = @(CONVOLVER_TRY_EXAMPLES_DIR);
        // An example chosen from the button's menu.
        [examples.delegate menuNeedsUpdate:examples];
        [examples performActionForItemAtIndex:4];
        [shown refresh];
        expect([shown.filterNameField.stringValue isEqualToString:@"concert-hall.txt"] &&
                   shown.problemsArea.hidden,
               "first view: Concert hall chosen: " + text(shown.filterNameField.stringValue) +
                   " | " + text(shown.problemHeadlineField.stringValue));
        // Its first row is there at once, whether or not the answer is.
        [shown layoutSubtreeIfNeeded];
        expect(NSHeight(response.frame) <=
                   NSHeight(response.enclosingScrollView.contentView.bounds) + 1,
               "first view: Response scrolls as a first filter loads: " +
                   std::to_string(NSHeight(response.frame)) + " in " +
                   std::to_string(NSHeight(response.enclosingScrollView.contentView.bounds)));
    }
    for (int i = 0; i < 400 && !response.content.message.empty(); ++i) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        [shown refresh];
    }
    [response chooseView:convolver::view::ResponseView::decay];
    [shown layoutSubtreeIfNeeded];
    expect([response.headlineField.stringValue containsString:@"ades by 60 dB in "] &&
               response.captionField.hidden && shown.problemsArea.hidden,
           "first view: the reverb's finding: " + text(response.headlineField.stringValue) + " | " +
               text(response.captionField.stringValue));
    const NSRect more_box = in_view(response.moreButton), decay_box = in_view(response.decayButton);
    expect(std::abs(NSMidY(more_box) - NSMidY(decay_box)) <= 1 &&
               NSMaxX(more_box) < NSMinX(decay_box) &&
               std::abs(NSMidY(in_view(response.viewMenu)) -
                        NSMidY(in_view(response.optionsMenu))) <= 2,
           "first view: the disclosures, or the first row, are not in one line");
    kept("-reverb");

    // Filter only, from Plot options: the plot gives the words their room.
    const auto places = [&] {
        NSScrollView* workspace = response.enclosingScrollView;
        return "headline " + text(NSStringFromRect(in_view(response.headlineField))) + ", plot " +
               text(NSStringFromRect(in_view(response.plot))) + ", caption " +
               text(NSStringFromRect(in_view(response.captionField))) + ", Response " +
               std::to_string(NSHeight(response.frame)) + " in " +
               std::to_string(NSHeight(workspace.contentView.bounds));
    };
    const std::string places_then = places();
    expect(NSHeight(response.frame) <=
               NSHeight(response.enclosingScrollView.contentView.bounds) + 1,
           "first view: Response scrolls once a filter's finding shows: " + places_then);
    const CGFloat plot_then = NSHeight(response.plot.frame);
    const CGFloat headline_then = NSMinY(in_view(response.headlineField));
    [response chooseOption:response.showsItem.submenu.itemArray[1]];
    [shown layoutSubtreeIfNeeded];
    expect(!response.captionField.hidden && response.captionField.stringValue.length > 0 &&
               std::abs(NSMinY(in_view(response.headlineField)) - headline_then) <= 1 &&
               NSHeight(response.plot.frame) < plot_then &&
               [response.showsItem.title isEqualToString:@"Plot shows: Filter only"],
           "first view: Filter only: " + text(response.showsItem.title) + ", " + places() +
               "; before: " + places_then);
    [response chooseOption:response.showsItem.submenu.itemArray[0]];
    [shown layoutSubtreeIfNeeded];
    expect(response.captionField.hidden && std::abs(NSHeight(response.plot.frame) - plot_then) <= 1,
           "first view: Effective response again");

    // The cues, in the shortest window.
    expect(!shown.moreAbove && !shown.moreBelow && cue_in(shown, true) == nil &&
               cue_in(shown, false) == nil,
           "first view: a cue with nothing beyond");
    [shown setFrameSize:[shown sizeWithin:NSMakeSize(560, 100)]];
    [response.moreButton performClick:nil];
    [shown layoutSubtreeIfNeeded];
    NSScrollView* workspace = response.enclosingScrollView;
    const NSRect room = in_view(workspace), first_line = in_view(response.moreField);
    expect(!response.moreField.hidden && NSMinY(first_line) >= NSMinY(room) &&
               NSMinY(first_line) + 12 <= NSMaxY(room),
           "first view: More's first line is out of view: " + text(NSStringFromRect(first_line)) +
               " in " + text(NSStringFromRect(room)));
    const auto scroll_to = [&](CGFloat y) {
        [workspace.contentView scrollToPoint:NSMakePoint(0, y)];
        [workspace reflectScrolledClipView:workspace.contentView];
    };
    const CGFloat most =
        NSHeight(workspace.documentView.frame) - NSHeight(workspace.contentView.bounds);
    expect(most > 4, "first view: nothing to scroll in the shortest window");
    scroll_to(0);
    expect(!shown.moreAbove && shown.moreBelow, "first view: the cue at the top");
    scroll_to(most / 2);
    expect(shown.moreAbove && shown.moreBelow, "first view: the cues in the middle");
    kept("-both");
    NSView* above = cue_in(shown, true);
    NSView* below = cue_in(shown, false);
    expect(above && below && std::abs(NSMinY(in_view(above)) - NSMinY(room)) <= 1 &&
               std::abs(NSMaxY(in_view(below)) - NSMaxY(room)) <= 1,
           "first view: the cues are not at the workspace's edges");
    if (!NSWorkspace.sharedWorkspace.accessibilityDisplayShouldIncreaseContrast) {
        const auto [above_edge, above_in] = cue_ends(above);
        const auto [below_in, below_edge] = cue_ends(below);
        expect(above_edge > 0.7 && above_in < 0.2 && below_edge > 0.7 && below_in < 0.2,
               "first view: the cues fade " + std::to_string(above_edge) + " to " +
                   std::to_string(above_in) + " and " + std::to_string(below_in) + " to " +
                   std::to_string(below_edge));
    }
    // A click on a cue is the workspace's own.
    const NSPoint on_cue =
        [shown convertPoint:NSMakePoint(NSMidX(in_view(below)), NSMidY(in_view(below)))
                     toView:shown.superview];
    expect([shown hitTest:on_cue] != below, "first view: the cue takes the mouse");
    scroll_to(most);
    expect(shown.moreAbove && !shown.moreBelow, "first view: the cue at the end");
    [response.moreButton performClick:nil];
    [shown setFrameSize:NSMakeSize(560, convolver::view::opening_height)];
    [shown layoutSubtreeIfNeeded];
    expect(!shown.moreAbove && !shown.moreBelow, "first view: a cue stayed");

    // Latency: the last row, its menu as tall to click as Gain mode's.
    NSPopUpButton* latency = shown.settingMenus[1];
    const NSRect menu = in_view(latency), mode = in_view(shown.settingMenus[0]);
    expect(NSMinY(menu) >= NSMaxY(in_view(shown.mixNoteField)) - 1 && !latency.bordered &&
               NSHeight(menu) >= NSHeight(mode) - 1,
           "first view: Latency's menu is " + text(NSStringFromRect(menu)) + ", Gain mode's " +
               text(NSStringFromRect(mode)));

    // Late blocks: a notice, which moves no setting and goes with Clear Peaks,
    // or by itself ten seconds after the last.
    std::vector<float> in(1, 0.1F), left(1), right(1);
    std::array<float*, 2> ins{in.data(), in.data()}, outs{left.data(), right.data()};
    AudioBusBuffers input{}, output{};
    input.numChannels = output.numChannels = 2;
    input.channelBuffers32 = ins.data();
    output.channelBuffers32 = outs.data();
    ProcessData data{};
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;
    data.numSamples = 1;
    data.numInputs = data.numOutputs = 1;
    data.inputs = &input;
    data.outputs = &output;
    auto last = std::chrono::steady_clock::now(); // Before the newest reading.
    const auto play_late = [&] {
        for (int i = 0; i < 400 && shown.problemsArea.hidden; ++i) {
            for (int k = 0; k < 1024; ++k)
                expect(p.process(data) == kResultOk, "first view: process");
            last = std::chrono::steady_clock::now();
            [shown refresh];
        }
        [shown layoutSubtreeIfNeeded];
    };
    play_late();
    expect([shown.problemHeadlineField.stringValue
               isEqualToString:@"Convolver has run late, so the sound may have clicked."] &&
               !shown.problemsArea.hidden &&
               [shown.statusField.stringValue isEqualToString:@"Active"] &&
               NSEqualRects(in_view(latency), menu),
           "first view: late blocks: " + text(shown.problemHeadlineField.stringValue) + " | " +
               text(shown.explanationView.string) + " | " + text(shown.statusField.stringValue));
    kept("-late");
    [shown clearPeaks:nil];
    [shown refresh];
    expect(shown.problemsArea.hidden, "first view: Clear Peaks left the notice of late blocks");
    play_late();
    const auto since = [&] {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - last).count();
    };
    while (!shown.problemsArea.hidden && since() < 20) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.25, false);
        [shown refresh];
    }
    expect(shown.problemsArea.hidden && since() > 9.5,
           "first view: the notice of late blocks after " + std::to_string(since()) + " s");

    require(wrong.empty(), "first view:" + wrong);
    require(view->removed() == kResultOk, "first view: remove");
    view->setFrame(nullptr);
    view->release();
    [host close];
    std::filesystem::remove(convolver::view::response_preferences_path(), ignored);
    convolver::forget_recent_files();
    p.setActive(false);
    p.disconnect(&c);
    c.disconnect(&p);
    c.terminate();
    p.terminate();
}

// PLUG-132: the names beside the plot's curves, as Decay's Show Bands draws
// them for a named output. Each ends before the plot's edge at every width:
// whole in a wide window, with an ellipsis in one too small for it.
void curve_names() {
    convolver::view::ResponseContent content;
    convolver::view::PlotPanel panel;
    panel.y.from = -60;
    panel.y.to = 0;
    for (const char* label : {"125 Hz 0.5 s", "Front left, all frequencies"}) {
        convolver::view::PlotCurve k;
        k.label = label;
        k.colour = convolver::view::CurveColour::band;
        k.x = {0, 1};
        k.y = panel.curves.empty() ? std::vector<double>{-10, -10} : std::vector<double>{-40, -40};
        panel.curves.push_back(std::move(k));
    }
    content.panels.push_back(std::move(panel));
    for (const CGFloat width : {400, 520, 1200}) {
        CONVOLVER_RESPONSE_PLOT* plot =
            [[CONVOLVER_RESPONSE_PLOT alloc] initWithFrame:NSMakeRect(0, 0, width, 200)];
        plot.appearance = [NSAppearance appearanceNamed:NSAppearanceNameAqua];
        [plot showContent:content];
        NSBitmapImageRep* drawn = [plot bitmapImageRepForCachingDisplayInRect:plot.bounds];
        [plot cacheDisplayInRect:plot.bounds toBitmapImageRep:drawn];
        const double scale = static_cast<double>(drawn.pixelsWide) / width;
        const auto inked = [&](NSInteger x) {
            const auto inset = static_cast<NSInteger>(2 * scale);
            for (NSInteger y = inset; y < drawn.pixelsHigh - inset; ++y) {
                NSColor* c = [[drawn colorAtX:x
                                            y:y] colorUsingColorSpace:NSColorSpace.sRGBColorSpace];
                if (c.redComponent + c.greenComponent + c.blueComponent < 1.9)
                    return true;
            }
            return false;
        };
        auto last = drawn.pixelsWide - static_cast<NSInteger>(2 * scale) - 1;
        while (last > 0 && !inked(last))
            --last;
        const double ends = static_cast<double>(last) / scale;
        NSArray<NSString*>* cut = plot.cutNames;
        const std::string at = "curve names: at " + std::to_string(width) + " wide, " +
                               std::to_string(cut.count) + " cut, the last column at " +
                               std::to_string(ends);
        std::cout << at << '\n';
        require(ends < width - 5 && ends > width - 20, at);
        if (width == 400)
            require([cut isEqualToArray:@[ @"Front left, all frequencies" ]], at);
        if (width == 1200)
            require(cut.count == 0, at);
    }
}

// PLUG-22 with PLUG-23: a 2->6 crossover on a six-channel track has no dry
// signal, so Mix is dimmed with the report's note under it, and stays
// disabled across refreshes (reading the settings enables the controls).
void mix_note() {
    SurroundCrossover session;
    Controller& c = session.c;
    Frame& frame = session.frame;
    IPlugView* view = c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue && view->setFrame(&frame) == kResultTrue,
            "mix note view");
    NSWindow* host =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, size.getWidth(), size.getHeight())
                                    styleMask:NSWindowStyleMaskTitled
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    host.releasedWhenClosed = NO;
    require(view->attached((__bridge void*)host.contentView, kPlatformTypeNSView) == kResultOk,
            "mix note attach");
    CONVOLVER_DIAGNOSTIC_VIEW* shown = find_view(host.contentView);
    require(shown != nil, "mix note: no view");
    for (int i = 0; i < 3; ++i) {
        [shown refresh];
        require([shown.statusField.stringValue isEqualToString:@"Active"] &&
                    !shown.mixNoteField.superview.hidden &&
                    [shown.mixNoteField.stringValue rangeOfString:@"Mix has no effect"].location !=
                        NSNotFound &&
                    !shown.settingSliders[1].enabled && !shown.settingValues[2].enabled &&
                    shown.settingSliders[0].enabled,
                "Mix not dimmed with a note, refresh " + std::to_string(i) + ": " +
                    text(shown.mixNoteField.stringValue));
    }
    // EDGE-26, EDGE-13: nor does Width do anything here, and Reverb says why;
    // and an impulse has no delay to report.
    [shown showWorkspace:2];
    CONVOLVER_SETTING_ROWS* reverb = shown.settingRows;
    require(!shown.reverbWorkspace.hidden && !reverb.widthSlider.enabled &&
                !reverb.widthField.enabled &&
                text(shown.reverbWorkspace.widthNoteField.stringValue)
                    .starts_with("Width is off for this filter") &&
                [reverb.matchNoteField.stringValue hasSuffix:@"so it plays as it was designed."],
            "Reverb for a crossover: " + text(shown.reverbWorkspace.widthNoteField.stringValue) +
                " | " + text(reverb.matchNoteField.stringValue));
    [reverb.reportDelayButton performClick:nil];
    [shown refresh];
    require(text(reverb.filterDelayNoteField.stringValue) ==
                    "This filter has no delay of its own to report." &&
                NSMaxY([shown convertRect:reverb.filterDelayNoteField.bounds
                                 fromView:reverb.filterDelayNoteField]) <=
                    NSMinY([shown convertRect:shown.settingMenus[1].bounds
                                     fromView:shown.settingMenus[1]]) +
                        1,
            "the line over Latency: " + text(reverb.filterDelayNoteField.stringValue));
    [reverb.reportDelayButton performClick:nil];
    bool ignored = false;
    for (NSTextField* value in shown.audioValues)
        ignored = ignored ||
                  [value.stringValue rangeOfString:@"inputs 3–6 ignored"].location != NSNotFound;
    require(ignored, "Host channels does not name the ignored inputs");
    [shown showWorkspace:1];
    // Before audio starts, each unnamed band shows its number and source.
    const auto rows = convolver::test::rows_text(shown);
    std::string expected;
    for (int i = 0; i < 6; ++i)
        expected += (i ? "\nOut " : "Out ") + std::to_string(i + 1) + "\tno audio yet\t" +
                    (i % 2 == 0 ? "In 1" : "In 2");
    const auto button = text([shown.workspaceBar labelForSegment:1]);
    require(button == "Outputs" && rows == expected,
            "Outputs for a 2 to 6 crossover: " + rows + " | " + button);
    require(view->removed() == kResultOk, "mix note remove");
    view->release();
    [host close];
    session.close();
}
// VST3-47: REAPER offers a key to the view (IPlugView::onKeyDown) before
// using it as its own shortcut, so Space on a focused button started
// playback. The view gives the key to the focused control, as AppKit would,
// and keeps it if the control used it: Space presses Bypass once, even if
// the host then dispatches it too, and typing and Return reach the Gain
// box. A key the control leaves (Space on a slider), a shortcut, or a key
// while nothing in the view has the focus stays the host's. The key is the
// one the application is dispatching (NSApp.currentEvent).
void host_keys() {
    SurroundCrossover session;
    Controller& c = session.c;
    Handler& handler = session.handler;
    IPlugView* view = c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue &&
                view->setFrame(&session.frame) == kResultTrue,
            "keys view");
    NSWindow* host =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, size.getWidth(), size.getHeight())
                                    styleMask:NSWindowStyleMaskTitled
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    host.releasedWhenClosed = NO;
    require(view->attached((__bridge void*)host.contentView, kPlatformTypeNSView) == kResultOk,
            "keys attach");
    CONVOLVER_DIAGNOSTIC_VIEW* shown = find_view(host.contentView);
    require(shown != nil, "keys: no view");
    [host orderFrontRegardless];
    [shown refresh];
    // The key as the host's application takes it from its queue.
    const auto next = [&](NSEventType type, NSString* chars, unsigned short code,
                          NSEventModifierFlags flags) {
        [NSApp postEvent:[NSEvent keyEventWithType:type
                                                location:NSZeroPoint
                                           modifierFlags:flags
                                               timestamp:NSProcessInfo.processInfo.systemUptime
                                            windowNumber:host.windowNumber
                                                 context:nil
                                              characters:chars
                             charactersIgnoringModifiers:chars
                                               isARepeat:NO
                                                 keyCode:code]
                 atStart:YES];
        NSEvent* event = [NSApp nextEventMatchingMask:NSEventMaskKeyDown | NSEventMaskKeyUp
                                            untilDate:NSDate.distantPast
                                               inMode:NSDefaultRunLoopMode
                                              dequeue:YES];
        require(event != nil && NSApp.currentEvent == event, "keys: no current key event");
        return event;
    };
    const auto offer = [&](NSString* chars, unsigned short code, NSEventModifierFlags flags = 0) {
        next(NSEventTypeKeyDown, chars, code, flags);
        return view->onKeyDown([chars characterAtIndex:0], 0, 0) == kResultTrue;
    };
    const auto release = [&](NSString* chars, unsigned short code) {
        next(NSEventTypeKeyUp, chars, code, 0);
        return view->onKeyUp([chars characterAtIndex:0], 0, 0) == kResultTrue;
    };
    NSButton* bypass = shown.bypassButton;
    require([host makeFirstResponder:bypass], "keys: Bypass took no focus");
    const NSControlStateValue was = bypass.state;
    handler.edits.clear();
    // Pressed and released, as a person types it.
    require(offer(@" ", 49), "Space on Bypass was not kept");
    require(release(@" ", 49), "Space's release on Bypass was not kept");
    require(bypass.state != was && handler.kinds(bypass_id) == "bpe",
            "Space on Bypass: edits " + handler.kinds(bypass_id));
    // A host that dispatches the press and release as well: the view has
    // had them.
    require(offer(@" ", 49), "Space on Bypass, again");
    [NSApp sendEvent:NSApp.currentEvent];
    require(release(@" ", 49), "Space's release on Bypass, again");
    [NSApp sendEvent:NSApp.currentEvent];
    require(bypass.state == was && handler.kinds(bypass_id) == "bpebpe",
            "Space on Bypass that the host also sent: edits " + handler.kinds(bypass_id));
    require(!offer(@" ", 49, NSEventModifierFlagCommand), "Command-Space on Bypass was kept");
    NSSlider* slider = shown.settingSliders[0];
    const double at = slider.doubleValue;
    require([host makeFirstResponder:slider] && !offer(@" ", 49) && slider.doubleValue == at &&
                !release(@" ", 49),
            "Space on the Gain slider, or its release, was kept");
    // Typing and Return in the Gain box: one edit.
    NSTextField* box = shown.settingValues[0];
    require([host makeFirstResponder:box], "keys: the Gain box took no focus");
    handler.edits.clear();
    require(offer(@"-", 27) && offer(@"3", 20) && offer(@"\r", 36),
            "typing in the Gain box was not kept");
    require(handler.kinds(gain_id) == "bpe" &&
                std::abs(c.getParamNormalized(gain_id) - normalized_gain(-3)) < 1e-9,
            "Return in the Gain box: edits " + handler.kinds(gain_id));
    // PLUG-115: REAPER gets Escape whenever the focused box has no
    // uncommitted edit, including immediately after Return or cancellation.
    handler.edits.clear();
    require(!offer(@"\033", 53) && !release(@"\033", 53), "Escape after Return was kept");
    const auto cancel = [&](NSTextField* field, NSString* chars, unsigned short code,
                            NSString* restored) {
        require(offer(chars, code) && ![field.stringValue isEqualToString:restored],
                "no pending edit in " + text(field.accessibilityLabel));
        require(offer(@"\033", 53) && release(@"\033", 53),
                "Escape did not stay with the pending edit");
        require([field.stringValue isEqualToString:restored] &&
                    [field.currentEditor.string isEqualToString:restored] && handler.edits.empty(),
                "Escape sent an edit or failed to restore " + text(field.accessibilityLabel));
    };
    cancel(box, @"7", 26, @"-3");
    require(!offer(@"\033", 53) && !release(@"\033", 53), "second Escape was kept");
    [host makeFirstResponder:nil];
    require(handler.edits.empty() &&
                std::abs(c.getParamNormalized(gain_id) - normalized_gain(-3)) < 1e-9,
            "Escape or leaving the box committed the cancelled Gain");
    require([host makeFirstResponder:box] && !offer(@"\033", 53) && !release(@"\033", 53),
            "Escape in an untouched box was kept");
    cancel(box, @"a", 0, @"-3");
    require(offer(@"5", 23) && offer(@"\r", 36) && handler.kinds(gain_id) == "bpe" &&
                std::abs(c.getParamNormalized(gain_id) - normalized_gain(5)) < 1e-9,
            "typing after Escape did not set Gain once on Return");
    // PLUG-111: Space and Return each open Plot options' menu, once; here it
    // closes again without a choice.
    [shown showWorkspace:0];
    CONVOLVER_RESPONSE_WORKSPACE* response = shown.responseWorkspace;
    for (int i = 0; i < 200 && !response.content.message.empty(); ++i) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        [shown refresh];
    }
    NSPopUpButton* options = response.optionsMenu;
    require(!options.hidden && [host makeFirstResponder:options],
            "keys: Plot options took no focus");
    __block int opened = 0;
    id tracking = [NSNotificationCenter.defaultCenter
        addObserverForName:NSMenuDidBeginTrackingNotification
                    object:options.menu
                     queue:nil
                usingBlock:^(NSNotification* note) {
                  ++opened;
                  [static_cast<NSMenu*>(note.object)
                      performSelector:@selector(cancelTrackingWithoutAnimation)
                           withObject:nil
                           afterDelay:0.1
                              inModes:@[ NSEventTrackingRunLoopMode, NSDefaultRunLoopMode ]];
                }];
    require(offer(@" ", 49) && opened == 1,
            "Space on Plot options was not kept, or opened its menu " + std::to_string(opened) +
                " times");
    release(@" ", 49);
    require(offer(@"\r", 36) && opened == 2,
            "Return on Plot options was not kept, or opened its menu " +
                std::to_string(opened - 1) + " times");
    release(@"\r", 36);
    require(opened == 2 && !offer(@"\r", 36, NSEventModifierFlagCommand),
            "a key's release opened Plot options' menu, or Command-Return was kept");
    [NSNotificationCenter.defaultCenter removeObserver:tracking];
    // Text no one types in (the problem's explanation) takes every key it
    // is sent: Space there stays the host's, as on Windows.
    const auto wave = std::filesystem::temp_directory_path() /
                      ("convolver-keys-" + std::to_string(std::random_device{}()) + ".wav");
    std::ofstream(wave) << "not a sound file";
    require(!c.load_file(wave.string()), "keys: the broken file loaded");
    [shown refresh];
    require([host makeFirstResponder:shown.explanationView] && !offer(@" ", 49),
            "Space in the problem's explanation was kept");
    [host makeFirstResponder:nil];
    require(!offer(@" ", 49), "Space with no focus in the view was kept");
    // The crossover has no dry path. Load a matching filter to exercise Mix.
    write_impulse_wav(wave, 48000, 6, 8);
    require(c.load_file(wave.string()), "keys: six-channel filter did not load");
    std::filesystem::remove(wave);
    [shown refresh];
    NSTextField* mix = shown.settingValues[2];
    require(mix.enabled && [host makeFirstResponder:mix], "keys: no Mix focus before closing");
    handler.edits.clear();
    cancel(mix, @"7", 26, @"100");
    [host close];
    require(view->removed() == kResultOk, "keys remove");
    view->release();
    require(handler.edits.empty() && c.getParamNormalized(mix_id) == 1,
            "closing after Escape committed the cancelled Mix");
    session.close();
}

void audio_rows_follow_report_changes() {
    convolver::HostReport report;
    report.audio.push_back({"Sample rate", "48 kHz", "", false, "Host sample rate"});
    auto* current = &report;
    auto* view = [[CONVOLVER_DIAGNOSTIC_VIEW alloc] initWithFrame:NSZeroRect
        report:^std::optional<convolver::HostReport> {
          return *current;
        }
        diagnostics:^NSString* {
          return @"";
        }
        settings:@[]
        bypass:nil
        loader:nil];
    [view refresh];
    NSTextField* first = view.audioValues.firstObject;
    require(first && [first.stringValue isEqualToString:@"48 kHz"], "initial audio fact");
    report.filter_name = "Hall";
    [view refresh];
    require(view.audioValues.firstObject == first, "renaming the filter replaced its audio fact");
    report.audio.front().value = "96 kHz";
    [view refresh];
    require([view.audioValues.firstObject.stringValue isEqualToString:@"96 kHz"],
            "changed audio fact did not reach the window");
}

// PLUG-10: the Output section follows the meter source, hidden without one,
// and Clear Peaks calls the format's reset and reads the meters again.
void output_section_follows_meters() {
    convolver::HostReport report;
    auto* view = [[CONVOLVER_DIAGNOSTIC_VIEW alloc] initWithFrame:NSZeroRect
        report:^std::optional<convolver::HostReport> {
          return report;
        }
        diagnostics:^NSString* {
          return @"";
        }
        settings:@[]
        bypass:nil
        loader:nil];
    [view refresh];
    // PLUG-102: Speakers says what to expect before anything is measured.
    CONVOLVER_OUTPUTS_WORKSPACE* speakers = view.speakersWorkspace;
    require([speakers.summaryField.stringValue isEqualToString:@(convolver::view::no_levels_yet)] &&
                speakers.list.hidden && speakers.adjustBox.hidden &&
                !speakers.clearPeaksButton.enabled,
            "Speakers without meters: " + text(speakers.summaryField.stringValue));
    auto meters = std::make_shared<convolver::HostMeters>();
    meters->sample_rate = 48000;
    meters->frames = 48000;
    meters->outputs = {{.peak = 2, .level = .5f, .overs = 3}, {}};
    __block int resets = 0;
    view.meterSource = ^std::optional<convolver::HostMeters> {
        return *meters;
    };
    // Refused once, as the Audio Unit refuses while a load holds it: the
    // view asks again at the next refresh.
    view.meterReset = ^BOOL {
      if (++resets == 1)
          return NO;
      *meters = {.outputs = {{}, {}}, .processing = {}, .frames = 0, .sample_rate = 48000};
      return YES;
    };
    [view refresh];
    require([speakers.summaryField.stringValue
                isEqualToString:@"⚠︎ Peak +6.0 dBFS on Out 1 in 1.0 s; 3 samples over full scale"] &&
                [speakers.lineField.stringValue containsString:@"Clip-safe"] &&
                convolver::test::rows_text(view) ==
                    "Out 1\t−6.0 dBFS now, peak +6.0 dBFS, 3 samples over full scale\t\n"
                    "Out 2\tno audio yet\t" &&
                speakers.clearPeaksButton.enabled,
            "Speakers: " + text(speakers.summaryField.stringValue) + " | " +
                convolver::test::rows_text(view));
    // PLUG-102: samples over full scale stay in Speakers, with a sign on
    // its segment of the bar; the problems area is for the report's problem.
    require([[view.workspaceBar labelForSegment:1] isEqualToString:@"⚠︎ Outputs"] &&
                [[view.workspaceBar toolTipForSegment:1] length] > 0,
            "no sign of clipping on the bar");
    [speakers.clearPeaksButton performClick:nil];
    require(resets == 1 && [speakers.lineField.stringValue containsString:@"Clip-safe"],
            "a refused Clear Peaks");
    [view refresh];
    require(resets == 2 &&
                [speakers.lineField.stringValue
                    isEqualToString:@(convolver::view::meter_note().c_str())] &&
                [speakers.summaryField.stringValue
                    isEqualToString:@"No audio in 0.0 s; no samples over full scale"] &&
                [[view.workspaceBar labelForSegment:1] isEqualToString:@"Outputs"],
            "after Clear Peaks: " + text(speakers.summaryField.stringValue));
    [view refresh];
    require(resets == 2, "Clear Peaks asked again once taken");
}

// EDGE-20: Speakers in the window a host opens, with a 2 to 6 crossover: the
// rows select, mute and solo; a solo is said in every other view with its
// button; the Adjust box sets, refuses and puts back as a user types; and what
// can make a speaker louder asks first. Each is read back from the processor's
// own report. With a picture named, the window's pictures of it stand beside.
void outputs_panel(const std::filesystem::path& picture) {
    std::error_code ignored;
    std::filesystem::remove(convolver::view::response_preferences_path(), ignored);
    SurroundCrossover session;
    Controller& c = session.c;
    IPlugView* view = c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue &&
                view->setFrame(&session.frame) == kResultTrue,
            "outputs: view");
    NSWindow* host =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, size.getWidth(), size.getHeight())
                                    styleMask:NSWindowStyleMaskTitled
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    host.releasedWhenClosed = NO;
    require(view->attached((__bridge void*)host.contentView, kPlatformTypeNSView) == kResultOk,
            "outputs: attach");
    CONVOLVER_DIAGNOSTIC_VIEW* shown = find_view(host.contentView);
    require(shown != nil, "outputs: no view");
    [host orderFrontRegardless];
    CONVOLVER_OUTPUTS_WORKSPACE* s = shown.speakersWorkspace;
    [shown showWorkspace:1];
    play(session.p, .25f, 3, 6);
    [shown refresh];
    const auto held = [&] {
        const auto report = c.report();
        require(report.has_value(), "outputs: no report");
        return report->speaker_settings;
    };
    const auto details = [&](NSUInteger i) { return text(s.rows[i].detailsField.stringValue); };
    const auto line = [&] { return text(s.lineField.stringValue); };
    const auto contains = [](const std::string& words, const char* part) {
        return words.find(part) != std::string::npos;
    };
    const auto on = [](NSButton* button) { return button.state == NSControlStateValueOn; };
    const auto keep = [&](const char* part) {
        if (picture.empty())
            return;
        auto file = picture;
        file.replace_filename(picture.stem().string() + part + picture.extension().string());
        keep_picture(shown, file);
    };
    // A row's box, wholly in view in the list. Not from its visibleRect,
    // which can reach past a view that does not clip to its bounds.
    const auto in_view = [&](NSUInteger i) {
        return NSContainsRect(NSInsetRect(s.list.documentVisibleRect, -0.5, -0.5), s.rows[i].frame);
    };
    const auto places = [&] {
        return "the list shows " + text(NSStringFromRect(s.list.documentVisibleRect)) +
               ", Out 6 is at " + text(NSStringFromRect(s.rows[5].frame));
    };
    require(s.rows.count == 6 && on(s.rows[0].selectButton) &&
                text(s.adjustField.stringValue) == "Adjust Out 1" &&
                text(s.trimField.stringValue) == "0.0" && !s.resetButton.enabled &&
                !s.resetAllButton.enabled && !s.clearSoloButton.enabled,
            "outputs: at first: " + text(s.adjustField.stringValue));
    require(contains(text(s.rows[0].levelField.stringValue), "dBFS now") && details(0) == "In 1",
            "outputs: a row: " + convolver::test::rows_text(shown));

    // Everything of the panel has its room: nothing overlaps or is cut.
    const auto placed = [&](NSView* v) { return [s convertRect:v.bounds fromView:v]; };
    const auto apart = [&](NSView* a, NSView* b, const char* what) {
        require(!NSIntersectsRect(NSInsetRect(placed(a), 1, 1), NSInsetRect(placed(b), 1, 1)),
                std::string("outputs: ") + what + " overlap: " + text(NSStringFromRect(placed(a))) +
                    " and " + text(NSStringFromRect(placed(b))));
    };
    apart(s.neverButton, s.clearSoloButton, "the box and Clear Solo");
    apart(s.clearSoloButton, s.resetAllButton, "Clear Solo and Reset All Alignment");
    apart(s.list, s.adjustBox, "the list and the Adjust box");
    apart(s.adjustBox, s.lineField, "the Adjust box and the line under it");
    apart(s.nameField, s.polarityMenu, "Name and Polarity");
    apart(s.trimField, s.delayField, "Trim and Delay");
    apart(s.delayField, s.delayUnitMenu, "Delay and its unit");
    for (NSView* v in @[
             s.neverButton, s.clearSoloButton, s.resetAllButton, s.resetButton, s.nameField,
             s.polarityMenu, s.trimField, s.delayField, s.delayUnitMenu
         ]) {
        NSView* inside = [v isDescendantOf:s.adjustBox] ? s.adjustBox : s;
        require(NSWidth(v.frame) >= v.fittingSize.width - 1 &&
                    NSContainsRect(NSInsetRect(placed(inside), -1, -1), placed(v)),
                "outputs: a control is cut: " + text(NSStringFromClass([v class])) + " " +
                    text(v.accessibilityLabel) + " at " + text(NSStringFromRect(placed(v))) +
                    ", needs " + text(NSStringFromSize(v.fittingSize)) + ", in " +
                    text(NSStringFromRect(placed(inside))));
    }

    // Selecting: the button, or anywhere on the row.
    [s.rows[4].selectButton performClick:nil];
    require(on(s.rows[4].selectButton) && !on(s.rows[0].selectButton) &&
                text(s.adjustField.stringValue) == "Adjust Out 5",
            "outputs: selecting: " + text(s.adjustField.stringValue));
    {
        CONVOLVER_OUTPUT_ROW* row = s.rows[1];
        NSView* words = row.detailsField;
        const NSPoint at =
            [row.superview convertPoint:NSMakePoint(NSMidX(words.frame), NSMidY(words.frame))
                               fromView:row];
        require([row hitTest:at] == row, "outputs: a click on a row's words reaches the words");
        [row mouseDown:[NSEvent mouseEventWithType:NSEventTypeLeftMouseDown
                                          location:[row convertPoint:words.frame.origin toView:nil]
                                     modifierFlags:0
                                         timestamp:0
                                      windowNumber:host.windowNumber
                                           context:nil
                                       eventNumber:0
                                        clickCount:1
                                          pressure:1]];
        require(on(row.selectButton) && !on(s.rows[4].selectButton),
                "outputs: a click on a row's words");
    }

    // Mute and Solo.
    const NSRect muted_at = placed(s.rows[4].muteButton);
    [s.rows[4].muteButton performClick:nil];
    require(on(s.rows[4].muteButton) && held().settings && (*held().settings)[4].muted &&
                contains(details(4), "muted") &&
                text([shown.workspaceBar labelForSegment:1]) == "\u2022 Outputs" &&
                text([shown.workspaceBar toolTipForSegment:1]) == "Out 5 is muted.",
            "outputs: Mute: " + details(4));
    [s.rows[5].soloButton performClick:nil];
    require(held().soloed == std::vector<std::size_t>{5} && s.clearSoloButton.enabled &&
                contains(line(), "Out 6 is soloed") && shown.problemsArea.hidden &&
                NSEqualRects(placed(s.rows[4].muteButton), muted_at) &&
                contains(details(0), "another is soloed"),
            "outputs: Solo: " + line());
    keep("-outputs");
    // Every other view says so in the problems area, with its button.
    [shown showWorkspace:3];
    require(!shown.problemsArea.hidden &&
                contains(text(shown.problemHeadlineField.stringValue), "Out 6 is soloed") &&
                text(shown.problemFixButton.title) == "Clear Solo",
            "outputs: a solo from Details: " + text(shown.problemHeadlineField.stringValue));
    keep("-solo");
    [shown.problemFixButton performClick:nil];
    require(held().soloed.empty() && shown.problemsArea.hidden,
            "outputs: Clear Solo in the problems area");
    [shown showWorkspace:1];
    [s.rows[5].soloButton performClick:nil];
    [s.clearSoloButton performClick:nil];
    require(held().soloed.empty() && !s.clearSoloButton.enabled, "outputs: Clear Solo");

    // The speaker chosen in Response's legend is the row selected here, and
    // in view.
    require(!in_view(5), "outputs: six rows without scrolling: " + places());
    [shown showWorkspace:0];
    [shown.responseWorkspace chooseOutput:5];
    [shown showWorkspace:1];
    require(text(s.adjustField.stringValue) == "Adjust Out 6" && on(s.rows[5].selectButton) &&
                in_view(5),
            "outputs: the legend's speaker: " + text(s.adjustField.stringValue) + ", " + places());
    [s.rows[4].selectButton performClick:nil];

    // The Adjust box, typed in as a user types: Return sets, a refusal says
    // why, and the value set stays or comes back.
    const auto start = [&](NSTextField* box, NSString* typed) {
        require([host makeFirstResponder:box] && box.currentEditor != nil,
                "outputs: a box took no focus");
        auto* editor = static_cast<NSTextView*>(box.currentEditor);
        editor.selectedRange = NSMakeRange(0, editor.string.length);
        [editor insertText:typed replacementRange:editor.selectedRange];
    };
    const auto type = [&](NSTextField* box, NSString* typed) {
        start(box, typed);
        [static_cast<NSTextView*>(box.currentEditor) insertNewline:nil];
    };
    type(s.trimField, @"-3");
    require((*held().settings)[4].trim_db == -3 && text(s.trimField.stringValue) == "\u22123.0" &&
                contains(details(4), "\u22123.0 dB"),
            "outputs: Trim: " + text(s.trimField.stringValue) + ", " + details(4));
    type(s.trimField, @"2");
    require((*held().settings)[4].trim_db == -3 && text(s.trimField.stringValue) == "\u22123.0" &&
                contains(line(), "Trim only lowers a speaker"),
            "outputs: a trim above 0: " + line());
    keep("-trim");
    // A refresh while something is being typed leaves it.
    start(s.trimField, @"-9");
    [shown refresh];
    require(text(s.trimField.currentEditor.string) == "-9",
            "outputs: a refresh replaced what was typed: " +
                text(s.trimField.currentEditor.string));
    [s dropTyping];
    [shown refresh];
    [host makeFirstResponder:nil];
    require((*held().settings)[4].trim_db == -3 && text(s.trimField.stringValue) == "\u22123.0",
            "outputs: dropped typing was set: " + text(s.trimField.stringValue));
    // A click elsewhere sets it for the speaker it was typed for.
    start(s.delayField, @"0.5");
    [s.rows[0].selectButton performClick:nil];
    require((*held().settings)[4].delay_ms == .5 && (*held().settings)[0].delay_ms == 0 &&
                text(s.delayField.stringValue) == "0",
            "outputs: a delay left for another row: " + text(s.delayField.stringValue));
    // Refused as the box is left, it is said until the next thing done.
    start(s.trimField, @"4");
    [s.rows[3].selectButton performClick:nil];
    require(text(s.adjustField.stringValue) == "Adjust Out 4" &&
                contains(line(), "Trim only lowers a speaker"),
            "outputs: a refusal lost with the click that caused it: " + line());
    [s.rows[4].selectButton performClick:nil];
    require(!contains(line(), "Trim only"), "outputs: a refusal stayed: " + line());
    require(text(s.delayField.stringValue) == "0.5" &&
                text(s.delayOtherField.stringValue) == "24 samples",
            "outputs: Delay: " + text(s.delayField.stringValue));
    const auto choose = [](NSPopUpButton* menu, NSInteger item) {
        [menu selectItemAtIndex:item];
        [menu sendAction:menu.action to:menu.target];
    };
    choose(s.delayUnitMenu, 1);
    require(text(s.delayField.stringValue) == "24" &&
                text(s.delayOtherField.stringValue) == "0.5 ms",
            "outputs: in samples: " + text(s.delayOtherField.stringValue));
    type(s.delayField, @"48");
    require((*held().settings)[4].delay_ms == 1, "outputs: 48 samples");
    choose(s.delayUnitMenu, 0);
    choose(s.polarityMenu, 1);
    require((*held().settings)[4].inverted && contains(details(4), "inverted"),
            "outputs: Polarity: " + details(4));
    // A menu left open while another output comes to be adjusted.
    [NSNotificationCenter.defaultCenter postNotificationName:NSPopUpButtonWillPopUpNotification
                                                      object:s.polarityMenu];
    [s.rows[0].selectButton performClick:nil];
    choose(s.polarityMenu, 1);
    require(!(*held().settings)[0].inverted && s.polarityMenu.indexOfSelectedItem == 0,
            "outputs: Polarity chosen for another output");
    [s.rows[4].selectButton performClick:nil];
    type(s.nameField, @"Left treble");
    require(text(s.adjustField.stringValue) == "Adjust Left treble" &&
                text(s.rows[4].selectButton.title) == "Left treble \u00B7 Out 5" &&
                text([shown.workspaceBar labelForSegment:1]) == "\u2022 Speakers",
            "outputs: Name: " + text(s.adjustField.stringValue));
    keep("-adjusted");

    // Reset asks first, in a sheet; Cancel leaves everything.
    step("outputs_panel: Reset's question");
    const auto asked = [&] {
        require(s.question != nil, "outputs: no question");
        // One asked from the answer to another shows once that has gone.
        for (int i = 0; i < 100 && host.attachedSheet != s.question.window; ++i)
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        require(host.attachedSheet == s.question.window, "outputs: the question did not show");
    };
    const auto answer = [&](NSUInteger button) {
        asked();
        [s.question.buttons[button] performClick:nil];
        for (int i = 0; i < 100 && (s.question || host.attachedSheet); ++i)
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        require(!s.question && !host.attachedSheet, "outputs: the question stayed open");
    };
    [s.resetButton performClick:nil];
    answer(1);
    require((*held().settings)[4].inverted, "outputs: Cancel reset it");
    // What the question named changed before the answer: asked again.
    [s.resetAllButton performClick:nil];
    asked();
    NSAlert* first = s.question;
    convolver::OutputEdit mute;
    mute.kind = convolver::OutputEdit::Kind::mute;
    mute.output = 3;
    mute.on = true;
    require(c.edit_outputs(mute).empty(), "outputs: a mute under a question");
    [first.buttons[0] performClick:nil];
    for (int i = 0; i < 100 && (!s.question || s.question == first); ++i)
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    require(s.question != first, "outputs: the changed question was not asked again");
    answer(1);
    require((*held().settings)[3].muted && (*held().settings)[4].inverted,
            "outputs: a reset lifted a mute it had not named");
    [s.resetButton performClick:nil];
    answer(0);
    require(!(*held().settings)[4].inverted && !(*held().settings)[4].muted &&
                (*held().settings)[4].name == "Left treble" && !s.resetButton.enabled,
            "outputs: Reset Alignment");
    // The box: ticking it is one click, unticking it asks.
    step("outputs_panel: the box's question");
    [s.neverButton performClick:nil];
    require(on(s.neverButton) && held().never_unfiltered == true, "outputs: the box");
    [s.neverButton performClick:nil];
    require(on(s.neverButton), "outputs: the box unticked before the answer");
    answer(1);
    require(on(s.neverButton) && held().never_unfiltered == true,
            "outputs: Cancel unticked the box");
    [s.neverButton performClick:nil];
    answer(0);
    require(!on(s.neverButton) && held().never_unfiltered == false, "outputs: the box unticked");
    // Refused (here the processor is out of reach), it must not stay ticked.
    session.p.disconnect(&c);
    c.disconnect(&session.p);
    [s.neverButton performClick:nil];
    [shown refresh];
    require(!on(s.neverButton) && !line().empty(), "outputs: a refused box stayed ticked");
    require(session.p.connect(&c) == kResultOk && c.connect(&session.p) == kResultOk,
            "outputs: connecting again");
    [shown refresh];
    // While Bypass is on, the description's line says the alignment stays.
    [s.rows[2].muteButton performClick:nil];
    c.setParamNormalized(bypass_id, 1.0);
    [shown refresh];
    require(contains(text(shown.watchNoteField.stringValue), "still applies while bypassed"),
            "outputs: under Bypass: " + text(shown.watchNoteField.stringValue));
    c.setParamNormalized(bypass_id, 0.0);
    [shown refresh];

    // Closing the window under a question answers it with Cancel.
    step("outputs_panel: closed under a question");
    [s.resetAllButton performClick:nil];
    require(s.question != nil, "outputs: Reset All Alignment did not ask");
    require(view->removed() == kResultOk, "outputs: remove");
    view->release();
    for (int i = 0; i < 100 && host.attachedSheet; ++i)
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    require(!s.question && !host.attachedSheet && (*held().settings)[2].muted,
            "outputs: the window closed under a question");

    step("outputs_panel: closed by the host");
    // A host told that the project changed may close the window at once: the
    // panel lives until the edit that told it is done.
    view = c.createView(ViewType::kEditor);
    require(view && view->getSize(&size) == kResultTrue &&
                view->attached((__bridge void*)host.contentView, kPlatformTypeNSView) == kResultOk,
            "outputs: attach again");
    __weak CONVOLVER_OUTPUTS_WORKSPACE* again = nil;
    NSButton* mute_again = nil;
    @autoreleasepool {
        CONVOLVER_DIAGNOSTIC_VIEW* next = find_view(host.contentView);
        [next showWorkspace:1];
        [next refresh];
        again = next.speakersWorkspace;
        mute_again = next.speakersWorkspace.rows[1].muteButton;
    }
    bool alive = false;
    session.handler.on_dirty = [&] {
        @autoreleasepool {
            require(view->removed() == kResultOk, "outputs: remove in an edit");
            view->release();
        }
        alive = again != nil;
    };
    [mute_again performClick:nil];
    require(!session.handler.on_dirty && alive && (*held().settings)[1].muted,
            "outputs: the panel went under its own Mute");
    [host close];
    session.close();
}

// EDGE-2: Speakers in a column of its own beside Response, where the user asks
// for it and both fit: from the box at the bar's end, through widths across
// the one where they fit, with the selection, the focus and the scroll
// positions kept. EDGE-20: the input's peak.
void speakers_beside(const std::filesystem::path& picture) {
    std::error_code ignored;
    std::filesystem::remove(convolver::view::response_preferences_path(), ignored);
    SurroundCrossover session;
    NSWindow* host = nil;
    IPlugView* view = nullptr;
    CONVOLVER_DIAGNOSTIC_VIEW* shown = nil;
    CONVOLVER_RESPONSE_WORKSPACE* r = nil;
    CONVOLVER_OUTPUTS_WORKSPACE* s = nil;
    const auto open = [&] {
        view = session.c.createView(ViewType::kEditor);
        require(view && view->setFrame(&session.frame) == kResultTrue, "beside: view");
        host = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 1240, 800)
                                           styleMask:NSWindowStyleMaskTitled
                                             backing:NSBackingStoreBuffered
                                               defer:NO];
        host.releasedWhenClosed = NO;
        require(view->attached((__bridge void*)host.contentView, kPlatformTypeNSView) == kResultOk,
                "beside: attach");
        shown = find_view(host.contentView);
        require(shown != nil, "beside: no view");
        r = shown.responseWorkspace;
        s = shown.speakersWorkspace;
        [host orderFrontRegardless];
    };
    const auto resize = [&](CGFloat wide, CGFloat high) {
        // Under the title bar, whose line macOS draws across a taller view.
        const CGFloat top = NSHeight(shown.superview.bounds);
        [shown setFrame:NSMakeRect(0, top - high, wide, high)];
        [shown layoutSubtreeIfNeeded];
    };
    const auto at = [&](NSView* v) { return [shown convertRect:v.bounds fromView:v]; };
    const auto both = [&] { return !r.hidden && !s.hidden; };
    const auto on = [](NSButton* button) { return button.state == NSControlStateValueOn; };
    const auto labels = [&] {
        std::string all;
        for (NSInteger i = 0; i < shown.workspaceBar.segmentCount; ++i)
            all += text([shown.workspaceBar labelForSegment:i]) +
                   (shown.workspaceBar.selectedSegment == i ? "* " : " ");
        return all;
    };
    const auto keep = [&](const char* part) {
        if (picture.empty())
            return;
        auto file = picture;
        file.replace_filename(picture.stem().string() + part + picture.extension().string());
        keep_picture(shown, file);
    };
    const auto analysed = [&] {
        for (int i = 0; i < 400 && !(r.content.message.empty() && r.legendButtons.count >= 3);
             ++i) {
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.025, false);
            [shown refresh];
        }
        require(r.content.message.empty() && r.legendButtons.count >= 3,
                "beside: no curves: " + r.content.message);
    };

    // Not offered where both do not fit.
    open();
    [shown showWorkspace:0];
    resize(560, 760);
    analysed();
    require(shown.besideButton.hidden && labels() == "Response* Outputs Reverb Details ",
            "beside: offered at 560 points: " + labels());
    resize(1200, 760);
    require(!shown.besideButton.hidden && !on(shown.besideButton) && !r.hidden && s.hidden,
            "beside: not offered at 1,200 points");
    const NSRect box = at(shown.besideButton), alone = at(r.plot);
    require(text(shown.besideButton.title) == "Outputs beside Response" &&
                NSMinX(box) > NSMaxX(at(shown.workspaceBar)) && NSMaxX(box) <= 1200,
            "beside: the box: " + text(shown.besideButton.title) + " at " +
                text(NSStringFromRect(box)));

    // Ticked: both, each in its own column; the bar without Speakers; the box
    // where it was.
    [shown.besideButton performClick:nil];
    require(on(shown.besideButton) && both() && labels() == "Response* Reverb Details " &&
                NSEqualRects(at(shown.besideButton), box),
            "beside: ticked: " + labels() + text(NSStringFromRect(at(shown.besideButton))));
    play(session.p, .25f, 3, 6);
    [shown refresh];
    require(text(s.inputField.stringValue) == "Input peak \u221212.0 dBFS on In 1",
            "beside: the input's peak: " + text(s.inputField.stringValue));
    // Speakers right of Response, its controls whole, inside it and apart.
    const auto columns = [&](const std::string& where) {
        [shown layoutSubtreeIfNeeded];
        const NSRect left = at(r), right = at(s), room = at(s.enclosingScrollView.contentView);
        require(both() && NSWidth(left) >= 519 &&
                    std::abs(NSMaxX(left) + convolver::view::layout::column_gap - NSMinX(right)) <=
                        1 &&
                    NSMaxX(at(r.plot)) <= NSMaxX(left) + 1 && NSMaxX(right) <= NSMaxX(room) + 1,
                "beside: the columns " + where + ": " + text(NSStringFromRect(left)) + " and " +
                    text(NSStringFromRect(right)) + " in " + text(NSStringFromRect(room)));
        NSArray<NSView*>* parts = @[
            s.summaryField, s.clearPeaksButton, s.inputField, s.neverButton, s.clearSoloButton,
            s.resetAllButton, s.list, s.adjustField, s.resetButton, s.nameField, s.polarityMenu,
            s.trimField, s.delayField, s.delayUnitMenu, s.delayOtherField, s.lineField
        ];
        for (NSUInteger i = 0; i < parts.count; ++i) {
            // As Auto Layout places it: a label's frame is 2 points wider each side.
            const NSRect a = [shown convertRect:[parts[i] alignmentRectForFrame:parts[i].frame]
                                       fromView:parts[i].superview];
            const std::string what = std::to_string(i) + " (" + text(parts[i].className) + ") at " +
                                     text(NSStringFromRect(a)) + " " + where;
            require(NSMinX(a) >= NSMinX(right) - 1 && NSMaxX(a) <= NSMaxX(right) + 1 &&
                        NSWidth(a) > 0,
                    "beside: outside its column: part " + what);
            require(![parts[i] isKindOfClass:[NSButton class]] ||
                        NSWidth(parts[i].frame) >= parts[i].fittingSize.width - 1,
                    "beside: cut: part " + what);
            for (NSUInteger k = 0; k < i; ++k)
                require(!NSIntersectsRect(NSInsetRect(a, 1, 1), NSInsetRect(at(parts[k]), 1, 1)),
                        "beside: part " + std::to_string(k) + " overlaps part " + what);
        }
    };
    columns("at 1,200 points");
    keep("-beside");

    // What Response opens or closes, and another view, move nothing in Speakers.
    const NSRect adjust = at(s.adjustField), list = at(s.list);
    const auto choose = [](NSPopUpButton* menu, NSInteger item) {
        [menu selectItemAtIndex:item];
        [menu sendAction:menu.action to:menu.target];
    };
    [r.moreButton performClick:nil];
    choose(r.viewMenu, 0);
    [shown refresh];
    [shown layoutSubtreeIfNeeded];
    require(NSEqualRects(at(s.adjustField), adjust) && NSEqualRects(at(s.list), list),
            "beside: Response moved Speakers: the list from " + text(NSStringFromRect(list)) +
                " to " + text(NSStringFromRect(at(s.list))));
    choose(r.viewMenu, 1);
    [r.moreButton performClick:nil];

    // The two show one selection.
    [s.rows[4].selectButton performClick:nil];
    require(text(s.adjustField.stringValue) == "Adjust Out 5" && r.content.output == 4,
            "beside: a row chosen: " + std::to_string(r.content.output));
    // A filter whose In 1 does not reach that row: it stays the one in both.
    const auto after_filter = [&](std::size_t input) {
        for (int i = 0; i < 400 && !(r.content.message.empty() && r.content.input == input); ++i) {
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.025, false);
            [shown refresh];
        }
        require(r.content.message.empty() && r.content.input == input && r.content.output == 4 &&
                    text(s.adjustField.stringValue) == "Adjust Out 5",
                "beside: a new filter: In " + std::to_string(r.content.input + 1) + ", Out " +
                    std::to_string(r.content.output + 1) + ", " + text(s.adjustField.stringValue));
    };
    session.restore({0, 0, 1, 1, 1, 1});
    after_filter(1);
    choose(r.inputMenu, 0); // Out 1, the first it reaches, in both.
    require(r.content.output == 0 && text(s.adjustField.stringValue) == "Adjust Out 1",
            "beside: an Input chosen: " + text(s.adjustField.stringValue));
    [s.rows[4].selectButton performClick:nil];
    // An Input chosen while too narrow for both stays as the window widens.
    resize(700, 760);
    choose(r.inputMenu, 0);
    resize(1200, 760);
    [shown refresh];
    require(both() && r.content.input == 0 && r.content.output == 0 &&
                text(s.adjustField.stringValue) == "Adjust Out 1",
            "beside: an Input chosen while narrow: In " + std::to_string(r.content.input + 1) +
                ", " + text(s.adjustField.stringValue));
    [s.rows[4].selectButton performClick:nil];
    session.restore({0, 1, 0, 1, 0, 1});
    after_filter(0);
    [r.legendButtons[1] performClick:nil];
    require(text(s.adjustField.stringValue) == "Adjust Out 3" && on(s.rows[2].selectButton),
            "beside: a curve chosen: " + text(s.adjustField.stringValue));

    // Across the width where both fit and back, with the focus in Speakers:
    // the workspace chosen stays, the focus waits on the bar, and what the
    // column had comes back with it.
    const auto focused = [&](NSView* v) {
        NSResponder* first = host.firstResponder;
        if ([first isKindOfClass:[NSText class]] && static_cast<NSText*>(first).isFieldEditor)
            return static_cast<id>(static_cast<NSText*>(first).delegate) == v;
        return first == v;
    };
    require([host makeFirstResponder:s.trimField], "beside: Trim took no focus");
    resize(700, 760);
    require(!r.hidden && s.hidden && shown.besideButton.hidden &&
                labels() == "Response* Outputs Reverb Details " && !focused(s.trimField),
            "beside: too narrow for both: " + labels());
    require(focused(shown.workspaceBar), "beside: the focus did not wait on the bar");
    resize(1200, 760);
    require(both() && labels() == "Response* Reverb Details " && focused(s.trimField) &&
                NSEqualRects(at(shown.besideButton), box) &&
                text(s.adjustField.stringValue) == "Adjust Out 3",
            "beside: wide again: " + labels());
    columns("wide again");
    // With the focus elsewhere it stays there.
    require([host makeFirstResponder:shown.settingValues[0]], "beside: Gain took no focus");
    resize(700, 760);
    resize(1200, 760);
    require(focused(shown.settingValues[0]), "beside: resizing took the focus");
    // The place each is scrolled to.
    resize(1200, 560);
    NSClipView* clip = s.enclosingScrollView.contentView;
    const auto scroll_to = [&](CGFloat y) {
        [clip scrollToPoint:NSMakePoint(0, y)];
        [s.enclosingScrollView reflectScrolledClipView:clip];
    };
    require(NSHeight(clip.documentView.frame) > NSHeight(clip.bounds) + 20,
            "beside: nothing to scroll at 560 points high");
    scroll_to(20);
    resize(700, 560);
    scroll_to(0);
    resize(1200, 560);
    require(NSMinY(clip.bounds) == 20,
            "beside: scrolled to " + std::to_string(NSMinY(clip.bounds)) + ", not 20");
    require(NSMaxY([clip.documentView convertRect:s.bounds
                                         fromView:s]) <= NSHeight(clip.documentView.frame) + 1,
            "beside: the end out of reach");
    resize(1200, 760);

    // Reverb and Details have the workspace to themselves, and the bar stays as
    // it was; the sign Speakers' segment carries is on Response's meanwhile.
    shown.workspaceBar.selectedSegment = 1;
    [shown.workspaceBar sendAction:shown.workspaceBar.action to:shown.workspaceBar.target];
    require(r.hidden && s.hidden && !shown.reverbWorkspace.hidden &&
                NSEqualRects(at(shown.besideButton), box) &&
                labels() == "Response Reverb* Details ",
            "beside: Reverb: " + labels());
    [shown showWorkspace:3];
    require(r.hidden && s.hidden && NSEqualRects(at(shown.besideButton), box) &&
                labels() == "Response Reverb Details* ",
            "beside: Details: " + labels());
    play(session.p, 4.f, 3, 6);
    [shown refresh];
    require(labels() == "\u26a0\ufe0e Response Reverb Details* " &&
                [[shown.workspaceBar toolTipForSegment:0] containsString:@"over full scale"],
            "beside: the sign: " + labels());
    shown.workspaceBar.selectedSegment = 0;
    [shown.workspaceBar sendAction:shown.workspaceBar.action to:shown.workspaceBar.target];
    require(
        both() &&
            [s.inputField.stringValue hasPrefix:@"\u26a0\ufe0e Input peak +12.0 dBFS on In 1"] &&
            [s.lineField.stringValue containsString:@"The input is over full scale too."],
        "beside: the input over: " + text(s.inputField.stringValue) + "; " +
            text(s.lineField.stringValue));
    keep("-beside-over");
    [s.clearPeaksButton performClick:nil];

    // The width where both just fit.
    CGFloat without = 900, with = 1200;
    while (with - without > 1) {
        const CGFloat middle = std::round((with + without) / 2);
        resize(middle, 760);
        (both() ? with : without) = middle;
    }
    require(without > 900 && with < 1150,
            "beside: both fit from " + std::to_string(with) + " points");
    resize(with, 760);
    std::cout << "Speakers fits beside Response from " << with << " points\n";
    columns("just fitting");
    keep("-beside-least");
    resize(1200, 760);

    // Speakers chosen before the box is ticked comes back in a narrow window.
    [shown.besideButton performClick:nil];
    require(!on(shown.besideButton) && !r.hidden && s.hidden &&
                std::abs(NSMaxX(at(r.plot)) - NSMaxX(alone)) <= 1 &&
                labels() == "Response* Outputs Reverb Details ",
            "beside: cleared: " + labels());
    // A plot this wide marks the other speakers too, and says their settings.
    convolver::OutputEdit trim;
    trim.kind = convolver::OutputEdit::Kind::trim;
    trim.output = 0;
    trim.value = -3;
    require(session.c.edit_outputs(trim).empty(), "beside: Trim");
    [shown refresh];
    {
        std::string marks;
        const auto content = r.content;
        for (const auto& m : content.panels.at(0).wide_marks)
            marks += m.text + "; ";
        require(marks == "Out 1: trim \u22123.0 dB; ", "beside: on the wide plot: " + marks);
    }
    keep("-wide");
    [shown showWorkspace:1];
    [shown.besideButton performClick:nil];
    require(both() && labels() == "Response* Reverb Details ", "beside: ticked from Speakers");
    resize(700, 760);
    require(r.hidden && !s.hidden && labels() == "Response Outputs* Reverb Details ",
            "beside: Speakers, chosen, in a narrow window: " + labels());

    // The next window opens so.
    const auto close = [&] {
        require(view->removed() == kResultOk, "beside: remove");
        view->release();
        [host close];
    };
    close();
    open();
    resize(1200, 760);
    require(on(shown.besideButton) && both(), "beside: not remembered");
    [shown.besideButton performClick:nil];
    require(
        !convolver::view::read_response_preferences(convolver::view::response_preferences_path())
             .beside,
        "beside: clearing it is not saved");
    [shown showWorkspace:0];
    close();
    std::filesystem::remove(convolver::view::response_preferences_path(), ignored);
    session.close();
}

// EDGE-4: two filters compared in the window a host opens, from the menu that
// adds the second to the one that removes it: each is heard by pressing its
// side, what the window says is what the processor reports, a refusal says
// why, and nothing is cut or moves as they switch. With a picture named, the
// window's pictures of it stand beside.
void comparison(const std::filesystem::path& picture) {
    std::error_code ignored;
    std::filesystem::remove(convolver::view::response_preferences_path(), ignored);
    TwoFilters session(std::filesystem::path("vst3-window-comparison"));
    Controller& c = session.c;
    IPlugView* view = c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue &&
                view->setFrame(&session.frame) == kResultTrue,
            "comparison: view");
    NSWindow* host =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, size.getWidth(), size.getHeight())
                                    styleMask:NSWindowStyleMaskTitled
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    host.releasedWhenClosed = NO;
    require(view->attached((__bridge void*)host.contentView, kPlatformTypeNSView) == kResultOk,
            "comparison: attach");
    CONVOLVER_DIAGNOSTIC_VIEW* shown = find_view(host.contentView);
    require(shown != nil, "comparison: no view");
    [host orderFrontRegardless];
    play(session.p, .25f, 8, 2);
    [shown refresh];
    CONVOLVER_COMPARISON_ROW* row = shown.comparisonRow;
    const auto line = [&] { return text(shown.descriptionField.stringValue); };
    const auto status = [&](NSUInteger i) { return text(row.playingFields[i].stringValue); };
    const auto button = [&](NSUInteger i) { return text(row.playButtons[i].title); };
    const auto listed = [&](NSString* title) {
        [shown updateFilterMenu];
        return [shown.chooseButton.menu itemWithTitle:title];
    };
    const auto keep = [&](const char* part) {
        if (picture.empty())
            return;
        auto file = picture;
        file.replace_filename(picture.stem().string() + part + picture.extension().string());
        keep_picture(shown, file);
    };
    const auto settle = [&] {
        play(session.p, .25f, 40, 2);
        [shown refresh];
    };
    // EDGE-14: Match loudness goes to the host with Gain and its mode, as one
    // edit; and back, at the level heard.
    [shown showWorkspace:2];
    CONVOLVER_SETTING_ROWS* reverb = shown.settingRows;
    session.handler.edits.clear();
    [reverb.matchButton performClick:nil];
    settle();
    require(session.p.settings().match_loudness && session.p.settings().gain_db == 0 &&
                session.handler.kinds(match_loudness_id) == "bpe",
            "Reverb: Match loudness: " + session.handler.kinds(match_loudness_id));
    keep("-reverb");
    [reverb.matchButton performClick:nil];
    settle();
    require(!session.p.settings().match_loudness &&
                std::abs(session.p.settings().gain_db - c.report()->reverb.match_gain.keeps_db) <
                    1e-3,
            "Reverb: cleared at " + std::to_string(session.p.settings().gain_db) + " dB");
    c.edit_from_window(gain_id, normalized_gain(0));
    [shown showWorkspace:0];
    settle();
    const NSSize opened = shown.frame.size;
    require(row.hidden && listed(@"Compare With Another Filter…").enabled &&
                listed(@"Compare With No Filter").enabled && !listed(@"Remove A · one.wav") &&
                listed(@"Choose File…"),
            "comparison: with one filter");
    const auto described = line();

    // The second, as the file dialog gives it. The first plays on.
    NSURL* file = [NSURL fileURLWithPath:@(session.two.c_str())];
    require([shown finishChoosing:[shown startComparing] URL:file], "comparison: the second");
    settle();
    require(!row.hidden && session.plays() == "A" &&
                text(row.questionField.stringValue) == "Which do you prefer?" &&
                status(0) == "✓ Playing A · one.wav" && row.playButtons[0].hidden &&
                button(1) == "Play B · two.wav" && !row.playButtons[1].hidden &&
                row.playButtons[1].enabled && row.playingFields[1].hiddenOrHasHiddenAncestor,
            "comparison: two filters: " + status(0) + ", " + button(1));
    require(line().starts_with("Click A or B to hear it.") && !listed(@"Choose File…") &&
                listed(@"Replace This Filter…"),
            "comparison: what to do: " + line());
    require(row.levelsButton.state == NSControlStateValueOn && row.timingButton.hidden &&
                text(row.detailFields[1].stringValue).starts_with("matched \u2212"),
            "comparison: matched: " + text(row.detailFields[1].stringValue));
    keep("-comparison");

    // Everything has its room, and keeps its place as the filters switch.
    const auto placed = [&](NSView* v) { return [shown convertRect:v.bounds fromView:v]; };
    const auto room = [&] {
        [shown layoutSubtreeIfNeeded];
        NSMutableArray<NSView*>* views = [NSMutableArray
            arrayWithArray:@[ row.questionField, row.levelsButton, shown.descriptionField ]];
        for (NSUInteger i = 0; i < 2; ++i) {
            [views addObject:row.playButtons[i].hidden ? row.playingFields[i] : row.playButtons[i]];
            [views addObject:row.detailFields[i]];
        }
        [views addObject:shown.workspaceBar];
        for (NSView* v in views) {
            require(NSContainsRect(NSInsetRect(shown.bounds, 17, 0), placed(v)) &&
                        NSHeight(v.frame) >= v.fittingSize.height - 1,
                    "comparison: cut: " + text(NSStringFromClass([v class])) + " at " +
                        text(NSStringFromRect(placed(v))));
            for (NSView* other in views)
                require(v == other || !NSIntersectsRect(NSInsetRect(placed(v), 1, 1),
                                                        NSInsetRect(placed(other), 1, 1)),
                        "comparison: overlap: " + text(NSStringFromRect(placed(v))) + " and " +
                            text(NSStringFromRect(placed(other))));
        }
    };
    room();
    const NSRect side = placed(row.playButtons[1]), bar = placed(shown.workspaceBar);

    // Pressing a side plays it. The focus stays on the pair, so pressing
    // again goes back.
    require([host makeFirstResponder:row.playButtons[1]], "comparison: the button took no focus");
    [row.playButtons[1] performClick:nil];
    settle();
    require(session.plays() == "B" && status(1) == "✓ Playing B · two.wav" &&
                button(0) == "Play A · one.wav" && host.firstResponder == row.playButtons[0],
            "comparison: B: " + status(1) + ", " + button(0));
    require(text(shown.filterNameField.stringValue) == "two.wav" && line() != "" &&
                !line().starts_with("Click"),
            "comparison: the name and the line once pressed: " + line());
    room();
    require(NSEqualRects(placed(shown.workspaceBar), bar) &&
                std::abs(NSMinX(placed(row.playButtons[0])) + NSWidth(side) + 12 - NSMinX(side)) <
                    2,
            "comparison: moved as it switched");
    keep("-comparison-b");
    // By the key, as a host offers it (VST3-47).
    NSEvent* space = [NSEvent keyEventWithType:NSEventTypeKeyDown
                                      location:NSZeroPoint
                                 modifierFlags:0
                                     timestamp:0
                                  windowNumber:host.windowNumber
                                       context:nil
                                    characters:@" "
                   charactersIgnoringModifiers:@" "
                                     isARepeat:NO
                                       keyCode:49];
    require([shown takeHostKey:space], "comparison: Space on a side");
    settle();
    require(session.plays() == "A", "comparison: Space played " + session.plays());

    // Match levels, off and on.
    [row.levelsButton performClick:nil];
    require(!session.held().match_levels && row.levelsButton.state == NSControlStateValueOff &&
                text(row.detailFields[1].stringValue).starts_with("plays at"),
            "comparison: not matched: " + text(row.detailFields[1].stringValue));
    [row.levelsButton performClick:nil];
    require(session.held().match_levels && row.levelsButton.state == NSControlStateValueOn,
            "comparison: matched again");

    // A name, in a sheet: Cancel leaves it, Return sets it.
    const auto answer = [&](NSUInteger which) {
        NSAlert* asked = shown.comparisonQuestion;
        require(asked != nil, "comparison: no question");
        for (int i = 0; i < 100 && host.attachedSheet != asked.window; ++i)
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        require(host.attachedSheet == asked.window, "comparison: the question did not show");
        [asked.buttons[which] performClick:nil];
        for (int i = 0; i < 100 && (shown.comparisonQuestion || host.attachedSheet); ++i)
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        require(!shown.comparisonQuestion && !host.attachedSheet,
                "comparison: the question stayed open");
    };
    step("comparison: a name");
    for (const NSUInteger which : {1u, 0u}) {
        require([shown chooseComparison:@"Rename A…"] &&
                    text(shown.slotNameField.stringValue) == "one.wav",
                "comparison: Rename");
        shown.slotNameField.stringValue = @" Night ";
        answer(which);
        require(status(0) == (which == 1 ? "✓ Playing A · one.wav" : "✓ Playing A · Night"),
                "comparison: named: " + status(0));
    }
    // The uncorrected reference changes the question.
    require([shown chooseComparison:@"Mark A as Uncorrected Reference"] &&
                text(row.questionField.stringValue) == "Which correction do you prefer?" &&
                listed(@"Mark A as Uncorrected Reference").state == NSControlStateValueOn,
            "comparison: the reference: " + text(row.questionField.stringValue));

    // One that cannot be read is refused: both filters stay.
    const auto broken = std::filesystem::path("vst3-window-comparison") / "broken.wav";
    std::ofstream(broken) << "no sound";
    require(![shown finishChoosing:[shown startComparing]
                               URL:[NSURL fileURLWithPath:@(broken.c_str())]] &&
                !shown.problemsArea.hidden && session.plays() == "A" &&
                session.held().sides[1].title == "two.wav",
            "comparison: a broken file");
    // So does a change the processor cannot take.
    session.p.disconnect(&c);
    c.disconnect(&session.p);
    [row.playButtons[1] performClick:nil];
    require(status(0) == "✓ Playing A · Night" && line().find("connection") != std::string::npos,
            "comparison: refused: " + line());
    [row.levelsButton performClick:nil];
    require(row.levelsButton.state == NSControlStateValueOn,
            "comparison: a refused box stayed as clicked");
    require(session.p.connect(&c) == kResultOk && c.connect(&session.p) == kResultOk,
            "comparison: connecting again");
    [shown refresh];

    // Removing A leaves B as loud as it was, which Gain then says; Put Back
    // undoes both.
    [row.playButtons[1] performClick:nil];
    settle();
    require([shown chooseComparison:@"Remove A · Night"], "comparison: Remove");
    require(row.hidden && !session.held().active && NSEqualSizes(shown.frame.size, opened) &&
                text(shown.filterNameField.stringValue) == "two.wav" &&
                text(shown.settingValues[1].stringValue).find("the level you compared at") !=
                    std::string::npos,
            "comparison: removed: " + text(shown.settingValues[1].stringValue));
    keep("-comparison-kept");
    require([shown chooseComparison:@"Put Back Night"] && !row.hidden && session.plays() == "B" &&
                button(0) == "Play A · Night" &&
                text(shown.settingValues[1].stringValue).find("compared") == std::string::npos,
            "comparison: Put Back: " + button(0));
    // No filter takes the other side's place.
    require([shown chooseComparison:@"Compare With No Filter"] &&
                button(0).find("No filter") != std::string::npos,
            "comparison: No filter: " + button(0));
    settle();
    [row.playButtons[0] performClick:nil];
    settle();
    require(session.plays() == "A" && !listed(@"Rename A…"), "comparison: No filter plays");

    // Closing the window under the box for a name answers it with Cancel.
    [row.playButtons[1] performClick:nil];
    settle();
    step("comparison: closed under a question");
    require([shown chooseComparison:@"Rename B…"], "comparison: Rename B");
    require(view->removed() == kResultOk, "comparison: remove");
    view->release();
    for (int i = 0; i < 100 && host.attachedSheet; ++i)
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    require(!shown.comparisonQuestion && !host.attachedSheet &&
                session.held().sides[1].title == "two.wav",
            "comparison: the window closed under a question");
    // One opened with two filters says nothing of how to compare. The host may
    // close it as it is told of a switch.
    view = c.createView(ViewType::kEditor);
    require(view && view->getSize(&size) == kResultTrue &&
                view->attached((__bridge void*)host.contentView, kPlatformTypeNSView) == kResultOk,
            "comparison: attach again");
    NSButton* again = nil;
    @autoreleasepool {
        CONVOLVER_DIAGNOSTIC_VIEW* next = find_view(host.contentView);
        [next refresh];
        require(!next.comparisonRow.hidden &&
                    ![next.descriptionField.stringValue hasPrefix:@"Click"],
                "comparison: opened with two");
        again = next.comparisonRow.playButtons[0];
    }
    session.handler.on_dirty = [&] {
        @autoreleasepool {
            require(view->removed() == kResultOk, "comparison: remove in an edit");
            view->release();
        }
    };
    [again performClick:nil];
    require(!session.handler.on_dirty && session.plays() == "A",
            "comparison: closed under its own switch");

    // Clear Matching asks where the filter gets louder. Closing the window
    // under that question clears nothing.
    step("comparison: Clear Matching");
    session.below_gain();
    view = c.createView(ViewType::kEditor);
    require(view &&
                view->attached((__bridge void*)host.contentView, kPlatformTypeNSView) == kResultOk,
            "comparison: attach for a question");
    CONVOLVER_DIAGNOSTIC_VIEW* asks = find_view(host.contentView);
    [asks refresh];
    require([asks chooseComparison:@"Clear Matching"] && asks.comparisonQuestion,
            "comparison: Clear Matching did not ask");
    require(view->removed() == kResultOk, "comparison: remove under Clear Matching");
    view->release();
    for (int i = 0; i < 100 && host.attachedSheet; ++i)
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    require(!asks.comparisonQuestion && !host.attachedSheet && session.held().own_offset_db == -12.,
            "comparison: the window closed under Clear Matching");
    [host close];
    session.close();
}

// EDGE-4: a file saved again while the window is open. Auto-Reload plays the
// new version and keeps the one before: each is heard by pressing its side and
// kept by the button under it, and the version set aside can be compared again.
void file_versions(const std::filesystem::path& picture) {
    std::error_code ignored;
    std::filesystem::remove(convolver::view::response_preferences_path(), ignored);
    TwoFilters session(std::filesystem::path("vst3-window-versions"));
    Controller& c = session.c;
    IPlugView* view = c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue &&
                view->setFrame(&session.frame) == kResultTrue,
            "versions: view");
    NSWindow* host =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, size.getWidth(), size.getHeight())
                                    styleMask:NSWindowStyleMaskTitled
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    host.releasedWhenClosed = NO;
    require(view->attached((__bridge void*)host.contentView, kPlatformTypeNSView) == kResultOk,
            "versions: attach");
    CONVOLVER_DIAGNOSTIC_VIEW* shown = find_view(host.contentView);
    require(shown != nil, "versions: no view");
    [host orderFrontRegardless];
    CONVOLVER_COMPARISON_ROW* row = shown.comparisonRow;
    const auto line = [&] { return text(shown.descriptionField.stringValue); };
    const auto status = [&](NSUInteger i) { return text(row.playingFields[i].stringValue); };
    const auto button = [&](NSUInteger i) { return text(row.playButtons[i].title); };
    const auto listed = [&](NSString* title) {
        [shown updateFilterMenu];
        return [shown.chooseButton.menu itemWithTitle:title];
    };
    const auto says = [&](const std::string& what) {
        return "versions: " + what + ": " + status(0) + " | " + button(0) + " | " + status(1) +
               " | " + button(1) + " | " + line();
    };
    const auto keep = [&](const char* part) {
        if (picture.empty())
            return;
        auto file = picture;
        file.replace_filename(picture.stem().string() + part + picture.extension().string());
        keep_picture(shown, file);
    };
    const auto settle = [&] {
        play(session.p, .25f, 40, 2);
        [shown refresh];
    };
    // Saved, and read once it has stayed the same for one check.
    const auto save = [&](int held, int minutes) {
        const auto before = session.c.report()->filter_watched;
        session.save_again(held, minutes);
        // The window's own timer can be the one that finds it.
        for (int i = 0; i < 2000 && session.c.report()->filter_watched == before; ++i) {
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.002, false);
            [shown checkForChanges];
        }
        require(session.c.report()->filter_watched != before, says("not read again"));
        settle();
    };
    // An earlier step can have left another workspace chosen.
    [shown showWorkspace:0];
    settle();
    save(4, 1);
    require(session.held().versions && status(1).starts_with("✓ Playing Now (") &&
                row.playButtons[1].hidden && button(0).starts_with("Play Before (") &&
                !row.playButtons[0].hidden && row.playButtons[0].enabled,
            says("saved"));
    require(text(row.keepButtons[0].title) == "Keep Before" &&
                text(row.keepButtons[1].title) == "Keep Now" &&
                !row.keepButtons[0].hiddenOrHasHiddenAncestor &&
                !row.keepButtons[1].hiddenOrHasHiddenAncestor && row.keepButtons[0].toolTip.length,
            says("the buttons that keep one"));
    require(line().starts_with("Changed at ") && line().ends_with("Each save replaces Now."),
            says("why there are two"));
    require(row.levelsButton.state == NSControlStateValueOn &&
                text(row.detailFields[1].stringValue).starts_with("matched \u2212"),
            says("matched: " + text(row.detailFields[1].stringValue)));
    // Response draws both, and says how they differ in the same words
    // whichever plays.
    CONVOLVER_RESPONSE_WORKSPACE* response = shown.responseWorkspace;
    const auto headline = [&] { return text(response.headlineField.stringValue); };
    for (int i = 0; i < 400 && headline().find("than Before") == std::string::npos; ++i) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        [shown refresh];
    }
    const auto differs = headline();
    require(differs.starts_with("Front left: Now is ") &&
                differs.find(" than Before at ") != std::string::npos &&
                text(response.moreButton.accessibilityLabel) == "More about this difference",
            "versions: how they differ: " + differs + " | " + response.content.message + " | " +
                response.content.finding.headline + " | " + text(response.plot.accessibilityLabel) +
                ", workspace " + std::to_string(shown.workspaceBar.selectedSegment));
    require(response.content.panels.size() == 2 &&
                text(response.plot.accessibilityHelp).find("Dashed: Before (") != std::string::npos,
            "versions: the plot: " + text(response.plot.accessibilityHelp));
    keep("-versions");
    {
        const CGFloat height = NSHeight(response.plot.frame);
        [response chooseOption:response.differenceItem];
        [shown layoutSubtreeIfNeeded];
        require(response.content.panels.size() == 1 && NSHeight(response.plot.frame) == height &&
                    headline() == differs,
                "versions: Show Difference off");
        [response chooseOption:response.differenceItem];
        [shown layoutSubtreeIfNeeded];
        require(response.content.panels.size() == 2 && NSHeight(response.plot.frame) == height,
                "versions: Show Difference on");
    }
    // Everything has its room.
    const auto placed = [&](NSView* v) { return [shown convertRect:v.bounds fromView:v]; };
    const auto room = [&] {
        [shown layoutSubtreeIfNeeded];
        NSMutableArray<NSView*>* views = [NSMutableArray
            arrayWithArray:@[ row.questionField, row.levelsButton, shown.descriptionField ]];
        for (NSUInteger i = 0; i < 2; ++i) {
            [views addObject:row.playButtons[i].hidden ? row.playingFields[i] : row.playButtons[i]];
            [views addObject:row.detailFields[i]];
            [views addObject:row.keepButtons[i]];
        }
        [views addObject:shown.workspaceBar];
        for (NSView* v in views) {
            require(NSContainsRect(NSInsetRect(shown.bounds, 17, 0), placed(v)) &&
                        NSHeight(v.frame) >= v.fittingSize.height - 1,
                    "versions: cut: " + text(NSStringFromClass([v class])) + " at " +
                        text(NSStringFromRect(placed(v))));
            for (NSView* other in views)
                require(v == other || !NSIntersectsRect(NSInsetRect(placed(v), 1, 1),
                                                        NSInsetRect(placed(other), 1, 1)),
                        "versions: overlap: " + text(NSStringFromRect(placed(v))) + " and " +
                            text(NSStringFromRect(placed(other))));
        }
    };
    room();
    const NSRect bar = placed(shown.workspaceBar), kept = placed(row.keepButtons[0]);

    // Before, which plays on as the file is saved again; nothing moves.
    [row.playButtons[0] performClick:nil];
    settle();
    require(status(0).starts_with("✓ Playing Before (") && button(1).starts_with("Play Now ("),
            says("Before"));
    require(headline() == differs, "versions: a switch changed the words: " + headline());
    const auto now = button(1);
    save(8, 3);
    require(!row.playingFields[0].hiddenOrHasHiddenAncestor && button(1) != now,
            says("saved as it plays"));
    room();
    require(NSEqualRects(placed(shown.workspaceBar), bar) &&
                NSEqualRects(placed(row.keepButtons[0]), kept),
            says("moved"));
    NSMenuItem* add = listed(@"Compare With Another Filter…");
    require(add && !add.enabled && [add.toolTip isEqualToString:@"Keep Before or Now first."] &&
                listed(@"Choose File…") && ![shown chooseComparison:@"Rename A…"],
            says("the menu"));
    // Without Auto-Reload it is Reload that replaces it.
    NSMenu* menu = shown.chooseButton.menu;
    [menu performActionForItemAtIndex:[menu indexOfItem:shown.watchItem]];
    require(line().ends_with("Each reload replaces Now."), says("without Auto-Reload"));
    [menu performActionForItemAtIndex:[menu indexOfItem:shown.watchItem]];

    // Kept. The focus goes where the file can be read again.
    require([host makeFirstResponder:row.keepButtons[0]], "versions: the button took no focus");
    [row.keepButtons[0] performClick:nil];
    settle();
    require(!session.held().active && row.hidden && line().starts_with("Playing Before (") &&
                line().ends_with(" is on disk: Reload compares it again.") &&
                host.firstResponder == shown.chooseButton,
            says("Keep Before"));
    keep("-versions-kept");
    // Not read again by itself, and compared again when asked.
    for (int i = 0; i < 3; ++i)
        require(![shown checkForChanges], says("the version set aside came back"));
    require([shown.reloadItem.toolTip containsString:@"was set aside"], says("what Reload does"));
    [menu performActionForItemAtIndex:[menu indexOfItem:shown.reloadItem]];
    settle();
    require(session.held().versions && !row.hidden && row.playButtons[1].hidden, says("Reload"));
    [row.keepButtons[1] performClick:nil];
    settle();
    require(!session.held().active && !session.held().newer && row.hidden &&
                line().starts_with("The version now plays on."),
            says("Keep Now"));
    require(session.held().put_back.starts_with("Before ("), says("Put Back"));
    // Two filters of the user's have no such buttons.
    require([shown finishChoosing:[shown startComparing]
                              URL:[NSURL fileURLWithPath:@(session.two.c_str())]],
            "versions: another filter");
    settle();
    require(!row.hidden && row.keepButtons[0].hiddenOrHasHiddenAncestor, says("another filter"));

    // Beside another filter, which waits, the two are of one slot.
    require(c.load_file(session.one.string()), "versions: the first again");
    settle();
    save(16, 7);
    require(session.held().versions && session.held().others.size() == 1 &&
                status(1).starts_with("✓ Playing A · Now (") &&
                button(0).starts_with("Play A · Before (") &&
                !row.keepButtons[0].hiddenOrHasHiddenAncestor &&
                row.withButtons[0].hiddenOrHasHiddenAncestor,
            says("in a bank"));
    keep("-versions-bank");
    require([host makeFirstResponder:row.keepButtons[1]], "versions: no focus");
    [row.keepButtons[1] performClick:nil];
    settle();
    require(session.held().active && !session.held().holds_versions &&
                row.keepButtons[1].hiddenOrHasHiddenAncestor &&
                status(1) == "✓ Playing A · one.wav" && button(0) == "Play B · two.wav" &&
                host.firstResponder == row.playButtons[0] &&
                line().starts_with("The version now plays on."),
            says("Keep Now in a bank"));
    require(view->removed() == kResultOk, "versions: remove");
    view->release();
    [host close];
    session.close();
}

// EDGE-4: with three filters or more, Compare with… chooses which is beside the
// one that plays, up to eight; it plays none, and moves nothing but itself.
// comparison_among_eight() in editor_win_tests.cpp is the Windows window's.
void comparison_among_eight(const std::filesystem::path& picture) {
    TwoFilters session(std::filesystem::path("vst3-window-bank"));
    session.beside("two.wav", 4);
    IPlugView* view = session.c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue, "bank: view");
    NSWindow* host =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, size.getWidth(), size.getHeight())
                                    styleMask:NSWindowStyleMaskTitled
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    host.releasedWhenClosed = NO;
    require(view->attached((__bridge void*)host.contentView, kPlatformTypeNSView) == kResultOk,
            "bank: attach");
    CONVOLVER_DIAGNOSTIC_VIEW* shown = find_view(host.contentView);
    require(shown != nil, "bank: no view");
    [host orderFrontRegardless];
    const auto settle = [&] {
        play(session.p, .25f, 40, 2);
        [shown refresh];
        [shown layoutSubtreeIfNeeded];
    };
    settle();
    CONVOLVER_COMPARISON_ROW* row = shown.comparisonRow;
    const auto line = [&] { return text(shown.descriptionField.stringValue); };
    const auto placed = [&](NSView* v) { return [shown convertRect:v.bounds fromView:v]; };
    // The titles of the two sides, the one that plays first.
    const auto shows = [&](const std::string& wanted) {
        const NSUInteger plays = row.playButtons[0].hidden ? 0 : 1;
        const auto is = text(row.playingFields[plays].stringValue) + " | " +
                        text(row.playButtons[1 - plays].title);
        require(is == wanted, "bank: \"" + is + "\", not \"" + wanted + "\"");
    };
    // What the menu under `side` lists as it opens.
    const auto choices = [&](NSUInteger side) {
        NSMenu* menu = row.withButtons[side].menu;
        [menu.delegate menuNeedsUpdate:menu];
        std::string all;
        for (NSInteger i = 1; i < menu.numberOfItems; ++i) {
            NSMenuItem* item = [menu itemAtIndex:i];
            all += (i > 1 ? "|" : "") +
                   std::string(item.state == NSControlStateValueOn ? "✓ " : "") + text(item.title);
        }
        return all;
    };
    const auto keep = [&](const char* part) {
        if (picture.empty())
            return;
        auto file = picture;
        file.replace_filename(picture.stem().string() + part + picture.extension().string());
        keep_picture(shown, file);
    };
    // Under the middle of the side that does not play, clear of its button.
    const auto under = [&](NSUInteger side) {
        NSView* with = row.withButtons[side];
        require(!with.hiddenOrHasHiddenAncestor &&
                    row.withButtons[1 - side].hiddenOrHasHiddenAncestor,
                "bank: which side has Compare with…");
        const NSRect at = placed(with), over = placed(row.playButtons[side]),
                     bar = placed(shown.workspaceBar);
        require(NSMinX(at) >= NSMinX(over) && NSMaxX(at) <= NSMaxX(over) &&
                    NSWidth(at) >= with.fittingSize.width - 1 && !NSIntersectsRect(at, over) &&
                    !NSIntersectsRect(at, bar) &&
                    !NSIntersectsRect(at, placed(shown.descriptionField)),
                "bank: where Compare with… is: " + text(NSStringFromRect(at)) + ", over " +
                    text(NSStringFromRect(over)) + ", bar " + text(NSStringFromRect(bar)));
    };
    require(row.withButtons[0].hiddenOrHasHiddenAncestor &&
                row.withButtons[1].hiddenOrHasHiddenAncestor,
            "bank: Compare with… for two filters");
    const NSSize opened = shown.frame.size;

    session.beside("three.wav", 8);
    settle();
    shows("✓ Playing A · one.wav | Play C · three.wav");
    under(1);
    require(NSEqualSizes(shown.frame.size, opened) &&
                line() == "3 filters are held. Press Compare with… to choose which to hear next.",
            "bank: a third filter: " + line());
    NSPopUpButton* with = row.withButtons[1];
    require(with.enabled && text(with.accessibilityLabel) == "Compare with, now C · three.wav" &&
                text(with.toolTip).find("not heard until you press Play") != std::string::npos,
            "bank: what its button says: " + text(with.accessibilityLabel));
    keep("-comparison-three");

    // The one there now is ticked. Another comes in its place, and is not
    // played.
    require(choices(1) == "B · two.wav|✓ C · three.wav", "bank: the menu: " + choices(1));
    require([host makeFirstResponder:with], "bank: the button took no focus");
    [with.menu performActionForItemAtIndex:1];
    settle();
    shows("✓ Playing A · one.wav | Play B · two.wav");
    require(session.held().sides[0].plays && host.firstResponder == with,
            "bank: the focus left Compare with…");
    // Each keeps its side as B plays, and the menu is under A's, with the
    // focus it had.
    [row.playButtons[1] performClick:nil];
    settle();
    shows("✓ Playing B · two.wav | Play A · one.wav");
    under(0);
    require(host.firstResponder == row.withButtons[0], "bank: the focus stayed under B");

    // The filter menu adds up to eight, and then says why not.
    for (int i = 4; i <= 8; ++i)
        session.beside(std::to_string(i) + ".wav");
    settle();
    shows("✓ Playing B · two.wav | Play H · 8.wav");
    require(choices(0) == "A · one.wav|C · three.wav|D · 4.wav|E · 5.wav|F · 6.wav|G · 7.wav|"
                          "✓ H · 8.wav",
            "bank: seven to choose from: " + choices(0));
    const auto listed = [&](NSString* title) {
        [shown updateFilterMenu];
        return [shown.chooseButton.menu itemWithTitle:title];
    };
    NSMenuItem* add = listed(@"Add Filter to Compare…");
    require(add && !add.enabled && [add.toolTip hasPrefix:@"Eight filters"] &&
                !listed(@"Compare With No Filter").enabled && listed(@"Remove H · 8.wav") &&
                !listed(@"Remove A · one.wav"),
            "bank: the menu of eight");
    keep("-comparison-eight");

    // Down to two, it goes, and gives the focus to what is left to press.
    require([host makeFirstResponder:row.withButtons[0]], "bank: no focus");
    for (int left = 8; left > 2; --left) {
        const auto side = session.held().sides[0];
        const auto title =
            "Remove " + std::string(1, static_cast<char>('A' + side.letter)) + " · " + side.title;
        require([shown chooseComparison:@(title.c_str())], "bank: " + title);
        settle();
        require(session.held().active && session.held().sides[1].plays, "bank: B went");
    }
    require(row.withButtons[0].hiddenOrHasHiddenAncestor &&
                host.firstResponder == row.playButtons[0],
            "bank: the focus was lost");
    require(view->removed() == kResultOk, "bank: remove");
    view->release();
    [host close];
    session.close();
}

// EDGE-4: a blind comparison, from Start Blind Test to Reveal, with nothing in
// the window that names a filter in between. blind_comparison() in
// editor_win_tests.cpp is the Windows window's.
void blind_comparison(const std::filesystem::path& picture) {
    std::error_code ignored;
    std::filesystem::remove(convolver::view::response_preferences_path(), ignored);
    TwoFilters session(std::filesystem::path("vst3-window-blind"));
    Controller& c = session.c;
    require(c.load_file(session.two.string(), convolver::FileLoad::beside), "blind: the second");
    IPlugView* view = c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue &&
                view->setFrame(&session.frame) == kResultTrue,
            "blind: view");
    NSWindow* host =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, size.getWidth(), size.getHeight())
                                    styleMask:NSWindowStyleMaskTitled
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    host.releasedWhenClosed = NO;
    require(view->attached((__bridge void*)host.contentView, kPlatformTypeNSView) == kResultOk,
            "blind: attach");
    CONVOLVER_DIAGNOSTIC_VIEW* shown = find_view(host.contentView);
    require(shown != nil, "blind: no view");
    [host orderFrontRegardless];
    [shown showWorkspace:0];
    CONVOLVER_COMPARISON_ROW* row = shown.comparisonRow;
    NSButton* start = row.blindButton;
    NSButton *prefer = row.roundButtons[0], *neither = row.roundButtons[1],
             *again = row.roundButtons[2], *reveal = row.roundButtons[3];
    const auto line = [&] { return text(shown.descriptionField.stringValue); };
    const auto says = [&](const std::string& what) { return "blind: " + what + ": " + line(); };
    const auto settle = [&] {
        play(session.p, .25f, 60, 2);
        [shown refresh];
        [shown layoutSubtreeIfNeeded];
    };
    const auto keep = [&](const char* part) {
        if (picture.empty())
            return;
        auto file = picture;
        file.replace_filename(picture.stem().string() + part + picture.extension().string());
        keep_picture(shown, file);
    };
    settle();
    require(!start.hiddenOrHasHiddenAncestor && start.enabled &&
                text(start.title) == "Start Blind Test" && reveal.hiddenOrHasHiddenAncestor,
            "blind: the button that starts it");
    const NSRect before = shown.frame;

    // It asks first when the levels are not matched, and Cancel starts nothing.
    [row.levelsButton performClick:nil];
    for (const NSUInteger which : {2u, 1u, 0u}) {
        [start performClick:nil];
        NSAlert* asked = shown.comparisonQuestion;
        require(asked != nil && asked.buttons.count == 3, "blind: the question");
        for (int i = 0; i < 100 && host.attachedSheet != asked.window; ++i)
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        [asked.buttons[which] performClick:nil];
        for (int i = 0; i < 100 && (shown.comparisonQuestion || host.attachedSheet); ++i)
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        const auto held = session.held();
        require(held.blind == (which != 2), "blind: answered");
        if (held.blind)
            [reveal performClick:nil];
        require(!session.held().blind && !session.held().match_levels, "blind: put back");
    }
    [row.levelsButton performClick:nil];
    settle();

    [host makeFirstResponder:start];
    [start performClick:nil]; // Matched, it needs no question.
    settle();
    require(session.held().blind && start.hidden && row.levelsButton.hidden &&
                !prefer.hiddenOrHasHiddenAncestor && prefer.enabled && neither.enabled &&
                !again.enabled && reveal.enabled &&
                text(row.playingFields[0].stringValue) == "✓ Playing 1" &&
                text(row.playButtons[1].title) == "Play 2",
            says("started"));
    require(host.firstResponder == row.playButtons[1], "blind: the focus as it starts");
    require(line() == "Click 1 or 2 to hear it, then say which you prefer.", says("how"));
    require(![shown.stepButtons isEnabledForSegment:0] &&
                ![shown.stepButtons isEnabledForSegment:1],
            "blind: Previous or Next");

    // Nothing in any workspace names a filter, or its file, length or level.
    const auto hidden = [&](const std::string& when) {
        for (NSInteger workspace : {1, 2, 3, 0}) {
            [shown showWorkspace:workspace];
            settle();
            NSMutableArray<NSView*>* views = [NSMutableArray arrayWithObject:shown];
            for (NSUInteger i = 0; i < views.count; ++i) {
                NSView* v = views[i];
                [views addObjectsFromArray:v.subviews];
                if (v.hiddenOrHasHiddenAncestor)
                    continue;
                NSMutableArray<NSString*>* words = [NSMutableArray array];
                if (v.toolTip)
                    [words addObject:v.toolTip];
                if (v.accessibilityLabel)
                    [words addObject:v.accessibilityLabel];
                if ([v isKindOfClass:[NSButton class]])
                    [words addObject:static_cast<NSButton*>(v).title];
                else if ([v isKindOfClass:[NSControl class]])
                    [words addObject:static_cast<NSControl*>(v).stringValue];
                else if ([v isKindOfClass:[NSText class]])
                    [words addObject:static_cast<NSText*>(v).string];
                for (NSString* said in words)
                    for (NSString* told in @[
                             @"one.wav", @"two.wav", @"taps", @"matched", @"Playing A", @"Play A",
                             @"Play B", @"dBFS"
                         ])
                        require(![said containsString:told],
                                "blind: " + when + ", it says: " + text(said));
            }
        }
        require(!shown.responseWorkspace.content.message.empty() &&
                    shown.responseWorkspace.content.panels.empty(),
                "blind: the plot shows");
    };
    hidden("on 1");
    keep("-blind");
    [shown updateFilterMenu];
    for (NSMenuItem* item in shown.chooseButton.menu.itemArray)
        require(![item.title hasPrefix:@"Compare With"] && ![item.title hasPrefix:@"Rename"] &&
                    ![item.title hasPrefix:@"Remove"],
                "blind: the menu: " + text(item.title));
    const auto placed = [&](NSView* v) { return [shown convertRect:v.bounds fromView:v]; };
    for (NSButton* button in row.roundButtons)
        require(NSContainsRect(NSInsetRect(shown.bounds, 17, 0), placed(button)) &&
                    NSWidth(button.frame) >= button.fittingSize.width - 1,
                "blind: cut: " + text(button.title));
    const NSRect bar = placed(shown.workspaceBar);
    [row.playButtons[1] performClick:nil];
    settle();
    require(text(row.playingFields[1].stringValue) == "✓ Playing 2" &&
                host.firstResponder == row.playButtons[0],
            says("2"));
    hidden("on 2");

    // An answer ends the round; the next step has the focus; nothing moves.
    [host makeFirstResponder:prefer];
    [prefer performClick:nil];
    require(!prefer.enabled && !neither.enabled && again.enabled && host.firstResponder == again &&
                line() == "1 round done. Click Again for another, or Reveal.",
            says("answered"));
    [again performClick:nil];
    settle();
    require(text(row.playingFields[0].stringValue) == "✓ Playing 1" &&
                host.firstResponder == prefer && line().starts_with("1 round done. Click 1 or 2"),
            says("another round"));
    [neither performClick:nil];
    [shown layoutSubtreeIfNeeded];
    require(NSEqualRects(placed(shown.workspaceBar), bar), "blind: moved");
    keep("-blind-answered");
    [host makeFirstResponder:reveal];
    [reveal performClick:nil];
    settle();
    require([shown.stepButtons isEnabledForSegment:1], "blind: Next after Reveal");
    require(!session.held().blind, "blind: it goes on after Reveal");
    require(!start.hidden && reveal.hiddenOrHasHiddenAncestor, "blind: the buttons after Reveal");
    NSResponder* const focus = host.firstResponder;
    require(focus == start,
            "blind: the focus after Reveal: " + text(NSStringFromClass([focus class])) + " " +
                ([focus isKindOfClass:[NSButton class]] ? text(static_cast<NSButton*>(focus).title)
                                                        : std::string()));
    require(line().starts_with("You preferred ") &&
                line().ends_with(" in 1 of 2 rounds, with no preference in 1."),
            says("revealed"));
    require([shown.descriptionField.toolTip hasPrefix:@"In the last round, 1 was "],
            "blind: the tip after Reveal: " +
                text(shown.descriptionField.toolTip ? shown.descriptionField.toolTip : @""));
    require([row.detailFields[0].stringValue containsString:@"was "],
            "blind: the first side after Reveal: " + text(row.detailFields[0].stringValue));
    require(shown.descriptionField.fittingSize.width <= NSWidth(shown.descriptionField.frame) + 1,
            says("cut"));
    require(NSEqualRects(shown.frame, before), "blind: the window's size");
    keep("-blind-revealed");
    [row.playButtons[row.playButtons[0].hidden ? 1 : 0] performClick:nil];
    require(line().find("round") == std::string::npos, says("and then"));

    // Closed under its question, it starts nothing.
    [row.levelsButton performClick:nil];
    [start performClick:nil];
    require(shown.comparisonQuestion != nil, "blind: the question again");
    require(view->removed() == kResultOk, "blind: remove");
    view->release();
    for (int i = 0; i < 100 && host.attachedSheet; ++i)
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
    require(!shown.comparisonQuestion && !host.attachedSheet && !session.held().blind,
            "blind: the window closed under the question");
    [host close];
    session.close();
}

// EDGE-20: Save Aligned Copy…, from the menu to the question whether to use
// the copy, which leaves the speakers' settings neutral. The save panel is the
// system's: what it answers is given instead.
void aligned_copy() {
    const auto folder = std::filesystem::absolute("vst3-window-aligned");
    std::filesystem::remove_all(folder);
    TwoFilters session(folder);
    Controller& c = session.c;
    IPlugView* view = c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue &&
                view->setFrame(&session.frame) == kResultTrue,
            "aligned copy: view");
    NSWindow* host =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, size.getWidth(), size.getHeight())
                                    styleMask:NSWindowStyleMaskTitled
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    host.releasedWhenClosed = NO;
    require(view->attached((__bridge void*)host.contentView, kPlatformTypeNSView) == kResultOk,
            "aligned copy: attach");
    CONVOLVER_DIAGNOSTIC_VIEW* shown = find_view(host.contentView);
    require(shown != nil, "aligned copy: no view");
    [host orderFrontRegardless];
    const auto settle = [&] {
        play(session.p, .25f, 40, 2);
        [shown refresh];
    };
    const auto offered = [&] {
        [shown updateFilterMenu];
        NSMenuItem* found = [shown.chooseButton.menu itemWithTitle:@"Save Aligned Copy…"];
        require(found != nil, "aligned copy: not in the menu");
        return found;
    };
    const auto settings = [&] { return c.report()->speaker_settings.settings; };
    // Presses a button of what it then says, or closes the window under it.
    const auto answer = [&](const std::string& title, int which) {
        NSAlert* says = shown.alignedMessage;
        require(says && text(says.messageText) == title,
                "aligned copy: says " + (says ? text(says.messageText) : "nothing"));
        for (int i = 0; i < 100 && host.attachedSheet != says.window; ++i)
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        require(host.attachedSheet == says.window, "aligned copy: the message did not show");
        if (which < 0) {
            require(view->removed() == kResultOk, "aligned copy: remove under the question");
            view->release();
        } else
            [says.buttons[static_cast<NSUInteger>(which)] performClick:nil];
        for (int i = 0; i < 100 && (shown.alignedMessage || host.attachedSheet); ++i)
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        require(!shown.alignedMessage && !host.attachedSheet, "aligned copy: it stayed open");
    };
    const auto save = [&](const std::filesystem::path& to) {
        return [shown finishSaving:[shown startChoosing] URL:[NSURL fileURLWithPath:@(to.c_str())]];
    };
    settle();
    require(!offered().enabled && text(offered().toolTip) == "choose a .cfg first",
            "aligned copy: offered without a .cfg");
    const auto main = session.aligned();
    settle();
    require(offered().enabled && text(offered().toolTip).ends_with("main.cfg stays as it is."),
            "aligned copy: the menu says " + text(offered().toolTip));
    const auto set = settings();

    // Saved and not used: everything stays. The name gets its .cfg.
    require(save(folder / "copy"), "aligned copy: not saved");
    answer("Use “copy.cfg” here now?", 1);
    require(std::filesystem::exists(folder / "copy.cfg") && settings() == set &&
                c.report()->filter_path == main,
            "aligned copy: Not Now");
    // It never replaces a file, and a cancelled panel says nothing.
    require(!save(folder / "copy.cfg"), "aligned copy: replaced a file");
    answer("No aligned copy was saved", 0);
    require(![shown finishSaving:[shown startChoosing] URL:nil] && !shown.alignedMessage,
            "aligned copy: a cancelled panel");
    // One that cannot be made says why, before any panel.
    std::filesystem::rename(folder / "one.wav", folder / "gone.wav");
    NSMenuItem* item = offered();
    [NSApp sendAction:item.action to:item.target from:item];
    answer("No aligned copy was saved", 0);
    std::filesystem::rename(folder / "gone.wav", folder / "one.wav");
    // The window closed under the question: the copy is not used.
    require(save(folder / "later.cfg"), "aligned copy: a second");
    answer("Use “later.cfg” here now?", -1);
    require(settings() == set, "aligned copy: used by a window that closed");
    view = c.createView(ViewType::kEditor);
    require(view &&
                view->attached((__bridge void*)host.contentView, kPlatformTypeNSView) == kResultOk,
            "aligned copy: attach again");
    shown = find_view(host.contentView);
    settle();
    // Used: it is the filter, its settings are neutral, and Gain is in Manual.
    require(save(folder / "used.cfg"), "aligned copy: a third");
    answer("Use “used.cfg” here now?", 0);
    settle();
    require(text(shown.filterNameField.stringValue) == "used.cfg" &&
                settings()->front() == convolver::HostOutputSettings{} &&
                gain_mode(c.getParamNormalized(gain_mode_id)) == convolver::GainMode::set &&
                !offered().enabled,
            "aligned copy: Use the Copy: " + text(shown.filterNameField.stringValue));
    require(view->removed() == kResultOk, "aligned copy: remove");
    view->release();
    [host close];
    session.close();
}

// Presses one of `control`'s segments. A momentary control forgets a segment
// selected in code before a sent action reads it; performClick: gives the action
// what a click of the mouse does.
void click_segment(NSSegmentedControl* control, NSInteger segment) {
    control.selectedSegment = segment;
    [control performClick:nil];
}

// EDGE-19: the ways of bringing filters in: stepping through a folder, a left
// and a right file, and a folder of rates.
void bringing_filters_in(const std::filesystem::path& picture) {
    const auto folder = std::filesystem::absolute("vst3-window-imports");
    std::filesystem::remove_all(folder);
    const auto reverbs = folder / "Reverbs";
    TwoFilters session(reverbs);
    Controller& c = session.c;
    write_impulse_wav(reverbs / "other rate.wav", 44100, 2, 4800);
    std::ofstream(reverbs / "three.wav") << "not a sound file";
    require(convolver::forget_recent_files(), "imports: recent files");
    IPlugView* view = c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue &&
                view->setFrame(&session.frame) == kResultTrue,
            "imports: view");
    NSWindow* host =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, size.getWidth(), size.getHeight())
                                    styleMask:NSWindowStyleMaskTitled
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    host.releasedWhenClosed = NO;
    require(view->attached((__bridge void*)host.contentView, kPlatformTypeNSView) == kResultOk,
            "imports: attach");
    CONVOLVER_DIAGNOSTIC_VIEW* shown = find_view(host.contentView);
    require(shown != nil, "imports: no view");
    [host orderFrontRegardless];
    play(session.p, .25f, 4, 2); // The host has settled.
    [shown refresh];
    NSSegmentedControl* steps = shown.stepButtons;
    const auto name = [&] { return text(shown.filterNameField.stringValue); };
    const auto note = [&] { return text(shown.watchNoteField.stringValue); };
    const auto says = [&](const std::string& what) {
        return "imports: " + what + ": " + name() + " | " + note() + " | " +
               (shown.problemsArea.hidden ? "" : text(shown.problemHeadlineField.stringValue)) +
               " | " + text([steps toolTipForSegment:1]) + " | " +
               (shown.filesQuestion ? text(shown.filesQuestion.messageText) : "nothing asked");
    };
    const auto keep = [&](const char* part) {
        play(session.p, .25f, 40, 2);
        [shown refresh];
        if (picture.empty())
            return;
        auto file = picture;
        file.replace_filename(picture.stem().string() + part + picture.extension().string());
        keep_picture(shown, file);
    };
    const auto press = [&](bool next) {
        NSMenuItem* item = next ? shown.nextItem : shown.previousItem;
        require(item.enabled && item.action && item.target, says("a menu item that cannot be"));
        [NSApp sendAction:item.action to:item.target from:item];
    };
    const auto click = [&](NSInteger segment) {
        require([steps isEnabledForSegment:segment], says("an arrow that cannot be pressed"));
        click_segment(steps, segment);
    };
    const auto places = [&] {
        [shown layoutSubtreeIfNeeded];
        return std::array{[steps convertRect:steps.bounds toView:shown],
                          [shown.filterNameField convertRect:shown.filterNameField.bounds
                                                      toView:shown]};
    };

    // Through the folder: what does not suit the track is passed over, a
    // damaged file is not, and nothing on the top line moves.
    const auto at = places();
    const NSRect choose = [shown.chooseButton convertRect:shown.chooseButton.bounds toView:shown];
    require(!steps.hidden && [steps isEnabledForSegment:0] && [steps isEnabledForSegment:1] &&
                steps.segmentCount == 2 && NSMinX(at[0]) > NSMaxX(choose) &&
                NSMaxX(at[0]) < NSMinX(at[1]) && NSWidth(at[0]) < 80 &&
                note() == "Reloads when one.wav changes.",
            says("the buttons, " + std::to_string(NSWidth(at[0])) + " wide"));
    click(1);
    require(!shown.problemsArea.hidden &&
                text(shown.problemHeadlineField.stringValue) == "Could not load “three.wav”." &&
                name() == "one.wav",
            says("a damaged file"));
    press(true);
    const auto after = places();
    require(name() == "two.wav" && note() == "4 of 4 in Reverbs" && shown.problemsArea.hidden &&
                NSEqualRects(at[0], after[0]) && NSMinX(at[1]) == NSMinX(after[1]),
            says("past it"));
    click(0);
    press(false);
    require(name() == "one.wav" && note() == "1 of 4 in Reverbs · 1 skipped" &&
                text(shown.watchNoteField.toolTip).find("other rate.wav: ") != std::string::npos,
            says("back, past the one of another rate"));
    keep("-step");
    require(convolver::recent_files().size() == 1, says("Recent Filters"));
    NSMenu* menu = shown.chooseButton.menu;
    require([menu indexOfItem:shown.folderItem] == 2 &&
                [menu indexOfItem:shown.previousItem] == 3 &&
                [menu indexOfItem:shown.nextItem] == 4 && [menu indexOfItem:shown.tryItem] == 5,
            says("the menu"));

    // A left and a right file: both together, or one, with what to do asked
    // where they leave it open. Neither answer is the default for which is
    // the left side.
    const auto sides = folder / "Sides";
    std::filesystem::create_directories(sides);
    for (const char* file : {"Hall L.wav", "Hall R.wav", "Alone L.wav", "a.wav", "b.wav"})
        write_impulse_wav(sides / file, 48000, 1, 4800);
    const auto choose_files = [&](const std::vector<std::string>& files) {
        NSMutableArray<NSURL*>* urls = [NSMutableArray array];
        for (const auto& file : files)
            [urls addObject:[NSURL fileURLWithPath:@((sides / file).c_str())]];
        return [shown finishChoosing:[shown startChoosing] URLs:urls];
    };
    // Return's; its button keeps no key equivalent once the sheet shows.
    const auto default_button = [&] { return shown.filesQuestion.window.defaultButtonCell; };
    // Presses the button titled so, or closes the window under the question.
    const auto answer = [&](const std::string& title, NSString* button) {
        NSAlert* asked = shown.filesQuestion;
        require(asked && text(asked.messageText) == title, says("not asked " + title));
        for (int i = 0; i < 100 && host.attachedSheet != asked.window; ++i)
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        require(host.attachedSheet == asked.window, says("the question did not show"));
        if (!button) {
            require(view->removed() == kResultOk, "imports: remove under the question");
            view->release();
        } else {
            NSButton* found = nil;
            for (NSButton* each in asked.buttons)
                if ([each.title isEqualToString:button])
                    found = each;
            require(found != nil, says("no button " + text(button)));
            [found performClick:nil];
        }
        for (int i = 0; i < 100 && (shown.filesQuestion || host.attachedSheet); ++i)
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        require(!shown.filesQuestion && !host.attachedSheet, says("the question stayed open"));
    };
    require(choose_files({"Hall R.wav", "Hall L.wav"}) && name() == "Hall (L + R).wav" &&
                note() == "Reloads when its files change.",
            says("a pair"));
    require(!choose_files({"Hall R.wav"}), says("one side"));
    answer("Use both files of this pair?", @"Only This File");
    require(name() == "Hall R.wav", says("Only This File"));
    require(!choose_files({"Hall R.wav"}) &&
                default_button() == shown.filesQuestion.buttons[0].cell,
            says("Use Both is Return's"));
    answer("Use both files of this pair?", @"Use Both");
    require(name() == "Hall (L + R).wav", says("Use Both"));
    require(!choose_files({"Alone L.wav"}), says("one side alone"));
    answer("Play one side on both channels?", @"Cancel");
    require(name() == "Hall (L + R).wav", says("Cancel"));
    require(!choose_files({"a.wav", "b.wav"}) && default_button() == nil,
            says("which is the left side has a default"));
    answer("Which file is the left side?", @"b.wav");
    const auto pair = c.report()->filter_path;
    require(pair.ends_with("a.wav") && pair.find("b.wav") != std::string::npos,
            says("b on the left: " + pair));
    require(!choose_files({"a.wav", "b.wav", "Hall L.wav"}), says("three files"));
    answer("Only one filter can be loaded at a time", @"OK");
    require(c.report()->filter_path == pair, says("three files changed the filter"));

    // A folder of rates: one filter, with nothing to step through.
    const auto room = folder / "Living room";
    std::filesystem::create_directories(room);
    for (const int rate : {44100, 48000, 88200, 96000})
        write_impulse_wav(room / ("Room " + std::to_string(rate / 1000) + "k.wav"), rate, 2,
                          rate / 10);
    require([shown finishChoosing:[shown startChoosing]
                              URL:[NSURL fileURLWithPath:@(room.c_str()) isDirectory:YES]],
            says("a folder of rates refused"));
    [shown updateFilterMenu];
    require(name() == "Living room" && note() == "Reloads when its files change." &&
                text(shown.descriptionField.stringValue).find(", 1 of 4 rates") !=
                    std::string::npos &&
                ![steps isEnabledForSegment:0] && ![steps isEnabledForSegment:1] && !steps.hidden &&
                !shown.nextItem.enabled &&
                text([steps toolTipForSegment:1]).starts_with("This folder plays as one filter") &&
                [menu itemWithTitle:@"Living room — vst3-window-imports"] != nil,
            says("a folder of rates"));
    [shown showWorkspace:3];
    keep("-rates");
    NSTableView* list = shown.listTable;
    const auto cell = [&](NSInteger row, NSInteger column) {
        return text([[list viewAtColumn:column row:row makeIfNecessary:YES] textField].stringValue);
    };
    [shown layoutSubtreeIfNeeded];
    const NSRect last = [list rectOfRow:3], seen = list.enclosingScrollView.documentVisibleRect;
    require(
        !list.hiddenOrHasHiddenAncestor && list.numberOfRows == 4 && cell(1, 1) == "Room 48k.wav" &&
            cell(1, 2) == "48000 Hz" && cell(1, 3) == "2 in, 2 out" && cell(1, 4) == "100.0 ms" &&
            cell(1, 0) == "✓" && cell(0, 0).empty() && NSMaxY(last) <= NSMaxY(seen) + 1 &&
            NSMaxX([list rectOfColumn:4]) <= NSMaxX(seen) + 1 &&
            text(shown.listNoteField.stringValue).starts_with("✓ plays now. If the host"),
        says("the table: " + std::to_string(list.numberOfRows) + " rows, " + cell(1, 1) + ", " +
             cell(1, 2) + ", " + cell(1, 3) + ", " + cell(1, 4) + ", to " +
             std::to_string(NSMaxX([list rectOfColumn:4])) + ", " + std::to_string(NSMaxY(last)) +
             " of " + std::to_string(NSMaxX(seen)) + ", " + std::to_string(NSMaxY(seen))));

    // A folder of several filters is refused, and can be stepped through.
    const auto filters = folder / "Filters";
    std::filesystem::create_directories(filters);
    for (const char* file : {"Church.wav", "Hall.wav", "Plate.wav"})
        write_impulse_wav(filters / file, 48000, 2, 4800);
    require(![shown takeFiles:@[ @(filters.c_str()) ]] && !shown.filesQuestion,
            says("several filters accepted"));
    [shown layoutSubtreeIfNeeded];
    NSButton* fix = shown.problemFixButton;
    NSButton* other = shown.problemChooseButton;
    const NSRect first = [fix convertRect:fix.bounds toView:shown],
                 second = [other convertRect:other.bounds toView:shown];
    require(text(shown.problemHeadlineField.stringValue) ==
                    "Could not load the folder “Filters” as one filter." &&
                name() == "Living room" && text(fix.title) == "Step Through Them" &&
                !fix.hiddenOrHasHiddenAncestor && !other.hiddenOrHasHiddenAncestor &&
                shown.exampleButton.hidden && NSMaxX(first) < NSMinX(second) &&
                std::abs(NSMidY(first) - NSMidY(second)) < 1,
            says("several filters"));
    keep("-several");
    [fix performClick:nil];
    require(name() == "Church.wav" && note() == "1 of 3 in Filters" && shown.problemsArea.hidden &&
                list.hiddenOrHasHiddenAncestor && [steps isEnabledForSegment:1],
            says("Step Through Them"));

    // While two are compared, a step replaces the one that plays.
    [shown updateFilterMenu];
    NSMenuItem* none = [menu itemWithTitle:@"Compare With No Filter"];
    require(none.enabled && none.action, says("Compare With No Filter"));
    [NSApp sendAction:none.action to:none.target from:none];
    play(session.p, .25f, 40, 2);
    [shown refresh];
    const auto compared = [&] { return c.report()->comparison; };
    require(compared().active && compared().sides[0].plays, says("two filters"));
    const auto beside_it = compared().sides[1].title;
    click(1);
    play(session.p, .25f, 40, 2);
    require(compared().active && compared().sides[0].title == "Hall.wav" &&
                compared().sides[1].title == beside_it && !beside_it.empty(),
            says("a step while comparing: " + compared().sides[0].title + ", " +
                 compared().sides[1].title));

    // The window closed under a question: nothing is loaded.
    require(!choose_files({"Hall R.wav"}), says("one side, to close under"));
    answer("Use both files of this pair?", nil);
    require(c.report()->filter_name == "Hall.wav", "imports: loaded by a window that closed");
    // The host may close it, too, as it is told of a step. Nothing here holds
    // the view then, only the window.
    view = c.createView(ViewType::kEditor);
    require(view &&
                view->attached((__bridge void*)host.contentView, kPlatformTypeNSView) == kResultOk,
            "imports: attach again");
    __weak CONVOLVER_DIAGNOSTIC_VIEW* again = nil;
    NSSegmentedControl* steps_again = nil;
    @autoreleasepool {
        CONVOLVER_DIAGNOSTIC_VIEW* next = find_view(host.contentView);
        [next refresh];
        again = next;
        steps_again = next.stepButtons;
    }
    bool alive = false;
    session.handler.on_dirty = [&] {
        @autoreleasepool {
            require(view->removed() == kResultOk, "imports: remove in a step");
            view->release();
        }
        alive = again != nil;
    };
    click_segment(steps_again, 1);
    require(!session.handler.on_dirty && alive &&
                c.report()->filter_path == (filters / "Plate.wav").string(),
            "imports: a step that closed the window");
    [host close];
    session.close();
    std::filesystem::remove_all(folder);
}

// What accessibility says of `element` and all in it: each part's role with its
// label, and its value where it has words for one.
struct Spoken {
    std::string role, label, value;
};
void listen(id element, std::vector<Spoken>& parts) {
    if (parts.size() > 5000 || ![element conformsToProtocol:@protocol(NSAccessibility)])
        return;
    id<NSAccessibility> part = element;
    id value = part.accessibilityValue;
    parts.push_back({text(part.accessibilityRole), text(part.accessibilityLabel),
                     [value isKindOfClass:[NSString class]] ? text(value) : std::string()});
    for (id child in NSAccessibilityUnignoredChildren(part.accessibilityChildren))
        listen(child, parts);
}

// PLUG-134, PLUG-136: in a low window, whatever stands over it, the plot is
// whole in the workspace, clear of the cue at its edge, or whole under that
// edge, where words say how to reach it. PLUG-137: of the reload line only a
// long file name is shortened, and its tooltip and VoiceOver have all of it.
// PLUG-138, PLUG-139: no picture is read by its symbol's name, and every
// triangle has one.
void small_window(const std::filesystem::path& picture) {
    const auto folder = std::filesystem::absolute("vst3-window-small");
    std::filesystem::remove_all(folder);
    TwoFilters session(folder);
    IPlugView* view = session.c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue &&
                view->setFrame(&session.frame) == kResultTrue,
            "small: view");
    NSWindow* host =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, size.getWidth(), size.getHeight())
                                    styleMask:NSWindowStyleMaskTitled
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    host.releasedWhenClosed = NO;
    require(view->attached((__bridge void*)host.contentView, kPlatformTypeNSView) == kResultOk,
            "small: attach");
    CONVOLVER_DIAGNOSTIC_VIEW* shown = find_view(host.contentView);
    require(shown != nil, "small: no view");
    [host orderFrontRegardless];
    play(session.p, .25f, 4, 2);
    CONVOLVER_RESPONSE_WORKSPACE* r = shown.responseWorkspace;
    [shown showWorkspace:0];
    for (int i = 0; i < 400 && !r.content.message.empty(); ++i) {
        CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.025, false);
        [shown refresh];
    }
    require(r.content.message.empty(), "small: no curves: " + r.content.message);
    const auto resize = [&](int32 w, int32 h) {
        ViewRect given(0, 0, w, h);
        require(view->onSize(&given) == kResultTrue, "small: onSize");
        [shown layoutSubtreeIfNeeded];
    };
    const auto keep = [&](const char* part) {
        if (picture.empty())
            return;
        auto file = picture;
        file.replace_filename(picture.stem().string() + part + picture.extension().string());
        keep_picture(shown, file);
    };
    const auto body_scrolls = [&] {
        NSScrollView* body = shown.workspaceBar.enclosingScrollView;
        return NSHeight(body.documentView.frame) > NSHeight(body.contentView.bounds) + 1;
    };
    int scrolled_to = 0;
    // Whether the plot is in view: whole, or not at all.
    const auto seen = [&](const std::string& when) {
        NSScrollView* pane = r.enclosingScrollView;
        const NSRect room = pane.contentView.bounds;
        const NSRect at = [r.plot convertRect:r.plot.bounds toView:pane.documentView];
        const NSRect words = [r.plotBelowField convertRect:r.plotBelowField.bounds
                                                    toView:pane.documentView];
        const auto where = "small: " + when + ": the plot " + text(NSStringFromRect(at)) + " in " +
                           text(NSStringFromRect(room));
        const bool in = plot_in_view(r);
        require(in || NSMinY(at) >= NSMaxY(room) - 1, where + ", is cut");
        require(NSHeight(at) >= r.shortestPlot - 1 &&
                    NSHeight(at) <= std::max(NSHeight(room), 110.),
                where + ", cannot be seen whole");
        const bool said = !r.plotBelowField.hidden && r.plotBelowField.stringValue.length;
        // Clear of the cue too, or there is no room for them.
        const NSView* cue = cue_in(shown, false);
        const CGFloat over_cue = NSMaxY(room) - NSMinY(words) - (cue ? NSHeight(cue.frame) : 0) -
                                 r.plotBelowField.cell.cellSize.height;
        require(!said || (!in && NSMinY(words) >= NSMinY(room) && over_cue >= -1),
                where + ", the words not in view");
        require(in || said || over_cue < 4, where + ", without the words");
        // Scrolled to, all of it stands between the cues at the edges, unless
        // the room is lower than it.
        if (!in && NSHeight(room) >= NSHeight(at) + 2) {
            NSView* below = cue_in(shown, false);
            require(below != nil, where + ", no cue that there is more");
            const auto to = [&](CGFloat y) {
                NSClipView* clip = pane.contentView;
                NSRect wanted = clip.bounds;
                wanted.origin.y = y;
                [clip scrollToPoint:[clip constrainBoundsRect:wanted].origin];
                [pane reflectScrolledClipView:clip];
            };
            to(NSMinY(at) - NSHeight(below.frame));
            const NSRect now = pane.contentView.bounds;
            NSView *upper = cue_in(shown, true), *lower = cue_in(shown, false);
            const CGFloat over = NSMinY(at) - NSMinY(now), under = NSMaxY(now) - NSMaxY(at);
            require(over >= (upper ? NSHeight(upper.frame) : 0) - 1 &&
                        under >= (lower ? NSHeight(lower.frame) : 0) - 1,
                    where + ", scrolled to " + text(NSStringFromRect(now)) +
                        ", is under a cue of " +
                        std::to_string(NSHeight((upper ? upper : lower).frame)));
            ++scrolled_to;
            to(0);
        }
        return in;
    };
    // Down to where a host's lower window has the whole body scroll instead.
    for (int32 h = 640; h >= 420; h -= 20) {
        resize(560, h);
        if (body_scrolls())
            break;
        require(seen(std::to_string(h) + " high"), "small: no plot at " + std::to_string(h));
    }
    keep("-small");

    // A list with nothing for the host's rate: a notice of several lines.
    write_impulse_wav(folder / "at 48.wav", 48000, 2, 4800);
    write_impulse_wav(folder / "at 96.wav", 96000, 2, 9600);
    std::ofstream(folder / "rates.txt") << "at 48.wav\nat 96.wav\n";
    require(session.c.load_file((folder / "rates.txt").string()), "small: the list");
    session.p.setActive(false);
    ProcessSetup setup{kRealtime, kSample32, 512, 44100};
    require(session.p.setupProcessing(setup) == kResultOk && session.p.setActive(true) == kResultOk,
            "small: 44100 Hz");
    play(session.p, .25f, 4, 2);
    [shown refresh];
    require(!shown.problemsArea.hidden, "small: no notice at 44100 Hz");
    bool below = false;
    for (int32 h = 760; h >= 420; h -= 20) {
        resize(560, h);
        if (body_scrolls())
            break;
        const bool now_below = !seen("the notice, " + std::to_string(h) + " high");
        if (now_below && !below)
            keep("-small-notice");
        below = now_below || below;
    }
    require(below, "small: the notice left room at every height");
    require(scrolled_to > 0, "small: no plot to scroll to");
    resize(560, 580);

    // What accessibility says, with the notice, in Response and in Details.
    const auto heard = [&](NSInteger workspace, const std::string& triangle) {
        [shown showWorkspace:workspace];
        [shown refresh];
        [shown layoutSubtreeIfNeeded];
        std::vector<Spoken> parts;
        listen(shown, parts);
        std::string all;
        bool named = false;
        for (const auto& part : parts)
            all += "\n" + part.role + " " + part.label + " | " + part.value.substr(0, 60);
        for (const auto& part : parts) {
            require(part.role != text(NSAccessibilityImageRole) ||
                        part.label == text(r.plot.accessibilityLabel),
                    "small: a picture read as \"" + part.label + "\"" + all);
            if (part.role == text(NSAccessibilityDisclosureTriangleRole)) {
                require(!part.label.empty(), "small: a triangle without a name" + all);
                named = named || part.label == triangle;
            }
        }
        require(named, "small: no triangle named \"" + triangle + "\"" + all);
        return parts;
    };
    heard(0, r.content.finding.more_title);
    heard(3, convolver::view::words::technical_details);
    [shown showWorkspace:0];

    // The reload line.
    const std::string name = "a measured room correction for the listening seat at 48000.wav";
    const std::string whole = "Reloads when " + name + " changes.";
    write_impulse_wav(folder / name, 48000, 2, 4800);
    require(session.c.load_file((folder / name).string()), "small: a long name");
    play(session.p, .25f, 4, 2);
    [shown refresh];
    const auto line = [&] {
        [shown layoutSubtreeIfNeeded];
        NSTextField* field = shown.watchNoteField;
        const auto now = text(field.stringValue);
        std::vector<Spoken> parts;
        listen(shown, parts);
        require(field.cell.cellSize.width <= NSWidth(field.frame) + 0.5 &&
                    text(field.toolTip) == whole &&
                    std::ranges::count(parts, whole, &Spoken::value) == 1,
                "small: the reload line: " + now + ", needs " +
                    std::to_string(field.cell.cellSize.width) + " in " +
                    text(NSStringFromRect(field.frame)) + " | " + text(field.toolTip));
        return now;
    };
    const auto cut = line();
    require(cut != whole && cut.starts_with("Reloads when a me") &&
                cut.ends_with(".wav changes.") && cut.find("\u2026") != std::string::npos,
            "small: the reload line's own words: " + cut);
    keep("-small-note");
    resize(1100, 640);
    require(line() == whole, "small: room for the whole name: " + line());
    resize(560, 640);
    require(line() == cut, "small: back at the least width: " + line());

    require(view->removed() == kResultOk, "small: remove");
    view->release();
    [host close];
    session.close();
    std::filesystem::remove_all(folder);
}
} // namespace

// `argv[1]`, when given, is where to keep the window's picture.
int main(int argc, char** argv) {
    std::cout << std::unitbuf; // What a run that is stopped had reached.
    // CTest stops the test at 300 s: shortly before, where every thread is.
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 240 * NSEC_PER_SEC),
                   dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0), ^{
                     const auto command =
                         "/usr/bin/sample " + std::to_string(getpid()) + " 2 -file /dev/stdout";
                     std::cout << "Still running after 240 s:\n";
                     if (std::system(command.c_str()) != 0)
                         std::cout << "sample failed\n";
                   });
    @autoreleasepool {
        try {
            convolver::test::isolate_editor_preferences("vst3.editor");
            [NSApplication sharedApplication];
            // An alert shows the program's icon, which macOS asks its icon
            // service for; on GitHub's Intel Macs that never answered, and
            // the first alert waited without end. One registered under the
            // name is found first.
            static NSImage* const icon = [NSImage imageWithSize:NSMakeSize(64, 64)
                                                        flipped:NO
                                                 drawingHandler:^BOOL(NSRect all) {
                                                   [[NSColor grayColor] setFill];
                                                   NSRectFill(all);
                                                   return YES;
                                                 }];
            require([icon setName:NSImageNameApplicationIcon], "no icon for the alerts");
            step("audio_rows_follow_report_changes");
            audio_rows_follow_report_changes();
            step("output_section_follows_meters");
            output_section_follows_meters();
            const auto picture =
                argc > 1 ? std::filesystem::path(argv[1]) : std::filesystem::path();
            step("window");
            window(picture);
            step("first_view");
            first_view(picture);
            step("curve_names");
            curve_names();
            step("mix_note");
            mix_note();
            step("outputs_panel");
            outputs_panel(picture);
            step("speakers_beside");
            speakers_beside(picture);
            step("comparison");
            comparison(picture);
            step("comparison_among_eight");
            comparison_among_eight(picture);
            step("file_versions");
            file_versions(picture);
            step("blind_comparison");
            blind_comparison(picture);
            step("aligned_copy");
            aligned_copy();
            step("bringing_filters_in");
            bringing_filters_in(picture);
            step("small_window");
            small_window(picture);
            step("host_keys");
            host_keys();
            step("window_freed_with_the_view_in_it");
            convolver::test::window_freed_with_the_view_in_it();
        } catch (const std::exception& e) {
            std::cerr << e.what() << '\n';
            return 1;
        }
    }
    std::cout << "VST3 window checks passed\n";
    return 0;
}
