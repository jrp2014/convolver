// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-101, step 0 of the filter banks plan
// (docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#the-window):
// lays out jrp's Option E window with AppKit's own controls at their system
// sizes, for each mock-up in option_e_content.hpp, and reports
//
// - the height each window needs with its workspace's flexible part at its
//   least (110 points of the plot's curves, three table rows, three lines
//   of technical details), against its target, and how that height splits
//   between the regions that stay in view (the top and playback) and the
//   workspace, which would scroll;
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
#include <span>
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

// The cue that the workspace continues below what shows: its last lines
// fade into the window's background above playback, so a line cut at the
// edge reads as continuing, also with scroll bars hidden (a trackpad's
// default). The second walkthrough (19 December 2026) found no cue.
// Clicks and the accessibility API pass through it.
@interface OptionEFade : NSView
@end
@implementation OptionEFade
- (void)drawRect:(NSRect)dirty {
    (void)dirty;
    NSColor* back = [NSColor windowBackgroundColor];
    NSGradient* fade = [[NSGradient alloc] initWithStartingColor:back
                                                     endingColor:[back colorWithAlphaComponent:0]];
    [fade drawInRect:self.bounds angle:self.isFlipped ? -90 : 90];
}
- (NSView*)hitTest:(NSPoint)point {
    (void)point;
    return nil;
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
// The walkthrough's: called with the frequency clicked.
@property(nonatomic, copy) void (^clicked)(double hz);
@end
@implementation OptionEPlot
- (void)mouseDown:(NSEvent*)event {
    if (!_clicked || _difference)
        return;
    const NSPoint at = [self convertPoint:event.locationInWindow fromView:nil];
    const double fraction =
        std::clamp((at.x - e::axis_left) / (NSWidth(self.bounds) - e::axis_left - 1), 0.0, 1.0);
    _clicked(20 * std::pow(10.0, 3 * fraction));
}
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
    const double cursor_at = s.cursor_hz > 0 ? s.cursor_hz : s.change.hz;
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
            hairline(NSMakePoint(x_of_hz(cursor_at), NSMinY(area)),
                     NSMakePoint(x_of_hz(cursor_at), NSMaxY(area)), [NSColor labelColor], 1.0);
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
                    double level = e::compared_db(s, speaker, f) + s.curve_offset_db[speaker];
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
            hairline(NSMakePoint(x_of_hz(cursor_at), NSMinY(area)),
                     NSMakePoint(x_of_hz(cursor_at), NSMaxY(area)), [NSColor labelColor], 1.0);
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
    // The window's column (the left one where Speakers shows beside it).
    NSStackView* column = nil;
    // The part of the workspace that takes the height left, with its least
    // height: the plot in Response, the table in Speakers, the text in
    // Details. The right-hand column has its own where Speakers is beside.
    NSView* flex = nil;
    CGFloat flex_least = 0;
    std::string flex_name;
    NSView* right_flex = nil;
    CGFloat right_flex_least = 0;
    OptionEPlot* plot = nil;
    // Each section with its region: 0 stays at the top, 1 is the
    // workspace, which would scroll, 2 is playback, which stays at the
    // bottom, and 3 is Speakers beside Response.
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
    // Words the design shortens on purpose (the problems area's bounds).
    std::string shortened;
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
// A view that takes the height its column leaves, down to `least`.
void flexes(NSView* view, CGFloat least) {
    view.translatesAutoresizingMaskIntoConstraints = NO;
    [view.heightAnchor constraintGreaterThanOrEqualToConstant:least].active = YES;
    [view setContentHuggingPriority:1 forOrientation:NSLayoutConstraintOrientationVertical];
    [view setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow
                                   forOrientation:NSLayoutConstraintOrientationVertical];
}
NSTextField* heading(const char* words) {
    return text(words, semibold([NSFont systemFontSize]), [NSColor labelColor]);
}

// `words` wrapped to `wide` in at most `lines` lines, the last ending in an
// ellipsis when the words need more; `cut` says whether they did. The
// tool tip and the accessible name keep the whole.
NSTextField* bounded(const char* words, NSFont* font, CGFloat wide, int lines, bool& cut) {
    NSTextField* field = wrapped(words, font, [NSColor labelColor], wide);
    const CGFloat whole = [field.cell cellSizeForBounds:NSMakeRect(0, 0, wide, CGFLOAT_MAX)].height;
    NSLayoutManager* layout = [[NSLayoutManager alloc] init];
    cut = whole > lines * [layout defaultLineHeightForFont:font] + 1;
    field.maximumNumberOfLines = lines;
    field.cell.truncatesLastVisibleLine = YES;
    if (cut)
        field.toolTip = ns(words);
    return field;
}

// A problem in full (in Details): the headline and detail beside its
// symbol, the fix beside them (or the buttons under them).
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

// The problems area (decision 19), bounded: with more than one problem, or
// one too long for it, a summary line with the count and Review All…;
// then the most serious problem, its headline at most two lines and its
// detail at most three, with its fix always in view.
NSView* problems_area(Built& b, const e::Scenario& s, CGFloat wide) {
    const std::vector<const e::Problem*> all = e::ordered_problems(s);
    if (all.empty())
        return nil;
    const e::Problem& p = *all.front();
    NSColor* tone = tone_colour(p.tone);
    NSImageView* mark =
        symbol(tone_symbol(p.tone), tone, p.tone == e::Tone::info ? @"Note" : @"Needs attention");
    const CGFloat mark_wide = mark.fittingSize.width;
    NSButton* beside = p.fix && !p.second ? push(p.fix) : nil;
    const CGFloat text_wide =
        wide - 20 - mark_wide - 8 - (beside ? beside.fittingSize.width + 8 : 0);
    bool long_headline = false, long_detail = false;
    NSTextField* headline = bounded(p.headline, semibold([NSFont systemFontSize]), text_wide,
                                    e::headline_lines, long_headline);
    NSTextField* detail = bounded(p.detail, body_font(), text_wide, e::detail_lines, long_detail);
    NSMutableArray<NSView*>* words = [NSMutableArray arrayWithArray:@[ headline, detail ]];
    if (p.second) {
        NSStackView* buttons = row(
            @[
                push(p.fix), pull_down(p.second, ns(p.second), @[ @"Small room", @"Concert hall" ])
            ],
            8);
        [words addObject:buttons];
        width_matters(b, "problem's buttons", buttons, text_wide);
    }
    const bool shortened = long_headline || long_detail;
    const bool summary = all.size() > 1 || shortened;
    NSStackView* text_column = column(words, 3);
    // Under a summary line the symbol is the summary's; the problem's words
    // line up with the summary's.
    NSView* lead = mark;
    if (summary) {
        lead = [[NSView alloc] init];
        fixed_width(lead, mark_wide);
    }
    NSStackView* line = row(beside ? @[ lead, text_column, beside ] : @[ lead, text_column ], 8);
    line.alignment = NSLayoutAttributeTop;
    NSMutableArray<NSView*>* lines = [NSMutableArray array];
    NSString* count =
        all.size() > 1
            ? [NSString stringWithFormat:@"%zu problems · the most serious first", all.size()]
            : @"1 problem · shortened here";
    if (summary) {
        NSButton* review = push("Review All…");
        review.accessibilityLabel = all.size() > 1
                                        ? @"Review All: every problem in full, in Details"
                                        : @"Review All: the problem in full, in Details";
        NSStackView* top = row(
            @[
                mark, text(count, semibold([NSFont smallSystemFontSize]), [NSColor labelColor]),
                spacer(), review
            ],
            8);
        fixed_width(top, wide - 20);
        width_matters(b, "problems summary", top, wide - 20);
        [lines addObject:top];
    }
    [lines addObject:line];
    NSBox* box = boxed(column(lines, 4), tone);
    box.accessibilityElement = YES;
    box.accessibilityRole = NSAccessibilityGroupRole;
    box.accessibilityLabel =
        summary ? [NSString stringWithFormat:@"%@: %@", count, ns(p.headline)] : ns(p.headline);
    fixed_width(box, wide);
    if (shortened)
        b.shortened += std::string(b.shortened.empty() ? "" : ", ") + "the problem's " +
                       (long_headline && long_detail ? "headline and detail"
                        : long_headline              ? "headline"
                                                     : "detail");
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
    NSTextField* question = heading(s.question);
    NSStackView* top = row(
        @[ question, spacer(), check("Match levels", s.matched), push("Start Blind Test") ], 10);
    fixed_width(top, wide);
    width_matters(b, "comparison heading", top, wide);
    // Two equal slots, the playing one and the one Play switches to, then
    // (in a bank) a menu at its own width that changes the compared slot
    // without playing it (the layout policy: a menu takes its own width).
    NSView* playing = nil;
    NSButton* play = nil;
    NSPopUpButton* change = nil;
    CGFloat menu_wide = 0;
    if (s.change_menu) {
        change = pull_down("Compare with…",
                           @"Compare with: choose another filter to compare with the one playing; "
                           @"does not play it",
                           @[ @"A · Original", @"C · Quiet", @"D · Reference" ]);
        menu_wide = std::ceil(change.cell.cellSize.width);
        fixed_width(change, menu_wide);
    }
    const CGFloat side_wide = change ? (wide - 8 - 8 - menu_wide) / 2 : (wide - 8) / 2;
    playing = playing_side(s.playing, side_wide);
    play = play_side(s.other, side_wide);
    // Each slot keeps its side when the other plays.
    NSMutableArray<NSView*>* sides = s.playing_right
                                         ? [NSMutableArray arrayWithObjects:play, playing, nil]
                                         : [NSMutableArray arrayWithObjects:playing, play, nil];
    if (change)
        [sides addObject:change];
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
    NSMutableArray<NSView*>* lines = [NSMutableArray arrayWithObjects:top, pair, nil];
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

// Adjust, in Speakers: Trim, one Delay box with its unit, Polarity, the
// peak so far and Reset Alignment.
NSView* adjust(Built& b, const e::Scenario& s, const e::Speaker& sp, CGFloat wide) {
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
    // Trim and Delay share a line where they fit; otherwise Delay has its
    // own.
    NSStackView* delay_line = nil;
    if (first.fittingSize.width > wide - 20) {
        first = row(trim, 6);
        delay_line = row(delay, 6);
    }
    NSStackView* with_delay = delay_line ? delay_line : first;
    // The room a line leaves goes to its end, so Trim keeps its unit.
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
    [first addArrangedSubview:spacer()];
    if (delay_line)
        [delay_line addArrangedSubview:spacer()];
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
    // Adjust always names the speaker it changes, and says the edit's scope
    // before the edit (the walkthrough of 19 December 2026).
    NSMutableArray<NSView*>* lines = [NSMutableArray array];
    [lines addObject:heading([@"Adjusting " stringByAppendingString:who].UTF8String)];
    if (s.question)
        [lines addObject:wrapped("These settings apply to every filter in the bank.", body_font(),
                                 secondary_text(), wide - 20)];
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
// Adjust…, which says when the speaker has adjustments and opens Speakers.
NSView* speaker_row(Built& b, const e::Scenario& s, CGFloat wide) {
    const e::Speaker& sp = s.speaker_list[s.selected];
    NSString* who = speaker_title(sp);
    NSPopUpButton* speaker = menu(who, @"Speaker", speaker_names(s));
    yields(speaker, 220);
    squeezes(speaker, 120);
    NSButton* open = push(sp.adjusted() ? "Adjusted…" : "Adjust…");
    open.accessibilityLabel =
        sp.adjusted()
            ? [NSString stringWithFormat:@"Adjust %@ in Speakers; adjusted: trim %@ dB, delay %@ "
                                         @"samples, %@",
                                         ns(sp.name), ns(sp.trim), ns(sp.delay_samples),
                                         ns(sp.polarity)]
            : [NSString stringWithFormat:@"Adjust %@ in Speakers", ns(sp.name)];
    NSStackView* line = row(
        @[
            speaker, level_bar(sp, who),
            text([NSString stringWithFormat:@"%.1f dBFS", sp.now_dbfs], tabular(body_font()),
                 [NSColor labelColor]),
            spacer(), check("Mute", false, [who stringByAppendingString:@", mute"]),
            check("Solo", false, [who stringByAppendingString:@", solo"]), open
        ],
        8);
    fixed_width(line, wide);
    width_matters(b, "selected speaker", line, wide);
    return line;
}

// Playback, with today's controls: the Gain and Mix sliders with their
// typed values, Gain mode and Latency (Bypass is beside the status).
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
    NSBox* rule = separator_line();
    fixed_width(rule, wide);
    NSMutableArray<NSView*>* lines = [NSMutableArray arrayWithArray:@[ rule, grid ]];
    if (s.mix_note)
        [lines addObject:wrapped(s.mix_note, small_font(), secondary_text(), wide)];
    return column(lines, 8);
}

// The workspace bar: Response, Speakers and Details (Response and Details
// where Speakers shows beside), centred over the workspace; at its end,
// where both columns fit, the user's choice of Speakers beside Response
// (decision 21).
NSView* workspace_bar(const e::Scenario& s, CGFloat wide) {
    const bool beside = e::alongside(s);
    NSSegmentedControl* bar = [NSSegmentedControl
        segmentedControlWithLabels:beside ? @[ @"Response", @"Details" ]
                                          : @[ @"Response", @"Speakers", @"Details" ]
                      trackingMode:NSSegmentSwitchTrackingSelectOne
                            target:nil
                            action:nil];
    bar.accessibilityLabel = @"Workspace";
    bar.translatesAutoresizingMaskIntoConstraints = NO;
    bar.selectedSegment = s.workspace == e::Workspace::analysis  ? 0
                          : s.workspace == e::Workspace::details ? (beside ? 1 : 2)
                          : beside                               ? 0
                                                                 : 1;
    // "Show:" says the bar chooses what the lower part shows, not a mode
    // Convolver works in (jrp's walkthrough, 19 December 2026).
    NSTextField* show = text("Show:", body_font(), secondary_text());
    NSStackView* group = row(@[ show, bar ], 6);
    NSView* holder = [[NSView alloc] init];
    holder.translatesAutoresizingMaskIntoConstraints = NO;
    [holder addSubview:group];
    // Centred where there is room; moved towards the start where the
    // choice of Speakers beside needs it. Below the check box's resistance
    // to being cut short (750), so the bar moves rather than the label.
    NSLayoutConstraint* centred =
        [group.centerXAnchor constraintEqualToAnchor:holder.centerXAnchor];
    centred.priority = NSLayoutPriorityDefaultLow;
    [NSLayoutConstraint activateConstraints:@[
        centred,
        [group.leadingAnchor constraintGreaterThanOrEqualToAnchor:holder.leadingAnchor],
        [group.topAnchor constraintEqualToAnchor:holder.topAnchor],
        [group.bottomAnchor constraintEqualToAnchor:holder.bottomAnchor],
    ]];
    if (e::beside_offered(s)) {
        NSButton* choice =
            check("Speakers beside Response", beside, @"Show Speakers beside Response");
        [holder addSubview:choice];
        [NSLayoutConstraint activateConstraints:@[
            [choice.trailingAnchor constraintEqualToAnchor:holder.trailingAnchor],
            [choice.centerYAnchor constraintEqualToAnchor:bar.centerYAnchor],
            [choice.leadingAnchor constraintGreaterThanOrEqualToAnchor:group.trailingAnchor
                                                              constant:8],
        ]];
    }
    fixed_width(holder, wide);
    return holder;
}

// The Response workspace: view, input, legend, plot, difference strip,
// cursor, caption with Plot options, finding and the selected speaker.
void analysis(Built& b, const e::Scenario& s, CGFloat wide) {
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
    b.plot.accessibilityElement = YES;
    b.plot.accessibilityRole = NSAccessibilityImageRole;
    b.plot.accessibilityLabel = s.plot == e::Plot::decay ? @"Decay, both inputs"
                                : s.plot == e::Plot::empty
                                    ? @"Plot, empty"
                                    : @"Frequency response, input 1, dB relative to the input";
    b.flex = b.plot;
    b.flex_least = e::plot_least + e::axis_bottom;
    b.flex_name = "plot";
    flexes(b.plot, b.flex_least);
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
        NSTextField* readout =
            wrapped(s.cursor_line, tabular(body_font()), [NSColor labelColor], wide);
        width_matters(b, "cursor readout", readout, wide);
        add(b, "cursor readout", 1, readout);
    }
    if (s.plot == e::Plot::frequency) {
        NSStackView* caption = row(
            @[
                text("Plot shows:", small_font(), secondary_text()),
                menu(s.plot_shows, @"Plot shows", @[ @"Effective response", @"Filter only" ]),
                spacer(), disclosure("Plot options", small_font(), s.plot_options_open)
            ],
            8);
        fixed_width(caption, wide);
        width_matters(b, "caption", caption, wide);
        add(b, "caption", 1, caption);
        if (s.plot_options_open) {
            // Contextual to the plot: smoothing, the cursor, the difference
            // strip, the paths and Copy Data.
            NSStackView* first = row(
                @[
                    text("Smoothing:", small_font(), secondary_text()),
                    menu(
                        "1/6 octave", @"Smoothing",
                        @[ @"None", @"1/24 octave", @"1/12 octave", @"1/6 octave", @"1/3 octave" ]),
                    spacer(), push("Copy Data")
                ],
                8);
            NSStackView* second = row(
                @[
                    check("Show Cursor", s.cursor), check("Show difference", s.question != nullptr),
                    check("Show Paths", false), spacer()
                ],
                12);
            for (NSStackView* line in @[ first, second ]) {
                fixed_width(line, wide - 16);
                width_matters(b, "Plot options", line, wide - 16);
            }
            NSStackView* options = column(@[ first, second ], 6);
            options.edgeInsets = NSEdgeInsetsMake(0, 16, 0, 0);
            add(b, "Plot options", 1, options);
        }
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
    // Where Speakers shows beside, the table has the selected speaker.
    if (s.strip && !e::alongside(s))
        add(b, "selected speaker", 1, speaker_row(b, s, wide));
}

// The Speakers workspace: Reset All, the table of every speaker (which
// scrolls past three rows) and the selected speaker's Adjust box.
// `beside`: in the right-hand column, whose flexible part is its own.
NSView* speakers(Built& b, const e::Scenario& s, CGFloat wide, bool beside) {
    NSButton* reset_all = push("Reset All Alignment…");
    reset_all.accessibilityLabel = @"Reset alignment of every speaker: trim, delay and polarity";
    NSStackView* top =
        row(@[ heading("Speakers"), spacer(), push("Reset All Peaks"), reset_all ], 8);
    fixed_width(top, wide);
    width_matters(b, "Speakers heading", top, wide);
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
    [table scrollRowToVisible:static_cast<NSInteger>(s.selected)];
    NSScrollView* scroll = [[NSScrollView alloc] init];
    scroll.documentView = table;
    scroll.hasVerticalScroller = YES;
    scroll.borderType = NSBezelBorder;
    const CGFloat each = table.rowHeight + table.intercellSpacing.height;
    const CGFloat least = std::min<CGFloat>(s.speaker_list.size(), e::table_least_rows) * each + 12;
    if (beside) {
        b.right_flex = scroll;
        b.right_flex_least = least;
    } else {
        b.flex = scroll;
        b.flex_least = least;
        b.flex_name = "table";
    }
    flexes(scroll, least);
    fixed_width(scroll, wide);
    NSStackView* all = column(@[ top, scroll, adjust(b, s, s.speaker_list[s.selected], wide) ], 8);
    all.distribution = NSStackViewDistributionFill;
    [all setHuggingPriority:1 forOrientation:NSLayoutConstraintOrientationVertical];
    return all;
}

// Labelled facts in a grid, as today's window shows them.
NSGridView* facts_grid(Built& b, const char* name, std::span<const e::Fact> rows, CGFloat wide) {
    NSMutableArray<NSArray<NSView*>*>* facts = [NSMutableArray array];
    for (const auto& [label, value] : rows) {
        NSTextField* words = wrapped(value, body_font(), [NSColor labelColor], wide - 158);
        [facts addObject:@[
            text([ns(label) stringByAppendingString:@":"], body_font(), secondary_text()), words
        ]];
    }
    NSGridView* grid = [NSGridView gridViewWithViews:facts];
    grid.columnSpacing = 8;
    grid.rowSpacing = 4;
    [grid columnAtIndex:0].xPlacement = NSGridCellPlacementTrailing;
    [grid columnAtIndex:0].width = 150;
    grid.translatesAutoresizingMaskIntoConstraints = NO;
    width_matters(b, name, grid, wide);
    return grid;
}

// The Details workspace: every problem in full, Filter and signal,
// Processing time, then the technical details with Copy Diagnostics and
// Show Log.
void details(Built& b, const e::Scenario& s, CGFloat wide) {
    const std::vector<const e::Problem*> all = e::ordered_problems(s);
    if (!all.empty()) {
        NSMutableArray<NSView*>* parts = [NSMutableArray
            arrayWithObject:heading(all.size() > 1 ? "Problems, the most serious first"
                                                   : "Problem")];
        for (const e::Problem* p : all)
            [parts addObject:problem(b, *p, wide)];
        add(b, "problems in full", 1, column(parts, 6));
    }
    std::vector<e::Fact> filter(e::filter_facts.begin(), e::filter_facts.end());
    if (s.levels)
        filter.push_back({"Levels", s.levels});
    add(b, "Filter and signal", 1,
        column(@[ heading("Filter and signal"), facts_grid(b, "Filter and signal", filter, wide) ],
               6));
    NSTextField* about = wrapped(e::processing_about, small_font(), secondary_text(), wide);
    add(b, "Processing time", 1,
        column(
            @[
                heading("Processing time"),
                facts_grid(b, "Processing time", e::processing_facts, wide), about
            ],
            6));
    NSStackView* top = row(
        @[ heading("Technical details"), spacer(), push("Copy Diagnostics"), push("Show Log") ], 8);
    fixed_width(top, wide);
    width_matters(b, "Technical details heading", top, wide);
    add(b, "Technical details heading", 1, top);
    NSScrollView* scroll = [NSTextView scrollableTextView];
    NSTextView* words = scroll.documentView;
    words.editable = NO;
    words.selectable = YES;
    words.font = [NSFont monospacedSystemFontOfSize:[NSFont smallSystemFontSize]
                                             weight:NSFontWeightRegular];
    words.string = ns(e::technical_text);
    words.accessibilityLabel = @"Technical details";
    scroll.borderType = NSBezelBorder;
    NSLayoutManager* layout = [[NSLayoutManager alloc] init];
    b.flex = scroll;
    b.flex_least = e::details_least_lines * [layout defaultLineHeightForFont:words.font] + 8;
    b.flex_name = "technical details";
    flexes(scroll, b.flex_least);
    fixed_width(scroll, wide);
    add(b, "Technical details", 1, scroll);
}

Built build(const e::Scenario& s) {
    Built b;
    b.root = [[OptionEBackground alloc] initWithFrame:NSMakeRect(0, 0, s.width, s.height)];
    const bool beside = e::alongside(s);
    const CGFloat column_width = e::analysis_column(s);
    const CGFloat wide = column_width - 2 * e::margin;
    b.column = column(@[], e::gap);
    b.column.edgeInsets =
        NSEdgeInsetsMake(e::margin_vertical, e::margin, e::margin_vertical, e::margin);
    b.column.distribution = NSStackViewDistributionFill;

    // 1. Choose Filter, the name and the status.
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
            text(s.status, body_font(), [NSColor labelColor]), check("Bypass", false)
        ],
        8);
    // Bypass beside the status: both say whether the filter is processing.
    [top setCustomSpacing:16 afterView:top.arrangedSubviews[3]];
    fixed_width(top, wide);
    width_matters(b, "Choose Filter, name, status", top, wide);
    add(b, "Choose Filter, name, status", 0, top);
    // 2. The problems area.
    if (NSView* problems = problems_area(b, s, wide))
        add(b, "problems area", 0, problems);
    // 3. The comparison, or one filter's sentence, then the quiet line when
    // there is no problem.
    if (s.question)
        add(b, "comparison", 0, comparison(b, s, wide));
    else if (s.description)
        add(b, "description", 0, wrapped(s.description, body_font(), [NSColor labelColor], wide));
    if (s.quiet && e::ordered_problems(s).empty())
        add(b, "quiet line", 0, wrapped(s.quiet, tabular(small_font()), secondary_text(), wide));
    // 4. The workspace bar, and 5. the workspace.
    add(b, "workspace bar", 0, workspace_bar(s, wide));
    if (s.workspace == e::Workspace::details)
        details(b, s, wide);
    else if (s.workspace == e::Workspace::speakers && !beside) {
        add(b, "Speakers", 1, speakers(b, s, wide, false));
    } else
        analysis(b, s, wide);
    // 6. Playback, always at the bottom.
    add(b, "playback", 2, playback(b, s, wide));

    [b.root addSubview:b.column];
    [NSLayoutConstraint activateConstraints:@[
        [b.column.leadingAnchor constraintEqualToAnchor:b.root.leadingAnchor],
        [b.column.topAnchor constraintEqualToAnchor:b.root.topAnchor],
        [b.column.bottomAnchor constraintEqualToAnchor:b.root.bottomAnchor],
        [b.column.widthAnchor constraintEqualToConstant:column_width],
    ]];
    if (beside) {
        const CGFloat right_wide = s.width - column_width - 2 * 16;
        NSView* right = speakers(b, s, right_wide, true);
        [b.root addSubview:right];
        NSBox* divider = separator_line();
        [b.root addSubview:divider];
        NSLayoutConstraint* fill = [right.bottomAnchor constraintEqualToAnchor:b.root.bottomAnchor
                                                                      constant:-e::margin_vertical];
        fill.priority = NSLayoutPriorityRequired - 1;
        [NSLayoutConstraint activateConstraints:@[
            [divider.leadingAnchor constraintEqualToAnchor:b.column.trailingAnchor],
            [divider.topAnchor constraintEqualToAnchor:b.root.topAnchor],
            [divider.bottomAnchor constraintEqualToAnchor:b.root.bottomAnchor],
            [divider.widthAnchor constraintEqualToConstant:1],
            [right.leadingAnchor constraintEqualToAnchor:divider.trailingAnchor constant:16],
            [right.topAnchor constraintEqualToAnchor:b.root.topAnchor constant:e::margin_vertical],
            fill,
        ]];
        b.sections.push_back({"Speakers beside", right, 3});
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
            // A label bounded to some lines ends the last in an ellipsis.
            const bool bounded_lines = [child isKindOfClass:[NSTextField class]] &&
                                       ((NSTextField*)child).maximumNumberOfLines > 0 &&
                                       cell.truncatesLastVisibleLine;
            if (over && ((ellipsis && !cell.wraps) || bounded_lines))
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
            [child isKindOfClass:[OptionEPlot class]] || [child isKindOfClass:[NSTextView class]];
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
const CGFloat fade_height = 28; // The scroll cue: about one and a half lines of text.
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
    std::string _headline, _try, _rest, _quiet, _description, _keep_note, _levels;
    std::string _playing_name, _playing_detail, _other_name, _other_detail;
    std::string _candidate_headline, _candidate_detail, _playing_headline, _playing_problem;
    std::array<e::Problem, 1> _playing_clips;
    e::Problem _candidate;
    std::array<e::Speaker, 6> _speakers;
    std::array<std::string, 6> _trims, _delays, _delays_ms;
    // The newest version on disk ("19:51"), tracked apart from the versions
    // loaded, so that one Keep discarded stays reloadable (the second
    // walkthrough, 19 December 2026).
    std::string _disk;
    NSScrollView* _scroll;
    OptionEFade* _fade;
    int _shown_stage; // The stage last shown: its scroll positions are kept.
    // Each workspace's scroll position, kept while the stage is the same.
    std::array<NSPoint, 3> _scrolled_at;
    int _shown_workspace;
    std::string _cursor_line;
}
@property(nonatomic, strong) NSWindow* window;
@property(nonatomic) Stage stage;
@property(nonatomic) int playing, other; // Indexes into the slots in use.
@property(nonatomic) BOOL clipSafe, findingOpen, plotOptionsOpen, keptBefore, playingRight;
@property(nonatomic) BOOL matched, delayInMs, filterOnly;
@property(nonatomic) e::Workspace workspace;
@property(nonatomic) BOOL besideAnalysis; // The user's choice, kept as the width changes.
@property(nonatomic) double cursorHz;     // 0: at the difference.
@property(nonatomic) std::size_t selected;
@property(nonatomic) int width, height;
@end

// Each saved version of the file has its own response, whatever its role
// (Before, Now or kept), so its curve never changes with the role.
static e::Change version_response(const std::string& saved_at) {
    if (saved_at == "19:47")
        return {0, 63, -1.8, 2.2, 0};
    if (saved_at == "19:51")
        return {0, 63, -2.6, 2.2, 0};
    return {0, 1000, 0, 1, 0}; // 19:42, the first.
}

@implementation OptionETry

- (instancetype)init {
    self = [super init];
    _bank = {
        {"A · Original", "Version 1", -2.2, {1, 1200, 1.5, 1.2, 0}, -3.0},
        {"B · Revised", "Version 3", -1.6, {0, 1000, 0, 1, 0}, 0.3},
        {"C · Quiet", "Version 1", -4.0, {0, 28, 4.9, 1.5, -4.0}, 2.5},
        {"D · Reference", "Uncorrected", 0.0, {2, 9000, 1.0, 1.0, 0}, -3.0},
    };
    [self resetSpeakers];
    self.matched = YES;
    self.selected = 4;
    self.width = 560;
    self.height = 640;
    _shown_stage = -1;
    _shown_workspace = 0;
    _scrolled_at.fill(NSZeroPoint);
    _disk = "19:51";
    [self setVersionsBefore:"19:42" now:"19:47"];
    return self;
}
// The example's own speaker settings.
- (void)resetSpeakers {
    for (std::size_t i = 0; i < e::speakers.size(); ++i) {
        _speakers[i] = e::speakers[i];
        _trim[i] = parse_number(ns(e::speakers[i].trim));
        _delay[i] = std::atoi(e::speakers[i].delay_samples);
        _inverted[i] = std::string(e::speakers[i].polarity) == "Inverted";
    }
}
// A version's time, from its name ("Before (19:42)" gives "19:42").
static std::string time_of(const std::string& name) {
    const std::size_t open = name.find('(');
    return open == std::string::npos ? std::string() : name.substr(open + 1, 5);
}
// The version on disk where it is not loaded, or nothing.
- (std::string)unloaded {
    if (self.stage == Stage::versions)
        return time_of(_versions[0].name) == _disk || time_of(_versions[1].name) == _disk
                   ? std::string()
                   : _disk;
    if (self.stage == Stage::kept)
        return time_of(_versions[self.keptBefore ? 0 : 1].name) == _disk ? std::string() : _disk;
    return {};
}
- (void)setVersionsBefore:(const char*)before now:(const char*)now {
    _versions = {
        {std::string("Before (") + before + ")", "", 0.0, version_response(before), -3.0},
        {std::string("Now (") + now + ")", "", -0.4, version_response(now), -3.0},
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
// What Clip-safe lowers a slot by: its peak above full scale, or nothing.
- (double)clipSafeOf:(const TrySlot&)slot {
    const double peak = [self peakOf:slot speaker:nullptr];
    return self.clipSafe && self.stage == Stage::bank && peak > 0.04 ? -peak : 0.0;
}
// A slot's matching offset: matching is worked out after the Gain mode's
// gain, so Clip-safe's reductions are part of each slot's effective level
// and every offset is worked out again (the plan's level matching). The
// slot's match_db is its offset in Manual mode, so its loudness is the
// quietest's less that offset.
- (double)matchOf:(const TrySlot&)slot {
    double quietest = 1e9;
    for (const TrySlot& each : [self slots])
        quietest = std::min(quietest, -each.match_db + [self clipSafeOf:each]);
    return quietest - (-slot.match_db + [self clipSafeOf:slot]);
}
// A slot's line under its name: its version and the gain it plays at for
// the comparison (the walkthroughs of 19 December 2026: matched or not,
// and what each plays at, at a glance).
- (std::string)detailOf:(const TrySlot&)slot {
    const double safe = [self clipSafeOf:slot];
    const double total = [self matchOf:slot] + safe;
    // The total only: the breakdown is in Details (the second walkthrough).
    std::string match = self.matched ? "matched " + signed_figure(total) + " dB"
                        : safe < 0   ? "Clip-safe " + signed_figure(safe) + " dB, not level-matched"
                                     : "not level-matched";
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
// What Use Clip-safe does to the pair, said before the click. With Match
// levels on, matching is worked out again after Clip-safe, so neither
// side ends up quieter than the other: saying how much lower each plays
// read as two extra cuts (the second walkthrough, 19 December 2026).
- (std::string)clipSafePromise:(const TrySlot&)p other:(const TrySlot&)o {
    return self.matched ? std::string("protects both filters from clipping and keeps their "
                                      "levels matched")
                        : "protects both filters from clipping: " + [self clipSafeEffect:p] + ", " +
                              [self clipSafeEffect:o] + "; they stay unmatched";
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
            // Keep means keep: the version on disk waits for Reload. The
            // version kept keeps its own curve.
            _scenario.compared = _versions[self.keptBefore ? 0 : 1].off;
            const std::string kept = self.keptBefore ? _versions[0].name : _versions[1].name;
            _description = "Playing " + kept + ".";
            if (const std::string waiting = [self unloaded]; !waiting.empty())
                _description += " The " + waiting +
                                " version is on disk: Reload it from Choose Filter to compare "
                                "it with this one. Auto-Reload resumes on the next save.";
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
        _scenario.compared = o.off;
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
            const std::string promise = [self clipSafePromise:p other:o];
            if (other_clips) {
                _candidate = e::c_could_clip;
                _candidate_headline = ol + " could clip " + e::speakers[worst].name + " by up to " +
                                      figure(o_peak) + " dB at full input.";
                _candidate_detail = pl + " keeps playing. Use Clip-safe " + promise + ".";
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
                _playing_problem = "Use Clip-safe " + promise + ".";
                _playing_clips = {{{e::Tone::warning, _playing_headline.c_str(),
                                    _playing_problem.c_str(), "Use Clip-safe"}}};
                _scenario.problems = _playing_clips;
            }
            if (self.clipSafe) {
                _scenario.gain_mode = "Clip-safe (Static)";
                _quiet = self.matched ? "Clip-safe is on: full-scale input cannot clip, and " +
                                            letter(p.name) + " and " + letter(o.name) +
                                            " are still level matched · delay 12.8 ms"
                                      : "Clip-safe is on: " + [self clipSafeEffect:p] + " and " +
                                            [self clipSafeEffect:o] +
                                            ", so full-scale input cannot clip · delay 12.8 ms";
                _scenario.quiet = _quiet.c_str();
            }
            // Details gives each side's level and where it comes from.
            const auto level = [&](const TrySlot& slot) {
                const double safe = [self clipSafeOf:slot];
                const double match = self.matched ? [self matchOf:slot] : 0.0;
                std::string why;
                if (self.matched)
                    why = "level matching " + signed_figure(match);
                if (safe < 0)
                    why +=
                        (why.empty() ? "" : ", ") + std::string("Clip-safe ") + signed_figure(safe);
                return letter(slot.name) + " plays at " + signed_figure(match + safe) + " dB" +
                       (why.empty() ? std::string() : " (" + why + ")");
            };
            _levels = level(p) + " · " + level(o);
            _scenario.levels = _levels.c_str();
        } else {
            const std::string waiting = [self unloaded];
            _keep_note =
                waiting.empty()
                    ? "Living room 48k.cfg reloaded; the version before is kept to compare. "
                      "Further changes replace Now."
                    : "Living room 48k.cfg changed again at " + waiting +
                          "; that version is on disk, not loaded. Reloading it from Choose "
                          "Filter replaces " +
                          _versions[1].name + "; " + _versions[0].name + " stays.";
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
    _scenario.workspace = self.workspace;
    _scenario.beside = self.besideAnalysis;
    _scenario.plot_options_open = self.plotOptionsOpen;
    _scenario.cursor = _scenario.cursor || self.width >= 760;
    _scenario.cursor_hz = self.cursorHz;
    if (_scenario.cursor && self.cursorHz > 0 && _scenario.question &&
        _scenario.plot == e::Plot::frequency) {
        // The readout at the cursor: each slot's level and the difference.
        const double f = self.cursorHz;
        const std::size_t li = e::legend_index(_scenario);
        const double other = e::compared_db(_scenario, li, f) + _scenario.curve_offset_db[li];
        const double playing = other + e::difference_db(_scenario.change, li, f);
        char where[32];
        std::snprintf(where, sizeof where, f >= 1000 ? "%.1f kHz" : "%.0f Hz",
                      f >= 1000 ? f / 1000 : f);
        const std::string pl = letter(_scenario.playing.name), ol = letter(_scenario.other.name);
        _cursor_line = std::string(where) + " · " + e::speakers[self.selected].name +
                       ", dB relative to the input: " + pl + " " + signed_figure(playing) + ", " +
                       ol + " " + signed_figure(other) + ", " + pl + " − " + ol + " " +
                       signed_figure(playing - other);
        _scenario.cursor_line = _cursor_line.c_str();
    }
    if (_scenario.cursor && !_scenario.cursor_line)
        _scenario.cursor_line = "Click the plot to read a frequency.";
    _scenario.finding_open = self.findingOpen;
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
// Whether the workspace has more below what shows.
- (BOOL)continuesBelow {
    if (!_scroll)
        return NO;
    const NSRect seen = _scroll.contentView.bounds;
    return NSHeight(_scroll.documentView.frame) - NSMaxY(seen) > 1;
}
// The fade shows while more lies below, and goes at the end.
- (void)scrolled:(NSNotification*)note {
    (void)note;
    _fade.hidden = ![self continuesBelow];
}
- (void)rebuild:(const char*)reveal {
    NSString* focus = [self focusName];
    // A new stage (Keep, Reload, another start) opens at the top; within
    // one, each workspace keeps its own scroll position.
    const bool same = _shown_stage == static_cast<int>(self.stage);
    _shown_stage = static_cast<int>(self.stage);
    if (!same)
        _scrolled_at.fill(NSZeroPoint);
    else if (_scroll)
        _scrolled_at[static_cast<std::size_t>(_shown_workspace)] =
            _scroll.contentView.bounds.origin;
    _shown_workspace = static_cast<int>(self.workspace);
    const NSPoint scrolled = _scrolled_at[static_cast<std::size_t>(_shown_workspace)];
    [self compose];
    squeezable.clear();
    _built = build(_scenario);
    NSView* shown = nil;
    if (_scroll)
        [[NSNotificationCenter defaultCenter] removeObserver:self
                                                        name:NSViewBoundsDidChangeNotification
                                                      object:_scroll.contentView];
    _scroll = nil;
    // The window keeps the size it was given, Speakers beside or not, as
    // a host that refuses to resize would leave it (the second
    // walkthrough found it growing past 680 with Speakers beside): the top
    // and playback stay in view and the workspace scrolls.
    const CGFloat left_width = e::analysis_column(_scenario);
    NSMutableArray<NSView*>* top = [NSMutableArray array];
    NSMutableArray<NSView*>* middle = [NSMutableArray array];
    NSMutableArray<NSView*>* bottom = [NSMutableArray array];
    NSView* right = nil;
    for (const auto& section : _built.sections) {
        if (section.region != 3) // Speakers beside is not in the column.
            [_built.column removeArrangedSubview:section.view];
        [section.view removeFromSuperview];
        if (section.region == 3)
            right = section.view;
        else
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
    _fade = [[OptionEFade alloc] init];
    _fade.translatesAutoresizingMaskIntoConstraints = NO;
    NSView* content = [[OptionEBackground alloc] init];
    for (NSView* part in @[ upper, _scroll, _fade, lower ])
        [content addSubview:part];
    NSClipView* clip = _scroll.contentView;
    [NSLayoutConstraint activateConstraints:@[
        [upper.topAnchor constraintEqualToAnchor:content.topAnchor],
        [upper.leadingAnchor constraintEqualToAnchor:content.leadingAnchor],
        [_scroll.topAnchor constraintEqualToAnchor:upper.bottomAnchor],
        [_scroll.leadingAnchor constraintEqualToAnchor:content.leadingAnchor],
        [_scroll.widthAnchor constraintEqualToConstant:left_width],
        [_fade.leadingAnchor constraintEqualToAnchor:_scroll.leadingAnchor],
        [_fade.trailingAnchor constraintEqualToAnchor:_scroll.trailingAnchor],
        [_fade.bottomAnchor constraintEqualToAnchor:_scroll.bottomAnchor],
        [_fade.heightAnchor constraintEqualToConstant:fade_height],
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
    if (right) {
        // Speakers beside Response: its own column, its table taking the
        // height left.
        NSBox* divider = separator_line();
        [content addSubview:divider];
        [content addSubview:right];
        NSLayoutConstraint* fill = [right.bottomAnchor constraintEqualToAnchor:content.bottomAnchor
                                                                      constant:-e::margin_vertical];
        fill.priority = NSLayoutPriorityRequired - 1;
        [NSLayoutConstraint activateConstraints:@[
            [divider.leadingAnchor constraintEqualToAnchor:_scroll.trailingAnchor],
            [divider.topAnchor constraintEqualToAnchor:content.topAnchor],
            [divider.bottomAnchor constraintEqualToAnchor:content.bottomAnchor],
            [divider.widthAnchor constraintEqualToConstant:1],
            [right.leadingAnchor constraintEqualToAnchor:divider.trailingAnchor constant:16],
            [right.topAnchor constraintEqualToAnchor:content.topAnchor constant:e::margin_vertical],
            fill,
        ]];
    }
    clip.postsBoundsChangedNotifications = YES;
    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(scrolled:)
                                                 name:NSViewBoundsDidChangeNotification
                                               object:clip];
    self.window.contentView = content;
    [self.window setContentSize:NSMakeSize(self.width, self.height)];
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
    // A position kept from a taller layout is brought within this one, so
    // the workspace never shows empty space below its end.
    NSClipView* clip_now = _scroll.contentView;
    [clip_now scrollToPoint:[clip_now constrainBoundsRect:clip_now.bounds].origin];
    [_scroll reflectScrolledClipView:clip_now];
    [self scrolled:nil];
    if (!same && [self continuesBelow]) // A new state, not every update.
        [_scroll flashScrollers];
}

// Whether the mock-up models a control: the rest are dimmed.
- (BOOL)models:(NSView*)control {
    NSString* name = control.accessibilityLabel.length          ? control.accessibilityLabel
                     : [control isKindOfClass:[NSButton class]] ? ((NSButton*)control).title
                                                                : @"";
    if ([control isKindOfClass:[NSButton class]] &&
        ((NSButton*)control).bezelStyle == NSBezelStyleDisclosure)
        return [name hasPrefix:@"More about"] || [name isEqualToString:@"Plot options"];
    for (NSString* prefix in @[
             @"Choose Filter", @"Try an Example", @"Choose File", @"Compare with", @"Play ",
             @"Use Clip-safe", @"Keep ", @"Match levels", @"Speaker", @"Gain mode", @"Plot shows",
             @"Adjust ", @"Workspace", @"Review All", @"Show Speakers beside"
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
        } else if ([child isKindOfClass:[NSSegmentedControl class]] &&
                   [child.accessibilityLabel isEqualToString:@"Workspace"]) {
            ((NSSegmentedControl*)child).target = self;
            ((NSSegmentedControl*)child).action = @selector(workspaceChose:);
        } else if ([child isKindOfClass:[OptionEPlot class]]) {
            __weak OptionETry* me = self;
            ((OptionEPlot*)child).clicked = ^(double hz) {
              [me cursorAt:hz];
            };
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
    if (!button)
        return;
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
        // Adjust… opens Speakers with the speaker selected.
        self.workspace = e::Workspace::speakers;
        [self rebuild:nullptr];
    } else if ([name hasPrefix:@"Show Speakers beside"]) {
        // The workspace the user chose stays: Speakers chosen shows Response
        // while Speakers is beside it, and Speakers again when it is not.
        self.besideAnalysis = button.state == NSControlStateValueOn;
        [self rebuild:nullptr];
    } else if ([name hasPrefix:@"Review All"]) {
        self.workspace = e::Workspace::details;
        [self rebuild:"problems in full"];
    } else if ([name isEqualToString:@"Plot options"]) {
        self.plotOptionsOpen = button.state == NSControlStateValueOn;
        [self rebuild:self.plotOptionsOpen ? "Plot options" : nullptr];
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
    const std::string waiting = [self unloaded];
    if (self.stage == Stage::versions && !waiting.empty()) {
        // During the comparison, Reload replaces Now with the version on
        // disk and Before stays, as its note says.
        const std::string before = time_of(_versions[0].name);
        const std::string replaced = _versions[1].name;
        [self setVersionsBefore:before.c_str() now:waiting.c_str()];
        self.playing = 1;
        self.other = 0;
        self.playingRight = NO;
        [self note:ns("Reloaded: the version on disk replaces " + replaced + " and plays as Now.")];
    } else if (self.stage == Stage::kept && !waiting.empty()) {
        // The version kept becomes Before; the one on disk plays as Now,
        // also where an earlier Keep set it aside.
        const std::string kept = time_of(_versions[self.keptBefore ? 0 : 1].name);
        [self setVersionsBefore:kept.c_str() now:waiting.c_str()];
        self.stage = Stage::versions;
        self.playing = 1;
        self.other = 0;
        self.playingRight = NO;
        [self note:ns("Reloaded: the " + waiting + " version plays as Now.")];
    } else {
        [self note:@"Reloaded: what plays is already the newest version on disk."];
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
- (void)workspaceChose:(NSSegmentedControl*)bar {
    NSString* label = [bar labelForSegment:bar.selectedSegment];
    self.workspace = [label isEqualToString:@"Details"]    ? e::Workspace::details
                     : [label isEqualToString:@"Speakers"] ? e::Workspace::speakers
                                                           : e::Workspace::analysis;
    [self note:[@"Workspace: " stringByAppendingString:label]];
    [self rebuild:nullptr];
}
- (void)cursorAt:(double)hz {
    self.cursorHz = hz;
    [self note:[NSString stringWithFormat:@"Cursor at %.0f Hz", hz]];
    [self rebuild:nullptr];
}
- (void)startNoFilter:(id)sender {
    (void)sender;
    [self note:@"Walkthrough: no filter loaded"];
    self.stage = Stage::no_filter;
    self.clipSafe = self.findingOpen = self.plotOptionsOpen = NO;
    self.workspace = e::Workspace::analysis;
    self.cursorHz = 0;
    [self rebuild:nullptr];
}
- (void)startComparing:(id)sender {
    (void)sender;
    [self note:@"Walkthrough: comparing B and D"];
    self.findingOpen = self.plotOptionsOpen = NO;
    self.workspace = e::Workspace::analysis;
    self.cursorHz = 0;
    [self startBank];
}
// Task 3's own start: B plays and C, which could clip, is compared.
- (void)startClipping:(id)sender {
    (void)sender;
    [self note:@"Walkthrough: C could clip"];
    self.findingOpen = self.plotOptionsOpen = NO;
    self.workspace = e::Workspace::analysis;
    self.cursorHz = 0;
    // The task needs the example's own settings: a trim lowered in task 5
    // took C below clipping (the second walkthrough). Ordinary filter
    // switches keep the speakers' settings; only this start resets them.
    [self resetSpeakers];
    self.matched = YES;
    [self startBank];
    self.other = 2;
    [self rebuild:nullptr];
}
- (void)startVersions:(id)sender {
    (void)sender;
    [self note:@"Walkthrough: the file changed (Before and Now)"];
    [self setVersionsBefore:"19:42" now:"19:47"];
    _disk = "19:51";
    self.stage = Stage::versions;
    self.playing = 1;
    self.other = 0;
    self.playingRight = NO;
    self.findingOpen = self.plotOptionsOpen = NO;
    self.workspace = e::Workspace::analysis;
    self.cursorHz = 0;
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
// The first label under `view` whose words contain `words`.
static NSTextField* find_words(NSView* view, NSString* words) {
    for (NSView* child in view.subviews) {
        if ([child isKindOfClass:[NSTextField class]] &&
            [((NSTextField*)child).stringValue containsString:words])
            return (NSTextField*)child;
        if (NSTextField* found = find_words(child, words))
            return found;
    }
    return nil;
}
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
    [w expect:[words containsString:@"B keeps playing. Use Clip-safe protects both filters from "
                                    @"clipping and keeps their levels matched."]
         what:@"with Match levels on, Clip-safe's warning promises the pair stays matched"];
    [w picture:folder name:@"2-candidate-c"];
    // 3. A clipping warning and what accepting its fix changes.
    w.playingRight = YES; // D plays (its slot is on the right), C compared.
    w.playing = 3;
    w.other = 2;
    [w rebuild:nullptr];
    words = [w words];
    [w expect:[words containsString:@"D keeps playing. Use Clip-safe protects both filters"]
         what:@"with D playing, Clip-safe's warning says D keeps playing"];
    NSPopUpButton* compare = (NSPopUpButton*)find_control(w.window.contentView, @"Compare with");
    [w expect:[compare itemWithTitle:@"B · Revised"] != nil &&
              [compare itemWithTitle:@"D · Reference"] == nil
         what:@"Compare with lists B and leaves out D, which plays"];
    w.clipSafe = YES;
    [w rebuild:nullptr];
    words = [w words];
    [w expect:[words containsString:@"Clip-safe is on: full-scale input cannot clip, and D and C "
                                    @"are still level matched"] &&
              ![words containsString:@"could clip"]
         what:@"Use Clip-safe removes the warning and says the pair is still matched"];
    [w expect:[words containsString:@"matched −4.0 dB"] &&
              ![words containsString:@"of it Clip-safe"] &&
              [words containsString:@"Uncorrected · matched 0.0 dB"]
         what:@"with Clip-safe the cards keep their totals: C still plays 4.0 dB down and D at "
              @"0.0 dB"];
    [w picture:folder name:@"3-clip-safe"];
    w.workspace = e::Workspace::details;
    [w rebuild:nullptr];
    [w expect:[[w words] containsString:@"C plays at −4.0 dB (level matching −1.5, Clip-safe −2.5)"]
         what:@"Details breaks C's −4.0 dB into level matching and Clip-safe"];
    w.workspace = e::Workspace::analysis;
    w.clipSafe = NO;
    w.matched = NO;
    [w rebuild:nullptr];
    [w expect:[[w words]
                  containsString:@"D is unchanged, C plays 2.5 dB lower; they stay unmatched"]
         what:@"with Match levels off, Clip-safe's warning says how much lower each plays"];
    w.matched = YES;
    w.clipSafe = YES;
    [w rebuild:nullptr];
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
    [w rebuild:nullptr];
    words = [w words];
    NSButton* legend =
        (NSButton*)find_control(w.window.contentView, @"Right mid", [NSButton class], true);
    [w expect:legend.state == NSControlStateValueOn && [words containsString:@"2 (Right)"] &&
              [words containsString:@"Right mid:"] && [words containsString:@"Right mid · Out 4"]
         what:@"selecting Right mid shows it in the legend, the input, the finding and the "
              @"speaker row"];
    // Adjust… opens Speakers with the same speaker.
    [w pressed:(NSButton*)find_control(w.window.contentView, @"Adjust Right mid",
                                       [NSButton class])];
    words = [w words];
    NSTableView* table =
        (NSTableView*)find_control(w.window.contentView, @"Speakers", [NSTableView class], true);
    [w expect:w.workspace == e::Workspace::speakers &&
              [words containsString:@"Adjusting Right mid · Out 4"] && table.selectedRow == 3
         what:@"Adjust… opens Speakers with Right mid selected in the table and in Adjust"];
    NSTextField* trim = (NSTextField*)find_control(w.window.contentView, @"Right mid · Out 4, trim",
                                                   [NSTextField class]);
    [w expect:trim != nil && ![trim.accessibilityLabel hasPrefix:@"Left"]
         what:@"Adjust's trim belongs to the speaker selected"];
    [w setSpeaker:3 trim:YES value:-30];
    [w expect:std::fabs(w->_trim[3] - -24) < 0.01 && std::fabs(w->_trim[2] - -1) < 0.01
         what:@"trim stops at −24 dB and changes only Right mid"];
    [w setSpeaker:3 trim:YES value:-5.23];
    [w expect:std::fabs(w->_trim[3] - -5.2) < 0.01 what:@"trim moves in 0.1 dB steps"];
    [w rebuild:nullptr];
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
    [w rebuild:nullptr];
    words = [w words];
    NSTextField* delay = (NSTextField*)find_control(
        w.window.contentView, @"Right mid · Out 4, delay", [NSTextField class]);
    [w expect:[delay.stringValue isEqualToString:@"0.46"] && [words containsString:@"22 samples"]
         what:@"changing the delay's unit to ms keeps the time (22 samples = 0.46 ms)"];
    w.delayInMs = NO;
    [w rebuild:nullptr];
    delay = (NSTextField*)find_control(w.window.contentView, @"Right mid · Out 4, delay",
                                       [NSTextField class]);
    [w expect:[delay.stringValue isEqualToString:@"22"] what:@"and back to samples gives 22 again"];
    [w setSpeaker:3 trim:NO value:60 * sample_rate_khz];
    [w expect:w->_delay[3] == 2400 what:@"delay stops at 50 ms (2400 samples at 48 kHz)"];
    [w rebuild:nullptr];
    [w picture:folder name:@"5-speakers-right-mid"];
    // Continuity (decision 19): switching workspaces keeps the speaker, the
    // pair, the adjustments, the cursor and each workspace's scroll.
    w.width = 760;
    w.height = 680;
    w.workspace = e::Workspace::analysis;
    [w cursorAt:1200];
    [w expect:[[w words] containsString:@"1.2 kHz · Right mid, dB relative to the input: D "]
         what:@"clicking the plot puts the cursor at 1.2 kHz and reads Right mid there"];
    NSSegmentedControl* bar = (NSSegmentedControl*)find_control(w.window.contentView, @"Workspace",
                                                                [NSSegmentedControl class]);
    bar.selectedSegment = 2;
    [w workspaceChose:bar];
    [w expect:w.workspace == e::Workspace::details &&
              [[w words] containsString:@"Filter and signal"]
         what:@"the workspace bar opens Details"];
    [w picture:folder name:@"6a-details"];
    bar = (NSSegmentedControl*)find_control(w.window.contentView, @"Workspace",
                                            [NSSegmentedControl class]);
    bar.selectedSegment = 0;
    [w workspaceChose:bar];
    words = [w words];
    legend = (NSButton*)find_control(w.window.contentView, @"Right mid", [NSButton class], true);
    [w expect:[words containsString:@"1.2 kHz · Right mid"] &&
              [words containsString:@"Playing D · Reference"] &&
              legend.state == NSControlStateValueOn && [words containsString:@"Adjusted…"]
         what:@"back in Response: the same speaker, pair, cursor and adjustments"];
    [w picture:folder name:@"6b-analysis-cursor"];
    w.width = 560;
    w.height = 640;
    w.findingOpen = w.plotOptionsOpen = YES;
    [w rebuild:nullptr];
    [w->_scroll.contentView scrollToPoint:NSMakePoint(0, 80)];
    [w->_scroll reflectScrolledClipView:w->_scroll.contentView];
    const CGFloat analysis_at = w->_scroll.contentView.bounds.origin.y;
    w.workspace = e::Workspace::speakers;
    [w rebuild:nullptr];
    const CGFloat speakers_at = w->_scroll.contentView.bounds.origin.y;
    w.workspace = e::Workspace::analysis;
    [w rebuild:nullptr];
    [w expect:analysis_at > 1 && speakers_at < 1 &&
              std::fabs(w->_scroll.contentView.bounds.origin.y - analysis_at) < 1
         what:@"each workspace keeps its own scroll position"];
    w.findingOpen = w.plotOptionsOpen = NO;
    // Raising a trim can make slots clip: the problems area counts them and
    // Review All shows each in full.
    [w setSpeaker:0 trim:YES value:4]; // Left bass's content trim is 0.0 dB.
    w.clipSafe = NO;
    w.playing = 1;
    w.other = 3;
    w.playingRight = NO;
    [w rebuild:nullptr];
    words = [w words];
    [w expect:[words containsString:@"2 problems · the most serious first"] &&
              [words containsString:@"B, which is playing, could clip Left bass by up to 4.3 dB"]
         what:@"raising Left bass's trim 4 dB: two problems, the playing B's first"];
    [w picture:folder name:@"7a-two-problems"];
    [w pressed:(NSButton*)find_control(w.window.contentView, @"Review All", [NSButton class])];
    words = [w words];
    [w expect:w.workspace == e::Workspace::details &&
              [words containsString:@"D could clip Left bass by up to 1.0 dB"] &&
              [words containsString:@"B, which is playing, could clip"]
         what:@"Review All opens Details with both problems in full"];
    [w picture:folder name:@"7b-review-all"];
    [w setSpeaker:0 trim:YES value:0];
    w.workspace = e::Workspace::analysis;
    // 4. Before and Now, Keep, Reload.
    // Reload before either Keep: Now gives way to the version on disk and
    // Before stays, as the note says.
    [w startVersions:nil];
    [w expect:[[w words] containsString:@"Reloading it from Choose Filter replaces Now (19:47); "
                                        @"Before (19:42) stays."]
         what:@"comparing, the note says what Reload replaces and what stays"];
    [w reload];
    [w expect:[[w words] containsString:@"Playing Now (19:51)"] &&
              [[w words] containsString:@"Before (19:42)"] && ![[w words] containsString:@"19:47"]
         what:@"Reload before Keep replaces Now with the 19:51 version and keeps Before"];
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
    // Each version keeps its own response whatever its role.
    const auto bass_at_63 = [&] {
        double db = e::compared_db(w->_scenario, 0, 63);
        if (w->_scenario.question)
            db += e::difference_db(w->_scenario.change, 0, 63);
        return db;
    };
    const double before_playing = bass_at_63();
    w.keptBefore = YES;
    w.stage = Stage::kept;
    [w rebuild:nullptr];
    [w expect:std::fabs(bass_at_63() - before_playing) < 0.01
         what:@"Before's Left bass curve at 63 Hz is the same playing and kept"];
    [w expect:[[w words] containsString:@"Playing Before (19:42). The 19:51 version is on disk: "
                                        @"Reload it from Choose Filter to compare it with this "
                                        @"one."]
         what:@"Keep Before keeps Before and says the 19:51 version waits"];
    [w picture:folder name:@"4b-kept-before"];
    [w reload];
    [w expect:[[w words] containsString:@"Playing Now (19:51)"] &&
              [[w words] containsString:@"Before (19:42)"]
         what:@"Reload plays the 19:51 version and keeps the one kept as Before"];
    [w picture:folder name:@"4c-reloaded"];
    // A version set aside by Keep stays reloadable: the disk's version is
    // tracked apart from the ones loaded (the second walkthrough).
    [w startVersions:nil];
    [w reload];
    w.keptBefore = YES;
    w.stage = Stage::kept;
    [w rebuild:nullptr];
    [w expect:[[w words] containsString:@"The 19:51 version is on disk"]
         what:@"Reload, then Keep Before: the 19:51 version is still offered"];
    [w reload];
    [w expect:[[w words] containsString:@"Playing Now (19:51)"] &&
              [[w words] containsString:@"Before (19:42)"]
         what:@"Reload after Keep Before brings the 19:51 version back"];
    w.keptBefore = NO;
    w.stage = Stage::kept;
    [w rebuild:nullptr];
    [w expect:![[w words] containsString:@"is on disk"]
         what:@"Keep Now with the newest version: nothing waits on disk"];
    // The focus and the scroll position stay through an update, in a
    // window short enough for Speakers to scroll 40 points (a position
    // past the end is now brought within range).
    [w startComparing:nil];
    w.selected = 4;
    w.workspace = e::Workspace::speakers;
    w.height = 580;
    [w rebuild:nullptr];
    [w->_scroll.contentView scrollToPoint:NSMakePoint(0, 40)];
    [w->_scroll reflectScrolledClipView:w->_scroll.contentView];
    NSTextField* field = (NSTextField*)find_control(
        w.window.contentView, @"Left treble · Out 5, trim", [NSTextField class]);
    [w.window makeFirstResponder:field];
    const CGFloat before = w->_scroll.contentView.bounds.origin.y;
    [w rebuild:nullptr];
    [w expect:[[w focusName] hasPrefix:@"Left treble · Out 5, trim"]
         what:@"the focus stays in the trim box through an update"];
    [w expect:before > 1 && std::fabs(w->_scroll.contentView.bounds.origin.y - before) < 1
         what:@"the workspace stays where it was scrolled through an update"];
    w.height = 640;
    // Dimmed: what the mock-up does not model.
    NSControl* blind = (NSControl*)find_control(w.window.contentView, @"Start Blind Test");
    [w expect:blind != nil && !blind.enabled
         what:@"controls the mock-up does not model are dimmed"];
    w.workspace = e::Workspace::analysis;
    for (const int width : {760, 960}) {
        w.width = width;
        w.height = 680;
        [w rebuild:nullptr];
        [w picture:folder name:[NSString stringWithFormat:@"size-%d", width]];
    }
    w.workspace = e::Workspace::speakers;
    [w rebuild:nullptr];
    table =
        (NSTableView*)find_control(w.window.contentView, @"Speakers", [NSTableView class], true);
    [w expect:table.selectedRow == static_cast<NSInteger>(w.selected)
         what:@"at 960, Speakers selects the speaker Adjust changes"];
    [w picture:folder name:@"size-960-speakers"];
    // Speakers beside Response only on the user's request (decision 21).
    w.width = 1152;
    [w rebuild:nullptr];
    bar = (NSSegmentedControl*)find_control(w.window.contentView, @"Workspace",
                                            [NSSegmentedControl class]);
    [w expect:w.workspace == e::Workspace::speakers && bar.segmentCount == 3
         what:@"at 1152, Speakers stays a workspace until the user puts it beside Response"];
    NSButton* beside =
        (NSButton*)find_control(w.window.contentView, @"Show Speakers beside", [NSButton class]);
    beside.state = NSControlStateValueOn;
    [w pressed:beside];
    table =
        (NSTableView*)find_control(w.window.contentView, @"Speakers", [NSTableView class], true);
    bar = (NSSegmentedControl*)find_control(w.window.contentView, @"Workspace",
                                            [NSSegmentedControl class]);
    [w expect:table.selectedRow == static_cast<NSInteger>(w.selected) && bar.segmentCount == 2 &&
              bar.selectedSegment == 0
         what:@"Beside Response puts Speakers beside Response, keeping the speaker, and the bar "
              @"offers Response and Details"];
    [w picture:folder name:@"size-1152-beside"];
    w.width = 760;
    [w rebuild:nullptr];
    bar = (NSSegmentedControl*)find_control(w.window.contentView, @"Workspace",
                                            [NSSegmentedControl class]);
    [w expect:bar.segmentCount == 3 && w.workspace == e::Workspace::speakers &&
              find_control(w.window.contentView, @"Show Speakers beside") == nil
         what:@"too narrow: Speakers is a workspace again, where the user was"];
    w.width = 1152;
    [w rebuild:nullptr];
    bar = (NSSegmentedControl*)find_control(w.window.contentView, @"Workspace",
                                            [NSSegmentedControl class]);
    [w expect:w.besideAnalysis && bar.segmentCount == 2
         what:@"widening again brings Speakers back beside Response: the choice is remembered"];
    // ⌘4 gives task 3 its own start, also after task 5 lowered a trim and
    // Match levels was turned off (the second walkthrough).
    w.width = 560;
    w.height = 640;
    [w setSpeaker:0 trim:YES value:-2];
    w.matched = NO;
    [w startClipping:nil];
    [w expect:[[w words] containsString:@"C could clip"] && w.matched &&
              std::fabs(w->_trim[0]) < 0.01
         what:@"⌘4 starts task 3 afresh: C could clip, with the example's trims and Match levels"];
    // Command-A, then typing, replaces a typed value (the second
    // walkthrough got −20.0 for −2 without an Edit menu).
    [w startComparing:nil];
    w.selected = 0;
    w.workspace = e::Workspace::speakers;
    [w rebuild:nullptr];
    NSTextField* typed = (NSTextField*)find_control(
        w.window.contentView, @"Left bass · Out 1, trim", [NSTextField class]);
    [w.window makeFirstResponder:typed];
    NSMenuItem* all = nil;
    for (NSMenuItem* menu in NSApp.mainMenu.itemArray)
        for (NSMenuItem* item in menu.submenu.itemArray)
            if (item.action == @selector(selectAll:) && [item.keyEquivalent isEqualToString:@"a"])
                all = item;
    NSTextView* editor = (NSTextView*)[w.window fieldEditor:NO forObject:typed];
    if (all && editor) {
        [NSApp sendAction:all.action to:editor from:all];
        [editor insertText:@"-2" replacementRange:editor.selectedRange];
    }
    [w expect:all != nil && [editor.string isEqualToString:@"-2"]
         what:@"Edit ▸ Select All (⌘A), then typing −2, replaces the typed value"];
    [typed abortEditing];
    w.workspace = e::Workspace::analysis;
    // Speakers at 560 where the height is short: Windows at 125% and 150%
    // needs 22 points more than 640, and jrp let it scroll (19 December
    // 2026) provided the fade shows, every control and line stays
    // reachable and nothing is cut at the bottom. Here 22 points short of
    // the Mac's own need: the workspace scrolls, the fade shows, the scope
    // line stays right under the Adjusting heading, and scrolled to its
    // end Adjust shows whole.
    [w startComparing:nil];
    w.selected = 4;
    w.workspace = e::Workspace::speakers;
    w.width = 560;
    w.height = 640;
    [w.window makeFirstResponder:nil];
    [w rebuild:nullptr];
    // What the window needs: the workspace's content at its least (the
    // table at three rows), not the clip it fills.
    const CGFloat needs = NSHeight(w.window.contentView.frame) - NSHeight(w->_scroll.frame) +
                          w->_scroll.documentView.subviews.firstObject.fittingSize.height;
    w.height = static_cast<int>(std::lround(needs)) - 22;
    [w rebuild:nullptr];
    const BOOL cue = [w continuesBelow] && !w->_fade.hidden;
    [w picture:folder name:@"speakers-560-short"];
    NSClipView* shortened = w->_scroll.contentView;
    [shortened scrollToPoint:NSMakePoint(0, NSHeight(w->_scroll.documentView.frame) -
                                                NSHeight(shortened.bounds))];
    [w->_scroll reflectScrolledClipView:shortened];
    NSView* adjust_parts[] = {
        find_words(w.window.contentView, @"Adjusting "),
        find_words(w.window.contentView, @"These settings apply to every filter in the bank."),
        find_control(w.window.contentView, @"Left treble · Out 5, trim", [NSTextField class]),
        find_control(w.window.contentView, @"Reset Alignment", [NSButton class]),
        find_words(w.window.contentView, @"dBFS)."),
    };
    BOOL whole = YES;
    for (NSView* part : adjust_parts)
        whole = whole && part &&
                NSContainsRect(shortened.bounds, [part convertRect:part.bounds toView:shortened]);
    const NSRect heading_at = [adjust_parts[0] convertRect:adjust_parts[0].bounds toView:nil];
    const NSRect scope_at = [adjust_parts[1] convertRect:adjust_parts[1].bounds toView:nil];
    const CGFloat gap_below = NSMinY(heading_at) - NSMaxY(scope_at);
    std::printf("     (Speakers needs %.0f; fade before %s, after %s; Adjust whole %s; scope "
                "line %.1f below the heading)\n",
                needs, cue ? "shown" : "hidden", w->_fade.hidden ? "hidden" : "shown",
                whole ? "yes" : "no", gap_below);
    [w expect:cue && whole && w->_fade.hidden && gap_below > -0.5 && gap_below <= 8
         what:[NSString stringWithFormat:@"Speakers at 560 × %d (22 points short): the fade shows, "
                                         @"the scope line is right under the Adjusting heading, "
                                         @"and scrolled to its end every line and control of "
                                         @"Adjust shows whole",
                                         w.height]];
    [w picture:folder name:@"speakers-560-short-end"];
    w.height = 640;
    w.workspace = e::Workspace::analysis;
    // The bottom edge (the second walkthrough): at the size granted, with
    // Speakers beside or not, the window keeps its height, the workspace
    // scrolls to its end, and the fade shows exactly while more is below.
    struct Granted {
        int width, height;
        BOOL beside;
    };
    for (const Granted g : {Granted{560, 640, NO}, Granted{960, 680, YES}, Granted{1152, 680, YES}})
        for (const int start : {3, 4}) {
            w.besideAnalysis = g.beside;
            w.width = g.width;
            w.height = g.height;
            if (start == 3)
                [w startVersions:nil];
            else
                [w startClipping:nil];
            NSString* at =
                [NSString stringWithFormat:@"at %d × %d%@, ⌘%d", g.width, g.height,
                                           g.beside ? @" with Speakers beside" : @"", start];
            const BOOL below = [w continuesBelow];
            [w expect:std::lround(NSHeight(w.window.contentView.frame)) == g.height &&
                      below == !w->_fade.hidden
                 what:[at stringByAppendingString:@": the window keeps its height and the fade "
                                                  @"shows while more is below"]];
            if (g.width == 560 && start == 3)
                [w expect:below
                     what:@"at 560 × 640, the file comparison continues below: its fade shows"];
            NSClipView* clip = w->_scroll.contentView;
            [clip scrollToPoint:NSMakePoint(0, NSHeight(w->_scroll.documentView.frame) -
                                                   NSHeight(clip.bounds))];
            [w->_scroll reflectScrolledClipView:clip];
            [w expect:![w continuesBelow] && w->_fade.hidden
                 what:[at stringByAppendingString:@": scrolled to its end, the fade goes"]];
            if (g.width == 560)
                [w picture:folder name:[NSString stringWithFormat:@"edge-560-%d-end", start]];
        }
    w.besideAnalysis = NO;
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
    // The standard Edit menu: without it, Command-A in a typed value did
    // nothing and typing added to the old text (−20.0 for −2; the second
    // walkthrough). A plug-in's window gets no menu of its own, so the
    // editors handle these keys themselves (the plan's typed values).
    NSMenuItem* edit = [bar addItemWithTitle:@"" action:nil keyEquivalent:@""];
    edit.submenu = [[NSMenu alloc] initWithTitle:@"Edit"];
    [edit.submenu addItemWithTitle:@"Undo" action:@selector(undo:) keyEquivalent:@"z"];
    [edit.submenu addItemWithTitle:@"Redo" action:@selector(redo:) keyEquivalent:@"Z"];
    [edit.submenu addItem:[NSMenuItem separatorItem]];
    [edit.submenu addItemWithTitle:@"Cut" action:@selector(cut:) keyEquivalent:@"x"];
    [edit.submenu addItemWithTitle:@"Copy" action:@selector(copy:) keyEquivalent:@"c"];
    [edit.submenu addItemWithTitle:@"Paste" action:@selector(paste:) keyEquivalent:@"v"];
    [edit.submenu addItemWithTitle:@"Select All" action:@selector(selectAll:) keyEquivalent:@"a"];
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
        {@"Start: C Could Clip", @selector(startClipping:), @"4", 0},
        {@"Window 560 × 640", @selector(size:), @"5", 560},
        {@"Window 760 × 680", @selector(size:), @"7", 760},
        {@"Window 960 × 680", @selector(size:), @"9", 960},
        {@"Window 1152 × 680", @selector(size:), @"0", 1152},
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
    [walk note:@"Ready. The Walkthrough menu sets each task's start (Command-1 to Command-4)."];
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
                     "Needs: the height with the workspace's flexible part at its least (the "
                     "plot's curves, three table rows or three lines of technical details). Top "
                     "and Playback stay in view; the Workspace is what would scroll where the "
                     "window cannot grow.\n\n",
                    [[NSProcessInfo processInfo] operatingSystemVersionString],
                    [NSFont systemFontSize], [NSFont smallSystemFontSize], e::margin,
                    e::margin_vertical, e::gap, e::plot_least,
                    NSApp.fullKeyboardAccessEnabled ? @"on" : @"off"];
        [report appendString:@"| Mock-up | Size | Needs | Top | Workspace | Playback | "
                             @"Flexible part at the size | Rows too wide |\n| --- | --- | --- | "
                             @"--- | --- | --- | --- | --- |\n"];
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
            const CGFloat spare = NSHeight(b.flex.frame) - b.flex_least;
            // Speakers beside Response can need more than the left column:
            // the window needs whichever is taller.
            CGFloat right = 0;
            for (const auto& section : b.sections)
                if (section.region == 3)
                    right += NSHeight(section.view.frame) + 2 * e::margin_vertical -
                             (NSHeight(b.right_flex.frame) - b.right_flex_least);
            const CGFloat needs = std::max(NSHeight(b.root.frame) - spare, right);
            // The flexible part's height at the size (the plot's curves).
            const CGFloat curves = NSHeight(b.flex.frame) - (b.flex == b.plot ? e::axis_bottom : 0);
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
            NSArray<NSString*>* regions =
                @[ @"top", @"workspace", @"playback", @"Speakers beside" ];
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
            if (!b.shortened.empty())
                cut += (cut.empty() ? "" : ", ") + b.shortened + " (bounded)";
            const bool fits = needs <= s.height + 0.5 && too_wide.empty();
            [report
                appendFormat:@"| %@%@ | %d × %d | %.0f%@ | %.0f | %.0f | %.0f | %@ %.0f | %@ |\n",
                             ns(s.id), s.expect_fit ? @"" : @" (made to overflow)", s.width,
                             s.height, needs, needs > s.height + 0.5 ? @" (does not fit)" : @"",
                             region[0], region[1], region[2], ns(b.flex_name), curves,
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
