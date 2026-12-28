// SPDX-License-Identifier: GPL-2.0-or-later
#import "outputs_workspace.h"
#import "view_layout.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <utility>

using namespace convolver::view;
using convolver::OutputEdit;

namespace {
// A row's measures, in points.
constexpr CGFloat side = 8;
constexpr CGFloat above_row = 5;
constexpr CGFloat under_title = 2;
constexpr CGFloat bar_high = 8;
constexpr CGFloat words_in = 20; // Under the radio button's title.
constexpr CGFloat name_wide = 130;
constexpr CGFloat short_name = 90; // Beside Response (EDGE-2).

// The level's bar, shorter in a column beside Response (EDGE-2), where the words
// after it need the room.
CGFloat level_bar(CGFloat row) {
    return row < 490 ? 72 : 110;
}

// A sign the shared words give in its text form, not as a coloured picture.
NSString* signed_words(const std::string& words) {
    return [ns(words) stringByReplacingOccurrencesOfString:@"\u26a0 " withString:@"\u26a0\ufe0e "];
}

NSFont* strong_font() {
    return [NSFont systemFontOfSize:[NSFont systemFontSize] weight:NSFontWeightSemibold];
}
NSFont* level_font() {
    return [NSFont monospacedDigitSystemFontOfSize:[NSFont smallSystemFontSize]
                                            weight:NSFontWeightRegular];
}

void set_text(NSTextField* field, NSString* text) {
    if (![field.stringValue isEqualToString:text])
        field.stringValue = text;
}
void set_state(NSButton* button, bool on) {
    const NSControlStateValue state = on ? NSControlStateValueOn : NSControlStateValueOff;
    if (button.state != state)
        button.state = state;
}

NSButton* small_button(const char* title, id target, SEL action, const char* help) {
    NSButton* button = [NSButton buttonWithTitle:@(title) target:target action:action];
    button.controlSize = NSControlSizeSmall;
    button.font = small_font();
    button.toolTip = @(help);
    [button setContentCompressionResistancePriority:NSLayoutPriorityRequired
                                     forOrientation:NSLayoutConstraintOrientationHorizontal];
    return button;
}

NSTextField* caption(const char* name) {
    NSTextField* text = label(body_font(), [NSColor labelColor]);
    text.stringValue = [@(name) stringByAppendingString:@":"];
    text.selectable = NO;
    text.accessibilityElement = NO; // Its control carries the name.
    return text;
}
} // namespace

@interface CONVOLVER_OUTPUT_ROW ()
- (instancetype)initForWorkspace:(CONVOLVER_OUTPUTS_WORKSPACE*)workspace;
- (void)show:(const OutputRow&)output first:(BOOL)first selected:(BOOL)selected;
@property(readonly, nonatomic) std::size_t output;
@end

@interface CONVOLVER_OUTPUTS_WORKSPACE ()
- (void)rowSelected:(NSButton*)button;
- (void)rowMuted:(NSButton*)button;
- (void)rowSoloed:(NSButton*)button;
@end

// --- A row --------------------------------------------------------------------

@implementation CONVOLVER_OUTPUT_ROW {
    std::optional<OutputRow> shown_;
    BOOL first_;
    BOOL selected_;
}

- (instancetype)initForWorkspace:(CONVOLVER_OUTPUTS_WORKSPACE*)workspace {
    self = [super initWithFrame:NSZeroRect];
    if (!self)
        return nil;
    // Each row holds its own radio button, so AppKit does not group them:
    // the workspace says which is selected.
    _selectButton = [NSButton radioButtonWithTitle:@""
                                            target:workspace
                                            action:@selector(rowSelected:)];
    _selectButton.font = strong_font();
    _selectButton.lineBreakMode = NSLineBreakByTruncatingTail;
    _muteButton = [NSButton checkboxWithTitle:@(words::mute)
                                       target:workspace
                                       action:@selector(rowMuted:)];
    _muteButton.toolTip = @(mute_help);
    _soloButton = [NSButton checkboxWithTitle:@(words::solo)
                                       target:workspace
                                       action:@selector(rowSoloed:)];
    _soloButton.toolTip = @(solo_help);
    _levelField = label(level_font(), [NSColor labelColor]);
    _detailsField = label(small_font(), secondary_text());
    for (NSTextField* field in @[ _levelField, _detailsField ])
        field.selectable = NO; // Their words change with every refresh.
    for (NSView* view in @[ _selectButton, _muteButton, _soloButton, _levelField, _detailsField ]) {
        view.translatesAutoresizingMaskIntoConstraints = YES; // Placed by -layout.
        [self addSubview:view];
    }
    return self;
}

- (BOOL)isFlipped {
    return YES;
}

+ (CGFloat)titleHeight {
    static const CGFloat high = [] {
        NSButton* button = [NSButton radioButtonWithTitle:@"Out" target:nil action:NULL];
        button.font = strong_font();
        return ceil(button.fittingSize.height);
    }();
    return high;
}
+ (CGFloat)wordsHeight {
    static const CGFloat high = [] {
        NSTextField* text = label(level_font(), [NSColor labelColor]);
        text.stringValue = @"0";
        return ceil(text.fittingSize.height);
    }();
    return high;
}
+ (CGFloat)height {
    return 2 * above_row + [self titleHeight] + under_title + 2 * [self wordsHeight];
}

- (void)layout {
    [super layout];
    const CGFloat title = [CONVOLVER_OUTPUT_ROW titleHeight];
    const CGFloat words = [CONVOLVER_OUTPUT_ROW wordsHeight];
    const CGFloat right = NSWidth(self.bounds) - side;
    const CGFloat solo = ceil(_soloButton.fittingSize.width);
    const CGFloat mute = ceil(_muteButton.fittingSize.width);
    _soloButton.frame = NSMakeRect(right - solo, above_row, solo, title);
    _muteButton.frame = NSMakeRect(right - solo - 12 - mute, above_row, mute, title);
    _selectButton.frame = NSMakeRect(
        side, above_row, std::max<CGFloat>(NSMinX(_muteButton.frame) - 12 - side, 0), title);
    const CGFloat left = side + words_in, y = above_row + title + under_title;
    const CGFloat level = left + level_bar(NSWidth(self.bounds)) + 6;
    _levelField.frame = NSMakeRect(level, y, std::max<CGFloat>(right - level, 0), words);
    _detailsField.frame =
        NSMakeRect(left - 2, y + words, std::max<CGFloat>(right - left, 0), words);
}

- (void)setFrameSize:(NSSize)size {
    [super setFrameSize:size];
    self.needsLayout = YES;
    self.needsDisplay = YES;
}

- (std::size_t)output {
    return shown_ ? shown_->output : 0;
}

- (void)show:(const OutputRow&)output first:(BOOL)first selected:(BOOL)selected {
    set_state(_selectButton, selected == YES);
    set_state(_muteButton, output.muted);
    set_state(_soloButton, output.soloed);
    if (shown_ == output && first_ == first && selected_ == selected)
        return;
    shown_ = output;
    first_ = first;
    selected_ = selected;
    NSString* title = ns(output.title);
    if (![_selectButton.title isEqualToString:title]) {
        _selectButton.title = title;
        _selectButton.toolTip = title;
    }
    _muteButton.accessibilityLabel = ns(output.mute_label);
    _soloButton.accessibilityLabel = ns(output.solo_label);
    set_text(_levelField, ns(output.level));
    _levelField.textColor = output.active ? [NSColor labelColor] : secondary_text();
    set_text(_detailsField, ns(output.details));
    _levelField.toolTip = output.level.empty() ? nil : ns(output.level);
    _detailsField.toolTip = output.details.empty() ? nil : ns(output.details);
    // The words beside it, for VoiceOver, with the output they are about.
    _levelField.accessibilityLabel = title;
    _detailsField.accessibilityLabel = title;
    self.needsDisplay = YES;
}

- (void)drawRect:(NSRect)dirty {
    static_cast<void>(dirty);
    const BOOL contrast = NSWorkspace.sharedWorkspace.accessibilityDisplayShouldIncreaseContrast;
    if (selected_ && !contrast) {
        [with_alpha([NSColor controlAccentColor], 0.12) setFill];
        NSRectFillUsingOperation(self.bounds, NSCompositingOperationSourceOver);
    }
    if (!first_) {
        [contrast ? [NSColor labelColor] : [NSColor separatorColor] setFill];
        NSRectFillUsingOperation(NSMakeRect(0, 0, NSWidth(self.bounds), 1),
                                 NSCompositingOperationSourceOver);
    }
    if (!shown_)
        return;
    // The level now as a filled bar, the peak as a mark on it.
    const CGFloat across = level_bar(NSWidth(self.bounds));
    const NSRect bar =
        NSMakeRect(side + words_in,
                   NSMinY(_levelField.frame) + floor((NSHeight(_levelField.frame) - bar_high) / 2),
                   across, bar_high);
    [with_alpha([NSColor labelColor], 0.12) setFill];
    NSRectFillUsingOperation(bar, NSCompositingOperationSourceOver);
    if (shown_->bar > 0) {
        NSRect part = bar;
        part.size.width = std::max<CGFloat>(round(shown_->bar * across), 1);
        [positive_colour() setFill];
        NSRectFill(part);
    }
    if (shown_->bar_peak > 0) {
        [[NSColor labelColor] setFill];
        NSRectFill(NSMakeRect(NSMinX(bar) + round(shown_->bar_peak * (across - 2)), NSMinY(bar), 2,
                              bar_high));
    }
    if (contrast) {
        [[NSColor labelColor] setFill];
        NSFrameRect(bar);
    }
}

// A click anywhere on a row but its boxes selects it.
- (NSView*)hitTest:(NSPoint)point {
    NSView* hit = [super hitTest:point];
    return !hit || [hit isKindOfClass:[NSButton class]] ? hit : self;
}

- (void)mouseDown:(NSEvent*)event {
    static_cast<void>(event);
    [_selectButton performClick:nil];
}

- (BOOL)acceptsFirstMouse:(NSEvent*)event {
    static_cast<void>(event);
    return YES;
}

- (void)viewDidChangeEffectiveAppearance {
    [super viewDidChangeEffectiveAppearance];
    self.needsDisplay = YES;
}
@end

// --- The workspace ------------------------------------------------------------

@implementation CONVOLVER_OUTPUTS_WORKSPACE {
    Widths widths_;
    NSStackView* stack_;
    CONVOLVER_FLIPPED_VIEW* document_; // The rows, one under another.
    NSLayoutConstraint* listHeight_;
    NSLayoutConstraint* lineHeight_; // The line's slot, for its longest text.
    NSGridView* grid_;               // The Adjust box's controls,
    NSLayoutConstraint* nameWide_;   // with Name.
    convolver::HostWindowFacts facts_;
    std::optional<convolver::HostMeters> read_;
    std::size_t selected_; // Its row.
    BOOL rowsStale_;       // Changed while the workspace was hidden.
    // The Adjust box: what it shows, for which output, the box typed in and
    // not yet set, and whether its controls must be written again though
    // nothing it shows has changed (a menu moved and refused).
    std::optional<AdjustContent> adjust_;
    std::size_t adjustOutput_;
    NSTextField* typed_;
    BOOL unwritten_;
    convolver::Advice refused_; // Why the last thing typed or chosen was not done.
    BOOL refusalKept_;          // Leaving the box said so: the click that did keeps it.
    std::optional<std::size_t> polarityOutput_; // Whose Polarity menu is open.
    std::optional<OutputsLine> line_;
}

- (instancetype)initWithWidth:(CGFloat)wide {
    self = [super initWithFrame:NSMakeRect(0, 0, wide, 400)];
    if (!self)
        return nil;
    widths_.start(wide);
    self.translatesAutoresizingMaskIntoConstraints = NO;
    stack_ = stack(@[], NSUserInterfaceLayoutOrientationVertical, 8);
    [self addSubview:stack_];
    [NSLayoutConstraint activateConstraints:@[
        [stack_.topAnchor constraintEqualToAnchor:self.topAnchor],
        [stack_.bottomAnchor constraintEqualToAnchor:self.bottomAnchor],
        [stack_.leadingAnchor constraintEqualToAnchor:self.leadingAnchor],
    ]];
    widths_.view(stack_, wide);
    widths_.view(self, wide);

    // The summary with Clear Peaks at its end. Its words change with every
    // refresh, which would drop a selection, so it offers none.
    _summaryField = label(body_font(), [NSColor labelColor]);
    _summaryField.usesSingleLineMode = YES;
    _summaryField.selectable = NO;
    _summaryField.accessibilityLabel = @(words::output);
    stretches(_summaryField);
    _clearPeaksButton =
        small_button(words::clear_peaks, self, @selector(peaksCleared:), clear_peaks_help);
    [self addRow:@[ _summaryField ] trailing:@[ _clearPeaksButton ] after:2];
    // Under it the input's peak, which a level coming in too high explains.
    _inputField = label(small_font(), secondary_text());
    _inputField.usesSingleLineMode = YES;
    _inputField.selectable = NO;
    _inputField.accessibilityLabel = @"Input";
    stretches(_inputField);
    widths_.view(_inputField, wide);
    [stack_ addArrangedSubview:_inputField];
    [stack_ setCustomSpacing:6 afterView:_inputField];
    // Its line keeps its room with nothing to say.
    [_inputField.heightAnchor constraintEqualToConstant:ceil([[[NSLayoutManager alloc] init]
                                                            defaultLineHeightForFont:small_font()])]
        .active = YES;

    // The box, then at the end what undoes: a button with nothing to undo is
    // greyed in its place, so nothing moves.
    _neverButton = [NSButton checkboxWithTitle:@(words::never_unfiltered)
                                        target:self
                                        action:@selector(neverToggled:)];
    _neverButton.toolTip = @(never_unfiltered_help);
    _clearSoloButton =
        small_button(words::clear_solo, self, @selector(soloCleared:), clear_solo_help);
    _resetAllButton =
        small_button(words::reset_all_alignment, self, @selector(resetAsked:), reset_all_help);
    [self addRow:@[ _neverButton ] trailing:@[ _clearSoloButton, _resetAllButton ] after:8];

    // The outputs, in the plot's place: the window gives the height.
    _list = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, wide, 100)];
    _list.translatesAutoresizingMaskIntoConstraints = NO;
    _list.hasVerticalScroller = YES;
    _list.autohidesScrollers = YES;
    _list.scrollerStyle = NSScrollerStyleLegacy; // PLUG-109: visible while there is more.
    _list.borderType = NSLineBorder;
    _list.accessibilityLabel = @(words::speakers);
    document_ = [[CONVOLVER_FLIPPED_VIEW alloc] initWithFrame:NSMakeRect(0, 0, wide - 2, 0)];
    _list.documentView = document_;
    _rows = @[];
    widths_.view(_list, wide);
    listHeight_ = [_list.heightAnchor constraintEqualToConstant:0];
    listHeight_.active = YES;
    _list.hidden = YES;
    [stack_ addArrangedSubview:_list];

    [self makeAdjustBox:wide];
    [stack_ addArrangedSubview:_adjustBox];

    _lineField = wrapping(small_font(), secondary_text(), wide);
    _lineField.accessibilityLabel = @"About the levels and settings";
    widths_.prose_text(_lineField);
    lineHeight_ = [_lineField.heightAnchor constraintEqualToConstant:0];
    lineHeight_.active = YES;
    [stack_ addArrangedSubview:_lineField];
    [self measureLine];
    return self;
}

- (BOOL)isFlipped {
    return YES;
}

- (void)addRow:(NSArray<NSView*>*)leading
      trailing:(NSArray<NSView*>*)trailing
         after:(CGFloat)space {
    NSStackView* row = stack(@[], NSUserInterfaceLayoutOrientationHorizontal, 8);
    for (NSView* view in leading)
        [row addView:view inGravity:NSStackViewGravityLeading];
    for (NSView* view in trailing)
        [row addView:view inGravity:NSStackViewGravityTrailing];
    widths_.view(row, widths_.now());
    [stack_ addArrangedSubview:row];
    [stack_ setCustomSpacing:space afterView:row];
}

// One of the boxes typed in: Return or leaving it sets it.
- (NSTextField*)box:(const char*)help wide:(CGFloat)wide {
    NSTextField* box = [NSTextField textFieldWithString:@""];
    box.font = [NSFont monospacedDigitSystemFontOfSize:[NSFont systemFontSize]
                                                weight:NSFontWeightRegular];
    box.target = self;
    box.action = @selector(boxTyped:);
    box.cell.sendsActionOnEndEditing = YES;
    box.cell.scrollable = YES; // One line, however long the name.
    box.delegate = self;
    box.toolTip = @(help);
    if (wide > 0)
        fixed_width(box, wide);
    return box;
}

- (NSPopUpButton*)menu:(NSArray<NSString*>*)items action:(SEL)action help:(const char*)help {
    NSPopUpButton* menu = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:NO];
    [menu addItemsWithTitles:items];
    menu.target = self;
    menu.action = action;
    menu.toolTip = @(help);
    menu.translatesAutoresizingMaskIntoConstraints = NO;
    return menu;
}

// The Adjust box: its heading with Reset Alignment… at the end, then Name and
// Polarity over Trim and Delay, in columns.
- (void)makeAdjustBox:(CGFloat)wide {
    const CGFloat inside = layout::padding;
    _adjustField = label(strong_font(), [NSColor labelColor]);
    _adjustField.selectable = NO;
    stretches(_adjustField);
    _resetButton =
        small_button(words::reset_alignment, self, @selector(resetAsked:), reset_alignment_help);
    NSStackView* heading = stack(@[], NSUserInterfaceLayoutOrientationHorizontal, 8);
    [heading addView:_adjustField inGravity:NSStackViewGravityLeading];
    [heading addView:_resetButton inGravity:NSStackViewGravityTrailing];
    widths_.view(heading, wide - 2 - 2 * inside);

    _nameField = [self box:name_help wide:0];
    nameWide_ = [_nameField.widthAnchor constraintEqualToConstant:name_wide];
    nameWide_.active = YES;
    _polarityMenu = [self menu:@[ @(words::normal), @(words::inverted) ]
                        action:@selector(polarityChosen:)
                          help:polarity_help];
    [NSNotificationCenter.defaultCenter addObserver:self
                                           selector:@selector(polarityOpening:)
                                               name:NSPopUpButtonWillPopUpNotification
                                             object:_polarityMenu];
    _trimField = [self box:trim_help wide:layout::value_box];
    _delayField = [self box:delay_help wide:layout::value_box];
    for (NSTextField* number in @[ _trimField, _delayField ])
        number.alignment = NSTextAlignmentRight;
    _delayUnitMenu = [self menu:@[ @(words::milliseconds), @(words::samples) ]
                         action:@selector(unitChosen:)
                           help:delay_help];
    NSTextField* decibels = label(body_font(), secondary_text());
    decibels.stringValue = @"dB";
    decibels.selectable = NO;
    decibels.accessibilityElement = NO; // The box's name says it.
    _delayOtherField = label(level_font(), secondary_text());
    _delayOtherField.selectable = NO;
    stretches(_delayOtherField);
    NSStackView* trim =
        stack(@[ _trimField, decibels ], NSUserInterfaceLayoutOrientationHorizontal, 4);
    NSStackView* delay = stack(@[ _delayField, _delayUnitMenu, _delayOtherField ],
                               NSUserInterfaceLayoutOrientationHorizontal, 4);
    delay.distribution = NSStackViewDistributionFill;
    NSGridView* grid = [NSGridView gridViewWithViews:@[
        @[ caption(words::name), _nameField, caption(words::polarity), _polarityMenu ],
        @[ caption(words::trim), trim, caption(words::delay), delay ]
    ]];
    grid.translatesAutoresizingMaskIntoConstraints = NO;
    for (NSInteger row = 0; row < grid.numberOfRows; ++row)
        [grid rowAtIndex:row].yPlacement = NSGridCellPlacementCenter;
    grid.rowSpacing = 6;
    grid.columnSpacing = 6;
    [grid columnAtIndex:1].width = name_wide;
    grid_ = grid;
    [grid columnAtIndex:2].leadingPadding = 10;
    widths_.view(grid, wide - 2 - 2 * inside);
    [grid cellAtColumnIndex:3 rowIndex:1].xPlacement = NSGridCellPlacementFill;

    NSStackView* column = stack(@[ heading, grid ], NSUserInterfaceLayoutOrientationVertical, 6);
    column.edgeInsets = NSEdgeInsetsMake(inside, inside, inside, inside);
    _adjustBox = [[NSBox alloc] init];
    _adjustBox.boxType = NSBoxCustom;
    _adjustBox.titlePosition = NSNoTitle;
    _adjustBox.cornerRadius = 4;
    _adjustBox.contentViewMargins = NSZeroSize;
    _adjustBox.borderWidth = 1;
    _adjustBox.borderColor = [NSColor separatorColor];
    _adjustBox.fillColor = [NSColor clearColor];
    _adjustBox.translatesAutoresizingMaskIntoConstraints = NO;
    _adjustBox.hidden = YES;
    [_adjustBox.contentView addSubview:column];
    NSView* content = _adjustBox.contentView;
    [NSLayoutConstraint activateConstraints:@[
        [column.topAnchor constraintEqualToAnchor:content.topAnchor],
        [column.bottomAnchor constraintEqualToAnchor:content.bottomAnchor],
        [column.leadingAnchor constraintEqualToAnchor:content.leadingAnchor],
        [column.trailingAnchor constraintEqualToAnchor:content.trailingAnchor]
    ]];
    widths_.view(_adjustBox, wide);
}

// The line's slot: the height of its longest text at its width, so the one
// shown never moves anything.
- (void)measureLine {
    auto texts = outputs_line_texts();
    for (auto& text : texts)
        text.insert(0, "\u26a0\ufe0e ");
    lineHeight_.constant = tallest(_lineField, texts);
}

- (void)setWidth:(CGFloat)wide {
    if (wide == widths_.now())
        return;
    widths_.set(wide);
    [self measureLine];
    [self placeRows];
}

// From what makeAdjustBox: and the row of what can be undone hold.
- (CGFloat)leastWidth {
    const auto wide = [](NSView* view) { return ceil(view.fittingSize.width); };
    const auto captions = [&](NSInteger column) {
        return std::max(wide([grid_ cellAtColumnIndex:column rowIndex:0].contentView),
                        wide([grid_ cellAtColumnIndex:column rowIndex:1].contentView));
    };
    const CGFloat undo =
        wide(_neverButton) + 8 + wide(_clearSoloButton) + 8 + wide(_resetAllButton);
    const CGFloat other =
        ceil([@"99999 samples" sizeWithAttributes:@{NSFontAttributeName : level_font()}].width) + 4;
    const CGFloat adjust = 2 + 2 * layout::padding + captions(0) + 6 + short_name + 6 + 10 +
                           captions(2) + 6 + layout::value_box + 4 + wide(_delayUnitMenu) + 4 +
                           other;
    return std::max(undo, adjust);
}

- (void)setBeside:(BOOL)beside {
    if (_beside == beside)
        return;
    _beside = beside;
    nameWide_.constant = beside ? short_name : name_wide;
    [grid_ columnAtIndex:1].width = nameWide_.constant;
}

- (CGFloat)naturalListHeight {
    return _rows.count ? static_cast<CGFloat>(_rows.count) * [CONVOLVER_OUTPUT_ROW height] + 2 : 0;
}

- (CGFloat)listHeight {
    return listHeight_.constant;
}

- (void)setListHeight:(CGFloat)height {
    if (listHeight_.constant == height)
        return;
    listHeight_.constant = height;
    [self placeRows];
}

// The rows, as wide as the list leaves them beside its scroll bar.
- (void)placeRows {
    const CGFloat high = [CONVOLVER_OUTPUT_ROW height];
    const CGFloat whole = static_cast<CGFloat>(_rows.count) * high;
    const BOOL scrolls = whole > listHeight_.constant - 2;
    const CGFloat wide = widths_.now() - 2 -
                         (scrolls ? [NSScroller scrollerWidthForControlSize:NSControlSizeRegular
                                                              scrollerStyle:NSScrollerStyleLegacy]
                                  : 0);
    [document_ setFrameSize:NSMakeSize(wide, whole)];
    CGFloat y = 0;
    for (CONVOLVER_OUTPUT_ROW* row in _rows) {
        row.frame = NSMakeRect(0, y, wide, high);
        y += high;
    }
    NSClipView* clip = _list.contentView;
    [clip scrollToPoint:[clip constrainBoundsRect:clip.bounds].origin];
    [_list reflectScrolledClipView:clip];
}

- (void)revealSelected {
    if (selected_ >= _rows.count)
        return;
    [self layoutSubtreeIfNeeded];
    [document_ scrollRectToVisible:_rows[selected_].frame];
}

- (BOOL)showFacts:(const convolver::HostWindowFacts&)facts
           meters:(const OutputMeterContent&)meters
             read:(const std::optional<convolver::HostMeters>&)read
         selected:(std::size_t)output
             open:(BOOL)open {
    facts_ = facts;
    read_ = read;
    const auto now = outputs_content(facts_, meters);
    const auto update = outputs_update(_content, now);
    const bool same = _content == now;
    _content = now;
    const std::size_t before = selected_;
    selected_ = selected_row(now, output);
    rowsStale_ = rowsStale_ || !same || before != selected_;
    if (rowsStale_ && (open || update.lay_out)) {
        rowsStale_ = NO;
        [self showRows];
    }
    [self showAdjust];
    [self showLine];
    if (!same) {
        // Samples over full scale: a warning sign before the summary, which
        // says how many in words too; the line says what to do.
        set_text(_summaryField, signed_words((now.over ? "\u26a0 " : "") + now.summary));
        _summaryField.toolTip = ns(now.summary);
        _summaryField.textColor = now.over ? warning_colour() : [NSColor labelColor];
        set_text(_inputField, signed_words((now.input_over ? "\u26a0 " : "") + now.input));
        _inputField.toolTip = now.input.empty() ? nil : ns(now.input + "\n" + now.input_help);
        _inputField.textColor = now.input_over ? warning_colour() : secondary_text();
        [self enable:_clearSoloButton if:now.soloed];
        [self enable:_resetAllButton if:now.adjusted];
    }
    set_state(_neverButton, now.never_unfiltered);
    [self enable:_clearPeaksButton if:meters.available && _clearPeaks != nil];
    _tab = speakers_tab(facts_, now);
    // Said once as it happens, as a new problem is.
    if (update.announce && self.window)
        say(self, ns(now.summary), NSAccessibilityPriorityHigh);
    return update.lay_out;
}

- (void)showRows {
    const std::size_t count = _content->rows.size();
    if (_rows.count != count) {
        NSMutableArray<CONVOLVER_OUTPUT_ROW*>* rows = [_rows mutableCopy];
        while (rows.count > count) {
            [rows.lastObject removeFromSuperview];
            [rows removeLastObject];
        }
        while (rows.count < count) {
            CONVOLVER_OUTPUT_ROW* row = [[CONVOLVER_OUTPUT_ROW alloc] initForWorkspace:self];
            [document_ addSubview:row];
            [rows addObject:row];
        }
        _rows = rows;
        _list.hidden = _adjustBox.hidden = count == 0;
        if (count == 0)
            listHeight_.constant = 0;
        [self placeRows];
    }
    for (std::size_t i = 0; i < count; ++i)
        [_rows[i] show:_content->rows[i] first:i == 0 selected:i == selected_];
}

// The Adjust box for the row selected. What is being typed stays, unless it
// was for an output that is no longer the one shown.
- (void)showAdjust {
    if (selected_ >= _content->rows.size()) {
        [self leaveTyping];
        adjust_.reset();
        return;
    }
    const std::size_t output = _content->rows[selected_].output;
    const auto now = adjust_content(facts_, output, chosen_delay_unit());
    if (adjust_ && adjustOutput_ != output) {
        [self leaveTyping];
        [self forgetRefusal];
    }
    if (typed_ && !typed_.currentEditor)
        typed_ = nil; // AppKit can end an edit without sending the box's action.
    const bool fresh = !adjust_ || adjustOutput_ != output;
    if (!fresh && *adjust_ == now && !unwritten_)
        return;
    adjust_ = now;
    adjustOutput_ = output;
    unwritten_ = NO;
    set_text(_adjustField, ns(now.heading));
    _adjustField.toolTip = ns(now.heading);
    for (const auto& [box, text] :
         {std::pair{_nameField, &now.name}, {_trimField, &now.trim}, {_delayField, &now.delay}})
        if (box != typed_)
            set_text(box, ns(*text));
    _nameField.placeholderString = ns(now.name_hint);
    set_text(_delayOtherField, ns(now.delay_other));
    _delayOtherField.toolTip = now.delay_other.empty() ? nil : ns(now.delay_other);
    [_polarityMenu selectItemAtIndex:now.inverted ? 1 : 0];
    [_delayUnitMenu selectItemAtIndex:chosen_delay_unit() == DelayUnit::samples ? 1 : 0];
    [self enable:_resetButton if:now.adjusted];
    _nameField.accessibilityLabel = ns(now.name_label);
    _trimField.accessibilityLabel = ns(now.trim_label + " (dB)");
    _delayField.accessibilityLabel = ns(now.delay_label);
    _delayUnitMenu.accessibilityLabel = ns(now.delay_label + ", unit");
    _delayOtherField.accessibilityLabel = _delayField.accessibilityLabel;
    _polarityMenu.accessibilityLabel = ns(now.polarity_label);
    _resetButton.accessibilityLabel = ns(now.reset_label);
}

- (void)showLine {
    const auto now = outputs_line(facts_, *_content, read_, refused_);
    if (line_ == now)
        return;
    line_ = now;
    _lineField.stringValue = signed_words((now.warning ? "\u26a0 " : "") + now.text);
    _lineField.toolTip = now.help.empty() ? nil : ns(now.help);
    _lineField.textColor = now.warning ? warning_colour() : secondary_text();
}

// A control that is about to be greyed gives the focus on first: a disabled
// one would keep it and take no key.
- (void)enable:(NSControl*)control if:(BOOL)on {
    if (control.enabled == on)
        return;
    NSWindow* window = self.window;
    if (!on && window && window.firstResponder == control) {
        [window selectKeyViewFollowingView:control];
        if (window.firstResponder == control)
            [window makeFirstResponder:nil];
    }
    control.enabled = on;
}

// --- What the user does -------------------------------------------------------

// Sends an edit and shows what became of it: the settings as they are now, or
// why they stayed.
- (void)send:(const OutputEdit&)edit {
    // A host told of the edit may close the window: what sent this lives
    // until the event it answers has been dealt with.
    CFAutorelease(CFBridgingRetain(self));
    auto why = _edit ? _edit(edit) : convolver::Advice{};
    const bool refused = !why.empty();
    if (refused)
        refused_ = std::move(why);
    else
        [self forgetRefusal];
    refusalKept_ = NO;
    unwritten_ = rowsStale_ = YES; // The controls go back to what is set.
    if (_changed)
        _changed();
    if (refused)
        [self sayRefused];
    else if (_content)
        [self showLine];
}

// What was refused is said until the user does something else; the click that
// left the box, and so had it refused, is not that.
- (void)forgetRefusal {
    if (!refusalKept_)
        refused_ = {};
    refusalKept_ = NO;
}

- (void)sayRefused {
    if (!_content)
        return;
    [self showLine];
    if (refused_.empty())
        return;
    NSBeep();
    say(self, _lineField.stringValue, NSAccessibilityPriorityHigh);
}

// Clicking a button leaves the box typed in with the focus, unlike a click on
// Windows: what was typed is set first, for the output it was typed for.
- (void)endTyping {
    if (!typed_)
        return;
    if (self.window && typed_.currentEditor) {
        [self.window makeFirstResponder:nil]; // Sends the box's action.
        refusalKept_ = !refused_.empty();
    }
    typed_ = nil;
}

// Mute or Solo in a row.
- (void)row:(NSButton*)button kind:(OutputEdit::Kind)kind {
    auto* row = static_cast<CONVOLVER_OUTPUT_ROW*>(button.superview);
    OutputEdit edit;
    edit.kind = kind;
    edit.output = row.output;
    edit.on = button.state == NSControlStateValueOn;
    [self endTyping];
    [self send:edit];
}

- (void)rowSelected:(NSButton*)button {
    const std::size_t output = static_cast<CONVOLVER_OUTPUT_ROW*>(button.superview).output;
    [self endTyping];
    if (adjustOutput_ == output)
        [self forgetRefusal];
    rowsStale_ = YES; // A click on the selected one has changed nothing.
    if (_chosen)
        _chosen(output);
}

- (void)rowMuted:(NSButton*)button {
    [self row:button kind:OutputEdit::Kind::mute];
}

- (void)rowSoloed:(NSButton*)button {
    [self row:button kind:OutputEdit::Kind::solo];
}

- (void)peaksCleared:(id)sender {
    static_cast<void>(sender);
    if (_clearPeaks)
        _clearPeaks();
}

- (void)soloCleared:(id)sender {
    static_cast<void>(sender);
    OutputEdit edit;
    edit.kind = OutputEdit::Kind::clear_solo;
    [self send:edit];
}

- (void)neverToggled:(NSButton*)box {
    if (box.state == NSControlStateValueOn) {
        OutputEdit edit;
        edit.kind = OutputEdit::Kind::protect;
        edit.on = true;
        [self send:edit];
        // Refused, the box says what is set.
        if (_content)
            set_state(box, _content->never_unfiltered);
        return;
    }
    box.state = NSControlStateValueOn; // Ticked until the answer.
    [self ask:unprotect_question()];
}

- (void)resetAsked:(NSButton*)button {
    [self endTyping];
    if (button == _resetButton && !adjust_)
        return;
    if (const auto question = reset_question(
            facts_, button == _resetButton ? std::optional(adjustOutput_) : std::nullopt))
        [self ask:*question];
}

- (void)polarityOpening:(NSNotification*)note {
    static_cast<void>(note);
    polarityOutput_ = adjustOutput_;
}

- (void)polarityChosen:(NSPopUpButton*)menu {
    const bool inverted = menu.indexOfSelectedItem == 1;
    // A refresh under the open menu can bring another filter, and another
    // output to adjust: what is chosen then is not for that one.
    if (const auto opened = std::exchange(polarityOutput_, std::nullopt);
        opened && *opened != adjustOutput_) {
        unwritten_ = YES;
        if (_content)
            [self showAdjust];
        return;
    }
    [self endTyping];
    if (!adjust_ || inverted == adjust_->inverted)
        return;
    OutputEdit edit;
    edit.kind = OutputEdit::Kind::polarity;
    edit.output = adjustOutput_;
    edit.on = inverted;
    [self send:edit];
}

- (void)unitChosen:(NSPopUpButton*)menu {
    const DelayUnit unit = menu.indexOfSelectedItem == 1 ? DelayUnit::samples : DelayUnit::ms;
    [self endTyping]; // In the unit it was typed in.
    chosen_delay_unit() = unit;
    unwritten_ = YES;
    if (_content)
        [self showAdjust];
}

// AppKit sends this at the user's first change to a box's text, not when
// the box gets the focus.
- (void)controlTextDidBeginEditing:(NSNotification*)note {
    typed_ = note.object;
}

// Return, or leaving a box: text the user changed is set, and text that is
// not a number beeps. The box then shows the value as it is set.
- (void)boxTyped:(NSTextField*)box {
    if (box != typed_ || !adjust_)
        return;
    typed_ = nil;
    const char* chars = box.stringValue.UTF8String;
    const std::string text = chars ? chars : "";
    const auto typed = box == _nameField   ? typed_name(adjustOutput_, text)
                       : box == _trimField ? typed_trim(adjustOutput_, text)
                                           : typed_delay(adjustOutput_, text, chosen_delay_unit(),
                                                         facts_.sample_rate);
    if (typed.edit) {
        [self send:*typed.edit];
        return;
    }
    refused_ = typed.refused;
    refusalKept_ = NO;
    unwritten_ = YES; // The value it had.
    [self showAdjust];
    if (refused_.empty())
        NSBeep(); // Not a number.
    [self sayRefused];
}

- (void)dropTyping {
    NSTextField* box = typed_;
    typed_ = nil;
    if (box.currentEditor)
        [box abortEditing];
    unwritten_ = YES;
}

// The output being typed for has gone: the next key must not be typed for
// another.
- (void)leaveTyping {
    const BOOL typing = typed_ != nil;
    [self dropTyping];
    if (typing)
        [self.window makeFirstResponder:nil];
}

// PLUG-115: a field editor takes Escape even with no typing left to cancel;
// the host needs that key.
- (BOOL)leavesEscapeToHost:(NSEvent*)event focus:(NSView*)focus {
    if (!plain_escape(event) || ![focus isKindOfClass:[NSTextField class]])
        return NO;
    auto* box = static_cast<NSTextField*>(focus);
    auto* editor = static_cast<NSTextView*>(box.currentEditor);
    return box.delegate == self && editor && !editor.hasMarkedText && box != typed_;
}

// Escape puts the value back and keeps the focus for a fresh edit, as in the
// settings' boxes.
- (BOOL)control:(NSControl*)control textView:(NSTextView*)editor doCommandBySelector:(SEL)command {
    if ((command != @selector(complete:) && command != @selector(cancelOperation:)) ||
        !plain_escape(NSApp.currentEvent) || editor.hasMarkedText || control != typed_)
        return NO;
    NSTextField* box = typed_;
    [self dropTyping];
    refused_ = {};
    if (_content) {
        [self showAdjust];
        [self showLine];
    }
    [box selectText:nil];
    return YES;
}

// A question before something that can make a speaker louder, as a sheet: not
// runModal, whose loop inside the plug-in would stall the host's own windows.
// Neither button is the default: Return does nothing, Escape cancels.
- (void)ask:(const OutputQuestion&)question {
    NSWindow* window = self.window;
    if (!window || _question)
        return;
    NSAlert* alert = [[NSAlert alloc] init];
    alert.messageText = ns(question.title);
    alert.informativeText = ns(question.text);
    [alert addButtonWithTitle:ns(question.button)].keyEquivalent = @"";
    [alert addButtonWithTitle:@"Cancel"].keyEquivalent = @"\033";
    _question = alert;
    const OutputQuestion put = question;
    __weak CONVOLVER_OUTPUTS_WORKSPACE* weakSelf = self;
    __weak NSAlert* asked = alert;
    [alert beginSheetModalForWindow:window
                  completionHandler:^(NSModalResponse response) {
                    CONVOLVER_OUTPUTS_WORKSPACE* workspace = weakSelf;
                    // Closed meanwhile (stopAsking), it is no longer the one.
                    if (!workspace || !asked || workspace->_question != asked)
                        return;
                    workspace->_question = nil;
                    if (response == NSAlertFirstButtonReturn)
                        [workspace answered:put];
                  }];
}

// Yes, to what may have changed since it was asked.
- (void)answered:(const OutputQuestion&)question {
    if (_changed)
        _changed();
    if (const auto now = question_now(question, facts_); now == question)
        [self send:question.edit];
    else if (now)
        [self ask:*now];
}

- (void)stopAsking {
    NSAlert* alert = _question;
    _question = nil;
    if (alert && alert.window.sheetParent)
        [alert.window.sheetParent endSheet:alert.window returnCode:NSModalResponseCancel];
}
@end
