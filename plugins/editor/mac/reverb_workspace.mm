// SPDX-License-Identifier: GPL-2.0-or-later
#import "reverb_workspace.h"
#import "view_layout.h"

using namespace convolver::view;

namespace {
// Where a box's title starts, for the words under it.
constexpr CGFloat under_title = 20;
} // namespace

@implementation CONVOLVER_REVERB_WORKSPACE {
    Widths widths_;
    NSTextField* match_; // The rows'.
    NSLayoutConstraint* matchSlot_;
    NSLayoutConstraint* widthSlot_;
}

- (instancetype)initWithWidth:(CGFloat)wide rows:(CONVOLVER_SETTING_ROWS*)rows {
    self = [super initWithFrame:NSMakeRect(0, 0, wide, 200)];
    if (!self)
        return nil;
    self.translatesAutoresizingMaskIntoConstraints = NO;
    widths_.start(wide);
    widths_.view(self, wide);
    NSStackView* column = stack(@[], NSUserInterfaceLayoutOrientationVertical, 4);
    [self addSubview:column];
    [NSLayoutConstraint activateConstraints:@[
        [column.topAnchor constraintEqualToAnchor:self.topAnchor],
        [column.leadingAnchor constraintEqualToAnchor:self.leadingAnchor],
        [column.trailingAnchor constraintEqualToAnchor:self.trailingAnchor],
        [column.bottomAnchor constraintEqualToAnchor:self.bottomAnchor],
    ]];

    _matchAdviceField = wrapping(small_font(), secondary_text(), wide - under_title);
    if (rows.matchButton && rows.matchNoteField) {
        [column addArrangedSubview:rows.matchButton];
        match_ = rows.matchNoteField;
        match_.preferredMaxLayoutWidth = wide - under_title;
        // Both in one slot, so that what follows the box stays close under it
        // and the room left over is before the line.
        NSView* notes = [[NSView alloc] initWithFrame:NSZeroRect];
        notes.translatesAutoresizingMaskIntoConstraints = NO;
        [notes addSubview:match_];
        [notes addSubview:_matchAdviceField];
        matchSlot_ = [notes.heightAnchor constraintEqualToConstant:0];
        [NSLayoutConstraint activateConstraints:@[
            matchSlot_,
            [match_.topAnchor constraintEqualToAnchor:notes.topAnchor],
            [match_.leadingAnchor constraintEqualToAnchor:notes.leadingAnchor constant:under_title],
            [_matchAdviceField.topAnchor constraintEqualToAnchor:match_.bottomAnchor constant:4],
            [_matchAdviceField.leadingAnchor constraintEqualToAnchor:match_.leadingAnchor],
        ]];
        widths_.view(notes, wide);
        widths_.prose_text(match_);
        widths_.prose_text(_matchAdviceField);
        [column addArrangedSubview:notes];
        [column setCustomSpacing:10 afterView:notes];
    }

    _widthTitleField = label([NSFont systemFontOfSize:[NSFont systemFontSize]
                                               weight:NSFontWeightSemibold],
                             [NSColor labelColor]);
    _widthNoteField = wrapping(small_font(), secondary_text(), layout::form_content);
    if (rows.widthRow) {
        if (match_) {
            NSBox* line = [[NSBox alloc] init];
            line.boxType = NSBoxSeparator;
            widths_.view(line, wide);
            [column addArrangedSubview:line];
            [column setCustomSpacing:12 afterView:line];
        }
        _widthTitleField.stringValue = [@(words::width) stringByAppendingString:@":"];
        _widthTitleField.selectable = NO;
        fixed_width(_widthTitleField, layout::form_label);
        stretches(rows.widthRow);
        NSStackView* row = stack(@[ _widthTitleField, rows.widthRow ],
                                 NSUserInterfaceLayoutOrientationHorizontal, layout::form_gap);
        row.distribution = NSStackViewDistributionFill;
        widths_.prose(row, wide);
        [column addArrangedSubview:row];
        NSView* note = [[NSView alloc] initWithFrame:NSZeroRect];
        note.translatesAutoresizingMaskIntoConstraints = NO;
        [note addSubview:_widthNoteField];
        widthSlot_ = [note.heightAnchor constraintEqualToConstant:0];
        [NSLayoutConstraint activateConstraints:@[
            widthSlot_,
            [_widthNoteField.topAnchor constraintEqualToAnchor:note.topAnchor],
            [_widthNoteField.leadingAnchor
                constraintEqualToAnchor:note.leadingAnchor
                               constant:layout::form_label + layout::form_gap],
        ]];
        widths_.view(note, wide);
        widths_.prose_text(_widthNoteField);
        [column addArrangedSubview:note];
    }
    [self measure];
    return self;
}

// The slots at the height of their longest notes at this width.
- (void)measure {
    if (matchSlot_)
        matchSlot_.constant = tallest(match_, match_note_texts()) + 4 +
                              tallest(_matchAdviceField, match_advice_texts());
    if (widthSlot_)
        widthSlot_.constant = tallest(_widthNoteField, width_note_texts());
    [self grow];
}

// Room for what shows now, where a file's name is longer than most.
- (BOOL)grow {
    if (!matchSlot_)
        return NO;
    const std::string said = match_.stringValue.UTF8String,
                      advised = _matchAdviceField.stringValue.UTF8String;
    const CGFloat needs = tallest(match_, {said}) + 4 + tallest(_matchAdviceField, {advised});
    if (needs <= matchSlot_.constant)
        return NO;
    matchSlot_.constant = needs;
    return YES;
}

- (void)setWidth:(CGFloat)wide {
    widths_.set(wide);
    [self measure];
}

- (BOOL)showReverb:(const convolver::HostReverb&)reverb {
    const auto put = [](NSTextField* field, NSString* text) {
        if ([field.stringValue isEqualToString:text])
            return;
        field.stringValue = text;
        field.accessibilityElement = text.length > 0;
    };
    put(_matchAdviceField, ns(reverb.match_advice));
    const BOOL applies = reverb.width_note.empty();
    put(_widthNoteField, applies ? @(words::dry_unchanged) : ns(reverb.width_note));
    _widthTitleField.textColor = applies ? [NSColor labelColor] : [NSColor secondaryLabelColor];
    return [self grow];
}
@end
