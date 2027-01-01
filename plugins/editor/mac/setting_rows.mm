// SPDX-License-Identifier: GPL-2.0-or-later
#import "setting_rows.h"
#include "host_log.hpp"
#import "view_layout.h"
#include "window_model.hpp"
#include <cmath>

using namespace convolver::view;
using convolver::ManualGain;

@implementation CONVOLVER_SETTING
- (NSString*)name {
    switch (_kind) {
    case ConvolverSettingKind::gain:
        return @(words::gain);
    case ConvolverSettingKind::gainMode:
        return @(words::gain_mode);
    case ConvolverSettingKind::mix:
        return @(words::mix);
    case ConvolverSettingKind::latency:
        return @(words::latency);
    case ConvolverSettingKind::matchLoudness:
        return @(words::match_loudness);
    case ConvolverSettingKind::width:
        return @(words::width);
    case ConvolverSettingKind::reportFilterDelay:
        return @(words::report_filter_delay);
    case ConvolverSettingKind::bypass:
        return @(words::bypass);
    }
}
- (NSString*)unit {
    if (_kind == ConvolverSettingKind::gain)
        return @(words::gain_unit);
    if (_kind == ConvolverSettingKind::mix)
        return @(words::mix_unit);
    if (_kind == ConvolverSettingKind::width)
        return @(words::width_unit);
    return @"";
}
@end

// The typed boxes tell the rows when the user first changes their text.
@interface CONVOLVER_SETTING_ROWS () <NSTextFieldDelegate>
@end

namespace {
bool ticks(ConvolverSettingKind kind) {
    return kind == ConvolverSettingKind::matchLoudness ||
           kind == ConvolverSettingKind::reportFilterDelay;
}
// The words under a slider's ends, and at its middle if there is one.
NSStackView* words_under(NSArray<NSString*>* words) {
    NSMutableArray<NSView*>* labels = [NSMutableArray array];
    for (NSString* word in words) {
        NSTextField* text = label([NSFont systemFontOfSize:10], secondary_text());
        text.stringValue = word;
        text.selectable = NO;
        [labels addObject:text];
    }
    NSStackView* row = stack(labels, NSUserInterfaceLayoutOrientationHorizontal, 0);
    row.distribution = NSStackViewDistributionEqualSpacing;
    return row;
}
} // namespace

@implementation CONVOLVER_SETTING_ROWS {
    NSArray<CONVOLVER_SETTING*>* settings_;
    NSArray<NSControl*>* controls_; // Each setting's slider or menu, in settings_ order.
    void (^chosen_)(void);
    // PLUG-93: the open edit and the typed box, as the Windows window keeps them.
    std::optional<SettingEdits> edits_;
    NSInteger dragging_;    // The slider the user is dragging, or -1.
    NSInteger resetting_;   // PLUG-56: the slider an Option-click is resetting, or -1.
    int sampleRate_;        // The host's, for the Latency row; 0 before it starts.
    BOOL latencyWaits_;     // The chosen Latency is not in use yet.
    BOOL latencyNextStart_; // It is selected for the next start (AU-19).
    NSString* gainNote_;    // PLUG-50: what the Gain row's box cannot say (the gain note).
    NSString* gainPlayed_;  // PLUG-50: the gain Estimated or Clip-safe plays, for the box.
    convolver::ManualGainNote manualNote_; // PLUG-119.
    NSUInteger joined_; // PLUG-50: the Gain mode menu, in the row before it (or NSNotFound).
    // EDGE-14: what Match loudness adds, and EDGE-13: the delay the host is told.
    std::optional<double> filterDelayMs_;
    convolver::MatchGain matchGain_;
    NSArray<NSTextField*>* fields_; // Each setting's value or note, in settings_ order.
}

- (instancetype)initWithSettings:(NSArray<CONVOLVER_SETTING*>*)settings
                          chosen:(void (^)(void))chosen {
    self = [super init];
    if (!self)
        return nil;
    settings_ = [settings copy];
    chosen_ = [chosen copy];
    // The settings' own blocks, not self, so the rows hold no cycle.
    NSArray<CONVOLVER_SETTING*>* edited = settings_;
    edits_.emplace(
        SettingEdits::Host{[edited](std::size_t i) { edited[i].beginEdit(); },
                           [edited](std::size_t i) { edited[i].endEdit(); },
                           [edited](std::size_t i, double value) { edited[i].writeValue(value); }});
    dragging_ = -1;
    resetting_ = -1;
    joined_ = NSNotFound;
    NSMutableArray<NSView*>* rows = [NSMutableArray array];
    NSMutableArray<NSControl*>* controls = [NSMutableArray array];
    NSMutableArray<NSSlider*>* sliders = [NSMutableArray array];
    NSMutableArray<NSPopUpButton*>* menus = [NSMutableArray array];
    NSMutableArray<NSTextField*>* values = [NSMutableArray array];
    NSMutableArray<NSTextField*>* fields = [NSMutableArray array];
    for (NSUInteger i = 0; i < settings_.count; ++i) {
        CONVOLVER_SETTING* setting = settings_[i];
        NSView* content = nil;
        NSControl* control = nil;
        NSTextField* value = nil;
        NSArray<NSString*>* choices = setting.choices;
        if (ticks(setting.kind)) {
            NSButton* box = [NSButton checkboxWithTitle:setting.name
                                                 target:self
                                                 action:@selector(boxTicked:)];
            box.translatesAutoresizingMaskIntoConstraints = NO;
            [box setContentCompressionResistancePriority:NSLayoutPriorityRequired
                                          forOrientation:NSLayoutConstraintOrientationHorizontal];
            control = box;
            content = box;
            const BOOL match = setting.kind == ConvolverSettingKind::matchLoudness;
            value = wrapping(match ? body_font() : small_font(),
                             match ? [NSColor labelColor] : secondary_text(), layout::form_content);
            if (match) {
                box.font = [NSFont systemFontOfSize:[NSFont systemFontSize]
                                             weight:NSFontWeightSemibold];
                box.toolTip = @(match_loudness_help);
                _matchButton = box;
                _matchNoteField = value;
            } else {
                // EDGE-13: at the end of Latency's line, as small and quiet
                // as the rest of it (PLUG-119).
                box.controlSize = NSControlSizeSmall;
                box.attributedTitle = [[NSAttributedString alloc]
                    initWithString:setting.name
                        attributes:@{
                            NSFontAttributeName : small_font(),
                            NSForegroundColorAttributeName : secondary_text()
                        }];
                box.toolTip = @(report_filter_delay_help);
                if (_latencyNoteField) {
                    auto* row = static_cast<NSStackView*>(_latencyNoteField.superview);
                    [row addArrangedSubview:box];
                    _latencyNoteField.preferredMaxLayoutWidth -= 12 + ceil(box.fittingSize.width);
                    content = row;
                }
                _reportDelayButton = box;
                _filterDelayNoteField = value;
            }
        } else if (choices) {
            // A choice from a list (Gain mode, Latency): the item's index is the value.
            NSPopUpButton* menu = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
            [menu addItemsWithTitles:choices];
            menu.target = self;
            menu.action = @selector(choiceMade:);
            menu.translatesAutoresizingMaskIntoConstraints = NO;
            control = menu;
            [menus addObject:menu];
            auto* before = i > 0 && [controls.lastObject isKindOfClass:[NSSlider class]]
                               ? static_cast<NSStackView*>(rows.lastObject)
                               : nil;
            if (setting.kind == ConvolverSettingKind::gainMode && before) {
                // PLUG-50: the Gain mode menu leads the Gain row, so one row
                // says which gain plays and no "Gain mode:" label is cut
                // short (jrp's run of 0.18.10). What the box cannot say
                // goes under the row, in a slot the window keeps whether
                // or not there is a note and places there (PLUG-110), as
                // Mix's: the row alone, its label lines up with its menu.
                joined_ = i;
                [before insertArrangedSubview:menu atIndex:0];
                [before setCustomSpacing:8 afterView:menu];
                // The form's content width, as for the note under Mix.
                value = wrapping(small_font(), secondary_text(), layout::form_content);
                _gainNoteField = value;
                content = before;
            } else {
                // DIAG-28: the Latency note ("Adds 21.3 ms; applies when the
                // host next starts the plug-in") wraps beside the menu
                // rather than losing its end.
                // PLUG-119: Latency's line is small and quiet, its menu
                // without a border but as tall to click as the others.
                const BOOL quiet = setting.kind == ConvolverSettingKind::latency;
                if (quiet) {
                    const CGFloat high = ceil(menu.fittingSize.height);
                    menu.controlSize = NSControlSizeSmall;
                    menu.font = small_font();
                    menu.bordered = NO;
                    menu.contentTintColor = secondary_text();
                    [menu.heightAnchor constraintEqualToConstant:high].active = YES;
                }
                value = wrapping(quiet ? small_font() : body_font(), secondary_text(),
                                 layout::form_content - 12 - menu.fittingSize.width);
                if (quiet)
                    _latencyNoteField = value;
                stretches(value);
                NSStackView* row =
                    stack(@[ menu, value ], NSUserInterfaceLayoutOrientationHorizontal, 12);
                row.distribution = NSStackViewDistributionFill;
                content = row;
            }
        } else {
            // PLUG-52: Gain's slider runs from 0 to 1 along its taper
            // (gain_position()); the setting itself stays in decibels.
            const BOOL taper = setting.kind == ConvolverSettingKind::gain;
            NSSlider* slider = [NSSlider sliderWithValue:taper ? 0.0 : setting.minimum
                                                minValue:taper ? 0.0 : setting.minimum
                                                maxValue:taper ? 1.0 : setting.maximum
                                                  target:self
                                                  action:@selector(settingChanged:)];
            slider.continuous = YES;
            slider.translatesAutoresizingMaskIntoConstraints = NO;
            stretches(slider);
            control = slider;
            if (setting.kind == ConvolverSettingKind::width)
                _widthSlider = slider;
            else
                [sliders addObject:slider];
            NSView* track = slider;
            const BOOL width = setting.kind == ConvolverSettingKind::width;
            if (setting.kind == ConvolverSettingKind::mix || width) {
                // Words under the ends (Mix: Dry and Wet, as reverbs label it).
                // EDGE-26: Width's middle has a word and a mark of its own.
                NSStackView* ends =
                    words_under(width ? @[ @(words::mono), @(words::as_recorded), @(words::wide) ]
                                      : @[ @(words::dry), @(words::wet) ]);
                if (width) {
                    slider.numberOfTickMarks = 3;
                    slider.allowsTickMarkValuesOnly = NO;
                }
                NSStackView* column =
                    stack(@[ slider, ends ], NSUserInterfaceLayoutOrientationVertical, 0);
                [NSLayoutConstraint activateConstraints:@[
                    [slider.widthAnchor constraintEqualToAnchor:column.widthAnchor],
                    [ends.widthAnchor constraintEqualToAnchor:column.widthAnchor]
                ]];
                stretches(column);
                track = column;
            }
            // The value, typed: Return or leaving the field sets it.
            value = [NSTextField textFieldWithString:@""];
            value.font = [NSFont monospacedDigitSystemFontOfSize:[NSFont systemFontSize]
                                                          weight:NSFontWeightRegular];
            value.alignment = NSTextAlignmentRight;
            value.target = self;
            value.action = @selector(valueTyped:);
            value.cell.sendsActionOnEndEditing = YES;
            value.delegate = self; // Track typing and handle Escape.
            value.tag = static_cast<NSInteger>(i);
            // DIAG-30: not the slider's name alone, and with its unit, which
            // the field leaves to the label after it ("Gain (dB)").
            NSString* unit_name = [setting.unit
                stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
            value.accessibilityLabel =
                [NSString stringWithFormat:@"%@ (%@)", setting.name, unit_name];
            value.toolTip = @(value_box_help); // PLUG-52.
            fixed_width(value, layout::value_box);
            NSTextField* unit = label(body_font(), secondary_text());
            unit.stringValue = unit_name;
            unit.selectable = NO;
            fixed_width(unit, layout::unit_width);
            NSStackView* row =
                stack(@[ track, value, unit ], NSUserInterfaceLayoutOrientationHorizontal, 8);
            row.distribution = NSStackViewDistributionFill;
            content = row;
            if (setting.kind == ConvolverSettingKind::width) {
                _widthRow = row;
                _widthField = value;
            }
        }
        control.tag = static_cast<NSInteger>(i);
        control.accessibilityLabel = setting.name;
        // PLUG-65: what each menu does; PLUG-52: what each slider does, then
        // how to reset it. The Windows window shows the same words.
        const char* name = setting.name.UTF8String;
        if (!ticks(setting.kind)) {
            const auto help = choices ? choice_help(name) : slider_help(name, "Option-click");
            control.toolTip = @(help.c_str());
        }
        [rows addObject:content];
        [controls addObject:control];
        [fields addObject:value];
        if (!ticks(setting.kind) && setting.kind != ConvolverSettingKind::width)
            [values addObject:value];
    }
    fields_ = fields;
    controls_ = controls;
    _rows = rows;
    _sliders = sliders;
    _menus = menus;
    _values = values;
    return self;
}

- (BOOL)joinsRowBefore:(NSUInteger)i {
    return i == joined_ || (settings_[i].kind == ConvolverSettingKind::reportFilterDelay &&
                            _rows[i] == _latencyNoteField.superview);
}

// PLUG-52: where slider `i` sits for a setting's `value`, and the value at
// the slider's position: through Gain's taper, or the value itself.
- (double)position:(double)value at:(NSUInteger)i {
    return settings_[i].kind == ConvolverSettingKind::gain ? convolver::view::gain_position(value)
                                                           : value;
}
- (double)sliderValue:(NSUInteger)i {
    const double at = controls_[i].doubleValue;
    return settings_[i].kind == ConvolverSettingKind::gain ? convolver::view::gain_at_position(at)
                                                           : at;
}

// A setting's value as the window writes it ("-12", "50"): the same text as
// the report's settings and the log (convolver::setting_text).
- (NSString*)number:(double)value of:(CONVOLVER_SETTING*)setting {
    const auto text = convolver::setting_text(value, setting.minimum, setting.maximum);
    return @(text.c_str());
}

// The time a Latency choice adds at the host's rate ("Adds 5.3 ms"), and
// whether it is pending or applies at the next start. The Audio section does not repeat it
// (PLUG-22).
- (NSString*)latencyNote:(NSPopUpButton*)menu {
    const auto note = latency_choice_note(menu.indexOfSelectedItem, sampleRate_, latencyWaits_,
                                          latencyNextStart_, filterDelayMs_);
    return @(note.c_str());
}

// Shows `value` for setting `i`: in its typed field (unless the user is
// typing there) and as VoiceOver's value for the slider ("50% wet"). A menu
// shows its choice itself, with the time it adds beside it.
- (void)show:(double)value at:(NSUInteger)i {
    if (ticks(settings_[i].kind)) {
        static_cast<NSButton*>(controls_[i]).state =
            value >= 0.5 ? NSControlStateValueOn : NSControlStateValueOff;
        return;
    }
    if ([controls_[i] isKindOfClass:[NSPopUpButton class]]) {
        auto* menu = static_cast<NSPopUpButton*>(controls_[i]);
        const auto index = static_cast<NSInteger>(std::lround(value));
        if (index >= 0 && index < menu.numberOfItems && menu.indexOfSelectedItem != index)
            [menu selectItemAtIndex:index];
        // PLUG-50: under the Gain row, what its box cannot say.
        if (i == joined_) {
            fields_[i].stringValue = gainNote_ ? gainNote_ : @"";
            fields_[i].accessibilityElement = fields_[i].stringValue.length > 0;
        } else {
            fields_[i].stringValue = [self latencyNote:menu];
        }
        return;
    }
    NSString* number = [self number:value of:settings_[i]];
    // Return commits the text but leaves the field editor focused. Protect
    // only an unfinished edit, and leave the selection alone on idle reads.
    NSTextField* field = fields_[i];
    if (!field.currentEditor)
        edits_->drop_typing(i); // AppKit can abort the edit without sending the field's action.
    if (!edits_->typed(i) && ![field.stringValue isEqualToString:number])
        field.stringValue = number;
    controls_[i].accessibilityValueDescription = [number stringByAppendingString:settings_[i].unit];
}

- (void)endGesture {
    edits_->close();
}

- (void)dealloc {
    [self endGesture];
}

// Passes `value` for setting `i` to the host and shows it: inside the open
// edit of a drag, or as an edit of its own.
- (void)set:(double)value at:(NSUInteger)i {
    edits_->set(i, value);
    [self show:value at:i];
}

// The user moved or reset slider `i`: a value half typed in its own field
// is dropped, so that leaving the field later cannot put it back (jrp's
// GarageBand run of 1 November 2026: Option-click reset Gain, then leaving
// the field restored the typed -3.5). Typing in the other box stays.
- (void)dropTyping:(NSUInteger)i {
    edits_->drop_typing(i);
    NSTextField* field = fields_[i];
    if (field.currentEditor)
        [field abortEditing];
}

- (void)dropAllTyping {
    for (NSUInteger i = 0; i < fields_.count; ++i)
        [self dropTyping:i];
}

- (void)resetSetting:(NSUInteger)i {
    if (i >= settings_.count || ![controls_[i] isKindOfClass:[NSSlider class]])
        return;
    const double initial = settings_[i].initialValue;
    [self dropTyping:i]; // Its field editor too.
    controls_[i].doubleValue = [self position:initial at:i];
    edits_->reset(i, initial);
    [self show:initial at:i];
}

// PLUG-119: Manual chosen in the menu takes over the gain that played, or is
// refused where Manual cannot go as low. NO when there is no gain to take,
// and Manual is a choice like any other.
- (BOOL)chooseManual {
    if (chosen_)
        chosen_(); // Reads the report; the menu shows the old mode until the edit.
    const auto chosen = manualNote_.choose();
    if (chosen.gain_db) {
        [self endGesture];
        if (ConvolverSettingSetter take = settings_[joined_].takeManualGain) {
            take(*chosen.gain_db);
        } else {
            [self set:*chosen.gain_db at:joined_ - 1];
            [self set:0 at:joined_];
        }
    }
    return chosen.refused || chosen.gain_db;
}

// The user ticked or cleared a box. EDGE-14: Match loudness takes Gain and its
// mode with it (ManualGainNote::match_loudness()).
- (void)boxTicked:(NSButton*)box {
    const auto i = static_cast<NSUInteger>(box.tag);
    const BOOL on = box.state == NSControlStateValueOn;
    [self endGesture];
    ManualGain chosen;
    if (settings_[i].kind == ConvolverSettingKind::matchLoudness && joined_ != NSNotFound &&
        settings_[i].takeMatchedGain) {
        if (chosen_)
            chosen_(); // Reads the report; the box shows the old setting until the edit.
        chosen = manualNote_.match_loudness(matchGain_, on);
    }
    if (chosen.refused) {
        [self show:!on at:i];
    } else if (chosen.gain_db) {
        [self dropTyping:joined_ - 1]; // A Gain half typed is older than this one.
        settings_[i].takeMatchedGain(*chosen.gain_db, on);
        [self show:on at:i];
    } else {
        [self set:on at:i];
    }
    if (chosen_)
        chosen_();
}

- (void)endingComparison {
    manualNote_.ending();
}

// The user chose from a menu: the format passes the item's index to the host.
- (void)choiceMade:(NSPopUpButton*)menu {
    const auto i = static_cast<NSUInteger>(menu.tag);
    const auto choice = static_cast<double>(menu.indexOfSelectedItem);
    // The Gain mode it already had changes nothing, its note included.
    if (i == joined_ && settings_[i].readValue() == choice)
        return;
    if (!(i == joined_ && choice == 0 && [self chooseManual]))
        [self set:choice at:i];
    if (chosen_)
        chosen_();
}

// The user moved a slider: the format passes the value to the host. While
// the mouse drags this slider, reading leaves it where the user puts it.
// Option-click resets it to its default, as in Logic and Apple's generic
// view. PLUG-56 (jrp's review of 7bd024f): the click that went down with
// Option is a reset to its release, whatever Option does meanwhile: the
// default is set once, as one edit, and the knob stays at it however the
// mouse moves, as Windows' Ctrl-click does.
- (void)settingChanged:(NSSlider*)slider {
    const auto i = static_cast<NSUInteger>(slider.tag);
    NSEvent* event = NSApp.currentEvent;
    const NSEventType type = event.type;
    const BOOL mouse = type == NSEventTypeLeftMouseDown || type == NSEventTypeLeftMouseDragged ||
                       type == NSEventTypeLeftMouseUp;
    const BOOL option = (event.modifierFlags & NSEventModifierFlagOption) != 0;
    // Each click starts afresh: a reset whose mouse-up AppKit never delivered
    // must not swallow the next click.
    if (type == NSEventTypeLeftMouseDown)
        resetting_ = -1;
    // A click that goes down with Option resets. AppKit may send no action
    // as the mouse goes down on the knob itself, so the first action of a
    // click that is neither a reset nor a drag yet counts too.
    if (mouse && option &&
        (type == NSEventTypeLeftMouseDown ||
         (resetting_ != slider.tag && dragging_ != slider.tag))) {
        // An edit a drag left open (AppKit can end one with no final
        // action) is closed first, so the host never sees it still open.
        [self endGesture];
        resetting_ = type == NSEventTypeLeftMouseUp ? -1 : slider.tag;
        dragging_ = -1;
        [self resetSetting:i];
        return;
    }
    if (mouse && resetting_ == slider.tag) {
        // The rest of the resetting click: the knob goes back to the default.
        slider.doubleValue = [self position:settings_[i].initialValue at:i];
        if (type == NSEventTypeLeftMouseUp)
            resetting_ = -1;
        return;
    }
    resetting_ = -1;
    dragging_ =
        type == NSEventTypeLeftMouseDown || type == NSEventTypeLeftMouseDragged ? slider.tag : -1;
    // A drag is one edit, from the mouse going down to it coming up.
    if (mouse && type != NSEventTypeLeftMouseUp)
        edits_->begin(i);
    [self dropTyping:i];
    [self set:[self sliderValue:i] at:i];
    if (type == NSEventTypeLeftMouseUp && edits_->open(i))
        [self endGesture];
}

// AppKit sends this at the user's first change to a box's text, not when
// the box gets focus.
- (void)controlTextDidBeginEditing:(NSNotification*)note {
    edits_->typing(static_cast<NSUInteger>(static_cast<NSControl*>(note.object).tag));
}

// PLUG-115: a field editor treats Escape as completion even when there
// is no typing left to cancel. REAPER needs that key to close the chain.
- (BOOL)leavesEscapeToHost:(NSEvent*)event focus:(NSView*)focus {
    if (!plain_escape(event) || ![focus isKindOfClass:[NSTextField class]])
        return NO;
    auto* field = static_cast<NSTextField*>(focus);
    auto* editor = static_cast<NSTextView*>(field.currentEditor);
    const auto i = static_cast<NSUInteger>(field.tag);
    return field.delegate == self && i < settings_.count && editor && !editor.hasMarkedText &&
           !edits_->typed(i);
}

// Both native AU events and keys offered by a VST3 host reach this delegate.
// Abort the edit before restoring the number so focus loss cannot set it.
// Re-enter the field for a fresh edit, as after Return.
- (BOOL)control:(NSControl*)control textView:(NSTextView*)editor doCommandBySelector:(SEL)command {
    if ((command != @selector(complete:) && command != @selector(cancelOperation:)) ||
        !plain_escape(NSApp.currentEvent) || editor.hasMarkedText)
        return NO;
    const auto i = static_cast<NSUInteger>(control.tag);
    if (i >= settings_.count || !edits_->typed(i))
        return NO;
    [self dropTyping:i];
    // Automation may have moved the setting since the last refresh.
    const double value = settings_[i].readValue();
    if (std::isfinite(value))
        controls_[i].doubleValue = [self position:value at:i];
    [self show:[self sliderValue:i] at:i];
    [fields_[i] selectText:nil];
    return YES;
}

// Return or leaving a box: text the user changed sets the setting, within
// the slider's range, and text that is not a number beeps. A box left
// unchanged sets nothing, since its text may be rounded ("-6.5" for
// -6.46 dB) or older than a change the host made meanwhile (automation).
// Either way the box then shows the value as the window writes it.
- (void)valueTyped:(NSTextField*)value {
    if (!value.editable)
        return;
    const auto i = static_cast<NSUInteger>(value.tag);
    // A decimal comma reads as a point ("-6,5") and a unit typed after the
    // number ("-6 dB") is ignored, whatever the host's locale (the shared
    // window model, portable/window_model.hpp).
    const char* chars = value.stringValue.UTF8String;
    const auto typed =
        edits_->commit(i, chars ? chars : "", settings_[i].minimum, settings_[i].maximum);
    if (typed.outcome == SettingEdits::Typed::Outcome::refused) {
        NSBeep();
    } else if (typed.outcome == SettingEdits::Typed::Outcome::set) {
        controls_[i].doubleValue = [self position:typed.value at:i];
        [self show:typed.value at:i];
    }
    value.stringValue = [self number:[self sliderValue:i] of:settings_[i]];
}

// A drag ends when no mouse button is down (jrp's review: a button held
// anywhere else must not freeze the sliders).
- (void)readSettings:(const convolver::HostWindowFacts&)report {
    sampleRate_ = report.sample_rate;
    latencyWaits_ = report.latency_waits;
    latencyNextStart_ = report.latency_next_start;
    matchGain_ = report.reverb.match_gain;
    _matchNoteField.stringValue = ns(report.reverb.match);
    filterDelayMs_ = report.reverb.delay_ms;
    if (_filterDelayNoteField) {
        _filterDelayNoteField.stringValue = ns(report.reverb.delay_note);
        _filterDelayNoteField.accessibilityElement = !report.reverb.delay_note.empty();
    }
    const double choice = joined_ != NSNotFound ? settings_[joined_].readValue() : NAN;
    const auto display = gain_display(choice, report.reported_gain_mode);
    _gainPending = display == GainDisplay::pending;
    if (joined_ != NSNotFound)
        manualNote_.read(report.filter_request, report.reported_gain_mode, report.manual_gain_db,
                         choice, settings_[joined_ - 1].readValue(),
                         _matchButton &&
                             settings_[static_cast<NSUInteger>(_matchButton.tag)].readValue() >=
                                 0.5);
    gainNote_ = !manualNote_.text().empty() ? @(manualNote_.text().c_str())
                // EDGE-14: in Manual, what Match loudness adds first.
                : display == GainDisplay::automatic ||
                        (display == GainDisplay::manual &&
                         report.reported_gain_mode == convolver::GainMode::set)
                    ? @(report.gain_note.c_str())
                    : @"";
    gainPlayed_ = _gainPending ? @"…" : @(report.gain_played.c_str());
    if (dragging_ >= 0 && [NSEvent pressedMouseButtons] == 0) {
        dragging_ = -1; // The drag ended without a final action.
        [self endGesture];
    }
    if (resetting_ >= 0 && [NSEvent pressedMouseButtons] == 0)
        resetting_ = -1; // So did the resetting click.
    for (NSUInteger i = 0; i < settings_.count; ++i) {
        const BOOL dragging = dragging_ == static_cast<NSInteger>(i);
        const double value = i == joined_ ? choice : settings_[i].readValue();
        if (std::isnan(value)) {
            edits_->drop_typing(i); // Disabling the box ends its editing unread.
            controls_[i].enabled = NO;
            fields_[i].enabled = NO;
            fields_[i].stringValue = @"";
            continue;
        }
        if (joined_ == i + 1 && display != GainDisplay::manual) {
            // Disable the slider, but keep the number at normal contrast.
            if (dragging)
                dragging_ = -1;
            edits_->hold(i);
            [self dropTyping:i]; // Its field editor too.
            controls_[i].enabled = NO;
            NSTextField* field = fields_[i];
            field.editable = NO;
            field.selectable = NO;
            field.enabled = gainPlayed_.length > 0;
            field.textColor = NSColor.textColor;
            field.toolTip = _gainPending ? @(pending_gain_help) : @(automatic_gain_help);
            field.stringValue = gainPlayed_;
            if (!_gainPending && report.gain_played_db)
                controls_[i].doubleValue = [self position:*report.gain_played_db at:i];
            controls_[i].accessibilityValueDescription =
                _gainPending         ? @(pending_gain_help)
                : gainPlayed_.length ? [gainPlayed_ stringByAppendingString:settings_[i].unit]
                                     : gainNote_;
            continue;
        }
        // EDGE-26: Width is grey while it does nothing; Reverb says why.
        const BOOL applies =
            settings_[i].kind != ConvolverSettingKind::width || report.reverb.width_note.empty();
        controls_[i].enabled = applies;
        fields_[i].enabled = applies;
        if (ticks(settings_[i].kind)) {
            [self show:value at:i];
            continue;
        }
        if (joined_ == i + 1 && !fields_[i].editable) {
            fields_[i].editable = YES;
            fields_[i].toolTip = @(value_box_help);
        }
        if ([controls_[i] isKindOfClass:[NSPopUpButton class]]) {
            [self show:value at:i];
            continue;
        }
        if (!dragging && controls_[i].doubleValue != [self position:value at:i])
            controls_[i].doubleValue = [self position:value at:i];
        [self show:(dragging ? [self sliderValue:i] : value) at:i];
    }
}

@end
