// SPDX-License-Identifier: GPL-2.0-or-later
// AU-6: the small AppKit helpers that Convolver's window and its setting
// rows (setting_rows.h) both lay out with: the fonts, labels and stack
// views of the usual macOS panel (diagnostic_view.mm explains the layout).
#pragma once
#include "window_model.hpp"
#import <AppKit/AppKit.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#ifndef CONVOLVER_FLIPPED_VIEW
#error                                                                                             \
    "CONVOLVER_FLIPPED_VIEW names the window's container class; each format's CMakeLists.txt defines it."
#endif
// PLUG-110: a container laid out from the top, the document of the window's
// scroll views, so what they hold starts at their top (diagnostic_view.mm).
@interface CONVOLVER_FLIPPED_VIEW : NSView
@end

namespace convolver::view {

// UTF-8 text from the shared window model as a string.
inline NSString* ns(const std::string& text) {
    NSString* value = [NSString stringWithUTF8String:text.c_str()];
    return value ? value : @"";
}

inline NSFont* body_font() {
    return [NSFont systemFontOfSize:[NSFont systemFontSize]];
}
inline NSFont* small_font() {
    return [NSFont systemFontOfSize:[NSFont smallSystemFontSize]];
}

// `colour` at `alpha`, worked out again for each appearance it is drawn in
// (PLUG-67, jrp's first-pass review of 0.18.27 to 0.18.34). The view is
// made before the host puts it in its window, whose appearance may differ
// from the system's (a dark host window on a light Mac), and the user may
// switch between Light and Dark while it is open. colorWithAlphaComponent:
// on a system colour is not documented to stay dynamic, so the colour is
// resolved in the appearance it is drawn in.
inline NSColor* with_alpha(NSColor* colour, CGFloat alpha) {
    return [NSColor colorWithName:nil
                  dynamicProvider:^NSColor*(NSAppearance* appearance) {
                    __block NSColor* resolved = nil;
                    [appearance performAsCurrentDrawingAppearance:^{
                      resolved = [[colour colorUsingColorSpace:[NSColorSpace sRGBColorSpace]]
                          colorWithAlphaComponent:alpha];
                    }];
                    return resolved ? resolved : [colour colorWithAlphaComponent:alpha];
                  }];
}

// PLUG-52 (jrp's look at the window, 26 November 2026): secondary text
// (captions, labels, notes) a little darker than secondaryLabelColor, which
// measured about 3.9:1 in Light mode against Apple's 4.5:1 for small text;
// still lighter than the values beside it. Follows Light and Dark, as the
// label colour does (with_alpha()). Dimmed controls keep
// secondaryLabelColor.
inline NSColor* secondary_text() {
    return with_alpha([NSColor labelColor], 0.7);
}

// PLUG-102 (jrp, 19 December 2026): the status colours, one for Light and
// one for Dark, each at least 4.5:1 against the window's background, so the
// symbols and the words drawn in them read in both (the system's own
// orange and green are near 2:1 on white). Red only for Load failed and a
// refused file; orange for Audio fault, Mismatch, Silent and samples over
// full scale; blue for a notice. The words and the symbols' shapes say the
// same without the colour.
inline NSColor* light_or_dark(NSColor* light, NSColor* dark) {
    return [NSColor colorWithName:nil
                  dynamicProvider:^NSColor*(NSAppearance* appearance) {
                    NSAppearanceName best = [appearance bestMatchFromAppearancesWithNames:@[
                        NSAppearanceNameAqua, NSAppearanceNameDarkAqua
                    ]];
                    return [best isEqualToString:NSAppearanceNameDarkAqua] ? dark : light;
                  }];
}
inline NSColor* failure_colour() {
    return light_or_dark([NSColor colorWithSRGBRed:0.80 green:0.00 blue:0.07 alpha:1],
                         [NSColor colorWithSRGBRed:1.00 green:0.45 blue:0.42 alpha:1]);
}
inline NSColor* warning_colour() {
    return light_or_dark([NSColor colorWithSRGBRed:0.75 green:0.19 blue:0.00 alpha:1],
                         [NSColor colorWithSRGBRed:1.00 green:0.62 blue:0.04 alpha:1]);
}
inline NSColor* positive_colour() {
    return light_or_dark([NSColor colorWithSRGBRed:0.11 green:0.45 blue:0.20 alpha:1],
                         [NSColor colorWithSRGBRed:0.19 green:0.86 blue:0.36 alpha:1]);
}
inline NSColor* notice_colour() {
    return light_or_dark([NSColor colorWithSRGBRed:0.00 green:0.25 blue:0.87 alpha:1],
                         [NSColor colorWithSRGBRed:0.35 green:0.67 blue:1.00 alpha:1]);
}

// A one-line label the user can select (to copy a value).
inline NSTextField* label(NSFont* font, NSColor* colour) {
    NSTextField* text = [NSTextField labelWithString:@""];
    text.font = font;
    text.textColor = colour;
    text.selectable = YES;
    text.lineBreakMode = NSLineBreakByTruncatingTail;
    text.translatesAutoresizingMaskIntoConstraints = NO;
    return text;
}
// A label that wraps within `wide` points.
inline NSTextField* wrapping(NSFont* font, NSColor* colour, CGFloat wide) {
    NSTextField* text = [NSTextField wrappingLabelWithString:@""];
    text.font = font;
    text.textColor = colour;
    text.selectable = YES;
    text.preferredMaxLayoutWidth = wide;
    text.translatesAutoresizingMaskIntoConstraints = NO;
    [text setContentCompressionResistancePriority:NSLayoutPriorityRequired
                                   forOrientation:NSLayoutConstraintOrientationVertical];
    return text;
}

// The height of the longest of `texts` in `field` at its width.
inline CGFloat tallest(NSTextField* field, const std::vector<std::string>& texts) {
    NSString* shown = field.stringValue;
    CGFloat most = 0;
    for (const auto& text : texts) {
        field.stringValue = ns(text);
        most = std::max(
            most, ceil([field.cell cellSizeForBounds:NSMakeRect(0, 0, field.preferredMaxLayoutWidth,
                                                                CGFLOAT_MAX)]
                           .height));
    }
    field.stringValue = shown;
    return most;
}

// Adds `part` to the end of `text`, with a paragraph style where one is given.
inline void append_text(NSMutableAttributedString* text, NSString* part, NSFont* font,
                        NSColor* colour, NSParagraphStyle* style = nil) {
    NSMutableDictionary* attributes =
        [@{NSFontAttributeName : font, NSForegroundColorAttributeName : colour} mutableCopy];
    if (style)
        attributes[NSParagraphStyleAttributeName] = style;
    [text appendAttributedString:[[NSAttributedString alloc] initWithString:part
                                                                 attributes:attributes]];
}

// Has VoiceOver say `words` once, about `view`.
inline void say(NSView* view, NSString* words, NSAccessibilityPriorityLevel priority) {
    NSAccessibilityPostNotificationWithUserInfo(
        view, NSAccessibilityAnnouncementRequestedNotification,
        @{NSAccessibilityAnnouncementKey : words,
          NSAccessibilityPriorityKey : @(priority)});
}

// Escape alone, pressed: it cancels what is typed in a box.
inline bool plain_escape(NSEvent* event) {
    return event.type == NSEventTypeKeyDown &&
           !(event.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl |
                                    NSEventModifierFlagOption | NSEventModifierFlagShift)) &&
           [event.charactersIgnoringModifiers isEqualToString:@"\033"];
}

// PLUG-138, PLUG-139: AppKit's accessibility tree holds a control's cell, not
// the view. An assistive program gets the view's label all the same, but the
// tree a program reads of its own window does not, and a view left out of the
// tree leaves its cell in it. So both are told.
inline void name_control(NSControl* control, NSString* name) {
    control.accessibilityLabel = name;
    control.cell.accessibilityLabel = name;
}
// A picture whose meaning the words beside it give: left out, or it is read by
// its symbol's name ("selected", for the tick of Playing).
inline void leave_out_picture(NSImageView* picture) {
    picture.accessibilityElement = NO;
    picture.cell.accessibilityElement = NO;
}

// A disclosure triangle, named for VoiceOver by the words beside it.
inline NSButton* disclosure(id target, SEL action, const char* name) {
    NSButton* triangle = [[NSButton alloc] initWithFrame:NSZeroRect];
    triangle.bezelStyle = NSBezelStyleDisclosure;
    [triangle setButtonType:NSButtonTypePushOnPushOff];
    triangle.title = @"";
    triangle.target = target;
    triangle.action = action;
    name_control(triangle, @(name));
    return triangle;
}

inline NSStackView* stack(NSArray<NSView*>* views, NSUserInterfaceLayoutOrientation orientation,
                          CGFloat spacing) {
    NSStackView* s = [NSStackView stackViewWithViews:views];
    s.orientation = orientation;
    s.spacing = spacing;
    s.alignment = orientation == NSUserInterfaceLayoutOrientationVertical
                      ? NSLayoutAttributeLeading
                      : NSLayoutAttributeCenterY;
    s.translatesAutoresizingMaskIntoConstraints = NO;
    return s;
}
inline void fixed_width(NSView* view, CGFloat wide) {
    view.translatesAutoresizingMaskIntoConstraints = NO;
    [view.widthAnchor constraintEqualToConstant:wide].active = YES;
}
// A view that takes the room its row leaves.
inline void stretches(NSView* view) {
    [view setContentHuggingPriority:1 forOrientation:NSLayoutConstraintOrientationHorizontal];
    [view setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow
                                   forOrientation:NSLayoutConstraintOrientationHorizontal];
}

// EDGE-2: the views and wrapping labels whose width is the window's (or a
// workspace's) width less a fixed amount, so a wider window widens each by
// as much. Prose (messages, notes, Technical details) and the settings'
// rows keep to a readable width instead (reading_width(), jrp's rule of 21
// December 2026). Each is given at the width the window was made at, its
// least; set() gives them another. An Objective-C object's member, so made
// by start().
class Widths {
  public:
    void start(CGFloat made) {
        made_ = now_ = made;
        // A line's average character: the lowercase letters of the body text.
        character_ =
            [@"abcdefghijklmnopqrstuvwxyz" sizeWithAttributes:@{NSFontAttributeName : body_font()}]
                .width /
            26;
    }
    // A width constraint for `view`, `wide` points at the width made.
    void view(NSView* view, CGFloat wide) {
        add(view, wide, false);
    }
    // The same for a view of prose, or a settings row.
    void prose(NSView* view, CGFloat wide) {
        add(view, wide, true);
    }
    // A wrapping label, as wide as it wraps at now (wrapping()).
    void text(NSTextField* field) {
        texts_.push_back({field, now_ - field.preferredMaxLayoutWidth, false});
    }
    // The same for a label of prose.
    void prose_text(NSTextField* field) {
        texts_.push_back({field, now_ - field.preferredMaxLayoutWidth, true});
        field.preferredMaxLayoutWidth = width(texts_.back());
    }
    // `view`, already here, to be `wide` points at the width made instead.
    void change(NSView* view, CGFloat wide) {
        for (auto& entry : constraints_)
            if (entry.item.firstItem == view) {
                entry.less = made_ - wide;
                entry.item.constant = width(entry);
            }
        for (auto& entry : texts_)
            if (entry.item == view) {
                entry.less = made_ - wide;
                entry.item.preferredMaxLayoutWidth = width(entry);
            }
    }
    void set(CGFloat now) {
        now_ = now;
        for (const auto& entry : constraints_)
            entry.item.constant = width(entry);
        for (const auto& entry : texts_)
            entry.item.preferredMaxLayoutWidth = width(entry);
    }
    CGFloat now() const {
        return now_;
    }
    // The readable width now (reading_width()): prose and the settings'
    // rows take it less their fixed amounts, so each fits in the one it is in.
    CGFloat reading() const {
        return reading_width(now_, extra(), character_);
    }
    // How much wider than made.
    CGFloat extra() const {
        return now_ - made_;
    }

  private:
    template <class Item> struct Entry {
        Item item;
        CGFloat less; // Than the width now.
        bool prose;
    };
    template <class Item> CGFloat width(const Entry<Item>& e) const {
        return (e.prose ? reading() : now_) - e.less;
    }
    void add(NSView* view, CGFloat wide, bool prose) {
        view.translatesAutoresizingMaskIntoConstraints = NO;
        NSLayoutConstraint* c = [view.widthAnchor constraintEqualToConstant:wide];
        constraints_.push_back({c, made_ - wide, prose});
        c.constant = width(constraints_.back());
        c.active = YES;
    }
    CGFloat made_ = 0, now_ = 0, character_ = 0;
    std::vector<Entry<NSLayoutConstraint*>> constraints_;
    std::vector<Entry<NSTextField*>> texts_;
};

} // namespace convolver::view
