// SPDX-License-Identifier: GPL-2.0-or-later
// AU-6, VST3-11: the settings in Convolver's window (Gain, Gain mode, Mix, Latency,
// and since EDGE-14 those of Reverb and the box beside Latency), apart
// from the window's layout (AU-10, jrp's review of 1 November 2026). Each
// setting is a full control, because a host that shows the window shows it
// instead of its generic controls: a slider with its value typed beside it
// and its unit (Apple's generic view, Logic), or a menu with the time it
// adds (Logic's buffer size). This object builds those rows and handles
// everything the user does with them: dragging, Option-click reset, typing
// in a box and choosing from the menu. The window places the rows in its
// form and asks them to read the host's values on each refresh.
#pragma once
#import <AppKit/AppKit.h>

// Objective-C classes share one namespace per process, so the build names
// this class with Convolver's version, as it does the view.
#ifndef CONVOLVER_SETTING_ROWS
#error                                                                                             \
    "CONVOLVER_SETTING_ROWS names the setting rows' class; each format's CMakeLists.txt defines it."
#endif

namespace convolver {
struct HostWindowFacts;
}

NS_ASSUME_NONNULL_BEGIN

// A setting's current value (NAN when the plug-in cannot give it), and a
// change the user made, which the format passes to the host.
typedef double (^ConvolverSettingGetter)(void);
typedef void (^ConvolverSettingSetter)(double value);
// The start or end of one edit (VST3's beginEdit and endEdit), so a host
// records a drag as one gesture.
typedef void (^ConvolverSettingGesture)(void);
// Host parameter metadata and edit callbacks for one control in the window.
// Each format names this Objective-C class separately, like the view itself.
enum class ConvolverSettingKind {
    gain,
    gainMode,
    mix,
    latency,
    matchLoudness,
    width,
    reportFilterDelay,
    bypass
};
@interface CONVOLVER_SETTING : NSObject
@property(nonatomic) ConvolverSettingKind kind;
@property(readonly, nonatomic) NSString* name;
@property(readonly, nonatomic) NSString* unit;
@property(nonatomic) double minimum, maximum, initialValue;
@property(copy, nonatomic, nullable) NSArray<NSString*>* choices;
@property(copy, nonatomic) ConvolverSettingGetter readValue;
@property(copy, nonatomic) ConvolverSettingSetter writeValue;
@property(copy, nonatomic) ConvolverSettingGesture beginEdit, endEdit;
// PLUG-119, Gain mode's alone: Manual with the Gain it takes over, for a
// format whose Gain and mode reach the audio side separately. Without it the
// rows set Gain, then the mode, each an edit of its own.
@property(copy, nonatomic, nullable) ConvolverSettingSetter takeManualGain;
// EDGE-14, Match loudness' alone: the box ticked or cleared together with
// Manual at this Gain, so that no sound plays at one without the other.
@property(copy, nonatomic, nullable) void (^takeMatchedGain)(double gain, BOOL on);
@end

@interface CONVOLVER_SETTING_ROWS : NSObject
// `chosen` runs after the user chooses from a menu, so the window can read
// the report again (it says when a new Latency takes effect); and, PLUG-119,
// before Manual is acted on, so that it takes over the gain that plays now.
- (instancetype)initWithSettings:(NSArray<CONVOLVER_SETTING*>*)settings
                          chosen:(void (^)(void))chosen NS_DESIGNATED_INITIALIZER;
- (instancetype)init NS_UNAVAILABLE;
// Shows the settings as the host has them now (automation, its own
// controls), except the slider the user is dragging. The report supplies
// the latency note and identifies which mode calculated the displayed gain.
- (void)readSettings:(const convolver::HostWindowFacts&)report;
@property(nonatomic, readonly) BOOL gainPending;
// PLUG-50: whether setting `i` sits in another's row, which `rows` then holds
// at both indexes: Gain mode in Gain's, and Report filter's delay (EDGE-13) in
// Latency's. The window shows that row once.
- (BOOL)joinsRowBefore:(NSUInteger)i;
// EDGE-4: what the user is about to do ends a comparison, or its matching:
// the next reading says what that made of Gain (ManualGainNote::ending()).
- (void)endingComparison;
// Setting `i` back to its default, as Option-click on its slider does.
- (void)resetSetting:(NSUInteger)i;
// Ends an edit still open (a drag the window stopped seeing), as when the
// window closes.
- (void)endGesture;
// ROBUST-21: what was typed in every box is dropped unread, its field editor
// too, as when the window closes: leaving the box later would otherwise set
// it, perhaps once the host has disposed of the unit.
- (void)dropAllTyping;
// AppKit takes Escape even in an unchanged field. Let a VST3 host
// handle it before it gets as far as the field editor.
- (BOOL)leavesEscapeToHost:(NSEvent*)event focus:(NSView*)focus;
// Each setting's row, without its "Name:" label, in the settings' order
// (a joined setting's entry is the row it sits in).
@property(readonly, nonatomic) NSArray<NSView*>* rows;
// Each setting's slider or menu, and its value: an editable number field for
// a slider, the time it adds for the Latency menu, and for the Gain mode
// menu the note under the Gain row. The settings of Reverb and the box beside
// Latency are apart, below.
@property(readonly, nonatomic) NSArray<NSSlider*>* sliders;
@property(readonly, nonatomic) NSArray<NSPopUpButton*>* menus;
@property(readonly, nonatomic) NSArray<NSTextField*>* values;
// PLUG-110: the note under the Gain row (among `values`), always shown, so
// the window can give it a slot of fixed height; nil without Gain mode.
@property(readonly, nonatomic, nullable) NSTextField* gainNoteField;
// The note beside the Latency menu, for its slot the same; nil without
// Latency.
@property(readonly, nonatomic, nullable) NSTextField* latencyNoteField;
// EDGE-14, EDGE-26: what Reverb lays out: Match loudness' box, and Width's
// slider with its words and its value; nil where the format gave no such
// setting.
@property(readonly, nonatomic, nullable) NSButton* matchButton;
@property(readonly, nonatomic, nullable) NSTextField* matchNoteField; // What it does.
@property(readonly, nonatomic, nullable) NSStackView* widthRow;
@property(readonly, nonatomic, nullable) NSSlider* widthSlider;
@property(readonly, nonatomic, nullable) NSTextField* widthField;
// EDGE-13: the box at the end of the Latency row, and the line over that row
// that says why the filter's delay is not reported.
@property(readonly, nonatomic, nullable) NSButton* reportDelayButton;
@property(readonly, nonatomic, nullable) NSTextField* filterDelayNoteField;
@end

NS_ASSUME_NONNULL_END
