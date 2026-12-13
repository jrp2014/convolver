// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-101, step 0 of the filter banks plan
// (docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#the-window):
// lays out jrp's Option E window with AppKit's own controls at their system
// sizes, for each mock-up in option_e_content.hpp, and reports
//
// - the height each window needs with the plot at its least (110 points of
//   curves), against its target, and how that height splits between the
//   regions that stay in view (the top and playback) and the middle that
//   would scroll;
// - each row's natural width against the width the window gives it, so a
//   row that would be cut off or squeezed is named;
// - every control's accessible role and name as the accessibility API
//   reads it, any control without a name of its own, and what Tab reaches;
// - the contrast of the window's text, outlines and curves in Light and
//   Dark against WCAG 2.2's minimums.
//
// It draws each window in Light and Dark to PNG files, and exits with 1
// when a mock-up meant to fit does not. A design tool, not a test of the
// plug-in: nothing here is Convolver's window. Build and run
// (docs/develop/plugin-testing.md#option-e-sizing-probe):
//
//   clang++ -std=c++20 -fobjc-arc -framework AppKit tests/design/option_e_probe.mm \
//     -o option_e_probe && ./option_e_probe option-e
#include "option_e_content.hpp"
#import <AppKit/AppKit.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace e = option_e;

namespace {

// UTF-8 as an NSString. stringWithFormat's %s reads the system's C
// encoding, not UTF-8, so every string here goes through %@.
NSString* ns(const char* text) {
    return text ? [NSString stringWithUTF8String:text] : @"";
}
NSString* ns(const std::string& text) {
    return ns(text.c_str());
}

// The window's own helpers, repeated here so that the probe stands alone:
// the fonts, labels and stacks of the usual macOS panel.
NSFont* body_font() {
    return [NSFont systemFontOfSize:[NSFont systemFontSize]];
}
NSFont* small_font() {
    return [NSFont systemFontOfSize:[NSFont smallSystemFontSize]];
}
NSFont* semibold(CGFloat size) {
    return [NSFont systemFontOfSize:size weight:NSFontWeightSemibold];
}
NSFont* tabular(NSFont* font) {
    return [NSFont monospacedDigitSystemFontOfSize:font.pointSize weight:NSFontWeightRegular];
}
// `colour` at `alpha`, resolved in each appearance it is drawn in.
NSColor* with_alpha(NSColor* colour, CGFloat alpha) {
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
// Secondary text, as the window draws it: the label colour at 70%.
NSColor* secondary_text() {
    return with_alpha([NSColor labelColor], 0.7);
}
// `colour` mixed with black by `fraction` in Light, as itself in Dark: a
// curve colour dark enough to keep 3:1 on the plot's white.
NSColor* darker_in_light(NSColor* colour, CGFloat fraction) {
    return [NSColor colorWithName:nil
                  dynamicProvider:^NSColor*(NSAppearance* appearance) {
                    __block NSColor* resolved = nil;
                    [appearance performAsCurrentDrawingAppearance:^{
                      NSColor* srgb = [colour colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
                      const bool dark = [[appearance bestMatchFromAppearancesWithNames:@[
                          NSAppearanceNameAqua, NSAppearanceNameDarkAqua
                      ]] isEqualToString:NSAppearanceNameDarkAqua];
                      resolved = dark ? srgb
                                      : [srgb blendedColorWithFraction:fraction
                                                               ofColor:[NSColor blackColor]];
                    }];
                    return resolved ? resolved : colour;
                  }];
}
NSTextField* text(NSString* words, NSFont* font, NSColor* colour) {
    NSTextField* field = [NSTextField labelWithString:words];
    field.font = font;
    field.textColor = colour;
    field.selectable = YES;
    field.lineBreakMode = NSLineBreakByTruncatingTail;
    field.translatesAutoresizingMaskIntoConstraints = NO;
    return field;
}
NSTextField* text(const char* words, NSFont* font, NSColor* colour) {
    return text(ns(words), font, colour);
}
NSTextField* wrapped(const char* words, NSFont* font, NSColor* colour, CGFloat wide) {
    NSTextField* field = [NSTextField wrappingLabelWithString:ns(words)];
    field.font = font;
    field.textColor = colour;
    field.selectable = YES;
    field.preferredMaxLayoutWidth = wide;
    field.translatesAutoresizingMaskIntoConstraints = NO;
    [field setContentCompressionResistancePriority:NSLayoutPriorityRequired
                                    forOrientation:NSLayoutConstraintOrientationVertical];
    return field;
}
NSStackView* stack(NSArray<NSView*>* views, NSUserInterfaceLayoutOrientation orientation,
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
NSStackView* column(NSArray<NSView*>* views, CGFloat spacing) {
    return stack(views, NSUserInterfaceLayoutOrientationVertical, spacing);
}
// A row that keeps to its content's width unless a constraint widens it.
NSStackView* row(NSArray<NSView*>* views, CGFloat spacing) {
    NSStackView* line = stack(views, NSUserInterfaceLayoutOrientationHorizontal, spacing);
    [line setHuggingPriority:NSLayoutPriorityDefaultHigh
              forOrientation:NSLayoutConstraintOrientationHorizontal];
    return line;
}
void fixed_width(NSView* view, CGFloat wide) {
    view.translatesAutoresizingMaskIntoConstraints = NO;
    [view.widthAnchor constraintEqualToConstant:wide].active = YES;
}
// A view that takes the room its row leaves.
void stretches(NSView* view) {
    [view setContentHuggingPriority:1 forOrientation:NSLayoutConstraintOrientationHorizontal];
    [view setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow
                                   forOrientation:NSLayoutConstraintOrientationHorizontal];
}
// A view that is never wider than `most` and gives way (truncating its
// words) before its row overflows.
// Views that a row squeezes before it overflows, each with the least width
// it keeps: a truncating name or menu shows its start (or both ends) with
// an ellipsis. A row's width check counts them at that least width.
std::vector<std::pair<NSView*, CGFloat>> squeezable;
void squeezes(NSView* view, CGFloat least) {
    squeezable.emplace_back(view, least);
}
void yields(NSView* view, CGFloat most) {
    [view setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow - 1
                                   forOrientation:NSLayoutConstraintOrientationHorizontal];
    [view.widthAnchor constraintLessThanOrEqualToConstant:most].active = YES;
}
NSView* spacer() {
    NSView* view = [[NSView alloc] init];
    view.translatesAutoresizingMaskIntoConstraints = NO;
    stretches(view);
    return view;
}
NSImageView* symbol(NSString* name, NSColor* tint, NSString* spoken) {
    NSImageView* image =
        [NSImageView imageViewWithImage:[NSImage imageWithSystemSymbolName:name
                                                  accessibilityDescription:spoken]];
    image.contentTintColor = tint;
    image.translatesAutoresizingMaskIntoConstraints = NO;
    if (!spoken)
        image.accessibilityElement = NO;
    return image;
}

// A menu showing `title`, holding `items` too: a menu is as wide as its
// widest item, so the probe lists what the real menu lists.
NSPopUpButton* menu(NSString* title, NSString* spoken, NSArray<NSString*>* items = @[]) {
    NSPopUpButton* button = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
    [button addItemsWithTitles:items];
    if (![button itemWithTitle:title])
        [button addItemWithTitle:title];
    [button selectItemWithTitle:title];
    button.translatesAutoresizingMaskIntoConstraints = NO;
    button.accessibilityLabel = spoken;
    return button;
}
NSPopUpButton* menu(const char* title, NSString* spoken, NSArray<NSString*>* items = @[]) {
    return menu(ns(title), spoken, items);
}
// A pull-down menu: its first item is its title.
NSPopUpButton* pull_down(const char* title, NSString* spoken, NSArray<NSString*>* items) {
    NSPopUpButton* button = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:YES];
    [button addItemWithTitle:ns(title)];
    [button addItemsWithTitles:items];
    button.translatesAutoresizingMaskIntoConstraints = NO;
    button.accessibilityLabel = spoken;
    return button;
}
// What today's menus list (host.hpp's gain_mode_label() and
// host_latencies), and the plan's other choices.
NSArray<NSString*>* gain_modes() {
    return @[ @"Manual", @"Auto (Estimated)", @"Clip-safe (Static)" ];
}
NSArray<NSString*>* latencies() {
    return @[
        @"0 frames", @"64 frames", @"128 frames", @"256 frames", @"512 frames", @"1024 frames",
        @"2048 frames", @"4096 frames"
    ];
}
NSString* speaker_title(const e::Speaker& sp) {
    return [NSString stringWithFormat:@"%@ · %@", ns(sp.name), ns(sp.output)];
}
NSArray<NSString*>* speaker_names(const e::Scenario& s) {
    NSMutableArray<NSString*>* all = [NSMutableArray array];
    for (const e::Speaker& sp : s.speaker_list)
        [all addObject:speaker_title(sp)];
    return all;
}
NSButton* check(const char* title, bool on, NSString* spoken = nil) {
    NSButton* button = [NSButton checkboxWithTitle:ns(title) target:nil action:nil];
    button.state = on ? NSControlStateValueOn : NSControlStateValueOff;
    button.translatesAutoresizingMaskIntoConstraints = NO;
    if (spoken)
        button.accessibilityLabel = spoken;
    return button;
}
NSButton* push(const char* title) {
    NSButton* button = [NSButton buttonWithTitle:ns(title) target:nil action:nil];
    button.translatesAutoresizingMaskIntoConstraints = NO;
    return button;
}
// A disclosure triangle with its words, as the window's Technical details.
NSStackView* disclosure(const char* title, NSFont* font, bool open, NSString* spoken = nil) {
    NSButton* triangle = [[NSButton alloc] init];
    triangle.bezelStyle = NSBezelStyleDisclosure;
    [triangle setButtonType:NSButtonTypeOnOff];
    triangle.title = @"";
    triangle.state = open ? NSControlStateValueOn : NSControlStateValueOff;
    triangle.accessibilityLabel = spoken ? spoken : ns(title);
    triangle.translatesAutoresizingMaskIntoConstraints = NO;
    NSTextField* words = text(title, font, [NSColor labelColor]);
    words.accessibilityElement = NO; // The triangle has its name.
    return stack(@[ triangle, words ], NSUserInterfaceLayoutOrientationHorizontal, 2);
}
// A typed value with a stepper beside it.
NSStackView* number(const char* value, CGFloat wide, NSString* spoken) {
    NSTextField* field = [NSTextField textFieldWithString:ns(value)];
    field.alignment = NSTextAlignmentRight;
    field.font = tabular(body_font());
    field.accessibilityLabel = spoken;
    fixed_width(field, wide);
    NSStepper* stepper = [[NSStepper alloc] init];
    stepper.accessibilityLabel = spoken;
    stepper.translatesAutoresizingMaskIntoConstraints = NO;
    return stack(@[ field, stepper ], NSUserInterfaceLayoutOrientationHorizontal, 2);
}
// A typed value, as today's Gain and Mix boxes (layout::value_box).
NSTextField* value_box(NSString* value, NSString* spoken) {
    NSTextField* field = [NSTextField textFieldWithString:value];
    field.alignment = NSTextAlignmentRight;
    field.font = tabular(body_font());
    field.accessibilityLabel = spoken;
    fixed_width(field, 56);
    return field;
}
NSBox* separator_line() {
    NSBox* line = [[NSBox alloc] init];
    line.boxType = NSBoxSeparator;
    line.translatesAutoresizingMaskIntoConstraints = NO;
    return line;
}
// `content` inside a box: a plain grouped box, a box tinted with `tone`,
// or (with `border` above 1) an outline in `tone` over a faint tint.
NSBox* boxed(NSView* content, NSColor* tone, CGFloat border = 1) {
    NSBox* box = [[NSBox alloc] init];
    box.titlePosition = NSNoTitle;
    box.translatesAutoresizingMaskIntoConstraints = NO;
    if (tone) {
        box.boxType = NSBoxCustom;
        box.cornerRadius = 6;
        box.borderWidth = border;
        box.borderColor = with_alpha(tone, border > 1 ? 1.0 : 0.6);
        box.fillColor = with_alpha(tone, border > 1 ? 0.08 : 0.12);
        box.contentViewMargins = NSMakeSize(10, 6);
    } else {
        box.contentViewMargins = NSMakeSize(10, 8);
    }
    NSView* holder = box.contentView;
    [holder addSubview:content];
    [NSLayoutConstraint activateConstraints:@[
        [content.leadingAnchor constraintEqualToAnchor:holder.leadingAnchor],
        [content.trailingAnchor constraintEqualToAnchor:holder.trailingAnchor],
        [content.topAnchor constraintEqualToAnchor:holder.topAnchor],
        [content.bottomAnchor constraintEqualToAnchor:holder.bottomAnchor],
    ]];
    return box;
}
NSColor* tone_colour(e::Tone tone) {
    switch (tone) {
    case e::Tone::error:
        return [NSColor systemRedColor];
    case e::Tone::warning:
        return [NSColor systemOrangeColor];
    default:
        return [NSColor systemBlueColor];
    }
}
NSString* tone_symbol(e::Tone tone) {
    switch (tone) {
    case e::Tone::error:
        return @"xmark.octagon.fill";
    case e::Tone::warning:
        return @"exclamationmark.triangle.fill";
    default:
        return @"info.circle.fill";
    }
}

// The curves' colours: the accent, then orange and green, darker in Light
// so that they keep 3:1 on the plot's white (the first run measured 2.3:1
// and 2.2:1 for the system colours themselves).
NSArray<NSColor*>* curve_colours() {
    return @[
        [NSColor controlAccentColor], darker_in_light([NSColor systemOrangeColor], 0.35),
        darker_in_light([NSColor systemGreenColor], 0.35)
    ];
}
std::size_t legend_index(const e::Scenario& s) {
    for (std::size_t i = 0; i < e::legend_speakers.size(); ++i)
        if (e::legend_speakers[i] == s.selected)
            return i;
    return 0;
}
std::string first_word(const char* words) {
    const std::string all(words);
    return all.substr(0, all.find(' '));
}

} // namespace

// The window's background, so that the pictures look like a window.
@interface OptionEBackground : NSView
@end
@implementation OptionEBackground
- (BOOL)isFlipped {
    return YES;
}
- (void)drawRect:(NSRect)dirty {
    [[NSColor windowBackgroundColor] setFill];
    NSRectFill(dirty);
}
@end

// A short line in a curve's colour, before each legend entry.
// A scroll view's document that starts at the top.
@interface OptionEFlipped : NSView
@end
@implementation OptionEFlipped
- (BOOL)isFlipped {
    return YES;
}
@end

@interface OptionESwatch : NSView
@property(strong, nonatomic) NSColor* colour;
@end
@implementation OptionESwatch
- (NSSize)intrinsicContentSize {
    return NSMakeSize(16, 10);
}
- (void)drawRect:(NSRect)dirty {
    (void)dirty;
    NSBezierPath* line = [NSBezierPath bezierPath];
    [line moveToPoint:NSMakePoint(0, 5)];
    [line lineToPoint:NSMakePoint(16, 5)];
    line.lineWidth = 2;
    [_colour setStroke];
    [line stroke];
}
@end

// The plot and the difference strip: a plain background, a hairline grid
// and the curves, from the shared synthetic responses, so that they agree
// with the finding and the cursor readout.
@interface OptionEPlot : NSView
@property(nonatomic) const e::Scenario* scenario;
@property(nonatomic) BOOL difference; // The strip under a comparison.
@end
@implementation OptionEPlot
- (BOOL)isFlipped {
    return YES;
}
- (void)drawRect:(NSRect)dirty {
    (void)dirty;
    const e::Scenario& s = *_scenario;
    const CGFloat bottom = _difference ? 2 : e::axis_bottom;
    const NSRect area = NSMakeRect(e::axis_left, 1, NSWidth(self.bounds) - e::axis_left - 1,
                                   NSHeight(self.bounds) - bottom - 1);
    [[NSColor textBackgroundColor] setFill];
    NSRectFill(area);
    NSDictionary* figures = @{
        NSFontAttributeName : tabular([NSFont systemFontOfSize:10]),
        NSForegroundColorAttributeName : secondary_text()
    };
    const auto x_of = [&](double fraction) { return NSMinX(area) + fraction * NSWidth(area); };
    const auto y_of = [&](double fraction) { return NSMinY(area) + fraction * NSHeight(area); };
    const auto x_of_hz = [&](double f) { return x_of(std::log10(f / 20) / 3); };
    const auto hairline = [&](NSPoint a, NSPoint b, NSColor* colour, CGFloat wide) {
        NSBezierPath* line = [NSBezierPath bezierPath];
        [line moveToPoint:a];
        [line lineToPoint:b];
        line.lineWidth = wide;
        [colour setStroke];
        [line stroke];
    };
    const auto left_figure = [&](NSString* tick, CGFloat y) {
        const NSSize size = [tick sizeWithAttributes:figures];
        [tick drawAtPoint:NSMakePoint(NSMinX(area) - size.width - 3, y - size.height / 2)
            withAttributes:figures];
    };
    // The level axis's title, upright along the left edge.
    const auto axis_title = [&](NSString* title) {
        NSGraphicsContext* context = [NSGraphicsContext currentContext];
        [context saveGraphicsState];
        NSAffineTransform* turn = [NSAffineTransform transform];
        [turn translateXBy:1 yBy:NSMidY(area)];
        [turn rotateByDegrees:-90];
        [turn concat];
        const NSSize size = [title sizeWithAttributes:figures];
        [title drawAtPoint:NSMakePoint(-size.width / 2, 0) withAttributes:figures];
        [context restoreGraphicsState];
    };
    const auto signed_db = [](int db) {
        return db > 0   ? [NSString stringWithFormat:@"+%d", db]
               : db < 0 ? [NSString stringWithFormat:@"−%d", -db]
                        : @"0";
    };
    NSColor* grid = [NSColor separatorColor];
    if (s.plot == e::Plot::empty) {
        NSDictionary* words =
            @{NSFontAttributeName : body_font(), NSForegroundColorAttributeName : secondary_text()};
        NSString* line = ns(s.empty_text);
        const NSSize size = [line sizeWithAttributes:words];
        [line drawAtPoint:NSMakePoint(NSMidX(area) - size.width / 2, NSMidY(area) - size.height / 2)
            withAttributes:words];
    } else if (_difference) {
        for (int db = 6; db >= -6; db -= 6) {
            const CGFloat y = y_of((6.0 - db) / 12.0);
            hairline(NSMakePoint(NSMinX(area), y), NSMakePoint(NSMaxX(area), y),
                     db == 0 ? [NSColor tertiaryLabelColor] : grid, db == 0 ? 1.0 : 0.5);
            left_figure(signed_db(db), y);
        }
        NSString* pair = [NSString stringWithFormat:@"%@ − %@", ns(first_word(s.playing.name)),
                                                    ns(first_word(s.other.name))];
        [pair drawAtPoint:NSMakePoint(NSMinX(area) + 4, NSMinY(area) + 1) withAttributes:figures];
        NSBezierPath* curve = [NSBezierPath bezierPath];
        const std::size_t chosen = legend_index(s);
        for (int i = 0; i <= 160; ++i) {
            const double f = 20 * std::pow(10.0, 3.0 * i / 160);
            const double d = std::clamp(e::difference_db(s.change, chosen, f), -6.0, 6.0);
            const NSPoint p = NSMakePoint(x_of(i / 160.0), y_of((6.0 - d) / 12.0));
            if (i == 0)
                [curve moveToPoint:p];
            else
                [curve lineToPoint:p];
        }
        curve.lineWidth = 1.5;
        [[NSColor labelColor] setStroke];
        [curve stroke];
        if (s.cursor)
            hairline(NSMakePoint(x_of_hz(s.change.hz), NSMinY(area)),
                     NSMakePoint(x_of_hz(s.change.hz), NSMaxY(area)), [NSColor labelColor], 1.0);
    } else if (s.plot == e::Plot::decay) {
        for (int t = 0; t <= 4; ++t) {
            const CGFloat x = x_of(t / 4.0);
            hairline(NSMakePoint(x, NSMinY(area)), NSMakePoint(x, NSMaxY(area)), grid, 0.5);
            NSString* tick = [NSString stringWithFormat:@"%d s", t];
            const NSSize size = [tick sizeWithAttributes:figures];
            [tick drawAtPoint:NSMakePoint(std::min(x - size.width / 2, NSMaxX(area) - size.width),
                                          NSMaxY(area) + 1)
                withAttributes:figures];
        }
        for (int db = 0; db >= -60; db -= 10) {
            const CGFloat y = y_of(-db / 60.0);
            hairline(NSMakePoint(NSMinX(area), y), NSMakePoint(NSMaxX(area), y), grid, 0.5);
            left_figure(signed_db(db), y);
        }
        axis_title(@"dB");
        // One broadband curve; the bands only on demand.
        hairline(NSMakePoint(x_of(0), y_of(0)), NSMakePoint(x_of(e::broadband_decay / 4), y_of(1)),
                 [NSColor controlAccentColor], 1.5);
    } else {
        const double lines[] = {20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000};
        NSArray<NSString*>* names =
            @[ @"20", @"50", @"100", @"200", @"500", @"1k", @"2k", @"5k", @"10k", @"20k Hz" ];
        for (int i = 0; i < 10; ++i) {
            const CGFloat x = x_of_hz(lines[i]);
            hairline(NSMakePoint(x, NSMinY(area)), NSMakePoint(x, NSMaxY(area)), grid, 0.5);
            NSString* tick = names[static_cast<NSUInteger>(i)];
            const NSSize size = [tick sizeWithAttributes:figures];
            const CGFloat left = i == 0 ? x : i == 9 ? x - size.width : x - size.width / 2;
            [tick drawAtPoint:NSMakePoint(left, NSMaxY(area) + 1) withAttributes:figures];
        }
        for (int db = 6; db >= -30; db -= 6) {
            const CGFloat y = y_of((6.0 - db) / 36.0);
            hairline(NSMakePoint(NSMinX(area), y), NSMakePoint(NSMaxX(area), y),
                     db == 0 ? [NSColor tertiaryLabelColor] : grid, db == 0 ? 1.0 : 0.5);
            left_figure(signed_db(db), y);
        }
        axis_title(@"dB re input");
        NSArray<NSColor*>* colours = curve_colours();
        const std::size_t chosen = legend_index(s);
        const bool compared = s.question != nullptr;
        for (int pass = 0; pass < (compared ? 2 : 1); ++pass) {
            // Pass 0: the playing slot, solid; pass 1: the compared one, dashed.
            for (std::size_t speaker = 0; speaker < s.legend; ++speaker) {
                NSBezierPath* curve = [NSBezierPath bezierPath];
                for (int i = 0; i <= 160; ++i) {
                    const double f = 20 * std::pow(10.0, 3.0 * i / 160);
                    double level = e::base_db(speaker, f);
                    if (pass == 0 && compared)
                        level += e::difference_db(s.change, speaker, f);
                    level = std::max(-30.0, level);
                    const NSPoint p = NSMakePoint(x_of(i / 160.0), y_of((6.0 - level) / 36.0));
                    if (i == 0)
                        [curve moveToPoint:p];
                    else
                        [curve lineToPoint:p];
                }
                const bool selected = speaker == chosen;
                curve.lineWidth = selected ? 2.5 : 1.25;
                if (pass == 1) {
                    const CGFloat pattern[] = {5, 3};
                    [curve setLineDash:pattern count:2 phase:0];
                }
                // Unselected curves keep their full colour (3:1 against the
                // plot) and are thinner.
                [colours[speaker] setStroke];
                [curve stroke];
            }
        }
        if (s.cursor)
            hairline(NSMakePoint(x_of_hz(s.change.hz), NSMinY(area)),
                     NSMakePoint(x_of_hz(s.change.hz), NSMaxY(area)), [NSColor labelColor], 1.0);
        if (compared) {
            // The pair's key in the top corner, with the slots' full names.
            NSString* key =
                [NSString stringWithFormat:@"—— %@    ╌╌ %@", ns(s.playing.name), ns(s.other.name)];
            NSDictionary* words = @{
                NSFontAttributeName : small_font(),
                NSForegroundColorAttributeName : [NSColor labelColor]
            };
            const NSSize size = [key sizeWithAttributes:words];
            const NSRect back = NSMakeRect(NSMaxX(area) - size.width - 10, NSMinY(area) + 3,
                                           size.width + 6, size.height + 2);
            [with_alpha([NSColor textBackgroundColor], 0.9) setFill];
            NSRectFill(back);
            [key drawAtPoint:NSMakePoint(NSMinX(back) + 3, NSMinY(back) + 1) withAttributes:words];
        }
    }
    [[NSColor separatorColor] setStroke];
    NSFrameRectWithWidth(area, 1);
}
@end

// The full speaker table at 960 points: a native table whose rows have
// three lines each.
@interface OptionETable : NSObject <NSTableViewDataSource, NSTableViewDelegate>
@property(nonatomic) const e::Scenario* scenario;
@property(nonatomic) CGFloat wide;
@end
@implementation OptionETable
- (NSInteger)numberOfRowsInTableView:(NSTableView*)table {
    (void)table;
    return static_cast<NSInteger>(_scenario->speaker_list.size());
}
- (NSView*)tableView:(NSTableView*)table
    viewForTableColumn:(NSTableColumn*)table_column
                   row:(NSInteger)i {
    (void)table;
    (void)table_column;
    const e::Speaker& sp = _scenario->speaker_list[static_cast<std::size_t>(i)];
    NSString* who = speaker_title(sp);
    NSTextField* name = text(who, semibold([NSFont systemFontSize]), [NSColor labelColor]);
    name.lineBreakMode = NSLineBreakByTruncatingMiddle;
    stretches(name);
    NSStackView* first = row(
        @[
            name, check("Mute", false, [who stringByAppendingString:@", mute"]),
            check("Solo", false, [who stringByAppendingString:@", solo"])
        ],
        8);
    NSLevelIndicator* bar = [[NSLevelIndicator alloc] init];
    bar.levelIndicatorStyle = NSLevelIndicatorStyleContinuousCapacity;
    bar.minValue = -60;
    bar.maxValue = 0;
    bar.doubleValue = sp.now_dbfs;
    bar.fillColor = [NSColor secondaryLabelColor];
    bar.accessibilityLabel = [who stringByAppendingString:@", level now"];
    fixed_width(bar, 48);
    NSStackView* second = row(
        @[
            bar, text([NSString stringWithFormat:@"%.1f dBFS · peak so far %.0f dB below clipping",
                                                 sp.now_dbfs, sp.peak_below],
                      tabular(small_font()), [NSColor labelColor])
        ],
        6);
    NSString* adjusted =
        sp.adjusted()
            ? [NSString stringWithFormat:@"Trim %@ dB · delay %@ samples · %@", ns(sp.trim),
                                         ns(sp.delay_samples), ns(sp.polarity)]
            : @"No adjustments";
    NSStackView* lines =
        column(@[ first, second, text(adjusted, small_font(), secondary_text()) ], 2);
    [first.widthAnchor constraintEqualToConstant:_wide - 16].active = YES;
    NSView* cell = [[NSView alloc] init];
    [cell addSubview:lines];
    [NSLayoutConstraint activateConstraints:@[
        [lines.leadingAnchor constraintEqualToAnchor:cell.leadingAnchor constant:4],
        [lines.centerYAnchor constraintEqualToAnchor:cell.centerYAnchor],
    ]];
    return cell;
}
@end

// The legend's radio buttons, each in a stack with its swatch: AppKit
// groups radio buttons only within one superview, so this keeps exactly one
// of them on.
@interface OptionERadios : NSObject
@property(nonatomic, strong) NSArray<NSButton*>* buttons;
- (void)choose:(NSButton*)sender;
@end
@implementation OptionERadios
- (void)choose:(NSButton*)sender {
    for (NSButton* button in self.buttons)
        button.state = button == sender ? NSControlStateValueOn : NSControlStateValueOff;
}
@end

namespace {

struct Built {
    OptionEBackground* root = nil;
    OptionEPlot* plot = nil;
    NSStackView* column = nil; // The window's one column (the left one at 960).
    // Each section with its region: 0 stays at the top, 1 is the middle
    // that would scroll, 2 is playback, which stays at the bottom, and 3 is
    // the right-hand column at 960.
    struct Section {
        std::string name;
        NSView* view;
        int region;
    };
    std::vector<Section> sections;
    // Rows whose width matters, with the width each has in the window.
    struct Row {
        std::string name;
        NSView* view;
        CGFloat available;
        // Words that may be cut short (in the middle, with the whole in a
        // tool tip and the accessible name): reported, not a failure.
        bool cuts = false;
    };
    std::vector<Row> rows;
    OptionETable* table_source = nil;
    OptionERadios* legend_radios = nil;
};

void add(Built& b, const char* name, int region, NSView* view) {
    [b.column addArrangedSubview:view];
    b.sections.push_back({name, view, region});
}
void width_matters(Built& b, const char* name, NSView* view, CGFloat available, bool cuts = false) {
    b.rows.push_back({name, view, available, cuts});
}

// A problem, never collapsed: the headline and detail beside its symbol,
// the fix beside them (or the buttons under them).
NSView* problem(Built& b, const e::Problem& p, CGFloat wide) {
    NSColor* tone = tone_colour(p.tone);
    NSImageView* mark =
        symbol(tone_symbol(p.tone), tone, p.tone == e::Tone::info ? @"Note" : @"Needs attention");
    NSButton* beside = p.fix && !p.second ? push(p.fix) : nil;
    const CGFloat text_wide = wide - 20 - 24 - (beside ? beside.fittingSize.width + 8 : 0);
    NSMutableArray<NSView*>* words = [NSMutableArray arrayWithArray:@[
        wrapped(p.headline, semibold([NSFont systemFontSize]), [NSColor labelColor], text_wide),
        wrapped(p.detail, body_font(), [NSColor labelColor], text_wide)
    ]];
    if (p.second) {
        NSStackView* buttons = row(
            @[
                push(p.fix), pull_down(p.second, ns(p.second), @[ @"Small room", @"Concert hall" ])
            ],
            8);
        [words addObject:buttons];
        width_matters(b, "problem's buttons", buttons, text_wide);
    }
    if (p.details)
        [words addObject:disclosure(p.details, small_font(), false)];
    NSStackView* text_column = column(words, 3);
    NSStackView* line = row(beside ? @[ mark, text_column, beside ] : @[ mark, text_column ], 8);
    line.alignment = NSLayoutAttributeTop;
    NSBox* box = boxed(line, tone);
    // The group is named by its headline, so moving into it says what
    // happened.
    box.accessibilityElement = YES;
    box.accessibilityRole = NSAccessibilityGroupRole;
    box.accessibilityLabel = ns(p.headline);
    fixed_width(box, wide);
    return box;
}

// The playing side: a status, not a button, in the label colour inside an
// outline in the accent colour.
NSView* playing_side(const e::Side& who) {
    NSTextField* title = text([NSString stringWithFormat:@"Playing %@", ns(who.name)],
                              semibold([NSFont systemFontSize]), [NSColor labelColor]);
    title.lineBreakMode = NSLineBreakByTruncatingMiddle;
    stretches(title);
    NSStackView* top =
        row(@[ symbol(@"checkmark.circle.fill", [NSColor controlAccentColor], nil), title ], 4);
    NSTextField* detail = text(who.detail, small_font(), secondary_text());
    detail.lineBreakMode = NSLineBreakByTruncatingMiddle;
    stretches(detail);
    NSBox* box = boxed(column(@[ top, detail ], 2), [NSColor controlAccentColor], 1.5);
    box.accessibilityElement = YES;
    box.accessibilityRole = NSAccessibilityStaticTextRole;
    box.accessibilityLabel =
        [NSString stringWithFormat:@"Playing %@, %@", ns(who.name), ns(who.detail)];
    return box;
}
// The other side: a button that says what pressing it does.
NSButton* play_side(const e::Side& who) {
    NSMutableParagraphStyle* left = [[NSMutableParagraphStyle alloc] init];
    left.alignment = NSTextAlignmentLeft;
    left.lineBreakMode = NSLineBreakByTruncatingMiddle;
    NSMutableAttributedString* title = [[NSMutableAttributedString alloc] init];
    [title
        appendAttributedString:[[NSAttributedString alloc]
                                   initWithString:[NSString
                                                      stringWithFormat:@"Play %@\n", ns(who.name)]
                                       attributes:@{
                                           NSFontAttributeName : semibold([NSFont systemFontSize]),
                                           NSForegroundColorAttributeName : [NSColor labelColor],
                                           NSParagraphStyleAttributeName : left
                                       }]];
    [title appendAttributedString:[[NSAttributedString alloc]
                                      initWithString:ns(who.detail)
                                          attributes:@{
                                              NSFontAttributeName : small_font(),
                                              NSForegroundColorAttributeName : secondary_text(),
                                              NSParagraphStyleAttributeName : left
                                          }]];
    NSButton* button = [[NSButton alloc] init];
    button.bezelStyle = NSBezelStyleFlexiblePush;
    button.attributedTitle = title;
    button.alignment = NSTextAlignmentLeft;
    button.accessibilityLabel =
        [NSString stringWithFormat:@"Play %@, %@", ns(who.name), ns(who.detail)];
    button.translatesAutoresizingMaskIntoConstraints = NO;
    stretches(button);
    return button;
}

NSView* comparison(Built& b, const e::Scenario& s, CGFloat wide) {
    NSTextField* question =
        text(s.question, semibold([NSFont systemFontSize]), [NSColor labelColor]);
    NSStackView* heading =
        row(@[ question, spacer(), check("Match levels", true), push("Start Blind Test") ], 10);
    fixed_width(heading, wide);
    width_matters(b, "comparison heading", heading, wide);
    // Two equal slots, the playing one and the one Play switches to, then
    // (in a bank) a menu of its own that changes the compared slot without
    // playing it: 192 + 8 + 192 + 8 + 120 at 560.
    NSView* playing = playing_side(s.playing);
    NSButton* play = play_side(s.other);
    // Each slot keeps its side when the other plays.
    NSMutableArray<NSView*>* sides = s.playing_right
                                         ? [NSMutableArray arrayWithObjects:play, playing, nil]
                                         : [NSMutableArray arrayWithObjects:playing, play, nil];
    CGFloat slot = (wide - 8) / 2;
    if (s.change_menu) {
        const std::string other(s.other.name);
        NSString* letter = ns(other.substr(0, other.find(' ')));
        NSPopUpButton* change = pull_down(
            [NSString stringWithFormat:@"Change %@…", letter].UTF8String,
            [NSString stringWithFormat:@"Change %@: choose another filter to compare; does not "
                                       @"play it",
                                       letter],
            @[ @"A · Original", @"C · Quiet", @"D · Reference" ]);
        fixed_width(change, 120);
        [sides addObject:change];
        slot = (wide - 8 - 8 - 120) / 2;
    }
    for (NSView* side in @[ playing, play ]) {
        [side setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow - 1
                                       forOrientation:NSLayoutConstraintOrientationHorizontal];
        stretches(side);
    }
    NSStackView* pair = row(sides, 8);
    pair.alignment = NSLayoutAttributeCenterY;
    [play.widthAnchor constraintEqualToAnchor:playing.widthAnchor].active = YES;
    [play.heightAnchor constraintEqualToAnchor:playing.heightAnchor].active = YES;
    fixed_width(pair, wide);
    width_matters(b, "playing side's words", playing, slot, true);
    width_matters(b, "Play button's words", play, slot, true);
    NSMutableArray<NSView*>* lines = [NSMutableArray arrayWithObjects:heading, pair, nil];
    if (s.keep) {
        NSStackView* keep = row(
            @[
                row(@[ push("Keep Now"), spacer() ], 0), row(@[ push("Keep Before"), spacer() ], 0)
            ],
            8);
        keep.distribution = NSStackViewDistributionFillEqually;
        fixed_width(keep, wide);
        [lines addObject:keep];
        [lines addObject:wrapped(s.keep_note, small_font(), secondary_text(), wide)];
    }
    if (s.candidate)
        [lines addObject:problem(b, *s.candidate, wide)];
    return column(lines, 6);
}

NSView* finding(const e::Scenario& s, CGFloat wide) {
    const e::Finding& f = s.finding;
    NSMutableArray<NSView*>* parts = [NSMutableArray arrayWithArray:@[
        wrapped(f.headline, semibold([NSFont systemFontSize]), [NSColor labelColor], wide),
        wrapped(f.try_this, body_font(), [NSColor labelColor], wide),
        disclosure(f.more, small_font(), s.finding_open)
    ]];
    if (s.finding_open) {
        [parts addObject:wrapped(f.might_mean, body_font(), secondary_text(), wide - 16)];
        [parts addObject:wrapped(f.rest, body_font(), secondary_text(), wide - 16)];
    }
    return column(parts, 3);
}

NSLevelIndicator* level_bar(const e::Speaker& sp, NSString* who) {
    NSLevelIndicator* bar = [[NSLevelIndicator alloc] init];
    bar.levelIndicatorStyle = NSLevelIndicatorStyleContinuousCapacity;
    bar.minValue = -60;
    bar.maxValue = 0;
    bar.doubleValue = sp.now_dbfs;
    bar.fillColor = [NSColor secondaryLabelColor];
    bar.accessibilityLabel = [who stringByAppendingString:@", level now"];
    fixed_width(bar, 48);
    return bar;
}

// Adjust, open: Trim, one Delay box with its unit, Polarity, the peak so
// far and Reset Alignment.
NSView* adjust(Built& b, const e::Scenario& s, const e::Speaker& sp, CGFloat wide, bool heading) {
    NSString* who = speaker_title(sp);
    NSArray<NSView*>* trim = @[
        text("Trim:", body_font(), secondary_text()),
        number(sp.trim, 44, [who stringByAppendingString:@", trim, dB"]),
        text("dB", body_font(), [NSColor labelColor])
    ];
    NSArray<NSView*>* delay = @[
        text("Delay:", body_font(), secondary_text()),
        number(sp.delay_samples, 44, [who stringByAppendingString:@", delay"]),
        menu("samples", [who stringByAppendingString:@", delay unit"], @[ @"samples", @"ms" ])
    ];
    NSStackView* first = row([trim arrayByAddingObjectsFromArray:delay], 6);
    // Trim and Delay share a line where they fit, as at 560 and 760;
    // otherwise (the speaker table's column at 960) Delay has its own.
    NSStackView* delay_line = nil;
    if (first.fittingSize.width > wide - 20) {
        first = row(trim, 6);
        delay_line = row(delay, 6);
    }
    NSStackView* with_delay = delay_line ? delay_line : first;
    // The equivalent beside the delay where there is room, otherwise in the
    // note under it.
    NSTextField* equivalent = text([NSString stringWithFormat:@"= %@ ms", ns(sp.delay_ms)],
                                   tabular(body_font()), secondary_text());
    const bool beside =
        with_delay.fittingSize.width + 6 + equivalent.fittingSize.width <= wide - 20;
    if (beside)
        [with_delay addArrangedSubview:equivalent];
    NSButton* reset = push("Reset Alignment…");
    reset.accessibilityLabel =
        [NSString stringWithFormat:@"Reset alignment of %@: trim, delay and polarity", who];
    NSStackView* second = row(
        @[
            text("Polarity:", body_font(), secondary_text()),
            menu(sp.polarity, [who stringByAppendingString:@", polarity"],
                 @[ @"Normal", @"Inverted" ]),
            spacer(), reset
        ],
        6);
    fixed_width(second, wide - 20);
    width_matters(b, "Adjust, first line", first, wide - 20);
    if (delay_line)
        width_matters(b, "Adjust, delay line", delay_line, wide - 20);
    width_matters(b, "Adjust, second line", second, wide - 20);
    const int below = static_cast<int>(sp.peak_below);
    std::string note =
        beside ? std::string()
               : std::string("Delay ") + sp.delay_samples + " samples = " + sp.delay_ms + " ms. ";
    note += "Peak so far " + std::to_string(below) + " dB below clipping (−" +
            std::to_string(below) + ".0 dBFS).";
    if (s.question)
        note += " Speaker settings apply to every filter in the bank.";
    NSMutableArray<NSView*>* lines = [NSMutableArray array];
    if (heading)
        [lines addObject:text(who, semibold([NSFont systemFontSize]), [NSColor labelColor])];
    [lines addObject:first];
    if (delay_line)
        [lines addObject:delay_line];
    [lines addObjectsFromArray:@[
        second, wrapped(note.c_str(), small_font(), secondary_text(), wide - 20)
    ]];
    NSBox* box = boxed(column(lines, 6), nil);
    box.accessibilityElement = YES;
    box.accessibilityRole = NSAccessibilityGroupRole;
    box.accessibilityLabel = [@"Adjust " stringByAppendingString:who];
    fixed_width(box, wide);
    return box;
}

// The selected speaker, in one row: the menu, its level, Mute, Solo and
// Adjust, which says when the speaker has adjustments.
NSView* speaker_row(Built& b, const e::Scenario& s, CGFloat wide) {
    const e::Speaker& sp = s.speaker_list[s.selected];
    NSString* who = speaker_title(sp);
    NSPopUpButton* speaker = menu(who, @"Speaker", speaker_names(s));
    yields(speaker, 220);
    squeezes(speaker, 120);
    NSString* spoken =
        sp.adjusted()
            ? [NSString stringWithFormat:@"Adjust %@; adjusted: trim %@ dB, delay %@ samples, %@",
                                         ns(sp.name), ns(sp.trim), ns(sp.delay_samples),
                                         ns(sp.polarity)]
            : [NSString stringWithFormat:@"Adjust %@", ns(sp.name)];
    NSStackView* line = row(
        @[
            speaker, level_bar(sp, who),
            text([NSString stringWithFormat:@"%.1f dBFS", sp.now_dbfs], tabular(body_font()),
                 [NSColor labelColor]),
            spacer(), check("Mute", false, [who stringByAppendingString:@", mute"]),
            check("Solo", false, [who stringByAppendingString:@", solo"]),
            disclosure(sp.adjusted() ? "Adjusted" : "Adjust", body_font(), s.adjust_open, spoken)
        ],
        8);
    fixed_width(line, wide);
    width_matters(b, "selected speaker", line, wide);
    if (!s.adjust_open)
        return line;
    return column(@[ line, adjust(b, s, sp, wide, false) ], 6);
}

// Playback, with today's controls: the Gain and Mix sliders with their
// typed values, Gain mode, Latency, Bypass, then the disclosures.
NSView* playback(Built& b, const e::Scenario& s, CGFloat wide) {
    const CGFloat slider_wide = std::clamp(wide - 380, 110.0, 280.0);
    NSSlider* gain = [NSSlider sliderWithValue:0.6 minValue:0 maxValue:1 target:nil action:nil];
    gain.accessibilityLabel = @"Gain";
    fixed_width(gain, slider_wide);
    NSSlider* mix = [NSSlider sliderWithValue:s.mix minValue:0 maxValue:100 target:nil action:nil];
    mix.accessibilityLabel = @"Mix";
    mix.enabled = !s.mix_fixed;
    fixed_width(mix, slider_wide);
    // Mix's ends, as today's window labels them.
    NSStackView* ends = row(
        @[
            text("Dry", [NSFont systemFontOfSize:10], secondary_text()), spacer(),
            text("Wet", [NSFont systemFontOfSize:10], secondary_text())
        ],
        0);
    fixed_width(ends, slider_wide);
    NSStackView* mix_track = column(@[ mix, ends ], 0);
    NSGridView* grid = [NSGridView gridViewWithViews:@[
        @[
            text("Gain:", body_font(), secondary_text()), gain, value_box(ns(s.gain), @"Gain (dB)"),
            text("dB", body_font(), secondary_text()),
            text("Gain mode:", body_font(), secondary_text()),
            menu(s.gain_mode, @"Gain mode", gain_modes())
        ],
        @[
            text("Mix:", body_font(), secondary_text()), mix_track,
            value_box([NSString stringWithFormat:@"%d", s.mix], @"Mix (% wet)"),
            text("% wet", body_font(), secondary_text()),
            text("Latency:", body_font(), secondary_text()),
            menu(s.latency, @"Latency", latencies())
        ]
    ]];
    grid.columnSpacing = 6;
    grid.rowSpacing = 6;
    [grid columnAtIndex:0].xPlacement = NSGridCellPlacementTrailing;
    [grid columnAtIndex:4].xPlacement = NSGridCellPlacementTrailing;
    grid.translatesAutoresizingMaskIntoConstraints = NO;
    width_matters(b, "Gain, Gain mode, Mix and Latency", grid, wide);
    NSMutableArray<NSView*>* last =
        [NSMutableArray arrayWithArray:@[ check("Bypass", false), spacer() ]];
    if (s.all_speakers)
        [last addObject:disclosure("All speakers", body_font(), false)];
    [last addObject:disclosure("Technical details", body_font(), false)];
    NSStackView* line = row(last, 16);
    fixed_width(line, wide);
    width_matters(b, "Bypass and the disclosures", line, wide);
    NSBox* rule = separator_line();
    fixed_width(rule, wide);
    NSMutableArray<NSView*>* lines = [NSMutableArray arrayWithArray:@[ rule, grid ]];
    if (s.mix_note)
        [lines addObject:wrapped(s.mix_note, small_font(), secondary_text(), wide)];
    [lines addObject:line];
    return column(lines, 8);
}

NSView* speaker_table(Built& b, const e::Scenario& s, CGFloat wide) {
    NSTextField* heading =
        text("Speakers", semibold([NSFont systemFontSize]), [NSColor labelColor]);
    NSButton* reset_all = push("Reset All Alignment…");
    reset_all.accessibilityLabel = @"Reset alignment of every speaker: trim, delay and polarity";
    NSStackView* top = row(@[ heading, spacer(), push("Reset All Peaks"), reset_all ], 8);
    fixed_width(top, wide);
    width_matters(b, "speaker table heading", top, wide);
    NSTableView* table = [[NSTableView alloc] init];
    NSTableColumn* only = [[NSTableColumn alloc] initWithIdentifier:@"speaker"];
    only.width = wide - 24;
    [table addTableColumn:only];
    table.headerView = nil;
    table.rowHeight = 54;
    b.table_source = [[OptionETable alloc] init];
    b.table_source.scenario = &s;
    b.table_source.wide = wide - 24;
    table.dataSource = b.table_source;
    table.delegate = b.table_source;
    table.usesAlternatingRowBackgroundColors = YES;
    table.style = NSTableViewStyleInset;
    table.accessibilityLabel = @"Speakers";
    [table reloadData];
    [table selectRowIndexes:[NSIndexSet indexSetWithIndex:s.selected] byExtendingSelection:NO];
    NSScrollView* scroll = [[NSScrollView alloc] init];
    scroll.documentView = table;
    scroll.hasVerticalScroller = YES;
    scroll.borderType = NSBezelBorder;
    scroll.translatesAutoresizingMaskIntoConstraints = NO;
    const CGFloat rows_height =
        s.speaker_list.size() * (table.rowHeight + table.intercellSpacing.height) + 12;
    [scroll.heightAnchor constraintEqualToConstant:rows_height].active = YES;
    fixed_width(scroll, wide);
    return column(@[ top, scroll, adjust(b, s, s.speaker_list[s.selected], wide, true) ], 8);
}

Built build(const e::Scenario& s) {
    Built b;
    b.root = [[OptionEBackground alloc] initWithFrame:NSMakeRect(0, 0, s.width, s.height)];
    const CGFloat column_width = s.table ? e::left_column_960 : s.width;
    const CGFloat wide = column_width - 2 * e::margin;
    b.column = column(@[], e::gap);
    b.column.edgeInsets =
        NSEdgeInsetsMake(e::margin_vertical, e::margin, e::margin_vertical, e::margin);
    b.column.distribution = NSStackViewDistributionFill;

    // 1. Choose Filter, the name and the status; the problems under them.
    NSPopUpButton* choose = pull_down("Choose Filter", @"Choose Filter", @[
        @"Choose File…", @"Try an Example", @"Reload Living room 48k.cfg",
        @"Auto-Reload While Window Is Open", @"Compare With Another Filter…"
    ]);
    NSTextField* name =
        text(s.filter_name, semibold([NSFont systemFontSize] + 2), [NSColor labelColor]);
    name.lineBreakMode = NSLineBreakByTruncatingMiddle;
    name.toolTip = ns(s.filter_name);
    stretches(name);
    squeezes(name, 120);
    const bool active = std::string(s.status) == "Active";
    NSStackView* top = row(
        @[
            choose, name,
            symbol(active ? @"checkmark.circle.fill" : tone_symbol(s.status_tone),
                   active ? [NSColor systemGreenColor] : tone_colour(s.status_tone), nil),
            text(s.status, body_font(), [NSColor labelColor])
        ],
        8);
    fixed_width(top, wide);
    width_matters(b, "Choose Filter, name, status", top, wide);
    add(b, "Choose Filter, name, status", 0, top);
    for (const e::Problem& p : s.problems)
        add(b, "problem", 0, problem(b, p, wide));
    // 2. The comparison, or one filter's sentence.
    if (s.question)
        add(b, "comparison", 0, comparison(b, s, wide));
    else if (s.description)
        add(b, "description", 0, wrapped(s.description, body_font(), [NSColor labelColor], wide));
    // 3. The quiet line.
    if (s.quiet)
        add(b, "quiet line", 0, wrapped(s.quiet, tabular(small_font()), secondary_text(), wide));
    // 4. The plot: its view, input, legend, difference, caption and finding.
    if (s.plot != e::Plot::empty) {
        NSSegmentedControl* views = [NSSegmentedControl
            segmentedControlWithLabels:@[ @"Impulse", @"Frequency", @"Phase", @"Decay", @"Routing" ]
                          trackingMode:NSSegmentSwitchTrackingSelectOne
                                target:nil
                                action:nil];
        views.accessibilityLabel = @"View";
        views.translatesAutoresizingMaskIntoConstraints = NO;
        views.selectedSegment = s.plot == e::Plot::decay ? 3 : 1;
        NSStackView* view_row = row(
            @[
                views, spacer(), text("Input:", body_font(), secondary_text()),
                menu(s.input, @"Input", @[ @"1 (Left)", @"2 (Right)", @"Both" ])
            ],
            8);
        fixed_width(view_row, wide);
        width_matters(b, "views and input", view_row, wide);
        add(b, "views and input", 1, view_row);
    }
    if (s.legend > 0) {
        NSMutableArray<NSView*>* entries = [NSMutableArray array];
        NSArray<NSColor*>* colours = curve_colours();
        const std::size_t chosen = legend_index(s);
        const CGFloat each = (wide - 2 * 12) / s.legend;
        b.legend_radios = [[OptionERadios alloc] init];
        NSMutableArray<NSButton*>* radios = [NSMutableArray array];
        for (std::size_t i = 0; i < s.legend; ++i) {
            const e::Speaker& sp = s.speaker_list[e::legend_speakers[i]];
            OptionESwatch* swatch = [[OptionESwatch alloc] init];
            swatch.colour = colours[i];
            swatch.translatesAutoresizingMaskIntoConstraints = NO;
            NSButton* radio = [NSButton radioButtonWithTitle:ns(sp.name)
                                                      target:b.legend_radios
                                                      action:@selector(choose:)];
            [radios addObject:radio];
            radio.state = i == chosen ? NSControlStateValueOn : NSControlStateValueOff;
            radio.lineBreakMode = NSLineBreakByTruncatingMiddle;
            radio.toolTip = ns(sp.name);
            yields(radio, each - 20);
            [entries addObject:row(@[ swatch, radio ], 3)];
        }
        b.legend_radios.buttons = radios;
        NSStackView* legend = row(entries, 12);
        legend.accessibilityElement = YES;
        legend.accessibilityRole = NSAccessibilityRadioGroupRole;
        legend.accessibilityLabel = @"Speaker shown";
        width_matters(b, "legend (selects the speaker)", legend, wide);
        add(b, "legend", 1, legend);
    }
    b.plot = [[OptionEPlot alloc] init];
    b.plot.scenario = &s;
    b.plot.translatesAutoresizingMaskIntoConstraints = NO;
    b.plot.accessibilityElement = YES;
    b.plot.accessibilityRole = NSAccessibilityImageRole;
    b.plot.accessibilityLabel = s.plot == e::Plot::decay ? @"Decay, both inputs"
                                : s.plot == e::Plot::empty
                                    ? @"Plot, empty"
                                    : @"Frequency response, input 1, dB relative to the input";
    [b.plot.heightAnchor constraintGreaterThanOrEqualToConstant:e::plot_least + e::axis_bottom]
        .active = YES;
    // Hugs least, so it takes whatever height the window leaves.
    [b.plot setContentHuggingPriority:1 forOrientation:NSLayoutConstraintOrientationVertical];
    fixed_width(b.plot, wide);
    add(b, "plot", 1, b.plot);
    if (s.question && s.plot == e::Plot::frequency) {
        OptionEPlot* strip = [[OptionEPlot alloc] init];
        strip.scenario = &s;
        strip.difference = YES;
        strip.translatesAutoresizingMaskIntoConstraints = NO;
        strip.accessibilityElement = YES;
        strip.accessibilityRole = NSAccessibilityImageRole;
        strip.accessibilityLabel = @"Difference between the pair, dB";
        [strip.heightAnchor constraintEqualToConstant:e::difference_height].active = YES;
        fixed_width(strip, wide);
        add(b, "difference strip", 1, strip);
    }
    if (s.cursor) {
        // The readout has the column's width; Copy Data is in the caption.
        NSTextField* readout =
            wrapped(s.cursor_line, tabular(body_font()), [NSColor labelColor], wide);
        width_matters(b, "cursor readout", readout, wide);
        add(b, "cursor readout", 1, readout);
    }
    if (s.plot == e::Plot::frequency) {
        NSMutableArray<NSView*>* caption = [NSMutableArray arrayWithArray:@[
            text("Plot shows:", small_font(), secondary_text()),
            menu("Effective response", @"Plot shows", @[ @"Effective response", @"Filter only" ]),
            spacer()
        ]];
        if (s.cursor) {
            [caption addObject:check("Show Cursor", true)];
            [caption addObject:push("Copy Data")];
        }
        [caption addObject:disclosure("Plot options", small_font(), false)];
        NSStackView* caption_row = row(caption, 8);
        fixed_width(caption_row, wide);
        width_matters(b, "caption", caption_row, wide);
        add(b, "caption", 1, caption_row);
    } else if (s.plot == e::Plot::decay) {
        NSStackView* caption_row = row(
            @[
                check("Show Bands", false), spacer(),
                disclosure("Decay times by band", small_font(), false)
            ],
            8);
        fixed_width(caption_row, wide);
        add(b, "caption", 1, caption_row);
    }
    if (s.finding.headline)
        add(b, "finding", 1, finding(s, wide));
    // 5. The selected speaker.
    if (s.strip)
        add(b, "selected speaker", 1, speaker_row(b, s, wide));
    // 6. Playback, always at the bottom.
    add(b, "playback", 2, playback(b, s, wide));

    [b.root addSubview:b.column];
    [NSLayoutConstraint activateConstraints:@[
        [b.column.leadingAnchor constraintEqualToAnchor:b.root.leadingAnchor],
        [b.column.topAnchor constraintEqualToAnchor:b.root.topAnchor],
        [b.column.bottomAnchor constraintEqualToAnchor:b.root.bottomAnchor],
        [b.column.widthAnchor constraintEqualToConstant:column_width],
    ]];
    if (s.table) {
        const CGFloat right_wide = s.width - column_width - 2 * 16;
        NSView* right = speaker_table(b, s, right_wide);
        [b.root addSubview:right];
        NSBox* divider = separator_line();
        [b.root addSubview:divider];
        [NSLayoutConstraint activateConstraints:@[
            [divider.leadingAnchor constraintEqualToAnchor:b.column.trailingAnchor],
            [divider.topAnchor constraintEqualToAnchor:b.root.topAnchor],
            [divider.bottomAnchor constraintEqualToAnchor:b.root.bottomAnchor],
            [divider.widthAnchor constraintEqualToConstant:1],
            [right.leadingAnchor constraintEqualToAnchor:divider.trailingAnchor constant:16],
            [right.topAnchor constraintEqualToAnchor:b.root.topAnchor constant:e::margin_vertical],
            [right.bottomAnchor constraintLessThanOrEqualToAnchor:b.root.bottomAnchor
                                                         constant:-e::margin_vertical],
        ]];
        b.sections.push_back({"speaker table and adjustments", right, 3});
    }
    [b.root.widthAnchor constraintEqualToConstant:s.width].active = YES;
    return b;
}

struct Rgb {
    double r, g, b;
};
double luminance(Rgb c) {
    const auto lin = [](double v) {
        return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * lin(c.r) + 0.7152 * lin(c.g) + 0.0722 * lin(c.b);
}
// `colour` in `appearance`, composited over `under`.
Rgb resolve(NSColor* colour, NSAppearance* appearance, Rgb under) {
    __block NSColor* srgb = nil;
    [appearance performAsCurrentDrawingAppearance:^{
      srgb = [colour colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
    }];
    const double a = srgb.alphaComponent;
    return {srgb.redComponent * a + under.r * (1 - a), srgb.greenComponent * a + under.g * (1 - a),
            srgb.blueComponent * a + under.b * (1 - a)};
}
double contrast(Rgb a, Rgb b) {
    const double la = luminance(a), lb = luminance(b);
    return (std::max(la, lb) + 0.05) / (std::min(la, lb) + 0.05);
}

// Every control as the accessibility API reads it. A menu, slider, typed
// value, stepper, level or table needs a name of its own: its value alone
// ("Manual", "−3.0") does not say what it sets; a button's title names it.
struct Spoken {
    std::string role, name;
    bool nameless;
};
void audit(NSView* view, std::vector<Spoken>& out) {
    for (NSView* child in view.subviews) {
        const bool label_only =
            [child isKindOfClass:[NSTextField class]] && !((NSTextField*)child).editable;
        const bool kind =
            [child isKindOfClass:[NSControl class]] || [child isKindOfClass:[NSTableView class]] ||
            [child isKindOfClass:[NSBox class]] || [child isKindOfClass:[NSStackView class]] ||
            [child isKindOfClass:[OptionEPlot class]];
        // AppKit's standard controls are elements whether or not they say
        // so; a stack view or box only when it is made one.
        // A scroll view's scroller is named by the scroll view it moves.
        if ([child isKindOfClass:[NSScroller class]])
            continue;
        const bool element =
            [child isKindOfClass:[NSControl class]] && ![child isKindOfClass:[NSImageView class]]
                ? !label_only
                : child.isAccessibilityElement;
        if (element && kind) {
            NSString* spoken = child.accessibilityLabel;
            const bool button = [child isKindOfClass:[NSButton class]] &&
                                ![child isKindOfClass:[NSPopUpButton class]];
            NSString* name = spoken.length ? spoken : button ? ((NSButton*)child).title : nil;
            NSString* role = child.accessibilityRole;
            // A control's cell carries the role VoiceOver reads.
            if ((!role || [role isEqualToString:NSAccessibilityUnknownRole]) &&
                [child isKindOfClass:[NSControl class]])
                role = ((NSControl*)child).cell.accessibilityRole;
            out.push_back({role ? role.UTF8String : "?", name.length ? name.UTF8String : "",
                           name.length == 0});
        }
        audit(child, out);
    }
}

bool write_png(NSView* view, NSString* path) {
    NSBitmapImageRep* picture = [view bitmapImageRepForCachingDisplayInRect:view.bounds];
    if (!picture)
        return false;
    [view cacheDisplayInRect:view.bounds toBitmapImageRep:picture];
    NSData* png = [picture representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    return [png writeToFile:path atomically:YES];
}

} // namespace

// ---------------------------------------------------------------------------
// The interactive mock-up for step 0's usability walkthrough (PLUG-101):
//
//   option_e_probe --try
//
// One window at 560 x 640 whose controls do what the design says, for a
// listener new to Convolver to attempt the five tasks without coaching.
// Nothing plays: the window only changes as the real one would. The
// Walkthrough menu sets each task's starting point and the window's size;
// every action is printed with its time, as notes for the session. A
// throwaway tool, removed with the probes.

namespace {

// A slot of the mock bank: its curve differs from B's by `off` (the slot
// minus B), so any pair's difference is one slot's less the other's.
struct TrySlot {
    const char* name;
    const char* detail;
    e::Change off;
    double clip_safe_db = 0; // How much lower Clip-safe plays it.
};
const TrySlot try_bank[] = {
    {"A · Original", "Version 1 · matched −2.2 dB", {1, 1200, 1.5, 1.2, 0}},
    {"B · Revised", "Version 3 · matched −1.6 dB", {0, 1000, 0, 1, 0}, 0.3},
    {"C · Quiet", "Version 1 · matched −4.0 dB", {0, 28, 4.9, 1.5, -4.0}, 2.5},
    {"D · Reference", "Uncorrected · matched 0.0 dB", {2, 9000, 1.0, 1.0, 0}},
};
// Before and Now: Now differs from Before by its bass.
const TrySlot try_versions[] = {
    {"Before (19:42)", "Matched 0.0 dB", {0, 1000, 0, 1, 0}},
    {"Now (19:47)", "Matched −0.4 dB", {0, 63, -1.8, 2.2, 0}},
};

enum class Stage { no_filter, single, reverb, bank, versions, kept };

// What Clip-safe does to one slot: "C plays 2.5 dB lower", "D is unchanged".
std::string clip_safe_effect(const TrySlot& slot) {
    const std::string who = std::string(slot.name).substr(0, std::string(slot.name).find(' '));
    if (slot.clip_safe_db == 0)
        return who + " is unchanged";
    char db[16];
    std::snprintf(db, sizeof db, "%.1f", slot.clip_safe_db);
    return who + " plays " + db + " dB lower";
}
// A speaker's trim as the window shows it: "−2.0", "0.0".
std::string trim_text(double db) {
    char text[16];
    std::snprintf(text, sizeof text, "%.1f", std::fabs(db));
    return (db < -0.04 ? "−" : "") + std::string(text);
}
double parse_db(NSString* text) {
    return [[text stringByReplacingOccurrencesOfString:@"−" withString:@"-"] doubleValue];
}

std::string letter(const char* name) {
    const std::string all(name);
    return all.substr(0, all.find(' '));
}
std::string figure(double db) {
    char text[16];
    std::snprintf(text, sizeof text, "%.1f", std::fabs(db));
    return text;
}

} // namespace

@interface OptionETry : NSObject <NSWindowDelegate> {
  @public
    int _playing, _other;
  @private
    Built _built;
    e::Scenario _scenario;
    std::string _headline, _try, _quiet, _description, _keep_note, _change_title;
    std::array<e::Problem, 1> _playing_clips;
    e::Problem _candidate;
    std::string _candidate_detail, _playing_detail;
    // The speakers' settings, which the listener can change and which
    // every slot shares.
    std::array<e::Speaker, 6> _speakers;
    std::array<std::string, 6> _trims, _delays, _delays_ms, _polarities;
}
@property(nonatomic, strong) NSWindow* window;
@property(nonatomic) Stage stage;
@property(nonatomic) int playing, other; // Indexes into the slots in use.
@property(nonatomic) BOOL clipSafe, findingOpen, adjustOpen, keptBefore, playingRight;
@property(nonatomic) std::size_t selected;
@property(nonatomic) int width, height;
@end

@implementation OptionETry

- (void)note:(NSString*)what {
    NSDateFormatter* clock = [[NSDateFormatter alloc] init];
    clock.dateFormat = @"HH:mm:ss";
    std::printf("%s  %s\n", [clock stringFromDate:[NSDate date]].UTF8String, what.UTF8String);
    std::fflush(stdout);
}

- (instancetype)init {
    self = [super init];
    for (std::size_t i = 0; i < e::speakers.size(); ++i) {
        _speakers[i] = e::speakers[i];
        _trims[i] = e::speakers[i].trim;
        _delays[i] = e::speakers[i].delay_samples;
        _delays_ms[i] = e::speakers[i].delay_ms;
        _polarities[i] = e::speakers[i].polarity;
    }
    return self;
}

// The speaker an Adjust control belongs to, from its accessible name.
- (int)speakerNamed:(NSString*)spoken {
    for (std::size_t i = 0; i < e::speakers.size(); ++i)
        if ([spoken hasPrefix:[ns(e::speakers[i].name) stringByAppendingString:@" · "]])
            return static_cast<int>(i);
    return -1;
}
// Stores a trim or delay, and shows it in the field and its stepper.
- (void)setSpeaker:(int)i trim:(BOOL)trim value:(double)value {
    if (trim) {
        value = std::clamp(std::round(value * 10) / 10, -30.0, 12.0);
        _trims[static_cast<std::size_t>(i)] = trim_text(value);
    } else {
        value = std::clamp(std::round(value), 0.0, 48000.0);
        char text[32];
        std::snprintf(text, sizeof text, "%.0f", value);
        _delays[static_cast<std::size_t>(i)] = text;
        std::snprintf(text, sizeof text, "%.2f", value / 48.0);
        _delays_ms[static_cast<std::size_t>(i)] = text;
    }
    [self note:[NSString stringWithFormat:@"Set %@ %@ to %@",
                                          ns(e::speakers[static_cast<std::size_t>(i)].name),
                                          trim ? @"trim" : @"delay",
                                          ns(trim ? _trims[static_cast<std::size_t>(i)]
                                                  : _delays[static_cast<std::size_t>(i)])]];
}
- (void)edited:(NSTextField*)field {
    const int i = [self speakerNamed:field.accessibilityLabel];
    if (i < 0)
        return;
    const BOOL trim = [field.accessibilityLabel hasSuffix:@"trim, dB"];
    [self setSpeaker:i trim:trim value:parse_db(field.stringValue)];
    [self rebuild:"selected speaker"];
}
- (void)stepped:(NSStepper*)stepper {
    const int i = [self speakerNamed:stepper.accessibilityLabel];
    if (i < 0)
        return;
    const BOOL trim = [stepper.accessibilityLabel hasSuffix:@"trim, dB"];
    [self setSpeaker:i trim:trim value:stepper.doubleValue];
    [self rebuild:"selected speaker"];
}

- (const TrySlot*)slots {
    return self.stage == Stage::versions ? try_versions : try_bank;
}

// The scenario the window shows now.
- (void)compose {
    const e::Scenario& no_filter = e::scenarios[5];
    const e::Scenario& single = e::scenarios[3];
    const e::Scenario& bank = e::scenarios[0];
    const e::Scenario& versions = e::scenarios[4];
    switch (self.stage) {
    case Stage::no_filter:
        _scenario = no_filter;
        break;
    case Stage::reverb:
        _scenario = e::scenarios[2];
        break;
    case Stage::single:
    case Stage::kept:
        _scenario = single;
        if (self.stage == Stage::kept) {
            _description = self.keptBefore
                               ? "Playing Before (19:42). The 19:51 version is on disk. Choose "
                                 "Reload to hear it. Auto-Reload resumes on the next save."
                               : "Playing Now (19:47). The 19:51 version is on disk. Choose "
                                 "Reload to hear it. Auto-Reload resumes on the next save.";
            _scenario.description = _description.c_str();
        }
        break;
    case Stage::bank:
    case Stage::versions: {
        _scenario = self.stage == Stage::bank ? bank : versions;
        const TrySlot* slots = [self slots];
        const TrySlot& p = slots[self.playing];
        const TrySlot& o = slots[self.other];
        _scenario.playing = {p.name, p.detail};
        _scenario.other = {o.name, o.detail};
        _scenario.playing_right = self.playingRight;
        // The pair's difference: the playing slot less the compared one.
        e::Change d = p.off;
        d.speaker2 = o.off.speaker;
        d.hz2 = o.off.hz;
        d.db2 = -o.off.db;
        d.q2 = o.off.q;
        d.shelf2_db = -o.off.shelf_db;
        _scenario.change = d;
        // The finding follows the selected speaker (a right-hand speaker
        // shares its left-hand twin's curve): the larger difference on it,
        // or where the pair does differ.
        const std::size_t here = self.selected / 2;
        const bool p_here = p.off.speaker == here && (p.off.db != 0 || p.off.shelf_db != 0);
        const bool o_here = o.off.speaker == here && (o.off.db != 0 || o.off.shelf_db != 0);
        const bool first = p_here && (!o_here || std::fabs(p.off.db) >= std::fabs(o.off.db));
        const bool any = p_here || o_here;
        const bool elsewhere_first = std::fabs(p.off.db) >= std::fabs(o.off.db);
        const e::Change& big = any ? (first ? p.off : o.off) : (elsewhere_first ? p.off : o.off);
        const double db = (any ? first : elsewhere_first) ? big.db : -big.db;
        const double shelf = (any ? first : elsewhere_first) ? big.shelf_db : -big.shelf_db;
        const std::string pl = letter(p.name), ol = letter(o.name);
        const std::string band = big.hz < 250 ? "bass" : big.hz < 4000 ? "level" : "treble";
        const char* who = e::speakers[self.selected].name;
        const char* there = e::speakers[e::legend_speakers[big.speaker]].name;
        char hz[24];
        std::snprintf(hz, sizeof hz, big.hz >= 1000 ? "%.0f kHz" : "%.0f Hz",
                      big.hz >= 1000 ? big.hz / 1000 : big.hz);
        if (any) {
            // The sentence's subject is the slot with less: `db` and `shelf`
            // are the playing slot less the other, so they turn round with it.
            const double subject_shelf = db < 0 ? shelf : -shelf;
            _headline = std::string(who) + ": " + (db < 0 ? pl : ol) + " has " + figure(db) +
                        " dB less " + band + " than " + (db < 0 ? ol : pl) + " around " + hz;
            if (shelf != 0)
                _headline += std::string(", and ") + figure(shelf) + " dB " +
                             (subject_shelf < 0 ? "less" : "more") + " level above 200 Hz";
            _headline += ".";
        } else if (big.db != 0 || big.shelf_db != 0) {
            _headline = std::string(who) + ": " + pl + " and " + ol +
                        " differ by under 0.3 dB. They differ most on " + there + ".";
        } else {
            _headline = "The two differ by under 0.3 dB everywhere.";
        }
        const bool c_unsafe = !self.clipSafe && (pl == "C" || ol == "C");
        _try = c_unsafe && ol == "C"
                   ? "Use Clip-safe above first, then press Play C on a track with deep bass."
               : !any ? "Select " + std::string(there) + " to see it."
                      : "Try switching between " + pl + " and " + ol + " on " +
                            (band == "bass"     ? "a steady bass line."
                             : band == "treble" ? "cymbals or a bright vocal."
                                                : "a voice.");
        _scenario.finding.headline = _headline.c_str();
        _scenario.finding.try_this = _try.c_str();
        _scenario.finding.might_mean =
            "Might mean: a change in tone you may or may not hear; only listening tells which "
            "you prefer.";
        _scenario.finding.rest = "After level matching. Speaker settings are the same for both.";
        _scenario.selected = self.selected;
        _scenario.candidate = nullptr;
        _scenario.problems = {};
        if (self.stage == Stage::bank) {
            _change_title = letter(o.name);
            // What Clip-safe would do to the two slots compared, C first.
            const TrySlot& c = ol == "C" ? o : p;
            const TrySlot& partner = ol == "C" ? p : o;
            const std::string effects = clip_safe_effect(c) + ", " + clip_safe_effect(partner);
            if (c_unsafe && ol == "C") {
                _candidate = e::c_could_clip;
                _candidate_detail = "Use Clip-safe sets Gain mode to Clip-safe: " + effects +
                                    ". Nothing has switched.";
                _candidate.detail = _candidate_detail.c_str();
                _scenario.candidate = &_candidate;
            } else if (c_unsafe) {
                _playing_detail = "Use Clip-safe sets Gain mode to Clip-safe: " + effects + ".";
                _playing_clips = {{{e::Tone::warning,
                                    "C, which is playing, could clip Left bass by up to 2.5 dB at "
                                    "full input.",
                                    _playing_detail.c_str(), "Use Clip-safe"}}};
                _scenario.problems = _playing_clips;
            }
            if (self.clipSafe) {
                _scenario.gain_mode = "Clip-safe (Static)";
                _quiet = "Clip-safe: " + clip_safe_effect(p) + " and " + clip_safe_effect(o) +
                         ", so full-scale input cannot clip · delay 12.8 ms";
                _scenario.quiet = _quiet.c_str();
            }
        }
        break;
    }
    }
    for (std::size_t i = 0; i < _speakers.size(); ++i) {
        _speakers[i].trim = _trims[i].c_str();
        _speakers[i].delay_samples = _delays[i].c_str();
        _speakers[i].delay_ms = _delays_ms[i].c_str();
        _speakers[i].polarity = _polarities[i].c_str();
    }
    _scenario.speaker_list = _speakers;
    _scenario.width = self.width;
    _scenario.height = self.height;
    _scenario.table = self.width >= 960;
    _scenario.strip = _scenario.strip && !_scenario.table;
    _scenario.cursor = _scenario.cursor || self.width >= 760;
    if (_scenario.cursor && !_scenario.cursor_line)
        _scenario.cursor_line = "Move the pointer over the plot to read a frequency.";
    _scenario.finding_open = self.findingOpen;
    _scenario.adjust_open = self.adjustOpen;
    if (self.stage != Stage::bank && self.stage != Stage::versions)
        _scenario.selected = self.selected;
}

// Rebuilds the window: the top and playback stay in view, the middle
// scrolls when the window is too short for it; `reveal` names a section
// scrolled into view.
- (void)rebuild:(const char*)reveal {
    [self compose];
    squeezable.clear();
    _built = build(_scenario);
    NSView* content = _built.root;
    NSView* shown = nil;
    if (!_scenario.table) {
        NSMutableArray<NSView*>* top = [NSMutableArray array];
        NSMutableArray<NSView*>* middle = [NSMutableArray array];
        NSMutableArray<NSView*>* bottom = [NSMutableArray array];
        for (const auto& section : _built.sections) {
            [_built.column removeArrangedSubview:section.view];
            [section.view removeFromSuperview];
            [(section.region == 0   ? top
              : section.region == 1 ? middle
                                    : bottom) addObject:section.view];
            if (reveal && section.name == reveal)
                shown = section.view;
        }
        NSStackView* upper = column(top, e::gap);
        upper.edgeInsets = NSEdgeInsetsMake(e::margin_vertical, e::margin, 0, e::margin);
        NSStackView* inner = column(middle, e::gap);
        inner.edgeInsets = NSEdgeInsetsMake(e::gap, e::margin, e::gap, e::margin);
        NSStackView* lower = column(bottom, e::gap);
        lower.edgeInsets = NSEdgeInsetsMake(0, e::margin, e::margin_vertical, e::margin);
        OptionEFlipped* document = [[OptionEFlipped alloc] init];
        document.translatesAutoresizingMaskIntoConstraints = NO;
        [document addSubview:inner];
        NSScrollView* scroll = [[NSScrollView alloc] init];
        scroll.translatesAutoresizingMaskIntoConstraints = NO;
        scroll.hasVerticalScroller = YES;
        scroll.drawsBackground = NO;
        scroll.documentView = document;
        content = [[OptionEBackground alloc] init];
        for (NSView* part in @[ upper, scroll, lower ])
            [content addSubview:part];
        NSClipView* clip = scroll.contentView;
        [NSLayoutConstraint activateConstraints:@[
            [upper.topAnchor constraintEqualToAnchor:content.topAnchor],
            [upper.leadingAnchor constraintEqualToAnchor:content.leadingAnchor],
            [scroll.topAnchor constraintEqualToAnchor:upper.bottomAnchor],
            [scroll.leadingAnchor constraintEqualToAnchor:content.leadingAnchor],
            [scroll.trailingAnchor constraintEqualToAnchor:content.trailingAnchor],
            [lower.topAnchor constraintEqualToAnchor:scroll.bottomAnchor],
            [lower.leadingAnchor constraintEqualToAnchor:content.leadingAnchor],
            [lower.bottomAnchor constraintEqualToAnchor:content.bottomAnchor],
            [document.topAnchor constraintEqualToAnchor:clip.topAnchor],
            [document.leadingAnchor constraintEqualToAnchor:clip.leadingAnchor],
            [document.widthAnchor constraintEqualToAnchor:clip.widthAnchor],
            [document.heightAnchor constraintGreaterThanOrEqualToAnchor:clip.heightAnchor],
            [inner.topAnchor constraintEqualToAnchor:document.topAnchor],
            [inner.leadingAnchor constraintEqualToAnchor:document.leadingAnchor],
            [inner.bottomAnchor constraintEqualToAnchor:document.bottomAnchor],
        ]];
    }
    self.window.contentView = content;
    // At 960 the window grows to what it needs (grow first); at 560 and 760
    // it stays at its height and the middle scrolls.
    CGFloat height = self.height;
    if (_scenario.table)
        height = std::max<CGFloat>(height, content.fittingSize.height);
    [self.window setContentSize:NSMakeSize(self.width, height)];
    [self hook:content];
    [content layoutSubtreeIfNeeded];
    if (shown)
        [shown scrollRectToVisible:shown.bounds];
}

// Gives the window's controls their actions.
- (void)hook:(NSView*)view {
    for (NSView* child in view.subviews) {
        if ([child isKindOfClass:[NSStepper class]]) {
            // A stepper moves its field's value, and both are stored.
            NSStepper* stepper = (NSStepper*)child;
            const int i = [self speakerNamed:stepper.accessibilityLabel];
            const BOOL trim = [stepper.accessibilityLabel hasSuffix:@"trim, dB"];
            if (i >= 0) {
                stepper.minValue = trim ? -30 : 0;
                stepper.maxValue = trim ? 12 : 48000;
                stepper.increment = trim ? 0.5 : 1;
                stepper.valueWraps = NO;
                stepper.doubleValue = trim ? parse_db(ns(_trims[static_cast<std::size_t>(i)]))
                                           : [ns(_delays[static_cast<std::size_t>(i)]) doubleValue];
                stepper.target = self;
                stepper.action = @selector(stepped:);
            }
        } else if ([child isKindOfClass:[NSTextField class]] && ((NSTextField*)child).editable &&
                   [self speakerNamed:child.accessibilityLabel] >= 0) {
            NSTextField* field = (NSTextField*)child;
            field.target = self;
            field.action = @selector(edited:);
            field.cell.sendsActionOnEndEditing = YES;
        } else if ([child isKindOfClass:[NSPopUpButton class]]) {
            NSPopUpButton* menu = (NSPopUpButton*)child;
            if ([menu.accessibilityLabel isEqualToString:@"Try an Example"]) {
                while (menu.numberOfItems > 1)
                    [menu removeItemAtIndex:1];
                [menu addItemsWithTitles:@[ @"Concert hall (reverb)", @"Living room (crossover)" ]];
            }
            if ([menu.accessibilityLabel hasPrefix:@"Change "] && self.stage == Stage::bank) {
                // Every filled slot but the one playing; the compared one
                // is ticked.
                while (menu.numberOfItems > 1)
                    [menu removeItemAtIndex:1];
                for (int i = 0; i < 4; ++i)
                    if (i != self.playing) {
                        [menu addItemWithTitle:ns(try_bank[i].name)];
                        menu.lastItem.state =
                            i == self.other ? NSControlStateValueOn : NSControlStateValueOff;
                    }
            }
            menu.target = self;
            menu.action = @selector(menuChose:);
        } else if ([child isKindOfClass:[NSButton class]]) {
            NSButton* button = (NSButton*)child;
            // The legend's radio buttons change the selected speaker, and
            // the window is built again with it.
            if (button.target == nil || [button.target isKindOfClass:[OptionERadios class]]) {
                button.target = self;
                button.action = @selector(pressed:);
            }
        }
        [self hook:child];
    }
}

- (void)pressed:(NSButton*)button {
    NSString* name = button.accessibilityLabel.length ? button.accessibilityLabel : button.title;
    [self note:[@"Pressed: " stringByAppendingString:name]];
    if ([name hasPrefix:@"Play "]) {
        // The slots keep their sides; which one plays changes.
        std::swap(_playing, _other);
        self.playingRight = !self.playingRight;
        [self rebuild:nullptr];
    } else if ([name isEqualToString:@"Use Clip-safe"]) {
        self.clipSafe = YES;
        [self rebuild:nullptr];
    } else if ([name isEqualToString:@"Keep Now"] || [name isEqualToString:@"Keep Before"]) {
        self.keptBefore = [name isEqualToString:@"Keep Before"];
        self.stage = Stage::kept;
        [self rebuild:nullptr];
    } else if ([name hasPrefix:@"Adjust "]) {
        self.adjustOpen = button.state == NSControlStateValueOn;
        [self rebuild:self.adjustOpen ? "selected speaker" : nullptr];
    } else if ([name hasPrefix:@"More about"]) {
        self.findingOpen = button.state == NSControlStateValueOn;
        [self rebuild:self.findingOpen ? "finding" : nullptr];
    } else if ([name isEqualToString:@"Choose File…"]) {
        self.stage = Stage::single;
        [self rebuild:nullptr];
    } else if (button.state == NSControlStateValueOn) {
        // A legend entry selects its speaker.
        for (std::size_t i = 0; i < e::legend_speakers.size(); ++i)
            if ([name isEqualToString:ns(e::speakers[e::legend_speakers[i]].name)]) {
                self.selected = e::legend_speakers[i];
                [self rebuild:nullptr];
            }
    }
}

- (void)menuChose:(NSPopUpButton*)menu {
    NSString* name = menu.accessibilityLabel ?: @"";
    NSString* item = menu.titleOfSelectedItem ?: @"";
    [self note:[NSString stringWithFormat:@"Chose: %@ ▸ %@", name, item]];
    if ([name isEqualToString:@"Choose Filter"] || [name isEqualToString:@"Try an Example"]) {
        if ([item hasPrefix:@"Compare With"]) {
            [self startBank];
        } else if ([item hasPrefix:@"Concert hall"] || [item isEqualToString:@"Try an Example"]) {
            self.stage = Stage::reverb;
            [self rebuild:nullptr];
        } else if ([item hasPrefix:@"Choose File"] || [item hasPrefix:@"Living room"]) {
            self.stage = Stage::single;
            [self rebuild:nullptr];
        }
    } else if ([name hasPrefix:@"Change "]) {
        // Choosing never plays: only the compared side changes.
        for (int i = 0; i < 4; ++i)
            if ([item isEqualToString:ns(try_bank[i].name)] && i != self.playing)
                self.other = i;
        if ([item isEqualToString:ns(try_bank[self.playing].name)])
            [self note:@"(That slot is playing: it stays the playing side.)"];
        [self rebuild:nullptr];
    } else if ([name hasSuffix:@", polarity"]) {
        const int i = [self speakerNamed:name];
        if (i >= 0)
            _polarities[static_cast<std::size_t>(i)] = item.UTF8String;
        [self rebuild:"selected speaker"];
    } else if ([name isEqualToString:@"Gain mode"]) {
        self.clipSafe = [item hasPrefix:@"Clip-safe"];
        [self rebuild:nullptr];
    } else if ([name isEqualToString:@"Speaker"]) {
        const NSInteger i = menu.indexOfSelectedItem;
        if (i >= 0 && static_cast<std::size_t>(i) < e::speakers.size())
            self.selected = static_cast<std::size_t>(i);
        [self rebuild:nullptr];
    }
}

- (void)startBank {
    self.stage = Stage::bank;
    self.playing = 1;
    self.other = 3;
    self.playingRight = NO;
    self.clipSafe = NO;
    [self rebuild:nullptr];
}
- (void)startNoFilter:(id)sender {
    (void)sender;
    [self note:@"Walkthrough: no filter loaded"];
    self.stage = Stage::no_filter;
    self.clipSafe = self.findingOpen = self.adjustOpen = NO;
    [self rebuild:nullptr];
}
- (void)startComparing:(id)sender {
    (void)sender;
    [self note:@"Walkthrough: comparing B and D"];
    self.findingOpen = self.adjustOpen = NO;
    [self startBank];
}
- (void)startVersions:(id)sender {
    (void)sender;
    [self note:@"Walkthrough: the file changed (Before and Now)"];
    self.stage = Stage::versions;
    self.playing = 1;
    self.other = 0;
    self.playingRight = NO;
    self.findingOpen = self.adjustOpen = NO;
    [self rebuild:nullptr];
}
- (void)size:(NSMenuItem*)item {
    self.width = static_cast<int>(item.tag);
    self.height = self.width == 560 ? 640 : 680;
    [self note:[@"Walkthrough: window " stringByAppendingString:item.title]];
    [self rebuild:nullptr];
}
- (void)windowWillClose:(NSNotification*)notification {
    (void)notification;
    [NSApp terminate:nil];
}
@end

// Every task's states, built and laid out once without a person, so that CI
// catches a walkthrough that would fail on jrp's Mac.
void check_try(OptionETry* walk) {
    [walk startNoFilter:nil];
    walk.stage = Stage::single;
    [walk rebuild:nullptr];
    [walk startComparing:nil];
    walk.other = 2; // Change D… ▸ C · Quiet: the candidate's warning.
    [walk rebuild:nullptr];
    walk.adjustOpen = walk.findingOpen = YES;
    [walk rebuild:"selected speaker"];
    std::swap(walk->_playing, walk->_other); // Play C, before Clip-safe.
    walk.playingRight = YES;
    [walk rebuild:nullptr];
    walk.selected = 2; // Left mid, where C and B differ little.
    [walk rebuild:nullptr];
    [walk setSpeaker:2 trim:YES value:-5]; // Left mid's trim, kept across switching.
    std::swap(walk->_playing, walk->_other);
    walk.playingRight = NO;
    [walk rebuild:"selected speaker"];
    walk.stage = Stage::reverb;
    [walk rebuild:nullptr];
    walk.clipSafe = YES;
    [walk rebuild:nullptr];
    [walk startVersions:nil];
    walk.keptBefore = YES;
    walk.stage = Stage::kept;
    [walk rebuild:nullptr];
    for (const int width : {760, 960, 560}) {
        walk.width = width;
        walk.height = width == 560 ? 640 : 680;
        [walk startComparing:nil];
    }
}

int run_try(bool check) {
    OptionETry* walk = [[OptionETry alloc] init];
    walk.width = 560;
    walk.height = 640;
    walk.selected = 4;
    walk.window =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 560, 640)
                                    styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                              NSWindowStyleMaskMiniaturizable
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    walk.window.title = @"Convolver (mock-up for the walkthrough)";
    walk.window.delegate = walk;
    NSMenu* bar = [[NSMenu alloc] init];
    NSMenuItem* app = [bar addItemWithTitle:@"" action:nil keyEquivalent:@""];
    app.submenu = [[NSMenu alloc] init];
    [app.submenu addItemWithTitle:@"Quit" action:@selector(terminate:) keyEquivalent:@"q"];
    NSMenuItem* steps = [bar addItemWithTitle:@"Walkthrough" action:nil keyEquivalent:@""];
    steps.submenu = [[NSMenu alloc] initWithTitle:@"Walkthrough"];
    const struct {
        NSString* title;
        SEL action;
        NSString* key;
        NSInteger tag;
    } items[] = {
        {@"Start: No Filter Loaded", @selector(startNoFilter:), @"1", 0},
        {@"Start: Comparing B and D", @selector(startComparing:), @"2", 0},
        {@"Start: The File Changed (Before and Now)", @selector(startVersions:), @"3", 0},
        {@"Window 560 × 640", @selector(size:), @"5", 560},
        {@"Window 760 × 680", @selector(size:), @"7", 760},
        {@"Window 960 × 680", @selector(size:), @"9", 960},
    };
    for (const auto& item : items) {
        NSMenuItem* entry = [steps.submenu addItemWithTitle:item.title
                                                     action:item.action
                                              keyEquivalent:item.key];
        entry.target = walk;
        entry.tag = item.tag;
    }
    NSApp.mainMenu = bar;
    if (check) {
        check_try(walk);
        std::printf("The walkthrough's states all built.\n");
        return 0;
    }
    [walk startNoFilter:nil];
    [walk.window center];
    [walk.window makeKeyAndOrderFront:nil];
    [NSApp activate];
    [walk note:@"Ready. The Walkthrough menu sets each task's start (Command-1, 2, 3)."];
    [NSApp run];
    return 0;
}

int main(int argc, const char* argv[]) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
        if (argc > 1 && std::string(argv[1]) == "--try")
            return run_try(argc > 2 && std::string(argv[2]) == "--check");
        [NSApp finishLaunching];
        NSString* folder = argc > 1 ? ns(argv[1]) : @"option-e";
        [[NSFileManager defaultManager] createDirectoryAtPath:folder
                                  withIntermediateDirectories:YES
                                                   attributes:nil
                                                        error:nil];
        NSMutableString* report = [NSMutableString string];
        [report appendFormat:
                    @"# Option E with native controls (PLUG-101, step 0)\n\n"
                     "macOS %@; system font %.0f pt, small %.0f pt; margins %.0f at the sides "
                     "and %.0f above and below, gaps %.0f; the plot's curves at least %.0f pt; "
                     "Full Keyboard Access %@.\n\n"
                     "Needs: the height with the plot at its least. Top and Playback stay in "
                     "view; the Middle (plot, finding, selected speaker) is what would scroll "
                     "where the window cannot grow.\n\n",
                    [[NSProcessInfo processInfo] operatingSystemVersionString],
                    [NSFont systemFontSize], [NSFont smallSystemFontSize], e::margin,
                    e::margin_vertical, e::gap, e::plot_least,
                    NSApp.fullKeyboardAccessEnabled ? @"on" : @"off"];
        [report appendString:@"| Mock-up | Size | Needs | Top | Middle | Playback | Plot's "
                             @"curves at the size | Rows too wide |\n| --- | --- | --- | --- | "
                             @"--- | --- | --- | --- |\n"];
        NSMutableString* detail = [NSMutableString string];
        NSMutableString* spoken_report = [NSMutableString
            stringWithString:@"\n# Accessible names on macOS (PLUG-101, step 0)\n\nAs the "
                             @"accessibility API reads each control: its role and name. ! marks "
                             @"a control without a name of its own.\n"];
        int failures = 0;
        for (const e::Scenario& s : e::scenarios) {
            // Laid out at its size in a real, active window; what it needs is
            // measured from the layout itself: the window's height less what
            // the plot has beyond its least.
            squeezable.clear();
            Built b = build(s);
            NSWindow* window =
                [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, s.width, s.height)
                                            styleMask:NSWindowStyleMaskTitled
                                              backing:NSBackingStoreBuffered
                                                defer:NO];
            window.releasedWhenClosed = NO;
            window.contentView = b.root;
            [window setContentSize:NSMakeSize(s.width, s.height)];
            [window makeKeyAndOrderFront:nil];
            [NSApp activate];
            [window layoutIfNeeded];
            [b.root layoutSubtreeIfNeeded];
            const CGFloat spare = NSHeight(b.plot.frame) - (e::plot_least + e::axis_bottom);
            const CGFloat needs = NSHeight(b.root.frame) - spare;
            const CGFloat curves = NSHeight(b.plot.frame) - e::axis_bottom;
            // Each region's share, its gaps included; the margins go to the
            // top and playback, which stay in view.
            CGFloat region[3] = {e::margin_vertical, -spare, e::margin_vertical - e::gap};
            for (const auto& section : b.sections)
                if (section.region < 3)
                    region[section.region] += NSHeight(section.view.frame) + e::gap;
            std::string too_wide;
            [detail appendFormat:@"\n## %@ (%d × %d): %@\n\n| Section | Region | Height |\n| "
                                 @"--- | --- | --- |\n",
                                 ns(s.id), s.width, s.height, ns(s.what)];
            NSArray<NSString*>* regions = @[ @"top", @"middle", @"playback", @"right column" ];
            for (const auto& section : b.sections)
                [detail appendFormat:@"| %@ | %@ | %.0f |\n", ns(section.name),
                                     regions[static_cast<NSUInteger>(section.region)],
                                     NSHeight(section.view.frame)];
            [detail
                appendString:@"\n| Row | Natural width | Width it has |\n| --- | --- | --- |\n"];
            std::string cut;
            for (const auto& [name, view, available, cuts] : b.rows) {
                // The row's natural width: its fitting size without the
                // window's width constraint on the row itself.
                NSMutableArray<NSLayoutConstraint*>* widths = [NSMutableArray array];
                for (NSLayoutConstraint* c in view.constraints)
                    if (c.firstAttribute == NSLayoutAttributeWidth && c.secondItem == nil &&
                        c.firstItem == view && c.relation == NSLayoutRelationEqual)
                        [widths addObject:c];
                [NSLayoutConstraint deactivateConstraints:widths];
                CGFloat natural = view.fittingSize.width;
                for (const auto& [squeezed, least] : squeezable)
                    if ([squeezed isDescendantOf:view])
                        natural -= std::max<CGFloat>(0, squeezed.fittingSize.width - least);
                [NSLayoutConstraint activateConstraints:widths];
                [detail appendFormat:@"| %@ | %.0f | %.0f |\n", ns(name), natural, available];
                if (natural > available + 0.5 && cuts)
                    cut += (cut.empty() ? "" : ", ") + name + " (" +
                           std::to_string(static_cast<int>(std::lround(natural))) + ")";
                else if (natural > available + 0.5)
                    too_wide += (too_wide.empty() ? "" : ", ") + name + " (" +
                                std::to_string(static_cast<int>(std::lround(natural))) + ")";
            }
            [b.root layoutSubtreeIfNeeded];
            const bool fits = needs <= s.height + 0.5 && too_wide.empty();
            [report appendFormat:@"| %@%@ | %d × %d | %.0f%@ | %.0f | %.0f | %.0f | %.0f | %@ |\n",
                                 ns(s.id), s.expect_fit ? @"" : @" (made to overflow)", s.width,
                                 s.height, needs, needs > s.height + 0.5 ? @" (does not fit)" : @"",
                                 region[0], region[1], region[2], curves,
                                 too_wide.empty() && cut.empty()
                                     ? @"none"
                                     : ns(too_wide + (cut.empty()
                                                          ? ""
                                                          : (too_wide.empty() ? "" : "; ") +
                                                                std::string("cut short: ") + cut))];
            if (s.expect_fit && !fits)
                ++failures;
            std::vector<Spoken> names;
            audit(b.root, names);
            int nameless = 0;
            [spoken_report appendFormat:@"\n## %@\n\n| Role | Name |\n| --- | --- |\n", ns(s.id)];
            for (const Spoken& n : names) {
                [spoken_report appendFormat:@"| %@ | %@%@ |\n", ns(n.role),
                                            n.nameless ? @"! " : @"", ns(n.name)];
                nameless += n.nameless;
            }
            // What Tab reaches, from the first key view round the loop.
            [window recalculateKeyViewLoop];
            int reached = 0;
            NSView* first = [b.root nextValidKeyView];
            for (NSView* v = first; v && reached < 400; v = [v nextValidKeyView]) {
                ++reached;
                if ([v nextValidKeyView] == first)
                    break;
            }
            [detail appendFormat:@"\nAccessibility: %zu controls, %d without a name of their "
                                 @"own; Tab reaches %d.\n",
                                 names.size(), nameless, reached];
            for (NSString* look in @[ NSAppearanceNameAqua, NSAppearanceNameDarkAqua ]) {
                window.appearance = [NSAppearance appearanceNamed:look];
                [b.root layoutSubtreeIfNeeded];
                NSString* file = [folder
                    stringByAppendingPathComponent:
                        [NSString stringWithFormat:@"%@-%@.png", ns(s.id),
                                                   [look isEqualToString:NSAppearanceNameAqua]
                                                       ? @"light"
                                                       : @"dark"]];
                __block bool wrote = false;
                OptionEBackground* root = b.root;
                [window.appearance performAsCurrentDrawingAppearance:^{
                  wrote = write_png(root, file);
                }];
                if (!wrote)
                    std::fprintf(stderr, "Could not write %s\n", file.UTF8String);
            }
            [window close];
        }
        // Contrast of what the window draws, each over what it is drawn on
        // in that appearance, against WCAG 2.2's minimums.
        [report appendString:
                    @"\n## Contrast\n\nWCAG 2.2 AA: text 4.5:1 (large text, 18 pt or 14 pt "
                    @"bold, 3:1); curves, outlines and other graphics that carry meaning 3:1. "
                    @"Increase Contrast is not measured: naming its appearance gives ordinary "
                    @"Aqua and Dark Aqua (run 1 of 13 December 2026, and jrp's check).\n\n| "
                    @"Colour | On | Needs | Light | Dark |\n| --- | --- | --- | --- | --- |\n"];
        struct Pairing {
            NSString* name;
            NSColor* fore;
            NSString* on;
            NSColor* back; // Composited over the window's background.
            double needs;
        };
        NSColor* window_colour = [NSColor windowBackgroundColor];
        NSColor* plot = [NSColor textBackgroundColor];
        NSColor* accent = [NSColor controlAccentColor];
        const Pairing pairs[] = {
            {@"Label text", [NSColor labelColor], @"window", window_colour, 4.5},
            {@"Secondary text (label at 70%)", secondary_text(), @"window", window_colour, 4.5},
            {@"secondaryLabelColor", [NSColor secondaryLabelColor], @"window", window_colour, 4.5},
            {@"Playing side's text (label)", [NSColor labelColor], @"accent at 8%",
             with_alpha(accent, 0.08), 4.5},
            {@"Playing side's detail (label at 70%)", secondary_text(), @"accent at 8%",
             with_alpha(accent, 0.08), 4.5},
            {@"Playing side's outline (accent)", accent, @"window", window_colour, 3},
            {@"Problem text (label)", [NSColor labelColor], @"red at 12%",
             with_alpha([NSColor systemRedColor], 0.12), 4.5},
            {@"Problem text (label)", [NSColor labelColor], @"orange at 12%",
             with_alpha([NSColor systemOrangeColor], 0.12), 4.5},
            {@"Curve 1 (accent)", accent, @"plot", plot, 3},
            {@"Curve 2, orange 35% darker in Light",
             darker_in_light([NSColor systemOrangeColor], 0.35), @"plot", plot, 3},
            {@"Curve 3, green 35% darker in Light",
             darker_in_light([NSColor systemGreenColor], 0.35), @"plot", plot, 3},
            {@"Difference curve (label)", [NSColor labelColor], @"plot", plot, 3},
            {@"Plot's figures and Mix's ends (label at 70%, 10 pt)", secondary_text(), @"window",
             window_colour, 4.5},
        };
        for (const Pairing& p : pairs) {
            [report appendFormat:@"| %@ | %@ | %.1f:1 |", p.name, p.on, p.needs];
            for (NSAppearanceName look in @[ NSAppearanceNameAqua, NSAppearanceNameDarkAqua ]) {
                NSAppearance* appearance = [NSAppearance appearanceNamed:look];
                const Rgb window_rgb = resolve(window_colour, appearance, {1, 1, 1});
                const Rgb back = resolve(p.back, appearance, window_rgb);
                const Rgb fore = resolve(p.fore, appearance, back);
                const double ratio = contrast(fore, back);
                [report
                    appendFormat:@" %.1f:1%@ |", ratio, ratio + 0.05 < p.needs ? @" (below)" : @""];
            }
            [report appendString:@"\n"];
        }
        [report appendString:detail];
        [report writeToFile:[folder stringByAppendingPathComponent:@"sizes.md"]
                 atomically:YES
                   encoding:NSUTF8StringEncoding
                      error:nil];
        [spoken_report writeToFile:[folder stringByAppendingPathComponent:@"accessibility.md"]
                        atomically:YES
                          encoding:NSUTF8StringEncoding
                             error:nil];
        std::fputs(report.UTF8String, stdout);
        std::fputs(spoken_report.UTF8String, stdout);
        std::printf("\n%d mock-ups meant to fit do not; pictures, sizes.md and accessibility.md "
                    "in %s\n",
                    failures, folder.UTF8String);
        return failures ? 1 : 0;
    }
}
