// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-14, EDGE-26: the Reverb workspace of Convolver's window on macOS
// (docs/use/plugin-window.md), for what suits a reverb rather than a speaker's
// filter: Match loudness with what it does to the filter that plays, and under
// a line Width with why it does nothing, where it does. The setting rows
// (setting_rows.h) make the controls and carry out what the user does with
// them; this file lays them out, each note in a slot of fixed height, so
// nothing moves as a box is ticked. The window's main thread only.
#pragma once
#include "host_report.hpp"
#import "setting_rows.h"
#import <AppKit/AppKit.h>

// Objective-C classes share one namespace per process, so the build names
// this one with Convolver's format and version, as it does the window.
#ifndef CONVOLVER_REVERB_WORKSPACE
#error                                                                                             \
    "CONVOLVER_REVERB_WORKSPACE names the workspace's class; each format's CMakeLists.txt defines it."
#endif

NS_ASSUME_NONNULL_BEGIN

@interface CONVOLVER_REVERB_WORKSPACE : NSView
// `wide`: the window's inner width. The controls are the rows'.
- (instancetype)initWithWidth:(CGFloat)wide rows:(CONVOLVER_SETTING_ROWS*)rows;
// Shows what the report says of both, after the rows have read it. Returns
// whether a note needed more room than it had, so the window lays itself out
// again: only a file with a longer name than most does that.
- (BOOL)showReverb:(const convolver::HostReverb&)reverb;
// The workspace's width as the window's changes.
- (void)setWidth:(CGFloat)wide;
// What a user reads, for the tests: what follows for Gain, and the note under
// Width.
@property(readonly, nonatomic) NSTextField* matchAdviceField;
@property(readonly, nonatomic) NSTextField* widthNoteField;
@property(readonly, nonatomic) NSTextField* widthTitleField;
@end

NS_ASSUME_NONNULL_END
