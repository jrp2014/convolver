// SPDX-License-Identifier: GPL-2.0-or-later
#import "diagnostic_view.h"
#include "example_paths.hpp"
#include "recent_files.hpp"
#import "view_layout.h"
#include "window_model.hpp"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <optional>
#include <string>

using namespace convolver::view;

namespace {
// The usual macOS panel layout (jrp's GarageBand run: the first version
// filled whatever size the host offered and left most of it blank): a fixed
// width and a height that fits the content. One column of stack views, top
// to bottom in reading and Tab order; labels of the form right-aligned with
// a colon, as Apple's forms are. PLUG-73: the sizes the Windows window
// shares come from the window model (layout in window_model.hpp).
constexpr CGFloat width = layout::width;
constexpr CGFloat margin = layout::margin;
constexpr CGFloat inner = layout::inner;
constexpr CGFloat form_label = layout::form_label;
constexpr CGFloat form_gap = layout::form_gap;
constexpr CGFloat fact_label = layout::fact_label;
constexpr CGFloat icon = 18; // The document symbol before the filter's name.
constexpr CGFloat padding = layout::padding;
constexpr CGFloat text_width = inner - 2 * padding;
constexpr CGFloat most_text = layout::most_text; // A list .cfg explains each entry.
constexpr CGFloat message_spacing = 8;           // Between the text and the note.
constexpr NSTimeInterval refresh_interval = refresh_ms / 1000.0;
constexpr unsigned ticks_per_check = files_ms / refresh_ms; // Files are checked once a second.

// UTF-8 text from the shared window model (portable/window_model.hpp) as a
// string.
NSString* ns(const std::string& text) {
    NSString* value = [NSString stringWithUTF8String:text.c_str()];
    return value ? value : @"";
}

// The status as a symbol and a colour; the status word is always written
// beside them, so neither is the only signal.
NSColor* status_colour(StatusTone tone) {
    switch (tone) {
    case StatusTone::positive:
        return [NSColor systemGreenColor];
    case StatusTone::failure:
        return [NSColor systemRedColor];
    case StatusTone::warning:
        return [NSColor systemOrangeColor];
    case StatusTone::plain:
        break;
    }
    return [NSColor labelColor]; // No filter, Waiting for host, Bypassed
}
NSString* _Nullable status_symbol(StatusSymbol symbol) {
    switch (symbol) {
    case StatusSymbol::active:
        return @"checkmark.circle.fill";
    case StatusSymbol::failed:
        return @"xmark.octagon.fill";
    case StatusSymbol::waiting:
        return @"clock";
    case StatusSymbol::fault:
        return @"exclamationmark.triangle.fill";
    case StatusSymbol::bypassed:
        return @"pause.circle";
    case StatusSymbol::empty:
        return @"circle.dashed";
    case StatusSymbol::none:
        break;
    }
    return nil;
}
// Whether the status has a colour of its own (the others are drawn in the
// secondary colour).
bool coloured(StatusTone tone) {
    return tone != StatusTone::plain;
}

NSBox* separator() {
    NSBox* line = [[NSBox alloc] init];
    line.boxType = NSBoxSeparator;
    fixed_width(line, inner);
    return line;
}

// One Audio fact's value: the value, then its note in the secondary colour,
// or a problem note in red after a warning sign, so the words say it too.
NSAttributedString* fact_text(NSString* value, NSString* note, BOOL problem) {
    NSMutableAttributedString* text = [[NSMutableAttributedString alloc]
        initWithString:value
            attributes:@{
                NSFontAttributeName : body_font(),
                NSForegroundColorAttributeName : [NSColor labelColor]
            }];
    if (note.length == 0)
        return text;
    NSString* shown =
        problem ? [@"  ⚠︎ " stringByAppendingString:note] : [@" " stringByAppendingString:note];
    [text appendAttributedString:[[NSAttributedString alloc]
                                     initWithString:shown
                                         attributes:@{
                                             NSFontAttributeName : body_font(),
                                             NSForegroundColorAttributeName : problem
                                                 ? [NSColor systemRedColor]
                                                 : secondary_text()
                                         }]];
    return text;
}

// PLUG-10: the Output section's lines, one for each output, in digits of
// one width; an output receiving no audio now in the secondary colour (its
// words say so too).
NSAttributedString* meter_rows_text(const std::vector<OutputMeterRow>& rows) {
    NSMutableAttributedString* text = [[NSMutableAttributedString alloc] init];
    NSFont* font = [NSFont monospacedDigitSystemFontOfSize:[NSFont smallSystemFontSize]
                                                    weight:NSFontWeightRegular];
    for (std::size_t i = 0; i < rows.size(); ++i) {
        NSString* line = ns(rows[i].text + (i + 1 < rows.size() ? "\n" : ""));
        [text appendAttributedString:[[NSAttributedString alloc]
                                         initWithString:line
                                             attributes:@{
                                                 NSFontAttributeName : font,
                                                 NSForegroundColorAttributeName : rows[i].active
                                                     ? [NSColor labelColor]
                                                     : secondary_text()
                                             }]];
    }
    return text;
}

// The file, software and log lines: each "Label: value" as a row, the label
// before a tab stop, wrapped lines indented under the value.
NSAttributedString* reference_text(const std::vector<convolver::HostReference>& lines) {
    NSMutableParagraphStyle* row = [[NSMutableParagraphStyle alloc] init];
    row.tabStops = @[ [[NSTextTab alloc] initWithTextAlignment:NSTextAlignmentLeft
                                                      location:fact_label
                                                       options:@{}] ];
    row.headIndent = fact_label;
    row.paragraphSpacing = 2;
    NSDictionary* name_style = @{
        NSFontAttributeName : small_font(),
        NSForegroundColorAttributeName : secondary_text(),
        NSParagraphStyleAttributeName : row
    };
    NSDictionary* value_style = @{
        NSFontAttributeName : small_font(),
        NSForegroundColorAttributeName : [NSColor labelColor],
        NSParagraphStyleAttributeName : row
    };
    NSMutableAttributedString* text = [[NSMutableAttributedString alloc] init];
    for (const auto& [label, content] : lines) {
        NSString* name = ns(label);
        NSString* value = ns(content);
        if (text.length)
            [text appendAttributedString:[[NSAttributedString alloc] initWithString:@"\n"
                                                                         attributes:value_style]];
        [text appendAttributedString:[[NSAttributedString alloc]
                                         initWithString:[name stringByAppendingString:@"\t"]
                                             attributes:name_style]];
        [text appendAttributedString:[[NSAttributedString alloc] initWithString:value
                                                                     attributes:value_style]];
    }
    return text;
}

// DIAG-2: the message under the status word (docs/use/plugin-window.md):
// the problem in semibold, then what plays, then the cause and the fix as rows
// whose labels sit right-aligned in the form's label column, as Filter: and
// Gain: do, the Fix label in bold as the part to act on. Empty parts are left out.
NSAttributedString* message_text(NSString* problem, NSString* plays, NSString* cause,
                                 NSString* fix) {
    NSMutableParagraphStyle* plain = [[NSMutableParagraphStyle alloc] init];
    plain.paragraphSpacing = 4;
    NSMutableParagraphStyle* row = [[NSMutableParagraphStyle alloc] init];
    row.tabStops = @[
        [[NSTextTab alloc] initWithTextAlignment:NSTextAlignmentRight
                                        location:form_label
                                         options:@{}],
        [[NSTextTab alloc] initWithTextAlignment:NSTextAlignmentLeft
                                        location:form_label + form_gap
                                         options:@{}]
    ];
    row.headIndent = form_label + form_gap;
    row.paragraphSpacing = 4;
    NSFont* semibold = [NSFont systemFontOfSize:[NSFont systemFontSize]
                                         weight:NSFontWeightSemibold];
    NSMutableAttributedString* text = [[NSMutableAttributedString alloc] init];
    const auto add = [&](NSString* part, NSFont* font, NSColor* colour, NSParagraphStyle* style) {
        [text appendAttributedString:[[NSAttributedString alloc]
                                         initWithString:part
                                             attributes:@{
                                                 NSFontAttributeName : font,
                                                 NSForegroundColorAttributeName : colour,
                                                 NSParagraphStyleAttributeName : style
                                             }]];
    };
    const auto end_paragraph = [&](NSParagraphStyle* style) {
        if (text.length)
            add(@"\n", body_font(), [NSColor labelColor], style);
    };
    if (problem.length)
        add(problem, semibold, [NSColor labelColor], plain);
    if (plays.length) {
        if (problem.length)
            add(@" ", body_font(), [NSColor labelColor], plain);
        add(plays, body_font(), [NSColor labelColor], plain);
    }
    if (cause.length) {
        end_paragraph(row);
        add(@"\tCause:\t", body_font(), secondary_text(), row);
        add(cause, body_font(), [NSColor labelColor], row);
    }
    if (fix.length) {
        end_paragraph(row);
        add(@"\tFix:\t", [NSFont boldSystemFontOfSize:[NSFont systemFontSize]],
            [NSColor labelColor], row);
        add(fix, body_font(), [NSColor labelColor], row);
    }
    return text;
}

// AU-22: the file chosen in the dialog or dropped on the window, made
// readable where the host runs plug-ins in a sandbox. In GarageBand's
// plug-in process (AUHostingServiceXPC) a filter.cfg chosen in Downloads
// could not be read (jrp's 1.2.7 smoke test). A URL from the dialog or a
// drop may carry a security scope, which Apple's NSURL documentation says
// startAccessingSecurityScopedResource makes usable; for a URL without one
// the call does nothing and returns NO. Whether that process needs it is
// for a GarageBand check to show. Reload and Auto-Reload read a file again
// by its path, in any window of any instance this library serves and after
// the window that chose it has closed, so access is kept per file, for the
// library's lifetime: choosing a file again replaces its access, and past
// kept_scopes files the oldest is let go, since each access the system
// grants holds a resource until it is.
constexpr NSUInteger kept_scopes = 64;

NSString* readable_path(NSURL* url) {
    // The main thread's, like every caller; oldest first.
    static NSMutableArray<NSURL*>* scoped = [NSMutableArray array];
    if ([url startAccessingSecurityScopedResource]) {
        NSString* path = url.URLByStandardizingPath.path;
        const auto let_go = [](NSUInteger i) {
            [scoped[i] stopAccessingSecurityScopedResource];
            [scoped removeObjectAtIndex:i];
        };
        for (NSUInteger i = 0; i < scoped.count; ++i) {
            if ([scoped[i].URLByStandardizingPath.path isEqualToString:path]) {
                let_go(i);
                break;
            }
        }
        if (scoped.count == kept_scopes)
            let_go(0);
        [scoped addObject:url];
    }
    return url.path;
}

// The first file dropped on the window, as if chosen.
NSURL* dropped_file(id<NSDraggingInfo> sender) {
    NSArray<NSURL*>* urls =
        [sender.draggingPasteboard readObjectsForClasses:@[ [NSURL class] ]
                                                 options:@{
                                                     NSPasteboardURLReadingFileURLsOnlyKey : @YES
                                                 }];
    return urls.firstObject;
}

} // namespace

// The Choose Filter menu asks the view to fill in its recent files as it opens.
@interface CONVOLVER_DIAGNOSTIC_VIEW () <NSMenuDelegate>
// PLUG-45: examplesFolder as a path, empty without one.
- (std::filesystem::path)examplesFolderPath;
@end

@implementation CONVOLVER_DIAGNOSTIC_VIEW {
    ConvolverReportSource report_;
    ConvolverDiagnosticsSource diagnostics_;
    ConvolverFileLoader loader_;
    CONVOLVER_SETTING* bypass_; // The format's bypass (diagnostic_view.h), or nil.
    NSStackView* stack_;        // Everything, top to bottom.
    NSScrollView* scroll_;
    NSScrollView* detailsScroll_;
    NSLayoutConstraint* detailsHeight_;
    NSLayoutConstraint* scrollHeight_;
    NSStackView* audio_;  // The Audio facts' rows, rebuilt when they change.
    NSStackView* output_; // PLUG-10: the Output section, hidden without a meter source.
    OutputMeterReader meterReader_;
    std::optional<OutputMeterContent> metersShown_;
    std::vector<convolver::HostReference> timeShown_; // EDGE-23: in Technical details.
    BOOL resetWanted_;           // Reset Peaks pressed and not yet taken (meterReset).
    NSBox* message_;             // The message, in a box when it is a problem; hidden when empty.
    NSStackView* factsRow_;      // The facts under the name, clear while they are not known.
    NSStackView* chooseRow_;     // Choose Filter and the watch note beside it (PLUG-76).
    NSStackView* filterNoteRow_; // A refused file's note below Choose Filter, hidden when empty.
    NSArray<NSTextField*>* factHeadings_; // Their headings with a tooltip (PLUG-67).
    NSStackView* noteRow_;                // "Note:" and the note, hidden without one.
    NSStackView* mixRow_;                 // Mix's row, whose label dims when Mix has no effect.
    NSStackView* mixNoteRow_;             // The mix note's row, hidden while Mix applies.
    NSUInteger mix_;                      // Mix's index among the settings (NSNotFound: none).
    NSTimer* timer_;
    std::optional<WindowContent> shown_; // What was last shown, so a refresh keeps a selection.
    // The report it was made from (PERF-33): an unchanged report is not
    // made into text or shown again.
    std::optional<convolver::HostReport> read_;
    NSString* logPath_;
    NSUInteger copies_; // ROBUST-14: which press of Copy Diagnostics "Copied" is for.
    CONVOLVER_SETTING_ROWS* settings_; // Gain, Mix and Latency, and what the user does to them.
    ChooseRequests choose_;            // The pending Choose File… request.
    NSOpenPanel* panel_;               // Its dialog, while one is open.
    // Reload: the playing filter's file and the files it was read from
    // (FileWatch in window_model.hpp); timer ticks, for the checks.
    FileWatch watch_;
    unsigned ticks_;
}

- (instancetype)initWithFrame:(NSRect)frame
                       report:(ConvolverReportSource)report
                  diagnostics:(ConvolverDiagnosticsSource)diagnostics
                     settings:(NSArray<CONVOLVER_SETTING*>*)settings
                       bypass:(CONVOLVER_SETTING*)bypass
                       loader:(ConvolverFileLoader)loader {
    // The view's own size: the frame gives only its position.
    self = [super initWithFrame:NSMakeRect(NSMinX(frame), NSMinY(frame), width, 400)];
    if (!self)
        return nil;
    watch_.enable(false); // Start with the first window attachment.
    _pasteboard = [NSPasteboard generalPasteboard];
    report_ = [report copy];
    diagnostics_ = [diagnostics copy];
    loader_ = [loader copy];
    bypass_ = bypass;

    // The stack is pinned at the top left and has the window's width; its
    // own height is the content's, and fit gives the view that height. No
    // bottom constraint, so the frame a host sets never conflicts with it.
    stack_ = stack(@[], NSUserInterfaceLayoutOrientationVertical, 8);
    stack_.edgeInsets = NSEdgeInsetsMake(14, margin, margin, margin);
    [self addSubview:stack_];
    [NSLayoutConstraint activateConstraints:@[
        [stack_.topAnchor constraintEqualToAnchor:self.topAnchor],
        [stack_.leadingAnchor constraintEqualToAnchor:self.leadingAnchor],
        [stack_.widthAnchor constraintEqualToConstant:width]
    ]];

    // Which instance this is, with Bypass at the trailing end of the same
    // line (jrp, 5 November 2026: nothing on the window's bottom edge).
    _titleField = label(small_font(), secondary_text());
    stretches(_titleField);
    _bypassButton = [NSButton checkboxWithTitle:@(words::bypass)
                                         target:self
                                         action:@selector(bypassClicked:)];
    _bypassButton.toolTip = @(bypass_help); // PLUG-73: shared with the Windows window.
    _bypassButton.hidden = bypass_ == nil;
    NSStackView* title_row = stack(@[], NSUserInterfaceLayoutOrientationHorizontal, 8);
    [title_row addView:_titleField inGravity:NSStackViewGravityLeading];
    [title_row addView:_bypassButton inGravity:NSStackViewGravityTrailing];
    fixed_width(title_row, inner);
    [self add:title_row after:6];

    // PLUG-22 (jrp, 6 November 2026): the heading is the filter's file name,
    // with its extension, and beside it the status as a symbol and a word
    // (Active, Bypassed, Load failed...). A long name loses its middle, so
    // the extension stays; its tooltip has all of it.
    NSImageView* document = [[NSImageView alloc] init];
    document.image = [NSImage imageWithSystemSymbolName:@"doc" accessibilityDescription:nil];
    document.contentTintColor = [NSColor secondaryLabelColor];
    document.imageScaling = NSImageScaleProportionallyUpOrDown;
    document.accessibilityElement = NO;
    fixed_width(document, icon);
    [document.heightAnchor constraintEqualToConstant:icon].active = YES;
    _filterNameField = label([NSFont boldSystemFontOfSize:17], [NSColor labelColor]);
    _filterNameField.lineBreakMode = NSLineBreakByTruncatingMiddle;
    _filterNameField.accessibilityLabel = @"Filter";
    [_filterNameField
        setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow
                                 forOrientation:NSLayoutConstraintOrientationHorizontal];
    _statusSymbol = [[NSImageView alloc] init];
    _statusSymbol.translatesAutoresizingMaskIntoConstraints = NO;
    _statusSymbol.imageScaling = NSImageScaleProportionallyUpOrDown;
    _statusSymbol.accessibilityElement = NO; // The status word says it.
    [NSLayoutConstraint activateConstraints:@[
        [_statusSymbol.widthAnchor constraintEqualToConstant:16],
        [_statusSymbol.heightAnchor constraintEqualToConstant:16]
    ]];
    _statusField = label([NSFont systemFontOfSize:[NSFont systemFontSize]
                                           weight:NSFontWeightSemibold],
                         [NSColor labelColor]);
    _statusField.accessibilityLabel = @"Status";
    [_statusField setContentCompressionResistancePriority:NSLayoutPriorityRequired
                                           forOrientation:NSLayoutConstraintOrientationHorizontal];
    NSStackView* badge =
        stack(@[ _statusSymbol, _statusField ], NSUserInterfaceLayoutOrientationHorizontal, 4);
    NSStackView* name_row = stack(@[], NSUserInterfaceLayoutOrientationHorizontal, 6);
    [name_row addView:document inGravity:NSStackViewGravityLeading];
    [name_row addView:_filterNameField inGravity:NSStackViewGravityLeading];
    [name_row addView:badge inGravity:NSStackViewGravityTrailing];
    fixed_width(name_row, inner);
    [self add:name_row after:4];

    // jrp, 7 November 2026: the filter's own facts under its name, as
    // labelled columns (Sample rate, Channels, Length, Speakers) that start
    // at the name's text, rather than a run of values with gaps; the Audio
    // section gives the host's, which need not match. The speaker list, the
    // one long value, comes last and loses its end when it does not fit;
    // its tooltip has all of it.
    NSMutableArray<NSView*>* columns = [NSMutableArray array];
    NSMutableArray<NSTextField*>* values = [NSMutableArray array];
    NSMutableArray<NSTextField*>* headings = [NSMutableArray array];
    NSView* facts_indent = [[NSView alloc] init];
    fixed_width(facts_indent, icon);
    [facts_indent.heightAnchor constraintEqualToConstant:1].active = YES;
    [columns addObject:facts_indent];
    NSString* const speakers = @(words::speakers);
    for (NSString* title in
         @[ @(words::sample_rate), @(words::channels), @(words::length), speakers ]) {
        NSTextField* heading =
            label([NSFont systemFontOfSize:[NSFont smallSystemFontSize] - 1], secondary_text());
        heading.stringValue = title;
        heading.selectable = NO;
        heading.accessibilityElement = NO; // The value carries it.
        // PLUG-52: the filter's, not the host's; set while the facts show
        // (showGlance:).
        if (![title isEqualToString:speakers])
            [headings addObject:heading];
        NSTextField* value =
            label([NSFont monospacedDigitSystemFontOfSize:[NSFont smallSystemFontSize]
                                                   weight:NSFontWeightRegular],
                  [NSColor labelColor]);
        // DIAG-30: spoken as the filter's, not the host's ("Filter sample
        // rate"), since the heading is not read.
        value.accessibilityLabel = [@"Filter " stringByAppendingString:title.lowercaseString];
        NSStackView* column =
            stack(@[ heading, value ], NSUserInterfaceLayoutOrientationVertical, 1);
        if ([title isEqualToString:speakers]) {
            stretches(value);
            stretches(column);
        }
        [columns addObject:column];
        [values addObject:value];
    }
    factsRow_ = stack(columns, NSUserInterfaceLayoutOrientationHorizontal, 22);
    factsRow_.alignment = NSLayoutAttributeTop;
    [factsRow_ setCustomSpacing:6 afterView:facts_indent];
    factsRow_.distribution = NSStackViewDistributionFill;
    fixed_width(factsRow_, inner);
    _glanceValues = values;
    factHeadings_ = headings;
    [self add:factsRow_ after:10];

    // PLUG-50, PLUG-76: Choose Filter directly below the filter facts, aligned
    // with the filter's name, holding every file action (Choose File…, Reload,
    // Auto-Reload While Window Is Open, and recent files). The single-line watch
    // note sits beside it so toggling watching never shifts anything, and the
    // full filename stays available in its tooltip and to assistive technology.
    _chooseButton = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:YES];
    _chooseButton.translatesAutoresizingMaskIntoConstraints = NO;
    [_chooseButton
        addItemWithTitle:@(words::choose_filter)]; // A pull-down's first item is its title.
    _chooseButton.menu.delegate = self;
    _chooseButton.menu.autoenablesItems = NO; // refresh and updateFilterMenu enable each item.
    // A chosen item does not tick itself: only Auto-Reload While Window Is Open
    // has a tick, which watchToggled: sets.
    static_cast<NSPopUpButtonCell*>(_chooseButton.cell).altersStateOfSelectedItem = NO;
    _chooseButton.accessibilityLabel = @(words::choose_filter);
    _chooseButton.toolTip = ns(choose_help(false)); // The whole pull-down opens the menu.
    [_chooseButton setContentHuggingPriority:NSLayoutPriorityRequired
                              forOrientation:NSLayoutConstraintOrientationHorizontal];
    [_chooseButton setContentCompressionResistancePriority:NSLayoutPriorityRequired
                                            forOrientation:NSLayoutConstraintOrientationHorizontal];
    NSMenuItem* choose = [_chooseButton.menu addItemWithTitle:@(words::choose_file)
                                                       action:@selector(chooseFilter:)
                                                keyEquivalent:@""];
    choose.target = self;
    // PLUG-45: the examples, a submenu filled as the menu opens.
    _tryItem = [_chooseButton.menu addItemWithTitle:@(words::try_an_example)
                                             action:nil
                                      keyEquivalent:@""];
    NSString* bundle = [NSBundle bundleForClass:[self class]].bundlePath;
    if (bundle.length > 0) {
        const auto examples = mac_examples_folder(bundle.fileSystemRepresentation);
        if (!examples.empty())
            _examplesFolder = @(examples.c_str());
    }
    _reloadItem = [_chooseButton.menu addItemWithTitle:@"Reload"
                                                action:@selector(reloadFilter:)
                                         keyEquivalent:@""];
    _reloadItem.target = self;
    _reloadItem.toolTip = @(reload_help);
    _watchItem = [_chooseButton.menu addItemWithTitle:@(words::auto_reload)
                                               action:@selector(watchToggled:)
                                        keyEquivalent:@""];
    _watchItem.target = self;
    _watchItem.state = NSControlStateValueOn;
    _watchItem.toolTip = @(watch_help);
    _watchNoteField = label(small_font(), secondary_text());
    _watchNoteField.lineBreakMode = NSLineBreakByTruncatingMiddle;
    _watchNoteField.usesSingleLineMode = YES;
    _watchNoteField.maximumNumberOfLines = 1;
    _watchNoteField.accessibilityElement = NO;
    [_watchNoteField
        setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow
                                 forOrientation:NSLayoutConstraintOrientationHorizontal];
    stretches(_watchNoteField);
    if (loader_) {
        NSView* choose_indent = [[NSView alloc] init];
        fixed_width(choose_indent, icon);
        [choose_indent.heightAnchor constraintEqualToConstant:1].active = YES;
        chooseRow_ = stack(@[ choose_indent, _chooseButton, _watchNoteField ],
                           NSUserInterfaceLayoutOrientationHorizontal, 10);
        [chooseRow_ setCustomSpacing:6 afterView:choose_indent];
        chooseRow_.alignment = NSLayoutAttributeCenterY;
        chooseRow_.distribution = NSStackViewDistributionFill;
        fixed_width(chooseRow_, inner);
        [self add:chooseRow_ after:12];
        [self registerForDraggedTypes:@[ NSPasteboardTypeFileURL ]];
    }
    [self updateFilterMenu];

    // PLUG-76: a refused file's note immediately below Choose Filter, aligned
    // with the filter's name and hidden when empty.
    _filterNoteField = wrapping(body_font(), [NSColor labelColor], inner - icon - 6);
    NSView* note_indent = [[NSView alloc] init];
    fixed_width(note_indent, icon);
    [note_indent.heightAnchor constraintEqualToConstant:1].active = YES;
    filterNoteRow_ =
        stack(@[ note_indent, _filterNoteField ], NSUserInterfaceLayoutOrientationHorizontal, 6);
    filterNoteRow_.hidden = YES;
    [self add:filterNoteRow_ after:8];

    // DIAG-2's message: the problem, what plays, its cause and fix, and a
    // note. A problem sits in a box tinted with the status colour; a plain
    // notice sits in the same place. PLUG-76: hidden when there is nothing to
    // say, and collapses on recovery; scrolls past most_text.
    scroll_ = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, text_width, 40)];
    scroll_.hasVerticalScroller = YES;
    scroll_.autohidesScrollers = YES;
    scroll_.borderType = NSNoBorder;
    scroll_.drawsBackground = NO;
    fixed_width(scroll_, text_width);
    scrollHeight_ = [scroll_.heightAnchor constraintEqualToConstant:40];
    scrollHeight_.active = YES;
    _explanationView = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, text_width, 40)];
    _explanationView.editable = NO;
    _explanationView.selectable = YES;
    _explanationView.richText = NO;
    _explanationView.font = body_font();
    _explanationView.textColor = [NSColor labelColor];
    _explanationView.drawsBackground = NO;
    _explanationView.textContainerInset = NSZeroSize;
    _explanationView.textContainer.lineFragmentPadding = 0;
    // Apple's recipe for a text view in a scroll view.
    _explanationView.minSize = NSMakeSize(0, 0);
    _explanationView.maxSize = NSMakeSize(CGFLOAT_MAX, CGFLOAT_MAX);
    _explanationView.autoresizingMask = NSViewWidthSizable;
    _explanationView.verticallyResizable = YES;
    _explanationView.horizontallyResizable = NO;
    _explanationView.textContainer.containerSize = NSMakeSize(text_width, CGFLOAT_MAX);
    _explanationView.textContainer.widthTracksTextView = YES;
    _explanationView.accessibilityLabel = @(words::status_details); // DIAG-30
    // A file dropped on the text goes to the window, not into the text.
    [_explanationView unregisterDraggedTypes];
    scroll_.documentView = _explanationView;

    // Then the note, in the small secondary font. The fix's button is not
    // repeated here: the window's own Choose Filter or Copy Diagnostics is
    // highlighted instead (showAction:; jrp, 7 November 2026: "why do we
    // have two buttons that seem to do the same thing").
    NSTextField* note_label = label(small_font(), secondary_text());
    note_label.stringValue = @"Note:";
    note_label.alignment = NSTextAlignmentRight;
    note_label.selectable = NO;
    note_label.accessibilityElement = NO; // DIAG-30: the note's own label says it.
    fixed_width(note_label, form_label);
    _noteField = wrapping(small_font(), secondary_text(), text_width - form_label - form_gap);
    _noteField.accessibilityLabel = @"Note";
    stretches(_noteField);
    noteRow_ =
        stack(@[ note_label, _noteField ], NSUserInterfaceLayoutOrientationHorizontal, form_gap);
    noteRow_.alignment = NSLayoutAttributeFirstBaseline;
    noteRow_.distribution = NSStackViewDistributionFill;
    noteRow_.hidden = YES;
    fixed_width(noteRow_, text_width);
    NSStackView* message =
        stack(@[ scroll_, noteRow_ ], NSUserInterfaceLayoutOrientationVertical, message_spacing);
    message.edgeInsets = NSEdgeInsetsMake(padding, padding, padding, padding);
    message_ = [[NSBox alloc] init];
    message_.boxType = NSBoxCustom;
    message_.titlePosition = NSNoTitle;
    message_.cornerRadius = 6;
    message_.contentViewMargins = NSZeroSize;
    message_.translatesAutoresizingMaskIntoConstraints = NO;
    message_.hidden = YES;
    [message_.contentView addSubview:message];
    [NSLayoutConstraint activateConstraints:@[
        [message.topAnchor constraintEqualToAnchor:message_.contentView.topAnchor],
        [message.bottomAnchor constraintEqualToAnchor:message_.contentView.bottomAnchor],
        [message.leadingAnchor constraintEqualToAnchor:message_.contentView.leadingAnchor],
        [message.trailingAnchor constraintEqualToAnchor:message_.contentView.trailingAnchor]
    ]];
    fixed_width(message_, inner);
    [self add:message_ after:12];
    if (settings.count)
        [self add:separator() after:12];

    // The settings (setting_rows.h), each a row of the form.
    __weak CONVOLVER_DIAGNOSTIC_VIEW* weakSelf = self;
    settings_ = [[CONVOLVER_SETTING_ROWS alloc] initWithSettings:settings
                                                          chosen:^{
                                                            [weakSelf refresh];
                                                          }];
    mix_ = NSNotFound;
    _mixNoteField = wrapping(small_font(), secondary_text(), layout::form_content);
    for (NSUInteger i = 0; i < settings_.rows.count; ++i) {
        if ([settings_ joinsRowBefore:i])
            continue; // PLUG-50: Gain mode, already in the Gain row.
        NSStackView* row = [self formRow:settings[i].name content:settings_.rows[i]];
        [self add:row after:12];
        if (settings[i].kind == ConvolverSettingKind::mix) {
            // PLUG-23: with no dry signal, a note under Mix says why it has
            // no effect.
            mix_ = i;
            mixRow_ = row;
            mixNoteRow_ = [self formRow:@"" content:_mixNoteField];
            mixNoteRow_.hidden = YES;
            // PLUG-77: 12 pt after Mix while the note is hidden; showMixNote:
            // tightens it to 4 pt only when the note is shown.
            [stack_ setCustomSpacing:12 afterView:row];
            [self add:mixNoteRow_ after:12];
        }
    }
    _settingSliders = settings_.sliders;
    _settingMenus = settings_.menus;
    _settingValues = settings_.values;
    [stack_ setCustomSpacing:14 afterView:stack_.arrangedSubviews.lastObject];
    [self add:separator() after:12];

    // The Audio facts: what plays, in plain words, always shown.
    NSTextField* heading = label([NSFont systemFontOfSize:[NSFont systemFontSize]
                                                   weight:NSFontWeightSemibold],
                                 [NSColor labelColor]);
    heading.stringValue = @(words::host_and_signal); // DIAG-28
    heading.selectable = NO;
    [self add:heading after:4];
    audio_ = stack(@[], NSUserInterfaceLayoutOrientationVertical, 3);
    fixed_width(audio_, inner);
    [self add:audio_ after:12];
    _audioLabels = @[];
    _audioValues = @[];

    // PLUG-10: what the outputs actually played, under the Audio facts:
    // the heading with Reset Peaks at its end, the summary, the advice when
    // samples went over full scale, and a line for each output.
    NSTextField* output_heading = label([NSFont systemFontOfSize:[NSFont systemFontSize]
                                                          weight:NSFontWeightSemibold],
                                        [NSColor labelColor]);
    output_heading.stringValue = @(words::output);
    output_heading.selectable = NO;
    _resetPeaksButton = [NSButton buttonWithTitle:@(words::reset_peaks)
                                           target:self
                                           action:@selector(resetPeaks:)];
    _resetPeaksButton.controlSize = NSControlSizeSmall;
    _resetPeaksButton.font = small_font();
    NSStackView* output_title = stack(@[], NSUserInterfaceLayoutOrientationHorizontal, 8);
    [output_title addView:output_heading inGravity:NSStackViewGravityLeading];
    [output_title addView:_resetPeaksButton inGravity:NSStackViewGravityTrailing];
    output_title.alignment = NSLayoutAttributeCenterY;
    fixed_width(output_title, inner);
    _outputSummaryField = wrapping(body_font(), [NSColor labelColor], inner);
    _outputSummaryField.accessibilityLabel = @(words::output);
    _outputAdviceField = wrapping(small_font(), [NSColor systemRedColor], inner);
    _outputAdviceField.hidden = YES;
    _outputRowsField = wrapping(small_font(), [NSColor labelColor], inner);
    _outputRowsField.allowsEditingTextAttributes = YES; // Keeps the colours when selected.
    _outputRowsField.accessibilityLabel = @"Output levels";
    output_ = stack(@[ output_title, _outputSummaryField, _outputAdviceField, _outputRowsField ],
                    NSUserInterfaceLayoutOrientationVertical, 4);
    output_.alignment = NSLayoutAttributeLeading;
    fixed_width(output_, inner);
    output_.hidden = YES;
    [self add:output_ after:12];

    // Reference material for problem reports, folded away and smaller.
    _referenceButton = [[NSButton alloc] initWithFrame:NSZeroRect];
    _referenceButton.bezelStyle = NSBezelStyleDisclosure;
    [_referenceButton setButtonType:NSButtonTypePushOnPushOff];
    _referenceButton.title = @"";
    _referenceButton.target = self;
    _referenceButton.action = @selector(referenceToggled:);
    _referenceButton.accessibilityLabel = @(words::technical_details);
    NSTextField* caption = label(small_font(), secondary_text());
    caption.stringValue = @(words::technical_details);
    caption.selectable = NO;
    [caption setAccessibilityElement:NO]; // The disclosure already has this name.
    // Copy Diagnostics and Show Log on the same row as the section they
    // belong with, Show Log rightmost, rather than in a bar along the bottom.
    _diagnosticsButton = [NSButton buttonWithTitle:@(words::copy_diagnostics)
                                            target:self
                                            action:@selector(putDiagnosticsOnPasteboard:)];
    _diagnosticsButton.toolTip = @(diagnostics_help);
    _logButton = [NSButton buttonWithTitle:@"Show Log in Finder"
                                    target:self
                                    action:@selector(showLog:)];
    _logButton.toolTip = ns(log_help("the Finder"));
    NSStackView* disclosure = stack(@[], NSUserInterfaceLayoutOrientationHorizontal, 4);
    [disclosure addView:_referenceButton inGravity:NSStackViewGravityLeading];
    [disclosure addView:caption inGravity:NSStackViewGravityLeading];
    [disclosure addView:_diagnosticsButton inGravity:NSStackViewGravityTrailing];
    [disclosure addView:_logButton inGravity:NSStackViewGravityTrailing];
    [disclosure setCustomSpacing:12 afterView:_diagnosticsButton];
    fixed_width(disclosure, inner);
    [self add:disclosure after:8];
    detailsScroll_ = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, inner, 40)];
    detailsScroll_.hasVerticalScroller = YES;
    detailsScroll_.autohidesScrollers = YES;
    detailsScroll_.drawsBackground = NO;
    detailsScroll_.hidden = YES;
    fixed_width(detailsScroll_, inner);
    detailsHeight_ = [detailsScroll_.heightAnchor constraintEqualToConstant:40];
    detailsHeight_.active = YES;
    // Reserve room even when the system uses always-visible scrollbars.
    const CGFloat detailsWidth =
        inner - [NSScroller scrollerWidthForControlSize:NSControlSizeRegular
                                          scrollerStyle:NSScrollerStyleLegacy];
    _referenceField = wrapping(small_font(), secondary_text(), detailsWidth);
    _referenceField.allowsEditingTextAttributes = YES; // Keeps the tab stops when selected.
    _referenceField.hidden = YES;
    _referenceField.accessibilityLabel = @(words::technical_details); // DIAG-28: as its disclosure.
    _referenceField.translatesAutoresizingMaskIntoConstraints = YES;
    detailsScroll_.documentView = _referenceField;
    [self add:detailsScroll_ after:0];

    [self refresh];
    return self;
}

// Adds `view` under the others, with `space` points before the next.
- (void)add:(NSView*)view after:(CGFloat)space {
    [stack_ addArrangedSubview:view];
    [stack_ setCustomSpacing:space afterView:view];
}

// A row of the form: "Name:" right-aligned, then `content` across the rest.
- (NSStackView*)formRow:(NSString*)name content:(NSView*)content {
    NSTextField* title = label(body_font(), [NSColor labelColor]);
    title.stringValue = name.length ? [name stringByAppendingString:@":"] : @"";
    title.alignment = NSTextAlignmentRight;
    title.selectable = NO;
    fixed_width(title, form_label);
    stretches(content);
    NSStackView* row =
        stack(@[ title, content ], NSUserInterfaceLayoutOrientationHorizontal, form_gap);
    row.distribution = NSStackViewDistributionFill;
    fixed_width(row, inner);
    return row;
}

// Fits the height to the content. The message grows to its text and note up
// to most_text, then the text scrolls, and collapses when hidden (PLUG-76).
// Hosts that follow the view's size resize the window.
- (void)fit {
    if (chooseRow_)
        [stack_ setCustomSpacing:(!filterNoteRow_.hidden || !message_.hidden) ? 8 : 12
                       afterView:chooseRow_];
    [stack_ setCustomSpacing:!message_.hidden ? 8 : 12 afterView:filterNoteRow_];
    if (!message_.hidden) {
        CGFloat text = 0;
        if (!scroll_.hidden) {
            NSLayoutManager* layout = _explanationView.layoutManager;
            [layout ensureLayoutForTextContainer:_explanationView.textContainer];
            text = ceil(NSHeight([layout usedRectForTextContainer:_explanationView.textContainer]));
        }
        const CGFloat note = noteRow_.hidden ? 0
                                             : ceil(noteRow_.fittingSize.height) +
                                                   (scroll_.hidden ? 0 : message_spacing);
        const CGFloat slot = message_height(text + note, most_text);
        scrollHeight_.constant = scroll_.hidden ? 0 : std::max(slot - note, CGFloat{17});
    }
    if (!detailsScroll_.hidden) {
        const CGFloat wide = _referenceField.preferredMaxLayoutWidth;
        const auto size =
            [_referenceField.cell cellSizeForBounds:NSMakeRect(0, 0, wide, CGFLOAT_MAX)];
        const CGFloat height = std::max(CGFloat{20}, ceil(size.height));
        [_referenceField setFrameSize:NSMakeSize(wide, height)];
        detailsHeight_.constant = std::min(height, most_text);
    }
    [stack_ layoutSubtreeIfNeeded];
    [self setFrameSize:NSMakeSize(width, ceil(stack_.fittingSize.height))];
    [self layoutSubtreeIfNeeded];
}

- (BOOL)isFlipped {
    return YES; // Laid out from the top.
}

- (void)dealloc {
    [timer_ invalidate];
    [panel_ cancel:nil];
    // Release the rows before NSView releases their controls, so nothing a
    // control does while it goes reaches them (their target is weak).
    settings_ = nil;
}

// Forgets a pending Choose File… request and closes its dialog.
- (void)stopChoosing {
    choose_.stop();
    NSOpenPanel* panel = panel_;
    panel_ = nil;
    [panel cancel:nil];
}

// The window closing need not remove the view, so what moving to another
// window ends ends here too (ROBUST-18: a drag cut short by the host closing
// the window ends its edit, so the host's automation is not left touched).
- (void)windowWillClose:(NSNotification*)notification {
    watch_.enable(false);
    [timer_ invalidate];
    timer_ = nil;
    static_cast<void>(notification);
    [self stopChoosing];
    [settings_ endGesture];
    [settings_ dropAllTyping]; // ROBUST-21, as the Windows view drops it.
}

// The timer runs while the view is in a window and reads only while that
// window is on screen (refreshIfShown): the host may dispose of the unit once
// it has closed the window, which need not remove the view.
- (void)viewDidMoveToWindow {
    [super viewDidMoveToWindow];
    watch_.enable(false);
    [timer_ invalidate];
    timer_ = nil;
    // A file chosen for another window, or none, is not loaded, and a drag
    // the window no longer sees ends its edit.
    [self stopChoosing];
    [settings_ endGesture];
    [settings_ dropAllTyping];
    NSNotificationCenter* center = [NSNotificationCenter defaultCenter];
    [center removeObserver:self name:NSWindowWillCloseNotification object:nil];
    [center removeObserver:self name:NSWindowDidChangeOcclusionStateNotification object:nil];
    if (!self.window)
        return;
    [[NSNotificationCenter defaultCenter] addObserver:self
                                             selector:@selector(windowWillClose:)
                                                 name:NSWindowWillCloseNotification
                                               object:self.window];
    [center addObserver:self
               selector:@selector(windowVisibilityChanged:)
                   name:NSWindowDidChangeOcclusionStateNotification
                 object:self.window];
    [self startWatching];
    [self refresh];
    [self fit];
}

- (void)windowVisibilityChanged:(NSNotification*)notification {
    // A host can order the same retained window back on screen without
    // reattaching its view. Never query a closed unit on a hide notification.
    if (!timer_ && notification.object == self.window && [self shown])
        [self startWatching];
}

// Sizing an unattached view needs the Reload title and watch note. Leave
// the files for attachment so the first scan uses the loader's stamps.
- (void)followFilter:(const WindowContent&)c {
    if (!timer_)
        watch_.follow(c.filter_path, {}, 0, {}, [self examplesFolderPath]);
    else
        watch_.follow(c.filter_path, c.filter_files, c.filter_request, c.filter_stamps,
                      [self examplesFolderPath]);
}

- (void)startWatching {
    watch_.enable(_watchItem.state == NSControlStateValueOn);
    __weak CONVOLVER_DIAGNOSTIC_VIEW* weakSelf = self;
    timer_ = [NSTimer timerWithTimeInterval:refresh_interval
                                    repeats:YES
                                      block:^(NSTimer* timer) {
                                        static_cast<void>(timer);
                                        [weakSelf tick];
                                      }];
    if (shown_)
        [self followFilter:*shown_]; // An unchanged report skips show: on attachment.
    // PERF-33: a tenth of the interval, as Apple suggests, so macOS can wake
    // for this timer together with others.
    timer_.tolerance = refresh_interval / 10;
    [[NSRunLoop mainRunLoop] addTimer:timer_ forMode:NSRunLoopCommonModes];
}

- (BOOL)shown {
    NSWindow* window = self.window;
    return window.visible && (window.occlusionState & NSWindowOcclusionStateVisible);
}

// The report while the window is on screen; the files once a second while
// it is open, even behind another window, since the program that changes
// them is then in front.
- (void)tick {
    [self refreshIfShown];
    if (++ticks_ % ticks_per_check == 0 && self.window.visible)
        [self checkForChanges];
}

- (BOOL)refreshIfShown {
    if (![self shown])
        return NO;
    [self refresh];
    return YES;
}

- (void)resetSetting:(NSUInteger)i {
    [settings_ resetSetting:i];
}

// Rebuilds the Audio rows from the report's facts.
- (void)showAudio:(const std::vector<convolver::HostFact>&)facts {
    for (NSView* row in [audio_.arrangedSubviews copy]) {
        [audio_ removeArrangedSubview:row];
        [row removeFromSuperview];
    }
    NSMutableArray<NSTextField*>* labels = [NSMutableArray array];
    NSMutableArray<NSTextField*>* values = [NSMutableArray array];
    for (const auto& fact : facts) {
        NSString* help = ns(fact.help);
        NSTextField* name = label(body_font(), secondary_text());
        name.stringValue = ns(fact.label);
        name.toolTip = help;
        name.selectable = NO;
        name.accessibilityElement = NO; // DIAG-30: the value carries the label.
        fixed_width(name, fact_label);
        NSTextField* value = wrapping(body_font(), [NSColor labelColor], inner - fact_label - 10);
        value.allowsEditingTextAttributes = YES; // Keeps the note's colour when selected.
        value.attributedStringValue = fact_text(ns(fact.value), ns(fact.note), fact.problem);
        value.toolTip = help;
        value.accessibilityLabel = ns(fact.label);
        stretches(value);
        NSStackView* row = stack(@[ name, value ], NSUserInterfaceLayoutOrientationHorizontal, 10);
        row.alignment = NSLayoutAttributeFirstBaseline;
        row.distribution = NSStackViewDistributionFill;
        fixed_width(row, inner);
        [audio_ addArrangedSubview:row];
        [labels addObject:name];
        [values addObject:value];
    }
    _audioLabels = labels;
    _audioValues = values;
}

- (void)refresh {
    // What to show comes from the shared model (portable/window_model.hpp),
    // so every system's window shows the same for the same report. PERF-33:
    // an open window reads the report every half second, and it seldom
    // changes; an unchanged one formats no text and sets none of the
    // controls the report fills. The settings and Bypass are read every
    // time, since the host changes them (automation, its own controls)
    // without changing the report.
    std::optional<convolver::HostReport> report =
        report_ ? report_() : std::optional<convolver::HostReport>();
    std::optional<WindowContent> changed;
    if (!shown_ || report != read_) {
        // PLUG-94: the note names Try an Example only when the menu lists it.
        changed = window_content(report ? &*report : nullptr, loader_ != nil,
                                 !try_entries([self examplesFolderPath]).empty());
    }
    // The settings first, so the Mix note is in place when the window fits.
    [self readSettings:changed ? *changed : *shown_];
    if (changed) {
        [self show:*changed];
        // Retry the report if formatting or updating the watch failed.
        read_ = std::move(report);
    }
    // PLUG-10: the meters change while audio plays, so they are read every time.
    [self showMeters];
}

// PLUG-10: the Output section from the meters as they are now; the window
// fits again only when the section's fitting height changes.
- (void)showMeters {
    // Reset Peaks the plug-in could not take yet: asked again.
    if (resetWanted_)
        resetWanted_ = _meterReset && !_meterReset();
    const BOOL hidden = _meterSource == nil;
    const BOOL was_hidden = output_.hidden;
    output_.hidden = hidden;
    if (hidden) {
        metersShown_.reset();
        [self showTime:std::vector<convolver::HostReference>()]; // EDGE-23: none without meters.
        if (!was_hidden)
            [self fit];
        return;
    }
    const auto c = meterReader_.read(_meterSource());
    // EDGE-23: before the check below, so figures held back while text was
    // selected are shown once it is not, even if playback has stopped.
    [self showTime:c.processing_time];
    if (metersShown_ && *metersShown_ == c)
        return;
    // Fitted again only when the section now needs another height (more
    // rows, advice shown or gone, or a summary that wraps differently).
    const CGFloat before = was_hidden ? -1 : ceil(output_.fittingSize.height);
    metersShown_ = c;
    // Samples over full scale: a warning sign before the summary, which
    // says how many in words too.
    _outputSummaryField.stringValue =
        c.over ? [@"⚠︎ " stringByAppendingString:ns(c.summary)] : ns(c.summary);
    _outputSummaryField.textColor = c.over ? [NSColor systemRedColor] : [NSColor labelColor];
    _outputSummaryField.toolTip = ns(c.help);
    _outputAdviceField.stringValue = ns(c.advice);
    _outputAdviceField.hidden = c.advice.empty();
    _outputRowsField.attributedStringValue = meter_rows_text(c.rows);
    _outputRowsField.hidden = c.rows.empty();
    _outputRowsField.toolTip = ns(c.help);
    _resetPeaksButton.enabled = c.available && _meterReset != nil;
    _resetPeaksButton.toolTip =
        @"Starts the peaks and the counts of samples over full scale afresh.";
    if (ceil(output_.fittingSize.height) != before)
        [self fit];
}

// EDGE-23: the Processing time lines in Technical details, which the meter
// reader changes at most every processing_time_ms. Remembered as shown
// (timeShown_), not as read: while the reader has text selected there they
// wait, as a new text would drop the selection, and are tried again at the
// next refresh. Otherwise the details keep the place the reader scrolled to
// (only a new report or opening them shows the first line, showFirstDetail).
- (void)showTime:(const std::vector<convolver::HostReference>&)lines {
    if (lines == timeShown_)
        return;
    if (NSText* editor = _referenceField.currentEditor; editor && editor.selectedRange.length > 0)
        return;
    timeShown_ = lines;
    [self keepingDetailsPlace:^{
      [self showDetails];
      if (!self->detailsScroll_.hidden)
          [self fit];
    }];
}

// EDGE-23: makes `change` to Technical details, then scrolls them back to
// the same distance from their top.
- (void)keepingDetailsPlace:(void (^)(void))change {
    NSClipView* clip = detailsScroll_.contentView;
    const BOOL flipped = clip.isFlipped; // As the field, its document view.
    const CGFloat fromTop =
        flipped ? NSMinY(clip.bounds) : NSHeight(_referenceField.frame) - NSMaxY(clip.bounds);
    change();
    const CGFloat y =
        flipped ? fromTop : NSHeight(_referenceField.frame) - NSHeight(clip.bounds) - fromTop;
    const NSRect wanted =
        NSMakeRect(NSMinX(clip.bounds), y, NSWidth(clip.bounds), NSHeight(clip.bounds));
    [clip scrollToPoint:[clip constrainBoundsRect:wanted].origin];
    [detailsScroll_ reflectScrolledClipView:clip];
}

// Technical details: the report's reference lines and the Processing time
// lines shown (EDGE-23).
- (void)showDetails {
    if (!shown_)
        return;
    _referenceField.attributedStringValue =
        reference_text(technical_details(shown_->reference, timeShown_));
}

- (void)resetPeaks:(id)sender {
    static_cast<void>(sender);
    resetWanted_ = _meterReset != nil;
    [self showMeters];
}

// The Gain, Mix and Latency rows and Bypass, as the host has them now.
- (void)readSettings:(const WindowContent&)c {
    // The Latency row shows the time a choice adds at the host's rate, and
    // whether the chosen Latency is in use yet; the Gain row, the gain
    // Estimated or Clip-safe plays (PLUG-50).
    [settings_ readWithSampleRate:c.sample_rate
                     latencyWaits:c.latency_waits
                 latencyNextStart:c.latency_next_start
                         gainNote:ns(c.gain_note)
                       gainPlayed:ns(c.gain_played)
                     gainPlayedDb:c.gain_played_db.value_or(NAN)];
    [self readBypass];
    // Reading the settings enables every control again.
    [self showMixNote:ns(c.mix_note)];
}

// Shows a report's content: the heading and Status, then, when anything
// else differs from what is shown, the message, the facts and the rest.
- (void)show:(const WindowContent&)c {
    _titleField.stringValue = ns(c.title);
    _statusField.stringValue = ns(c.status_name);
    // PLUG-52 (jrp's look at the window, 26 November 2026): the word in
    // the label colour, which reads at any tone; the symbol carries the colour.
    _statusField.textColor = [NSColor labelColor];
    _statusField.toolTip = c.status_help.empty() ? nil : ns(c.status_help); // PLUG-52.
    _bypassButton.toolTip = ns(c.bypass_help);               // DIAG-17: what bypass plays now.
    _bypassButton.accessibilityHelp = _bypassButton.toolTip; // DIAG-30: and for VoiceOver.
    NSString* symbol = status_symbol(c.symbol);
    _statusSymbol.image =
        symbol ? [NSImage imageWithSystemSymbolName:symbol accessibilityDescription:nil] : nil;
    _statusSymbol.contentTintColor =
        coloured(c.tone) ? status_colour(c.tone) : [NSColor secondaryLabelColor];
    logPath_ = c.log_path.empty() ? nil : ns(c.log_path);
    _logButton.enabled = logPath_.length > 0;
    [self followFilter:c];
    // Reload names the file it reads again ("Reload room.cfg").
    const BOOL reloadable = !watch_.path().empty();
    NSString* reload = ns(reload_title(watch_.path()));
    if (![_reloadItem.title isEqualToString:reload])
        _reloadItem.title = reload;
    _reloadItem.enabled = reloadable;
    _watchItem.enabled = reloadable;
    [self showWatchNote];
    const BOOL noted = [self showFilterNote:c.filter_note];
    if (shown_ && *shown_ == c) {
        if (noted)
            [self fit];
        return;
    }
    if (!shown_ || shown_->audio != c.audio)
        [self showAudio:c.audio];
    const bool newDetails = !shown_ || shown_->reference != c.reference;
    shown_ = c;
    [_explanationView.textStorage
        setAttributedString:message_text(ns(c.problem), ns(c.plays), ns(c.cause), ns(c.fix))];
    [self showAction:c.action];
    _noteField.stringValue = ns(c.note);
    noteRow_.hidden = c.note.empty();
    [self showMessage:c];
    _filterNameField.stringValue = ns(c.filter_name);
    _filterNameField.toolTip = c.filter_name.empty() ? nil : ns(c.filter_name);
    [self showGlance:c];
    if (newDetails)
        [self showDetails];
    [self fit];
    if (newDetails && !detailsScroll_.hidden)
        [self showFirstDetail];
    // A message longer than the slot scrolls: show that there is more.
    if (!message_.hidden && !scroll_.hidden &&
        NSHeight(_explanationView.frame) > scrollHeight_.constant + 1)
        [scroll_ flashScrollers];
}

// PLUG-76: beside Choose Filter while Auto-Reload While Window Is Open is on,
// the single-line watch note ("Reloads when room.cfg changes."), with the
// full text in its tooltip and accessibility label.
- (void)showWatchNote {
    NSString* shown =
        ns(watch_note(watch_.path(), loader_ && _watchItem.state == NSControlStateValueOn));
    if ([_watchNoteField.stringValue isEqualToString:shown])
        return;
    _watchNoteField.stringValue = shown;
    _watchNoteField.toolTip = shown.length ? shown : nil;
    // DIAG-30: VoiceOver reads its whole text once (the value); a label the
    // same as the value was read twice.
    _watchNoteField.accessibilityElement = shown.length > 0;
}

// PLUG-76: below Choose Filter, a refused file's note ("Could not load “broken.wav”."), hidden when
// empty. Whether the visibility or text changed.
- (BOOL)showFilterNote:(const std::string&)refused {
    NSString* shown = ns(refused);
    const BOOL hidden = shown.length == 0;
    if ([_filterNoteField.stringValue isEqualToString:shown] && filterNoteRow_.hidden == hidden)
        return NO;
    // Keep the words in the accessible string. Emphasise each role, not
    // the file name, even when a long name wraps onto another line: “Could
    // not load” in red, as is the box below, and “Still playing” in the
    // ordinary text colour, as status words are, so that it stays readable
    // in Light mode (system green is about 2.2:1 on white). A refusal with
    // no name (“Could not load the requested filter.”) has its role
    // emphasised too.
    NSMutableAttributedString* note = [[NSMutableAttributedString alloc]
        initWithString:shown
            attributes:@{
                NSFontAttributeName : body_font(),
                NSForegroundColorAttributeName : [NSColor labelColor]
            }];
    NSFont* strong = [NSFont systemFontOfSize:[NSFont systemFontSize] weight:NSFontWeightSemibold];
    NSUInteger start = 0;
    for (NSString* line in [shown componentsSeparatedByString:@"\n"]) {
        NSUInteger role = [line rangeOfString:@" “"].location;
        if (role == NSNotFound && start == 0 && [line hasPrefix:@"Could not load "])
            role = @"Could not load".length;
        if (role != NSNotFound) {
            NSColor* colour = start == 0 ? [NSColor systemRedColor] : [NSColor labelColor];
            [note addAttributes:@{
                NSFontAttributeName : strong,
                NSForegroundColorAttributeName : colour
            }
                          range:NSMakeRange(start, role)];
        }
        if (start != 0)
            break; // The optional third line names the list.
        start += line.length + 1;
    }
    _filterNoteField.attributedStringValue = note;
    _filterNoteField.toolTip = hidden ? nil : shown;
    filterNoteRow_.hidden = hidden;
    return YES;
}

// PLUG-23: Mix has no effect without a dry signal: its label and controls
// dim and the note under it says why (the mockup's Wider input state).
- (void)showMixNote:(NSString*)mixNote {
    if (mix_ == NSNotFound)
        return;
    const BOOL applies = mixNote.length == 0;
    if (![_mixNoteField.stringValue isEqualToString:mixNote] || mixNoteRow_.hidden != applies) {
        _mixNoteField.stringValue = mixNote;
        mixNoteRow_.hidden = applies;
        [stack_ setCustomSpacing:applies ? 12 : 4 afterView:mixRow_]; // PLUG-77.
    }
    for (NSSlider* slider in settings_.sliders)
        if ([slider isDescendantOf:settings_.rows[mix_]])
            slider.enabled = applies;
    settings_.values[mix_].enabled = applies;
    NSTextField* title = mixRow_.arrangedSubviews.firstObject; // __kindof NSView*
    title.textColor = applies ? [NSColor labelColor] : [NSColor secondaryLabelColor];
}

// The facts under the name: the filter's own rate, channels, length and
// the speakers its outputs are labelled for (jrp, 7 November 2026), which
// the Audio section's host values need not match. Shown while a filter is
// loaded, and clear but in place otherwise, so nothing under it moves
// (PLUG-52); the speakers column only when the filter names them.
- (void)showGlance:(const WindowContent&)c {
    NSString* speakers = ns(c.filter_speakers);
    factsRow_.alphaValue = c.facts_shown ? 1 : 0;
    // PLUG-67 (jrp's first-pass review of 0.18.27 to 0.18.34): a clear view
    // still shows its tooltip, so the headings' go while the facts are
    // clear, or hovering over the blank space explained facts not shown.
    for (NSTextField* heading in factHeadings_)
        heading.toolTip = c.facts_shown ? @(facts_help) : nil;
    for (NSTextField* value in _glanceValues)
        value.accessibilityElement = c.facts_shown;
    _glanceValues[0].stringValue = ns(c.filter_rate);
    _glanceValues[1].stringValue = ns(c.filter_channels);
    _glanceValues[2].stringValue = ns(c.filter_length);
    _glanceValues[2].toolTip = c.filter_taps.empty() ? nil : ns(c.filter_taps);
    _glanceValues[3].stringValue = speakers;
    _glanceValues[3].toolTip = speakers.length ? speakers : nil;
    // Clear, not hidden: hidden, its share of the row went between the other
    // columns (jrp's REAPER screenshot, 26 November 2026, PLUG-52).
    _glanceValues[3].superview.alphaValue = speakers.length ? 1 : 0;
    _glanceValues[3].accessibilityElement = c.facts_shown && speakers.length > 0;
}

// The message below Choose Filter: in a box tinted with the status colour
// when it states a problem, plain text in the same place for a notice, and
// hidden when there is nothing to say (PLUG-76).
- (void)showMessage:(const WindowContent&)c {
    const BOOL shown = c.message_shown();
    message_.hidden = !shown;
    scroll_.hidden = _explanationView.string.length == 0;
    const BOOL boxed = c.boxed();
    NSColor* tint = coloured(c.message_tone()) ? status_colour(c.message_tone())
                                               : [NSColor secondaryLabelColor];
    // PLUG-67: tints that follow Light and Dark while the box shows.
    message_.fillColor = boxed ? with_alpha(tint, 0.08) : [NSColor clearColor];
    message_.borderColor = boxed ? with_alpha(tint, 0.4) : [NSColor clearColor];
    // Always 1: a custom box's border takes room inside it.
    message_.borderWidth = 1;
}

// The button that carries out the fix, highlighted in the accent colour:
// Choose Filter or Copy Diagnostics, or neither. Not the default button, so
// Return still goes to the host.
- (void)showAction:(WindowAction)action {
    _chooseButton.bezelColor =
        action == WindowAction::choose_filter ? [NSColor controlAccentColor] : nil;
    _diagnosticsButton.bezelColor =
        action == WindowAction::copy_diagnostics ? [NSColor controlAccentColor] : nil;
}

- (BOOL)fileWatchReady {
    return watch_.settled();
}

- (BOOL)checkForChanges {
    if (!loader_ || _watchItem.state != NSControlStateValueOn)
        return NO;
    // The host may have replaced the filter (a preset, an undo) while the
    // window was covered and not reading the report: reload_due() reads it
    // again and gives only the file that still plays.
    const auto path = watch_.reload_due([&] { [self refresh]; });
    if (!path)
        return NO;
    [self loadFile:ns(*path)];
    return YES;
}

- (void)watchToggled:(NSMenuItem*)item {
    item.state =
        item.state == NSControlStateValueOn ? NSControlStateValueOff : NSControlStateValueOn;
    watch_.enable(item.state == NSControlStateValueOn);
    [self showWatchNote];
}

- (void)reloadFilter:(id)sender {
    static_cast<void>(sender);
    NSString* path = ns(watch_.path());
    if (path.length == 0 || ![self loadFile:path])
        NSBeep();
}

- (void)menuNeedsUpdate:(NSMenu*)menu {
    if (menu == _chooseButton.menu)
        [self updateFilterMenu];
}

// Under the file actions, the recent files: "room.cfg — Filters", the
// file's name and its folder's, since several folders often hold a
// filter.cfg; the full path is the item's tooltip.
- (void)updateFilterMenu {
    // REL-46: the shared folder can be missing or unreadable by this host.
    // Name it in the menu itself and check again whenever the menu opens.
    const auto entries = try_entries([self examplesFolderPath]);
    NSString* title = @(words::try_an_example);
    _tryItem.enabled = !entries.empty();
    if (entries.empty()) {
        _tryItem.submenu = nil;
        _tryItem.title = self.examplesFolder.length > 0
                             ? [NSString stringWithFormat:@"%@ — No examples found in %@", title,
                                                          self.examplesFolder]
                             : [title stringByAppendingString:@" — Folder unavailable"];
    } else {
        _tryItem.title = title;
        NSMenu* examples = [[NSMenu alloc] initWithTitle:title];
        for (const auto& entry : entries) {
            NSMenuItem* item = [examples addItemWithTitle:ns(entry.title)
                                                   action:@selector(exampleChosen:)
                                            keyEquivalent:@""];
            item.target = self;
            item.representedObject = ns(entry.path);
        }
        _tryItem.submenu = examples;
    }
    NSMenu* menu = _chooseButton.menu;
    const NSInteger fixed = [menu indexOfItem:_watchItem] + 1; // The title and the file actions.
    while (menu.numberOfItems > fixed)
        [menu removeItemAtIndex:fixed];
    [menu addItem:[NSMenuItem separatorItem]];
    NSArray<NSMenuItem*>* recent = @[];
    for (const auto& entry : recent_entries(convolver::recent_files())) {
        NSString* path = ns(entry.path);
        NSMenuItem* item = [[NSMenuItem alloc] initWithTitle:ns(entry.title)
                                                      action:@selector(recentChosen:)
                                               keyEquivalent:@""];
        item.target = self;
        item.representedObject = path;
        item.toolTip = path;
        recent = [recent arrayByAddingObject:item];
    }
    if (recent.count == 0) {
        [menu addItemWithTitle:@(words::no_recent_filters) action:nil keyEquivalent:@""].enabled =
            NO;
        return;
    }
    [menu addItemWithTitle:@(words::recent_filters) action:nil keyEquivalent:@""].enabled =
        NO; // A heading.
    for (NSMenuItem* item in recent)
        [menu addItem:item];
    [menu addItem:[NSMenuItem separatorItem]];
    [menu addItemWithTitle:@(words::clear_recent_filters)
                    action:@selector(clearRecent:)
             keyEquivalent:@""]
        .target = self;
}

- (void)recentChosen:(NSMenuItem*)item {
    NSString* path = item.representedObject;
    if (![path isKindOfClass:[NSString class]] || ![self loadFile:path])
        NSBeep();
}

// PLUG-45: an example loads as a chosen list does, and stays out of Recent
// Filters (loadFile:).
- (void)exampleChosen:(NSMenuItem*)item {
    NSString* path = item.representedObject;
    if (![path isKindOfClass:[NSString class]] || ![self loadFile:path])
        NSBeep();
}

- (std::filesystem::path)examplesFolderPath {
    return self.examplesFolder.length > 0
               ? std::filesystem::path(self.examplesFolder.fileSystemRepresentation)
               : std::filesystem::path();
}

- (void)clearRecent:(id)sender {
    static_cast<void>(sender);
    if (!convolver::forget_recent_files())
        NSBeep();
    [self updateFilterMenu];
}

// Shows the format's bypass as the host has it now (its own button,
// automation); disabled when the plug-in cannot say.
- (void)readBypass {
    if (!bypass_)
        return;
    ConvolverSettingGetter get = bypass_.readValue;
    const double value = get ? get() : NAN;
    _bypassButton.enabled = !std::isnan(value);
    _bypassButton.state = value >= 0.5 ? NSControlStateValueOn : NSControlStateValueOff;
}

// One click is one edit: begin, set, end, as the VST3 SDK asks of an editor.
- (void)bypassClicked:(NSButton*)button {
    ConvolverSettingGesture begin = bypass_.beginEdit;
    ConvolverSettingSetter set = bypass_.writeValue;
    ConvolverSettingGesture end = bypass_.endEdit;
    if (begin)
        begin();
    if (set)
        set(button.state == NSControlStateValueOn ? 1.0 : 0.0);
    if (end)
        end();
    [self refresh];
}

- (void)referenceToggled:(NSButton*)button {
    [self showReference:button.state == NSControlStateValueOn];
}

- (void)showReference:(BOOL)shown {
    _referenceButton.state = shown ? NSControlStateValueOn : NSControlStateValueOff;
    _referenceField.hidden = !shown;
    detailsScroll_.hidden = !shown;
    [self fit];
    if (shown)
        [self showFirstDetail];
}

// Only a new report or opening the disclosure should change where the
// reader is. Use the field's own coordinate system after layout.
- (void)showFirstDetail {
    const CGFloat top = _referenceField.isFlipped ? 0 : NSHeight(_referenceField.bounds);
    [_referenceField scrollPoint:NSMakePoint(0, top)];
}

- (BOOL)loadFile:(NSString*)path {
    const BOOL accepted = loader_ && path.length > 0 && loader_(path);
    // PLUG-45: not the examples, which Try an Example always lists.
    if (accepted && path.UTF8String && !is_try_example(path.UTF8String, [self examplesFolderPath]))
        convolver::remember_recent_file(path.UTF8String);
    [self refresh]; // The report says what plays now, and why a refused file was refused.
    return accepted;
}

- (NSUInteger)startChoosing {
    [self stopChoosing];
    return static_cast<NSUInteger>(choose_.start());
}

- (BOOL)finishChoosing:(NSUInteger)request URL:(NSURL*)url {
    if (!choose_.finish(request))
        return NO; // Forgotten: the window closed, or a newer request replaced it.
    panel_ = nil;
    if (!url.fileURL || !self.window)
        return NO;
    if ([self loadFile:readable_path(url)])
        return YES;
    NSBeep();
    return NO;
}

// The system's file dialog, as a sheet on Convolver's window, presented
// asynchronously as Apple's file-panel guide describes
// (beginSheetModalForWindow:completionHandler:). In GarageBand, which runs
// the plug-in in a process of its own, a separate dialog window stayed
// behind Convolver's window and took no typing; the sheet takes the keys
// with Convolver's window (jrp's runs of bf7adb6 to abb2edf).
- (void)chooseFilter:(id)sender {
    NSWindow* own = self.window;
    if (!own)
        return; // The button is in the window; nothing to attach to otherwise.
    const NSUInteger request = [self startChoosing]; // Ends an earlier sheet.
    NSOpenPanel* panel = [NSOpenPanel openPanel];
    panel_ = panel;
    panel.canChooseFiles = YES;
    panel.canChooseDirectories = NO;
    panel.allowsMultipleSelection = NO;
    panel.message = [ns(choose_prompt) stringByAppendingString:@"."];
    panel.prompt = @(choose_button);
    // Not runModal: a modal loop inside the plug-in would stall the host's
    // own window events (plan, threads rule 4). The view may go before the
    // panel does, so the handler holds it weakly; and the window may close
    // first, which forgets the request and ends the sheet (stopChoosing).
    __weak CONVOLVER_DIAGNOSTIC_VIEW* weakSelf = self;
    __weak NSOpenPanel* weakPanel = panel;
    [panel beginSheetModalForWindow:own
                  completionHandler:^(NSModalResponse response) {
                    CONVOLVER_DIAGNOSTIC_VIEW* view = weakSelf;
                    NSURL* url = response == NSModalResponseOK ? weakPanel.URL : nil;
                    if (view)
                        [view finishChoosing:request URL:url];
                  }];
}

- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender {
    return loader_ && dropped_file(sender) ? NSDragOperationCopy : NSDragOperationNone;
}

- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender {
    NSURL* file = dropped_file(sender);
    if (!file)
        return NO;
    if (![self loadFile:readable_path(file)])
        NSBeep();
    return YES; // Taken, even if refused: the window says why.
}

- (void)putDiagnosticsOnPasteboard:(id)sender {
    NSString* text = diagnostics_ ? diagnostics_() : nil;
    BOOL copied = NO;
    if (text.length) {
        [_pasteboard clearContents];
        copied = [_pasteboard setString:text forType:NSPasteboardTypeString];
    }
    if (!copied)
        NSBeep();
    NSButton* pressed = _diagnosticsButton;
    pressed.title = @(copied ? words::copied : words::copy_failed);
    // DIAG-30: VoiceOver says so too, as the title change alone is silent.
    NSAccessibilityPostNotificationWithUserInfo(
        pressed, NSAccessibilityAnnouncementRequestedNotification, @{
            NSAccessibilityAnnouncementKey : copied ? @"Diagnostics copied"
                                                    : @"Could not copy diagnostics. Try again.",
            NSAccessibilityPriorityKey : @(NSAccessibilityPriorityHigh)
        });
    const NSUInteger press = ++copies_;
    __weak NSButton* weakPressed = pressed;
    __weak CONVOLVER_DIAGNOSTIC_VIEW* weakSelf = self;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(copied_ms) *
                                                        static_cast<int64_t>(NSEC_PER_MSEC)),
                   dispatch_get_main_queue(), ^{
                     CONVOLVER_DIAGNOSTIC_VIEW* view = weakSelf;
                     NSButton* button = weakPressed;
                     if (view && view->copies_ == press &&
                         ([button.title isEqualToString:@(words::copied)] ||
                          [button.title isEqualToString:@(words::copy_failed)]))
                         button.title = @(words::copy_diagnostics);
                   });
}

// Selects the log in the Finder, or opens its folder when the file is not
// there yet.
- (void)showLog:(id)sender {
    if (logPath_.length == 0) {
        NSBeep();
        return;
    }
    NSURL* file = [NSURL fileURLWithPath:logPath_];
    if ([[NSFileManager defaultManager] fileExistsAtPath:logPath_]) {
        [[NSWorkspace sharedWorkspace] activateFileViewerSelectingURLs:@[ file ]];
        return;
    }
    NSURL* folder = [file URLByDeletingLastPathComponent];
    if (![[NSWorkspace sharedWorkspace] openURL:folder])
        NSBeep();
}
@end
