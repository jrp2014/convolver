// SPDX-License-Identifier: GPL-2.0-or-later
#import "comparison_row.h"
#import "view_layout.h"
#include <algorithm>
#include <cmath>
#include <vector>

using namespace convolver::view;
using Kind = convolver::ComparisonEdit::Kind;

namespace {
constexpr CGFloat between_sides = 12;
constexpr CGFloat between_boxes = 12;
constexpr CGFloat beside_status = 8; // The outline's room at either end.

// Sets what changed alone, so a refresh keeps a selection and a focus.
void set_words(NSTextField* field, const std::string& words) {
    NSString* text = ns(words);
    if (![field.stringValue isEqualToString:text])
        field.stringValue = text;
}
void show_button(NSButton* button, const BlindButton& b) {
    if (![button.title isEqualToString:@(b.title)])
        button.title = @(b.title);
    button.toolTip = ns(b.help);
    button.enabled = b.enabled;
}
} // namespace

@interface CONVOLVER_COMPARISON_ROW () <NSMenuDelegate>
@end

@implementation CONVOLVER_COMPARISON_ROW {
    NSLayoutConstraint* width_;
    NSArray<NSLayoutConstraint*>* sideWidths_;
    NSArray<NSBox*>* outlines_;
    NSArray<NSView*>* keepRows_;               // The buttons under a side, in its width.
    std::vector<CompareWith::Choice> choices_; // As the open menu lists them.
    NSStackView* roundsRow_;
    CGFloat wide_;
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
    _blindButton = [NSButton buttonWithTitle:@"Start Blind Test"
                                      target:self
                                      action:@selector(blindClicked:)];
    NSStackView* top = stack(@[], NSUserInterfaceLayoutOrientationHorizontal, between_boxes);
    [top addView:_questionField inGravity:NSStackViewGravityLeading];
    [top addView:_levelsButton inGravity:NSStackViewGravityTrailing];
    [top addView:_timingButton inGravity:NSStackViewGravityTrailing];
    [top addView:_blindButton inGravity:NSStackViewGravityTrailing];

    NSMutableArray<NSButton*>* buttons = [NSMutableArray array];
    NSMutableArray<NSTextField*>* playing = [NSMutableArray array];
    NSMutableArray<NSTextField*>* details = [NSMutableArray array];
    NSMutableArray<NSBox*>* outlines = [NSMutableArray array];
    NSMutableArray<NSButton*>* keeps = [NSMutableArray array];
    NSMutableArray<NSPopUpButton*>* withs = [NSMutableArray array];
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
        NSPopUpButton* with = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:YES];
        with.translatesAutoresizingMaskIntoConstraints = NO;
        [with addItemWithTitle:@(compare_with_title)]; // A pull-down's first item is its title.
        with.menu.delegate = self;
        with.menu.autoenablesItems = NO;
        // The one there now is ticked, not the one chosen last.
        static_cast<NSPopUpButtonCell*>(with.cell).altersStateOfSelectedItem = NO;
        [keepRow addSubview:with];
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
            [keepRow.heightAnchor
                constraintEqualToConstant:ceil(std::max(keep.fittingSize.height,
                                                        with.fittingSize.height))],
            [keep.centerXAnchor constraintEqualToAnchor:keepRow.centerXAnchor],
            [keep.centerYAnchor constraintEqualToAnchor:keepRow.centerYAnchor],
            [with.centerXAnchor constraintEqualToAnchor:keepRow.centerXAnchor],
            [with.centerYAnchor constraintEqualToAnchor:keepRow.centerYAnchor],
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
        [withs addObject:with];
        [keepRows addObject:keepRow];
        [sides addObject:side];
        [widths addObject:across];
    }
    _playButtons = buttons;
    _playingFields = playing;
    _detailFields = details;
    outlines_ = outlines;
    _keepButtons = keeps;
    _withButtons = withs;
    keepRows_ = keepRows;
    sideWidths_ = widths;
    NSStackView* pair = stack(sides, NSUserInterfaceLayoutOrientationHorizontal, between_sides);
    NSMutableArray<NSButton*>* rounds = [NSMutableArray array];
    for (NSInteger i = 0; i < 4; ++i) {
        NSButton* button = [NSButton buttonWithTitle:@"Again"
                                              target:self
                                              action:@selector(roundClicked:)];
        button.tag = i;
        [rounds addObject:button];
    }
    _roundButtons = rounds;
    roundsRow_ = stack(rounds, NSUserInterfaceLayoutOrientationHorizontal, 8);
    roundsRow_.hidden = YES;
    NSStackView* all =
        stack(@[ top, pair, roundsRow_ ], NSUserInterfaceLayoutOrientationVertical, 6);
    wide_ = wide;
    [self addSubview:all];
    width_ = [self.widthAnchor constraintEqualToConstant:wide];
    [NSLayoutConstraint activateConstraints:@[
        width_, [all.topAnchor constraintEqualToAnchor:self.topAnchor],
        [all.bottomAnchor constraintEqualToAnchor:self.bottomAnchor],
        [all.leadingAnchor constraintEqualToAnchor:self.leadingAnchor],
        [top.widthAnchor constraintEqualToAnchor:self.widthAnchor],
        // As high during a blind comparison, whose buttons are not there.
        [top.heightAnchor constraintEqualToConstant:ceil(_blindButton.fittingSize.height)]
    ]];
    self.hidden = YES;
    return self;
}

- (void)setWidth:(CGFloat)wide {
    width_.constant = wide_ = wide;
    [self showQuestion];
    for (NSLayoutConstraint* side in sideWidths_)
        side.constant = floor((wide - between_sides) / 2);
}

// In the shorter words where the longer have no room beside the boxes.
- (void)showQuestion {
    if (!_content || !_content->shown)
        return;
    CGFloat room = wide_;
    for (NSView* box in @[ _levelsButton, _timingButton, _blindButton ])
        if (!box.hidden)
            room -= box.fittingSize.width + between_boxes;
    const NSSize needs =
        [ns(_content->question) sizeWithAttributes:@{NSFontAttributeName : _questionField.font}];
    set_words(_questionField,
              ceil(needs.width) + 4 <= room ? _content->question : _content->short_question);
}

- (void)showContent:(const ComparisonContent&)content {
    if (_content == content)
        return;
    const auto before = _content;
    _content = content;
    self.hidden = !content.shown;
    if (!content.shown)
        return;
    NSWindow* window = self.window;
    // A button that goes, or has nothing more to do in this round, gives the
    // focus to the next step.
    NSResponder* const focus = window.firstResponder; // Before macOS moves it from one that hides.
    NSView* next = nil;
    const BOOL began = content.blind && !(before && before->blind);
    const BOOL ended = before && before->blind && !content.blind;
    if (began && (focus == _blindButton || focus == _levelsButton || focus == _timingButton))
        next = _playButtons[content.sides[0].plays ? 1 : 0];
    else if (ended && [_roundButtons containsObject:static_cast<id>(focus)])
        next = _blindButton;
    else if (content.blind && !began)
        for (NSUInteger i = 0; i < _roundButtons.count; ++i)
            if (focus == _roundButtons[i] && !content.rounds[i].enabled)
                next = _roundButtons[i < 2 ? 2 : 0];          // An answer, then Again.
    const NSUInteger beside = content.sides[0].plays ? 1 : 0; // The side that does not play.
    const bool chooses = content.compare_with.shown;
    if (!next && [_withButtons containsObject:static_cast<id>(focus)] &&
        (!chooses || focus != _withButtons[beside]))
        next = chooses ? _withButtons[beside] : _playButtons[beside];
    // One of two versions was kept in a bank, whose other filters stay.
    if (before && before->versions && !content.versions &&
        [_keepButtons containsObject:static_cast<id>(focus)])
        next = _playButtons[beside];
    _levelsButton.hidden = _blindButton.hidden = content.blind;
    roundsRow_.hidden = !content.blind;
    show_button(_blindButton, content.start);
    if (content.blind)
        for (NSUInteger i = 0; i < _roundButtons.count; ++i)
            show_button(_roundButtons[i], content.rounds[i]);
    _levelsButton.state = content.match_levels ? NSControlStateValueOn : NSControlStateValueOff;
    _timingButton.hidden = !content.timing_shown;
    _timingButton.enabled = content.timing_enabled;
    _timingButton.state = content.match_timing ? NSControlStateValueOn : NSControlStateValueOff;
    _timingButton.toolTip = ns(content.timing_help);
    [self showQuestion];
    BOOL focused = NO; // On a button that now gives way to its filter's status.
    for (NSUInteger i = 0; i < 2; ++i) {
        const auto& side = content.sides[i];
        NSButton* button = _playButtons[i];
        focused = focused || (side.plays && !button.hidden && focus == button);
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
        // Both, so that neither side is higher.
        keepRows_[i].hidden = !content.versions && !chooses;
        _keepButtons[i].hidden = !content.versions;
        NSPopUpButton* with = _withButtons[i];
        with.hidden = !chooses || side.plays;
        if (chooses) {
            with.toolTip = ns(content.compare_with.help);
            with.accessibilityLabel = ns(content.compare_with.spoken);
            // Its cell is what VoiceOver reads.
            with.cell.accessibilityLabel = ns(content.compare_with.spoken);
        }
        if (content.versions) {
            const auto& keep = content.keep[i];
            if (![_keepButtons[i].title isEqualToString:ns(keep.title)])
                _keepButtons[i].title = ns(keep.title);
            _keepButtons[i].accessibilityLabel = ns(keep.spoken);
            _keepButtons[i].toolTip = ns(keep.help);
            _keepButtons[i].enabled = keep.enabled;
        }
        // As one begins or ends the window says it (said_after()).
        if (side.plays && before && before->shown && !before->sides[i].plays && !began && !ended)
            say(self, ns(side.spoken), NSAccessibilityPriorityHigh);
    }
    if (focused)
        next = content.sides[0].plays ? _playButtons[1] : _playButtons[0];
    if (next) {
        // A stack view takes a hidden button out of the window, and puts one
        // that shows again back when it is laid out: only then can it have the
        // focus.
        [self layoutSubtreeIfNeeded];
        [window makeFirstResponder:next];
    }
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

// Its items, as it opens: they stay as they are while it is open.
- (void)menuNeedsUpdate:(NSMenu*)menu {
    while (menu.numberOfItems > 1)
        [menu removeItemAtIndex:1];
    choices_.clear();
    if (_content && _content->compare_with.shown)
        choices_ = _content->compare_with.choices;
    for (std::size_t i = 0; i < choices_.size(); ++i) {
        const auto& choice = choices_[i];
        NSMenuItem* item = [menu addItemWithTitle:ns(choice.title)
                                           action:@selector(withChosen:)
                                    keyEquivalent:@""];
        item.target = self;
        item.tag = static_cast<NSInteger>(i);
        item.toolTip = ns(choice.help);
        item.state = choice.checked ? NSControlStateValueOn : NSControlStateValueOff;
    }
}

- (void)withChosen:(NSMenuItem*)item {
    const auto i = static_cast<std::size_t>(item.tag);
    if (item.tag < 0 || i >= choices_.size() || !_edited)
        return;
    const auto edit = choices_[i].edit;
    _edited(edit);
}

- (void)blindClicked:(NSButton*)button {
    static_cast<void>(button);
    if (_content && _content->start.enabled && !_content->blind && _blindStarts)
        _blindStarts({.kind = _content->start.kind, .on = true, .filters = _content->filters});
}

- (void)roundClicked:(NSButton*)button {
    if (!_content || !_content->blind || !_edited)
        return;
    const auto& pressed = _content->rounds[static_cast<std::size_t>(button.tag)];
    if (pressed.enabled)
        _edited({.kind = pressed.kind, .filters = _content->filters});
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
