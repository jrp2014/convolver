// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-4: the two filters compared, at the top of Convolver's window on macOS
// (docs/use/plugin-window.md), over the filter's description. What it shows
// and what each action means come from the shared model
// (portable/comparison_view.hpp), so the Windows window shows the same words
// and does the same; this file lays it out in AppKit: the question with Match
// levels and Match timing, then a side for each filter. A filter keeps its
// side: the one that plays shows as a status in an outline, the other as the
// button that plays it, each with a line of facts under it, and for two versions
// of a file a button of their own that keeps that one. From three filters on, a
// menu under the side that does not play chooses which of the others is there.
// During a blind comparison
// a row of buttons under the sides takes the place of the boxes. It never calls the
// plug-in: what the user does goes to its `edited` block. The window's main
// thread only.
#pragma once
#include "comparison_view.hpp"
#import <AppKit/AppKit.h>
#include <optional>

// Objective-C classes share one namespace per process, so the build names
// this one with Convolver's format and version, as it does the window.
#ifndef CONVOLVER_COMPARISON_ROW
#error                                                                                             \
    "CONVOLVER_COMPARISON_ROW names the comparison's class; each format's CMakeLists.txt defines it."
#endif

NS_ASSUME_NONNULL_BEGIN

@interface CONVOLVER_COMPARISON_ROW : NSView
// `wide`: the window's inner width.
- (instancetype)initWithWidth:(CGFloat)wide;
- (void)setWidth:(CGFloat)wide;
// Hidden while there are not two filters. The focus stays on the side it was
// on, whichever filter then plays, so a key pressed again switches back.
- (void)showContent:(const convolver::view::ComparisonContent&)content;
// Sends what the user did to the plug-in, after which the window shows what
// the report then says.
@property(copy, nonatomic, nullable) void (^edited)(const convolver::ComparisonEdit& edit);
// Start Blind Test, which the window can have to ask about first.
@property(copy, nonatomic, nullable) void (^blindStarts)(const convolver::ComparisonEdit& edit);
// As shown, and what a user reads and presses, for the tests: each side's
// button, hidden while its filter plays, the status shown in its place, the
// line under both, and, of two versions of a file, the button that keeps it.
// Its menu of the other filters is made as it opens (menuNeedsUpdate:).
@property(readonly, nonatomic) std::optional<convolver::view::ComparisonContent> content;
@property(readonly, nonatomic) NSTextField* questionField;
@property(readonly, nonatomic) NSButton* levelsButton;
@property(readonly, nonatomic) NSButton* timingButton;
@property(readonly, nonatomic) NSArray<NSButton*>* playButtons;
@property(readonly, nonatomic) NSArray<NSTextField*>* playingFields;
@property(readonly, nonatomic) NSArray<NSTextField*>* detailFields;
@property(readonly, nonatomic) NSArray<NSButton*>* keepButtons;
@property(readonly, nonatomic) NSArray<NSPopUpButton*>* withButtons;
@property(readonly, nonatomic) NSButton* blindButton;
@property(readonly, nonatomic) NSArray<NSButton*>* roundButtons;
@end

NS_ASSUME_NONNULL_END
