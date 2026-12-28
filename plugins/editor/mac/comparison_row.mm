// SPDX-License-Identifier: GPL-2.0-or-later
#import "comparison_row.h"
#import "view_layout.h"
#include <algorithm>
#include <cmath>

using namespace convolver::view;
using Kind = convolver::ComparisonEdit::Kind;

namespace {
constexpr CGFloat between_sides = 12;
constexpr CGFloat beside_status = 8; // The outline's room at either end.

// Sets what changed alone, so a refresh keeps a selection and a focus.
void set_words(NSTextField* field, const std::string& words) {
    NSString* text = ns(words);
    if (![field.stringValue isEqualToString:text])
        field.stringValue = text;
}
} // namespace

@implementation CONVOLVER_COMPARISON_ROW {
    NSLayoutConstraint* width_;
    NSArray<NSLayoutConstraint*>* sideWidths_;
    NSArray<NSBox*>* outlines_;
    NSArray<NSView*>* keepRows_; // The keep buttons, each in its side's width.
}

- (instancetype)initWithWidth:(CGFloat)wide {
    self = [super initWithFrame:NSMakeRect(0, 0, wide, 60)];
    if (!self)
        return nil;
    self.translatesAutoresizingMaskIntoConstraints = NO;
    self.accessibilityElement = NO;
    _questionField = label([NSFont systemFontOfSize:[NSFont systemFontSize]
                                             weight:NSFontWeightSemibold],
                           [NSColor labelColor]);
    _questionField.selectable = NO;
    stretches(_questionField);
    _levelsButton = [NSButton checkboxWithTitle:@"Match levels"
                                         target:self
                                         action:@selector(matchClicked:)];
    _levelsButton.toolTip = ns(match_levels_help());
    _timingButton = [NSButton checkboxWithTitle:@"Match timing"
                                         target:self
                                         action:@selector(matchClicked:)];
    NSStackView* top = stack(@[], NSUserInterfaceLayoutOrientationHorizontal, 12);
    [top addView:_questionField inGravity:NSStackViewGravityLeading];
    [top addView:_levelsButton inGravity:NSStackViewGravityTrailing];
    [top addView:_timingButton inGravity:NSStackViewGravityTrailing];

    NSMutableArray<NSButton*>* buttons = [NSMutableArray array];
    NSMutableArray<NSTextField*>* playing = [NSMutableArray array];
    NSMutableArray<NSTextField*>* details = [NSMutableArray array];
    NSMutableArray<NSBox*>* outlines = [NSMutableArray array];
    NSMutableArray<NSButton*>* keeps = [NSMutableArray array];
    NSMutableArray<NSView*>* keepRows = [NSMutableArray array];
    NSMutableArray<NSView*>* sides = [NSMutableArray array];
    NSMutableArray<NSLayoutConstraint*>* widths = [NSMutableArray array];
    for (NSInteger i = 0; i < 2; ++i) {
        NSButton* button = [NSButton buttonWithTitle:@"Play"
                                              target:self
                                              action:@selector(playClicked:)];
        button.tag = i;
        button.lineBreakMode = NSLineBreakByTruncatingMiddle;
        button.translatesAutoresizingMaskIntoConstraints = NO;
        stretches(button);
        NSTextField* status = label([NSFont systemFontOfSize:[NSFont systemFontSize]
                                                      weight:NSFontWeightSemibold],
                                    [NSColor labelColor]);
        status.alignment = NSTextAlignmentCenter;
        status.lineBreakMode = NSLineBreakByTruncatingMiddle;
        status.selectable = NO; // A click there does nothing.
        stretches(status);
        NSBox* outline = [[NSBox alloc] init];
        outline.boxType = NSBoxCustom;
        outline.titlePosition = NSNoTitle;
        outline.cornerRadius = 5;
        outline.borderWidth = 1.5;
        outline.borderColor = [NSColor controlAccentColor];
        outline.fillColor = [NSColor clearColor];
        outline.contentViewMargins = NSZeroSize;
        outline.translatesAutoresizingMaskIntoConstraints = NO;
        [outline.contentView addSubview:status];
        // The button or the outline, in one place as high as either.
        NSView* place = [[NSView alloc] initWithFrame:NSZeroRect];
        place.translatesAutoresizingMaskIntoConstraints = NO;
        [place addSubview:button];
        [place addSubview:outline];
        const CGFloat high =
            std::max(ceil(button.fittingSize.height), ceil(status.fittingSize.height) + 6);
        NSTextField* detail = label(small_font(), secondary_text());
        detail.selectable = NO;
        stretches(detail);
        // In the middle of its side, away from the button that only plays.
        NSButton* keep = [NSButton buttonWithTitle:@"Keep"
                                            target:self
                                            action:@selector(keepClicked:)];
        keep.tag = i;
        keep.translatesAutoresizingMaskIntoConstraints = NO;
        NSView* keepRow = [[NSView alloc] initWithFrame:NSZeroRect];
        keepRow.translatesAutoresizingMaskIntoConstraints = NO;
        keepRow.hidden = YES;
        [keepRow addSubview:keep];
        NSStackView* side =
            stack(@[ place, detail, keepRow ], NSUserInterfaceLayoutOrientationVertical, 2);
        [side setCustomSpacing:6 afterView:detail];
        NSLayoutConstraint* across =
            [side.widthAnchor constraintEqualToConstant:(wide - between_sides) / 2];
        [NSLayoutConstraint activateConstraints:@[
            across, [place.widthAnchor constraintEqualToAnchor:side.widthAnchor],
            [detail.widthAnchor constraintLessThanOrEqualToAnchor:side.widthAnchor],
            // Its line's height with nothing in it.
            [detail.heightAnchor
                constraintGreaterThanOrEqualToConstant:ceil(detail.fittingSize.height)],
            [place.heightAnchor constraintEqualToConstant:high],
            [keepRow.widthAnchor constraintEqualToAnchor:side.widthAnchor],
            [keepRow.heightAnchor constraintEqualToConstant:ceil(keep.fittingSize.height)],
            [keep.centerXAnchor constraintEqualToAnchor:keepRow.centerXAnchor],
            [keep.centerYAnchor constraintEqualToAnchor:keepRow.centerYAnchor],
            [button.leadingAnchor constraintEqualToAnchor:place.leadingAnchor],
            [button.trailingAnchor constraintEqualToAnchor:place.trailingAnchor],
            [button.centerYAnchor constraintEqualToAnchor:place.centerYAnchor],
            [outline.leadingAnchor constraintEqualToAnchor:place.leadingAnchor],
            [outline.trailingAnchor constraintEqualToAnchor:place.trailingAnchor],
            [outline.topAnchor constraintEqualToAnchor:place.topAnchor],
            [outline.bottomAnchor constraintEqualToAnchor:place.bottomAnchor],
            [status.leadingAnchor constraintEqualToAnchor:outline.contentView.leadingAnchor
                                                 constant:beside_status],
            [status.trailingAnchor constraintEqualToAnchor:outline.contentView.trailingAnchor
                                                  constant:-beside_status],
            [status.centerYAnchor constraintEqualToAnchor:outline.contentView.centerYAnchor]
        ]];
        [buttons addObject:button];
        [playing addObject:status];
        [details addObject:detail];
        [outlines addObject:outline];
        [keeps addObject:keep];
        [keepRows addObject:keepRow];
        [sides addObject:side];
        [widths addObject:across];
    }
    _playButtons = buttons;
    _playingFields = playing;
    _detailFields = details;
    outlines_ = outlines;
    _keepButtons = keeps;
    keepRows_ = keepRows;
    sideWidths_ = widths;
    NSStackView* pair = stack(sides, NSUserInterfaceLayoutOrientationHorizontal, between_sides);
    NSStackView* all = stack(@[ top, pair ], NSUserInterfaceLayoutOrientationVertical, 6);
    [self addSubview:all];
    width_ = [self.widthAnchor constraintEqualToConstant:wide];
    [NSLayoutConstraint activateConstraints:@[
        width_, [all.topAnchor constraintEqualToAnchor:self.topAnchor],
        [all.bottomAnchor constraintEqualToAnchor:self.bottomAnchor],
        [all.leadingAnchor constraintEqualToAnchor:self.leadingAnchor],
        [top.widthAnchor constraintEqualToAnchor:self.widthAnchor]
    ]];
    self.hidden = YES;
    return self;
}

- (void)setWidth:(CGFloat)wide {
    width_.constant = wide;
    for (NSLayoutConstraint* side in sideWidths_)
        side.constant = floor((wide - between_sides) / 2);
}

- (void)showContent:(const ComparisonContent&)content {
    if (_content == content)
        return;
    const auto before = _content;
    _content = content;
    self.hidden = !content.shown;
    if (!content.shown)
        return;
    set_words(_questionField, content.question);
    _levelsButton.state = content.match_levels ? NSControlStateValueOn : NSControlStateValueOff;
    _timingButton.hidden = !content.timing_shown;
    _timingButton.enabled = content.timing_enabled;
    _timingButton.state = content.match_timing ? NSControlStateValueOn : NSControlStateValueOff;
    _timingButton.toolTip = ns(content.timing_help);
    NSWindow* window = self.window;
    BOOL focused = NO; // On a button that now gives way to its filter's status.
    for (NSUInteger i = 0; i < 2; ++i) {
        const auto& side = content.sides[i];
        NSButton* button = _playButtons[i];
        focused = focused || (side.plays && !button.hidden && window.firstResponder == button);
    }
    for (NSUInteger i = 0; i < 2; ++i) {
        const auto& side = content.sides[i];
        NSButton* button = _playButtons[i];
        button.hidden = side.plays;
        button.enabled = side.enabled;
        outlines_[i].hidden = !side.plays;
        if (side.plays) {
            set_words(_playingFields[i], side.title);
        } else {
            if (![button.title isEqualToString:ns(side.title)])
                button.title = ns(side.title);
            button.accessibilityLabel = ns(side.spoken);
        }
        set_words(_detailFields[i], side.detail);
        // The button's own name says it.
        _detailFields[i].accessibilityElement = side.plays && !side.detail.empty();
        for (NSView* view in @[ button, _playingFields[i], _detailFields[i] ])
            view.toolTip = ns(side.help);
        keepRows_[i].hidden = !content.versions;
        if (content.versions) {
            const auto& keep = content.keep[i];
            if (![_keepButtons[i].title isEqualToString:ns(keep.title)])
                _keepButtons[i].title = ns(keep.title);
            _keepButtons[i].accessibilityLabel = ns(keep.spoken);
            _keepButtons[i].toolTip = ns(keep.help);
            _keepButtons[i].enabled = keep.enabled;
        }
        if (side.plays && before && before->shown && !before->sides[i].plays)
            say(self, ns(side.spoken), NSAccessibilityPriorityHigh);
    }
    if (focused)
        [window makeFirstResponder:content.sides[0].plays ? _playButtons[1] : _playButtons[0]];
}

- (void)playClicked:(NSButton*)button {
    if (_content && _edited)
        _edited({.kind = Kind::play,
                 .letter = _content->sides[static_cast<std::size_t>(button.tag)].letter,
                 .filters = _content->filters});
}

- (void)keepClicked:(NSButton*)button {
    if (_content && _content->versions && _edited)
        _edited(_content->keeping(static_cast<std::size_t>(button.tag)));
}

- (void)matchClicked:(NSButton*)button {
    const bool on = button.state == NSControlStateValueOn;
    if (!_content)
        return;
    if (_edited)
        _edited({.kind = button == _levelsButton ? Kind::match_levels : Kind::match_timing,
                 .on = on,
                 .filters = _content->filters});
    // Where it changed nothing, the box says so again.
    if (_content)
        button.state = (button == _levelsButton ? _content->match_levels : _content->match_timing)
                           ? NSControlStateValueOn
                           : NSControlStateValueOff;
}
@end
