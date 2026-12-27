// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-110: for each plug-in format's macOS window test (editor_tests.mm),
// one of which CI also runs under the address sanitizer.
#pragma once
#import "diagnostic_view.h"
#include "host_report.hpp"
#include "require.hpp"
#import "response_workspace.h"
#import <AppKit/AppKit.h>
#include <optional>

namespace convolver::test {
// EDGE-20: Speakers' rows as a user reads them: each output's name, its level
// and what feeds or silences it, with tabs between, a line for each.
inline std::string rows_text(CONVOLVER_DIAGNOSTIC_VIEW* view) {
    std::string words;
    for (CONVOLVER_OUTPUT_ROW* row in view.speakersWorkspace.rows)
        words += std::string(words.empty() ? "" : "\n") + row.selectButton.title.UTF8String + "\t" +
                 row.levelField.stringValue.UTF8String + "\t" +
                 row.detailsField.stringValue.UTF8String;
    return words;
}

// PLUG-110: the view follows its window's focus (revealFocus). A host that
// frees its window with the view still in it leaves nothing behind that a
// later focus could reach: the view, kept, works in another window.
inline void window_freed_with_the_view_in_it() {
    CONVOLVER_DIAGNOSTIC_VIEW* view = nil;
    // In a pool of its own: what AppKit autoreleases while the view is made
    // would keep it until the test ends.
    @autoreleasepool {
        view = [[CONVOLVER_DIAGNOSTIC_VIEW alloc] initWithFrame:NSZeroRect
            report:^std::optional<convolver::HostReport> {
              return convolver::HostReport{};
            }
            diagnostics:^NSString* {
              return @"";
            }
            settings:@[]
            bypass:nil
            loader:nil];
    }
    const auto open = [&] {
        NSWindow* made = [[NSWindow alloc] initWithContentRect:view.frame
                                                     styleMask:NSWindowStyleMaskTitled
                                                       backing:NSBackingStoreBuffered
                                                         defer:NO];
        made.releasedWhenClosed = NO;
        [made.contentView addSubview:view];
        [made makeFirstResponder:view.responseWorkspace.plot];
        return made;
    };
    __weak NSWindow* freed = nil;
    @autoreleasepool {
        NSWindow* first = open();
        freed = first;
        [first close];
        first = nil;
    }
    for (int i = 0; i < 40 && freed; ++i)
        @autoreleasepool {
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        }
    require(freed == nil, "the host's window was not freed with the view in it");
    @autoreleasepool {
        NSWindow* second = open();
        [second makeFirstResponder:nil];
        [view removeFromSuperview];
        [second makeFirstResponder:nil];
        [second close];
    }
    // And with the view, the window's alone.
    __weak NSView* gone = view;
    @autoreleasepool {
        NSWindow* last = open();
        view = nil;
        freed = last;
        [last close];
        last = nil;
    }
    for (int i = 0; i < 40 && (freed || gone); ++i)
        @autoreleasepool {
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.05, false);
        }
    require(freed == nil, "the window was not freed with its view");
    require(gone == nil, "the view was not freed with its window");
}
} // namespace convolver::test
