// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-101, step 0 of the filter banks plan
// (docs/project/plans/2026-12-12-filter-banks-outputs-and-display.md#layout-and-sizes):
// lays out jrp's Option E window with AppKit's own controls at their system
// sizes, for each mock-up in option_e_content.hpp, and reports
//
// - the height each window needs with the plot at its least (110 points of
//   curves), against the target size, and the plot's height at the target;
// - each row's natural width against the width it has, so a row that would
//   be cut off or squeezed is named;
// - every control's accessible role and name, and any control without one;
// - the contrast of the window's text and curve colours in Light and Dark.
//
// It draws each window in Light and Dark to PNG files. A design tool, not a
// test of the plug-in: nothing here is Convolver's window. Build and run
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

// The window's own helpers, repeated here so that the probe stands alone:
// the fonts, labels and stacks of the usual macOS panel.
NSFont* body_font() {
    return [NSFont systemFontOfSize:[NSFont systemFontSize]];
}
NSFont* small_font() {
    return [NSFont systemFontOfSize:[NSFont smallSystemFontSize]];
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
// curve colour dark enough to read on the plot's white.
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
NSTextField* label(NSFont* font, NSColor* colour) {
    NSTextField* text = [NSTextField labelWithString:@""];
    text.font = font;
    text.textColor = colour;
    text.selectable = YES;
    text.lineBreakMode = NSLineBreakByTruncatingTail;
    text.translatesAutoresizingMaskIntoConstraints = NO;
    return text;
}
NSTextField* wrapping(NSFont* font, NSColor* colour, CGFloat wide) {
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

NSString* ns(const char* text) {
    return text ? [NSString stringWithUTF8String:text] : @"";
}

NSFont* semibold(CGFloat size) {
    return [NSFont systemFontOfSize:size weight:NSFontWeightSemibold];
}
NSFont* tabular(NSFont* font) {
    return [NSFont monospacedDigitSystemFontOfSize:font.pointSize weight:NSFontWeightRegular];
}

NSTextField* text(const char* words, NSFont* font, NSColor* colour) {
    NSTextField* field = label(font, colour);
    field.stringValue = ns(words);
    return field;
}
NSTextField* wrapped(const char* words, NSFont* font, NSColor* colour, CGFloat wide) {
    NSTextField* field = wrapping(font, colour, wide);
    field.stringValue = ns(words);
    return field;
}

NSPopUpButton* menu(const char* title, NSString* spoken) {
    NSPopUpButton* button = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
    [button addItemWithTitle:ns(title)];
    button.translatesAutoresizingMaskIntoConstraints = NO;
    button.accessibilityLabel = spoken;
    return button;
}
NSPopUpButton* pull_down(const char* title) {
    NSPopUpButton* button = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:YES];
    [button addItemWithTitle:ns(title)];
    [button addItemWithTitle:@"Choose File…"];
    button.translatesAutoresizingMaskIntoConstraints = NO;
    return button;
}
NSButton* check(const char* title, bool on) {
    NSButton* button = [NSButton checkboxWithTitle:ns(title) target:nil action:nil];
    button.state = on ? NSControlStateValueOn : NSControlStateValueOff;
    button.translatesAutoresizingMaskIntoConstraints = NO;
    return button;
}
NSButton* push(const char* title) {
    NSButton* button = [NSButton buttonWithTitle:ns(title) target:nil action:nil];
    button.translatesAutoresizingMaskIntoConstraints = NO;
    return button;
}
// A disclosure triangle with its words, as the window's Technical details.
NSStackView* disclosure(const char* title, NSFont* font) {
    NSButton* triangle = [[NSButton alloc] init];
    triangle.bezelStyle = NSBezelStyleDisclosure;
    [triangle setButtonType:NSButtonTypeOnOff];
    triangle.title = @"";
    triangle.accessibilityLabel = ns(title);
    triangle.translatesAutoresizingMaskIntoConstraints = NO;
    NSTextField* words = text(title, font, [NSColor labelColor]);
    words.accessibilityElement = NO; // The triangle has its name.
    return stack(@[ triangle, words ], NSUserInterfaceLayoutOrientationHorizontal, 2);
}
// A typed value with a stepper beside it, as the plan's controls.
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
// A row that keeps to its content's width unless a constraint widens it.
NSStackView* row(NSArray<NSView*>* views, CGFloat spacing) {
    NSStackView* line = stack(views, NSUserInterfaceLayoutOrientationHorizontal, spacing);
    [line setHuggingPriority:NSLayoutPriorityDefaultHigh
              forOrientation:NSLayoutConstraintOrientationHorizontal];
    return line;
}
NSView* spacer() {
    NSView* view = [[NSView alloc] init];
    view.translatesAutoresizingMaskIntoConstraints = NO;
    stretches(view);
    return view;
}
NSBox* separator_line() {
    NSBox* line = [[NSBox alloc] init];
    line.boxType = NSBoxSeparator;
    line.translatesAutoresizingMaskIntoConstraints = NO;
    return line;
}
// A grouped area of the usual macOS kind, holding `content`.
NSBox* group(NSView* content) {
    NSBox* box = [[NSBox alloc] init];
    box.titlePosition = NSNoTitle;
    box.contentViewMargins = NSMakeSize(10, 8);
    box.translatesAutoresizingMaskIntoConstraints = NO;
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
// A message box tinted with `tone`, as the window's DIAG-2 message.
NSBox* message(const char* words, NSColor* tone, const char* fix, CGFloat wide) {
    NSImageView* symbol = [NSImageView
        imageViewWithImage:[NSImage imageWithSystemSymbolName:@"exclamationmark.triangle.fill"
                                     accessibilityDescription:@"Needs attention"]];
    symbol.contentTintColor = tone;
    symbol.translatesAutoresizingMaskIntoConstraints = NO;
    NSButton* button = fix ? push(fix) : nil;
    const CGFloat text_wide = wide - 20 - 22 - (button ? button.fittingSize.width + 8 : 0);
    NSTextField* field = wrapped(words, body_font(), [NSColor labelColor], text_wide);
    NSStackView* line = row(button ? @[ symbol, field, button ] : @[ symbol, field ], 6);
    line.alignment = NSLayoutAttributeCenterY;
    NSBox* box = [[NSBox alloc] init];
    box.boxType = NSBoxCustom;
    box.cornerRadius = 6;
    box.borderColor = with_alpha(tone, 0.6);
    box.fillColor = with_alpha(tone, 0.12);
    box.contentViewMargins = NSMakeSize(10, 6);
    box.translatesAutoresizingMaskIntoConstraints = NO;
    NSView* holder = box.contentView;
    [holder addSubview:line];
    [NSLayoutConstraint activateConstraints:@[
        [line.leadingAnchor constraintEqualToAnchor:holder.leadingAnchor],
        [line.trailingAnchor constraintEqualToAnchor:holder.trailingAnchor],
        [line.topAnchor constraintEqualToAnchor:holder.topAnchor],
        [line.bottomAnchor constraintEqualToAnchor:holder.bottomAnchor],
    ]];
    return box;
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

double lowpass(double f, double corner) {
    return 1.0 / (1.0 + std::pow(f / corner, 4.0));
}
double bump(double f, double centre, double gain_db, double q) {
    const double x = std::log2(f / centre) * q;
    return gain_db * std::exp(-x * x);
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
@interface OptionESwatch : NSView
@property(strong, nonatomic) NSColor* colour;
@property(nonatomic) BOOL dashed;
@end
@implementation OptionESwatch
- (NSSize)intrinsicContentSize {
    return NSMakeSize(18, 10);
}
- (void)drawRect:(NSRect)dirty {
    (void)dirty;
    NSBezierPath* line = [NSBezierPath bezierPath];
    [line moveToPoint:NSMakePoint(0, 5)];
    [line lineToPoint:NSMakePoint(18, 5)];
    line.lineWidth = 1.5;
    if (_dashed) {
        const CGFloat pattern[] = {3, 2};
        [line setLineDash:pattern count:2 phase:0];
    }
    [_colour setStroke];
    [line stroke];
}
@end

// The plot: a plain background, a hairline grid and the curves, drawn with
// synthetic data; the axes' figures sit outside the curves' area.
@interface OptionEPlot : NSView
@property(nonatomic) BOOL decay;
@property(nonatomic) BOOL compared;
@property(nonatomic) NSInteger selected;
@property(nonatomic) BOOL cursor;
@end
@implementation OptionEPlot
- (BOOL)isFlipped {
    return YES;
}
- (NSArray<NSColor*>*)colours {
    return curve_colours();
}
- (void)drawRect:(NSRect)dirty {
    (void)dirty;
    const NSRect area = NSMakeRect(e::axis_left, 0, NSWidth(self.bounds) - e::axis_left - 1,
                                   NSHeight(self.bounds) - e::axis_bottom);
    [[NSColor textBackgroundColor] setFill];
    NSRectFill(area);
    NSDictionary* figures = @{
        NSFontAttributeName : tabular([NSFont systemFontOfSize:10]),
        NSForegroundColorAttributeName : secondary_text()
    };
    const auto x_of = [&](double fraction) { return NSMinX(area) + fraction * NSWidth(area); };
    const auto y_of = [&](double fraction) { return NSMinY(area) + fraction * NSHeight(area); };
    const auto hairline = [&](NSPoint a, NSPoint b, NSColor* colour, CGFloat wide) {
        NSBezierPath* line = [NSBezierPath bezierPath];
        [line moveToPoint:a];
        [line lineToPoint:b];
        line.lineWidth = wide;
        [colour setStroke];
        [line stroke];
    };
    NSColor* grid = [NSColor separatorColor];
    if (_decay) {
        for (int s = 0; s <= 4; ++s) {
            const CGFloat x = x_of(s / 4.0);
            hairline(NSMakePoint(x, NSMinY(area)), NSMakePoint(x, NSMaxY(area)), grid, 0.5);
            NSString* tick = [NSString stringWithFormat:@"%d s", s];
            const NSSize size = [tick sizeWithAttributes:figures];
            [tick drawAtPoint:NSMakePoint(std::min(x - size.width / 2, NSMaxX(area) - size.width),
                                          NSMaxY(area) + 1)
                withAttributes:figures];
        }
        for (int db = 0; db >= -60; db -= 10) {
            const CGFloat y = y_of(-db / 60.0);
            hairline(NSMakePoint(NSMinX(area), y), NSMakePoint(NSMaxX(area), y), grid, 0.5);
            NSString* tick = [NSString stringWithFormat:@"%d", db];
            const NSSize size = [tick sizeWithAttributes:figures];
            [tick drawAtPoint:NSMakePoint(NSMinX(area) - size.width - 3, y - size.height / 2)
                withAttributes:figures];
        }
        const double times[] = {3.1, 2.9, 2.6, 2.2, 1.9, 1.5, 1.1};
        for (int band = 0; band < 7; ++band) {
            NSColor* shade = with_alpha([NSColor controlAccentColor], 1.0 - band * 0.11);
            // Straight to 60 dB down at the band's decay time.
            hairline(NSMakePoint(x_of(0), y_of(0)), NSMakePoint(x_of(times[band] / 4.0), y_of(1.0)),
                     shade, 1.5);
        }
    } else {
        const double lines[] = {20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000};
        const char* names[] = {"20", "50", "100", "200", "500", "1k", "2k", "5k", "10k", "20k Hz"};
        for (int i = 0; i < 10; ++i) {
            const CGFloat x = x_of(std::log10(lines[i] / 20) / 3);
            hairline(NSMakePoint(x, NSMinY(area)), NSMakePoint(x, NSMaxY(area)), grid, 0.5);
            NSString* tick = ns(names[i]);
            const NSSize size = [tick sizeWithAttributes:figures];
            const CGFloat left = i == 0 ? x : i == 9 ? x - size.width : x - size.width / 2;
            [tick drawAtPoint:NSMakePoint(left, NSMaxY(area) + 1) withAttributes:figures];
        }
        for (int db = 6; db >= -30; db -= 6) {
            const CGFloat y = y_of((6.0 - db) / 36.0);
            hairline(NSMakePoint(NSMinX(area), y), NSMakePoint(NSMaxX(area), y),
                     db == 0 ? [NSColor tertiaryLabelColor] : grid, db == 0 ? 1.0 : 0.5);
            NSString* tick = db > 0 ? [NSString stringWithFormat:@"+%d", db]
                                    : [NSString stringWithFormat:@"%d", db];
            const NSSize size = [tick sizeWithAttributes:figures];
            [tick drawAtPoint:NSMakePoint(NSMinX(area) - size.width - 3, y - size.height / 2)
                withAttributes:figures];
        }
        for (int pass = 0; pass < (_compared ? 2 : 1); ++pass) {
            for (NSInteger speaker = 0; speaker < 3; ++speaker) {
                NSBezierPath* curve = [NSBezierPath bezierPath];
                for (int i = 0; i <= 160; ++i) {
                    const double f = 20 * std::pow(10.0, 3.0 * i / 160);
                    double level = 0;
                    if (speaker == 0)
                        level =
                            20 * std::log10(lowpass(f, 300)) + bump(f, 63, pass ? 0 : -1.8, 2.2);
                    else if (speaker == 1)
                        level = 20 * std::log10(lowpass(300, f) * lowpass(f, 3000)) - 1.0;
                    else
                        level = 20 * std::log10(lowpass(3000, f)) - 2.0 +
                                bump(f, 9000, pass ? 0 : -1.0, 1.0);
                    level = std::max(-30.0, level - 3.0);
                    const NSPoint p = NSMakePoint(x_of(i / 160.0), y_of((6.0 - level) / 36.0));
                    if (i == 0)
                        [curve moveToPoint:p];
                    else
                        [curve lineToPoint:p];
                }
                const bool chosen = speaker == _selected;
                curve.lineWidth = chosen ? 2.0 : 1.5;
                if (pass == 1) {
                    const CGFloat pattern[] = {5, 3};
                    [curve setLineDash:pattern count:2 phase:0];
                }
                [with_alpha(self.colours[speaker], chosen ? 1.0 : 0.7) setStroke];
                [curve stroke];
            }
        }
        if (_cursor) {
            const CGFloat x = x_of(std::log10(63.0 / 20) / 3);
            hairline(NSMakePoint(x, NSMinY(area)), NSMakePoint(x, NSMaxY(area)),
                     [NSColor labelColor], 1.0);
        }
    }
    [[NSColor separatorColor] setStroke];
    NSFrameRectWithWidth(area, 1);
}
@end

// The full speaker table at 960 points: a native table, read cell by cell.
@interface OptionETable : NSObject <NSTableViewDataSource, NSTableViewDelegate>
@end
@implementation OptionETable
- (NSInteger)numberOfRowsInTableView:(NSTableView*)table {
    (void)table;
    return static_cast<NSInteger>(e::speakers.size());
}
- (NSView*)tableView:(NSTableView*)table
    viewForTableColumn:(NSTableColumn*)column
                   row:(NSInteger)i {
    (void)table;
    const e::Speaker& s = e::speakers[static_cast<std::size_t>(i)];
    NSString* which = column.identifier;
    if ([which isEqualToString:@"mute"] || [which isEqualToString:@"solo"]) {
        NSButton* box = check("", false);
        box.accessibilityLabel = [NSString stringWithFormat:@"%s, %@", s.name, which];
        return box;
    }
    NSString* value = nil;
    if ([which isEqualToString:@"speaker"])
        value = [NSString stringWithFormat:@"%s  %s", s.name, s.output];
    else if ([which isEqualToString:@"adjusted"])
        value =
            std::string(s.trim) == "0.0"
                ? @"—"
                : [NSString stringWithFormat:@"%s dB, %s ms, %s", s.trim, s.delay_ms, s.polarity];
    else if ([which isEqualToString:@"now"])
        value = [NSString stringWithFormat:@"%.1f", s.now_dbfs];
    else
        value = [NSString stringWithFormat:@"%.0f dB", s.peak_below];
    NSTextField* field = label(tabular(body_font()), [NSColor labelColor]);
    field.stringValue = value;
    return field;
}
@end

namespace {

struct Built {
    OptionEBackground* root = nil;
    OptionEPlot* plot = nil;
    NSStackView* column = nil; // The window's one column (the left one at 960).
    NSView* right = nil;       // The speaker table's column at 960.
    std::vector<std::pair<std::string, NSView*>> sections;
    std::vector<std::pair<std::string, NSView*>> rows; // Rows whose width matters.
    OptionETable* table_source = nil;
};

void add(Built& b, const char* name, NSView* view, bool width_matters = false) {
    [b.column addArrangedSubview:view];
    b.sections.emplace_back(name, view);
    if (width_matters)
        b.rows.emplace_back(name, view);
}

NSView* comparison(Built& b, const e::Scenario& s, CGFloat wide) {
    NSTextField* question =
        text(s.question, semibold([NSFont systemFontSize]), [NSColor labelColor]);
    NSButton* match = check("Match loudness", true);
    NSButton* blind = push("Start Blind Test");
    NSStackView* heading = row(@[ question, spacer(), match, blind ], 10);
    fixed_width(heading, wide);
    b.rows.emplace_back("comparison heading", heading);

    const auto side = [&](const e::Side& who, bool playing) {
        NSMutableAttributedString* title = [[NSMutableAttributedString alloc] init];
        NSColor* main =
            playing ? [NSColor alternateSelectedControlTextColor] : [NSColor labelColor];
        NSColor* under = playing ? with_alpha([NSColor alternateSelectedControlTextColor], 0.8)
                                 : secondary_text();
        NSMutableParagraphStyle* left = [[NSMutableParagraphStyle alloc] init];
        left.alignment = NSTextAlignmentLeft;
        [title
            appendAttributedString:[[NSAttributedString alloc]
                                       initWithString:[ns(who.name) stringByAppendingString:@"\n"]
                                           attributes:@{
                                               NSFontAttributeName :
                                                   semibold([NSFont systemFontSize]),
                                               NSForegroundColorAttributeName : main,
                                               NSParagraphStyleAttributeName : left
                                           }]];
        [title appendAttributedString:[[NSAttributedString alloc]
                                          initWithString:ns(who.detail)
                                              attributes:@{
                                                  NSFontAttributeName : small_font(),
                                                  NSForegroundColorAttributeName : under,
                                                  NSParagraphStyleAttributeName : left
                                              }]];
        NSButton* button = [[NSButton alloc] init];
        button.bezelStyle = NSBezelStyleFlexiblePush;
        [button setButtonType:NSButtonTypePushOnPushOff];
        button.attributedTitle = title;
        button.alignment = NSTextAlignmentLeft;
        button.state = playing ? NSControlStateValueOn : NSControlStateValueOff;
        if (playing)
            button.bezelColor = [NSColor controlAccentColor];
        button.accessibilityLabel =
            [NSString stringWithFormat:@"%@, %@", ns(who.name), ns(who.detail)];
        button.translatesAutoresizingMaskIntoConstraints = NO;
        return button;
    };
    NSButton* playing = side(s.playing, true);
    NSButton* other = side(s.other, false);
    NSMutableArray<NSView*>* parts = [NSMutableArray arrayWithObject:playing];
    NSView* other_side = other;
    if (s.other_menu) {
        NSPopUpButton* choose = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:YES];
        [choose addItemWithTitle:@""];
        [choose addItemWithTitle:@"A · Original"];
        [choose addItemWithTitle:@"C · Quiet"];
        choose.bezelStyle = NSBezelStyleFlexiblePush;
        choose.accessibilityLabel = @"Choose another filter to compare; does not switch";
        choose.translatesAutoresizingMaskIntoConstraints = NO;
        fixed_width(choose, 30);
        NSStackView* joined = row(@[ other, choose ], 0);
        joined.alignment = NSLayoutAttributeTop;
        [choose.heightAnchor constraintEqualToAnchor:other.heightAnchor].active = YES;
        other_side = joined;
    }
    [parts addObject:other_side];
    NSStackView* pair = row(parts, 8);
    pair.distribution = NSStackViewDistributionFillEqually;
    pair.alignment = NSLayoutAttributeTop;
    [other.heightAnchor constraintEqualToAnchor:playing.heightAnchor].active = YES;
    fixed_width(pair, wide);
    NSMutableArray<NSView*>* lines = [NSMutableArray arrayWithObjects:heading, pair, nil];
    if (s.keep_buttons) {
        NSStackView* keep = row(@[ push("Keep Now"), push("Keep Before") ], 8);
        [lines addObject:keep];
    }
    return stack(lines, NSUserInterfaceLayoutOrientationVertical, 6);
}

// `compact`: the Measured line alone, the rest one click away, for a window
// whose content would otherwise squeeze the plot below its least.
NSView* finding(const e::Finding& f, CGFloat wide, bool compact) {
    NSMutableArray<NSView*>* parts = [NSMutableArray array];
    if (f.scope)
        [parts
            addObject:text(f.scope, semibold([NSFont smallSystemFontSize]), [NSColor labelColor])];
    const CGFloat head = 72;
    NSGridView* grid = [NSGridView gridViewWithNumberOfColumns:2 rows:0];
    grid.rowSpacing = 2;
    grid.columnSpacing = 6;
    const auto line = [&](const char* name, const char* words) {
        NSTextField* key = text(name, small_font(), secondary_text());
        NSTextField* value = wrapped(words, body_font(), [NSColor labelColor], wide - head - 6);
        value.accessibilityLabel = [NSString stringWithFormat:@"%s: %s", name, words];
        [grid addRowWithViews:@[ key, value ]];
    };
    line("Measured", f.measured);
    if (!compact) {
        line("Might mean", f.might_mean);
        line("Try", f.try_this);
    }
    [grid columnAtIndex:0].width = head;
    grid.translatesAutoresizingMaskIntoConstraints = NO;
    [parts addObject:grid];
    if (compact)
        [parts addObject:disclosure(f.more ? "Might mean, Try and more" : "Might mean and Try",
                                    small_font())];
    else if (f.more)
        [parts addObject:disclosure(f.more, small_font())];
    return stack(parts, NSUserInterfaceLayoutOrientationVertical, 3);
}

NSView* strip(Built& b, std::size_t i, CGFloat wide) {
    const e::Speaker& s = e::speakers[i];
    NSString* who = [NSString stringWithFormat:@"%s %s", s.name, s.output];
    NSLevelIndicator* now = [[NSLevelIndicator alloc] init];
    now.levelIndicatorStyle = NSLevelIndicatorStyleContinuousCapacity;
    now.minValue = -60;
    now.maxValue = 0;
    now.doubleValue = s.now_dbfs;
    now.fillColor = [NSColor secondaryLabelColor];
    now.accessibilityLabel = [who stringByAppendingString:@", level now"];
    fixed_width(now, 40);
    // Three lines, since the first run (13 December 2026) found two lines
    // too wide for 560 points: the speaker, its level now, Mute and Solo; its
    // peak so far; then Trim, Delay and Polarity.
    NSStackView* first = row(
        @[
            text("Speaker", body_font(), secondary_text()),
            menu([[NSString stringWithFormat:@"%s · %s", s.name, s.output] UTF8String], @"Speaker"),
            check("Mute", false), check("Solo", false), spacer(),
            text("Now", body_font(), secondary_text()), now,
            text([[NSString stringWithFormat:@"%.1f", s.now_dbfs] UTF8String], tabular(body_font()),
                 [NSColor labelColor])
        ],
        8);
    fixed_width(first, wide - 20);
    NSTextField* peak = text([[NSString stringWithFormat:@"Peak so far %.0f dB below clipping",
                                                         s.peak_below] UTF8String],
                             tabular(small_font()), secondary_text());
    NSPopUpButton* polarity = menu(s.polarity, [who stringByAppendingString:@", polarity"]);
    NSStackView* second = row(
        @[
            text("Trim", body_font(), secondary_text()),
            number(s.trim, 44, [who stringByAppendingString:@", trim, decibels"]),
            text("dB", body_font(), [NSColor labelColor]),
            text("Delay", body_font(), secondary_text()),
            number(s.delay_ms, 44, [who stringByAppendingString:@", delay, milliseconds"]),
            text("ms =", body_font(), [NSColor labelColor]),
            number(s.delay_samples, 36, [who stringByAppendingString:@", delay, samples"]),
            text("samples", body_font(), [NSColor labelColor]), polarity
        ],
        6);
    b.rows.emplace_back("speaker strip, first line", first);
    b.rows.emplace_back("speaker strip, third line", second);
    NSStackView* both =
        stack(@[ first, peak, second ], NSUserInterfaceLayoutOrientationVertical, 5);
    NSBox* box = group(both);
    fixed_width(box, wide);
    return box;
}

NSView* playback(Built& b, const e::Scenario& s, CGFloat wide) {
    NSMutableArray<NSView*>* lines = [NSMutableArray arrayWithObject:separator_line()];
    if (s.reverb_playback) {
        NSSlider* mix = [NSSlider sliderWithValue:30 minValue:0 maxValue:100 target:nil action:nil];
        mix.accessibilityLabel = @"Mix";
        fixed_width(mix, 160);
        NSStackView* first = row(
            @[
                text("Gain", body_font(), secondary_text()), number("0.0", 44, @"Gain, decibels"),
                text("dB", body_font(), [NSColor labelColor]),
                text("Gain mode", body_font(), secondary_text()), menu("Estimated", @"Gain mode")
            ],
            6);
        NSStackView* second = row(
            @[
                text("Mix", body_font(), secondary_text()), mix,
                text("30% reverb", tabular(body_font()), [NSColor labelColor]),
                text("Latency", body_font(), secondary_text()), menu("None", @"Latency"),
                check("Bypass", false)
            ],
            6);
        b.rows.emplace_back("playback, first line", first);
        b.rows.emplace_back("playback, second line", second);
        [lines addObjectsFromArray:@[ first, second ]];
    } else {
        // Two lines, since the first run found one line too wide: the
        // level settings, then Latency and Bypass with the disclosures.
        NSStackView* first = row(
            @[
                text("Gain", body_font(), secondary_text()), number("−3.0", 44, @"Gain, decibels"),
                text("dB", body_font(), [NSColor labelColor]),
                text("Gain mode", body_font(), secondary_text()), menu("Manual", @"Gain mode"),
                text("Mix", body_font(), secondary_text()), menu("100%", @"Mix")
            ],
            6);
        NSMutableArray<NSView*>* second = [NSMutableArray arrayWithArray:@[
            text("Latency", body_font(), secondary_text()), menu("10.7 ms", @"Latency"),
            check("Bypass", false), spacer()
        ]];
        if (s.all_speakers)
            [second addObject:disclosure("All speakers", body_font())];
        [second addObject:disclosure("Technical details", body_font())];
        NSStackView* line = row(second, 8);
        fixed_width(line, wide);
        b.rows.emplace_back("playback, first line", first);
        b.rows.emplace_back("playback, second line", line);
        [lines addObjectsFromArray:@[ first, line ]];
    }
    if (s.reverb_playback) {
        NSMutableArray<NSView*>* more = [NSMutableArray array];
        if (s.all_speakers)
            [more addObject:disclosure("All speakers", body_font())];
        [more addObject:disclosure("Technical details", body_font())];
        [lines addObject:row(more, 16)];
    }
    NSStackView* all = stack(lines, NSUserInterfaceLayoutOrientationVertical, 8);
    [lines[0].widthAnchor constraintEqualToConstant:wide].active = YES;
    return all;
}

NSView* speaker_table(Built& b, CGFloat wide) {
    NSTextField* heading =
        text("Speakers", semibold([NSFont systemFontSize]), [NSColor labelColor]);
    NSStackView* top = row(@[ heading, spacer(), push("Reset Peaks"), push("Reset…") ], 8);
    fixed_width(top, wide);
    NSTextField* hint = wrapped("Select a row to adjust it; its curve is highlighted.",
                                small_font(), secondary_text(), wide);
    NSTableView* table = [[NSTableView alloc] init];
    const auto column = [&](NSString* key, NSString* title, CGFloat width) {
        NSTableColumn* c = [[NSTableColumn alloc] initWithIdentifier:key];
        c.title = title;
        c.width = width;
        [table addTableColumn:c];
    };
    column(@"speaker", @"Speaker", 130);
    column(@"now", @"Now (dBFS)", 62);
    column(@"peak", @"Peak so far", 70);
    column(@"mute", @"Mute", 34);
    column(@"solo", @"Solo", 34);
    b.table_source = [[OptionETable alloc] init];
    table.dataSource = b.table_source;
    table.delegate = b.table_source;
    table.usesAlternatingRowBackgroundColors = YES;
    table.style = NSTableViewStyleInset;
    table.accessibilityLabel = @"Speakers";
    [table reloadData];
    [table selectRowIndexes:[NSIndexSet indexSetWithIndex:4] byExtendingSelection:NO];
    NSScrollView* scroll = [[NSScrollView alloc] init];
    scroll.documentView = table;
    scroll.hasVerticalScroller = YES;
    scroll.borderType = NSBezelBorder;
    scroll.translatesAutoresizingMaskIntoConstraints = NO;
    const CGFloat rows_height =
        table.headerView.frame.size.height +
        e::speakers.size() * (table.rowHeight + table.intercellSpacing.height) + 4;
    [scroll.heightAnchor constraintEqualToConstant:rows_height].active = YES;
    fixed_width(scroll, wide);
    const e::Speaker& s = e::speakers[4];
    NSString* who = [NSString stringWithFormat:@"%s %s", s.name, s.output];
    NSStackView* edit = row(
        @[
            text("Trim", body_font(), secondary_text()),
            number(s.trim, 44, [who stringByAppendingString:@", trim, decibels"]),
            text("dB", body_font(), [NSColor labelColor]),
            text("Delay", body_font(), secondary_text()),
            number(s.delay_ms, 44, [who stringByAppendingString:@", delay, milliseconds"]),
            text("ms =", body_font(), [NSColor labelColor]),
            number(s.delay_samples, 36, [who stringByAppendingString:@", delay, samples"])
        ],
        6);
    NSStackView* edit2 = row(
        @[
            menu(s.polarity, [who stringByAppendingString:@", polarity"]), check("Mute", false),
            check("Solo", false)
        ],
        8);
    b.rows.emplace_back("speaker editor, first line", edit);
    NSBox* editor = group(stack(
        @[
            text("Adjust Left treble", semibold([NSFont systemFontSize]), [NSColor labelColor]),
            edit, edit2
        ],
        NSUserInterfaceLayoutOrientationVertical, 6));
    fixed_width(editor, wide);
    return stack(@[ top, hint, scroll, editor ], NSUserInterfaceLayoutOrientationVertical, 8);
}

// `squeeze` 1: the finding compact; 2: the exceptions collapsed too.
Built build(const e::Scenario& s, int squeeze) {
    Built b;
    b.root = [[OptionEBackground alloc] initWithFrame:NSMakeRect(0, 0, s.width, s.height)];
    const CGFloat column_width = s.table ? e::left_column_960 : s.width;
    const CGFloat wide = column_width - 2 * e::margin;
    b.column = stack(@[], NSUserInterfaceLayoutOrientationVertical, e::gap);
    b.column.edgeInsets =
        NSEdgeInsetsMake(e::margin_vertical, e::margin, e::margin_vertical, e::margin);
    b.column.distribution = NSStackViewDistributionFill;

    // 1. Choose Filter, the name and the status.
    NSImageView* dot =
        [NSImageView imageViewWithImage:[NSImage imageWithSystemSymbolName:@"checkmark.circle.fill"
                                                  accessibilityDescription:nil]];
    dot.contentTintColor = [NSColor systemGreenColor];
    dot.accessibilityElement = NO;
    dot.translatesAutoresizingMaskIntoConstraints = NO;
    NSTextField* name =
        text(s.filter_name, semibold([NSFont systemFontSize] + 2), [NSColor labelColor]);
    [name setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow
                                   forOrientation:NSLayoutConstraintOrientationHorizontal];
    NSStackView* top = row(
        @[
            pull_down("Choose Filter"), name, spacer(), dot,
            text(s.status, body_font(), [NSColor labelColor])
        ],
        8);
    fixed_width(top, wide);
    add(b, "Choose Filter, name, status", top, true);
    if (s.refusal)
        add(b, "refused file", message(s.refusal, [NSColor systemRedColor], nullptr, wide));
    // 2. The comparison, or one filter's sentence.
    if (s.question)
        add(b, "comparison", comparison(b, s, wide));
    else
        add(b, "description", wrapped(s.description, body_font(), [NSColor labelColor], wide));
    // 3. The quiet line, or the exceptions.
    if (s.quiet)
        add(b, "quiet line", wrapped(s.quiet, tabular(small_font()), secondary_text(), wide));
    if (s.exception && squeeze >= 2)
        add(b, "exception, collapsed",
            disclosure("1 more needs attention: C could clip", body_font()));
    else if (s.exception)
        add(b, "exception",
            message(s.exception, [NSColor systemYellowColor], s.exception_fix, wide));
    // 4. The plot, with its view, input, legend, caption and finding.
    NSSegmentedControl* views = [NSSegmentedControl
        segmentedControlWithLabels:@[ @"Impulse", @"Frequency", @"Phase", @"Decay", @"Routing" ]
                      trackingMode:NSSegmentSwitchTrackingSelectOne
                            target:nil
                            action:nil];
    views.accessibilityLabel = @"View";
    views.translatesAutoresizingMaskIntoConstraints = NO;
    for (NSInteger i = 0; i < views.segmentCount; ++i)
        if ([[views labelForSegment:i] isEqualToString:ns(s.view)])
            views.selectedSegment = i;
    NSStackView* view_row = row(
        @[ views, spacer(), text("Input", body_font(), secondary_text()), menu(s.input, @"Input") ],
        8);
    fixed_width(view_row, wide);
    add(b, "views and input", view_row, true);
    if (s.legend > 0) {
        NSMutableArray<NSView*>* entries = [NSMutableArray array];
        NSArray<NSColor*>* colours = curve_colours();
        const std::size_t shown[] = {0, 2, 4};
        const std::size_t chosen = s.selected == 4 ? 2 : 0;
        for (std::size_t i = 0; i < s.legend; ++i) {
            const e::Speaker& sp = e::speakers[shown[i]];
            OptionESwatch* swatch = [[OptionESwatch alloc] init];
            swatch.colour = colours[i];
            swatch.translatesAutoresizingMaskIntoConstraints = NO;
            NSButton* radio = [NSButton
                radioButtonWithTitle:[NSString stringWithFormat:@"%s %s", sp.name, sp.output]
                              target:nil
                              action:nil];
            radio.state = i == chosen ? NSControlStateValueOn : NSControlStateValueOff;
            [entries addObject:row(@[ swatch, radio ], 3)];
        }
        if (s.question) {
            [entries addObject:spacer()];
            OptionESwatch* solid = [[OptionESwatch alloc] init];
            solid.colour = [NSColor secondaryLabelColor];
            OptionESwatch* dashed = [[OptionESwatch alloc] init];
            dashed.colour = [NSColor secondaryLabelColor];
            dashed.dashed = YES;
            for (OptionESwatch* sw in @[ solid, dashed ])
                sw.translatesAutoresizingMaskIntoConstraints = NO;
            const std::string left(s.playing.name), right(s.other.name);
            [entries addObject:row(
                                   @[
                                       solid,
                                       text(left.substr(0, left.find(' ')).c_str(), small_font(),
                                            secondary_text()),
                                       dashed,
                                       text(right.substr(0, right.find(' ')).c_str(), small_font(),
                                            secondary_text())
                                   ],
                                   3)];
        }
        NSStackView* legend = row(entries, 10);
        fixed_width(legend, wide);
        add(b, "legend (selects the speaker)", legend, true);
    }
    b.plot = [[OptionEPlot alloc] init];
    b.plot.decay = s.decay;
    b.plot.compared = s.question != nullptr;
    b.plot.selected = s.selected == 4 ? 2 : 0;
    b.plot.cursor = s.show_cursor;
    b.plot.translatesAutoresizingMaskIntoConstraints = NO;
    b.plot.accessibilityElement = YES;
    b.plot.accessibilityRole = NSAccessibilityImageRole;
    b.plot.accessibilityLabel = s.decay ? @"Decay, both inputs" : @"Frequency response, input 1";
    [b.plot.heightAnchor constraintGreaterThanOrEqualToConstant:e::plot_least + e::axis_bottom]
        .active = YES;
    // Hugs least, so it takes whatever height the window leaves.
    [b.plot setContentHuggingPriority:1 forOrientation:NSLayoutConstraintOrientationVertical];
    fixed_width(b.plot, wide);
    add(b, "plot", b.plot);
    if (s.show_cursor) {
        NSButton* copy = push("Copy Data");
        NSTextField* readout = wrapped(s.cursor_line, tabular(body_font()), [NSColor labelColor],
                                       wide - copy.fittingSize.width - 10);
        NSStackView* cursor_row = row(@[ readout, copy ], 10);
        fixed_width(cursor_row, wide);
        add(b, "cursor readout", cursor_row, true);
    }
    if (!s.decay) {
        NSMutableArray<NSView*>* caption =
            [NSMutableArray arrayWithObjects:text(s.caption, small_font(), secondary_text()),
                                             spacer(), check("Filter only", false), nil];
        if (s.show_cursor) {
            [caption addObject:check("Show Cursor", true)];
            [caption addObject:disclosure("Smoothing, difference", small_font())];
        } else {
            [caption addObject:disclosure("Plot options", small_font())];
        }
        NSStackView* caption_row = row(caption, 10);
        fixed_width(caption_row, wide);
        add(b, "caption", caption_row, true);
    }
    add(b, "finding", finding(s.finding, wide, squeeze >= 1));
    // 5. The selected speaker.
    if (s.strip)
        add(b, "selected speaker strip", strip(b, s.selected, wide));
    // 6. Playback, always at the bottom.
    add(b, "playback and disclosures", playback(b, s, wide));

    [b.root addSubview:b.column];
    [NSLayoutConstraint activateConstraints:@[
        [b.column.leadingAnchor constraintEqualToAnchor:b.root.leadingAnchor],
        [b.column.topAnchor constraintEqualToAnchor:b.root.topAnchor],
        [b.column.bottomAnchor constraintEqualToAnchor:b.root.bottomAnchor],
        [b.column.widthAnchor constraintEqualToConstant:column_width],
    ]];
    if (s.table) {
        NSView* right = speaker_table(b, s.width - column_width - 2 * 16);
        [b.root addSubview:right];
        NSBox* divider = [[NSBox alloc] init];
        divider.boxType = NSBoxSeparator;
        divider.translatesAutoresizingMaskIntoConstraints = NO;
        [b.root addSubview:divider];
        [NSLayoutConstraint activateConstraints:@[
            [divider.leadingAnchor constraintEqualToAnchor:b.column.trailingAnchor],
            [divider.topAnchor constraintEqualToAnchor:b.root.topAnchor],
            [divider.bottomAnchor constraintEqualToAnchor:b.root.bottomAnchor],
            [divider.widthAnchor constraintEqualToConstant:1],
            [right.leadingAnchor constraintEqualToAnchor:divider.trailingAnchor constant:16],
            [right.topAnchor constraintEqualToAnchor:b.root.topAnchor constant:e::margin_vertical],
            [right.bottomAnchor constraintLessThanOrEqualToAnchor:b.root.bottomAnchor],
        ]];
        b.rows.emplace_back("speaker table and editor", right);
        b.right = right;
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

void audit(NSView* view, std::vector<std::string>& unnamed, int& named) {
    for (NSView* child in view.subviews) {
        if ([child isKindOfClass:[NSControl class]] &&
            !([child isKindOfClass:[NSTextField class]] && !((NSTextField*)child).editable)) {
            NSString* spoken = child.accessibilityLabel;
            NSString* title = [child respondsToSelector:@selector(title)] ? [(id)child title] : nil;
            if (spoken.length == 0 && title.length == 0 && child.accessibilityElement)
                unnamed.push_back(std::string([NSStringFromClass([child class]) UTF8String]) +
                                  " (" + std::string([child.accessibilityRole UTF8String] ?: "?") +
                                  ")");
            else
                ++named;
        }
        audit(child, unnamed, named);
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

int main(int argc, const char* argv[]) {
    @autoreleasepool {
        [NSApplication sharedApplication];
        [NSApp setActivationPolicy:NSApplicationActivationPolicyRegular];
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
                     "and %.0f above and below, gaps %.0f; the plot's curves at least %.0f pt.\n\n",
                    [[NSProcessInfo processInfo] operatingSystemVersionString],
                    [NSFont systemFontSize], [NSFont smallSystemFontSize], e::margin,
                    e::margin_vertical, e::gap, e::plot_least];
        [report appendString:@"| Mock-up | Size | Needs (plot at least) | Plot's curves at the "
                             @"size | Made shorter | Rows too wide |\n| --- | --- | --- | --- | "
                             @"--- | --- |\n"];
        NSMutableString* detail = [NSMutableString string];
        int failures = 0;
        for (const e::Scenario& s : e::scenarios) {
            // The window as designed; then, while it needs more than its
            // height, with the finding compact, then the exceptions collapsed.
            // The window as designed, laid out at its size in a real window;
            // then, while it needs more than that, with the finding compact,
            // then the exceptions collapsed. What it needs is measured from
            // the layout itself: the window's height less what the plot has
            // beyond its least (fitting sizes measured less than AppKit
            // lays out, the first time).
            int squeeze = 0;
            Built b;
            NSWindow* window = nil;
            CGFloat needs = 0;
            for (;;) {
                b = build(s, squeeze);
                window = [[NSWindow alloc] initWithContentRect:NSMakeRect(0, 0, s.width, s.height)
                                                     styleMask:NSWindowStyleMaskTitled
                                                       backing:NSBackingStoreBuffered
                                                         defer:NO];
                window.releasedWhenClosed = NO;
                window.contentView = b.root;
                [window setContentSize:NSMakeSize(s.width, s.height)];
                // An active window, so that controls draw as a user sees them.
                [window makeKeyAndOrderFront:nil];
                [NSApp activate];
                [window layoutIfNeeded];
                [b.root layoutSubtreeIfNeeded];
                needs = NSHeight(b.root.frame) -
                        (NSHeight(b.plot.frame) - (e::plot_least + e::axis_bottom));
                if (needs <= s.height + 0.5 || squeeze == 2)
                    break;
                [window close];
                ++squeeze;
            }
            const NSSize least = NSMakeSize(s.width, needs);
            const CGFloat curves = NSHeight(b.plot.frame) - e::axis_bottom;
            std::string too_wide;
            [detail appendFormat:@"\n## %s (%d × %d): %s\n\n| Section | Height |\n| --- | --- |\n",
                                 s.id, s.width, s.height, s.what];
            for (const auto& [name, view] : b.sections)
                [detail appendFormat:@"| %s | %.0f |\n", name.c_str(), NSHeight(view.frame)];
            [detail
                appendString:@"\n| Row | Natural width | Width it has |\n| --- | --- | --- |\n"];
            for (const auto& [name, view] : b.rows) {
                // The row's natural width: its fitting size without the
                // window's width constraint.
                NSMutableArray<NSLayoutConstraint*>* widths = [NSMutableArray array];
                for (NSLayoutConstraint* c in view.constraints)
                    if (c.firstAttribute == NSLayoutAttributeWidth && c.secondItem == nil &&
                        c.firstItem == view)
                        [widths addObject:c];
                [NSLayoutConstraint deactivateConstraints:widths];
                const CGFloat natural = view.fittingSize.width;
                [NSLayoutConstraint activateConstraints:widths];
                const CGFloat has = NSWidth(view.frame);
                [detail appendFormat:@"| %s | %.0f | %.0f |\n", name.c_str(), natural, has];
                if (natural > has + 0.5)
                    too_wide += (too_wide.empty() ? "" : ", ") + name + " (" +
                                std::to_string(static_cast<int>(std::lround(natural))) + ")";
            }
            const char* shorter[] = {"no", "finding compact",
                                     "finding compact, exceptions collapsed"};
            [report appendFormat:@"| %s | %d × %d | %.0f | %.0f%@ | %s | %s |\n", s.id, s.width,
                                 s.height, least.height, curves,
                                 least.height > s.height ? @" (does not fit)" : @"",
                                 shorter[squeeze], too_wide.empty() ? "none" : too_wide.c_str()];
            if (least.height > s.height || !too_wide.empty())
                ++failures;
            std::vector<std::string> unnamed;
            int named = 0;
            audit(b.root, unnamed, named);
            [detail appendFormat:@"\nAccessibility: %d controls named", named];
            if (unnamed.empty())
                [detail appendString:@", none without a name.\n"];
            for (const std::string& u : unnamed)
                [detail appendFormat:@"; no name: %s", u.c_str()];
            if (!unnamed.empty())
                [detail appendString:@"\n"];
            for (NSString* look in @[ NSAppearanceNameAqua, NSAppearanceNameDarkAqua ]) {
                window.appearance = [NSAppearance appearanceNamed:look];
                [b.root layoutSubtreeIfNeeded];
                NSString* file = [folder
                    stringByAppendingPathComponent:
                        [NSString stringWithFormat:@"%s-%@.png", s.id,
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
        // Contrast of what the window draws, in Light and Dark. AppKit gives
        // the Increase Contrast appearances only when the setting is on, not
        // by name, so they are not measured here.
        [report appendString:@"\n## Contrast (WCAG: text 4.5:1, small text and curves 3:1 at "
                             @"least)\n\nIncrease Contrast is not measured: AppKit gives its "
                             @"appearances only while the setting is on.\n\n| Colour | On | "
                             @"Light | Dark |\n| --- | --- | --- | --- |\n"];
        NSArray<NSAppearanceName>* looks = @[ NSAppearanceNameAqua, NSAppearanceNameDarkAqua ];
        struct Pairing {
            const char* name;
            NSColor* fore;
            const char* on;
            NSColor* back;
        };
        NSColor* window = [NSColor windowBackgroundColor];
        NSColor* plot = [NSColor textBackgroundColor];
        NSColor* accent = [NSColor controlAccentColor];
        NSColor* white = [NSColor alternateSelectedControlTextColor];
        const Pairing pairs[] = {
            {"Label text", [NSColor labelColor], "window", window},
            {"Secondary text (label at 70%)", secondary_text(), "window", window},
            {"secondaryLabelColor", [NSColor secondaryLabelColor], "window", window},
            {"Playing side's name", white, "accent", accent},
            {"Playing side's detail at 80%", with_alpha(white, 0.8), "accent", accent},
            {"Curve 1 (accent)", accent, "plot", plot},
            {"Curve 2 (systemOrange)", [NSColor systemOrangeColor], "plot", plot},
            {"Curve 2, 35% darker in Light", darker_in_light([NSColor systemOrangeColor], 0.35),
             "plot", plot},
            {"Curve 3 (systemGreen)", [NSColor systemGreenColor], "plot", plot},
            {"Curve 3, 35% darker in Light", darker_in_light([NSColor systemGreenColor], 0.35),
             "plot", plot},
            {"Curve 4 (systemPurple)", [NSColor systemPurpleColor], "plot", plot},
            {"Curve 5 (systemPink)", [NSColor systemPinkColor], "plot", plot},
            {"Curve 6 (systemTeal)", [NSColor systemTealColor], "plot", plot},
            {"Unselected curve (orange at 40%)", with_alpha([NSColor systemOrangeColor], 0.4),
             "plot", plot},
            {"Unselected curve (darker orange at 70%)",
             with_alpha(darker_in_light([NSColor systemOrangeColor], 0.35), 0.7), "plot", plot},
            {"Grid (separatorColor)", [NSColor separatorColor], "plot", plot},
        };
        for (const Pairing& p : pairs) {
            [report appendFormat:@"| %s | %s |", p.name, p.on];
            for (NSAppearanceName look in looks) {
                NSAppearance* appearance = [NSAppearance appearanceNamed:look];
                const Rgb back = resolve(p.back, appearance, {1, 1, 1});
                const Rgb fore = resolve(p.fore, appearance, back);
                [report appendFormat:@" %.1f:1 |", contrast(fore, back)];
            }
            [report appendString:@"\n"];
        }
        [report appendString:detail];
        NSString* path = [folder stringByAppendingPathComponent:@"sizes.md"];
        [report writeToFile:path atomically:YES encoding:NSUTF8StringEncoding error:nil];
        std::fputs(report.UTF8String, stdout);
        std::printf("\n%d of %zu mock-ups need more room than their target; pictures and "
                    "sizes.md in %s\n",
                    failures, e::scenarios.size(), folder.UTF8String);
    }
    return 0;
}
