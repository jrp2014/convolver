// SPDX-License-Identifier: GPL-2.0-or-later
#import "response_workspace.h"
#include "response.hpp"
#import "view_layout.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <string>
#include <vector>

using namespace convolver::view;
using convolver::ResponseAnalysis;

namespace {
constexpr double no_value = std::numeric_limits<double>::quiet_NaN();

// The plot's figures: tick labels, end labels and landmarks, in the
// caption font with digits of one width.
NSFont* plot_font() {
    return [NSFont monospacedDigitSystemFontOfSize:[NSFont labelFontSize]
                                            weight:NSFontWeightRegular];
}

// `colour`, 35% darker in Light so it keeps 3:1 against the plot's
// background (the plan's Visual style); as it is in Dark.
NSColor* darker_in_light(NSColor* colour) {
    return [NSColor colorWithName:nil
                  dynamicProvider:^NSColor*(NSAppearance* appearance) {
                    NSAppearanceName best = [appearance bestMatchFromAppearancesWithNames:@[
                        NSAppearanceNameAqua, NSAppearanceNameDarkAqua
                    ]];
                    __block NSColor* resolved = colour;
                    [appearance performAsCurrentDrawingAppearance:^{
                      NSColor* rgb = [colour colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
                      if (rgb && ![best isEqualToString:NSAppearanceNameDarkAqua])
                          resolved = [rgb blendedColorWithFraction:0.35
                                                           ofColor:[NSColor blackColor]];
                      else if (rgb)
                          resolved = rgb;
                    }];
                    return resolved;
                  }];
}

// The system colours in CurveColour's order; the Decay view's bands are
// shades of one blue, lightest for the highest band.
NSColor* curve_colour(CurveColour colour, std::size_t shade) {
    switch (colour) {
    case CurveColour::accent:
        return [NSColor controlAccentColor];
    case CurveColour::orange:
        return darker_in_light([NSColor systemOrangeColor]);
    case CurveColour::green:
        return darker_in_light([NSColor systemGreenColor]);
    case CurveColour::purple:
        return [NSColor systemPurpleColor];
    case CurveColour::pink:
        return [NSColor systemPinkColor];
    case CurveColour::teal:
        return darker_in_light([NSColor systemTealColor]);
    case CurveColour::brown:
        return [NSColor systemBrownColor];
    case CurveColour::grey:
        return [NSColor systemGrayColor];
    case CurveColour::text:
        return [NSColor labelColor];
    case CurveColour::band:
        break;
    }
    const CGFloat lighter = std::min<CGFloat>(0.1 * static_cast<CGFloat>(shade), 0.6);
    return [NSColor colorWithName:nil
                  dynamicProvider:^NSColor*(NSAppearance* appearance) {
                    __block NSColor* resolved = [NSColor systemBlueColor];
                    [appearance performAsCurrentDrawingAppearance:^{
                      NSColor* blue = [[NSColor systemBlueColor]
                          colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
                      NSColor* back = [[NSColor textBackgroundColor]
                          colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
                      if (blue && back)
                          resolved = [blue blendedColorWithFraction:lighter ofColor:back];
                    }];
                    return resolved;
                  }];
}

void set_dash(NSBezierPath* path, LineDash dash) {
    const auto pattern = dash_pattern(dash);
    if (pattern.empty())
        return;
    const std::vector<CGFloat> lengths(pattern.begin(), pattern.end());
    [path setLineDash:lengths.data() count:static_cast<NSInteger>(lengths.size()) phase:0];
}

void draw_line(NSPoint from, NSPoint to, CGFloat width, NSColor* colour,
               LineDash dash = LineDash::solid) {
    NSBezierPath* line = [NSBezierPath bezierPath];
    [line moveToPoint:from];
    [line lineToPoint:to];
    line.lineWidth = width;
    set_dash(line, dash);
    [colour setStroke];
    [line stroke];
}

// A small swatch of a curve's colour and line pattern, for its legend entry.
NSImage* swatch(CurveColour colour, std::size_t shade, LineDash dash) {
    return [NSImage
         imageWithSize:NSMakeSize(22, 10)
               flipped:NO
        drawingHandler:^BOOL(NSRect rect) {
          draw_line(NSMakePoint(1, NSMidY(rect)), NSMakePoint(NSMaxX(rect) - 1, NSMidY(rect)), 2,
                    curve_colour(colour, shade), dash);
          return YES;
        }];
}

// A label in the plot's font with a halo of the plot's background, so it
// reads over the grid and the curves.
void draw_label(NSString* text, NSPoint at, NSColor* colour, BOOL halo) {
    NSDictionary* style =
        @{NSFontAttributeName : plot_font(), NSForegroundColorAttributeName : colour};
    const NSSize size = [text sizeWithAttributes:style];
    if (halo) {
        [with_alpha([NSColor textBackgroundColor], 0.85) setFill];
        NSRectFillUsingOperation(NSMakeRect(at.x - 2, at.y, size.width + 4, size.height),
                                 NSCompositingOperationSourceOver);
    }
    [text drawAtPoint:at withAttributes:style];
}

CGFloat text_width(const std::string& text) {
    return ceil([ns(text) sizeWithAttributes:@{NSFontAttributeName : plot_font()}].width);
}

// The radio buttons' and menus' words.
NSString* legend_title(const LegendEntry& e) {
    return ns(e.note.empty() ? e.label : e.label + " (" + e.note + ")");
}
} // namespace

// --- The plot ---------------------------------------------------------------

@implementation CONVOLVER_RESPONSE_PLOT {
    ResponseContent content_;
    BOOL focused_;
}

- (instancetype)initWithFrame:(NSRect)frame {
    self = [super initWithFrame:frame];
    if (!self)
        return nil;
    _cursorX = no_value;
    self.accessibilityElement = YES;
    self.accessibilityRole = NSAccessibilityImageRole;
    self.toolTip = @(plot_help);
    self.accessibilityHelp = @(plot_help);
    return self;
}

- (BOOL)isFlipped {
    return YES;
}

- (BOOL)acceptsFirstResponder {
    return !content_.panels.empty();
}

- (BOOL)becomeFirstResponder {
    focused_ = YES;
    [self cursorUpdated];
    return YES;
}

- (BOOL)resignFirstResponder {
    focused_ = NO;
    [self cursorUpdated];
    return YES;
}

- (void)drawFocusRingMask {
    NSRectFill(self.bounds);
}

- (NSRect)focusRingMaskBounds {
    return self.bounds;
}

- (void)setShowsCursor:(BOOL)shows {
    _showsCursor = shows;
    [self cursorUpdated];
}

- (void)setCursorX:(double)x {
    _cursorX = x;
    [self cursorUpdated];
}

- (BOOL)cursorShown {
    return (_showsCursor || focused_) && !content_.panels.empty();
}

// The cursor's position, on a point of the selected speaker's curve.
- (double)cursorPosition {
    if (content_.panels.empty())
        return no_value;
    const auto& x = content_.panels.front().x;
    const double at = std::isfinite(_cursorX) ? _cursorX : x.value_at(0.5);
    return cursor_step(content_, at, 0);
}

- (void)cursorUpdated {
    self.needsDisplay = YES;
    self.accessibilityValue =
        [self cursorShown]
            ? ns(cursor_text(content_, [self cursorPosition]) + "\n" + content_.summary)
            : ns(content_.summary);
    if (_cursorChanged)
        _cursorChanged();
}

- (void)showContent:(const ResponseContent&)content {
    const bool same_axes = !content_.panels.empty() && !content.panels.empty() &&
                           content_.view == content.view &&
                           content_.panels.front().x == content.panels.front().x;
    content_ = content;
    if (!same_axes)
        _cursorX = no_value; // A new axis: the cursor starts in the middle.
    self.accessibilityLabel =
        ns(content.message.empty() ? content.accessible_name : content.message);
    self.accessibilityChartDescriptor = [self chartDescriptor];
    if (content.panels.empty() && self.window.firstResponder == self)
        [self.window makeFirstResponder:nil];
    [self cursorUpdated];
}

// The audio graph: the first panel's curves (the second, Phase's group
// delay, is in the summary), each a continuous series.
- (nullable AXChartDescriptor*)chartDescriptor {
    if (content_.panels.empty())
        return nil;
    const auto& panel = content_.panels.front();
    const bool logarithmic = panel.x.logarithmic;
    NSMutableArray<NSNumber*>* x_lines = [NSMutableArray array];
    for (const auto& t : panel.x.ticks)
        [x_lines addObject:@(t.value)];
    NSMutableArray<NSNumber*>* y_lines = [NSMutableArray array];
    for (const auto& t : panel.y.ticks)
        [y_lines addObject:@(t.value)];
    AXNumericDataAxisDescriptor* x_axis = [[AXNumericDataAxisDescriptor alloc]
                   initWithTitle:ns(panel.x.title)
                      lowerBound:panel.x.from
                      upperBound:panel.x.to
               gridlinePositions:x_lines
        valueDescriptionProvider:^NSString*(double value) {
          return ns(logarithmic ? convolver::hertz_text(value) : convolver::seconds_text(value));
        }];
    x_axis.scaleType = logarithmic ? AXScaleTypeLog10 : AXScaleTypeLinear;
    const std::string unit = panel.y.title;
    AXNumericDataAxisDescriptor* y_axis =
        [[AXNumericDataAxisDescriptor alloc] initWithTitle:ns(panel.y.title)
                                                lowerBound:panel.y.from
                                                upperBound:panel.y.to
                                         gridlinePositions:y_lines
                                  valueDescriptionProvider:^NSString*(double value) {
                                    if (unit.starts_with("Phase"))
                                        return [NSString stringWithFormat:@"%.0f degrees", value];
                                    if (unit.starts_with("Amplitude"))
                                        return [NSString stringWithFormat:@"%.3f", value];
                                    return ns(convolver::level_text(value));
                                  }];
    NSMutableArray<AXDataSeriesDescriptor*>* series = [NSMutableArray array];
    for (const auto& k : panel.curves) {
        if (!k.named)
            continue; // Paths: their pair is the one heard.
        NSMutableArray<AXDataPoint*>* points = [NSMutableArray array];
        for (std::size_t i = 0; i < k.x.size(); ++i)
            if (std::isfinite(k.y[i]))
                [points addObject:[[AXDataPoint alloc]
                                      initWithX:[AXDataPointValue valueWithNumber:k.x[i]]
                                              y:[AXDataPointValue valueWithNumber:k.y[i]]]];
        if (points.count)
            [series addObject:[[AXDataSeriesDescriptor alloc] initWithName:ns(k.label)
                                                              isContinuous:YES
                                                                dataPoints:points]];
    }
    return [[AXChartDescriptor alloc] initWithTitle:ns(content_.accessible_name)
                                            summary:ns(content_.summary)
                                    xAxisDescriptor:x_axis
                                    yAxisDescriptor:y_axis
                                             series:series];
}

// Where each panel's curves go: the room the axes' labels and the curves'
// end labels leave, split by each panel's share.
- (std::vector<NSRect>)panelRects {
    std::vector<NSRect> rects;
    if (content_.panels.empty())
        return rects;
    const CGFloat line = ceil(plot_font().ascender - plot_font().descender + plot_font().leading);
    CGFloat left = 0, right = 0;
    for (const auto& p : content_.panels) {
        for (const auto& t : p.y.ticks)
            left = std::max(left, text_width(t.label));
        for (const auto& k : p.curves)
            if (k.named)
                right = std::max(right, text_width(k.label));
    }
    left += 12;
    right = ceil(end_label_room(right, NSWidth(self.bounds))) + 12 + end_label_sample;
    const CGFloat gap = 10, top = 4, bottom = line + 6;
    const NSRect inside = NSMakeRect(left, top, NSWidth(self.bounds) - left - right,
                                     NSHeight(self.bounds) - top - bottom);
    double shares = 0;
    for (const auto& p : content_.panels)
        shares += p.share;
    const CGFloat gaps = gap * static_cast<CGFloat>(content_.panels.size() - 1);
    CGFloat y = NSMinY(inside);
    for (const auto& p : content_.panels) {
        const double weight =
            shares > 0 ? p.share / shares : 1.0 / static_cast<double>(content_.panels.size());
        const CGFloat h = (NSHeight(inside) - gaps) * static_cast<CGFloat>(weight);
        // Each panel's title on the line above its curves.
        rects.push_back(NSMakeRect(NSMinX(inside), y + line, NSWidth(inside), h - line));
        y += h + gap;
    }
    return rects;
}

// Where the labels under the last panel, at `r`, start. The room beside the
// curves' end labels is free there, so the last can stay under its line.
- (std::vector<std::optional<double>>)axisPlaces:(NSRect)r {
    const auto& x = content_.panels.back().x;
    std::vector<double> centres, widths;
    for (const auto& t : x.ticks) {
        centres.push_back(NSMinX(r) + x.fraction(t.value) * NSWidth(r));
        widths.push_back(text_width(t.label));
    }
    return axis_label_places(centres, widths, 4, NSMinX(r) - 4, NSMaxX(self.bounds) - 4);
}

- (NSArray<NSString*>*)axisLabels {
    NSMutableArray<NSString*>* shown = [NSMutableArray array];
    if (content_.panels.empty())
        return shown;
    const auto& ticks = content_.panels.back().x.ticks;
    const auto places = [self axisPlaces:[self panelRects].back()];
    for (std::size_t i = 0; i < ticks.size(); ++i)
        if (places[i] && !ticks[i].label.empty())
            [shown addObject:ns(ticks[i].label)];
    return shown;
}

// The width of the names beside the panel at `r`, 6 points short of the edge.
- (CGFloat)nameRoom:(NSRect)r {
    return NSWidth(self.bounds) - NSMaxX(r) - 12 - end_label_sample;
}

- (NSArray<NSString*>*)cutNames {
    NSMutableArray<NSString*>* names = [NSMutableArray array];
    const auto rects = [self panelRects];
    for (std::size_t n = 0; n < rects.size(); ++n)
        for (const auto& k : content_.panels[n].curves)
            if (k.named && text_width(k.label) > [self nameRoom:rects[n]])
                [names addObject:ns(k.label)];
    return names;
}

- (void)drawRect:(NSRect)dirty {
    static_cast<void>(dirty);
    [[NSColor textBackgroundColor] setFill];
    NSRectFill(self.bounds);
    [[NSColor separatorColor] setStroke];
    NSFrameRectWithWidth(self.bounds, 1);
    if (!content_.message.empty() || content_.panels.empty()) {
        NSMutableParagraphStyle* centred = [[NSMutableParagraphStyle alloc] init];
        centred.alignment = NSTextAlignmentCenter;
        NSDictionary* style = @{
            NSFontAttributeName : small_font(),
            NSForegroundColorAttributeName : secondary_text(),
            NSParagraphStyleAttributeName : centred
        };
        NSString* text = ns(content_.message);
        const NSRect room = NSInsetRect(self.bounds, 24, 0);
        const NSRect used = [text boundingRectWithSize:room.size
                                               options:NSStringDrawingUsesLineFragmentOrigin
                                            attributes:style];
        [text drawWithRect:NSMakeRect(NSMinX(room), NSMidY(room) - NSHeight(used) / 2,
                                      NSWidth(room), NSHeight(used))
                   options:NSStringDrawingUsesLineFragmentOrigin
                attributes:style];
        return;
    }
    NSMutableParagraphStyle* cut = [[NSMutableParagraphStyle alloc] init];
    cut.lineBreakMode = NSLineBreakByTruncatingTail;
    NSDictionary* name_style = @{
        NSFontAttributeName : plot_font(),
        NSForegroundColorAttributeName : [NSColor labelColor],
        NSParagraphStyleAttributeName : cut
    };
    const auto rects = [self panelRects];
    const CGFloat hairline = 1 / std::max<CGFloat>(self.window.backingScaleFactor, 1);
    const CGFloat line = ceil(plot_font().ascender - plot_font().descender + plot_font().leading);
    for (std::size_t n = 0; n < content_.panels.size(); ++n) {
        const auto& p = content_.panels[n];
        const NSRect r = rects[n];
        const auto px = [&](double x) { return NSMinX(r) + p.x.fraction(x) * NSWidth(r); };
        const auto py = [&](double y) { return NSMaxY(r) - p.y.fraction(y) * NSHeight(r); };
        draw_label(ns(p.y.title), NSMakePoint(NSMinX(r), NSMinY(r) - line - 1), secondary_text(),
                   NO);
        // The grid: hairlines, heavier at 0 dB.
        const auto levels = level_labels(p.y, NSHeight(r), line);
        for (std::size_t i = 0; i < p.y.ticks.size(); ++i) {
            const auto& t = p.y.ticks[i];
            const CGFloat y = py(t.value);
            draw_line(NSMakePoint(NSMinX(r), y), NSMakePoint(NSMaxX(r), y), t.heavy ? 1 : hairline,
                      t.heavy ? [NSColor tertiaryLabelColor] : [NSColor separatorColor]);
            if (levels[i]) {
                const CGFloat w = text_width(t.label);
                draw_label(ns(t.label), NSMakePoint(NSMinX(r) - 6 - w, y - line / 2),
                           secondary_text(), NO);
            }
        }
        for (const auto& t : p.x.ticks) {
            const CGFloat x = px(t.value);
            draw_line(NSMakePoint(x, NSMinY(r)), NSMakePoint(x, NSMaxY(r)), hairline,
                      [NSColor separatorColor]);
        }
        if (n + 1 == content_.panels.size()) {
            const auto places = [self axisPlaces:r];
            for (std::size_t i = 0; i < places.size(); ++i)
                if (places[i])
                    draw_label(ns(p.x.ticks[i].label), NSMakePoint(*places[i], NSMaxY(r) + 3),
                               secondary_text(), NO);
        }
        [[NSColor separatorColor] setStroke];
        NSFrameRectWithWidth(r, hairline);
        // The curves, clipped to the panel; a NaN breaks the line.
        [NSGraphicsContext saveGraphicsState];
        NSRectClip(r);
        std::vector<double> ends;
        std::vector<const PlotCurve*> labelled;
        for (const auto& k : p.curves) {
            NSBezierPath* path = [NSBezierPath bezierPath];
            bool drawing = false;
            std::optional<double> end;
            for (std::size_t i = 0; i < k.x.size(); ++i) {
                if (!std::isfinite(k.y[i])) {
                    drawing = false;
                    continue;
                }
                const NSPoint at = NSMakePoint(
                    px(k.x[i]), std::clamp<CGFloat>(py(k.y[i]), NSMinY(r) - 2, NSMaxY(r) + 2));
                if (drawing)
                    [path lineToPoint:at];
                else
                    [path moveToPoint:at];
                drawing = true;
                end = at.y;
            }
            path.lineWidth = k.width;
            path.lineJoinStyle = NSLineJoinStyleRound;
            set_dash(path, k.dash);
            NSColor* colour = curve_colour(k.colour, k.shade);
            [(k.faint ? with_alpha(colour, 0.4) : colour) setStroke];
            [path stroke];
            if (end && !k.label.empty() && k.named) {
                ends.push_back(*end - line / 2);
                labelled.push_back(&k);
            }
        }
        [NSGraphicsContext restoreGraphicsState];
        // Each curve's label at its end, kept apart and above the axis's.
        const auto at = spread_labels(ends, line, NSMinY(r) - line / 2, NSMaxY(r) - line);
        // PLUG-123: in the text colour, after a sample of the curve's line.
        for (std::size_t i = 0; i < labelled.size(); ++i) {
            const auto& k = *labelled[i];
            draw_line(NSMakePoint(NSMaxX(r) + 6, at[i] + line / 2),
                      NSMakePoint(NSMaxX(r) + 18, at[i] + line / 2), 2,
                      curve_colour(k.colour, k.shade), k.dash);
            // PLUG-132: whole, or ending in an ellipsis before the plot's edge.
            [ns(k.label) drawInRect:NSMakeRect(NSMaxX(r) + 6 + end_label_sample, at[i],
                                               [self nameRoom:r], line)
                     withAttributes:name_style];
        }
        // The landmarks: a dashed line with its words at the top for a
        // crossover; a ring at the point with its words beside it.
        CGFloat mark_row = NSMinY(r) + 2;
        std::vector<PlotBox> taken; // The words and rings drawn.
        const auto put = [&](NSString* said, CGFloat left, CGFloat top, CGFloat width) {
            draw_label(said, NSMakePoint(left, top), [NSColor labelColor], YES);
            taken.push_back({left, top, width, line});
        };
        const auto put_ring = [&](CGFloat x, CGFloat y) {
            NSBezierPath* ring =
                [NSBezierPath bezierPathWithOvalInRect:NSMakeRect(x - 3, y - 3, 6, 6)];
            ring.lineWidth = 1.5;
            [[NSColor labelColor] setStroke];
            [ring stroke];
            taken.push_back({x - 4, y - 4, 8, 8});
        };
        const auto level_at = [&](double y) {
            return std::clamp<CGFloat>(py(y), NSMinY(r), NSMaxY(r));
        };
        for (const auto& m : p.marks) {
            const CGFloat x = px(m.x);
            NSString* said = ns(m.text);
            const CGFloat w = text_width(m.text);
            if (!m.y) {
                NSBezierPath* d = [NSBezierPath bezierPath];
                [d moveToPoint:NSMakePoint(x, NSMinY(r))];
                [d lineToPoint:NSMakePoint(x, NSMaxY(r))];
                const CGFloat dash[] = {3, 3};
                [d setLineDash:dash count:2 phase:0];
                d.lineWidth = 1;
                [[NSColor secondaryLabelColor] setStroke];
                [d stroke];
                const CGFloat left = x + 4 + w > NSMaxX(r) ? x - 4 - w : x + 4;
                put(said, left, mark_row, w);
                mark_row += line;
                continue;
            }
            const CGFloat y = level_at(*m.y);
            put_ring(x, y);
            const CGFloat left = x + 6 + w > NSMaxX(r) ? x - 6 - w : x + 6;
            const CGFloat top = std::clamp<CGFloat>(y - line - 2, NSMinY(r), NSMaxY(r) - line);
            put(said, left, top, w);
        }
        // EDGE-2: and those a wide plot has room for.
        if (NSWidth(r) < wide_marks_width)
            continue;
        std::vector<double> widths;
        for (const auto& m : p.wide_marks)
            widths.push_back(text_width(m.text));
        const auto places = wide_mark_places(p, {NSMinX(r), NSMinY(r), NSWidth(r), NSHeight(r)},
                                             taken, widths, line, 6);
        for (std::size_t i = 0; i < places.size(); ++i) {
            if (!places[i])
                continue;
            const auto& m = p.wide_marks[i];
            if (m.y)
                put_ring(px(m.x), level_at(*m.y));
            draw_label(ns(m.text), NSMakePoint(places[i]->left, places[i]->top),
                       [NSColor labelColor], YES);
        }
    }
    if ([self cursorShown]) {
        const double x = [self cursorPosition];
        for (std::size_t n = 0; n < content_.panels.size(); ++n) {
            const auto& p = content_.panels[n];
            const NSRect r = rects[n];
            const CGFloat cx = NSMinX(r) + p.x.fraction(x) * NSWidth(r);
            draw_line(NSMakePoint(cx, NSMinY(r)), NSMakePoint(cx, NSMaxY(r)), 1,
                      [NSColor labelColor]);
        }
    }
}

// The panel and its position under `point`, in its own units.
- (std::optional<std::pair<std::size_t, NSPoint>>)panelAt:(NSPoint)point {
    const auto rects = [self panelRects];
    for (std::size_t n = 0; n < rects.size(); ++n) {
        if (NSWidth(rects[n]) <= 0 || NSHeight(rects[n]) <= 0)
            continue;
        const NSRect r = NSInsetRect(rects[n], -4, -4);
        if (!NSPointInRect(point, r))
            continue;
        const auto& p = content_.panels[n];
        const double fx = std::clamp((point.x - NSMinX(rects[n])) / NSWidth(rects[n]), 0.0, 1.0);
        const double fy = std::clamp((NSMaxY(rects[n]) - point.y) / NSHeight(rects[n]), 0.0, 1.0);
        return std::pair{n, NSMakePoint(p.x.value_at(fx), fy)};
    }
    return std::nullopt;
}

// `point`, or the nearest place in a panel when it is outside them all.
- (NSPoint)nearestInPanels:(NSPoint)point {
    NSPoint nearest = point;
    CGFloat least = INFINITY;
    for (const NSRect& r : [self panelRects]) {
        const NSPoint inside = NSMakePoint(std::clamp(point.x, NSMinX(r), NSMaxX(r)),
                                           std::clamp(point.y, NSMinY(r), NSMaxY(r)));
        const CGFloat away = std::hypot(point.x - inside.x, point.y - inside.y);
        if (away < least) {
            least = away;
            nearest = inside;
        }
    }
    return nearest;
}

- (void)mouseDown:(NSEvent*)event {
    const NSPoint point = [self convertPoint:event.locationInWindow fromView:nil];
    const auto at = [self panelAt:point];
    if (!at)
        return;
    const auto& panel = content_.panels[at->first];
    const double tolerance = 6 / std::max<CGFloat>(NSHeight([self panelRects][at->first]), 1);
    if (const auto output = curve_at(panel, at->second.x, at->second.y, tolerance);
        output && _selected)
        _selected(*output);
    if ([self cursorShown])
        self.cursorX = at->second.x;
}

- (void)mouseDragged:(NSEvent*)event {
    if (![self cursorShown])
        return;
    // A drag that leaves the plot takes the cursor to its edge, as on Windows.
    const NSPoint point = [self convertPoint:event.locationInWindow fromView:nil];
    const auto at = [self panelAt:[self nearestInPanels:point]];
    if (at)
        self.cursorX = at->second.x;
}

- (void)keyDown:(NSEvent*)event {
    NSString* keys = event.charactersIgnoringModifiers;
    if (keys.length != 1 || content_.panels.empty()) {
        [super keyDown:event];
        return;
    }
    const bool shift = (event.modifierFlags & NSEventModifierFlagShift) != 0;
    std::optional<CursorKey> key;
    switch ([keys characterAtIndex:0]) {
    case NSLeftArrowFunctionKey:
        key = CursorKey::left;
        break;
    case NSRightArrowFunctionKey:
        key = CursorKey::right;
        break;
    case NSHomeFunctionKey:
        key = CursorKey::home;
        break;
    case NSEndFunctionKey:
        key = CursorKey::end;
        break;
    default:
        break;
    }
    if (!key) {
        [super keyDown:event];
        return;
    }
    self.cursorX = cursor_key(content_, [self cursorPosition], *key, shift);
    // VoiceOver says where the cursor is now, as it changes.
    say(self, ns(cursor_text(content_, [self cursorPosition])), NSAccessibilityPriorityMedium);
}

- (void)viewDidChangeEffectiveAppearance {
    [super viewDidChangeEffectiveAppearance];
    self.needsDisplay = YES;
}
@end

// --- The workspace ------------------------------------------------------------

@implementation CONVOLVER_RESPONSE_WORKSPACE {
    Widths widths_; // EDGE-2: what follows the workspace's width.
    NSLayoutConstraint* plotHeight_;
    NSLayoutConstraint* beforePlot_;
    NSLayoutConstraint* routingHeight_;
    // PLUG-111, PLUG-119: Plot options' submenus.
    NSMenu* shows_;
    NSMenu* smoothings_;
    NSStackView* stack_;
    ResponsePreferences preferences_;
    std::size_t input_;
    ResponseAnalysis::Answer answer_; // Holds the response the source points into.
    ResponseSource source_;
    ResponseContent content_;
    bool shown_;
    // PLUG-119: the first row, and the one its end moves to where the first
    // has no room for all of it.
    NSStackView* top_;
    NSStackView* topEnd_;
    NSStackView* viewRow_;
    NSStackView* inputRow_;
    NSStackView* cursorRow_;
    // Which rows hold the end of the first and Copy Data's answer now: a row
    // takes a hidden view out of itself, so the view cannot say.
    NSStackView* endHome_;
    NSStackView* answerHome_;
    NSStackView* legend_;
    NSScrollView* routingScroll_;
    NSLayoutConstraint* captionRoom_;      // The caption's least height.
    ResponsePreferences shownPreferences_; // Those the controls show.
    NSStackView* moreRow_;
    NSTextField* moreCaption_;
    NSStackView* decayRow_;
    NSStackView* disclosures_; // Both, side by side.
    NSUInteger copies_;
}

- (instancetype)initWithWidth:(CGFloat)wide {
    self = [super initWithFrame:NSMakeRect(0, 0, wide, 400)];
    if (!self)
        return nil;
    widths_.start(wide);
    _pasteboard = [NSPasteboard generalPasteboard];
    self.translatesAutoresizingMaskIntoConstraints = NO;
    if (const auto file = response_preferences_path(); !file.empty())
        preferences_ = read_response_preferences(file);
    stack_ = stack(@[], NSUserInterfaceLayoutOrientationVertical, 6);
    [self addSubview:stack_];
    [NSLayoutConstraint activateConstraints:@[
        [stack_.topAnchor constraintEqualToAnchor:self.topAnchor],
        [stack_.bottomAnchor constraintEqualToAnchor:self.bottomAnchor],
        [stack_.leadingAnchor constraintEqualToAnchor:self.leadingAnchor],
    ]];
    widths_.view(stack_, wide);
    widths_.view(self, wide);

    // View and Input, then the view's own choice and Plot options at the end
    // of the line.
    _viewMenu = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
    for (const auto v : response_views) {
        [_viewMenu addItemWithTitle:@(response_view_name(v))];
        _viewMenu.lastItem.toolTip = @(response_view_help(v));
    }
    _viewMenu.target = self;
    _viewMenu.action = @selector(viewChosen:);
    _viewMenu.accessibilityLabel = @"View";
    _inputMenu = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
    _inputMenu.target = self;
    _inputMenu.action = @selector(inputChosen:);
    _inputMenu.accessibilityLabel = @"Input";
    _scaleControl =
        [NSSegmentedControl segmentedControlWithLabels:@[ @(words::start), @(words::whole) ]
                                          trackingMode:NSSegmentSwitchTrackingSelectOne
                                                target:self
                                                action:@selector(scaleChosen:)];
    _scaleControl.controlSize = NSControlSizeSmall;
    _scaleControl.font = small_font();
    _scaleControl.accessibilityLabel = @"Scale";
    [_scaleControl setToolTip:@"The waveform from 5 ms before the first arrival to 50 ms after it."
                   forSegment:0];
    [_scaleControl setToolTip:@"The whole response's envelope, in dB below its peak." forSegment:1];
    _bandsButton = [NSButton checkboxWithTitle:@(words::show_bands)
                                        target:self
                                        action:@selector(bandsToggled:)];
    _bandsButton.toolTip = @"Draws the selected speaker's decay in octave bands from 125 Hz to "
                           @"8 kHz, each labelled with its decay time.";
    [self makeOptions];
    top_ = stack(@[], NSUserInterfaceLayoutOrientationHorizontal, 6);
    topEnd_ = stack(@[], NSUserInterfaceLayoutOrientationHorizontal, 6);
    viewRow_ = stack(@[ [self caption:words::view], _viewMenu ],
                     NSUserInterfaceLayoutOrientationHorizontal, 6);
    [top_ addView:viewRow_ inGravity:NSStackViewGravityLeading];
    inputRow_ = stack(@[ [self caption:words::input], _inputMenu ],
                      NSUserInterfaceLayoutOrientationHorizontal, 6);
    [top_ addView:inputRow_ inGravity:NSStackViewGravityLeading];
    [top_ setCustomSpacing:14 afterView:viewRow_];
    for (NSView* view in [self endOfTop])
        [top_ addView:view inGravity:NSStackViewGravityTrailing];
    endHome_ = top_;
    widths_.view(top_, wide);
    [self add:top_ after:6];
    widths_.view(topEnd_, wide);
    topEnd_.hidden = YES;
    [self add:topEnd_ after:6];

    // The legend: one radio button for each output the input reaches,
    // after its curve's swatch.
    legend_ = stack(@[], NSUserInterfaceLayoutOrientationVertical, 2);
    widths_.view(legend_, wide);
    _legendButtons = @[];
    [self add:legend_ after:6];

    // PLUG-136: where to find a plot that stands under the workspace's edge.
    _plotBelowField = label(small_font(), secondary_text());
    widths_.view(_plotBelowField, wide);
    beforePlot_ = [_plotBelowField.heightAnchor constraintEqualToConstant:0];
    beforePlot_.active = YES;
    _plotBelowField.hidden = YES;
    [self add:_plotBelowField after:0];

    // The plot, or the Routing view's table in its place.
    _plot = [[CONVOLVER_RESPONSE_PLOT alloc] initWithFrame:NSMakeRect(0, 0, wide, plot_height)];
    _plot.translatesAutoresizingMaskIntoConstraints = NO;
    widths_.view(_plot, wide);
    plotHeight_ = [_plot.heightAnchor constraintEqualToConstant:plot_height];
    plotHeight_.active = YES;
    __weak CONVOLVER_RESPONSE_WORKSPACE* weakSelf = self;
    _plot.selected = ^(std::size_t output) {
      [weakSelf chooseOutput:output];
    };
    _plot.cursorChanged = ^{
      [weakSelf showCursor];
    };
    [self add:_plot after:4];
    routingScroll_ = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, wide, plot_height)];
    [self makeRoutingTable:0];
    routingScroll_.hasVerticalScroller = YES;
    routingScroll_.hasHorizontalScroller = YES;
    routingScroll_.autohidesScrollers = YES;
    routingScroll_.borderType = NSLineBorder;
    widths_.view(routingScroll_, wide);
    routingHeight_ = [routingScroll_.heightAnchor constraintEqualToConstant:plot_height];
    routingHeight_.active = YES;
    routingScroll_.hidden = YES;
    [self add:routingScroll_ after:4];

    // The cursor readout: empty, in the room kept for it, while the cursor
    // is hidden, so showing it moves nothing under it (PLUG-110).
    _cursorField = label([NSFont monospacedDigitSystemFontOfSize:[NSFont smallSystemFontSize]
                                                          weight:NSFontWeightRegular],
                         [NSColor labelColor]);
    _cursorField.accessibilityLabel = @"Cursor";
    stretches(_cursorField);
    _cursorField.stringValue = @"0"; // The room a line of text takes.
    [_cursorField.heightAnchor constraintEqualToConstant:ceil(_cursorField.fittingSize.height)]
        .active = YES;
    _cursorField.stringValue = @"";
    _cursorField.hidden = YES;
    cursorRow_ =
        stack(@[ _cursorField, _dataCopiedField ], NSUserInterfaceLayoutOrientationHorizontal, 6);
    cursorRow_.distribution = NSStackViewDistributionFill;
    answerHome_ = cursorRow_;
    widths_.view(cursorRow_, wide);
    cursorRow_.hidden = YES;
    [self add:cursorRow_ after:6];

    // PLUG-119: what is heard, while it differs from the plot.
    _captionField = wrapping(small_font(), secondary_text(), wide);
    _captionField.accessibilityLabel = @"About the plot";
    widths_.prose_text(_captionField);
    // The room the longest words it can have need (apply sets it), so that
    // moving Mix moves nothing.
    captionRoom_ = [_captionField.heightAnchor constraintGreaterThanOrEqualToConstant:0];
    captionRoom_.active = YES;
    [self add:_captionField after:10];

    // The finding about the selected speaker.
    _headlineField = wrapping([NSFont systemFontOfSize:[NSFont systemFontSize]
                                                weight:NSFontWeightSemibold],
                              [NSColor labelColor], wide);
    _headlineField.accessibilityLabel = @"Measured";
    widths_.prose_text(_headlineField);
    [self add:_headlineField after:3];
    _tryField = wrapping(body_font(), [NSColor labelColor], wide);
    _tryField.allowsEditingTextAttributes = YES; // Keeps "Try:" in its colour when selected.
    _tryField.accessibilityLabel = @"Try";
    widths_.prose_text(_tryField);
    [self add:_tryField after:4];
    _advisoryField = wrapping(body_font(), warning_colour(), wide);
    _advisoryField.accessibilityLabel = @"Advisory";
    widths_.prose_text(_advisoryField);
    [self add:_advisoryField after:4];
    _moreButton = disclosure(self, @selector(moreToggled:), words::more_about_filter);
    moreCaption_ = [self smallCaption:words::more_about_filter];
    moreRow_ = stack(@[ _moreButton, moreCaption_ ], NSUserInterfaceLayoutOrientationHorizontal, 2);
    _decayButton = disclosure(self, @selector(decayToggled:), words::decay_times_by_band);
    decayRow_ = stack(@[ _decayButton, [self smallCaption:words::decay_times_by_band] ],
                      NSUserInterfaceLayoutOrientationHorizontal, 2);
    disclosures_ = stack(@[ moreRow_, decayRow_ ], NSUserInterfaceLayoutOrientationHorizontal, 24);
    [self add:disclosures_ after:2];
    _moreField = wrapping(small_font(), [NSColor labelColor], wide);
    _moreField.accessibilityLabel = @(words::more_about_filter);
    widths_.prose_text(_moreField);
    [self add:_moreField after:4];
    _decayField = wrapping([NSFont monospacedDigitSystemFontOfSize:[NSFont smallSystemFontSize]
                                                            weight:NSFontWeightRegular],
                           [NSColor labelColor], wide);
    _decayField.accessibilityLabel = @(words::decay_times_by_band);
    widths_.text(_decayField);
    [self add:_decayField after:0];

    [self apply];
    return self;
}

// Plot options, its items and Copy Data's answer.
- (void)makeOptions {
    // PLUG-111 (jrp, 22 December 2026): Plot options is a pull-down menu at
    // every width and in every view, so it opens over the window and moves
    // nothing in it. Its items stay in every view, greyed where they do not
    // apply (plot_menu()); its first item is the button's title.
    _optionsMenu = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:YES];
    _optionsMenu.controlSize = NSControlSizeSmall;
    _optionsMenu.font = small_font();
    _optionsMenu.autoenablesItems = NO;
    _optionsMenu.accessibilityLabel = @(words::plot_options);
    // Its cell is what VoiceOver reads.
    _optionsMenu.cell.accessibilityLabel = @(words::plot_options);
    [_optionsMenu addItemWithTitle:@(words::plot_options)];
    // PLUG-119: what the plot draws, a submenu as Smoothing is.
    shows_ = [[NSMenu alloc] initWithTitle:@(words::plot_shows)];
    shows_.autoenablesItems = NO;
    for (const auto& [name, help] :
         {std::pair{effective_response,
                    @"What each speaker receives: the filter with its routing and the gain it "
                    @"plays at."},
          std::pair{filter_only, @"The filter as designed, with its routing gains and delays and "
                                 @"nothing after it, as convolver --inspect --response reports "
                                 @"it."}}) {
        NSMenuItem* item = [shows_ addItemWithTitle:@(name)
                                             action:@selector(plotShowsChosen:)
                                      keyEquivalent:@""];
        item.target = self;
        item.toolTip = help;
        item.tag = shows_.numberOfItems - 1;
    }
    _showsItem = [self optionItem:plot_shows_title(preferences_.filter_only).c_str()
                           action:NULL
                             help:@"What the curves show: with the gain the filter plays at, or "
                                  @"as designed."];
    _showsItem.submenu = shows_;
    smoothings_ = [[NSMenu alloc] initWithTitle:@(words::smoothing)];
    smoothings_.autoenablesItems = NO;
    for (std::size_t i = 0; i < smoothings.size(); ++i) {
        NSMenuItem* item = [smoothings_ addItemWithTitle:@(smoothing_name(smoothings[i]))
                                                  action:@selector(smoothingChosen:)
                                           keyEquivalent:@""];
        item.target = self;
        item.tag = static_cast<NSInteger>(i);
    }
    _smoothingItem = [self optionItem:smoothing_title(preferences_.smoothing).c_str()
                               action:NULL
                                 help:@"Averages the level over this width around each frequency "
                                      @"(Frequency)."];
    _smoothingItem.submenu = smoothings_;
    _cursorItem = [self optionItem:words::show_cursor
                            action:@selector(cursorToggled:)
                              help:@"Shows a cursor on the plot and every curve's value under it."];
    _differenceItem =
        [self optionItem:words::show_difference
                  action:@selector(differenceToggled:)
                    help:@"Draws how much louder one filter is than the other, under the plot "
                         @"(Frequency, with two filters compared)."];
    _pathsItem = [self optionItem:words::show_paths
                           action:@selector(pathsToggled:)
                             help:@"Draws each path that makes up a speaker's curve, thinly under "
                                  @"it (Frequency, with several paths to a speaker)."];
    [_optionsMenu.menu addItem:[NSMenuItem separatorItem]];
    _dataCopyItem =
        [self optionItem:words::copy_data
                  action:@selector(copyData:)
                    help:@"Copies the curves shown as tab-separated values with units."];
    // PLUG-118: Plot options keeps its title; Copy Data's answer shows in a
    // label near it for copied_ms (placeAnswer).
    _dataCopiedField = label(small_font(), secondary_text());
    _dataCopiedField.alignment = NSTextAlignmentRight;
    _dataCopiedField.selectable = NO;
    _dataCopiedField.accessibilityElement = NO;
    _dataCopiedField.stringValue = @"";
}

// What stands at the end of the first row: the view's own choice, then Plot
// options.
- (NSArray<NSView*>*)endOfTop {
    return @[ _scaleControl, _bandsButton, _optionsMenu ];
}

// PLUG-119: the first row holds everything where it fits, as in English at
// the smallest width; else its end takes a row of its own.
- (void)breakTop {
    CGFloat need = 0;
    for (NSView* view in @[ viewRow_, inputRow_, _scaleControl, _bandsButton, _optionsMenu ])
        if (!view.hidden)
            need += ceil(view.fittingSize.width) + 6;
    if (!inputRow_.hidden)
        need += 8; // Wider apart than the rest.
    const BOOL apart = need - 6 > widths_.now() && !_optionsMenu.hidden;
    NSStackView* home = apart ? topEnd_ : top_;
    topEnd_.hidden = !apart;
    if (endHome_ == home)
        return;
    // Leaving its row takes the keyboard focus from a control: put it back.
    NSWindow* window = self.window;
    NSResponder* focus = window.firstResponder;
    const BOOL focused = [focus isKindOfClass:[NSView class]] &&
                         [[self endOfTop] containsObject:static_cast<NSView*>(focus)];
    for (NSView* view in [self endOfTop]) {
        [endHome_ removeView:view];
        [home addView:view inGravity:NSStackViewGravityTrailing];
    }
    endHome_ = home;
    if (focused) {
        [self layoutSubtreeIfNeeded];
        [window makeFirstResponder:focus];
    }
}

// Copy Data's answer: at the end of the cursor readout's line, or above the
// Routing table, which has none, beside Plot options.
- (void)placeAnswer:(BOOL)routing {
    NSStackView* home = routing ? endHome_ : cursorRow_;
    if (answerHome_ == home)
        return;
    [answerHome_ removeView:_dataCopiedField];
    answerHome_ = home;
    if (routing) {
        const auto at =
            [[home viewsInGravity:NSStackViewGravityTrailing] indexOfObject:_optionsMenu];
        [home insertView:_dataCopiedField
                 atIndex:at == NSNotFound ? 0 : at
               inGravity:NSStackViewGravityTrailing];
    } else {
        [home addArrangedSubview:_dataCopiedField];
    }
}

// EDGE-2: the window's width changed: every row follows it, and the
// legend and the Routing table are laid out again for it.
- (void)setWidth:(CGFloat)wide {
    if (wide == widths_.now())
        return;
    widths_.set(wide);
    if (!shown_)
        return;
    [self breakTop];
    [self placeAnswer:!routingScroll_.hidden];
    [self breakLegend];
    if (!routingScroll_.hidden)
        [self showRouting];
}

// Puts the legend's entries in rows as wide as the workspace, moving the
// entries already made, so a selected or focused one stays as it is.
- (void)breakLegend {
    NSMutableArray<NSView*>* entries = [NSMutableArray array];
    for (NSStackView* row in legend_.arrangedSubviews)
        [entries addObjectsFromArray:row.arrangedSubviews];
    std::vector<std::size_t> now, wanted;
    for (NSStackView* row in legend_.arrangedSubviews)
        now.push_back(row.arrangedSubviews.count);
    CGFloat used = 0;
    for (NSView* entry in entries) {
        const CGFloat need = ceil(entry.fittingSize.width) + 14;
        if (wanted.empty() || used + need > widths_.now()) {
            wanted.push_back(0);
            used = 0;
        }
        ++wanted.back();
        used += need;
    }
    if (wanted == now)
        return;
    // Leaving its row takes the keyboard focus from a button: put it back.
    NSWindow* window = self.window;
    NSResponder* focus = window.firstResponder;
    const bool focused = [focus isKindOfClass:[NSButton class]] &&
                         [_legendButtons containsObject:static_cast<NSButton*>(focus)];
    for (NSStackView* row in [legend_.arrangedSubviews copy]) {
        [legend_ removeArrangedSubview:row];
        [row removeFromSuperview];
    }
    std::size_t next = 0;
    for (const std::size_t count : wanted) {
        NSStackView* row = stack(@[], NSUserInterfaceLayoutOrientationHorizontal, 14);
        for (std::size_t i = 0; i < count; ++i)
            [row addArrangedSubview:entries[next++]];
        [legend_ addArrangedSubview:row];
    }
    if (focused) {
        [legend_ layoutSubtreeIfNeeded]; // Placed first: the focus scrolls into view.
        [window makeFirstResponder:focus];
    }
}

- (CGFloat)plotHeight {
    return plotHeight_.constant;
}

- (void)setPlotHeight:(CGFloat)height {
    plotHeight_.constant = routingHeight_.constant = height;
}

- (CGFloat)beforePlot {
    return _plotBelowField.hidden ? 0 : beforePlot_.constant;
}

- (void)setBeforePlot:(CGFloat)height {
    // Words with no room for a line of them would be cut like the plot.
    const CGFloat line = ceil([_plotBelowField.cell cellSize].height);
    _plotBelowField.stringValue = height >= line ? @(words::plot_below) : @"";
    beforePlot_.constant = height;
    _plotBelowField.hidden = height <= 0;
}

- (CGFloat)captionHeight {
    return _captionField.hidden ? 0 : captionRoom_.constant;
}

- (BOOL)isFlipped {
    return YES;
}

- (void)add:(NSView*)view after:(CGFloat)space {
    [stack_ addArrangedSubview:view];
    [stack_ setCustomSpacing:space afterView:view];
}

- (NSTextField*)caption:(const char*)name {
    NSTextField* text = label(body_font(), [NSColor labelColor]);
    text.stringValue = @(name);
    text.selectable = NO;
    text.accessibilityElement = NO; // Its control carries the name.
    return text;
}

- (NSTextField*)smallCaption:(const char*)name {
    NSTextField* text = [self caption:name];
    text.font = small_font();
    text.textColor = secondary_text();
    return text;
}

// PLUG-111: an item of Plot options' menu, added at its end.
- (NSMenuItem*)optionItem:(const char*)title action:(SEL)action help:(NSString*)help {
    NSMenuItem* item = [_optionsMenu.menu addItemWithTitle:@(title)
                                                    action:action
                                             keyEquivalent:@""];
    item.target = self;
    item.toolTip = help;
    return item;
}

- (convolver::view::ResponseContent)content {
    return content_;
}

- (BOOL)showAnswer:(const ResponseAnalysis::Answer&)answer
            report:(const convolver::HostReport*)report
              gain:(double)gain
              mode:(double)mode
               mix:(double)mix {
    answer_ = answer;
    source_ = response_source(answer_, report, gain, mode, mix);
    if (_keepsOutput)
        input_ = input_reaching(source_, input_, _output);
    return [self apply];
}

// The choices as the user made them, the view defaulting by the filter's
// length until the user chooses one (default_view()).
- (ResponseChoices)choices {
    ResponseChoices c;
    c.view = preferences_.view ? *preferences_.view
             : source_.response && source_.state == ResponseAnalysis::State::ready
                 ? default_view(*source_.response)
                 : ResponseView::frequency;
    c.input = input_;
    c.output = _output;
    c.preferences = preferences_;
    return c;
}

// Shows the content for the source and the choices; returns whether
// anything changed.
- (BOOL)apply {
    auto c = response_content(source_, [self choices]);
    // Show Cursor and the disclosures change no content.
    if (shown_ && c == content_ && preferences_ == shownPreferences_)
        return NO;
    shownPreferences_ = preferences_;
    const bool first = !shown_;
    const auto before = content_;
    content_ = std::move(c);
    shown_ = true;
    const auto& c2 = content_;
    const bool plot = c2.message.empty();
    const bool routing = plot && c2.view == ResponseView::routing;

    [_viewMenu selectItemAtIndex:static_cast<NSInteger>(std::ranges::find(response_views, c2.view) -
                                                        response_views.begin())];
    if (first || before.inputs != c2.inputs) {
        [_inputMenu removeAllItems];
        for (const auto& name : c2.inputs)
            [_inputMenu addItemWithTitle:ns(name)];
    }
    inputRow_.hidden = c2.inputs.size() < 2;
    const auto in = std::ranges::find(c2.input_numbers, c2.input);
    if (in != c2.input_numbers.end())
        [_inputMenu selectItemAtIndex:in - c2.input_numbers.begin()];
    _scaleControl.hidden = !plot || c2.view != ResponseView::impulse;
    _scaleControl.selectedSegment = preferences_.impulse == ImpulseScale::start ? 0 : 1;
    _bandsButton.hidden = !plot || c2.view != ResponseView::decay || !c2.bands_available;
    _bandsButton.state = preferences_.bands ? NSControlStateValueOn : NSControlStateValueOff;

    if (first || before.legend != c2.legend) {
        if (first || !same_speakers(before.legend, c2.legend))
            [self makeLegend];
        [self showLegend];
    }
    legend_.hidden = !plot || c2.legend.size() < 2 || routing;
    [_plot showContent:c2];
    _plot.hidden = routing;
    routingScroll_.hidden = !routing;
    if (routing && (first || before.routing != c2.routing))
        [self showRouting];

    // PLUG-111: Plot options' items, as the shared model gives them.
    const bool show_options = plot_options_shown(c2);
    _optionsMenu.hidden = !show_options;
    _dataCopiedField.hidden = !show_options;
    if (!show_options)
        _dataCopiedField.stringValue = @"";
    // PLUG-119: with no filter there is nothing to choose.
    top_.hidden = c2.nothing;
    [self breakTop];
    [self placeAnswer:routing];
    for (const auto& option : plot_menu(c2, preferences_)) {
        NSMenuItem* item = option.option == PlotOption::shows        ? _showsItem
                           : option.option == PlotOption::smoothing  ? _smoothingItem
                           : option.option == PlotOption::cursor     ? _cursorItem
                           : option.option == PlotOption::difference ? _differenceItem
                           : option.option == PlotOption::paths      ? _pathsItem
                                                                     : _dataCopyItem;
        item.title = ns(option.title);
        item.enabled = option.enabled;
        item.state = option.ticked ? NSControlStateValueOn : NSControlStateValueOff;
    }
    for (NSMenuItem* item in shows_.itemArray)
        item.state = (item.tag == 1) == preferences_.filter_only ? NSControlStateValueOn
                                                                 : NSControlStateValueOff;
    for (NSMenuItem* item in smoothings_.itemArray)
        item.state = smoothings[static_cast<std::size_t>(item.tag)] == preferences_.smoothing
                         ? NSControlStateValueOn
                         : NSControlStateValueOff;
    _plot.showsCursor = preferences_.cursor;

    // What the plot shows, which the first view leaves out while it is what
    // is heard, then its keys.
    const std::string shows = plot ? caption_text(c2) : "";
    _plot.accessibilityHelp = ns(shows + (shows.empty() ? "" : "\n") + plot_help);
    captionRoom_.constant = 0; // Measured afresh.
    _captionField.stringValue = ns(c2.heard_room);
    captionRoom_.constant = _captionField.fittingSize.height;
    _captionField.stringValue = ns(c2.heard);
    _captionField.hidden = c2.heard.empty();

    const auto& f = c2.finding;
    _headlineField.stringValue = ns(routing ? c2.summary : f.headline);
    _headlineField.hidden = _headlineField.stringValue.length == 0;
    _headlineField.font = routing ? small_font()
                                  : [NSFont systemFontOfSize:[NSFont systemFontSize]
                                                      weight:NSFontWeightSemibold];
    NSMutableAttributedString* try_text = [[NSMutableAttributedString alloc] init];
    append_text(try_text, [@(words::try_label) stringByAppendingString:@" "], body_font(),
                secondary_text());
    append_text(try_text, ns(f.try_line), body_font(), [NSColor labelColor]);
    _tryField.attributedStringValue = try_text;
    _tryField.hidden = f.try_line.empty() || routing;
    _advisoryField.stringValue = f.advisory.empty() ? @"" : ns("\u26a0\ufe0e " + f.advisory);
    _advisoryField.hidden = f.advisory.empty() || routing;
    std::string more = f.might_mean;
    for (const auto& line : f.more)
        more += (more.empty() ? "" : "\n") + line;
    _moreField.stringValue = ns(more);
    // EDGE-4: what the disclosure is about; its button carries the name.
    moreCaption_.stringValue = ns(f.more_title);
    name_control(_moreButton, moreCaption_.stringValue);
    _moreField.accessibilityLabel = moreCaption_.stringValue;
    moreRow_.hidden = more.empty() || routing;
    _moreField.hidden = moreRow_.hidden || _moreButton.state != NSControlStateValueOn;
    std::string times;
    for (const auto& line : c2.decay_times)
        times += (times.empty() ? "" : "\n") + line;
    _decayField.stringValue = ns(times);
    decayRow_.hidden = times.empty();
    _decayButton.state = preferences_.decay_times ? NSControlStateValueOn : NSControlStateValueOff;
    _decayField.hidden = decayRow_.hidden || !preferences_.decay_times;
    disclosures_.hidden = moreRow_.hidden && decayRow_.hidden;

    return YES;
}

// The legend's radio buttons, one for each output the input reaches, all in
// one row until breakLegend.
- (void)makeLegend {
    for (NSView* row in [legend_.arrangedSubviews copy]) {
        [legend_ removeArrangedSubview:row];
        [row removeFromSuperview];
    }
    NSMutableArray<NSButton*>* buttons = [NSMutableArray array];
    NSStackView* row = stack(@[], NSUserInterfaceLayoutOrientationHorizontal, 14);
    [legend_ addArrangedSubview:row];
    for (const auto& e : content_.legend) {
        NSImageView* mark = [NSImageView imageViewWithImage:swatch(e.colour, 0, e.dash)];
        leave_out_picture(mark); // The button names the speaker.
        NSButton* b = [NSButton radioButtonWithTitle:legend_title(e)
                                              target:self
                                              action:@selector(legendChosen:)];
        b.tag = static_cast<NSInteger>(e.output);
        b.controlSize = NSControlSizeSmall;
        b.font = small_font();
        b.toolTip =
            @"Selects this speaker: its curve is drawn heavier and the finding is about it.";
        [row addArrangedSubview:stack(@[ mark, b ], NSUserInterfaceLayoutOrientationHorizontal, 3)];
        [buttons addObject:b];
    }
    _legendButtons = buttons;
}

// The buttons' titles, and which is selected.
- (void)showLegend {
    for (NSUInteger i = 0; i < _legendButtons.count; ++i) {
        const auto& e = content_.legend[i];
        _legendButtons[i].title = legend_title(e);
        _legendButtons[i].state = e.selected ? NSControlStateValueOn : NSControlStateValueOff;
    }
    [self breakLegend];
}

// The Routing view's table: a column for the inputs, then one for each
// output, all added before it has rows: AppKit raises an exception when a
// column is added to a table that has shown rows of automatic height, so
// another number of outputs gets a new table.
- (void)makeRoutingTable:(std::size_t)outputs {
    NSTableView* table = [[NSTableView alloc] initWithFrame:routingScroll_.bounds];
    table.usesAutomaticRowHeights = YES;
    table.gridStyleMask =
        NSTableViewSolidVerticalGridLineMask | NSTableViewSolidHorizontalGridLineMask;
    table.allowsColumnReordering = NO;
    table.allowsColumnSelection = NO;
    table.accessibilityLabel = @"Routing";
    NSTableColumn* inputs = [[NSTableColumn alloc] initWithIdentifier:@"input"];
    inputs.title = @"";
    inputs.width = 50;
    [table addTableColumn:inputs];
    for (std::size_t i = 0; i < outputs; ++i)
        [table addTableColumn:[[NSTableColumn alloc]
                                  initWithIdentifier:[NSString stringWithFormat:@"%zu", i]]];
    table.dataSource = self;
    table.delegate = self;
    _routingTable = table;
    routingScroll_.documentView = table;
}

- (void)showRouting {
    const auto& t = content_.routing;
    if (static_cast<std::size_t>(_routingTable.numberOfColumns) != t.columns.size() + 1)
        [self makeRoutingTable:t.columns.size()];
    const CGFloat column_width =
        std::max<CGFloat>(90, (widths_.now() - 60) /
                                  static_cast<CGFloat>(std::max<std::size_t>(1, t.columns.size())));
    for (std::size_t i = 0; i < t.columns.size(); ++i) {
        NSTableColumn* column = _routingTable.tableColumns[i + 1];
        column.title = ns(t.columns[i]);
        column.width = column_width - 8;
    }
    _routingTable.accessibilityHelp = ns(content_.summary);
    [_routingTable reloadData];
}

- (NSInteger)numberOfRowsInTableView:(NSTableView*)table {
    static_cast<void>(table);
    return static_cast<NSInteger>(content_.routing.rows.size());
}

- (nullable NSView*)tableView:(NSTableView*)table
           viewForTableColumn:(nullable NSTableColumn*)column
                          row:(NSInteger)row {
    static_cast<void>(table);
    const auto& t = content_.routing;
    const auto r = static_cast<std::size_t>(row);
    if (r >= t.rows.size() || !column)
        return nil;
    std::string text;
    if ([column.identifier isEqualToString:@"input"]) {
        text = t.rows[r];
    } else {
        const auto i = static_cast<std::size_t>(column.identifier.integerValue);
        text = i < t.cells[r].size() ? t.cells[r][i] : std::string();
        if (text.empty())
            text = "\u2014"; // Nothing routes here.
    }
    // A wrapping label in a cell view, pinned to its edges, so the table
    // gives each row the height its longest cell needs.
    NSTextField* field = wrapping(small_font(), [NSColor labelColor], column.width - 6);
    field.stringValue = ns(text);
    NSTableCellView* cell = [[NSTableCellView alloc] initWithFrame:NSZeroRect];
    [cell addSubview:field];
    cell.textField = field;
    [NSLayoutConstraint activateConstraints:@[
        [field.topAnchor constraintEqualToAnchor:cell.topAnchor constant:2],
        [field.bottomAnchor constraintEqualToAnchor:cell.bottomAnchor constant:-2],
        [field.leadingAnchor constraintEqualToAnchor:cell.leadingAnchor constant:3],
        [field.trailingAnchor constraintEqualToAnchor:cell.trailingAnchor constant:-3]
    ]];
    return cell;
}

- (BOOL)tableView:(NSTableView*)table shouldSelectRow:(NSInteger)row {
    static_cast<void>(table);
    static_cast<void>(row);
    return NO;
}

- (void)showCursor {
    const BOOL room = !content_.panels.empty() && content_.view != ResponseView::routing;
    // Asked of the plot: as it gives up the focus, the window still names it
    // as the first responder, and the readout would stay.
    const BOOL shown = room && _plot.cursorShown;
    if (shown) {
        const auto& x = content_.panels.front().x;
        const double at = std::isfinite(_plot.cursorX) ? _plot.cursorX : x.value_at(0.5);
        NSString* text = ns(cursor_text(content_, cursor_step(content_, at, 0)));
        _cursorField.stringValue = text;
        _cursorField.toolTip = text;
    } else {
        _cursorField.stringValue = @"";
        _cursorField.toolTip = nil;
    }
    _cursorField.accessibilityHidden = !shown;
    // The row comes and goes only as apply shows other content, and whoever
    // applies lays the window out afterwards: laid out here, in the middle
    // of it, the plot would keep the room of the words not shown yet.
    _cursorField.hidden = cursorRow_.hidden = !room;
}

// The user's choices, remembered across sessions and hosts.
- (void)remember {
    if (const auto file = response_preferences_path(); !file.empty())
        write_response_preferences(file, with_remembered_size(file, preferences_));
}

- (void)chose {
    [self remember];
    [self apply];
    if (_heightChanged)
        _heightChanged();
}

- (void)chooseView:(ResponseView)view {
    preferences_.view = view;
    [self chose];
}

- (BOOL)speakersBeside {
    return preferences_.beside;
}

- (void)setSpeakersBeside:(BOOL)beside {
    preferences_.beside = beside;
    [self remember];
}

- (void)speakerChosen:(std::size_t)output {
    _output = output;
    input_ = input_reaching(source_, input_, output);
}

- (void)takeOutputShown {
    _output = output_reached(source_, input_, _output);
}

- (void)chooseOutput:(std::size_t)output {
    _output = output;
    [self apply];
    if (_speakerChanged)
        _speakerChanged();
    if (_heightChanged)
        _heightChanged();
    // Said once, as the selection changes.
    const auto at = std::ranges::find(content_.legend, output, &LegendEntry::output);
    if (at != content_.legend.end())
        say(_plot, ns(at->label + " selected"), NSAccessibilityPriorityMedium);
}

- (void)viewChosen:(NSPopUpButton*)menu {
    const auto i = static_cast<std::size_t>(std::max<NSInteger>(menu.indexOfSelectedItem, 0));
    if (i < response_views.size())
        [self chooseView:response_views[i]];
}

- (void)inputChosen:(NSPopUpButton*)menu {
    const auto i = static_cast<std::size_t>(std::max<NSInteger>(menu.indexOfSelectedItem, 0));
    if (i < content_.input_numbers.size())
        input_ = content_.input_numbers[i];
    [self apply];
    if (_speakerChanged)
        _speakerChanged();
    if (_heightChanged)
        _heightChanged();
}

- (void)legendChosen:(NSButton*)button {
    [self chooseOutput:static_cast<std::size_t>(button.tag)];
}

- (void)scaleChosen:(NSSegmentedControl*)control {
    preferences_.impulse = control.selectedSegment == 1 ? ImpulseScale::whole : ImpulseScale::start;
    [self chose];
}

- (void)bandsToggled:(NSButton*)button {
    preferences_.bands = button.state == NSControlStateValueOn;
    [self chose];
}

- (void)plotShowsChosen:(NSMenuItem*)item {
    preferences_.filter_only = item.tag == 1;
    [self chose];
}

- (void)smoothingChosen:(NSMenuItem*)item {
    const auto i = static_cast<std::size_t>(std::max<NSInteger>(item.tag, 0));
    if (i < smoothings.size())
        preferences_.smoothing = smoothings[i];
    [self chose];
}

// An item's tick shows the option as it was: choosing it turns it over.
- (void)cursorToggled:(NSMenuItem*)item {
    static_cast<void>(item);
    preferences_.cursor = !preferences_.cursor;
    [self chose];
}

- (void)differenceToggled:(NSMenuItem*)item {
    static_cast<void>(item);
    preferences_.difference = !preferences_.difference;
    [self chose];
}

- (void)pathsToggled:(NSMenuItem*)item {
    static_cast<void>(item);
    preferences_.paths = !preferences_.paths;
    [self chose];
}

// PLUG-111: Return and Enter open Plot options' menu as Space does, which
// the pull-down button takes itself, except as a host passes it on
// (takeHostKey:): a key the button leaves comes here.
- (void)keyDown:(NSEvent*)event {
    constexpr NSEventModifierFlags others = NSEventModifierFlagCommand |
                                            NSEventModifierFlagControl | NSEventModifierFlagOption |
                                            NSEventModifierFlagShift;
    NSString* key = event.charactersIgnoringModifiers;
    if (self.window.firstResponder != _optionsMenu || (event.modifierFlags & others) ||
        !([key isEqualToString:@"\r"] || [key isEqualToString:@"\x03"] ||
          [key isEqualToString:@" "])) {
        [super keyDown:event];
        return;
    }
    if (!event.isARepeat)
        [_optionsMenu performClick:nil];
}

- (void)chooseOption:(NSMenuItem*)item {
    NSMenu* menu = item.menu;
    if (item.enabled && menu)
        [menu performActionForItemAtIndex:[menu indexOfItem:item]];
}

// PLUG-119: opening a disclosure scrolls its first lines into view, in the
// workspace and, where the whole window scrolls, in that.
- (void)revealStart:(NSTextField*)field {
    if (field.hidden)
        return;
    NSRect lines = field.bounds;
    const CGFloat few =
        std::min(NSHeight(lines), 3 * ceil(small_font().boundingRectForFont.size.height));
    if (!field.flipped)
        lines.origin.y = NSMaxY(lines) - few;
    lines.size.height = few;
    for (NSScrollView* scroll = self.enclosingScrollView; scroll;
         scroll = scroll.enclosingScrollView)
        [scroll.documentView scrollRectToVisible:[scroll.documentView convertRect:lines
                                                                         fromView:field]];
}

- (void)moreToggled:(NSButton*)button {
    _moreField.hidden = button.state != NSControlStateValueOn;
    if (_heightChanged)
        _heightChanged();
    [self revealStart:_moreField];
}

- (void)decayToggled:(NSButton*)button {
    preferences_.decay_times = button.state == NSControlStateValueOn;
    [self chose];
    [self revealStart:_decayField];
}

- (void)copyData:(id)sender {
    static_cast<void>(sender);
    const auto text = copy_data(content_);
    BOOL copied = NO;
    if (content_.message.empty()) {
        [_pasteboard clearContents];
        copied = [_pasteboard setString:ns(text) forType:NSPasteboardTypeString];
    }
    if (!copied)
        NSBeep();
    // PLUG-118: Plot options keeps its title and accessible name; Copy Data's
    // answer shows near it for copied_ms, and VoiceOver announces it.
    _dataCopiedField.textColor = copied ? secondary_text() : failure_colour();
    _dataCopiedField.stringValue = @(copied ? words::copied : words::copy_failed);
    say(_optionsMenu, @(copied ? words::data_copied : words::data_not_copied),
        NSAccessibilityPriorityHigh);
    const NSUInteger press = ++copies_;
    __weak CONVOLVER_RESPONSE_WORKSPACE* weakSelf = self;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(copied_ms) *
                                                        static_cast<int64_t>(NSEC_PER_MSEC)),
                   dispatch_get_main_queue(), ^{
                     CONVOLVER_RESPONSE_WORKSPACE* view = weakSelf;
                     if (view && view->copies_ == press)
                         view->_dataCopiedField.stringValue = @"";
                   });
}
@end
