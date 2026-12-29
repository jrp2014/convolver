// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-20: the Speakers workspace of Convolver's window on macOS
// (docs/use/plugin-window.md). What it shows and what each action means come
// from the shared model (portable/outputs_view.hpp), so the Windows window
// shows the same words and does the same; this file lays it out in AppKit.
// Top to bottom: the summary with Clear Peaks; "Never play unfiltered sound"
// with Clear Solo and Reset All Alignment…; a list that scrolls, with a row
// for each output (a radio button that selects it, its Mute and Solo boxes,
// its level bar and two lines of words); the Adjust box for the selected
// output (Name, Polarity, Trim, Delay, Reset Alignment…); and a line in a
// slot of fixed height that says what to know now. It never calls the
// plug-in: what the user does goes to its `edit` block. The window's main
// thread only.
#pragma once
#include "outputs_view.hpp"
#import <AppKit/AppKit.h>
#include <cstddef>
#include <optional>

// Objective-C classes share one namespace per process, so the build names
// these with Convolver's format and version, as it does the window.
#ifndef CONVOLVER_OUTPUT_ROW
#error "CONVOLVER_OUTPUT_ROW names an output's row; each format's CMakeLists.txt defines it."
#endif
#ifndef CONVOLVER_OUTPUTS_WORKSPACE
#error                                                                                             \
    "CONVOLVER_OUTPUTS_WORKSPACE names the workspace's class; each format's CMakeLists.txt defines it."
#endif

NS_ASSUME_NONNULL_BEGIN

// Sends what the user did to the plug-in. The answer is why it changed
// nothing, or empty.
typedef convolver::Advice (^ConvolverOutputEdit)(const convolver::OutputEdit& edit);

// One output in the list.
@interface CONVOLVER_OUTPUT_ROW : NSView
@property(readonly, nonatomic) NSButton* selectButton;
@property(readonly, nonatomic) NSButton* muteButton;
@property(readonly, nonatomic) NSButton* soloButton;
@property(readonly, nonatomic) NSTextField* levelField;
@property(readonly, nonatomic) NSTextField* detailsField;
@end

@interface CONVOLVER_OUTPUTS_WORKSPACE : NSView <NSTextFieldDelegate>
// `wide`: the window's inner width.
- (instancetype)initWithWidth:(CGFloat)wide;
// Shows the report's outputs with the settings made here, the meters as they
// are now, and `output` selected. Returns whether the outputs themselves
// changed, so the window lays itself out again; a level or a setting changes
// in place. `open`: the workspace is shown (the rows of a hidden one wait).
- (BOOL)showFacts:(const convolver::HostWindowFacts&)facts
           meters:(const convolver::view::OutputMeterContent&)meters
             read:(const std::optional<convolver::HostMeters>&)read
         selected:(std::size_t)output
             open:(BOOL)open;
// What the user does here, for the window: an edit of the outputs, after
// which `changed` has the window read the report again; Clear Peaks; and
// another output selected, which the window keeps for Response too.
@property(copy, nonatomic, nullable) ConvolverOutputEdit edit;
@property(copy, nonatomic, nullable) void (^changed)(void);
@property(copy, nonatomic, nullable) void (^clearPeaks)(void);
@property(copy, nonatomic, nullable) void (^chosen)(std::size_t output);
// An edit made elsewhere in the window (the problems area's button), sent as
// one made here.
- (void)send:(const convolver::OutputEdit&)edit;
// The workspace's width as the window's changes; the list's height with
// every row in view, 0 without rows; and the height it has, as the window
// shares out its own (frame_layout()).
- (void)setWidth:(CGFloat)wide;
// EDGE-2: the least width all of it shows whole in, the column's it has beside
// Response; and whether it stands there, with a shorter Name.
@property(readonly, nonatomic) CGFloat leastWidth;
@property(nonatomic) BOOL beside;
@property(readonly, nonatomic) CGFloat naturalListHeight;
@property(nonatomic) CGFloat listHeight;
// Scrolls the selected row into view, as the workspace opens.
- (void)revealSelected;
// Forgets what was typed and not yet set, and closes a question unanswered,
// as when the window closes.
- (void)dropTyping;
- (void)stopAsking;
// As CONVOLVER_SETTING_ROWS: Escape in a box nothing was typed in is the
// host's.
- (BOOL)leavesEscapeToHost:(NSEvent*)event focus:(NSView*)focus;
// As shown: the outputs, and what the bar's button for this workspace says.
@property(readonly, nonatomic) std::optional<convolver::view::OutputsContent> content;
@property(readonly, nonatomic) convolver::view::SpeakersTab tab;
// What a user reads and presses, for the tests.
@property(readonly, nonatomic) NSTextField* summaryField;
@property(readonly, nonatomic) NSButton* clearPeaksButton;
@property(readonly, nonatomic) NSTextField* inputField; // The input's peak.
@property(readonly, nonatomic) NSButton* neverButton;
@property(readonly, nonatomic) NSButton* clearSoloButton;
@property(readonly, nonatomic) NSButton* resetAllButton;
@property(readonly, nonatomic) NSScrollView* list;
@property(readonly, nonatomic) NSArray<CONVOLVER_OUTPUT_ROW*>* rows;
@property(readonly, nonatomic) NSBox* adjustBox;
@property(readonly, nonatomic) NSTextField* adjustField;
@property(readonly, nonatomic) NSButton* resetButton;
@property(readonly, nonatomic) NSTextField* nameField;
@property(readonly, nonatomic) NSPopUpButton* polarityMenu;
@property(readonly, nonatomic) NSTextField* trimField;
@property(readonly, nonatomic) NSTextField* delayField;
@property(readonly, nonatomic) NSPopUpButton* delayUnitMenu;
@property(readonly, nonatomic) NSTextField* delayOtherField;
@property(readonly, nonatomic) NSTextField* lineField;
// The question asked now, a sheet on the window; nil while there is none.
@property(readonly, nonatomic, nullable) NSAlert* question;
@end

NS_ASSUME_NONNULL_END
