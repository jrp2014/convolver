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
constexpr CGFloat symbol_size = 16; // A status or problem symbol.
constexpr CGFloat padding = layout::padding;
constexpr CGFloat text_width = inner - 2 * padding;
constexpr CGFloat most_text = layout::most_text; // A list .cfg explains each entry.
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

// PLUG-102: a problem's colour and symbol by its severity, and the
// notice's in the information colour; the words always say it too.
NSColor* severity_colour(const policy::Problem& p, bool notice) {
    if (notice)
        return [NSColor systemBlueColor];
    return p.severity == policy::Severity::failure ? [NSColor systemRedColor]
                                                   : [NSColor systemOrangeColor];
}
NSString* severity_symbol(const policy::Problem& p, bool notice) {
    if (notice)
        return @"info.circle.fill";
    return p.severity == policy::Severity::failure ? @"xmark.octagon.fill"
                                                   : @"exclamationmark.triangle.fill";
}

// How many lines `text` takes in `font` at `wide` points, for the problems
// area's bounds (policy::problems_area()).
int lines_needed(NSString* text, NSFont* font, CGFloat wide) {
    if (text.length == 0 || wide <= 0)
        return 0;
    const NSRect used = [text boundingRectWithSize:NSMakeSize(wide, CGFLOAT_MAX)
                                           options:NSStringDrawingUsesLineFragmentOrigin
                                        attributes:@{NSFontAttributeName : font}];
    NSLayoutManager* layout = [[NSLayoutManager alloc] init];
    const CGFloat line = [layout defaultLineHeightForFont:font];
    return static_cast<int>(std::ceil(std::ceil(NSHeight(used)) / line - 0.05));
}

// A label that wraps within `wide` points up to `lines` lines, the last
// ending in an ellipsis when the text needs more (the problems area's
// bounds); its whole text is its value, so VoiceOver reads all of it.
NSTextField* bounded(NSFont* font, NSInteger lines, CGFloat wide) {
    NSTextField* text = wrapping(font, [NSColor labelColor], wide);
    text.maximumNumberOfLines = lines;
    text.cell.wraps = YES;
    text.cell.truncatesLastVisibleLine = YES;
    text.lineBreakMode = NSLineBreakByWordWrapping;
    return text;
}

// Details' Problems: every problem whole, most serious first, its
// headline in semibold and its detail under it.
NSAttributedString* problems_text(const std::vector<policy::Problem>& problems) {
    NSMutableParagraphStyle* style = [[NSMutableParagraphStyle alloc] init];
    style.paragraphSpacing = 6;
    NSFont* semibold = [NSFont systemFontOfSize:[NSFont systemFontSize]
                                         weight:NSFontWeightSemibold];
    NSMutableAttributedString* text = [[NSMutableAttributedString alloc] init];
    const auto add = [&](const std::string& part, NSFont* font) {
        if (part.empty())
            return;
        if (text.length)
            [text appendAttributedString:[[NSAttributedString alloc]
                                             initWithString:@"\n"
                                                 attributes:@{
                                                     NSParagraphStyleAttributeName : style
                                                 }]];
        [text appendAttributedString:[[NSAttributedString alloc]
                                         initWithString:ns(part)
                                             attributes:@{
                                                 NSFontAttributeName : font,
                                                 NSForegroundColorAttributeName :
                                                     [NSColor labelColor],
                                                 NSParagraphStyleAttributeName : style
                                             }]];
    };
    for (const auto& p : problems) {
        add(p.headline, semibold);
        add(p.detail, body_font());
    }
    return text;
}

// A section's heading in Details or Speakers.
NSTextField* heading(const char* words) {
    NSTextField* text = label([NSFont systemFontOfSize:[NSFont systemFontSize]
                                                weight:NSFontWeightSemibold],
                              [NSColor labelColor]);
    text.stringValue = @(words);
    text.selectable = NO;
    return text;
}

NSString* workspace_name(policy::Workspace w) {
    switch (w) {
    case policy::Workspace::response:
        return @(words::response);
    case policy::Workspace::speakers:
        return @(words::speakers);
    case policy::Workspace::details:
        return @(words::details);
    }
    return @"";
}

// PLUG-102: the workspace the user last chose, for the library's session
// (main thread only), so every window of this library opens on it.
policy::Workspace& chosen_workspace() {
    static policy::Workspace chosen = policy::first_workspace(policy::response_available);
    return chosen;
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
    NSScrollView* scroll_;      // Details' Problems, scrolling past most_text.
    NSScrollView* detailsScroll_;
    NSLayoutConstraint* detailsHeight_;
    NSLayoutConstraint* scrollHeight_;
    NSStackView* audio_;  // The Audio facts' rows, rebuilt when they change.
    NSStackView* output_; // PLUG-10: the output levels, hidden without a meter source.
    OutputMeterReader meterReader_;
    std::optional<OutputMeterContent> metersShown_;
    std::vector<convolver::HostReference> timeShown_; // EDGE-23: in Technical details.
    BOOL resetWanted_; // Reset Peaks pressed and not yet taken (meterReset).
    // PLUG-102: the problems area's parts, the description's line, Details'
    // Problems heading, and the workspaces the bar offers, in its order.
    NSStackView* summaryRow_;
    NSImageView* problemSymbol_;
    NSStackView* problemRow_;
    NSString* fixId_; // What the fix button does (fixes in window_model.hpp).
    NSStackView* descriptionRow_;
    NSTextField* problemsHeading_;
    std::vector<policy::Workspace> offered_;
    policy::Problems problems_;
    std::optional<TopContent> topShown_;
    NSStackView* mixRow_;     // Mix's row, whose label dims when Mix has no effect.
    NSStackView* mixNoteRow_; // The mix note's row, hidden while Mix applies.
    NSUInteger mix_;          // Mix's index among the settings (NSNotFound: none).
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
    // PLUG-102 (decision 20): 12 points above and below.
    stack_ = stack(@[], NSUserInterfaceLayoutOrientationVertical, 8);
    stack_.edgeInsets = NSEdgeInsetsMake(12, margin, 12, margin);
    [self addSubview:stack_];
    [NSLayoutConstraint activateConstraints:@[
        [stack_.topAnchor constraintEqualToAnchor:self.topAnchor],
        [stack_.leadingAnchor constraintEqualToAnchor:self.leadingAnchor],
        [stack_.widthAnchor constraintEqualToConstant:width]
    ]];

    // PLUG-102 (decisions 19 and 20): the top line, which stays the same
    // whatever else shows: Choose Filter, the filter's name, the status as
    // a symbol and a word, and Bypass with the Status that says whether
    // the filter is processing.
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
    // PLUG-22: the filter's file name, with its extension; a long name
    // loses its middle, so the extension stays, and its tooltip has it all.
    _filterNameField =
        label([NSFont boldSystemFontOfSize:[NSFont systemFontSize] + 2], [NSColor labelColor]);
    _filterNameField.lineBreakMode = NSLineBreakByTruncatingMiddle;
    _filterNameField.accessibilityLabel = @"Filter";
    [_filterNameField
        setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow
                                 forOrientation:NSLayoutConstraintOrientationHorizontal];
    stretches(_filterNameField);
    _statusSymbol = [[NSImageView alloc] init];
    _statusSymbol.translatesAutoresizingMaskIntoConstraints = NO;
    _statusSymbol.imageScaling = NSImageScaleProportionallyUpOrDown;
    _statusSymbol.accessibilityElement = NO; // The status word says it.
    [NSLayoutConstraint activateConstraints:@[
        [_statusSymbol.widthAnchor constraintEqualToConstant:symbol_size],
        [_statusSymbol.heightAnchor constraintEqualToConstant:symbol_size]
    ]];
    _statusField = label([NSFont systemFontOfSize:[NSFont systemFontSize]
                                           weight:NSFontWeightSemibold],
                         [NSColor labelColor]);
    _statusField.accessibilityLabel = @"Status";
    [_statusField setContentCompressionResistancePriority:NSLayoutPriorityRequired
                                           forOrientation:NSLayoutConstraintOrientationHorizontal];
    NSStackView* badge =
        stack(@[ _statusSymbol, _statusField ], NSUserInterfaceLayoutOrientationHorizontal, 4);
    _bypassButton = [NSButton checkboxWithTitle:@(words::bypass)
                                         target:self
                                         action:@selector(bypassClicked:)];
    _bypassButton.toolTip = @(bypass_help); // PLUG-73: shared with the Windows window.
    _bypassButton.hidden = bypass_ == nil;
    NSStackView* top_line = stack(@[], NSUserInterfaceLayoutOrientationHorizontal, 8);
    if (loader_) {
        [top_line addView:_chooseButton inGravity:NSStackViewGravityLeading];
        [top_line setCustomSpacing:10 afterView:_chooseButton];
        [self registerForDraggedTypes:@[ NSPasteboardTypeFileURL ]];
    }
    [top_line addView:_filterNameField inGravity:NSStackViewGravityLeading];
    [top_line addView:badge inGravity:NSStackViewGravityTrailing];
    [top_line addView:_bypassButton inGravity:NSStackViewGravityTrailing];
    [top_line setCustomSpacing:14 afterView:badge];
    fixed_width(top_line, inner);
    [self add:top_line after:10];
    [self updateFilterMenu];

    // PLUG-102: the problems area (decision 19): the most serious problem
    // with its fix, bounded to a two-line headline and a three-line detail,
    // and a summary with Review All… when there is more than one or it is
    // cut short; every problem is whole in Details.
    _problemsSummaryField = label(small_font(), [NSColor labelColor]);
    _problemsSummaryField.font = [NSFont systemFontOfSize:[NSFont smallSystemFontSize]
                                                   weight:NSFontWeightSemibold];
    stretches(_problemsSummaryField);
    _reviewAllButton = [NSButton buttonWithTitle:@(words::review_all)
                                          target:self
                                          action:@selector(reviewAll:)];
    _reviewAllButton.controlSize = NSControlSizeSmall;
    _reviewAllButton.font = small_font();
    _reviewAllButton.toolTip = @"Shows every problem whole in Details.";
    summaryRow_ = stack(@[], NSUserInterfaceLayoutOrientationHorizontal, 8);
    [summaryRow_ addView:_problemsSummaryField inGravity:NSStackViewGravityLeading];
    [summaryRow_ addView:_reviewAllButton inGravity:NSStackViewGravityTrailing];
    fixed_width(summaryRow_, inner - 2 * padding);
    problemSymbol_ = [[NSImageView alloc] init];
    problemSymbol_.translatesAutoresizingMaskIntoConstraints = NO;
    problemSymbol_.imageScaling = NSImageScaleProportionallyUpOrDown;
    problemSymbol_.accessibilityElement = NO; // The words say what it is.
    [NSLayoutConstraint activateConstraints:@[
        [problemSymbol_.widthAnchor constraintEqualToConstant:symbol_size],
        [problemSymbol_.heightAnchor constraintEqualToConstant:symbol_size]
    ]];
    NSFont* semibold = [NSFont systemFontOfSize:[NSFont systemFontSize]
                                         weight:NSFontWeightSemibold];
    _problemHeadlineField = bounded(semibold, policy::headline_lines, text_width);
    _problemHeadlineField.accessibilityLabel = @"Problem";
    _problemDetailField = bounded(body_font(), policy::detail_lines, text_width);
    _problemDetailField.accessibilityLabel = @(words::status_details); // DIAG-30
    for (NSTextField* field in @[ _problemHeadlineField, _problemDetailField ])
        stretches(field);
    NSStackView* words_column = stack(@[ _problemHeadlineField, _problemDetailField ],
                                      NSUserInterfaceLayoutOrientationVertical, 2);
    stretches(words_column);
    _problemFixButton = [NSButton buttonWithTitle:@"" target:self action:@selector(fixClicked:)];
    [_problemFixButton
        setContentCompressionResistancePriority:NSLayoutPriorityRequired
                                 forOrientation:NSLayoutConstraintOrientationHorizontal];
    problemRow_ = stack(@[ problemSymbol_, words_column, _problemFixButton ],
                        NSUserInterfaceLayoutOrientationHorizontal, 8);
    problemRow_.alignment = NSLayoutAttributeTop;
    problemRow_.distribution = NSStackViewDistributionFill;
    fixed_width(problemRow_, inner - 2 * padding);
    NSStackView* area =
        stack(@[ summaryRow_, problemRow_ ], NSUserInterfaceLayoutOrientationVertical, 6);
    area.edgeInsets = NSEdgeInsetsMake(padding, padding, padding, padding);
    _problemsArea = [[NSBox alloc] init];
    _problemsArea.boxType = NSBoxCustom;
    _problemsArea.titlePosition = NSNoTitle;
    _problemsArea.cornerRadius = 6;
    _problemsArea.contentViewMargins = NSZeroSize;
    _problemsArea.borderWidth = 1; // A custom box's border takes room inside it.
    _problemsArea.translatesAutoresizingMaskIntoConstraints = NO;
    _problemsArea.hidden = YES;
    [_problemsArea.contentView addSubview:area];
    [NSLayoutConstraint activateConstraints:@[
        [area.topAnchor constraintEqualToAnchor:_problemsArea.contentView.topAnchor],
        [area.bottomAnchor constraintEqualToAnchor:_problemsArea.contentView.bottomAnchor],
        [area.leadingAnchor constraintEqualToAnchor:_problemsArea.contentView.leadingAnchor],
        [area.trailingAnchor constraintEqualToAnchor:_problemsArea.contentView.trailingAnchor]
    ]];
    fixed_width(_problemsArea, inner);
    [self add:_problemsArea after:8];

    // The filter described, with the watch note (PLUG-76) at the end of the
    // same line, so toggling watching never shifts anything; then the quiet
    // line.
    _descriptionField = label(body_font(), [NSColor labelColor]);
    _descriptionField.accessibilityLabel = @"Filter description";
    stretches(_descriptionField);
    _watchNoteField = label(small_font(), secondary_text());
    _watchNoteField.lineBreakMode = NSLineBreakByTruncatingMiddle;
    _watchNoteField.usesSingleLineMode = YES;
    _watchNoteField.maximumNumberOfLines = 1;
    _watchNoteField.accessibilityElement = NO;
    [_watchNoteField
        setContentCompressionResistancePriority:NSLayoutPriorityDefaultLow - 1
                                 forOrientation:NSLayoutConstraintOrientationHorizontal];
    descriptionRow_ = stack(@[], NSUserInterfaceLayoutOrientationHorizontal, 10);
    [descriptionRow_ addView:_descriptionField inGravity:NSStackViewGravityLeading];
    [descriptionRow_ addView:_watchNoteField inGravity:NSStackViewGravityTrailing];
    descriptionRow_.alignment = NSLayoutAttributeFirstBaseline;
    fixed_width(descriptionRow_, inner);
    [self add:descriptionRow_ after:4];
    _quietField = wrapping(small_font(), secondary_text(), inner);
    _quietField.maximumNumberOfLines = 2;
    _quietField.cell.truncatesLastVisibleLine = YES;
    _quietField.accessibilityLabel = @(words::output);
    _quietField.hidden = YES;
    [self add:_quietField after:8];

    // The workspace bar (decision 22): "Show:" and a native segmented
    // control, centred; Speakers and Details until the plot (decision 24).
    offered_ = policy::offered_workspaces(
        policy::columns(width, false, policy::WidthNeeds{}, policy::response_available),
        policy::response_available);
    NSMutableArray<NSString*>* names = [NSMutableArray array];
    for (const auto workspace : offered_)
        [names addObject:workspace_name(workspace)];
    _workspaceBar = [NSSegmentedControl segmentedControlWithLabels:names
                                                      trackingMode:NSSegmentSwitchTrackingSelectOne
                                                            target:self
                                                            action:@selector(workspaceChosen:)];
    _workspaceBar.translatesAutoresizingMaskIntoConstraints = NO;
    _workspaceBar.accessibilityLabel = @"Show";
    NSTextField* show = label(body_font(), [NSColor labelColor]);
    show.stringValue = @(words::show);
    show.selectable = NO;
    show.accessibilityElement = NO; // The bar's own name says it.
    NSStackView* bar = stack(@[], NSUserInterfaceLayoutOrientationHorizontal, 8);
    [bar addView:show inGravity:NSStackViewGravityCenter];
    [bar addView:_workspaceBar inGravity:NSStackViewGravityCenter];
    fixed_width(bar, inner);
    [self add:bar after:10];

    // Speakers (PLUG-10): what the outputs actually played: the heading
    // with Reset Peaks at its end, the summary, the advice when samples
    // went over full scale, and a line for each output.
    NSTextField* output_heading = heading(words::output);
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
    NSStackView* speakers_workspace =
        stack(@[ output_ ], NSUserInterfaceLayoutOrientationVertical, 0);
    fixed_width(speakers_workspace, inner);
    _speakersWorkspace = speakers_workspace;
    [self add:speakers_workspace after:12];

    // Details: which instance this is, every problem whole, Host and
    // signal, and the folded Technical details.
    NSStackView* details = stack(@[], NSUserInterfaceLayoutOrientationVertical, 8);
    fixed_width(details, inner);
    _titleField = label(small_font(), secondary_text());
    stretches(_titleField);
    [details addArrangedSubview:_titleField];
    problemsHeading_ = heading(words::problems);
    problemsHeading_.hidden = YES;
    [details addArrangedSubview:problemsHeading_];
    scroll_ = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, inner, 40)];
    scroll_.hasVerticalScroller = YES;
    scroll_.autohidesScrollers = YES;
    scroll_.borderType = NSNoBorder;
    scroll_.drawsBackground = NO;
    scroll_.hidden = YES;
    fixed_width(scroll_, inner);
    scrollHeight_ = [scroll_.heightAnchor constraintEqualToConstant:40];
    scrollHeight_.active = YES;
    _explanationView = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, inner, 40)];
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
    _explanationView.textContainer.containerSize = NSMakeSize(inner, CGFLOAT_MAX);
    _explanationView.textContainer.widthTracksTextView = YES;
    _explanationView.accessibilityLabel = @(words::problems);
    // A file dropped on the text goes to the window, not into the text.
    [_explanationView unregisterDraggedTypes];
    scroll_.documentView = _explanationView;
    [details addArrangedSubview:scroll_];
    [details setCustomSpacing:12 afterView:scroll_];
    [details addArrangedSubview:heading(words::host_and_signal)]; // DIAG-28
    audio_ = stack(@[], NSUserInterfaceLayoutOrientationVertical, 3);
    fixed_width(audio_, inner);
    [details addArrangedSubview:audio_];
    [details setCustomSpacing:12 afterView:audio_];
    _audioLabels = @[];
    _audioValues = @[];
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
    [details addArrangedSubview:disclosure];
    [details setCustomSpacing:0 afterView:disclosure];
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
    [details addArrangedSubview:detailsScroll_];
    _detailsWorkspace = details;
    [self add:details after:12];

    // Playback, always at the bottom: the settings (setting_rows.h), each a
    // row of the form, as before.
    if (settings.count)
        [self add:separator() after:12];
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

    [self
        selectWorkspace:policy::shown_workspace(chosen_workspace(),
                                                policy::columns(width, false, policy::WidthNeeds{},
                                                                policy::response_available),
                                                policy::response_available)];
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

// Fits the height to the content. Details' Problems grow to their text up
// to most_text, then scroll; hosts that follow the view's size resize the
// window. PLUG-102: the window still fits its content, as before; the
// sizes of the layout policy arrive with the plot.
- (void)fit {
    if (!scroll_.hidden) {
        NSLayoutManager* layout = _explanationView.layoutManager;
        [layout ensureLayoutForTextContainer:_explanationView.textContainer];
        const CGFloat text =
            ceil(NSHeight([layout usedRectForTextContainer:_explanationView.textContainer]));
        scrollHeight_.constant = std::max(message_height(text, most_text), CGFloat{17});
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

// PLUG-102: shows `workspace` and hides the other, remembering the choice
// for the library's session.
- (void)selectWorkspace:(policy::Workspace)workspace {
    const auto at = std::ranges::find(offered_, workspace);
    if (at == offered_.end())
        return;
    _workspaceBar.selectedSegment = at - offered_.begin();
    _speakersWorkspace.hidden = workspace != policy::Workspace::speakers;
    _detailsWorkspace.hidden = workspace != policy::Workspace::details;
}

- (void)showWorkspace:(NSInteger)segment {
    if (segment < 0 || static_cast<std::size_t>(segment) >= offered_.size())
        return;
    chosen_workspace() = offered_[static_cast<std::size_t>(segment)];
    [self selectWorkspace:chosen_workspace()];
    [self fit];
    if (!_detailsWorkspace.hidden && !scroll_.hidden)
        [_explanationView scrollRangeToVisible:NSMakeRange(0, 0)];
}

- (void)workspaceChosen:(NSSegmentedControl*)bar {
    [self showWorkspace:bar.selectedSegment];
}

// Review All… opens Details at its Problems, which come first.
- (void)reviewAll:(id)sender {
    static_cast<void>(sender);
    const auto at = std::ranges::find(offered_, policy::Workspace::details);
    if (at != offered_.end())
        [self showWorkspace:at - offered_.begin()];
}

// The problems area's button carries out the problem's fix.
- (void)fixClicked:(id)sender {
    if ([fixId_ isEqualToString:@(fixes::choose_file)])
        [self chooseFilter:sender];
    else if ([fixId_ isEqualToString:@(fixes::copy_diagnostics)])
        [self putDiagnosticsOnPasteboard:sender];
    else if ([fixId_ isEqualToString:@(fixes::reset_peaks)])
        [self resetPeaks:sender];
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
        [self showTop];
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
    [self showTop]; // PLUG-102: the quiet line, and samples over full scale as a problem.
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

// Shows a report's content: the top line and Status, then, when anything
// else differs from what is shown, the problems, the facts and the rest.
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
    if (shown_ && *shown_ == c) {
        [self showWatchNote];
        return;
    }
    if (!shown_ || shown_->audio != c.audio)
        [self showAudio:c.audio];
    const bool newDetails = !shown_ || shown_->reference != c.reference;
    shown_ = c;
    // A filter's name; with none, "No filter loaded" (DIAG-28) or nothing.
    _filterNameField.stringValue = ns(c.filter_name);
    _filterNameField.toolTip = c.filter_name.empty() ? nil : ns(c.filter_name);
    _descriptionField.toolTip = c.filter_taps.empty() ? nil : ns(c.filter_taps);
    _descriptionField.accessibilityElement = c.facts_shown;
    [self showWatchNote];
    if (newDetails)
        [self showDetails];
    [self showTop];
    [self fit];
    if (newDetails && !detailsScroll_.hidden)
        [self showFirstDetail];
}

// PLUG-102: the problems area, the description and the quiet line, from
// the report and the meters (top_content()); laid out again only when
// they change.
- (void)showTop {
    if (!shown_)
        return;
    const TopContent top =
        top_content(*shown_, metersShown_ ? *metersShown_ : OutputMeterContent{});
    if (topShown_ && *topShown_ == top)
        return;
    const bool first = !topShown_;
    topShown_ = top;
    const auto arrived = problems_.update(top.problems);
    const auto& ordered = problems_.ordered();
    const bool notice = ordered.empty() && top.notice;
    const policy::Problem* shown = !ordered.empty() ? &ordered.front()
                                   : notice         ? &*top.notice
                                                    : nullptr;
    _problemsArea.hidden = shown == nullptr;
    if (shown) {
        NSString* headline = ns(shown->headline);
        NSString* detail = ns(shown->detail);
        fixId_ = ns(shown->fix.id);
        _problemFixButton.title = ns(shown->fix.label);
        _problemFixButton.hidden = shown->fix.id.empty();
        // The words take the width the symbol and the button leave.
        const CGFloat wide =
            inner - 2 * padding - symbol_size - 8 -
            (_problemFixButton.hidden ? 0 : ceil(_problemFixButton.fittingSize.width) + 8);
        _problemHeadlineField.preferredMaxLayoutWidth = wide;
        _problemDetailField.preferredMaxLayoutWidth = wide;
        _problemHeadlineField.stringValue = headline;
        _problemHeadlineField.toolTip = headline;
        _problemDetailField.stringValue = detail;
        _problemDetailField.toolTip = detail.length ? detail : nil;
        _problemDetailField.hidden = detail.length == 0;
        NSFont* semibold = [NSFont systemFontOfSize:[NSFont systemFontSize]
                                             weight:NSFontWeightSemibold];
        const auto area = policy::problems_area(ordered, lines_needed(headline, semibold, wide),
                                                lines_needed(detail, body_font(), wide));
        summaryRow_.hidden = !area.summary;
        _problemsSummaryField.stringValue = ns(area.summary_text);
        NSColor* tint = severity_colour(*shown, notice);
        problemSymbol_.image = [NSImage imageWithSystemSymbolName:severity_symbol(*shown, notice)
                                         accessibilityDescription:nil];
        problemSymbol_.contentTintColor = tint;
        // PLUG-67: tints that follow Light and Dark while the box shows.
        _problemsArea.fillColor = with_alpha(tint, 0.08);
        _problemsArea.borderColor = with_alpha(tint, 0.4);
    }
    _descriptionField.stringValue = ns(top.description);
    descriptionRow_.hidden = top.description.empty() && _watchNoteField.stringValue.length == 0;
    _quietField.stringValue = ns(top.quiet);
    _quietField.toolTip = top.quiet.empty() || !metersShown_ ? nil : ns(metersShown_->help);
    _quietField.hidden = top.quiet.empty();
    // Details: every problem whole.
    [_explanationView.textStorage setAttributedString:problems_text(ordered)];
    problemsHeading_.hidden = ordered.empty();
    scroll_.hidden = ordered.empty();
    [self fit];
    // A problem that arrives while the window is open is said once, as it
    // is shown (problems_.update()).
    if (!first)
        for (const auto& id : arrived)
            for (const auto& p : ordered)
                if (p.id == id)
                    NSAccessibilityPostNotificationWithUserInfo(
                        _problemsArea, NSAccessibilityAnnouncementRequestedNotification, @{
                            NSAccessibilityAnnouncementKey : ns(p.headline),
                            NSAccessibilityPriorityKey : @(NSAccessibilityPriorityHigh)
                        });
}

// PLUG-76: at the end of the description's line while Auto-Reload While
// Window Is Open is on, the single-line watch note ("Reloads when
// room.cfg changes."), with the full text in its tooltip and accessibility
// label.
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
    descriptionRow_.hidden = _descriptionField.stringValue.length == 0 && shown.length == 0;
    [self fit];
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
    // The button pressed says so: Copy Diagnostics, or the problems area's
    // fix of that name.
    NSButton* pressed = sender == _problemFixButton ? _problemFixButton : _diagnosticsButton;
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
