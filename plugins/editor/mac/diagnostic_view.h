// SPDX-License-Identifier: GPL-2.0-or-later
// The Audio Unit view factory and the VST3 editor share this AppKit
// view. Each supplies blocks that read the report and edit parameters on
// the main thread. The view never calls the processor or audio thread.
// See docs/archive/plans/2026-10-24-plugin-editor.md#threads.
//
// The shared window model supplies the content. The host sets the size,
// with a scrollable workspace between the header and playback controls.
#pragma once
#import "comparison_row.h"
#include "host_report.hpp"
#import "outputs_workspace.h"
#import "response_workspace.h"
#import "reverb_workspace.h"
#import "setting_rows.h"
#import <AppKit/AppKit.h>
#include <optional>

// Objective-C classes share one namespace per process, so the build names
// this class with Convolver's version (ConvolverDiagnosticView_0_6_0 in the
// Audio Unit, ConvolverVST3View_0_6_0 in VST3): two Convolver builds or
// formats in one host each keep their own window.
#ifndef CONVOLVER_DIAGNOSTIC_VIEW
#error "CONVOLVER_DIAGNOSTIC_VIEW names the view class; each format's CMakeLists.txt defines it."
#endif

NS_ASSUME_NONNULL_BEGIN

// The plug-in's report (portable/host_report.hpp: the Audio Unit decodes its
// report property with decode_report(), VST3 gives its controller's copy),
// or none when the plug-in cannot give it (PLUG-39 step 5).
typedef std::optional<convolver::HostReport> (^ConvolverReportSource)(void);
// diagnostics_text(), or nil.
typedef NSString* _Nullable (^ConvolverDiagnosticsSource)(void);
// Loads the filter file at `path` (a .cfg, a configuration list or a sound
// file); returns whether the plug-in accepted it. Either way the report then
// says what plays and why. `how`: whether the user chose it, to play or to
// compare with (EDGE-4), or Reload or Auto-Reload reads it again; or the next
// or previous filter in the folder of the one that plays, with an empty path,
// or the first or last in the folder at `path` (EDGE-19).
typedef BOOL (^ConvolverFileLoader)(NSString* path, convolver::FileLoad how);
// EDGE-4: does what the user did to the filters compared, answering why it
// did not, or empty.
typedef convolver::Advice (^ConvolverComparisonEdit)(const convolver::ComparisonEdit& edit);
// EDGE-20: writes the .cfg that plays to `path`, a new file, with the
// alignment set in Speakers in it; for an empty one, only finds out whether it
// could. Answers why not, or empty.
typedef convolver::Advice (^ConvolverAlignedCopy)(NSString* path);
// PLUG-10: the playing processor's output meters (portable/host.hpp), or none
// while the host has the plug-in stopped; and the Clear Peaks action, which
// returns whether the plug-in took it (the Audio Unit cannot while a load
// holds it: the view asks again at each refresh until it can).
typedef std::optional<convolver::HostMeters> (^ConvolverMeterSource)(void);
typedef BOOL (^ConvolverMeterReset)(void);

@interface CONVOLVER_DIAGNOSTIC_VIEW : NSView <NSTableViewDataSource, NSTableViewDelegate>
// `settings` (Gain, Mix and Latency, described in setting_rows.h) appear
// as rows of the form along the bottom of the window: a host that shows this window
// shows it instead of its generic controls. `bypass`, when a format gives
// it, is a Bypass checkbox at the end of the title line, for the format's own bypass. Its
// callbacks bracket each click so the host records it as one change. Without
// it (the Audio Unit) a ready filter's badge reads Loaded, not Active: the
// host's own bypass may never reach the plug-in.
- (instancetype)initWithFrame:(NSRect)frame
                       report:(ConvolverReportSource)report
                  diagnostics:(ConvolverDiagnosticsSource)diagnostics
                     settings:(NSArray<CONVOLVER_SETTING*>*)settings
                       bypass:(nullable CONVOLVER_SETTING*)bypass
                       loader:(nullable ConvolverFileLoader)loader;
// What Choose File… and a drop do with the file: loads it and rereads the
// report. Returns whether the plug-in accepted it.
- (BOOL)loadFile:(NSString*)path;
// Reads the report now.
- (void)refresh;
// PLUG-10: where Speakers reads the meters, each refresh, and what its
// Clear Peaks button does. Without `meterSource` it shows the outputs
// alone; a format sets both after init.
@property(copy, nonatomic, nullable) ConvolverMeterSource meterSource;
@property(copy, nonatomic, nullable) ConvolverMeterReset meterReset;
// EDGE-20: carries out what the user does to the outputs in Speakers, and
// answers why it did not; a format sets it after init.
@property(copy, nonatomic, nullable) ConvolverOutputEdit outputEdit;
// The Choose Filter menu's Save Aligned Copy…; a format sets it after init.
@property(copy, nonatomic, nullable) ConvolverAlignedCopy alignedCopy;
// EDGE-4: with it and a loader, the Choose Filter menu offers to compare the
// filter with another, and the window shows the two; a format sets it after init.
@property(copy, nonatomic, nullable) ConvolverComparisonEdit comparisonEdit;
// EDGE-2 step 7: where Response reads the analysis of the playing filter,
// at each refresh while it is shown, and what stops an analysis once it is
// not (another workspace, the window closing). Without `responseSource`
// Response says what will appear; a format sets both after init.
@property(copy, nonatomic, nullable) ConvolverResponseSource responseSource;
@property(copy, nonatomic, nullable) ConvolverResponseStop responseStop;
// Clear Peaks, as its button does: resets the meters and reads them again.
- (void)clearPeaks:(nullable id)sender;
// What the view does twice a second while it is in a window, which catches
// faults the audio thread signals without telling anyone: reads the report
// only while the window is on screen, so a host that keeps a closed or
// hidden window does not have it polled, and may dispose of the unit then.
// Returns whether it read.
- (BOOL)refreshIfShown;
// Choose File… in two steps, so the tests can drive it without a dialog:
// startChoosing records a request (and forgets any earlier one), and
// finishChoosing:URL: loads its file only while that request is still the
// pending one and the view is in a window. Closing the window, or the view
// leaving it, forgets the request and cancels its dialog: the host may then
// dispose of the unit while the dialog is still open. Returns whether the
// file was loaded.
- (NSUInteger)startChoosing;
- (BOOL)finishChoosing:(NSUInteger)request URL:(nullable NSURL*)url;
// EDGE-19: the same for everything chosen together. What the files leave open
// is asked first (choose_filter_files()), and NO is then returned.
- (BOOL)finishChoosing:(NSUInteger)request URLs:(NSArray<NSURL*>*)urls;
// What choosing or dropping `paths` does.
- (BOOL)takeFiles:(NSArray<NSString*>*)paths;
// The question asked about them, a sheet on the window while it is there.
@property(readonly, nonatomic, nullable) NSAlert* filesQuestion;
// The same for a file to compare with the filter that plays (EDGE-4).
- (NSUInteger)startComparing;
// EDGE-20: and for the aligned copy to save, which also asks whether to use
// it. Returns whether it was saved.
- (BOOL)finishSaving:(NSUInteger)request URL:(nullable NSURL*)url;
// What Save Aligned Copy… says: why it was not saved, or whether to use it.
@property(readonly, nonatomic, nullable) NSAlert* alignedMessage;
// What choosing the Choose Filter menu's comparison item called `title` does.
- (BOOL)chooseComparison:(NSString*)title;
// The question it asks, or the box for a name, a sheet on the window while it
// is there.
@property(readonly, nonatomic, nullable) NSAlert* comparisonQuestion;
@property(readonly, nonatomic, nullable) NSTextField* slotNameField;
// Setting `i` back to its default, as Option-click on its slider does.
- (void)resetSetting:(NSUInteger)i;
// What the window does once a second while it is open and Auto-Reload While
// Window Is Open is ticked: compares the modification time and size of each
// file the playing filter was read from (the report's "filter files") with
// those when it was loaded, and reloads the filter's file (its "filter
// path") once a change has stayed the same for one check, so a file still
// being written is not read half way. A missing file is not reloaded (the
// filter that plays stays). Returns whether it reloaded.
- (BOOL)checkForChanges;
// The baseline is read asynchronously. Tests wait for it before editing a watched file.
- (BOOL)fileWatchReady;
// Fills the Choose Filter menu's recent files from the recent-files list
// (portable/recent_files.hpp), leaving out files that are no longer there,
// as it does when it opens.
- (void)updateFilterMenu;
// Shows or hides the file, software and log lines, as their disclosure
// button does.
- (void)showReference:(BOOL)shown;
// What a user reads and presses, for the tests.
// Which instance this is ("Convolver 1.4.14, VST3 #1 in REAPER"), at the
// top of Details.
@property(readonly, nonatomic) NSTextField* titleField;
// The top line: Choose Filter, the filter's name (the report's "filter
// name", cut short in the middle, whole in its tooltip), the status's
// symbol and word, and Bypass.
@property(readonly, nonatomic) NSTextField* filterNameField;
// EDGE-19: Previous and Next, joined, after Choose Filter; dimmed, with the
// reason as their tooltip, while there is no folder to step through.
@property(readonly, nonatomic) NSSegmentedControl* stepButtons;
@property(readonly, nonatomic) NSImageView* statusSymbol;
@property(readonly, nonatomic) NSTextField* statusField;
// Below the description and workspace bar, show the report's problem
// and any available fix, or a window notice. Hide the box when both
// are absent.
@property(readonly, nonatomic) NSBox* problemsArea;
@property(readonly, nonatomic) NSTextField* problemHeadlineField;
@property(readonly, nonatomic) NSTextView* explanationView;
@property(readonly, nonatomic) NSButton* problemFixButton;
// PLUG-119: with nothing loaded, Try an Example beside the fix (Choose
// File…), both under the words: a pull-down of the examples in
// examplesFolder, filled as it opens.
@property(readonly, nonatomic) NSPopUpButton* exampleButton;
// EDGE-19: Choose File…, beside Step Through Them.
@property(readonly, nonatomic) NSButton* problemChooseButton;
// PLUG-118: "Copied" or "Copy failed" under the fix's copy button for copied_ms.
@property(readonly, nonatomic) NSTextField* problemFixCopiedField;
// EDGE-4: the two filters compared, over the description; hidden otherwise.
@property(readonly, nonatomic) CONVOLVER_COMPARISON_ROW* comparisonRow;
// The filter described ("2 in → 2 out · 48000 Hz · 1.37 s long", then its
// speakers), with the single-line watch note at the end of the same line. In
// their place for a while, what to know about the comparison (ComparisonNote).
@property(readonly, nonatomic) NSTextField* descriptionField;
@property(readonly, nonatomic) NSTextField* watchNoteField;
// The workspace bar: a segmented control after "Show:", Response, Speakers,
// Reverb and Details (decision 24, EDGE-14), and the four workspaces, one
// shown at a time.
// The window opens on Response; the workspace chosen is remembered for the
// library's session. Speakers' segment carries a warning sign while
// samples have gone over full scale, or a dot while an output is muted.
// EDGE-2: where the window has room for both, a box at the end of the bar's
// line puts Speakers in a column beside Response (shown_workspaces()); the bar
// then has Response, with that sign, and Details.
@property(readonly, nonatomic) NSSegmentedControl* workspaceBar;
@property(readonly, nonatomic) NSButton* besideButton;
@property(readonly, nonatomic) CONVOLVER_RESPONSE_WORKSPACE* responseWorkspace;
// PLUG-119: whether the workspace has more above and below what it shows,
// as the cues at its edges say; for the tests.
@property(readonly, nonatomic) BOOL moreAbove;
@property(readonly, nonatomic) BOOL moreBelow;
@property(readonly, nonatomic) CONVOLVER_OUTPUTS_WORKSPACE* speakersWorkspace;
@property(readonly, nonatomic) CONVOLVER_REVERB_WORKSPACE* reverbWorkspace;
@property(readonly, nonatomic) NSView* detailsWorkspace;
// Shows the workspace at `index` of workspaces, as clicking its segment does.
- (void)showWorkspace:(NSInteger)index;
// EDGE-2, PLUG-110 (the stable frame): a size the host gave the view other
// than its own: the user resized the window (`user`: remembered for the next
// window), or the host gave it this size. The view takes it, whatever it
// is, and lays itself out for it (frame_layout() in window_model.hpp); it
// never asks for another size, and nothing it shows changes its frame. An
// Audio Unit's host gives it by setting the view's frame.
- (void)takeSize:(NSSize)size user:(BOOL)user;
// The nearest size to `size` the view gives a host: its width from 560
// points, and at least the least height, measured from the controls at the
// system's text size and never from what shows (least_height()).
- (NSSize)sizeWithin:(NSSize)size;
// VST3-47: a key the host offers the view before using it as its own
// shortcut (IPlugView::onKeyDown, as REAPER does, which otherwise starts
// playback on Space): the control with the focus in this view gets
// `event`, as AppKit would have given it. YES if that control (or a view
// between it and this one) used it; NO, for the host to keep, if it went
// unused, if no control here has the focus, if the focus is in text no one
// types in (which takes every key), for Escape in an unchanged setting,
// or for a shortcut with Command or Control. A press passed on here is not given to the control
// again by a host that dispatches it as well.
- (BOOL)takeHostKey:(NSEvent*)event;
// The release of a key takeHostKey: kept, given to the control with the
// focus as the press was (a button acts on Space's release), and not
// again by a host that dispatches it as well.
- (BOOL)tookHostKeyUp:(NSEvent*)event;
// How many times the view has laid itself out, for the tests: a meter
// refresh must not.
@property(readonly, nonatomic) NSUInteger fitCount;
// PLUG-50, PLUG-76: Choose Filter, a pull-down (its first item is its title): Choose File…, Reload
// (named for the file, as "Reload room.cfg"), Auto-Reload While Window Is Open (ticked by default),
// then the recent files under a Recent Filters heading and Clear Recent Filters. PLUG-45: Try an
// Example, after Choose File…, a submenu of the examples in examplesFolder (view::try_entries()).
// With none, a disabled item names the folder if known (view::no_examples()).
@property(readonly, nonatomic) NSPopUpButton* chooseButton;
@property(readonly, nonatomic) NSMenuItem* tryItem;
// EDGE-19: Choose Folder of Rates…, Previous and Next Filter File, over it.
@property(readonly, nonatomic) NSMenuItem* folderItem;
@property(readonly, nonatomic) NSMenuItem* previousItem;
@property(readonly, nonatomic) NSMenuItem* nextItem;
// The folder Try an Example lists, resolved from this view's bundle
// (example_paths.hpp). Tests can override it. The menu reads it each time
// it opens (updateFilterMenu).
@property(copy, nonatomic, nullable) NSString* examplesFolder;
@property(readonly, nonatomic) NSMenuItem* reloadItem;
@property(readonly, nonatomic) NSMenuItem* watchItem;
// Each setting's slider or menu, and its value: an editable number field for
// a slider, the time it adds for the Latency menu, and for the Gain mode
// menu (which leads the Gain row, PLUG-50) the note under that row.
@property(readonly, nonatomic) NSArray<NSSlider*>* settingSliders;
@property(readonly, nonatomic) NSArray<NSPopUpButton*>* settingMenus;
@property(readonly, nonatomic) NSArray<NSTextField*>* settingValues;
// PLUG-23: under Mix, why it has no effect (the report's mix note); empty
// while Mix applies, in a slot of fixed height (PLUG-110). The Mix slider and its value are
// disabled meanwhile.
@property(readonly, nonatomic) NSTextField* mixNoteField;
// EDGE-14, EDGE-26, EDGE-13: the settings of Reverb and the box beside
// Latency, with every row's controls.
@property(readonly, nonatomic) CONVOLVER_SETTING_ROWS* settingRows;
// EDGE-19: in Details, a list's entries, or a folder of rates', with the line
// under them; hidden for a single filter.
@property(readonly, nonatomic) NSTableView* listTable;
@property(readonly, nonatomic) NSTextField* listNoteField;
// In Details, Host and signal: one label and one value (value and note) per fact.
@property(readonly, nonatomic) NSArray<NSTextField*>* audioLabels;
@property(readonly, nonatomic) NSArray<NSTextField*>* audioValues;
// In Details, the instance, file, software and log lines and their
// disclosure button, with Copy Diagnostics and Show Log on the same row.
@property(readonly, nonatomic) NSButton* referenceButton;
@property(readonly, nonatomic) NSTextField* referenceField;
@property(readonly, nonatomic) NSButton* diagnosticsButton;
// PLUG-118: "Copied" or "Copy failed" beside Copy Diagnostics for copied_ms.
@property(readonly, nonatomic) NSTextField* diagnosticsCopiedField;
@property(readonly, nonatomic) NSButton* logButton;
// The Bypass checkbox at the end of the top line, hidden when the format
// gave no `bypass`.
@property(readonly, nonatomic) NSButton* bypassButton;
// Where Copy Diagnostics puts its text: the general pasteboard, unless a test
// gives another.
@property(strong, nonatomic, nullable) NSPasteboard* pasteboard;
@end

NS_ASSUME_NONNULL_END
