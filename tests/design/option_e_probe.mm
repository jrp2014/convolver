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
        const std::size_t chosen = e::legend_index(s);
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
        const std::size_t chosen = e::legend_index(s);
        const bool compared = s.question != nullptr;
        for (int pass = 0; pass < (compared ? 2 : 1); ++pass) {
            // Pass 0: the playing slot, solid; pass 1: the compared one, dashed.
            for (std::size_t speaker = 0; speaker < s.legend; ++speaker) {
                NSBezierPath* curve = [NSBezierPath bezierPath];
                for (int i = 0; i <= 160; ++i) {
                    const double f = 20 * std::pow(10.0, 3.0 * i / 160);
                    double level = e::base_db(speaker, f) + s.curve_offset_db[speaker];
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
// `words` broken before a " · " where a line would be wider than `wide`, so
// that a long detail wraps to another line whole instead of being cut.
NSString* fit_lines(const char* words, NSFont* font, CGFloat wide) {
    NSArray<NSString*>* parts = [ns(words) componentsSeparatedByString:@" · "];
    NSMutableString* out = [NSMutableString string];
    NSMutableString* line = [NSMutableString string];
    for (NSString* part in parts) {
        NSString* longer = line.length ? [NSString stringWithFormat:@"%@ · %@", line, part] : part;
        if (line.length && [longer sizeWithAttributes:@{NSFontAttributeName : font}].width > wide) {
            [out appendFormat:@"%@ ·\n", line];
            [line setString:part];
        } else {
            [line setString:longer];
        }
    }
    [out appendString:line];
    return out;
}

NSView* playing_side(const e::Side& who, CGFloat wide) {
    NSTextField* title = text([NSString stringWithFormat:@"Playing %@", ns(who.name)],
                              semibold([NSFont systemFontSize]), [NSColor labelColor]);
    title.lineBreakMode = NSLineBreakByTruncatingMiddle;
    stretches(title);
    NSStackView* top =
        row(@[ symbol(@"checkmark.circle.fill", [NSColor controlAccentColor], nil), title ], 4);
    NSTextField* detail =
        [NSTextField labelWithString:fit_lines(who.detail, small_font(), wide - 20)];
    detail.font = small_font();
    detail.textColor = secondary_text();
    detail.maximumNumberOfLines = 0;
    detail.translatesAutoresizingMaskIntoConstraints = NO;
    NSBox* box = boxed(column(@[ top, detail ], 2), [NSColor controlAccentColor], 1.5);
    box.accessibilityElement = YES;
    box.accessibilityRole = NSAccessibilityStaticTextRole;
    box.accessibilityLabel =
        [NSString stringWithFormat:@"Playing %@, %@", ns(who.name), ns(who.detail)];
    return box;
}
// The other side: a button that says what pressing it does.
NSButton* play_side(const e::Side& who, CGFloat wide) {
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
                                      initWithString:fit_lines(who.detail, small_font(), wide - 24)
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
    NSStackView* heading = row(
        @[ question, spacer(), check("Match levels", s.matched), push("Start Blind Test") ], 10);
    fixed_width(heading, wide);
    width_matters(b, "comparison heading", heading, wide);
    // Two equal slots, the playing one and the one Play switches to, then
    // (in a bank) a menu of its own that changes the compared slot without
    // playing it: 192 + 8 + 192 + 8 + 120 at 560.
    const CGFloat side_wide = s.change_menu ? (wide - 8 - 8 - 120) / 2 : (wide - 8) / 2;
    NSView* playing = playing_side(s.playing, side_wide);
    NSButton* play = play_side(s.other, side_wide);
    // Each slot keeps its side when the other plays.
    NSMutableArray<NSView*>* sides = s.playing_right
                                         ? [NSMutableArray arrayWithObjects:play, playing, nil]
                                         : [NSMutableArray arrayWithObjects:playing, play, nil];
    CGFloat slot = (wide - 8) / 2;
    if (s.change_menu) {
        NSPopUpButton* change =
            pull_down("Compare with…",
                      @"Compare with: choose another filter to compare with the one playing; "
                      @"does not play it",
                      @[ @"A · Original", @"C · Quiet", @"D · Reference" ]);
        fixed_width(change, 120);
        // The menu's own width, measured against the 120 it has.
        width_matters(b, "Compare with… menu", change, 120);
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
    (void)slot;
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
    // One Delay box in the unit chosen; changing the unit keeps the time.
    NSArray<NSView*>* delay = @[
        text("Delay:", body_font(), secondary_text()),
        number(s.delay_in_ms ? sp.delay_ms : sp.delay_samples, 52,
               [who stringByAppendingString:s.delay_in_ms ? @", delay, ms" : @", delay, samples"]),
        menu(s.delay_in_ms ? "ms" : "samples", [who stringByAppendingString:@", delay unit"],
             @[ @"samples", @"ms" ])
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
    NSTextField* equivalent =
        text(s.delay_in_ms ? [NSString stringWithFormat:@"= %@ samples", ns(sp.delay_samples)]
                           : [NSString stringWithFormat:@"= %@ ms", ns(sp.delay_ms)],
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
    std::string note = beside ? std::string()
                              : std::string("Delay ") + sp.delay_samples +
                                    " samples = " + sp.delay_ms + " ms at 48 kHz. ";
    note += "Peak so far " + std::to_string(below) + " dB below clipping (−" +
            std::to_string(below) + ".0 dBFS).";
    if (s.question)
        note += " Speaker settings apply to every filter in the bank.";
    // Adjust always names the speaker it changes.
    (void)heading;
    NSMutableArray<NSView*>* lines = [NSMutableArray array];
    [lines addObject:text([@"Adjusting " stringByAppendingString:who],
                          semibold([NSFont systemFontSize]), [NSColor labelColor])];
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
                menu(s.selected % 2 ? "2 (Right)" : s.input, @"Input",
                     @[ @"1 (Left)", @"2 (Right)", @"Both" ])
            ],
            8);
        fixed_width(view_row, wide);
        width_matters(b, "views and input", view_row, wide);
        add(b, "views and input", 1, view_row);
    }
    if (s.legend > 0) {
        NSMutableArray<NSView*>* entries = [NSMutableArray array];
        NSArray<NSColor*>* colours = curve_colours();
        const std::size_t chosen = e::legend_index(s);
        const CGFloat each = (wide - 2 * 12) / s.legend;
        b.legend_radios = [[OptionERadios alloc] init];
        NSMutableArray<NSButton*>* radios = [NSMutableArray array];
        for (std::size_t i = 0; i < s.legend; ++i) {
            const e::Speaker& sp = s.speaker_list[e::legend_speaker(s, i)];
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
            menu(s.plot_shows, @"Plot shows", @[ @"Effective response", @"Filter only" ]), spacer()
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
// Every word the window shows, checked where it is drawn rather than from
// the rows listed: a control or label past the window's edge, or words
// cut off without an ellipsis, fail; words cut short with an ellipsis
// (names, by design) are reported, so that none is cut unseen.
std::string short_words(NSString* words) {
    NSString* one = [[words componentsSeparatedByString:@"\n"] firstObject];
    return one.length > 36 ? std::string([one substringToIndex:35].UTF8String) + "…"
                           : std::string(one.UTF8String);
}
void find_cuts(NSView* root, NSView* view, std::string& fails, std::string& cut) {
    for (NSView* child in view.subviews) {
        if (child.hidden)
            continue;
        NSString* words = [child isKindOfClass:[NSTextField class]]
                              ? ((NSTextField*)child).stringValue
                          : [child isKindOfClass:[NSButton class]] ? ((NSButton*)child).title
                                                                   : nil;
        const NSRect at = [child convertRect:child.bounds toView:root];
        const auto add = [](std::string& to, const std::string& what) {
            if (to.find(what) == std::string::npos)
                to += (to.empty() ? "" : ", ") + what;
        };
        if ((NSMaxX(at) > NSWidth(root.bounds) + 0.5 || NSMinX(at) < -0.5) && NSWidth(at) > 0.5)
            add(fails,
                "past the window's edge: " +
                    (words.length ? short_words(words) : std::string(child.className.UTF8String)));
        else if (words.length && [child isKindOfClass:[NSControl class]]) {
            NSCell* cell = ((NSControl*)child).cell;
            const CGFloat wide = NSWidth(child.bounds), high = NSHeight(child.bounds);
            // A button's words against the room its cell gives them (a
            // menu's cell size is its widest item, not what it shows).
            const bool button = [child isKindOfClass:[NSButton class]];
            const CGFloat room = NSWidth([cell titleRectForBounds:child.bounds]);
            const CGFloat needed =
                [child isKindOfClass:[NSPopUpButton class]]
                    ? [words sizeWithAttributes:@{NSFontAttributeName : cell.font}].width
                : button ? ((NSButton*)child).attributedTitle.size.width
                         : 0;
            const bool over =
                button ? needed > room + 0.5
                : cell.wraps
                    ? [cell cellSizeForBounds:NSMakeRect(0, 0, wide, CGFLOAT_MAX)].height > high + 1
                    : cell.cellSize.width > wide + 0.5;
            const NSLineBreakMode mode = cell.lineBreakMode;
            const bool ellipsis = mode == NSLineBreakByTruncatingTail ||
                                  mode == NSLineBreakByTruncatingMiddle ||
                                  mode == NSLineBreakByTruncatingHead;
            if (over && ellipsis && !cell.wraps)
                add(cut, short_words(words));
            else if (over)
                add(fails, "cut off: " + short_words(words));
        }
        find_cuts(root, child, fails, cut);
    }
}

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
//   option_e_probe --try            the window, for a person
//   option_e_probe --try --check    the journeys, checked without a person
//
// One window at 560 x 640 whose supported controls do what the design says,
// for a listener new to Convolver to attempt the five tasks; the controls
// it does not model are dimmed, with a tool tip that says so. Nothing
// plays. The Walkthrough menu sets each task's start and the window's
// size; every action is printed with its time, as notes for the session.
// --check repeats each journey, prints PASS or FAIL for what it checks,
// keeps a picture of each step in option-e/walkthrough/ and exits with 1
// on any failure. A throwaway tool, removed with the probes.

namespace {

// A slot of the mock bank. Its curve differs from B's by `off` (the slot
// less B), so any pair's difference is one slot's less the other's; `peak`
// is how far its loudest speaker's output could go above clipping at full
// input with the content's trims (Left bass), negative for room to spare.
struct TrySlot {
    std::string name;
    std::string version; // "Version 3", "Uncorrected", or empty.
    double match_db;     // Its level matching.
    e::Change off;
    double peak_db;
};

enum class Stage { no_filter, single, reverb, bank, versions, kept };

const double sample_rate_khz = 48.0;
const double trim_least = -24, trim_most = 12, delay_most_ms = 50; // The plan's ranges.
// A slot warns that it could clip from 1 dB over at full input, as the
// mock-ups always have (B's 0.3 dB never warned); Clip-safe lowers any
// slot over 0 dB.
const double warn_from_db = 0.95;

std::string letter(const std::string& name) {
    return name.substr(0, name.find(' '));
}
std::string figure(double db) {
    char text[16];
    std::snprintf(text, sizeof text, "%.1f", std::fabs(db));
    return text;
}
// A signed figure as the window shows it: "−2.0", "0.0", "+1.5".
std::string signed_figure(double db, bool plus = false) {
    return (db < -0.04 ? "−" : (plus && db > 0.04 ? "+" : "")) + figure(db);
}
double parse_number(NSString* text) {
    return [[text stringByReplacingOccurrencesOfString:@"−" withString:@"-"] doubleValue];
}
// The first view under `view` of the kind `kind` (any, if nil) whose
// accessible name or title starts with `name`, or is `name` if `exact`.
NSView* find_control(NSView* view, NSString* name, Class kind = nil, bool exact = false) {
    for (NSView* child in view.subviews) {
        NSString* spoken = child.accessibilityLabel;
        NSString* title = [child isKindOfClass:[NSButton class]] ? ((NSButton*)child).title : nil;
        const bool named = exact ? [spoken isEqualToString:name] || [title isEqualToString:name]
                                 : [spoken hasPrefix:name] || [title hasPrefix:name];
        if (named && (!kind || [child isKindOfClass:kind]))
            return child;
        if (NSView* found = find_control(child, name, kind, exact))
            return found;
    }
    return nil;
}
// The words of every label under `view`, one after another.
void all_words(NSView* view, NSMutableString* out) {
    for (NSView* child in view.subviews) {
        if ([child isKindOfClass:[NSTextField class]])
            [out appendFormat:@"%@\n", ((NSTextField*)child).stringValue];
        else if ([child isKindOfClass:[NSButton class]])
            [out appendFormat:@"%@\n", ((NSButton*)child).title];
        all_words(child, out);
    }
}

} // namespace

@interface OptionETry : NSObject <NSWindowDelegate> {
  @public // A throwaway tool: --check reads its state directly.
    int _playing, _other;
    std::vector<TrySlot> _bank, _versions;
    std::array<double, 6> _trim; // dB.
    std::array<int, 6> _delay;   // Samples at 48 kHz.
    std::array<bool, 6> _inverted;
    int _failures;
    Built _built;
    e::Scenario _scenario;
    std::string _headline, _try, _rest, _quiet, _description, _keep_note;
    std::string _playing_name, _playing_detail, _other_name, _other_detail;
    std::string _candidate_headline, _candidate_detail, _playing_headline, _playing_problem;
    std::array<e::Problem, 1> _playing_clips;
    e::Problem _candidate;
    std::array<e::Speaker, 6> _speakers;
    std::array<std::string, 6> _trims, _delays, _delays_ms;
    std::string _waiting; // A version on disk, not loaded ("19:51"), or empty.
    NSScrollView* _scroll;
    int _shown_stage; // The stage last shown: its scroll position is kept.
}
@property(nonatomic, strong) NSWindow* window;
@property(nonatomic) Stage stage;
@property(nonatomic) int playing, other; // Indexes into the slots in use.
@property(nonatomic) BOOL clipSafe, findingOpen, adjustOpen, keptBefore, playingRight;
@property(nonatomic) BOOL matched, delayInMs, filterOnly;
@property(nonatomic) std::size_t selected;
@property(nonatomic) int width, height;
@end

@implementation OptionETry

- (instancetype)init {
    self = [super init];
    _bank = {
        {"A · Original", "Version 1", -2.2, {1, 1200, 1.5, 1.2, 0}, -3.0},
        {"B · Revised", "Version 3", -1.6, {0, 1000, 0, 1, 0}, 0.3},
        {"C · Quiet", "Version 1", -4.0, {0, 28, 4.9, 1.5, -4.0}, 2.5},
        {"D · Reference", "Uncorrected", 0.0, {2, 9000, 1.0, 1.0, 0}, -3.0},
    };
    for (std::size_t i = 0; i < e::speakers.size(); ++i) {
        _speakers[i] = e::speakers[i];
        _trim[i] = parse_number(ns(e::speakers[i].trim));
        _delay[i] = std::atoi(e::speakers[i].delay_samples);
        _inverted[i] = std::string(e::speakers[i].polarity) == "Inverted";
    }
    self.matched = YES;
    self.selected = 4;
    self.width = 560;
    self.height = 640;
    _shown_stage = -1;
    _waiting = "19:51";
    [self setVersionsBefore:"19:42" now:"19:47"];
    return self;
}
- (void)setVersionsBefore:(const char*)before now:(const char*)now {
    _versions = {
        {std::string("Before (") + before + ")", "", 0.0, {0, 1000, 0, 1, 0}, -3.0},
        {std::string("Now (") + now + ")", "", -0.4, {0, 63, -1.8, 2.2, 0}, -3.0},
    };
}

- (void)note:(NSString*)what {
    NSDateFormatter* clock = [[NSDateFormatter alloc] init];
    clock.dateFormat = @"HH:mm:ss";
    std::printf("%s  %s\n", [clock stringFromDate:[NSDate date]].UTF8String, what.UTF8String);
    std::fflush(stdout);
}

- (std::vector<TrySlot>&)slots {
    return self.stage == Stage::versions ? _versions : _bank;
}
// A slot's line under its name: its version and its level matching.
- (std::string)detailOf:(const TrySlot&)slot {
    std::string match =
        self.matched ? "matched " + signed_figure(slot.match_db) + " dB" : "not level-matched";
    if (slot.version.empty()) {
        match[0] = static_cast<char>(std::toupper(match[0]));
        return match;
    }
    return slot.version + " · " + match;
}
// How far a slot could go above clipping with the speakers' trims now,
// and on which speaker.
- (double)peakOf:(const TrySlot&)slot speaker:(std::size_t*)where {
    double most = -100;
    for (std::size_t i = 0; i < _trim.size(); ++i) {
        // The content's peak is on Left bass; the others have 3 dB to spare.
        const double at_default = i == 0 ? slot.peak_db : -3.0;
        const double peak = at_default + _trim[i] - parse_number(ns(e::speakers[i].trim));
        if (peak > most) {
            most = peak;
            if (where)
                *where = i;
        }
    }
    return most;
}
// What Clip-safe does to one slot: "C plays 2.5 dB lower", "D is unchanged".
- (std::string)clipSafeEffect:(const TrySlot&)slot {
    const double peak = [self peakOf:slot speaker:nullptr];
    return letter(slot.name) +
           (peak > 0.04 ? " plays " + figure(peak) + " dB lower" : std::string(" is unchanged"));
}

// The scenario the window shows now.
- (void)compose {
    switch (self.stage) {
    case Stage::no_filter:
        _scenario = e::scenarios[5];
        break;
    case Stage::reverb:
        _scenario = e::scenarios[2];
        break;
    case Stage::single:
    case Stage::kept:
        _scenario = e::scenarios[3];
        if (self.stage == Stage::kept) {
            // Keep means keep: the version on disk waits for Reload.
            const std::string kept = self.keptBefore ? _versions[0].name : _versions[1].name;
            _description = "Playing " + kept + ".";
            if (!_waiting.empty())
                _description += " The " + _waiting +
                                " version is on disk. Choose Reload to hear it. Auto-Reload "
                                "resumes on the next save.";
            _scenario.description = _description.c_str();
        }
        break;
    case Stage::bank:
    case Stage::versions: {
        const bool bank = self.stage == Stage::bank;
        _scenario = bank ? e::scenarios[0] : e::scenarios[4];
        std::vector<TrySlot>& slots = [self slots];
        const TrySlot& p = slots[static_cast<std::size_t>(self.playing)];
        const TrySlot& o = slots[static_cast<std::size_t>(self.other)];
        _playing_name = p.name;
        _other_name = o.name;
        _playing_detail = [self detailOf:p];
        _other_detail = [self detailOf:o];
        _scenario.playing = {_playing_name.c_str(), _playing_detail.c_str()};
        _scenario.other = {_other_name.c_str(), _other_detail.c_str()};
        _scenario.playing_right = self.playingRight;
        _scenario.matched = self.matched;
        // The pair's difference: the playing slot less the compared one.
        e::Change d = p.off;
        d.speaker2 = o.off.speaker;
        d.hz2 = o.off.hz;
        d.db2 = -o.off.db;
        d.q2 = o.off.q;
        d.shelf2_db = -o.off.shelf_db;
        _scenario.change = d;
        // The finding follows the selected speaker (a right-hand speaker
        // shares its left-hand twin's curve).
        const std::size_t here = self.selected / 2;
        const auto differs = [](const TrySlot& slot) {
            return slot.off.db != 0 || slot.off.shelf_db != 0;
        };
        const bool p_here = p.off.speaker == here && differs(p);
        const bool o_here = o.off.speaker == here && differs(o);
        const bool any = p_here || o_here;
        const bool first = any ? p_here && (!o_here || std::fabs(p.off.db) >= std::fabs(o.off.db))
                               : std::fabs(p.off.db) >= std::fabs(o.off.db);
        const e::Change& big = first ? p.off : o.off;
        // Playing less compared, at the bump and above 200 Hz.
        const double db = first ? big.db : -big.db;
        const double shelf = first ? big.shelf_db : -big.shelf_db;
        const std::string pl = letter(p.name), ol = letter(o.name);
        const std::string band = big.hz < 250 ? "bass" : big.hz < 4000 ? "level" : "treble";
        const char* who = e::speakers[self.selected].name;
        const char* there = e::speakers[e::legend_speakers[big.speaker] + self.selected % 2].name;
        char hz[24];
        std::snprintf(hz, sizeof hz, big.hz >= 1000 ? "%.0f kHz" : "%.0f Hz",
                      big.hz >= 1000 ? big.hz / 1000 : big.hz);
        if (any) {
            // The subject is the slot with less; the clause about the level
            // above 200 Hz is about the same subject.
            const std::string subject = db < 0 ? pl : ol, object = db < 0 ? ol : pl;
            const double subject_shelf = db < 0 ? shelf : -shelf;
            _headline = std::string(who) + ": " + subject + " has " + figure(db) + " dB less " +
                        band + " than " + object + " around " + hz;
            if (shelf != 0)
                _headline += ", and " + figure(shelf) + " dB " +
                             (subject_shelf < 0 ? "less" : "more") + " level above 200 Hz";
            _headline += ".";
        } else if (differs(p) || differs(o)) {
            _headline = std::string(who) + ": " + pl + " and " + ol +
                        " differ by under 0.3 dB here. They differ most on " + there + ".";
        } else {
            _headline = "The two differ by under 0.3 dB everywhere.";
        }
        // A slot that could clip, playing or compared, while Clip-safe is off.
        std::size_t worst = 0;
        const double o_peak = [self peakOf:o speaker:&worst];
        const bool other_clips = bank && !self.clipSafe && o_peak > warn_from_db;
        _try = other_clips ? "Use Clip-safe above first, then press Play " + ol + " on " +
                                 (band == "bass" ? "a track with deep bass." : "the same track.")
               : !any      ? "Select " + std::string(there) + " to see it."
                           : "Try switching between " + pl + " and " + ol + " on " +
                                 (band == "bass"     ? "a steady bass line."
                                  : band == "treble" ? "cymbals or a bright vocal."
                                                     : "a voice.");
        _rest = self.matched
                    ? "After level matching. Speaker settings are the same for both."
                    : "Without level matching: the louder one often sounds better, whichever "
                      "it is.";
        _scenario.finding.headline = _headline.c_str();
        _scenario.finding.try_this = _try.c_str();
        _scenario.finding.might_mean =
            "Might mean: a change in tone you may or may not hear; only listening tells which "
            "you prefer.";
        _scenario.finding.rest = _rest.c_str();
        _scenario.candidate = nullptr;
        _scenario.problems = {};
        if (bank) {
            const std::string effects = [self clipSafeEffect:p] + ", " + [self clipSafeEffect:o];
            if (other_clips) {
                _candidate = e::c_could_clip;
                _candidate_headline = ol + " could clip " + e::speakers[worst].name + " by up to " +
                                      figure(o_peak) + " dB at full input.";
                _candidate_detail = "Use Clip-safe sets Gain mode to Clip-safe: " + effects +
                                    ". Nothing has "
                                    "switched.";
                _candidate.headline = _candidate_headline.c_str();
                _candidate.detail = _candidate_detail.c_str();
                _scenario.candidate = &_candidate;
            }
            std::size_t p_worst = 0;
            const double p_peak = [self peakOf:p speaker:&p_worst];
            if (!self.clipSafe && p_peak > warn_from_db) {
                _playing_headline = pl + ", which is playing, could clip " +
                                    e::speakers[p_worst].name + " by up to " + figure(p_peak) +
                                    " dB at full input.";
                _playing_problem = "Use Clip-safe sets Gain mode to Clip-safe: " + effects + ".";
                _playing_clips = {{{e::Tone::warning, _playing_headline.c_str(),
                                    _playing_problem.c_str(), "Use Clip-safe"}}};
                _scenario.problems = _playing_clips;
            }
            if (self.clipSafe) {
                _scenario.gain_mode = "Clip-safe (Static)";
                _quiet = "Clip-safe: " + [self clipSafeEffect:p] + " and " +
                         [self clipSafeEffect:o] +
                         ", so full-scale input cannot clip · delay 12.8 ms";
                _scenario.quiet = _quiet.c_str();
            }
        } else {
            _keep_note =
                _waiting.empty()
                    ? "Living room 48k.cfg reloaded; the version before is kept to compare. "
                      "Further changes replace Now."
                    : "Living room 48k.cfg changed again at " + _waiting +
                          "; that version is on disk. Choose Reload to hear it.";
            _scenario.keep_note = _keep_note.c_str();
        }
        break;
    }
    }
    // The speakers' settings, which every slot shares.
    for (std::size_t i = 0; i < _speakers.size(); ++i) {
        _trims[i] = signed_figure(_trim[i]);
        char text[32];
        std::snprintf(text, sizeof text, "%d", _delay[i]);
        _delays[i] = text;
        std::snprintf(text, sizeof text, "%.2f", _delay[i] / sample_rate_khz);
        _delays_ms[i] = text;
        _speakers[i].trim = _trims[i].c_str();
        _speakers[i].delay_samples = _delays[i].c_str();
        _speakers[i].delay_ms = _delays_ms[i].c_str();
        _speakers[i].polarity = _inverted[i] ? "Inverted" : "Normal";
    }
    _scenario.speaker_list = _speakers;
    _scenario.selected = self.selected;
    _scenario.delay_in_ms = self.delayInMs;
    _scenario.matched = self.matched;
    _scenario.plot_shows = self.filterOnly ? "Filter only" : "Effective response";
    // The effective response moves each curve by its speaker's trim; the
    // filter alone leaves the speakers' settings out.
    for (std::size_t i = 0; i < 3; ++i) {
        const std::size_t sp = e::legend_speaker(_scenario, i);
        const double content_trim = parse_number(ns(e::speakers[sp].trim));
        _scenario.curve_offset_db[i] = self.filterOnly ? -content_trim : _trim[sp] - content_trim;
    }
    _scenario.width = self.width;
    _scenario.height = self.height;
    _scenario.table = self.width >= 960;
    _scenario.strip = _scenario.strip && !_scenario.table;
    _scenario.cursor = _scenario.cursor || self.width >= 760;
    if (_scenario.cursor && !_scenario.cursor_line)
        _scenario.cursor_line = "Move the pointer over the plot to read a frequency.";
    _scenario.finding_open = self.findingOpen;
    _scenario.adjust_open = self.adjustOpen;
}

// The control that has the keyboard focus, by its accessible name.
- (NSString*)focusName {
    NSResponder* first = self.window.firstResponder;
    if ([first isKindOfClass:[NSTextView class]] && ((NSTextView*)first).isFieldEditor)
        first = (NSResponder*)((NSTextView*)first).delegate;
    if (![first isKindOfClass:[NSView class]])
        return nil;
    NSView* view = (NSView*)first;
    return view.accessibilityLabel.length          ? view.accessibilityLabel
           : [view isKindOfClass:[NSButton class]] ? ((NSButton*)view).title
                                                   : nil;
}

// Builds the window again from the state: the top and playback stay in
// view and the middle scrolls when the window is too short; the focus and
// the scroll position stay, unless `reveal` names a section to scroll to.
- (void)rebuild:(const char*)reveal {
    NSString* focus = [self focusName];
    // A new stage (Keep, Reload, another start) opens at the top.
    const bool same = _shown_stage == static_cast<int>(self.stage);
    _shown_stage = static_cast<int>(self.stage);
    const NSPoint scrolled = _scroll && same ? _scroll.contentView.bounds.origin : NSZeroPoint;
    [self compose];
    squeezable.clear();
    _built = build(_scenario);
    NSView* content = _built.root;
    NSView* shown = nil;
    _scroll = nil;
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
        _scroll = [[NSScrollView alloc] init];
        _scroll.translatesAutoresizingMaskIntoConstraints = NO;
        _scroll.hasVerticalScroller = YES;
        _scroll.drawsBackground = NO;
        _scroll.documentView = document;
        content = [[OptionEBackground alloc] init];
        for (NSView* part in @[ upper, _scroll, lower ])
            [content addSubview:part];
        NSClipView* clip = _scroll.contentView;
        [NSLayoutConstraint activateConstraints:@[
            [upper.topAnchor constraintEqualToAnchor:content.topAnchor],
            [upper.leadingAnchor constraintEqualToAnchor:content.leadingAnchor],
            [_scroll.topAnchor constraintEqualToAnchor:upper.bottomAnchor],
            [_scroll.leadingAnchor constraintEqualToAnchor:content.leadingAnchor],
            [_scroll.trailingAnchor constraintEqualToAnchor:content.trailingAnchor],
            [lower.topAnchor constraintEqualToAnchor:_scroll.bottomAnchor],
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
    // it keeps its height and the middle scrolls.
    CGFloat height = self.height;
    if (_scenario.table)
        height = std::max<CGFloat>(height, content.fittingSize.height);
    [self.window setContentSize:NSMakeSize(self.width, height)];
    [self hook:content];
    [content layoutSubtreeIfNeeded];
    [self hook:content]; // Again for what layout made: the table's rows.
    if (shown) {
        [shown scrollRectToVisible:shown.bounds];
    } else if (_scroll) {
        [_scroll.contentView scrollToPoint:scrolled];
        [_scroll reflectScrolledClipView:_scroll.contentView];
    }
    [self.window recalculateKeyViewLoop];
    if (focus)
        if (NSView* again = find_control(content, focus); again.acceptsFirstResponder)
            [self.window makeFirstResponder:again];
}

// Whether the mock-up models a control: the rest are dimmed.
- (BOOL)models:(NSView*)control {
    NSString* name = control.accessibilityLabel.length          ? control.accessibilityLabel
                     : [control isKindOfClass:[NSButton class]] ? ((NSButton*)control).title
                                                                : @"";
    if ([control isKindOfClass:[NSButton class]] &&
        ((NSButton*)control).bezelStyle == NSBezelStyleDisclosure)
        return [name hasPrefix:@"More about"] || [name hasPrefix:@"Adjust "];
    for (NSString* prefix in @[
             @"Choose Filter", @"Try an Example", @"Choose File", @"Compare with", @"Play ",
             @"Use Clip-safe", @"Keep ", @"Match levels", @"Speaker", @"Gain mode", @"Plot shows",
             @"Adjust "
         ])
        if ([name hasPrefix:prefix])
            return YES;
    if (const int i = [self speakerOf:name]; i >= 0)
        return [name hasSuffix:@"trim, dB"] || [name containsString:@", delay"] ||
               [name hasSuffix:@", polarity"] ||
               [name isEqualToString:ns(e::speakers[static_cast<std::size_t>(i)].name)]; // Legend.
    return [control isKindOfClass:[NSTableView class]];
}

// The speaker a control belongs to, from its accessible name or title.
- (int)speakerOf:(NSString*)name {
    for (std::size_t i = 0; i < e::speakers.size(); ++i) {
        NSString* speaker = ns(e::speakers[i].name);
        if ([name isEqualToString:speaker] ||
            [name hasPrefix:[speaker stringByAppendingString:@" · "]])
            return static_cast<int>(i);
    }
    return -1;
}

// Gives the window's controls their actions, and dims the rest.
- (void)hook:(NSView*)view {
    for (NSView* child in view.subviews) {
        if ([child isKindOfClass:[NSTableView class]]) {
            NSTableView* table = (NSTableView*)child;
            [table selectRowIndexes:[NSIndexSet indexSetWithIndex:self.selected]
                byExtendingSelection:NO];
            table.target = self;
            table.action = @selector(tableClicked:);
        } else if ([child isKindOfClass:[NSStepper class]]) {
            NSStepper* stepper = (NSStepper*)child;
            const int i = [self speakerOf:stepper.accessibilityLabel];
            const BOOL trim = [stepper.accessibilityLabel hasSuffix:@"trim, dB"];
            if (i >= 0) {
                // Trim in 0.1 dB steps; Delay one sample at a time, in
                // either unit.
                stepper.minValue = trim ? trim_least : 0;
                stepper.maxValue = trim ? trim_most : delay_most_ms * sample_rate_khz;
                stepper.increment = trim ? 0.1 : 1;
                stepper.valueWraps = NO;
                stepper.doubleValue =
                    trim ? _trim[static_cast<std::size_t>(i)] : _delay[static_cast<std::size_t>(i)];
                stepper.target = self;
                stepper.action = @selector(stepped:);
            }
        } else if ([child isKindOfClass:[NSTextField class]] && ((NSTextField*)child).editable) {
            NSTextField* field = (NSTextField*)child;
            if ([self speakerOf:field.accessibilityLabel] >= 0) {
                field.target = self;
                field.action = @selector(edited:);
                field.cell.sendsActionOnEndEditing = YES;
            }
        } else if ([child isKindOfClass:[NSPopUpButton class]]) {
            NSPopUpButton* menu = (NSPopUpButton*)child;
            if ([menu.accessibilityLabel isEqualToString:@"Try an Example"]) {
                while (menu.numberOfItems > 1)
                    [menu removeItemAtIndex:1];
                [menu addItemsWithTitles:@[ @"Concert hall (reverb)", @"Living room (crossover)" ]];
            }
            if ([menu.accessibilityLabel hasPrefix:@"Compare with"] && self.stage == Stage::bank) {
                // Every filled slot but the one playing; the compared one
                // is ticked.
                while (menu.numberOfItems > 1)
                    [menu removeItemAtIndex:1];
                for (std::size_t i = 0; i < _bank.size(); ++i)
                    if (static_cast<int>(i) != self.playing) {
                        [menu addItemWithTitle:ns(_bank[i].name)];
                        menu.lastItem.state = static_cast<int>(i) == self.other
                                                  ? NSControlStateValueOn
                                                  : NSControlStateValueOff;
                    }
            }
            menu.target = self;
            menu.action = @selector(menuChose:);
        } else if ([child isKindOfClass:[NSButton class]]) {
            NSButton* button = (NSButton*)child;
            if (button.target == nil || [button.target isKindOfClass:[OptionERadios class]]) {
                button.target = self;
                button.action = @selector(pressed:);
            }
        }
        if ([child isKindOfClass:[NSControl class]] && ![child isKindOfClass:[NSImageView class]] &&
            ![child isKindOfClass:[NSLevelIndicator class]] &&
            !([child isKindOfClass:[NSTextField class]] && !((NSTextField*)child).editable) &&
            ![self models:child]) {
            ((NSControl*)child).enabled = NO;
            child.toolTip = @"Not part of this mock-up.";
        }
        [self hook:child];
    }
}

- (void)setSpeaker:(int)i trim:(BOOL)trim value:(double)value {
    const auto at = static_cast<std::size_t>(i);
    if (trim)
        _trim[at] = std::clamp(std::round(value * 10) / 10, trim_least, trim_most);
    else
        _delay[at] =
            static_cast<int>(std::clamp(std::round(value), 0.0, delay_most_ms * sample_rate_khz));
    [self note:[NSString
                   stringWithFormat:@"Set %@ %@ to %@", ns(e::speakers[at].name),
                                    trim ? @"trim" : @"delay",
                                    trim ? ns(signed_figure(_trim[at]) + " dB")
                                         : [NSString stringWithFormat:@"%d samples", _delay[at]]]];
}
- (void)edited:(NSTextField*)field {
    const int i = [self speakerOf:field.accessibilityLabel];
    if (i < 0)
        return;
    const BOOL trim = [field.accessibilityLabel hasSuffix:@"trim, dB"];
    const double typed = parse_number(field.stringValue);
    // A box that loses the focus to an update sends its unchanged value.
    const auto at = static_cast<std::size_t>(i);
    if (trim              ? std::fabs(typed - _trim[at]) < 0.05
        : !self.delayInMs ? std::lround(typed) == _delay[at]
                          : std::lround(typed * sample_rate_khz) == _delay[at])
        return;
    // A delay typed in ms is kept as the nearest whole sample.
    [self setSpeaker:i trim:trim value:trim || !self.delayInMs ? typed : typed * sample_rate_khz];
    [self rebuild:nullptr];
}
- (void)stepped:(NSStepper*)stepper {
    const int i = [self speakerOf:stepper.accessibilityLabel];
    if (i < 0)
        return;
    [self setSpeaker:i
                trim:[stepper.accessibilityLabel hasSuffix:@"trim, dB"]
               value:stepper.doubleValue];
    [self rebuild:nullptr];
}
- (void)tableClicked:(NSTableView*)table {
    if (table.clickedRow >= 0) {
        self.selected = static_cast<std::size_t>(table.clickedRow);
        [self note:[@"Selected in the table: "
                       stringByAppendingString:ns(e::speakers[self.selected].name)]];
        [self rebuild:nullptr];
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
    } else if ([name isEqualToString:@"Match levels"]) {
        self.matched = button.state == NSControlStateValueOn;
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
    } else if ([name isEqualToString:@"Try an Example"]) {
        self.stage = Stage::reverb;
        [self rebuild:nullptr];
    } else if (const int i = [self speakerOf:name];
               i >= 0 && button.state == NSControlStateValueOn) {
        self.selected = static_cast<std::size_t>(i); // A legend entry.
        [self rebuild:nullptr];
    }
}

- (void)reload {
    if (self.stage == Stage::kept && !_waiting.empty()) {
        // The version kept becomes Before; the one on disk plays as Now.
        const std::string kept = self.keptBefore ? "19:42" : "19:47";
        [self setVersionsBefore:kept.c_str() now:_waiting.c_str()];
        _waiting.clear();
        self.stage = Stage::versions;
        self.playing = 1;
        self.other = 0;
        self.playingRight = NO;
        [self note:@"Reloaded: the 19:51 version plays as Now."];
    } else {
        [self note:@"Reloaded: nothing changed on disk."];
    }
    [self rebuild:nullptr];
}

- (void)menuChose:(NSPopUpButton*)menu {
    NSString* name = menu.accessibilityLabel ?: @"";
    NSString* item = menu.titleOfSelectedItem ?: @"";
    [self note:[NSString stringWithFormat:@"Chose: %@ ▸ %@", name, item]];
    if ([name isEqualToString:@"Choose Filter"] || [name isEqualToString:@"Try an Example"]) {
        if ([item hasPrefix:@"Compare With"]) {
            [self startBank];
        } else if ([item hasPrefix:@"Reload"]) {
            [self reload];
        } else if ([item hasPrefix:@"Concert hall"] || [item isEqualToString:@"Try an Example"]) {
            self.stage = Stage::reverb;
            [self rebuild:nullptr];
        } else if ([item hasPrefix:@"Choose File"] || [item hasPrefix:@"Living room"]) {
            self.stage = Stage::single;
            [self rebuild:nullptr];
        }
    } else if ([name hasPrefix:@"Compare with"]) {
        // Choosing never plays: only the compared side changes.
        for (std::size_t i = 0; i < _bank.size(); ++i)
            if ([item isEqualToString:ns(_bank[i].name)] && static_cast<int>(i) != self.playing)
                self.other = static_cast<int>(i);
        [self rebuild:nullptr];
    } else if ([name hasSuffix:@", delay unit"]) {
        self.delayInMs = [item isEqualToString:@"ms"];
        [self rebuild:nullptr];
    } else if ([name hasSuffix:@", polarity"]) {
        if (const int i = [self speakerOf:name]; i >= 0)
            _inverted[static_cast<std::size_t>(i)] = [item isEqualToString:@"Inverted"];
        [self rebuild:nullptr];
    } else if ([name isEqualToString:@"Gain mode"]) {
        self.clipSafe = [item hasPrefix:@"Clip-safe"];
        [self rebuild:nullptr];
    } else if ([name isEqualToString:@"Plot shows"]) {
        self.filterOnly = [item isEqualToString:@"Filter only"];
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
    [self setVersionsBefore:"19:42" now:"19:47"];
    _waiting = "19:51";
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

// --check: one line for each thing checked.
- (void)expect:(bool)ok what:(NSString*)what {
    std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what.UTF8String);
    if (!ok)
        ++_failures;
}
- (NSString*)words {
    NSMutableString* out = [NSMutableString string];
    all_words(self.window.contentView, out);
    return out;
}
- (void)picture:(NSString*)folder name:(NSString*)name {
    write_png(self.window.contentView,
              [folder stringByAppendingPathComponent:[name stringByAppendingString:@".png"]]);
}
@end

// The five journeys and the review's findings, checked without a person.
int check_try(OptionETry* w, NSString* folder) {
    [[NSFileManager defaultManager] createDirectoryAtPath:folder
                              withIntermediateDirectories:YES
                                               attributes:nil
                                                    error:nil];
    w->_failures = 0;
    // 1. Load a filter and say whether it works.
    [w startNoFilter:nil];
    [w picture:folder name:@"1a-no-filter"];
    w.stage = Stage::reverb;
    [w rebuild:nullptr];
    [w expect:[[w words] containsString:@"Concert hall"]
         what:@"Try an Example loads the concert hall reverb"];
    [w picture:folder name:@"1b-reverb"];
    // 2. Choose an alternative without switching playback.
    [w startComparing:nil];
    w.other = 2;
    [w rebuild:nullptr];
    NSString* words = [w words];
    [w expect:[words containsString:@"Playing B · Revised"] &&
              [words containsString:@"Play C · Quiet"]
         what:@"Compare with ▸ C leaves B playing"];
    [w expect:[words containsString:
                         @"B plays 0.3 dB lower, C plays 2.5 dB lower. Nothing has switched."]
         what:@"Clip-safe's warning names the pair B and C"];
    [w picture:folder name:@"2-candidate-c"];
    // 3. A clipping warning and what accepting its fix changes.
    w.playingRight = YES; // D plays (its slot is on the right), C compared.
    w.playing = 3;
    w.other = 2;
    [w rebuild:nullptr];
    words = [w words];
    [w expect:[words containsString:@"D is unchanged, C plays 2.5 dB lower"]
         what:@"with D playing, Clip-safe's warning names D and C"];
    NSPopUpButton* compare = (NSPopUpButton*)find_control(w.window.contentView, @"Compare with");
    [w expect:[compare itemWithTitle:@"B · Revised"] != nil &&
              [compare itemWithTitle:@"D · Reference"] == nil
         what:@"Compare with lists B and leaves out D, which plays"];
    w.clipSafe = YES;
    [w rebuild:nullptr];
    words = [w words];
    [w expect:[words containsString:@"Clip-safe: D is unchanged and C plays 2.5 dB lower"] &&
              ![words containsString:@"could clip"]
         what:@"Use Clip-safe removes the warning and says what changed"];
    [w picture:folder name:@"3-clip-safe"];
    // The finding turns round with the pair, not against it.
    w.playing = 1;
    w.other = 2;
    w.playingRight = NO;
    w.selected = 0;
    [w rebuild:nullptr];
    NSString* bc = [w words];
    w.playing = 2;
    w.other = 1;
    w.playingRight = YES;
    [w rebuild:nullptr];
    NSString* cb = [w words];
    [w expect:
            [bc containsString:
                    @"B has 4.9 dB less bass than C around 28 Hz, and 4.0 dB more level"] &&
            [cb containsString:@"B has 4.9 dB less bass than C around 28 Hz, and 4.0 dB more level"]
         what:@"the finding says the same about B and C whichever plays"];
    // Match levels survives switching and resizing.
    w.matched = NO;
    std::swap(w->_playing, w->_other);
    w.playingRight = !w.playingRight;
    [w rebuild:nullptr];
    w.width = 760;
    w.height = 680;
    [w rebuild:nullptr];
    NSButton* match = (NSButton*)find_control(w.window.contentView, @"Match levels");
    [w expect:match.state == NSControlStateValueOff &&
              [[w words] containsString:@"not level-matched"]
         what:@"Match levels stays off through a switch and a resize"];
    w.matched = YES;
    w.width = 560;
    w.height = 640;
    // 5 (and the wrong-speaker finding). One selection everywhere.
    w.selected = 3; // Right mid.
    w.adjustOpen = YES;
    [w rebuild:"selected speaker"];
    words = [w words];
    NSButton* legend =
        (NSButton*)find_control(w.window.contentView, @"Right mid", [NSButton class], true);
    [w expect:[words containsString:@"Adjusting Right mid · Out 4"] &&
              legend.state == NSControlStateValueOn && [words containsString:@"2 (Right)"] &&
              [words containsString:@"Right mid:"]
         what:@"selecting Right mid shows it in Adjust, the legend, the input and the finding"];
    NSTextField* trim = (NSTextField*)find_control(w.window.contentView, @"Right mid · Out 4, trim",
                                                   [NSTextField class]);
    [w expect:trim != nil && ![trim.accessibilityLabel hasPrefix:@"Left"]
         what:@"Adjust's trim belongs to the speaker selected"];
    [w setSpeaker:3 trim:YES value:-30];
    [w expect:std::fabs(w->_trim[3] - -24) < 0.01 && std::fabs(w->_trim[2] - -1) < 0.01
         what:@"trim stops at −24 dB and changes only Right mid"];
    [w setSpeaker:3 trim:YES value:-5.23];
    [w expect:std::fabs(w->_trim[3] - -5.2) < 0.01 what:@"trim moves in 0.1 dB steps"];
    [w rebuild:"selected speaker"];
    NSStepper* stepper = (NSStepper*)find_control(w.window.contentView, @"Right mid · Out 4, trim",
                                                  [NSStepper class]);
    [w expect:stepper != nil && std::fabs(stepper.increment - 0.1) < 1e-9 &&
              stepper.minValue == -24 && stepper.maxValue == 12
         what:@"the trim stepper moves 0.1 dB between −24 and +12 dB"];
    w.playing = 3;
    w.other = 1;
    [w rebuild:nullptr];
    [w expect:std::fabs(w->_trim[3] - -5.2) < 0.01 && [[w words] containsString:@"−5.2"]
         what:@"the trim survives switching to D"];
    [w expect:std::fabs(w->_scenario.curve_offset_db[1] - (-5.2 - -1.0)) < 0.01
         what:@"the effective response moves Right mid's curve by the trim's change"];
    w.filterOnly = YES;
    [w rebuild:nullptr];
    [w expect:std::fabs(w->_scenario.curve_offset_db[1] - 1.0) < 0.01
         what:@"Filter only leaves the trim out"];
    w.filterOnly = NO;
    // Delay: units keep the time; at most 50 ms.
    [w setSpeaker:3 trim:NO value:22];
    w.delayInMs = YES;
    [w rebuild:"selected speaker"];
    words = [w words];
    NSTextField* delay = (NSTextField*)find_control(
        w.window.contentView, @"Right mid · Out 4, delay", [NSTextField class]);
    [w expect:[delay.stringValue isEqualToString:@"0.46"] && [words containsString:@"22 samples"]
         what:@"changing the delay's unit to ms keeps the time (22 samples = 0.46 ms)"];
    w.delayInMs = NO;
    [w rebuild:"selected speaker"];
    delay = (NSTextField*)find_control(w.window.contentView, @"Right mid · Out 4, delay",
                                       [NSTextField class]);
    [w expect:[delay.stringValue isEqualToString:@"22"] what:@"and back to samples gives 22 again"];
    [w setSpeaker:3 trim:NO value:60 * sample_rate_khz];
    [w expect:w->_delay[3] == 2400 what:@"delay stops at 50 ms (2400 samples at 48 kHz)"];
    [w rebuild:"selected speaker"];
    [w picture:folder name:@"5-adjust-right-mid"];
    // Raising a trim can make a slot clip, and the warning says so.
    [w setSpeaker:0 trim:YES value:4]; // Left bass's content trim is 0.0 dB.
    w.clipSafe = NO;
    w.playing = 1;
    w.other = 3;
    [w rebuild:nullptr];
    [w expect:[[w words] containsString:@"D could clip Left bass by up to 1.0 dB"]
         what:@"raising Left bass's trim 4 dB makes D's warning appear (1.0 dB)"];
    [w setSpeaker:0 trim:YES value:0];
    // 4. Before and Now, Keep, Reload.
    [w startVersions:nil];
    [w expect:[[w words] containsString:@"Playing Now (19:47)"]
         what:@"Before and Now starts with Now playing"];
    std::swap(w->_playing, w->_other);
    w.playingRight = YES;
    [w rebuild:nullptr];
    NSView* keep_before = find_control(w.window.contentView, @"Keep Before");
    NSView* playing_before = find_control(w.window.contentView, @"Playing Before");
    [keep_before.superview layoutSubtreeIfNeeded];
    const NSRect kb = [keep_before convertRect:keep_before.bounds toView:nil];
    const NSRect pb = [playing_before convertRect:playing_before.bounds toView:nil];
    [w expect:std::fabs(NSMinX(kb) - NSMinX(pb)) < 40
         what:@"Keep Before stays under Before when Before plays"];
    [w picture:folder name:@"4a-before-playing"];
    w.keptBefore = YES;
    w.stage = Stage::kept;
    [w rebuild:nullptr];
    [w expect:[[w words] containsString:@"Playing Before (19:42). The 19:51 version is on disk. "
                                        @"Choose Reload to hear it."]
         what:@"Keep Before keeps Before and says the 19:51 version waits"];
    [w picture:folder name:@"4b-kept-before"];
    [w reload];
    [w expect:[[w words] containsString:@"Playing Now (19:51)"] &&
              [[w words] containsString:@"Before (19:42)"]
         what:@"Reload plays the 19:51 version and keeps the one kept as Before"];
    [w picture:folder name:@"4c-reloaded"];
    // The focus and the scroll position stay through an update.
    [w startComparing:nil];
    w.selected = 4;
    w.findingOpen = w.adjustOpen = YES;
    [w rebuild:"selected speaker"];
    NSTextField* field = (NSTextField*)find_control(
        w.window.contentView, @"Left treble · Out 5, trim", [NSTextField class]);
    [w.window makeFirstResponder:field];
    const CGFloat before = w->_scroll.contentView.bounds.origin.y;
    [w rebuild:nullptr];
    [w expect:[[w focusName] hasPrefix:@"Left treble · Out 5, trim"]
         what:@"the focus stays in the trim box through an update"];
    [w expect:std::fabs(w->_scroll.contentView.bounds.origin.y - before) < 1
         what:@"the middle stays where it was scrolled through an update"];
    // Dimmed: what the mock-up does not model.
    NSControl* blind = (NSControl*)find_control(w.window.contentView, @"Start Blind Test");
    [w expect:blind != nil && !blind.enabled
         what:@"controls the mock-up does not model are dimmed"];
    for (const int width : {760, 960}) {
        w.width = width;
        w.height = 680;
        [w rebuild:nullptr];
        [w picture:folder name:[NSString stringWithFormat:@"size-%d", width]];
    }
    NSTableView* table =
        (NSTableView*)find_control(w.window.contentView, @"Speakers", [NSTableView class], true);
    [w expect:table.selectedRow == static_cast<NSInteger>(w.selected)
         what:@"at 960 the table selects the speaker Adjust changes"];
    std::printf("%d failed.\n", w->_failures);
    return w->_failures ? 1 : 0;
}

int run_try(bool check, NSString* folder) {
    OptionETry* walk = [[OptionETry alloc] init];
    walk.window =
        [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, 560, 640)
                                    styleMask:NSWindowStyleMaskTitled | NSWindowStyleMaskClosable |
                                              NSWindowStyleMaskMiniaturizable
                                      backing:NSBackingStoreBuffered
                                        defer:NO];
    walk.window.title = @"Convolver (mock-up for the walkthrough)";
    walk.window.delegate = walk;
    walk.window.autorecalculatesKeyViewLoop = YES;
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
    if (check)
        return check_try(walk, folder);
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
            return run_try(argc > 2 && std::string(argv[2]) == "--check",
                           argc > 3 ? ns(argv[3]) : @"option-e/walkthrough");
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
            // At 960 the speaker table's column can need more than the
            // plot's: the window needs whichever is taller.
            CGFloat right = 0;
            for (const auto& section : b.sections)
                if (section.region == 3)
                    right += NSHeight(section.view.frame) + e::gap;
            if (right > 0)
                right += 2 * e::margin_vertical - e::gap;
            const CGFloat needs = std::max(NSHeight(b.root.frame) - spare, right);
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
                // A lone control (a menu given a set width) has no
                // subviews to fit: its cell gives its width.
                CGFloat natural = [view isKindOfClass:[NSControl class]]
                                      ? ((NSControl*)view).cell.cellSize.width
                                      : view.fittingSize.width;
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
            find_cuts(b.root, b.root, too_wide, cut);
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
