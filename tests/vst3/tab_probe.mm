// SPDX-License-Identifier: GPL-2.0-or-later
// TEMPORARY (PLUG-110): what a Tab key sent to a test's window does, with
// Keyboard navigation off and another application in front.
#import <AppKit/AppKit.h>
#include <cstdio>
#include <cstdlib>

@interface PROBE_PLOT : NSView
@end
@implementation PROBE_PLOT
- (BOOL)acceptsFirstResponder {
    return YES;
}
@end
@interface PROBE_WINDOW : NSWindow
@end
@implementation PROBE_WINDOW
- (BOOL)isKeyWindow {
    return YES;
}
@end

static NSString* name(NSResponder* r) {
    if ([r isKindOfClass:[NSText class]] && static_cast<NSText*>(r).isFieldEditor)
        return @"box";
    return NSStringFromClass(r.class);
}

int main(int argc, char** argv) {
    @autoreleasepool {
        const int way = argc > 1 ? std::atoi(argv[1]) : 1;
        [NSApplication sharedApplication];
        NSWindow* w = [[(way == 4 ? [PROBE_WINDOW class] : [NSWindow class]) alloc]
            initWithContentRect:NSMakeRect(0, 0, 300, 200)
                      styleMask:NSWindowStyleMaskTitled
                        backing:NSBackingStoreBuffered
                          defer:NO];
        w.releasedWhenClosed = NO;
        NSPopUpButton* popup = [[NSPopUpButton alloc] initWithFrame:NSMakeRect(10, 160, 100, 25)
                                                          pullsDown:YES];
        [popup addItemWithTitle:@"Choose"];
        NSTextField* box = [[NSTextField alloc] initWithFrame:NSMakeRect(10, 120, 100, 25)];
        PROBE_PLOT* plot = [[PROBE_PLOT alloc] initWithFrame:NSMakeRect(10, 60, 100, 50)];
        NSButton* button = [NSButton buttonWithTitle:@"B" target:nil action:nil];
        button.frame = NSMakeRect(10, 20, 100, 25);
        for (NSView* v in @[ popup, box, plot, button ])
            [w.contentView addSubview:v];
        if (way == 3) {
            [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
            [NSApp activateIgnoringOtherApps:YES];
        }
        if (way == 2 || way == 3)
            [w makeKeyAndOrderFront:nil];
        else
            [w orderFrontRegardless];
        if (way == 3)
            for (int i = 0; i < 40 && !w.isKeyWindow; ++i) {
                NSEvent* e = [NSApp nextEventMatchingMask:NSEventMaskAny
                                                untilDate:[NSDate dateWithTimeIntervalSinceNow:0.05]
                                                   inMode:NSDefaultRunLoopMode
                                                  dequeue:YES];
                if (e)
                    [NSApp sendEvent:e];
            }
        [w recalculateKeyViewLoop];
        const BOOL took = [w makeFirstResponder:(way == 5 ? static_cast<NSView*>(box) : popup)];
        std::printf("tab probe: way %d, navigation %d, active %d, key %d, took %d, front %s:", way,
                    NSApp.isFullKeyboardAccessEnabled, NSApp.isActive, w.isKeyWindow, took,
                    NSWorkspace.sharedWorkspace.frontmostApplication.localizedName.UTF8String);
        for (int i = 0; i < 6; ++i) {
            [NSApp postEvent:[NSEvent keyEventWithType:NSEventTypeKeyDown
                                                    location:NSZeroPoint
                                               modifierFlags:0
                                                   timestamp:NSProcessInfo.processInfo.systemUptime
                                                windowNumber:w.windowNumber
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
            NSResponder* first = w.firstResponder;
            if ([first isKindOfClass:[NSText class]] && static_cast<NSText*>(first).isFieldEditor)
                first = static_cast<NSResponder*>(static_cast<NSText*>(first).delegate);
            if (way == 6)
                [w selectKeyViewFollowingView:static_cast<NSView*>(first)];
            else
                [w sendEvent:tab];
            std::printf(" %s", name(w.firstResponder).UTF8String);
        }
        std::printf("\n");
        return 0;
    }
}
