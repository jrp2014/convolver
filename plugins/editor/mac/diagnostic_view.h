// SPDX-License-Identifier: GPL-2.0-or-later
// AU-6, VST3-11, PLUG-76, PLUG-102: Convolver's window on macOS
// (docs/use/plugin-window.md), in the Option E layout (step 1 of the filter
// banks plan, docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#layout-and-sizes)
// with today's functionality. Top to bottom: Choose Filter, the filter's
// name, the Status and Bypass on one line; the problems area, which shows
// the report's problem whole with its fix or, with none, what the window
// has to say instead; the filter described, with the reload-watch note
// beside it; the workspace bar ("Show: Response · Speakers · Details",
// decision 24) and the workspace it chooses: Response, the filter's plot
// and what it shows (response_workspace.h, EDGE-2 step 7); Speakers, with each
// output's speaker, route and level and Clear Peaks, or Details, with Host
// and signal and the folded Technical details (the instance, file,
// software and log lines, Processing time, Copy Diagnostics and Show Log);
// then playback: Gain (led by the Gain mode menu), Mix and Latency, as
// before. A filter file can also be dropped on it, picked from the recent
// files, and reloaded, by hand or when it changes while the window is open
// (VST3-11). Native AppKit controls in stack views (auto layout), so screen
// readers, keyboard use, dark mode and text scaling come from the system;
// PLUG-110: the window keeps the size it is given, the top and playback
// at its edges and the workspace scrolling between them, and a meter
// refresh changes only Speakers' words. It reads and sets everything through blocks a
// format supplies (the Audio Unit's custom properties and parameters;
// VST3's edit controller), on the main thread, and never touches the
// processor or the audio thread
// (docs/archive/plans/2026-10-24-plugin-editor.md#threads). What it says
// about the filter and the audio comes from the shared report
// (portable/host_report) through the shared window model
// (portable/window_model), so every format's window shows the same; its
// control labels, hints and tooltips are its own. The Audio Unit (AU-6,
// its view factory) and VST3 on macOS (VST3-11, its editor) both show this
// view, each supplying the blocks.
#pragma once
#include "host_report.hpp"
#import "response_workspace.h"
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
// says what plays and why.
typedef BOOL (^ConvolverFileLoader)(NSString* path);
// PLUG-10: the playing processor's output meters (portable/host.hpp), or none
// while the host has the plug-in stopped; and the Clear Peaks action, which
// returns whether the plug-in took it (the Audio Unit cannot while a load
// holds it: the view asks again at each refresh until it can).
typedef std::optional<convolver::HostMeters> (^ConvolverMeterSource)(void);
typedef BOOL (^ConvolverMeterReset)(void);

@interface CONVOLVER_DIAGNOSTIC_VIEW : NSView
// `settings` (Gain, Mix and Latency, described in setting_rows.h) appear
// as rows of the form under the file buttons: a host that shows this window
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
// Setting `i` back to its default, as Option-click on its slider does.
- (void)resetSetting:(NSUInteger)i;
// What the window does once a second while it is open and Reload When the
// File Changes is ticked: compares the modification time and size of each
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
@property(readonly, nonatomic) NSImageView* statusSymbol;
@property(readonly, nonatomic) NSTextField* statusField;
// PLUG-102: the problems area under the top line, a box tinted by the
// problem's kind: its headline; then what plays and why, its Cause and Fix
// as labelled rows and its note, scrolling past most_text (DIAG-2's parts);
// and the button that carries out its fix (Choose File…, Copy
// Diagnostics), hidden when it has none. With no problem it shows the
// window's notice instead, in the information colour, and is hidden when
// there is neither. It changes only with the report.
@property(readonly, nonatomic) NSBox* problemsArea;
@property(readonly, nonatomic) NSTextField* problemHeadlineField;
@property(readonly, nonatomic) NSTextView* explanationView;
@property(readonly, nonatomic) NSButton* problemFixButton;
// The filter described ("2 in → 2 out · 48000 Hz · 1.37 s long", then its
// speakers), with the single-line watch note at the end of the same line.
@property(readonly, nonatomic) NSTextField* descriptionField;
@property(readonly, nonatomic) NSTextField* watchNoteField;
// The workspace bar: a segmented control after "Show:", Response, Speakers
// and Details (decision 24), and the three workspaces, one shown at a time.
// The window opens on Response; the workspace chosen is remembered for the
// library's session. Speakers' segment carries a warning symbol while
// samples have gone over full scale.
@property(readonly, nonatomic) NSSegmentedControl* workspaceBar;
@property(readonly, nonatomic) CONVOLVER_RESPONSE_WORKSPACE* responseWorkspace;
@property(readonly, nonatomic) NSView* speakersWorkspace;
@property(readonly, nonatomic) NSView* detailsWorkspace;
// Shows the bar's `segment`, as clicking it does.
- (void)showWorkspace:(NSInteger)segment;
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
// With none, a disabled item names the folder if known.
@property(readonly, nonatomic) NSPopUpButton* chooseButton;
@property(readonly, nonatomic) NSMenuItem* tryItem;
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
// In Details, Host and signal: one label and one value (value and note) per fact.
@property(readonly, nonatomic) NSArray<NSTextField*>* audioLabels;
@property(readonly, nonatomic) NSArray<NSTextField*>* audioValues;
// PLUG-10, PLUG-102: Speakers: the summary (the loudest peak and the
// samples over full scale, on one line), one row for each output (its
// speaker and level, then what feeds it), a slot of fixed height that says
// what the levels measure, or what to do once samples went over full
// scale, and Clear Peaks beside the summary.
@property(readonly, nonatomic) NSTextField* outputSummaryField;
@property(readonly, nonatomic) NSTextField* outputAdviceField;
@property(readonly, nonatomic) NSTextField* outputRowsField;
@property(readonly, nonatomic) NSButton* clearPeaksButton;
// In Details, the instance, file, software and log lines and their
// disclosure button, with Copy Diagnostics and Show Log on the same row.
@property(readonly, nonatomic) NSButton* referenceButton;
@property(readonly, nonatomic) NSTextField* referenceField;
@property(readonly, nonatomic) NSButton* diagnosticsButton;
@property(readonly, nonatomic) NSButton* logButton;
// The Bypass checkbox at the end of the top line, hidden when the format
// gave no `bypass`.
@property(readonly, nonatomic) NSButton* bypassButton;
// Where Copy Diagnostics puts its text: the general pasteboard, unless a test
// gives another.
@property(strong, nonatomic, nullable) NSPasteboard* pasteboard;
@end

NS_ASSUME_NONNULL_END
