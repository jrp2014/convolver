// SPDX-License-Identifier: GPL-2.0-or-later
#import "setting_rows.h"
#include "host_log.hpp"
#import "view_layout.h"
#include "window_model.hpp"
#include <cmath>

using namespace convolver::view;

namespace {
// PLUG-73: the sizes the Windows window shares (layout in window_model.hpp).
constexpr CGFloat value_field = layout::value_box; // A setting's typed value.
constexpr CGFloat unit_field = layout::unit_width;

bool plain_escape(NSEvent* event) {
    return event.type == NSEventTypeKeyDown &&
           !(event.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl |
                                    NSEventModifierFlagOption | NSEventModifierFlagShift)) &&
           [event.charactersIgnoringModifiers isEqualToString:@"\033"];
}
} // namespace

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
    case ConvolverSettingKind::bypass:
        return @(words::bypass);
    }
}
- (NSString*)unit {
    if (_kind == ConvolverSettingKind::gain)
        return @(words::gain_unit);
    if (_kind == ConvolverSettingKind::mix)
        return @(words::mix_unit);
    return @"";
}
@end

// The typed boxes tell the rows when the user first changes their text.
@interface CONVOLVER_SETTING_ROWS () <NSTextFieldDelegate>
@end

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
    NSUInteger joined_;     // PLUG-50: the Gain mode menu, in the row before it (or NSNotFound).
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
    edits_.emplace(SettingEdits::Host{[edited](std::size_t i) {
                                          ConvolverSettingGesture begin = edited[i].beginEdit;
                                          if (begin)
                                              begin();
                                      },
                                      [edited](std::size_t i) {
                                          ConvolverSettingGesture end = edited[i].endEdit;
                                          if (end)
                                              end();
                                      },
                                      [edited](std::size_t i, double value) {
                                          ConvolverSettingSetter set = edited[i].writeValue;
                                          if (set)
                                              set(value);
                                      }});
    dragging_ = -1;
    resetting_ = -1;
    joined_ = NSNotFound;
    NSMutableArray<NSView*>* rows = [NSMutableArray array];
    NSMutableArray<NSControl*>* controls = [NSMutableArray array];
    NSMutableArray<NSSlider*>* sliders = [NSMutableArray array];
    NSMutableArray<NSPopUpButton*>* menus = [NSMutableArray array];
    NSMutableArray<NSTextField*>* values = [NSMutableArray array];
    for (NSUInteger i = 0; i < settings_.count; ++i) {
        CONVOLVER_SETTING* setting = settings_[i];
        NSView* content = nil;
        NSControl* control = nil;
        NSTextField* value = nil;
        NSArray<NSString*>* choices = setting.choices;
        if (choices) {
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
                value = wrapping(body_font(), secondary_text(),
                                 layout::form_content - 12 - menu.fittingSize.width);
                if (setting.kind == ConvolverSettingKind::latency)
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
            [sliders addObject:slider];
            NSView* track = slider;
            if (setting.kind == ConvolverSettingKind::mix) {
                // Words under the ends (Mix: Dry and Wet, as reverbs label it).
                NSTextField* left = label([NSFont systemFontOfSize:10], secondary_text());
                NSTextField* right = label([NSFont systemFontOfSize:10], secondary_text());
                left.stringValue = @(words::dry);
                right.stringValue = @(words::wet);
                right.alignment = NSTextAlignmentRight;
                left.selectable = right.selectable = NO;
                NSStackView* ends =
                    stack(@[ left, right ], NSUserInterfaceLayoutOrientationHorizontal, 0);
                ends.distribution = NSStackViewDistributionEqualSpacing;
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
                unit_name.length ? [NSString stringWithFormat:@"%@ (%@)", setting.name, unit_name]
                                 : setting.name;
            value.toolTip = @(value_box_help); // PLUG-52.
            fixed_width(value, value_field);
            NSTextField* unit = label(body_font(), secondary_text());
            unit.stringValue = [setting.unit
                stringByTrimmingCharactersInSet:[NSCharacterSet whitespaceCharacterSet]];
            unit.selectable = NO;
            fixed_width(unit, unit_field);
            NSStackView* row =
                stack(@[ track, value, unit ], NSUserInterfaceLayoutOrientationHorizontal, 8);
            row.distribution = NSStackViewDistributionFill;
            content = row;
        }
        control.tag = static_cast<NSInteger>(i);
        control.accessibilityLabel = setting.name;
        NSString* name = setting.name;
        const char* utf8_name = name.length ? name.UTF8String : "";
        if (choices) {
            // PLUG-65: Gain mode's and Latency's, shared with the Windows window.
            const auto help = choice_help(utf8_name);
            if (!help.empty())
                control.toolTip = @(help.c_str());
        } else {
            // PLUG-52: what the slider does, then how to reset it.
            const auto help = slider_help(utf8_name, "Option-click");
            control.toolTip = help.empty() ? @"Option-click to reset." : @(help.c_str());
        }
        [rows addObject:content];
        [controls addObject:control];
        [values addObject:value];
    }
    controls_ = controls;
    _rows = rows;
    _sliders = sliders;
    _menus = menus;
    _values = values;
    return self;
}

- (BOOL)joinsRowBefore:(NSUInteger)i {
    return i == joined_;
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
                                          latencyNextStart_);
    return @(note.c_str());
}

// Shows `value` for setting `i`: in its typed field (unless the user is
// typing there) and as VoiceOver's value for the slider ("50% wet"). A menu
// shows its choice itself, with the time it adds beside it.
- (void)show:(double)value at:(NSUInteger)i {
    if ([controls_[i] isKindOfClass:[NSPopUpButton class]]) {
        auto* menu = static_cast<NSPopUpButton*>(controls_[i]);
        const auto index = static_cast<NSInteger>(std::lround(value));
        if (index >= 0 && index < menu.numberOfItems && menu.indexOfSelectedItem != index)
            [menu selectItemAtIndex:index];
        // PLUG-50: under the Gain row, what its box cannot say.
        if (i == joined_) {
            _values[i].stringValue = gainNote_ ? gainNote_ : @"";
            _values[i].accessibilityElement = _values[i].stringValue.length > 0;
        } else {
            _values[i].stringValue = [self latencyNote:menu];
        }
        return;
    }
    NSString* number = [self number:value of:settings_[i]];
    // Return commits the text but leaves the field editor focused. Protect
    // only an unfinished edit, and leave the selection alone on idle reads.
    NSTextField* field = _values[i];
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
    NSTextField* field = _values[i];
    if (field.currentEditor)
        [field abortEditing];
}

- (void)dropAllTyping {
    for (NSUInteger i = 0; i < _values.count; ++i)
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

// The user chose from a menu: the format passes the item's index to the host.
- (void)choiceMade:(NSPopUpButton*)menu {
    const auto i = static_cast<NSUInteger>(menu.tag);
    if (i >= settings_.count)
        return;
    [self set:static_cast<double>(menu.indexOfSelectedItem) at:i];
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
    if (i >= settings_.count)
        return;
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
    const NSInteger tag = static_cast<NSControl*>(note.object).tag;
    if (tag >= 0)
        edits_->typing(static_cast<NSUInteger>(tag));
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
    ConvolverSettingGetter get = settings_[i].readValue;
    const double value = get ? get() : NAN;
    if (std::isfinite(value))
        controls_[i].doubleValue = [self position:value at:i];
    [self show:[self sliderValue:i] at:i];
    [_values[i] selectText:nil];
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
    if (i >= settings_.count || ![controls_[i] isKindOfClass:[NSSlider class]])
        return;
    auto* slider = static_cast<NSSlider*>(controls_[i]);
    // A decimal comma reads as a point ("-6,5") and a unit typed after the
    // number ("-6 dB") is ignored, whatever the host's locale (the shared
    // window model, portable/window_model.hpp).
    const char* chars = value.stringValue.UTF8String;
    const auto typed =
        edits_->commit(i, chars ? chars : "", settings_[i].minimum, settings_[i].maximum);
    if (typed.outcome == SettingEdits::Typed::Outcome::refused) {
        NSBeep();
    } else if (typed.outcome == SettingEdits::Typed::Outcome::set) {
        slider.doubleValue = [self position:typed.value at:i];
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
    ConvolverSettingGetter mode = nil;
    if (joined_ != NSNotFound)
        mode = settings_[joined_].readValue;
    const double choice = mode ? mode() : NAN;
    const auto display = gain_display(choice, report.reported_gain_mode);
    _gainPending = display == GainDisplay::pending;
    gainNote_ = display == GainDisplay::automatic ? @(report.gain_note.c_str()) : @"";
    gainPlayed_ = _gainPending ? @"…" : @(report.gain_played.c_str());
    if (dragging_ >= 0 && [NSEvent pressedMouseButtons] == 0) {
        dragging_ = -1; // The drag ended without a final action.
        [self endGesture];
    }
    if (resetting_ >= 0 && [NSEvent pressedMouseButtons] == 0)
        resetting_ = -1; // So did the resetting click.
    for (NSUInteger i = 0; i < settings_.count; ++i) {
        const BOOL dragging = dragging_ == static_cast<NSInteger>(i);
        ConvolverSettingGetter get = settings_[i].readValue;
        const double value = i == joined_ ? choice : (get ? get() : NAN);
        if (std::isnan(value)) {
            edits_->drop_typing(i); // Disabling the box ends its editing unread.
            controls_[i].enabled = NO;
            _values[i].enabled = NO;
            _values[i].stringValue = @"";
            continue;
        }
        if (joined_ == i + 1 && display != GainDisplay::manual) {
            // Disable the slider, but keep the number at normal contrast.
            if (dragging)
                dragging_ = -1;
            edits_->hold(i);
            [self dropTyping:i]; // Its field editor too.
            controls_[i].enabled = NO;
            NSTextField* field = _values[i];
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
        controls_[i].enabled = YES;
        _values[i].enabled = YES;
        if (joined_ == i + 1 && !_values[i].editable) {
            _values[i].editable = YES;
            _values[i].toolTip = @(value_box_help);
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
