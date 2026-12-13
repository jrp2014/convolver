// SPDX-License-Identifier: GPL-2.0-or-later
// AU-6, VST3-11, PLUG-76: Convolver's window on macOS (docs/use/plugin-window.md):
// the title line with Bypass at its end; the filter's file name as the heading,
// with the status beside it as a symbol and a word; under them the filter's
// own facts, then Choose Filter (PLUG-50) aligned with the filter's name with
// the reload-watch note beside it, and below Choose Filter any refused-file
// note and DIAG-2's message (the problem, in a box, what plays, its cause and
// the fix, a button that carries out the fix when the window can, and a note),
// shown only when there is something to say; a form with Gain (led by the Gain
// mode menu) and Mix (slider, typed value, unit; Option-click resets) and
// Latency (menu and the time it adds); the Audio facts in plain words; and the
// file, software and log lines folded away, with Copy Diagnostics and Show Log
// on their row. A filter file can also be dropped on it, picked from the recent
// files, and reloaded, by hand or when it
// changes while the window is open (VST3-11). Native AppKit controls in stack views
// (auto layout), so screen readers, keyboard use, dark mode and text scaling come from
// the system. It reads and sets everything through blocks a format supplies (the
// Audio Unit's custom properties and parameters; VST3's edit controller), on the main
// thread, and never touches the processor or the audio thread
// (docs/archive/plans/2026-10-24-plugin-editor.md#threads). Everything it says about
// the filter and the audio comes from the shared report (portable/host_report), so
// every format's window shows the same; its control labels, hints and tooltips are its
// own. The Audio Unit (AU-6, its view factory) and VST3 on macOS (VST3-11, its editor)
// both show this view, each supplying the blocks.
#pragma once
#include "host_report.hpp"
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
// while the host has the plug-in stopped; and the Reset Peaks action, which
// returns whether the plug-in took it (the Audio Unit cannot while a load
// holds it: the view asks again at each refresh until it can).
typedef std::optional<convolver::HostMeters> (^ConvolverMeterSource)(void);
typedef BOOL (^ConvolverMeterReset)(void);

@interface CONVOLVER_DIAGNOSTIC_VIEW : NSView
// `settings` (Gain, Mix and Latency, described in setting_rows.h) appear
// as rows of the form under the file buttons: a host that shows this window
// shows it instead of its generic controls. `bypass`, when a format gives
// it, is a Bypass checkbox at the end of the title line, for the format's own bypass. Its
// callbacks bracket each click so the host records it as one change.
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
// PLUG-10: where the Output section reads the meters, each refresh, and what
// its Reset Peaks button does. The section is hidden while `meterSource` is
// nil; a format sets both after init.
@property(copy, nonatomic, nullable) ConvolverMeterSource meterSource;
@property(copy, nonatomic, nullable) ConvolverMeterReset meterReset;
// Reset Peaks, as its button does: resets the meters and reads them again.
- (void)resetPeaks:(nullable id)sender;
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
@property(readonly, nonatomic) NSTextField* titleField;
// The heading: the filter's file name (the report's "filter name"), then
// the status's symbol and word at the end of the line; under it the facts
// (glanceValues), Choose Filter with watchNoteField beside it, and below
// Choose Filter the report's "filter note" (refusal) and message.
@property(readonly, nonatomic) NSTextField* filterNameField;
@property(readonly, nonatomic) NSImageView* statusSymbol;
@property(readonly, nonatomic) NSTextField* statusField;
@property(readonly, nonatomic) NSTextField* watchNoteField;
@property(readonly, nonatomic) NSTextField* filterNoteField;
// Under the name, the filter's own facts as labelled columns: the values for
// Sample rate, Channels, Length and Speakers, in that order (the report's
// "filter rate" and the rest). Hidden without a filter; Speakers only when
// the filter names them.
@property(readonly, nonatomic) NSArray<NSTextField*>* glanceValues;
// The report's problem (semibold) and what plays, then its cause and fix as
// labelled rows; empty and hidden while nothing needs saying.
@property(readonly, nonatomic) NSTextView* explanationView;
// The report's note, in its own row ("Note:"), hidden when there is none.
@property(readonly, nonatomic) NSTextField* noteField;
// PLUG-50, PLUG-76: under the facts, one Choose Filter pull-down (its first item
// is its title): Choose File…, Reload (named for the file, as "Reload
// room.cfg"), Auto-Reload While Window Is Open (ticked by default), then
// the recent files under a Recent Filters heading and Clear Recent Filters.
// PLUG-45: Try an Example, after Choose File…, a submenu of the examples in
// examplesFolder (view::try_entries()), hidden when it has none.
@property(readonly, nonatomic) NSPopUpButton* chooseButton;
@property(readonly, nonatomic) NSMenuItem* tryItem;
// The folder Try an Example lists: Examples in the resources of the bundle
// that holds this view's class (the VST3 plug-in or the Audio Unit). Set by
// tests; the menu reads it each time it opens (updateFilterMenu).
@property(copy, nonatomic, nullable) NSString* examplesFolder;
@property(readonly, nonatomic) NSMenuItem* reloadItem;
@property(readonly, nonatomic) NSMenuItem* watchItem;
// Each setting's slider or menu, and its value: an editable number field for
// a slider, the time it adds for the Latency menu, and for the Gain mode
// menu (which leads the Gain row, PLUG-50) the note under that row.
@property(readonly, nonatomic) NSArray<NSSlider*>* settingSliders;
@property(readonly, nonatomic) NSArray<NSPopUpButton*>* settingMenus;
@property(readonly, nonatomic) NSArray<NSTextField*>* settingValues;
// PLUG-23: under Mix, why it has no effect (the report's mix note); hidden
// while Mix applies. The Mix slider and its value are disabled meanwhile.
@property(readonly, nonatomic) NSTextField* mixNoteField;
// The Audio section: one label and one value (value and note) per fact.
@property(readonly, nonatomic) NSArray<NSTextField*>* audioLabels;
@property(readonly, nonatomic) NSArray<NSTextField*>* audioValues;
// PLUG-10: the Output section under the Audio facts: its summary (the
// loudest peak and the samples over full scale), the advice shown when
// samples went over, one line for each output, and Reset Peaks beside its
// heading.
@property(readonly, nonatomic) NSTextField* outputSummaryField;
@property(readonly, nonatomic) NSTextField* outputAdviceField;
@property(readonly, nonatomic) NSTextField* outputRowsField;
@property(readonly, nonatomic) NSButton* resetPeaksButton;
// The file, software and log lines and their disclosure button, with Copy
// Diagnostics and Show Log on the same row.
@property(readonly, nonatomic) NSButton* referenceButton;
@property(readonly, nonatomic) NSTextField* referenceField;
@property(readonly, nonatomic) NSButton* diagnosticsButton;
@property(readonly, nonatomic) NSButton* logButton;
// The Bypass checkbox, hidden when the format gave no `bypass`.
@property(readonly, nonatomic) NSButton* bypassButton;
// Where Copy Diagnostics puts its text: the general pasteboard, unless a test
// gives another.
@property(strong, nonatomic, nullable) NSPasteboard* pasteboard;
@end

NS_ASSUME_NONNULL_END
