// SPDX-License-Identifier: GPL-2.0-or-later
// EDGE-2 step 7: the Response workspace of Convolver's window on macOS
// (docs/use/plugin-window.md), the default of "Show: Response · Speakers ·
// Details" (decision 24). What it shows comes from the shared model
// (portable/response_view.hpp), so the Windows window shows the same plot,
// words and figures; this file only lays it out in AppKit and draws it.
// Top to bottom (PLUG-119): View and Input, with Scale for Impulse or Show
// Bands for Decay, and the Plot options menu at the end of the line (Plot
// shows, Smoothing, Show Cursor, Show Paths, Copy Data; PLUG-111); the
// legend, whose radio buttons select the speaker; the plot (a native table
// for Routing); the cursor readout; the caption, while what is heard differs
// from the plot; the finding about the selected speaker with its Try line
// and the bass advisory; and ▸ More about this filter with, in Decay,
// ▸ Decay times by band beside it. The window's main thread only.
#pragma once
#include "response_view.hpp"
#import <Accessibility/Accessibility.h>
#import <AppKit/AppKit.h>
#include <optional>

// Objective-C classes share one namespace per process, so the build names
// these with Convolver's format and version, as it does the window.
#ifndef CONVOLVER_RESPONSE_PLOT
#error "CONVOLVER_RESPONSE_PLOT names the plot's class; each format's CMakeLists.txt defines it."
#endif
#ifndef CONVOLVER_RESPONSE_WORKSPACE
#error                                                                                             \
    "CONVOLVER_RESPONSE_WORKSPACE names the workspace's class; each format's CMakeLists.txt defines it."
#endif

NS_ASSUME_NONNULL_BEGIN

// The analysis of the playing filter (portable/response_worker.hpp):
// VST3 asks its controller, the Audio Unit decodes its response
// properties. Asking starts an analysis the filter does not have yet.
typedef convolver::ResponseAnalysis::Answer (^ConvolverResponseSource)(void);
// Stops an analysis that is running, when the workspace is no longer shown.
typedef void (^ConvolverResponseStop)(void);

// The plot: every panel of the content, with its grid, axes, curves (each
// in its colour and line pattern, labelled at its end), landmarks and the
// cursor; or the message in its place. VoiceOver reads its view and pair
// as its name, the summary as its value and the curves as an audio graph
// (its chart descriptor). Clicking a curve selects its speaker; focused,
// the keys move the cursor (plot_help).
@interface CONVOLVER_RESPONSE_PLOT : NSView <AXChart>
@property(nonatomic, strong, nullable) AXChartDescriptor* accessibilityChartDescriptor;
- (void)showContent:(const convolver::view::ResponseContent&)content;
// Show Cursor, as Plot options has it.
@property(nonatomic) BOOL showsCursor;
// Whether it is drawn: Show Cursor, or the plot focused.
@property(readonly, nonatomic) BOOL cursorShown;
// Where the cursor is, in the first panel's x units (Hz or seconds); NaN
// for the middle of the axis.
@property(nonatomic) double cursorX;
// The labels drawn under the plot: those with room (axis_label_places()).
@property(readonly, nonatomic) NSArray<NSString*>* axisLabels;
// The names beside the curves that end in an ellipsis, whole (PLUG-132).
@property(readonly, nonatomic) NSArray<NSString*>* cutNames;
// A click on a speaker's curve.
@property(copy, nonatomic, nullable) void (^selected)(std::size_t output);
// The cursor moved or was shown or hidden.
@property(copy, nonatomic, nullable) void (^cursorChanged)(void);
@end

@interface CONVOLVER_RESPONSE_WORKSPACE : NSView <NSTableViewDataSource, NSTableViewDelegate>
// `wide`: the window's inner width. Reads the remembered choices
// (response_preferences_path()).
- (instancetype)initWithWidth:(CGFloat)wide;
// Shows the analysis's answer, with the report (null without one) and the
// settings as the window's controls hold them (response_source()). Returns
// whether anything shown changed, so the window can fit its height.
- (BOOL)showAnswer:(const convolver::ResponseAnalysis::Answer&)answer
            report:(const convolver::HostReport* _Nullable)report
              gain:(double)gain
              mode:(double)mode
               mix:(double)mix;
// The output the user last chose here or in Speakers; set there, the next
// showAnswer: shows it.
@property(nonatomic) std::size_t output;
// The row of `output` was chosen in Speakers: with an Input that reaches it
// (input_reaching()).
- (void)speakerChosen:(std::size_t)output;
// `output` becomes the one shown here, as Speakers comes beside it
// (output_reached()).
- (void)takeOutputShown;
// A new filter keeps `output`, with an Input that reaches it.
@property(nonatomic) BOOL keepsOutput;
// Another speaker, or an Input that shows another, was chosen here.
@property(copy, nonatomic, nullable) void (^speakerChanged)(void);
// EDGE-2: Speakers beside Response, remembered with what is chosen here.
@property(nonatomic) BOOL speakersBeside;
// Something the user chose changed the workspace's height.
@property(copy, nonatomic, nullable) void (^heightChanged)(void);
// EDGE-2: the workspace's width, as the window's changes (the width made at
// is the smallest), and the plot's height (or the Routing table's), as the
// window shares out its height (frame_layout()).
- (void)setWidth:(CGFloat)wide;
@property(nonatomic) CGFloat plotHeight;
// PLUG-134: the least height the plot stands whole at (shortest_plot_height()).
@property(readonly, nonatomic) CGFloat shortestPlot;
// PLUG-136: the room left over the plot while all of it stands under the
// workspace's edge (FrameLayout::before_plot), and the words there.
@property(nonatomic) CGFloat beforePlot;
// The height of the cue those words stand clear of (FrameLayout::fade); set first.
@property(nonatomic) CGFloat fade;
@property(readonly, nonatomic) NSTextField* plotBelowField;
// PLUG-119: the height of the words on what is heard, for which the plot
// gives the room; 0 while they are not shown.
@property(readonly, nonatomic) CGFloat captionHeight;
// Where Copy Data puts its text: the general pasteboard unless a test
// gives another.
@property(strong, nonatomic) NSPasteboard* pasteboard;
// What a user reads and presses, for the tests.
@property(readonly, nonatomic) convolver::view::ResponseContent content;
@property(readonly, nonatomic) NSPopUpButton* viewMenu;
@property(readonly, nonatomic) NSPopUpButton* inputMenu;
@property(readonly, nonatomic) NSSegmentedControl* scaleControl;
@property(readonly, nonatomic) NSButton* bandsButton;
@property(readonly, nonatomic) NSArray<NSButton*>* legendButtons;
@property(readonly, nonatomic) CONVOLVER_RESPONSE_PLOT* plot;
@property(readonly, nonatomic) NSTableView* routingTable;
@property(readonly, nonatomic) NSTextField* cursorField;
// PLUG-111, PLUG-118: Plot options, a pull-down menu (its title stays Plot
// options), and its items: Plot shows' submenu holds Effective response and
// Filter only, Smoothing's the smoothings in smoothings order. Copy Data's
// answer shows at the end of the cursor readout's line, or beside the menu
// above the Routing table.
@property(readonly, nonatomic) NSPopUpButton* optionsMenu;
@property(readonly, nonatomic) NSTextField* dataCopiedField;
@property(readonly, nonatomic) NSMenuItem* showsItem;
@property(readonly, nonatomic) NSMenuItem* smoothingItem;
@property(readonly, nonatomic) NSMenuItem* cursorItem;
@property(readonly, nonatomic) NSMenuItem* differenceItem;
@property(readonly, nonatomic) NSMenuItem* pathsItem;
@property(readonly, nonatomic) NSMenuItem* dataCopyItem;
@property(readonly, nonatomic) NSTextField* captionField;
@property(readonly, nonatomic) NSTextField* headlineField;
@property(readonly, nonatomic) NSTextField* tryField;
@property(readonly, nonatomic) NSTextField* advisoryField;
@property(readonly, nonatomic) NSButton* moreButton;
@property(readonly, nonatomic) NSTextField* moreField;
@property(readonly, nonatomic) NSButton* decayButton;
@property(readonly, nonatomic) NSTextField* decayField;
// What the controls do, for the tests: the view menu's index (in
// response_views order), the legend's output, a disclosure; an item of
// Plot options, as the menu chooses it (nothing when it is greyed).
- (void)chooseView:(convolver::view::ResponseView)view;
- (void)chooseOutput:(std::size_t)output;
- (void)chooseOption:(NSMenuItem*)item;
- (void)copyData:(nullable id)sender;
@end

NS_ASSUME_NONNULL_END
