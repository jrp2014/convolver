// SPDX-License-Identifier: GPL-2.0-or-later
#import "diagnostic_view.h"
#include "aligned_copy.hpp"
#include "example_paths.hpp"
#include "filter_set.hpp"
#include "recent_files.hpp"
#include "sound_files.hpp"
#import "view_layout.h"
#include "window_model.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <stdlib.h> // getprogname
#include <string>

using namespace convolver::view;

namespace {
// What the view's observation of its window's focus is known by.
char focus_changes[] = "focus";

// The usual macOS panel layout: one column, 560 points wide at least.
// PLUG-110 (the stable frame): the window opens at the size the user last
// gave one, or 560 by 640, and keeps the size it is given; the plot and the
// workspace take the room, while prose and the settings keep a readable
// width (EDGE-2: widths_ and fit). One column of stack views, top
// to bottom in reading and Tab order; labels of the form right-aligned with
// a colon, as Apple's forms are. PLUG-73: the sizes the Windows window
// shares come from the window model (layout in window_model.hpp).
constexpr CGFloat margin = layout::margin;
constexpr CGFloat inner = layout::inner;
constexpr CGFloat form_label = layout::form_label;
constexpr CGFloat form_gap = layout::form_gap;
constexpr CGFloat fact_label = layout::fact_label;
constexpr CGFloat symbol_size = 16; // A status or problem symbol.
constexpr CGFloat padding = layout::padding;
constexpr CGFloat text_width = inner - 2 * padding;
constexpr NSTimeInterval refresh_interval = refresh_ms / 1000.0;
constexpr unsigned ticks_per_check = files_ms / refresh_ms; // Files are checked once a second.

// The status as a symbol and a colour; the status word is always written
// beside them, so neither is the only signal.
NSColor* status_colour(StatusTone tone) {
    switch (tone) {
    case StatusTone::positive:
        return positive_colour();
    case StatusTone::failure:
        return failure_colour();
    case StatusTone::warning:
        return warning_colour();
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
    return line;
}

// One Audio fact's value: the value, then its note in the secondary colour,
// or a problem note in orange after a warning sign, so the words say it too.
NSAttributedString* fact_text(NSString* value, NSString* note, BOOL problem) {
    NSMutableAttributedString* text = [[NSMutableAttributedString alloc] init];
    append_text(text, value, body_font(), [NSColor labelColor]);
    if (note.length)
        append_text(text, [(problem ? @"  ⚠︎ " : @" ") stringByAppendingString:note], body_font(),
                    problem ? warning_colour() : secondary_text());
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
    NSMutableAttributedString* text = [[NSMutableAttributedString alloc] init];
    for (const auto& [label, content] : lines) {
        if (text.length)
            append_text(text, @"\n", small_font(), [NSColor labelColor], row);
        append_text(text, [ns(label) stringByAppendingString:@"\t"], small_font(), secondary_text(),
                    row);
        append_text(text, ns(content), small_font(), [NSColor labelColor], row);
    }
    return text;
}

// PLUG-102: the problems area's colour and symbol by its kind, and a
// notice's in the information colour; the words always say it too.
NSColor* kind_colour(TopKind kind) {
    switch (kind) {
    case TopKind::failure:
        return failure_colour();
    case TopKind::warning:
        return warning_colour();
    case TopKind::notice:
        break;
    }
    return notice_colour();
}
NSString* kind_symbol(TopKind kind) {
    switch (kind) {
    case TopKind::failure:
        return @"xmark.octagon.fill";
    case TopKind::warning:
        return @"exclamationmark.triangle.fill";
    case TopKind::notice:
        break;
    }
    return @"info.circle.fill";
}

// The problems area's text under its headline (DIAG-2, DIAG-44): what
// plays and why, then Fix and Cause as labelled rows (the fix first, so
// it shows before the area scrolls; jrp's review of #675), then the note
// in the small secondary font. "Still playing" is semibold in the text
// colour, as "Could not load" is above it (DIAG-45, for contrast).
NSAttributedString* message_text(const TopMessage& m) {
    NSMutableParagraphStyle* plain = [[NSMutableParagraphStyle alloc] init];
    plain.paragraphSpacing = 4;
    NSMutableParagraphStyle* row = [[NSMutableParagraphStyle alloc] init];
    constexpr CGFloat row_label = 40; // "Cause:", right-aligned.
    row.tabStops = @[
        [[NSTextTab alloc] initWithTextAlignment:NSTextAlignmentRight
                                        location:row_label
                                         options:@{}],
        [[NSTextTab alloc] initWithTextAlignment:NSTextAlignmentLeft
                                        location:row_label + 6
                                         options:@{}]
    ];
    row.headIndent = row_label + 6;
    row.paragraphSpacing = 4;
    NSMutableAttributedString* text = [[NSMutableAttributedString alloc] init];
    const auto add = [&](NSString* part, NSFont* font, NSColor* colour, NSParagraphStyle* style) {
        append_text(text, part, font, colour, style);
    };
    const auto paragraph = [&](const std::string& words, NSFont* font, NSColor* colour) {
        if (words.empty())
            return;
        if (text.length)
            add(@"\n", font, colour, plain);
        add(ns(words), font, colour, plain);
    };
    const auto labelled = [&](NSString* name, const std::string& words, NSFont* name_font) {
        if (words.empty())
            return;
        if (text.length)
            add(@"\n", body_font(), [NSColor labelColor], row);
        add([NSString stringWithFormat:@"\t%@\t", name], name_font, secondary_text(), row);
        add(ns(words), body_font(), [NSColor labelColor], row);
    };
    const NSUInteger plays_at = text.length;
    paragraph(m.plays, body_font(), [NSColor labelColor]);
    if (NSString* still = @"Still playing"; [ns(m.plays) hasPrefix:still])
        [text addAttribute:NSFontAttributeName
                     value:[NSFont systemFontOfSize:[NSFont systemFontSize]
                                             weight:NSFontWeightSemibold]
                     range:NSMakeRange(plays_at, still.length)];
    paragraph(m.reason, body_font(), [NSColor labelColor]);
    labelled(@"Fix:", m.fix, [NSFont boldSystemFontOfSize:[NSFont systemFontSize]]);
    labelled(@"Cause:", m.cause, body_font());
    paragraph(m.note, small_font(), secondary_text());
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

// The files and folders dropped on the window, as if chosen.
NSArray<NSURL*>* dropped_files(id<NSDraggingInfo> sender) {
    return [sender.draggingPasteboard readObjectsForClasses:@[ [NSURL class] ]
                                                    options:@{
                                                        NSPasteboardURLReadingFileURLsOnlyKey : @YES
                                                    }];
}
NSArray<NSString*>* readable_paths(NSArray<NSURL*>* urls) {
    NSMutableArray<NSString*>* paths = [NSMutableArray array];
    for (NSURL* url in urls)
        if (NSString* path = url.fileURL ? readable_path(url) : nil)
            [paths addObject:path];
    return paths;
}

// Whether the problem's two buttons stand under its words: with nothing
// loaded (PLUG-119), and for a folder of several filters (EDGE-19).
bool buttons_under(const TopMessage& m) {
    return m.start || m.action == WindowAction::step_through;
}

} // namespace

@implementation CONVOLVER_FLIPPED_VIEW
- (BOOL)isFlipped {
    return YES;
}
@end

#ifndef CONVOLVER_NOTE_CELL
#error "CONVOLVER_NOTE_CELL names the watch note's cell; each format's CMakeLists.txt defines it."
#endif
// PLUG-137: the watch note's cell, which VoiceOver reads whole while the line
// shows it with its file's name cut (fitted_note()).
@interface CONVOLVER_NOTE_CELL : NSTextFieldCell
@property(copy, nonatomic) NSString* whole;
@end

@implementation CONVOLVER_NOTE_CELL
- (id)accessibilityValue {
    return _whole ? _whole : self.stringValue;
}
@end

#ifndef CONVOLVER_EDGE_CUE
#error "CONVOLVER_EDGE_CUE names the scroll cue's class; each format's CMakeLists.txt defines it."
#endif
// PLUG-119: the cue over the workspace's top or bottom edge while it has
// more beyond it: a fade to the window's colour, or with Increase contrast a
// line. The mouse reaches what is under it.
@interface CONVOLVER_EDGE_CUE : NSView
@property(nonatomic) BOOL above;
@end

@implementation CONVOLVER_EDGE_CUE
- (NSView*)hitTest:(NSPoint)point {
    static_cast<void>(point);
    return nil;
}

- (void)drawRect:(NSRect)dirty {
    static_cast<void>(dirty);
    const NSRect all = self.bounds;
    if (NSWorkspace.sharedWorkspace.accessibilityDisplayShouldIncreaseContrast) {
        [[NSColor labelColor] setFill];
        NSRectFill(NSMakeRect(0, _above ? NSMaxY(all) - 1 : 0, NSWidth(all), 1));
        return;
    }
    NSColor* back =
        [[NSColor windowBackgroundColor] colorUsingColorSpace:[NSColorSpace sRGBColorSpace]];
    if (!back)
        return;
    [[[NSGradient alloc] initWithStartingColor:[back colorWithAlphaComponent:0.95]
                                   endingColor:[back colorWithAlphaComponent:0]]
        drawInRect:all
             angle:_above ? 270 : 90]; // From the edge inwards.
}
@end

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
    // PLUG-110 (the stable frame): the top line, pinned to the top edge;
    // under it the body, which scrolls only when a host forces the window
    // below its least height: the rest of the top (stack_), the workspace,
    // which scrolls as one inside the height left (workspaceScroll_), and
    // playback, which keeps the bottom edge.
    NSStackView* topLine_;
    NSStackView* statusBadge_;    // The status's symbol and word, on the top line.
    NSLayoutConstraint* topWide_; // The top line as wide as the view, its margins left.
    NSScrollView* body_;
    CONVOLVER_FLIPPED_VIEW* bodyDocument_;
    NSStackView*
        stack_; // The comparison, the description, the workspace bar and the problems area.
    NSStackView* bar_;
    NSScrollView* workspaceScroll_;
    CONVOLVER_FLIPPED_VIEW* workspaceDocument_;
    NSStackView* workspaces_; // Response and Details, one shown at most.
    // EDGE-2: Speakers stands in the document itself, from its left edge or
    // beside Response, and stays there, so that it never loses the focus.
    NSLayoutConstraint* speakersLeft_;
    CGFloat speakersLeast_;
    CGFloat segmentWide_;
    Workspace chosen_;        // The workspace the user chose,
    ShownWorkspaces showing_; // and what that gives.
    BOOL showingAny_;
    NSStackView* playback_;
    NSLayoutConstraint* workspaceHeight_; // Only below the least height: the workspace whole.
    NSLayoutConstraint* playbackBottom_;  // Otherwise: playback keeps the bottom edge.
    NSLayoutConstraint* gainSlot_;        // The notes' slots under Gain and Mix
    NSLayoutConstraint* mixSlot_;         // and beside Latency, of fixed height
    NSLayoutConstraint* latencySlot_;     // (gain_note_texts()).
    NSLayoutConstraint* delaySlot_;       // EDGE-13: the line over Latency.
    NSTextField* gainNoteField_;
    NSTextField* latencyNoteField_;
    // Each workspace's scroll position (-1: not shown yet) and the control it
    // had focused; the last for Response with Speakers beside it.
    std::array<CGFloat, workspaces.size() + 1> scrolled_;
    std::array<NSView*, workspaces.size() + 1> focused_;
    NSScrollView* scroll_; // The problems area's explanation, scrolling past its height.
    NSLayoutConstraint* scrollHeight_;
    NSStackView* audio_; // The Audio facts' rows, rebuilt when they change.
    OutputMeterReader meterReader_;
    std::optional<OutputMeterContent> metersShown_;
    std::optional<convolver::HostMeters> metersRead_; // As read, for Speakers' line.
    LateBlocks lateBlocks_;                           // From them, for the notice (PLUG-119).
    NSArray<CONVOLVER_SETTING*>* settingList_;        // Gain, its mode and Mix, for Response.
    std::vector<convolver::HostReference> timeShown_; // EDGE-23: in Technical details.
    BOOL resetWanted_; // Clear Peaks pressed and not yet taken (meterReset).
    // VST3-47: the key takeHostKey: is passing on and whether it went unused,
    // the last press kept and its release, and the monitor that keeps the
    // host from dispatching those again.
    NSEvent* hostKey_;
    BOOL hostKeyUnused_;
    NSEvent* takenKey_;
    NSEvent* takenRelease_;
    id keyMonitor_;
    // PLUG-102: the problems area's message and the fix its button does,
    // and the description's line.
    NSImageView* problemSymbol_;
    std::optional<TopMessage> messageShown_;
    __weak NSWindow* followed_; // Whose focus revealFocus follows.
    WindowAction fix_;
    NSBox* problemLine_;
    NSStackView* descriptionRow_;
    // EDGE-2: the widths that follow the window's (inner at the smallest).
    // PLUG-110: the size the user last gave this window, remembered when it
    // closes (sized_), never one a host or a screen limited it to; and
    // whether the view is still being made, when its frame is its own.
    Widths widths_;
    NSSize userSize_;
    BOOL sized_;
    BOOL dragged_; // Between the window's live resize starting and ending.
    BOOL building_;
    // While show: changes several parts at once, the fit waits for its end.
    BOOL fitHeld_;
    // PLUG-110: the layout fit last gave and what it was laid out for, kept
    // or shared out again as the kind of change since says (PLUG-117,
    // frame_change()); messageCount_ changes with each problem shown.
    std::optional<FrameLayout> laid_;
    std::optional<FrameKey> laidKey_;
    std::uint64_t messageCount_;
    NSStackView* mixRow_; // Mix's row, whose label dims when Mix has no effect.
    NSUInteger mix_;      // Mix's index among the settings (NSNotFound: none).
    NSTimer* timer_;
    std::optional<WindowContent> shown_; // What was last shown, so a refresh keeps a selection.
    // The report it was made from (PERF-33): an unchanged report is not
    // made into text or shown again.
    std::optional<convolver::HostReport> read_;
    NSString* logPath_;
    NSStackView* problemFixColumn_; // PLUG-118: fix button + confirmation label.
    NSStackView* startRow_;         // PLUG-119: both buttons, under the words (buttons_under()).
    NSStackView* wordsColumn_;
    CGFloat wordsWidth_; // The words' width beside a fix, at the width made.
    CONVOLVER_EDGE_CUE* cueAbove_;
    CONVOLVER_EDGE_CUE* cueBelow_;
    NSArray<NSLayoutConstraint*>* cueHeights_;
    NSUInteger copies_; // ROBUST-14: which press of Copy Diagnostics "Copied" is for.
    CONVOLVER_SETTING_ROWS* settings_; // Gain, Mix and Latency, and what the user does to them.
    ChooseRequests choose_;            // The pending Choose File… request,
    BOOL chooseBeside_;                // which is for one to compare with (EDGE-4).
    ComparisonNote comparisonNote_;
    StepNote note_; // The watch note, whole.
    NSLayoutConstraint* watchNoteWidth_;
    std::vector<ComparisonItem> comparisonItems_; // As the menu lists them.
    NSSavePanel* panel_;                          // Its dialog, while one is open.
    // EDGE-19: Details' heading and table of a list's entries, and those shown.
    NSTextField* listHeading_;
    NSScrollView* listScroll_;
    NSLayoutConstraint* listHeight_;
    std::vector<convolver::HostListRow> list_;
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
    // The view's own size: the frame gives only its position. PLUG-110: it
    // opens at the size the user last gave a window, where it is
    // remembered, or 560 by 640, within the screen with room for the host's
    // frame (opening_size(), PLUG-120). AU-28:
    // in a host that keeps the window at its opening size, always 560 by
    // 640.
    ResponsePreferences remembered;
    if (const auto file = response_preferences_path(); !file.empty())
        remembered = read_response_preferences(file);
    if (const char* program = getprogname(); program && host_keeps_window_size(program))
        remembered.window_width = remembered.window_height = 0;
    const CGFloat opening_width = window_width(remembered.window_width);
    self = [super
        initWithFrame:NSMakeRect(NSMinX(frame), NSMinY(frame), opening_width, opening_height)];
    if (!self)
        return nil;
    building_ = YES;
    widths_.start(inner);
    scrolled_.fill(-1);
    chosen_ = chosen_workspace();
    focused_.fill(nil);
    watch_.enable(false); // Start with the first window attachment.
    _pasteboard = [NSPasteboard generalPasteboard];
    report_ = [report copy];
    diagnostics_ = [diagnostics copy];
    loader_ = [loader copy];
    bypass_ = bypass;
    settingList_ = [settings copy];

    // PLUG-110: the frame is the one the view is given, and the layout
    // follows it (arrange). The top line is pinned 12 points under the top
    // edge (PLUG-102, decision 20); the body fills the rest. Its document
    // holds the rest of the top, the workspace and playback, which keeps the
    // bottom edge 12 points up; only a host that forces the window below its
    // least height makes the body taller than the window, and then it
    // scrolls, the top line with Bypass staying in view.
    body_ = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, opening_width, 400)];
    body_.translatesAutoresizingMaskIntoConstraints = NO;
    body_.hasVerticalScroller = YES;
    body_.hasHorizontalScroller = YES; // Narrower than the least width.
    body_.autohidesScrollers = YES;
    body_.scrollerStyle = NSScrollerStyleLegacy; // PLUG-109: visible while there is more.
    body_.borderType = NSNoBorder;
    body_.drawsBackground = NO;
    bodyDocument_ = [[CONVOLVER_FLIPPED_VIEW alloc] initWithFrame:body_.bounds];
    body_.documentView = bodyDocument_;
    stack_ = stack(@[], NSUserInterfaceLayoutOrientationVertical, 8);
    stack_.edgeInsets = NSEdgeInsetsMake(0, margin, 0, margin);
    [bodyDocument_ addSubview:stack_];
    widths_.view(stack_, layout::width);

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
    // EDGE-19.
    _folderItem = [_chooseButton.menu addItemWithTitle:@(words::choose_folder)
                                                action:@selector(chooseFolder:)
                                         keyEquivalent:@""];
    _folderItem.target = self;
    _folderItem.toolTip = @(folder_help);
    _previousItem = [_chooseButton.menu addItemWithTitle:@(words::previous_filter)
                                                  action:@selector(stepChosen:)
                                           keyEquivalent:@""];
    _nextItem = [_chooseButton.menu addItemWithTitle:@(words::next_filter)
                                              action:@selector(stepChosen:)
                                       keyEquivalent:@""];
    _previousItem.target = _nextItem.target = self;
    _previousItem.enabled = _nextItem.enabled = NO;
    const auto chevron = [](NSString* symbol, const char* name) {
        return [NSImage imageWithSystemSymbolName:symbol accessibilityDescription:@(name)];
    };
    _stepButtons = [NSSegmentedControl segmentedControlWithImages:@[
        chevron(@"chevron.left", words::previous_filter),
        chevron(@"chevron.right", words::next_filter)
    ]
                                                     trackingMode:NSSegmentSwitchTrackingMomentary
                                                           target:self
                                                           action:@selector(stepClicked:)];
    _stepButtons.translatesAutoresizingMaskIntoConstraints = NO;
    _stepButtons.accessibilityLabel = @"Filters in this folder";
    for (NSInteger i = 0; i < 2; ++i) {
        [_stepButtons setWidth:layout::step_button forSegment:i];
        [_stepButtons setEnabled:NO forSegment:i];
    }
    [_stepButtons setContentHuggingPriority:NSLayoutPriorityRequired
                             forOrientation:NSLayoutConstraintOrientationHorizontal];
    [_stepButtons setContentCompressionResistancePriority:NSLayoutPriorityRequired
                                           forOrientation:NSLayoutConstraintOrientationHorizontal];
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
    stretches(_filterNameField);
    _statusSymbol = [[NSImageView alloc] init];
    _statusSymbol.translatesAutoresizingMaskIntoConstraints = NO;
    _statusSymbol.imageScaling = NSImageScaleProportionallyUpOrDown;
    leave_out_picture(_statusSymbol); // The status word says it.
    [NSLayoutConstraint activateConstraints:@[
        [_statusSymbol.widthAnchor constraintEqualToConstant:symbol_size],
        [_statusSymbol.heightAnchor constraintEqualToConstant:symbol_size]
    ]];
    // PLUG-52 (jrp's look at the window, 26 November 2026): the word in
    // the label colour, which reads at any tone; the symbol carries the colour.
    _statusField = label([NSFont systemFontOfSize:[NSFont systemFontSize]
                                           weight:NSFontWeightSemibold],
                         [NSColor labelColor]);
    _statusField.accessibilityLabel = @"Status";
    _statusField.alignment = NSTextAlignmentLeft;
    [_statusField setContentCompressionResistancePriority:NSLayoutPriorityRequired
                                           forOrientation:NSLayoutConstraintOrientationHorizontal];
    // PLUG-116: a slot as wide as the widest ordinary word
    // (status_slot_words()), the word written from its start, so a change
    // of status moves neither it nor the name, and what of the line fits
    // (fitTopLine:) does not depend on the word. A rarer, wider word
    // widens it while it shows.
    CGFloat status_slot = 0;
    for (const auto& word : status_slot_words()) {
        _statusField.stringValue = ns(word);
        status_slot = std::max(status_slot, ceil(_statusField.fittingSize.width));
    }
    _statusField.stringValue = @"";
    [_statusField.widthAnchor constraintGreaterThanOrEqualToConstant:status_slot].active = YES;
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
        [top_line addView:_stepButtons inGravity:NSStackViewGravityLeading];
        [top_line setCustomSpacing:layout::before_steps afterView:_chooseButton];
        [top_line setCustomSpacing:layout::after_choose afterView:_stepButtons];
        [self registerForDraggedTypes:@[ NSPasteboardTypeFileURL ]];
    }
    [top_line addView:_filterNameField inGravity:NSStackViewGravityLeading];
    [top_line addView:badge inGravity:NSStackViewGravityTrailing];
    [top_line addView:_bypassButton inGravity:NSStackViewGravityTrailing];
    [top_line setCustomSpacing:layout::before_bypass afterView:badge];
    // PLUG-110: as wide as the rest, but never past the view's edge, so
    // Bypass stays in sight in a window the host keeps narrower than the
    // least width (the body then scrolls sideways): the name gives way
    // first, then the status (the problems area says it too), then Choose
    // Filter, each back as the window widens (fitTopLine:), so the line
    // never holds the host's window wider than it set it. (A stack view's
    // own detaching, or a clipping resistance below required, crashed
    // AppKit's layout engine here.)
    statusBadge_ = badge;
    top_line.translatesAutoresizingMaskIntoConstraints = NO;
    // As wide as the view itself, not the layout (fitTopLine:): wider, it
    // would pull a view the host set narrower back to the layout's width.
    // AU-26: weaker than a window's own size and a drag of its edge, where
    // Auto Layout sizes the window (GarageBand), or the width it had would
    // hold the window that wide; stronger than the stack's hugging.
    topWide_ = [top_line.widthAnchor constraintEqualToConstant:inner];
    topWide_.priority = NSLayoutPriorityDragThatCannotResizeWindow;
    topWide_.active = YES;
    topLine_ = top_line;
    [self addSubview:top_line];
    [self addSubview:body_];
    [NSLayoutConstraint activateConstraints:@[
        [top_line.topAnchor constraintEqualToAnchor:self.topAnchor constant:12],
        [top_line.leadingAnchor constraintEqualToAnchor:self.leadingAnchor constant:margin],
        [top_line.trailingAnchor constraintLessThanOrEqualToAnchor:self.trailingAnchor
                                                          constant:-margin],
        [body_.topAnchor constraintEqualToAnchor:top_line.bottomAnchor constant:10],
        [body_.leadingAnchor constraintEqualToAnchor:self.leadingAnchor],
        [body_.trailingAnchor constraintEqualToAnchor:self.trailingAnchor],
        [body_.bottomAnchor constraintEqualToAnchor:self.bottomAnchor],
        [stack_.topAnchor constraintEqualToAnchor:bodyDocument_.topAnchor],
        [stack_.leadingAnchor constraintEqualToAnchor:bodyDocument_.leadingAnchor],
    ]];
    [self updateFilterMenu];

    // PLUG-102: the problems area (DIAG-2's message box, under the
    // workspace bar, PLUG-110): the report's one problem, or a notice in its place, whole: the
    // headline, then what plays and why, Fix and Cause as labelled rows and
    // the note, scrolling past the height the window can give it
    // (frame_layout()); and the button for its fix. It
    // changes only with the report, never with the meters.
    problemSymbol_ = [[NSImageView alloc] init];
    problemSymbol_.translatesAutoresizingMaskIntoConstraints = NO;
    problemSymbol_.imageScaling = NSImageScaleProportionallyUpOrDown;
    leave_out_picture(problemSymbol_); // The words say what it is.
    [NSLayoutConstraint activateConstraints:@[
        [problemSymbol_.widthAnchor constraintEqualToConstant:symbol_size],
        [problemSymbol_.heightAnchor constraintEqualToConstant:symbol_size]
    ]];
    _problemFixButton = [NSButton buttonWithTitle:@"" target:self action:@selector(fixClicked:)];
    [_problemFixButton
        setContentCompressionResistancePriority:NSLayoutPriorityRequired
                                 forOrientation:NSLayoutConstraintOrientationHorizontal];
    // PLUG-118: confirmation under the fix's copy button so its name stays
    // fixed and its height never shifts while showing "Copied".
    _problemFixCopiedField = label(small_font(), secondary_text());
    _problemFixCopiedField.alignment = NSTextAlignmentRight;
    _problemFixCopiedField.selectable = NO;
    _problemFixCopiedField.accessibilityElement = NO;
    _problemFixCopiedField.stringValue = @(words::copied);
    const CGFloat copied_height = ceil(_problemFixCopiedField.fittingSize.height);
    [_problemFixCopiedField.heightAnchor constraintEqualToConstant:copied_height].active = YES;
    _problemFixCopiedField.stringValue = @"";
    _problemFixCopiedField.hidden = YES;
    // The words take the width the symbol and the widest fix leave, inside
    // the box's border.
    _problemFixButton.title = @(words::copy_diagnostics);
    const CGFloat words_width = wordsWidth_ =
        text_width - 2 - symbol_size - 8 - ceil(_problemFixButton.fittingSize.width) - 8;
    _problemFixButton.title = @"";
    _problemHeadlineField = wrapping([NSFont systemFontOfSize:[NSFont systemFontSize]
                                                       weight:NSFontWeightSemibold],
                                     [NSColor labelColor], words_width);
    widths_.prose_text(_problemHeadlineField);
    scroll_ = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, words_width, 40)];
    scroll_.hasVerticalScroller = YES;
    scroll_.autohidesScrollers = YES;
    // PLUG-110: a scroll bar that stays while there is more to read, small,
    // in room the text leaves for it (explanationWidth), so the text never
    // wraps anew as it comes and goes.
    scroll_.scrollerStyle = NSScrollerStyleLegacy;
    scroll_.verticalScroller.controlSize = NSControlSizeSmall;
    scroll_.borderType = NSNoBorder;
    scroll_.drawsBackground = NO;
    widths_.prose(scroll_, words_width);
    scrollHeight_ = [scroll_.heightAnchor constraintEqualToConstant:40];
    scrollHeight_.active = YES;
    _explanationView = [[NSTextView alloc] initWithFrame:NSMakeRect(0, 0, words_width, 40)];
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
    _explanationView.textContainer.containerSize = NSMakeSize(words_width, CGFLOAT_MAX);
    _explanationView.textContainer.widthTracksTextView = NO;        // fit sets it.
    _explanationView.accessibilityLabel = @(words::status_details); // DIAG-30
    // A file dropped on the text goes to the window, not into the text.
    [_explanationView unregisterDraggedTypes];
    scroll_.documentView = _explanationView;
    NSStackView* words_column =
        stack(@[ _problemHeadlineField, scroll_ ], NSUserInterfaceLayoutOrientationVertical, 4);
    widths_.prose(words_column, words_width);
    wordsColumn_ = words_column;
    _exampleButton = [[NSPopUpButton alloc] initWithFrame:NSZeroRect pullsDown:YES];
    [_exampleButton addItemWithTitle:@(words::try_an_example)];
    _exampleButton.menu.delegate = self;
    _exampleButton.menu.autoenablesItems = NO;
    static_cast<NSPopUpButtonCell*>(_exampleButton.cell).altersStateOfSelectedItem = NO;
    _exampleButton.accessibilityLabel = @(words::try_an_example);
    _exampleButton.toolTip = @(example_help);
    _problemChooseButton = [NSButton buttonWithTitle:@(words::choose_file)
                                              target:self
                                              action:@selector(chooseFilter:)];
    startRow_ = stack(@[ _exampleButton, _problemChooseButton ],
                      NSUserInterfaceLayoutOrientationHorizontal, 10);
    startRow_.hidden = YES;
    [words_column setCustomSpacing:10 afterView:scroll_];
    [words_column addArrangedSubview:startRow_];
    problemFixColumn_ = stack(@[ _problemFixButton, _problemFixCopiedField ],
                              NSUserInterfaceLayoutOrientationVertical, 2);
    problemFixColumn_.alignment = NSLayoutAttributeTrailing;
    problemFixColumn_.hidden = YES;
    NSStackView* problem_row = stack(@[], NSUserInterfaceLayoutOrientationHorizontal, 8);
    [problem_row addView:problemSymbol_ inGravity:NSStackViewGravityLeading];
    [problem_row addView:words_column inGravity:NSStackViewGravityLeading];
    [problem_row addView:problemFixColumn_ inGravity:NSStackViewGravityTrailing];
    problem_row.alignment = NSLayoutAttributeTop;
    problem_row.edgeInsets = NSEdgeInsetsMake(padding, padding, padding, padding);
    _problemsArea = [[NSBox alloc] init];
    _problemsArea.boxType = NSBoxCustom;
    _problemsArea.titlePosition = NSNoTitle;
    _problemsArea.cornerRadius = 6;
    _problemsArea.contentViewMargins = NSZeroSize;
    _problemsArea.borderWidth = 1; // A custom box's border takes room inside it.
    _problemsArea.translatesAutoresizingMaskIntoConstraints = NO;
    _problemsArea.hidden = YES;
    [_problemsArea.contentView addSubview:problem_row];
    [NSLayoutConstraint activateConstraints:@[
        [problem_row.topAnchor constraintEqualToAnchor:_problemsArea.contentView.topAnchor],
        [problem_row.bottomAnchor constraintEqualToAnchor:_problemsArea.contentView.bottomAnchor],
        [problem_row.leadingAnchor constraintEqualToAnchor:_problemsArea.contentView.leadingAnchor],
        [problem_row.trailingAnchor
            constraintEqualToAnchor:_problemsArea.contentView.trailingAnchor]
    ]];
    // TEST-8: a row aligned to the top holds its views off the bottom only
    // weakly, so the explanation ran to the box's bottom border (1 point
    // from it at 560 by 640 with a refused file): the padding below the
    // words, the row's tallest part, is required. (The symbol and the fix
    // are shorter; the fix, which the row detaches when hidden, could not
    // keep a constraint of its own.)
    [problem_row.bottomAnchor constraintGreaterThanOrEqualToAnchor:words_column.bottomAnchor
                                                          constant:padding]
        .active = YES;
    widths_.prose(_problemsArea, inner); // The fix stays by the words.
    [self add:_problemsArea after:layout::under_problem];
    // A line across the window sets the problem, which is the whole
    // plug-in's, apart from the workspace.
    problemLine_ = separator();
    problemLine_.hidden = YES;
    widths_.view(problemLine_, inner);
    [self add:problemLine_ after:0];

    // The filter described, with the watch note (PLUG-76) at the end of the
    // same line, so toggling watching never shifts anything. PLUG-110: the
    // first line of the body, and its room is kept with nothing to say, so
    // the bar under it never moves.
    _descriptionField = label(body_font(), [NSColor labelColor]);
    _descriptionField.accessibilityLabel = @"Filter description";
    stretches(_descriptionField);
    // A label (label()) with a cell of its own, whose words fitWatchNote cuts.
    CONVOLVER_NOTE_CELL* noteCell = [[CONVOLVER_NOTE_CELL alloc] initTextCell:@""];
    noteCell.font = small_font();
    noteCell.textColor = secondary_text();
    noteCell.selectable = YES;
    noteCell.lineBreakMode = NSLineBreakByTruncatingTail;
    noteCell.usesSingleLineMode = YES;
    _watchNoteField = [[NSTextField alloc] initWithFrame:NSZeroRect];
    _watchNoteField.cell = noteCell;
    _watchNoteField.translatesAutoresizingMaskIntoConstraints = NO;
    _watchNoteField.accessibilityElement = NO;
    watchNoteWidth_ = [_watchNoteField.widthAnchor constraintEqualToConstant:0];
    descriptionRow_ = stack(@[], NSUserInterfaceLayoutOrientationHorizontal, note_gap);
    [descriptionRow_ addView:_descriptionField inGravity:NSStackViewGravityLeading];
    [descriptionRow_ addView:_watchNoteField inGravity:NSStackViewGravityTrailing];
    descriptionRow_.alignment = NSLayoutAttributeFirstBaseline;
    widths_.view(descriptionRow_, inner);
    [descriptionRow_.heightAnchor
        constraintEqualToConstant:ceil(_descriptionField.fittingSize.height)]
        .active = YES;
    [stack_ insertArrangedSubview:descriptionRow_ atIndex:0];
    [stack_ setCustomSpacing:layout::under_description afterView:descriptionRow_];

    // EDGE-4: the two filters compared, over it, while there are two.
    __weak CONVOLVER_DIAGNOSTIC_VIEW* weakOwner = self;
    _comparisonRow = [[CONVOLVER_COMPARISON_ROW alloc] initWithWidth:inner];
    _comparisonRow.edited = ^(const convolver::ComparisonEdit& edit) {
      [weakOwner sendComparison:edit];
    };
    _comparisonRow.blindStarts = ^(const convolver::ComparisonEdit& edit) {
      [weakOwner startBlind:edit];
    };
    [stack_ insertArrangedSubview:_comparisonRow atIndex:0];

    // The workspace bar (decision 22): "Show:" and a native segmented
    // control, centred: Response, Speakers, Reverb and Details (decision 24).
    // Each segment has the same fixed width, with room for the warning
    // symbol Speakers carries while samples have gone over full scale, so
    // the symbol coming and going moves nothing.
    NSMutableArray<NSString*>* names = [NSMutableArray array];
    for (const auto workspace : workspaces)
        [names addObject:@(workspace_name(workspace, true))];
    _workspaceBar = [NSSegmentedControl segmentedControlWithLabels:names
                                                      trackingMode:NSSegmentSwitchTrackingSelectOne
                                                            target:self
                                                            action:@selector(workspaceChosen:)];
    _workspaceBar.translatesAutoresizingMaskIntoConstraints = NO;
    _workspaceBar.accessibilityLabel = @"Show";
    CGFloat segment = 0;
    for (NSString* name in [names arrayByAddingObject:@(words::outputs)])
        segment = std::max(
            segment,
            ceil([name sizeWithAttributes:@{NSFontAttributeName : _workspaceBar.font}].width));
    segmentWide_ = segment + symbol_size + 20;
    [self sizeSegments];
    NSTextField* show = label(body_font(), [NSColor labelColor]);
    show.stringValue = @(words::show);
    show.selectable = NO;
    show.accessibilityElement = NO; // The bar's own name says it.
    NSStackView* bar = stack(@[], NSUserInterfaceLayoutOrientationHorizontal, 8);
    [bar addView:show inGravity:NSStackViewGravityCenter];
    [bar addView:_workspaceBar inGravity:NSStackViewGravityCenter];
    widths_.view(bar, inner);
    bar_ = bar;
    // EDGE-2: the box at the end of its line, outside the stack, so that the
    // bar stays in the middle and ticking it moves nothing under the pointer.
    _besideButton = [NSButton checkboxWithTitle:@(beside_title(true).c_str())
                                         target:self
                                         action:@selector(besideToggled:)];
    _besideButton.toolTip = @(beside_help);
    _besideButton.hidden = YES;
    _besideButton.translatesAutoresizingMaskIntoConstraints = NO;
    [bar addSubview:_besideButton];
    [NSLayoutConstraint activateConstraints:@[
        [_besideButton.trailingAnchor constraintEqualToAnchor:bar.trailingAnchor],
        [_besideButton.centerYAnchor constraintEqualToAnchor:_workspaceBar.centerYAnchor],
    ]];
    // PLUG-110: above the problem, so one coming or going moves the bar not
    // at all.
    [stack_ insertArrangedSubview:bar atIndex:2];
    [stack_ setCustomSpacing:layout::under_bar afterView:bar];

    // PLUG-110: the workspace, 12 points under the bar: one of the four,
    // whole, in a scroll view that has the height between the bar and
    // playback, so the bar stays where it is and the workspace scrolls as
    // one. Its scroll bar stands in the right margin and stays visible
    // while there is more to read (PLUG-109).
    const CGFloat scroller = [NSScroller scrollerWidthForControlSize:NSControlSizeRegular
                                                       scrollerStyle:NSScrollerStyleLegacy];
    workspaceScroll_ = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, inner + scroller, 200)];
    workspaceScroll_.translatesAutoresizingMaskIntoConstraints = NO;
    workspaceScroll_.hasVerticalScroller = YES;
    workspaceScroll_.autohidesScrollers = YES;
    workspaceScroll_.scrollerStyle = NSScrollerStyleLegacy;
    workspaceScroll_.borderType = NSNoBorder;
    workspaceScroll_.drawsBackground = NO;
    widths_.view(workspaceScroll_, inner + scroller);
    workspaceDocument_ =
        [[CONVOLVER_FLIPPED_VIEW alloc] initWithFrame:NSMakeRect(0, 0, inner, 200)];
    workspaceScroll_.documentView = workspaceDocument_;
    workspaces_ = stack(@[], NSUserInterfaceLayoutOrientationVertical, 0);
    [workspaceDocument_ addSubview:workspaces_];
    widths_.view(workspaces_, inner);
    [NSLayoutConstraint activateConstraints:@[
        [workspaces_.topAnchor constraintEqualToAnchor:workspaceDocument_.topAnchor],
        [workspaces_.leadingAnchor constraintEqualToAnchor:workspaceDocument_.leadingAnchor],
    ]];
    [bodyDocument_ addSubview:workspaceScroll_];
    workspaceHeight_ = [workspaceScroll_.heightAnchor constraintEqualToConstant:200];
    [NSLayoutConstraint activateConstraints:@[
        [workspaceScroll_.topAnchor constraintEqualToAnchor:stack_.bottomAnchor
                                                   constant:layout::above_workspace],
        [workspaceScroll_.leadingAnchor constraintEqualToAnchor:bodyDocument_.leadingAnchor
                                                       constant:margin],
    ]];

    // PLUG-119: the cues over its edges, beside its scroll bar.
    cueAbove_ = [[CONVOLVER_EDGE_CUE alloc] initWithFrame:NSZeroRect];
    cueBelow_ = [[CONVOLVER_EDGE_CUE alloc] initWithFrame:NSZeroRect];
    cueAbove_.above = YES;
    cueHeights_ = @[
        [cueAbove_.heightAnchor constraintEqualToConstant:more_fade],
        [cueBelow_.heightAnchor constraintEqualToConstant:more_fade]
    ];
    [NSLayoutConstraint activateConstraints:cueHeights_];
    for (CONVOLVER_EDGE_CUE* cue in @[ cueAbove_, cueBelow_ ]) {
        cue.hidden = YES;
        cue.accessibilityElement = NO; // The scroll bar says it.
        [bodyDocument_ addSubview:cue];
        widths_.view(cue, inner);
        [NSLayoutConstraint activateConstraints:@[
            [cue.leadingAnchor constraintEqualToAnchor:workspaceScroll_.leadingAnchor],
            cue.above ? [cue.topAnchor constraintEqualToAnchor:workspaceScroll_.topAnchor]
                      : [cue.bottomAnchor constraintEqualToAnchor:workspaceScroll_.bottomAnchor]
        ]];
    }
    workspaceScroll_.contentView.postsBoundsChangedNotifications = YES;
    [NSNotificationCenter.defaultCenter addObserver:self
                                           selector:@selector(workspaceScrolled:)
                                               name:NSViewBoundsDidChangeNotification
                                             object:workspaceScroll_.contentView];

    // EDGE-2 step 7: Response, the filter's plot and what it shows
    // (response_workspace.h), the workspace the window opens on.
    _responseWorkspace = [[CONVOLVER_RESPONSE_WORKSPACE alloc] initWithWidth:inner];
    _responseWorkspace.pasteboard = _pasteboard;
    __weak CONVOLVER_DIAGNOSTIC_VIEW* weakView = self;
    _responseWorkspace.heightChanged = ^{
      [weakView fit];
    };
    _responseWorkspace.speakerChanged = ^{
      [weakView responseSpeakerChanged];
    };
    [workspaces_ addArrangedSubview:_responseWorkspace];

    settings_ = [[CONVOLVER_SETTING_ROWS alloc] initWithSettings:settings
                                                          chosen:^{
                                                            [weakView choiceChanged];
                                                          }];

    // Speakers (PLUG-10, PLUG-102, EDGE-20): the outputs with their levels
    // and the settings made here (outputs_workspace.h).
    _speakersWorkspace = [[CONVOLVER_OUTPUTS_WORKSPACE alloc] initWithWidth:inner];
    _speakersWorkspace.changed = ^{
      [weakView refresh];
    };
    _speakersWorkspace.chosen = ^(std::size_t output) {
      [weakView speakerChosen:output];
    };
    _speakersWorkspace.clearPeaks = ^{
      [weakView clearPeaks:nil];
    };
    [workspaceDocument_ addSubview:_speakersWorkspace];
    speakersLeft_ =
        [_speakersWorkspace.leadingAnchor constraintEqualToAnchor:workspaceDocument_.leadingAnchor];
    [NSLayoutConstraint activateConstraints:@[
        [_speakersWorkspace.topAnchor constraintEqualToAnchor:workspaceDocument_.topAnchor],
        speakersLeft_,
    ]];
    speakersLeast_ = _speakersWorkspace.leastWidth;

    // Reverb (EDGE-14, EDGE-26): Match loudness and Width.
    _reverbWorkspace = [[CONVOLVER_REVERB_WORKSPACE alloc] initWithWidth:inner rows:settings_];
    [workspaces_ addArrangedSubview:_reverbWorkspace];

    // Details: which instance this is, Host and signal, and the folded
    // Technical details. The problem is in the problems area only.
    NSStackView* details = stack(@[], NSUserInterfaceLayoutOrientationVertical, 8);
    widths_.view(details, inner);
    _titleField = label(small_font(), secondary_text());
    stretches(_titleField);
    [details addArrangedSubview:_titleField];
    [self addListTo:details];
    [details addArrangedSubview:heading(words::host_and_signal)]; // DIAG-28
    audio_ = stack(@[], NSUserInterfaceLayoutOrientationVertical, 3);
    widths_.view(audio_, inner);
    [details addArrangedSubview:audio_];
    [details setCustomSpacing:12 afterView:audio_];
    _audioLabels = @[];
    _audioValues = @[];
    // Reference material for problem reports, folded away and smaller.
    _referenceButton = disclosure(self, @selector(referenceToggled:), words::technical_details);
    NSTextField* caption = label(small_font(), secondary_text());
    caption.stringValue = @(words::technical_details);
    caption.selectable = NO;
    [caption setAccessibilityElement:NO]; // The disclosure already has this name.
    // Copy Diagnostics and Show Log on the same row as the section they
    // belong with, Show Log rightmost, rather than in a bar along the bottom.
    // PLUG-99: one size smaller for both buttons so Choose Filter stands out,
    // leaving the disclosure and its label as they are.
    _diagnosticsButton = [NSButton buttonWithTitle:@(words::copy_diagnostics)
                                            target:self
                                            action:@selector(putDiagnosticsOnPasteboard:)];
    _diagnosticsButton.controlSize = NSControlSizeSmall;
    _diagnosticsButton.font = small_font();
    _diagnosticsButton.toolTip = @(diagnostics_help);
    _logButton = [NSButton buttonWithTitle:@"Show Log in Finder"
                                    target:self
                                    action:@selector(showLog:)];
    _logButton.controlSize = NSControlSizeSmall;
    _logButton.font = small_font();
    _logButton.toolTip = ns(log_help("the Finder"));
    // PLUG-118: Copy Diagnostics keeps its title; confirmation shows beside it.
    _diagnosticsCopiedField = label(small_font(), secondary_text());
    _diagnosticsCopiedField.alignment = NSTextAlignmentRight;
    _diagnosticsCopiedField.selectable = NO;
    _diagnosticsCopiedField.accessibilityElement = NO;
    _diagnosticsCopiedField.stringValue = @"";
    NSStackView* reference = stack(@[], NSUserInterfaceLayoutOrientationHorizontal, 4);
    [reference addView:_referenceButton inGravity:NSStackViewGravityLeading];
    [reference addView:caption inGravity:NSStackViewGravityLeading];
    [reference addView:_diagnosticsCopiedField inGravity:NSStackViewGravityTrailing];
    [reference addView:_diagnosticsButton inGravity:NSStackViewGravityTrailing];
    [reference addView:_logButton inGravity:NSStackViewGravityTrailing];
    [reference setCustomSpacing:8 afterView:_diagnosticsCopiedField];
    [reference setCustomSpacing:12 afterView:_diagnosticsButton];
    widths_.prose(reference, inner); // Its buttons stay by the text.
    [details addArrangedSubview:reference];
    [details setCustomSpacing:0 afterView:reference];
    // PLUG-110: Technical details whole, in the workspace that scrolls,
    // rather than a scroll view of its own inside it.
    _referenceField = wrapping(small_font(), secondary_text(), inner);
    _referenceField.allowsEditingTextAttributes = YES; // Keeps the tab stops when selected.
    _referenceField.hidden = YES;
    _referenceField.accessibilityLabel = @(words::technical_details); // DIAG-28: as its disclosure.
    widths_.prose_text(_referenceField);
    [details addArrangedSubview:_referenceField];
    _detailsWorkspace = details;
    [workspaces_ addArrangedSubview:details];

    // Playback (PLUG-110): the settings (setting_rows.h), each a row of the
    // form, under a separator, 12 points under the workspace and over the
    // bottom edge, at a height that never changes.
    playback_ = stack(@[], NSUserInterfaceLayoutOrientationVertical, 12);
    playback_.edgeInsets = NSEdgeInsetsMake(0, margin, 0, margin);
    [bodyDocument_ addSubview:playback_];
    widths_.view(playback_, layout::width);
    playbackBottom_ = [playback_.bottomAnchor constraintEqualToAnchor:bodyDocument_.bottomAnchor
                                                             constant:-12];
    [NSLayoutConstraint activateConstraints:@[
        [playback_.topAnchor constraintEqualToAnchor:workspaceScroll_.bottomAnchor constant:12],
        [playback_.leadingAnchor constraintEqualToAnchor:bodyDocument_.leadingAnchor],
        playbackBottom_,
    ]];
    if (settings.count) {
        NSBox* line = separator();
        widths_.view(line, inner);
        [playback_ addArrangedSubview:line];
    }
    mix_ = NSNotFound;
    _mixNoteField = wrapping(small_font(), secondary_text(), layout::form_content);
    widths_.prose_text(_mixNoteField);
    for (NSUInteger i = 0; i < settings_.rows.count; ++i) {
        if ([settings_ joinsRowBefore:i])
            continue; // PLUG-50: Gain mode, already in the Gain row.
        if (settings_.rows[i] == settings_.widthRow || settings_.rows[i] == settings_.matchButton)
            continue; // In Reverb.
        if (settings[i].kind == ConvolverSettingKind::latency && settings_.filterDelayNoteField) {
            // EDGE-13: why the filter's delay is not reported, in a slot of
            // its own over Latency that takes the place of the gap there.
            NSTextField* note = settings_.filterDelayNoteField;
            delaySlot_ = [note.heightAnchor constraintEqualToConstant:0];
            delaySlot_.active = YES;
            if (NSView* above = playback_.arrangedSubviews.lastObject)
                [playback_ setCustomSpacing:2 afterView:above];
            NSStackView* over = [self formRow:@"" content:note];
            [playback_ addArrangedSubview:over];
            [playback_ setCustomSpacing:2 afterView:over];
        }
        NSStackView* row = [self formRow:settings[i].name content:settings_.rows[i]];
        [playback_ addArrangedSubview:row];
        if (settings[i].kind == ConvolverSettingKind::latency) {
            // PLUG-119: its name as small and quiet as the rest of its line.
            NSTextField* title = static_cast<NSTextField*>(row.arrangedSubviews.firstObject);
            title.font = small_font();
            title.textColor = secondary_text();
        }
        if (settings[i].kind == ConvolverSettingKind::mix) {
            // PLUG-23: with no dry signal, a note under Mix says why it has
            // no effect. PLUG-110: its slot is always there, 4 points under
            // Mix (PLUG-77), at the height of the longest note, so the note
            // coming or going moves nothing.
            mix_ = i;
            mixRow_ = row;
            mixSlot_ = [_mixNoteField.heightAnchor constraintEqualToConstant:0];
            mixSlot_.active = YES;
            [playback_ setCustomSpacing:4 afterView:row];
            [playback_ addArrangedSubview:[self formRow:@"" content:_mixNoteField]];
        } else if (settings[i].kind == ConvolverSettingKind::gain && settings_.gainNoteField) {
            // PLUG-110: the note under the Gain row the same, in its own slot.
            gainNoteField_ = settings_.gainNoteField;
            gainSlot_ = [gainNoteField_.heightAnchor constraintEqualToConstant:0];
            gainSlot_.active = YES;
            [playback_ setCustomSpacing:4 afterView:row];
            [playback_ addArrangedSubview:[self formRow:@"" content:gainNoteField_]];
        }
    }
    // Beside Latency the slot is the row's height, so a note of one line
    // stands level with the menu, which stays still.
    latencyNoteField_ = settings_.latencyNoteField;
    if (latencyNoteField_) {
        latencySlot_ = [latencyNoteField_.superview.heightAnchor constraintEqualToConstant:0];
        latencySlot_.active = YES;
    }
    _settingSliders = settings_.sliders;
    _settingMenus = settings_.menus;
    _settingValues = settings_.values;
    [self measureSlot];
    for (NSTextField* value in settings_.values)
        if (value.preferredMaxLayoutWidth > 0)
            widths_.prose_text(value); // The notes under Gain and beside Latency.
    if (settings_.filterDelayNoteField)
        widths_.prose_text(settings_.filterDelayNoteField);
    [self setContentWidth:opening_width - 2 * margin];

    [self updateWorkspaces];
    [self refresh];
    // PLUG-110: the opening size, now that the least height can be measured.
    // A size the screen or the least height limits is not the user's, so
    // it is not remembered (sized_ stays NO). The view has no window
    // yet: the main screen is the one with the key window, the host's.
    NSRect screen = NSScreen.mainScreen.visibleFrame;
    const auto opening = opening_size({static_cast<double>(remembered.window_width),
                                       static_cast<double>(remembered.window_height)},
                                      {NSWidth(screen), NSHeight(screen)}, [self leastHeight]);
    building_ = NO;
    [self setFrameSize:NSMakeSize(opening.width, opening.height)];
    // AU-26: where Auto Layout decides the view's size, it is the opening
    // size. The Audio Unit's view resizes with its host's window
    // (autoresizingMask), so its frame no longer fixes its size, and a host
    // that sizes its window to the view's fitting size (GarageBand, which
    // runs the view in another process) otherwise got the top line's
    // alone, 46 points high in the window test, with everything under it
    // hidden. The
    // constraints are weaker (NSLayoutPriorityDefaultLow) than a window's
    // own size and stronger than fitting's, so a size the host or the user
    // gives the window still wins, and nothing the view shows changes them
    // (PLUG-110). An intrinsic content size did not do it: the window
    // test's fitting size stayed the top line's.
    NSLayoutConstraint* wide = [self.widthAnchor constraintEqualToConstant:opening.width];
    NSLayoutConstraint* high = [self.heightAnchor constraintEqualToConstant:opening.height];
    wide.priority = high.priority = NSLayoutPriorityDefaultLow;
    [NSLayoutConstraint activateConstraints:@[ wide, high ]];
    return self;
}

// Adds `view` to the top under the others, with `space` points before the next.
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
    widths_.prose(row, inner); // EDGE-2: label, control and value stay together.
    return row;
}

// PLUG-110 (the stable frame): lays the window out for the size it has,
// which only the user or the host changes; nothing it shows changes the
// view's frame. frame_layout() shares the height out: the top line keeps
// the top edge and playback the bottom edge; the problems area's
// explanation gives up height down to what it keeps, the plot down to its
// least, then the workspace scrolls as one; below the least height the
// whole body scrolls under the top line.
- (void)fit {
    if (building_ || fitHeld_)
        return;
    ++_fitCount;
    const NSSize size = self.frame.size;
    [topLine_ layoutSubtreeIfNeeded];
    const CGFloat top_line = 12 + ceil(topLine_.fittingSize.height) + 10;
    // The rest of the top, with the explanation at none. PLUG-118: when an
    // explanation is shown, its height (>= 3 lines) always governs the box
    // over problemFixColumn_, so hide _problemFixCopiedField during this
    // zero-explanation pass to avoid inflating `top`.
    const BOOL explained = !_problemsArea.hidden && !scroll_.hidden;
    const BOOL copied_was_shown = !_problemFixCopiedField.hidden;
    if (explained && copied_was_shown)
        _problemFixCopiedField.hidden = YES;
    scrollHeight_.constant = 0;
    [stack_ layoutSubtreeIfNeeded]; // The texts at the width they now have.
    [self fitWatchNote];
    const CGFloat top = ceil(stack_.fittingSize.height) + layout::above_workspace;
    if (explained && copied_was_shown)
        _problemFixCopiedField.hidden = NO;
    _explanationView.textContainer.containerSize = NSMakeSize([self explanationWidth], CGFLOAT_MAX);
    const auto e = explained ? explanation_heights([self explanationHeight], [self explanationKept],
                                                   [self lines:3 of:body_font()])
                             : ExplanationHeights{};
    // The workspace whole, its plot at its own height.
    const BOOL plot = !_responseWorkspace.hidden;
    _responseWorkspace.plotHeight = plot_height;
    _responseWorkspace.beforePlot = 0;
    // EDGE-20: Speakers' list stands in the plot's place, its rows all in
    // view where there is room. It keeps its height here, as a list made
    // taller for a moment would lose the place the reader scrolled it to.
    // Beside Response (EDGE-2) it has its own height, set below.
    const BOOL speakers = !_speakersWorkspace.hidden;
    const BOOL list = speakers && !plot;
    const CGFloat rows = speakers ? _speakersWorkspace.naturalListHeight : 0;
    [workspaceDocument_ layoutSubtreeIfNeeded];
    const CGFloat workspace =
        list ? ceil(_speakersWorkspace.fittingSize.height) + rows - _speakersWorkspace.listHeight
             : ceil(workspaces_.fittingSize.height);
    const CGFloat above_plot =
        plot ? NSMinY([_responseWorkspace.plot convertRect:_responseWorkspace.plot.bounds
                                                    toView:workspaceDocument_])
             : 0;
    const CGFloat playback = [self playbackHeight];
    const auto response = _responseWorkspace.content;
    const BOOL drawn = plot && response.message.empty();
    // PLUG-117: what changed since the last layout decides whether it is
    // kept.
    const FrameKey key{.width = size.width,
                       .height = size.height,
                       .scale = 1,
                       .top = top,
                       .message = messageCount_,
                       .workspace = static_cast<std::size_t>(showing_.workspace),
                       .beside = showing_.beside,
                       .filter = plot && !response.nothing,
                       .drawn = drawn == YES,
                       .view = static_cast<int>(response.view),
                       .input = response.input,
                       .caption = plot ? _responseWorkspace.captionHeight : 0,
                       .outputs = speakers ? _speakersWorkspace.rows.count : 0};
    const FrameChange change = frame_change(laidKey_, key);
    const BOOL held = laid_ && keeps_layout(change);
    const BOOL refill = held && change == FrameChange::choice;
    // Narrower than the layout, the body scrolls sideways, its scroller
    // taking from the height.
    const CGFloat layout_width = std::max(size.width, window_width(size.width));
    const CGFloat sideways = size.width < layout_width
                                 ? [NSScroller scrollerWidthForControlSize:NSControlSizeRegular
                                                             scrollerStyle:NSScrollerStyleLegacy]
                                 : 0;
    const auto f = frame_layout({.height = size.height - sideways,
                                 .top_line = top_line,
                                 .top = top,
                                 .explanation = e.whole,
                                 .keep = e.keep,
                                 .least_keep = e.least_keep,
                                 .workspace = workspace,
                                 .plot = plot ? plot_height : rows,
                                 .plot_least = plot ? least_plot_height(response) : least_plot,
                                 .above_plot = above_plot,
                                 .plot_whole = plot ? _responseWorkspace.shortestPlot : 0,
                                 .list = list == YES,
                                 .playback = playback,
                                 .held = held ? &*laid_ : nullptr,
                                 .refill = refill == YES});
    scrollHeight_.constant = explained ? floor(f.explanation) : 0;
    for (NSLayoutConstraint* cue in cueHeights_)
        cue.constant = f.fade;
    if (plot) {
        _responseWorkspace.plotHeight = floor(f.plot);
        _responseWorkspace.fade = f.fade;
        _responseWorkspace.beforePlot = ceil(f.before_plot);
    } else if (list)
        _speakersWorkspace.listHeight = floor(f.plot);
    if (plot && f.forced)
        [self fitSpeakersBeside:0];
    // Playback keeps the bottom edge, or below the least the workspace is
    // whole and the body scrolls.
    if (f.forced) {
        playbackBottom_.active = NO;
        workspaceHeight_.constant = std::max<CGFloat>(ceil(f.content), [self workspaceNeeds]);
        workspaceHeight_.active = YES;
    } else {
        workspaceHeight_.active = NO;
        playbackBottom_.active = YES;
    }
    const CGFloat below = std::max<CGFloat>(0, size.height - sideways - top_line);
    [bodyDocument_ setFrameSize:NSMakeSize(layout_width, f.forced ? ceil(f.body) : below)];
    [self layoutSubtreeIfNeeded];
    // What rounding left between the workspace's height and its content
    // goes to the plot, while the workspace does not scroll, or to the list
    // while it does.
    if ((plot || rows > 0) && (!held || refill) && !f.forced && !f.workspace_scrolls()) {
        [workspaceDocument_ layoutSubtreeIfNeeded];
        const CGFloat left = NSHeight(workspaceScroll_.contentView.bounds) -
                             ceil((plot ? workspaces_ : _speakersWorkspace).fittingSize.height);
        if (!plot)
            _speakersWorkspace.listHeight =
                std::min(std::max(_speakersWorkspace.listHeight + left, 0.0), rows);
        else if (_responseWorkspace.plotHeight + left >= least_plot_height(response))
            _responseWorkspace.plotHeight = _responseWorkspace.plotHeight + left;
    }
    if (plot && !f.forced)
        [self fitSpeakersBeside:NSHeight(workspaceScroll_.contentView.bounds)];
    [self sizeWorkspaceDocument];
    if (f.forced) {
        // The body as tall as what it holds, so all of it can be reached.
        [self layoutSubtreeIfNeeded];
        [bodyDocument_ setFrameSize:NSMakeSize(layout_width, NSMaxY(playback_.frame) + 12)];
    }
    [self keepPlace:body_];
    [self layoutSubtreeIfNeeded];
    // What is in view now, held until the size, the message or the
    // workspace changes.
    laid_ = f;
    laid_->explanation = scrollHeight_.constant;
    laid_->plot = plot       ? _responseWorkspace.plotHeight
                  : speakers ? _speakersWorkspace.listHeight
                             : 0;
    laid_->before_plot = plot ? _responseWorkspace.beforePlot : 0;
    laidKey_ = key;
}

// EDGE-2: the list of the Speakers beside Response, in a workspace `room` high:
// from the room alone, so that what Response opens or closes moves nothing in
// Speakers (column_list_height()).
- (void)fitSpeakersBeside:(CGFloat)room {
    const CGFloat rows = _speakersWorkspace.naturalListHeight;
    if (_speakersWorkspace.hidden || rows == 0)
        return;
    [_speakersWorkspace layoutSubtreeIfNeeded];
    const CGFloat rest =
        ceil(_speakersWorkspace.fittingSize.height) - _speakersWorkspace.listHeight;
    _speakersWorkspace.listHeight = floor(column_list_height(room, rest, rows));
}

// The height of the workspaces shown, the taller of two side by side.
- (CGFloat)workspaceNeeds {
    [workspaceDocument_ layoutSubtreeIfNeeded];
    CGFloat most = 0;
    if (!_responseWorkspace.hidden || !_detailsWorkspace.hidden)
        most = ceil(workspaces_.fittingSize.height);
    if (!_speakersWorkspace.hidden)
        most = std::max<CGFloat>(most, ceil(_speakersWorkspace.fittingSize.height));
    return most;
}

// The workspace's document as tall as the workspace shown, at the place
// the reader had (keepPlace:): a refresh never scrolls it.
- (void)sizeWorkspaceDocument {
    [workspaceDocument_ setFrameSize:NSMakeSize(widths_.now(), [self workspaceNeeds])];
    [self keepPlace:workspaceScroll_];
    [self showCues];
}

- (void)workspaceScrolled:(NSNotification*)notification {
    static_cast<void>(notification);
    [self showCues];
}

// PLUG-119: whether the workspace has more beyond each edge, by more than
// rounding leaves.
- (void)showCues {
    const NSRect seen = workspaceScroll_.contentView.bounds;
    cueAbove_.hidden = NSMinY(seen) < 1;
    cueBelow_.hidden = NSMaxY(seen) > NSHeight(workspaceDocument_.frame) - 1;
}

- (BOOL)moreAbove {
    return !cueAbove_.hidden;
}

- (BOOL)moreBelow {
    return !cueBelow_.hidden;
}

// Keeps `scroll` at the same distance from its document's top, within what
// the document now has (it is flipped).
- (void)keepPlace:(NSScrollView*)scroll {
    NSClipView* clip = scroll.contentView;
    [clip scrollToPoint:[clip constrainBoundsRect:clip.bounds].origin];
    [scroll reflectScrolledClipView:clip];
}

// The explanation's lines: as wide as its area less its scroll bar, with a
// little room between them.
- (CGFloat)explanationWidth {
    return std::max<CGFloat>(0, NSWidth(scroll_.frame) - 4 -
                                    [NSScroller scrollerWidthForControlSize:NSControlSizeSmall
                                                              scrollerStyle:NSScrollerStyleLegacy]);
}

// The explanation's whole height at its width.
- (CGFloat)explanationHeight {
    NSLayoutManager* layout = _explanationView.layoutManager;
    [layout ensureLayoutForTextContainer:_explanationView.textContainer];
    return std::max<CGFloat>(
        17, ceil(NSHeight([layout usedRectForTextContainer:_explanationView.textContainer])));
}

// The height of what of the explanation stays in view however short the
// window (kept_message(): what still plays, why the file was refused and
// the fix, all before Cause and the note in message_text()).
- (CGFloat)explanationKept {
    if (!messageShown_)
        return 0;
    NSTextStorage* storage =
        [[NSTextStorage alloc] initWithAttributedString:message_text(kept_message(*messageShown_))];
    NSLayoutManager* layout = [[NSLayoutManager alloc] init];
    NSTextContainer* container = [[NSTextContainer alloc]
        initWithSize:NSMakeSize(_explanationView.textContainer.size.width, CGFLOAT_MAX)];
    container.lineFragmentPadding = 0;
    [layout addTextContainer:container];
    [storage addLayoutManager:layout];
    [layout ensureLayoutForTextContainer:container];
    return ceil(NSHeight([layout usedRectForTextContainer:container]));
}

// `count` lines of `font`, as a text view sets them.
- (CGFloat)lines:(CGFloat)count of:(NSFont*)font {
    return ceil(count * [[[NSLayoutManager alloc] init] defaultLineHeightForFont:font]);
}

// Playback's height, the gaps above and below it included: fixed, since
// its notes have slots of their own.
- (CGFloat)playbackHeight {
    [playback_ layoutSubtreeIfNeeded];
    return ceil(playback_.fittingSize.height) + 24;
}

// PLUG-110: the least height the window gives its host, from the
// controls' measured sizes at the system's text size, never from what
// shows (least_height()): the box's border, padding and the gap under its
// headline; lines of the headline's, the explanation's and the
// description's fonts.
- (CGFloat)leastHeight {
    [topLine_ layoutSubtreeIfNeeded];
    [bar_ layoutSubtreeIfNeeded];
    return least_height({.top_line = 12 + ceil(topLine_.fittingSize.height) + 10,
                         .bar = ceil(bar_.fittingSize.height),
                         .headline = [self lines:1
                                              of:[NSFont systemFontOfSize:[NSFont systemFontSize]
                                                                   weight:NSFontWeightSemibold]],
                         .box = 2 + 2 * padding + 4,
                         .three_lines = [self lines:3 of:body_font()],
                         .description = ceil(descriptionRow_.fittingSize.height),
                         .playback = [self playbackHeight]});
}

// EDGE-2: the width of everything inside the margins. Each view that
// follows it is set (widths_), the Audio rows are made again at it, and
// Response lays its plot, legend and options out for it; the notes' slots
// are measured again (measureSlot).
- (void)setContentWidth:(CGFloat)wide {
    if (wide == widths_.now())
        return;
    widths_.set(wide);
    [self measureSlot];
    [_comparisonRow setWidth:wide];
    [self setColumns];
    [_reverbWorkspace setWidth:wide];
    if (shown_)
        [self showAudio:shown_->audio];
}

// EDGE-2: Response's width and Speakers': the workspace's, or side by side
// Speakers its least and Response the rest.
- (void)setColumns {
    const CGFloat wide = widths_.now();
    const BOOL beside = [self shownNow].beside;
    const CGFloat response = wide - (beside ? speakersLeast_ + layout::column_gap : 0);
    [_responseWorkspace setWidth:response];
    speakersLeft_.constant = beside ? response + layout::column_gap : 0;
    _speakersWorkspace.beside = beside;
    [_speakersWorkspace setWidth:beside ? speakersLeast_ : wide];
}

- (BOOL)besideFits {
    return speakers_fit_beside(widths_.now(), speakersLeast_);
}

- (ShownWorkspaces)shownNow {
    return shown_workspaces(chosen_, _responseWorkspace.speakersBeside, [self besideFits] == YES);
}

// PLUG-110: the slots of fixed height for the notes under Gain and Mix and
// beside Latency, the height of their longest notes, so playback never
// changes height.
- (void)measureSlot {
    if (gainSlot_)
        gainSlot_.constant = tallest(gainNoteField_, gain_note_texts());
    if (mixSlot_)
        mixSlot_.constant = tallest(_mixNoteField, mix_note_texts());
    if (delaySlot_)
        delaySlot_.constant = tallest(settings_.filterDelayNoteField, filter_delay_note_texts());
    if (latencySlot_)
        latencySlot_.constant = std::max(tallest(latencyNoteField_, latency_note_texts()),
                                         ceil(_settingMenus.lastObject.fittingSize.height));
}

// EDGE-2: a size the host gave the view other than its own: the user
// resized the window (`user`), or the host gave it this size. PLUG-110:
// the view takes it, whatever it is, and lays itself out for it (fit); only
// the user's is remembered.
- (void)takeSize:(NSSize)size user:(BOOL)user {
    if (!(size.width > 0) || !(size.height > 0))
        return;
    if (user) {
        userSize_ = size;
        sized_ = YES;
    }
    [self setFrameSize:size];
}

// The Audio Unit's view resizes with its host's window (autoresizingMask).
// While the user drags the window's edge (a live resize, from
// viewWillStartLiveResize to viewDidEndLiveResize) that size is the user's,
// and remembered. PLUG-110: the view never sets its own frame after
// opening, so a host whose window follows the view's frame gets nothing
// back from it.
- (void)viewWillStartLiveResize {
    [super viewWillStartLiveResize];
    dragged_ = YES;
}

- (void)viewDidEndLiveResize {
    [super viewDidEndLiveResize];
    dragged_ = NO;
}

- (void)setFrameSize:(NSSize)size {
    const BOOL same = NSEqualSizes(size, self.frame.size);
    [super setFrameSize:size];
    if (building_)
        return;
    if (dragged_ && self.window) {
        userSize_ = size;
        sized_ = YES;
    }
    if (same && _fitCount > 0)
        return;
    [self setContentWidth:window_width(size.width) - 2 * margin];
    [self fitTopLine:size.width];
    // EDGE-2: the width where Speakers can stand beside Response was crossed.
    const ShownWorkspaces was = showing_;
    const BOOL changed = [self updateWorkspaces];
    [self fit];
    if (changed)
        [self restorePlaceFrom:was clicked:NO];
}

// PLUG-110: what of the top line a window `width` wide has room for, Bypass
// always: Previous and Next, then the status, then Choose Filter, hidden
// while they do not fit (top_line_fit()).
- (void)fitTopLine:(CGFloat)width {
    const CGFloat room = std::max<CGFloat>(width - 2 * margin, 0);
    topWide_.constant = room;
    // The status with the stack's gap between the name and it.
    const auto fits =
        top_line_fit(room, loader_ ? _chooseButton.fittingSize.width : 0,
                     loader_ ? layout::before_steps + _stepButtons.fittingSize.width : 0,
                     statusBadge_.fittingSize.width + topLine_.spacing,
                     _bypassButton.hidden ? 0 : _bypassButton.fittingSize.width);
    if (loader_ && _chooseButton.hidden == fits.choose)
        _chooseButton.hidden = !fits.choose;
    if (loader_ && _stepButtons.hidden == fits.steps)
        _stepButtons.hidden = !fits.steps;
    // The name goes with the status, as on Windows: squeezed to nothing it
    // would still be there for VoiceOver.
    if (statusBadge_.hidden == fits.status)
        statusBadge_.hidden = _filterNameField.hidden = !fits.status;
}

- (NSSize)sizeWithin:(NSSize)size {
    return NSMakeSize(window_width(size.width), std::max(size.height, [self leastHeight]));
}

// EDGE-2: the size the user gave this window, for the next one; PLUG-110:
// never a size a host or the screen limited it to.
- (void)rememberSize {
    if (!sized_)
        return;
    sized_ = NO;
    const auto file = response_preferences_path();
    if (file.empty())
        return;
    auto p = read_response_preferences(file);
    p.window_width = static_cast<int>(std::lround(window_width(userSize_.width)));
    p.window_height = static_cast<int>(std::lround(userSize_.height));
    write_response_preferences(file, p);
}

// The segments' widths, which a change of their number forgets.
- (void)sizeSegments {
    for (NSInteger i = 0; i < _workspaceBar.segmentCount; ++i) {
        [_workspaceBar setWidth:segmentWide_ forSegment:i];
        [_workspaceBar setImageScaling:NSImageScaleProportionallyDown forSegment:i];
    }
}

// The bar's segment for `workspace`, or NSNotFound: Speakers has none while it
// stands beside Response.
- (NSInteger)segmentOf:(Workspace)workspace {
    NSInteger at = 0;
    for (const auto w : workspaces) {
        if (w == Workspace::speakers && !showing_.speakers_offered) {
            if (w == workspace)
                break;
            continue;
        }
        if (w == workspace)
            return at;
        ++at;
    }
    return NSNotFound;
}

// Where scrolled_ and focused_ keep what `shown` had.
- (std::size_t)placeOf:(const ShownWorkspaces&)shown {
    return shown.beside ? workspaces.size()
                        : static_cast<std::size_t>(std::ranges::find(workspaces, shown.workspace) -
                                                   workspaces.begin());
}

// PLUG-102: shows the workspaces the bar, the box beside it (EDGE-2) and the
// window's width give now, and hides the others; returns whether they changed.
// EDGE-2: leaving Response stops an analysis it started; showing it reads the
// analysis. PLUG-110: each workspace keeps its scroll position and the control
// it had focused; a control left focused in a workspace being hidden gives the
// focus to the bar.
- (BOOL)updateWorkspaces {
    const ShownWorkspaces now = [self shownNow], was = showing_;
    _besideButton.state =
        _responseWorkspace.speakersBeside ? NSControlStateValueOn : NSControlStateValueOff;
    const BOOL fits = [self besideFits];
    if (!fits && !_besideButton.hidden && [self focusedView] == _besideButton)
        [self.window makeFirstResponder:_workspaceBar];
    _besideButton.hidden = !fits;
    if (showingAny_ && now == was) {
        _workspaceBar.selectedSegment = [self segmentOf:now.workspace];
        return NO;
    }
    if (showingAny_) {
        const std::size_t before = [self placeOf:was];
        NSView* focus = [self focusedView];
        const BOOL inSpeakers = [focus isDescendantOf:_speakersWorkspace];
        const BOOL inside = inSpeakers || [focus isDescendantOf:[self workspaceView:was.workspace]];
        if (before != [self placeOf:now]) {
            scrolled_[before] = NSMinY(workspaceScroll_.contentView.bounds);
            focused_[before] = inside ? focus : nil;
        }
        if (inside && !now.shows(inSpeakers ? Workspace::speakers : was.workspace))
            [self.window makeFirstResponder:_workspaceBar];
    }
    showing_ = now;
    showingAny_ = YES;
    const NSInteger count =
        static_cast<NSInteger>(workspaces.size()) - (now.speakers_offered ? 0 : 1);
    if (_workspaceBar.segmentCount != count) {
        _workspaceBar.segmentCount = count;
        [self sizeSegments];
        for (const auto workspace : workspaces)
            if (const NSInteger at = [self segmentOf:workspace]; at != NSNotFound) {
                [_workspaceBar setLabel:@(workspace_name(workspace, true)) forSegment:at];
                [_workspaceBar setToolTip:nil forSegment:at];
            }
    }
    _workspaceBar.selectedSegment = [self segmentOf:now.workspace];
    const BOOL leaving = !_responseWorkspace.hidden && !now.shows(Workspace::response);
    _responseWorkspace.hidden = !now.shows(Workspace::response);
    _speakersWorkspace.hidden = !now.shows(Workspace::speakers);
    _reverbWorkspace.hidden = !now.shows(Workspace::reverb);
    _detailsWorkspace.hidden = !now.shows(Workspace::details);
    [self setColumns];
    if (leaving && _responseStop)
        _responseStop();
    // EDGE-2: Speakers comes beside what Response shows.
    if (now.beside && !was.beside && was.workspace != Workspace::speakers)
        [_responseWorkspace takeOutputShown];
    if (!_responseWorkspace.hidden)
        [self showResponse];
    if (shown_) {
        [self showSpeakers];
        // A solo is said there in Speakers itself (EDGE-20).
        [self showMessage:[self messageNow] announce:NO];
    }
    return YES;
}

// After -fit: back where the reader left what is shown now, and `clicked` on
// the bar (not with the keyboard, which is still choosing in it) to the control
// they had focused; as a window widens, only from the bar, where the focus
// waited.
- (void)restorePlaceFrom:(const ShownWorkspaces&)was clicked:(BOOL)clicked {
    const std::size_t place = [self placeOf:showing_];
    if (place != [self placeOf:was]) {
        NSClipView* clip = workspaceScroll_.contentView;
        const CGFloat to = scrolled_[place] >= 0                 ? scrolled_[place]
                           : was.workspace == showing_.workspace ? NSMinY(clip.bounds)
                                                                 : 0;
        [clip scrollToPoint:[clip constrainBoundsRect:NSMakeRect(0, to, NSWidth(clip.bounds),
                                                                 NSHeight(clip.bounds))]
                                .origin];
        [workspaceScroll_ reflectScrolledClipView:clip];
    }
    if (!was.shows(Workspace::speakers) && showing_.shows(Workspace::speakers))
        [_speakersWorkspace revealSelected];
    NSView* focus = place != [self placeOf:was] ? focused_[place] : nil;
    if (focus && focus.window == self.window && !focus.hiddenOrHasHiddenAncestor &&
        (clicked ? NSApp.currentEvent.type != NSEventTypeKeyDown
                 : [self focusedView] == _workspaceBar))
        [self.window makeFirstResponder:focus];
}

// The workspace at `index`, remembered for the library's session.
- (void)showWorkspace:(NSInteger)index {
    if (index < 0 || static_cast<std::size_t>(index) >= workspaces.size())
        return;
    chosen_ = chosen_workspace() = workspaces[static_cast<std::size_t>(index)];
    const ShownWorkspaces was = showing_;
    const BOOL changed = [self updateWorkspaces];
    [self fit];
    if (changed)
        [self restorePlaceFrom:was clicked:YES];
}

// EDGE-2: Speakers beside Response, or not.
- (void)besideToggled:(NSButton*)box {
    _responseWorkspace.speakersBeside = box.state == NSControlStateValueOn;
    const ShownWorkspaces was = showing_;
    const BOOL changed = [self updateWorkspaces];
    [self fit];
    if (changed)
        [self restorePlaceFrom:was clicked:NO];
}

// Beside Response, Speakers shows the speaker Response does: an Input chosen
// that does not reach the one selected shows another.
- (void)followResponse {
    const auto content = _responseWorkspace.content;
    if (!content.legend.empty())
        _responseWorkspace.output = content.output;
}

- (void)responseSpeakerChanged {
    if (!showing_.beside)
        return;
    [self followResponse];
    [self showSpeakers];
}

- (NSView*)workspaceView:(Workspace)workspace {
    switch (workspace) {
    case Workspace::response:
        return _responseWorkspace;
    case Workspace::speakers:
        return _speakersWorkspace;
    case Workspace::reverb:
        return _reverbWorkspace;
    case Workspace::details:
        break;
    }
    return _detailsWorkspace;
}

- (void)workspaceChosen:(NSSegmentedControl*)bar {
    for (std::size_t i = 0; i < workspaces.size(); ++i)
        if ([self segmentOf:workspaces[i]] == bar.selectedSegment)
            return [self showWorkspace:static_cast<NSInteger>(i)];
}

// The problems area's button carries out the fix (WindowAction).
- (void)fixClicked:(id)sender {
    switch (fix_) {
    case WindowAction::choose_filter:
        [self chooseFilter:sender];
        break;
    case WindowAction::copy_diagnostics:
        [self putDiagnosticsOnPasteboard:sender];
        break;
    case WindowAction::clear_solo:
    case WindowAction::show_speakers:
        if (const auto notice = shown_ ? outputs_notice(*shown_) : std::optional<OutputsNotice>()) {
            if (notice->shows_outputs)
                [self showWorkspace:std::ranges::find(workspaces, Workspace::speakers) -
                                    workspaces.begin()];
            [_speakersWorkspace send:notice->edit];
        }
        break;
    case WindowAction::step_through:
        if (shown_ && !shown_->several_filters.empty())
            [self step:YES in:ns(shown_->several_filters)];
        break;
    case WindowAction::none:
        break;
    }
}

- (BOOL)isFlipped {
    return YES; // Laid out from the top.
}

- (void)stopFollowingWindow {
    if (!followed_)
        return;
    [followed_ removeObserver:self forKeyPath:@"firstResponder" context:focus_changes];
    followed_ = nil;
}

- (void)dealloc {
    [self stopFollowingWindow];
    if (keyMonitor_)
        [NSEvent removeMonitor:keyMonitor_];
    [NSNotificationCenter.defaultCenter removeObserver:self];
    [timer_ invalidate];
    [panel_ cancel:nil];
    // Release the rows before NSView releases their controls, so nothing a
    // control does while it goes reaches them (their target is weak).
    settings_ = nil;
}

// Forgets a pending Choose File… request and closes its dialog.
- (void)stopChoosing {
    choose_.stop();
    NSSavePanel* panel = panel_;
    panel_ = nil;
    [panel cancel:nil];
}

// The window closing need not remove the view, so what moving to another
// window ends ends here too (ROBUST-18: a drag cut short by the host closing
// the window ends its edit, so the host's automation is not left touched).
- (void)windowWillClose:(NSNotification*)notification {
    [self stopFollowingWindow];
    if (keyMonitor_) {
        [NSEvent removeMonitor:keyMonitor_];
        keyMonitor_ = nil;
    }
    takenKey_ = nil;
    takenRelease_ = nil;
    [self rememberSize];
    watch_.enable(false);
    if (_responseStop)
        _responseStop(); // EDGE-2: nobody will see it.
    [timer_ invalidate];
    timer_ = nil;
    static_cast<void>(notification);
    [self stopChoosing];
    [settings_ endGesture];
    [settings_ dropAllTyping]; // ROBUST-21, as the Windows view drops it.
    [_speakersWorkspace dropTyping];
    [_speakersWorkspace stopAsking];
    [self stopAskingComparison];
    [self stopAlignedMessage];
    [self stopAskingFiles];
}

- (BOOL)takeHostKey:(NSEvent*)event {
    takenKey_ = nil; // A release kept follows a press kept.
    takenRelease_ = nil;
    NSWindow* window = self.window;
    if (!window || event.type != NSEventTypeKeyDown || event.window != window ||
        (event.modifierFlags & (NSEventModifierFlagCommand | NSEventModifierFlagControl)))
        return NO;
    NSView* focus = [self focusedView];
    if (!focus || focus == self || ![focus isDescendantOf:self])
        return NO;
    // Text no one types in (the problem's explanation, a label being
    // selected) takes every key it is sent: the host keeps them, as on
    // Windows.
    if (NSResponder* first = window.firstResponder;
        [first isKindOfClass:[NSTextView class]] && !static_cast<NSTextView*>(first).editable)
        return NO;
    if ([settings_ leavesEscapeToHost:event focus:focus] ||
        [_speakersWorkspace leavesEscapeToHost:event focus:focus])
        return NO;
    // Up the responder chain from the focus, as AppKit sends it: a key no
    // view uses reaches this view's keyDown:, which marks it unused.
    hostKey_ = event;
    hostKeyUnused_ = NO;
    [window.firstResponder keyDown:event];
    hostKey_ = nil;
    // Space on a focused button presses it, also where the button leaves
    // the key unused, as AppKit's does in vst3.editor's window.
    if (hostKeyUnused_ && [focus isKindOfClass:[NSButton class]] &&
        static_cast<NSButton*>(focus).enabled &&
        !(event.modifierFlags & (NSEventModifierFlagShift | NSEventModifierFlagOption)) &&
        [event.charactersIgnoringModifiers isEqualToString:@" "]) {
        [static_cast<NSButton*>(focus) performClick:nil];
        hostKeyUnused_ = NO;
    }
    if (hostKeyUnused_)
        return NO;
    takenKey_ = event;
    takenRelease_ = nil;
    if (!keyMonitor_) {
        __weak CONVOLVER_DIAGNOSTIC_VIEW* weakSelf = self;
        keyMonitor_ =
            [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskKeyDown | NSEventMaskKeyUp
                                                  handler:^NSEvent*(NSEvent* e) {
                                                    CONVOLVER_DIAGNOSTIC_VIEW* view = weakSelf;
                                                    return view && (e == view->takenKey_ ||
                                                                    e == view->takenRelease_)
                                                               ? nil
                                                               : e;
                                                  }];
    }
    return YES;
}

// A button acts as Space is released, so the release goes to the control
// the press went to.
- (BOOL)tookHostKeyUp:(NSEvent*)event {
    NSWindow* window = self.window;
    if (!window || event.type != NSEventTypeKeyUp || !takenKey_ ||
        event.keyCode != takenKey_.keyCode)
        return NO;
    takenRelease_ = event;
    if (NSView* focus = [self focusedView]; focus && [focus isDescendantOf:self])
        [window.firstResponder keyUp:event];
    return YES;
}

- (void)keyDown:(NSEvent*)event {
    if (hostKey_ && event == hostKey_) {
        hostKeyUnused_ = YES; // For the host (takeHostKey:), without a beep.
        return;
    }
    [super keyDown:event];
}

// The control with the keyboard focus: a field being typed in, not the text
// view that edits it. Nil when no view has it.
- (NSView*)focusedView {
    NSResponder* focus = self.window.firstResponder;
    if ([focus isKindOfClass:[NSText class]]) {
        id typing = static_cast<NSText*>(focus).delegate;
        if ([typing isKindOfClass:[NSView class]])
            focus = typing;
    }
    return [focus isKindOfClass:[NSView class]] ? static_cast<NSView*>(focus) : nil;
}

// PLUG-110: a control the keyboard moved the focus to scrolls into view, as
// on Windows: AppKit leaves it where it is, out of sight in a short window.
// A click never scrolls what was clicked.
- (void)revealFocus {
    NSView* focus = [self focusedView];
    if (NSApp.currentEvent.type != NSEventTypeKeyDown || ![focus isDescendantOf:self])
        return;
    NSView* shown = focus;
    for (NSScrollView* scroll = focus.enclosingScrollView; [scroll isDescendantOf:self];
         scroll = scroll.enclosingScrollView) {
        if (shown == scroll.documentView) {
            shown = scroll; // The problem's explanation, in the body.
            continue;
        }
        // With room for its focus ring, or the plot clear of the cues; the
        // top of one taller than the room.
        const CGFloat clear = shown == _responseWorkspace.plot && scroll == workspaceScroll_
                                  ? cueHeights_.firstObject.constant
                                  : 4;
        NSRect at =
            NSInsetRect([scroll.documentView convertRect:shown.bounds fromView:shown], 0, -clear);
        at.size.height = std::min(NSHeight(at), NSHeight(scroll.contentView.bounds));
        [scroll.documentView scrollRectToVisible:at];
    }
}

- (void)viewWillMoveToWindow:(NSWindow*)window {
    [super viewWillMoveToWindow:window];
    [self stopFollowingWindow];
    followed_ = window;
    [window addObserver:self forKeyPath:@"firstResponder" options:0 context:focus_changes];
}

- (void)observeValueForKeyPath:(NSString*)path
                      ofObject:(id)object
                        change:(NSDictionary<NSKeyValueChangeKey, id>*)change
                       context:(void*)context {
    if (context == focus_changes)
        [self revealFocus];
    else
        [super observeValueForKeyPath:path ofObject:object change:change context:context];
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
    [_speakersWorkspace dropTyping];
    [_speakersWorkspace stopAsking];
    [self stopAskingComparison];
    [self stopAlignedMessage];
    [self stopAskingFiles];
    NSNotificationCenter* center = [NSNotificationCenter defaultCenter];
    [center removeObserver:self name:NSWindowWillCloseNotification object:nil];
    [center removeObserver:self name:NSWindowDidChangeOcclusionStateNotification object:nil];
    if (!self.window) {
        if (keyMonitor_)
            [NSEvent removeMonitor:keyMonitor_];
        keyMonitor_ = nil;
        takenKey_ = nil;
        takenRelease_ = nil;
        [self rememberSize];
        return;
    }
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
    if (!timer_ && notification.object == self.window && [self shown]) {
        if (!followed_) {
            followed_ = self.window;
            [followed_ addObserver:self
                        forKeyPath:@"firstResponder"
                           options:0
                           context:focus_changes];
        }
        [self startWatching];
    }
}

// Sizing an unattached view needs the Reload title and watch note. Leave
// the files for attachment so the first scan uses the loader's stamps.
- (void)followFilter:(const WindowContent&)c {
    if (!timer_)
        watch_.follow(c.filter_path, {}, 0, {}, [self examplesFolderPath]);
    else
        watch_.follow(c.filter_path, c.filter_files, c.filter_watched, c.filter_stamps,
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
        NSTextField* value =
            wrapping(body_font(), [NSColor labelColor], widths_.reading() - fact_label - 10);
        value.allowsEditingTextAttributes = YES; // Keeps the note's colour when selected.
        value.attributedStringValue = fact_text(ns(fact.value), ns(fact.note), fact.problem);
        value.toolTip = help;
        value.accessibilityLabel = ns(fact.label);
        stretches(value);
        NSStackView* row = stack(@[ name, value ], NSUserInterfaceLayoutOrientationHorizontal, 10);
        row.alignment = NSLayoutAttributeFirstBaseline;
        row.distribution = NSStackViewDistributionFill;
        fixed_width(row, widths_.reading()); // EDGE-2: its notes are prose.
        [audio_ addArrangedSubview:row];
        [labels addObject:name];
        [values addObject:value];
    }
    _audioLabels = labels;
    _audioValues = values;
}

- (CONVOLVER_SETTING_ROWS*)settingRows {
    return settings_;
}

- (void)choiceChanged {
    [self refresh];
    // The AU worker can still be applying the choice. Give it a turn
    // without waiting half a second or starting a second polling loop.
    if (settings_.gainPending) {
        __weak CONVOLVER_DIAGNOSTIC_VIEW* weakSelf = self;
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, 30 * NSEC_PER_MSEC),
                       dispatch_get_main_queue(), ^{
                         [weakSelf refreshIfShown];
                       });
    }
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
        // PLUG-94: the examples are named only when the menu lists them.
        changed = window_content(report ? &*report : nullptr, loader_ != nil,
                                 try_entries([self examplesFolderPath]).empty() ? Examples::missing
                                                                                : Examples::listed);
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
    if ([self messageNow] != messageShown_) {
        [self showMessage:[self messageNow] announce:YES];
        [self fit];
    }
    [self showResponse];
}

// The problems area's message: the report's, or with none that blocks are
// running late (PLUG-119).
- (std::optional<TopMessage>)messageNow {
    if (!shown_)
        return std::nullopt;
    if (auto message = outputs_message(top_message(*shown_), *shown_, !_speakersWorkspace.hidden))
        return message;
    BOOL larger = NO;
    for (CONVOLVER_SETTING* s in settingList_)
        if (s.kind == ConvolverSettingKind::latency)
            larger = std::lround(s.readValue()) + 1 < static_cast<long>(s.choices.count);
    return late_message(lateBlocks_, larger == YES);
}

// EDGE-2 step 7: Response, while it is shown: the analysis's answer with the
// report and the settings. The window fits only when what Response shows
// has changed.
- (void)showResponse {
    if (_responseWorkspace.hidden)
        return;
    const auto value = [&](ConvolverSettingKind kind) {
        for (CONVOLVER_SETTING* s in settingList_)
            if (s.kind == kind)
                return s.readValue();
        return static_cast<double>(NAN);
    };
    const auto answer = _responseSource ? _responseSource() : convolver::ResponseAnalysis::Answer{};
    // EDGE-2: with Speakers beside it, a new filter shows the row selected
    // there, from an Input that reaches it.
    _responseWorkspace.keepsOutput = showing_.beside;
    const BOOL changed = [_responseWorkspace showAnswer:answer
                                                 report:read_ ? &*read_ : nullptr
                                                   gain:value(ConvolverSettingKind::gain)
                                                   mode:value(ConvolverSettingKind::gainMode)
                                                    mix:value(ConvolverSettingKind::mix)];
    if (changed)
        [self fit];
}

// PLUG-10: the meters as they are now, in Speakers. PLUG-102: a meter
// refresh changes only Speakers' text (showSpeakers): never the problems
// area, Details or the window's size.
- (void)showMeters {
    // Clear Peaks the plug-in could not take yet: asked again.
    if (resetWanted_)
        resetWanted_ = _meterReset && !_meterReset();
    if (_meterSource == nil) {
        metersShown_.reset();
        metersRead_.reset();
        lateBlocks_ = {};
        [self showTime:std::vector<convolver::HostReference>()]; // EDGE-23: none without meters.
        [self showSpeakers];
        [self showComparison];
        return;
    }
    metersRead_ = _meterSource();
    lateBlocks_.read(metersRead_, NSProcessInfo.processInfo.systemUptime);
    const auto c = meterReader_.read(metersRead_);
    // Both asked at every refresh, even with the readings unchanged, so
    // that figures (EDGE-23) and rows held back while text was selected are
    // shown once it is not, even if playback has stopped. Each changes
    // nothing when what it shows is current.
    [self showTime:c.processing_time];
    metersShown_ = c;
    [self showSpeakers];
    [self showComparison];
}

// EDGE-4: the two filters compared, from the report and, while one is still to
// be heard, the meters. The window is fitted only as the comparison comes or
// goes.
- (void)showComparison {
    if (!shown_)
        return;
    const auto waiting = metersRead_ ? metersRead_->waiting : std::nullopt;
    const CGFloat before = _comparisonRow.fittingSize.height;
    const BOOL hidden = _comparisonRow.hidden;
    [_comparisonRow showContent:_comparisonEdit
                                    ? comparison_content(*shown_, waiting, shown_->sample_rate)
                                    : ComparisonContent{}];
    if (_comparisonRow.hidden != hidden || (!hidden && _comparisonRow.fittingSize.height != before))
        [self fit];
}

- (void)setComparisonEdit:(ConvolverComparisonEdit)edit {
    _comparisonEdit = [edit copy];
    [self updateFilterMenu];
    [self showComparison];
}

// What the user did to the filters compared.
- (void)sendComparison:(const convolver::ComparisonEdit&)edit {
    if (!_comparisonEdit)
        return;
    // A host told of the edit may close the window: as Speakers' send:.
    CFAutorelease(CFBridgingRetain(self));
    using Kind = convolver::ComparisonEdit::Kind;
    [settings_ endGesture];
    // One of two versions is kept, by a button that then goes.
    const BOOL keeps = edit.kind == Kind::remove && shown_ && shown_->comparison.versions;
    const auto& buttons = _comparisonRow.keepButtons;
    const BOOL focused =
        keeps && [buttons containsObject:static_cast<id>(self.window.firstResponder)];
    if (edit.kind == Kind::remove || edit.kind == Kind::clear_matching)
        [settings_ endingComparison];
    const auto refused = _comparisonEdit(edit);
    comparisonNote_.acted(refused);
    if (!refused.empty())
        NSBeep();
    [self refresh];
    [self showDescription];
    if (focused && _comparisonRow.hidden) // Where Put Back and Reload are.
        [self.window makeFirstResponder:_chooseButton];
    if (const auto said = said_after(edit, refused, keeps, comparisonNote_.whole()); !said.empty())
        say(_comparisonRow, ns(said), NSAccessibilityPriorityHigh);
}

// The line under it: what to know about the comparison, or the filter
// described.
- (void)showDescription {
    if (!shown_)
        return;
    const auto& note = comparisonNote_.text();
    NSString* words = ns(note.empty() ? filter_description(*shown_) : note);
    _descriptionField.toolTip = !note.empty()                 ? ns(comparisonNote_.whole())
                                : shown_->filter_taps.empty() ? nil
                                                              : ns(shown_->filter_taps);
    _descriptionField.accessibilityElement = shown_->facts_shown || !note.empty();
    if (![_descriptionField.stringValue isEqualToString:words])
        _descriptionField.stringValue = words;
    [self showWatchNote];
}

// EDGE-20: Speakers from the report and the meters as they are now. The
// window is fitted only when the outputs themselves change; otherwise only
// levels, words and settings change, in place.
- (void)showSpeakers {
    const auto meters = metersShown_ ? *metersShown_ : OutputMeterContent{};
    const BOOL changed = [_speakersWorkspace showFacts:shown_ ? *shown_ : WindowContent {}
                                                meters:meters
                                                  read:metersRead_
                                              selected:_responseWorkspace.output
                                                  open:!_speakersWorkspace.hidden];
    // The bar names the workspace Outputs while no output has a speaker's
    // name, after a sign while samples are over full scale or an output is
    // muted, on Response's segment while Speakers has none; its segments are as
    // wide as the longest, so nothing moves.
    const auto& content = _speakersWorkspace.content;
    const BOOL offered = showing_.speakers_offered;
    [self setTab:offered || !shown_ || !content ? SpeakersTab{workspace_name(Workspace::response, true), {}}
                                                : speakers_tab(*shown_, *content, true)
             for:Workspace::response];
    [self setTab:_speakersWorkspace.tab for:Workspace::speakers];
    NSString* title = @(beside_title(content && content->named).c_str());
    if (![_besideButton.title isEqualToString:title])
        _besideButton.title = title;
    if (changed)
        [self fit];
}

- (void)setTab:(const SpeakersTab&)tab for:(Workspace)workspace {
    const NSInteger at = [self segmentOf:workspace];
    if (at == NSNotFound)
        return;
    NSString* name = [ns(tab.title) stringByReplacingOccurrencesOfString:@"\u26a0"
                                                              withString:@"\u26a0\ufe0e"];
    if (![[_workspaceBar labelForSegment:at] isEqualToString:name])
        [_workspaceBar setLabel:name forSegment:at];
    NSString* help = tab.help.empty() ? nil : ns(tab.help);
    if (!(help == [_workspaceBar toolTipForSegment:at] ||
          [help isEqualToString:[_workspaceBar toolTipForSegment:at]]))
        [_workspaceBar setToolTip:help forSegment:at];
}

// An output selected in Speakers, for Response's legend too.
- (void)speakerChosen:(std::size_t)output {
    [_responseWorkspace speakerChosen:output];
    [self showSpeakers];
    [self showResponse]; // Where it stands beside.
}

- (void)setOutputEdit:(ConvolverOutputEdit)edit {
    _speakersWorkspace.edit = edit;
}
- (ConvolverOutputEdit)outputEdit {
    return _speakersWorkspace.edit;
}

// EDGE-23: the Processing time lines in Technical details, which the meter
// reader changes at most every processing_time_ms. Remembered as shown
// (timeShown_), not as read: while the reader has text selected there they
// wait, as a new text would drop the selection, and are tried again at the
// next refresh. PLUG-102: never fitted from here, so a refresh never lays
// the window out (decision 25); PLUG-110: only the workspace's document
// takes the details' new height, at the place the reader scrolled to.
- (void)showTime:(const std::vector<convolver::HostReference>&)lines {
    if (lines == timeShown_)
        return;
    if (NSText* editor = _referenceField.currentEditor; editor && editor.selectedRange.length > 0)
        return;
    timeShown_ = lines;
    [self showDetails];
    if (!_detailsWorkspace.hidden && !_referenceField.hidden && !building_)
        [self sizeWorkspaceDocument];
}

// Technical details: the report's reference lines and the Processing time
// lines shown (EDGE-23).
- (void)showDetails {
    if (!shown_)
        return;
    _referenceField.attributedStringValue =
        reference_text(technical_details(shown_->reference, timeShown_));
}

- (void)clearPeaks:(id)sender {
    static_cast<void>(sender);
    resetWanted_ = _meterReset != nil;
    [self showMeters];
}

// The Gain, Mix and Latency rows and Bypass, as the host has them now.
- (void)readSettings:(const WindowContent&)c {
    // The Latency row shows the time a choice adds at the host's rate, and
    // whether the chosen Latency is in use yet; the Gain row, the gain
    // Estimated or Clip-safe plays (PLUG-50).
    [settings_ readSettings:c];
    if ([_reverbWorkspace showReverb:c.reverb] && !_reverbWorkspace.hidden)
        [self fit];
    [self readBypass];
    // Reading the settings enables every control again.
    [self showMixNote:ns(c.mix_note)];
}

// Shows a report's content: the top line and Status, then, when anything
// else differs from what is shown, the problems, the facts and the rest.
- (void)show:(const WindowContent&)c {
    _titleField.stringValue = ns(c.title);
    // A window with no Bypass checkbox (the Audio Unit's: its host has its
    // own button, and can route around the unit without setting its bypass
    // property) cannot say Active: the host may be bypassing the plug-in.
    // A bypass the plug-in does receive still reads Bypassed.
    const bool loaded = !bypass_ && c.status == convolver::HostStatus::active;
    NSString* status = loaded ? @(words::loaded) : ns(c.status_name);
    const BOOL reworded = ![_statusField.stringValue isEqualToString:status];
    _statusField.stringValue = status;
    // PLUG-116: the slot keeps the fit for every ordinary word; a rarer,
    // wider one (or its going) is fitted again here, not only on a resize.
    if (reworded && !building_)
        [self fitTopLine:NSWidth(self.frame)];
    _statusField.toolTip = loaded
                               ? @"Loaded: the filter is ready. Check the host's power button "
                                 @"for bypass. The host can bypass this plug-in without telling it."
                               : (c.status_help.empty() ? nil : ns(c.status_help));
    _statusField.accessibilityHelp = _statusField.toolTip;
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
    [self showList:c];
    [self showSteps:c];
    const bool versions = shown_ && shown_->comparison.versions;
    comparisonNote_.read(c, _watchItem.state == NSControlStateValueOn);
    if (NSString* help = ns(reload_tip(c)); ![_reloadItem.toolTip isEqualToString:help])
        _reloadItem.toolTip = help;
    const bool newDetails = !shown_ || shown_->reference != c.reference;
    const bool opened = !shown_; // What a window opens with is not announced.
    shown_ = c;
    // One fit for all the parts a new report changes.
    fitHeld_ = YES;
    // A filter's name; with none, "No filter loaded" (DIAG-28) or nothing.
    _filterNameField.stringValue = ns(c.filter_name);
    _filterNameField.toolTip = c.filter_name.empty() ? nil : ns(c.filter_name);
    [self showDescription];
    if (newDetails)
        [self showDetails];
    [self showMessage:[self messageNow] announce:!opened];
    [self showSpeakers];   // The outputs, from the report,
    [self showComparison]; // and the filters compared.
    fitHeld_ = NO;
    [self fit];
    // Auto-Reload brings them while the user is elsewhere, so they are said.
    if (c.comparison.versions && !versions && !opened)
        say(_comparisonRow, ns(comparisonNote_.text()), NSAccessibilityPriorityMedium);
}

// PLUG-102: the problems area, set only when the message changes, so a selection in its text and
// the fix's "Copied" confirmation stay while the window refreshes.
- (void)showMessage:(const std::optional<TopMessage>&)m announce:(BOOL)announce {
    if (messageShown_ == m)
        return;
    const auto before = messageShown_;
    messageShown_ = m;
    ++messageCount_; // PLUG-110, PLUG-117: the height is shared out again.
    _problemsArea.hidden = problemLine_.hidden = !m;
    if (!m) {
        _problemFixCopiedField.stringValue = @"";
        _problemFixCopiedField.hidden = YES;
        return;
    }
    _problemHeadlineField.stringValue = ns(m->headline);
    // VoiceOver says which kind it is, as the symbol's shape and colour do.
    _problemHeadlineField.accessibilityLabel = @(kind_word(m->kind));
    [_explanationView.textStorage setAttributedString:message_text(*m)];
    scroll_.hidden = _explanationView.string.length == 0;
    const bool under = buttons_under(*m);
    _exampleButton.hidden = !m->start;
    _problemChooseButton.hidden = m->action != WindowAction::step_through;
    if (m->start && (!before || !before->start))
        [self menuNeedsUpdate:_exampleButton.menu]; // Read again as it opens.
    if (!before || buttons_under(*before) != under) {
        // PLUG-119: the words take the whole width and the two buttons stand
        // under them.
        NSStackView* home = under ? startRow_ : problemFixColumn_;
        if (![home.arrangedSubviews containsObject:_problemFixButton]) {
            [under ? problemFixColumn_ : startRow_ removeView:_problemFixButton];
            [home insertArrangedSubview:_problemFixButton atIndex:0];
        }
        startRow_.hidden = !under;
        const CGFloat wide = under ? inner - 2 - 2 * padding - symbol_size - 8 : wordsWidth_;
        for (NSView* view in @[ _problemHeadlineField, scroll_, wordsColumn_ ])
            widths_.change(view, wide);
    }
    if (!before || before->action != m->action || before->start != m->start ||
        before->button != m->button) {
        fix_ = m->action;
        _problemFixButton.title = m->button.empty() ? @(fix_title(m->action)) : ns(m->button);
        _problemFixButton.hidden = m->action == WindowAction::none;
        problemFixColumn_.hidden = m->action == WindowAction::none || under;
        const BOOL steps = m->action == WindowAction::step_through;
        _problemFixButton.bezelColor = steps ? [NSColor controlAccentColor] : nil;
        _problemFixButton.toolTip = steps ? @(step_through_help) : nil;
        _problemFixCopiedField.stringValue = @"";
        _problemFixCopiedField.hidden = m->action != WindowAction::copy_diagnostics;
    }
    NSColor* tint = kind_colour(m->kind);
    problemSymbol_.image = [NSImage imageWithSystemSymbolName:kind_symbol(m->kind)
                                     accessibilityDescription:nil];
    problemSymbol_.contentTintColor = tint;
    // PLUG-67: tints that follow Light and Dark while the box shows.
    _problemsArea.fillColor = with_alpha(tint, 0.08);
    _problemsArea.borderColor = with_alpha(tint, 0.4);
    // A new problem while the window is open is said once, as it is shown;
    // a notice, or the same problem again, is not.
    if (message_announced(before, *m, !announce))
        say(_problemsArea, ns(m->headline), NSAccessibilityPriorityHigh);
}

// PLUG-76: at the end of the description's line while Auto-Reload While
// Window Is Open is on, the single-line watch note ("Reloads when
// room.cfg changes."), with the full text in its tooltip and for VoiceOver.
- (void)showWatchNote {
    // EDGE-20: while Bypass is on, that the alignment made here still applies.
    const bool bypassed = bypass_ ? bypass_.readValue() >= 0.5
                                  : shown_ && shown_->status == convolver::HostStatus::bypassed;
    const auto aligned = shown_ ? bypass_note(*shown_, bypassed) : std::string();
    // EDGE-4: none beside what to know about the comparison, which needs the line.
    // EDGE-19: once a step has reached the filter, where in its folder it is.
    StepNote note;
    if (!comparisonNote_.text().empty())
        note = {};
    else if (!aligned.empty())
        note.text = note.help = aligned;
    else if (shown_ && shown_->comparison.newer)
        note.text = note.help = newer_note(*shown_);
    else if (shown_ && shown_->step.position)
        note = step_note(*shown_);
    else
        note = watched_note(watch_.path(), watch_.files(),
                            loader_ && _watchItem.state == NSControlStateValueOn);
    _watchNoteField.toolTip = note.text.empty() ? nil : ns(note.help);
    if (note == note_)
        return;
    note_ = std::move(note);
    // DIAG-30: VoiceOver reads its whole text once (the value); a label the
    // same as the value was read twice.
    static_cast<CONVOLVER_NOTE_CELL*>(_watchNoteField.cell).whole = ns(note_.text);
    _watchNoteField.accessibilityElement = !note_.text.empty();
    [self fitWatchNote];
    [self fit];
}

// PLUG-137: the watch note in the width its line has for it beside the
// description, only its file's name cut.
- (void)fitWatchNote {
    const auto needs = [&](const std::string& text) {
        // What the cell adds at its ends, and up to a whole point.
        return ceil([ns(text) sizeWithAttributes:@{NSFontAttributeName : _watchNoteField.font}]
                        .width) +
               5;
    };
    const bool shown = !note_.text.empty();
    const CGFloat room =
        shown ? floor(note_width(NSWidth(descriptionRow_.frame),
                                 ceil([_descriptionField.cell cellSize].width), needs(note_.text)))
              : 0;
    const auto fitted =
        fitted_note(note_, [&](const std::string& text) { return needs(text) <= room; });
    watchNoteWidth_.constant = shown ? std::max(std::min(needs(fitted), room), 0.0) : 0;
    watchNoteWidth_.active = shown;
    if (NSString* words = ns(fitted); ![_watchNoteField.stringValue isEqualToString:words])
        _watchNoteField.stringValue = words;
}

// PLUG-23: Mix has no effect without a dry signal: its label and controls
// dim and the note under it says why (the mockup's Wider input state).
- (void)showMixNote:(NSString*)mixNote {
    if (mix_ == NSNotFound)
        return;
    const BOOL applies = mixNote.length == 0;
    // PLUG-110: in its slot, which stays whether or not there is a note.
    if (![_mixNoteField.stringValue isEqualToString:mixNote]) {
        _mixNoteField.stringValue = mixNote;
        _mixNoteField.accessibilityElement = !applies;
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
    [self loadFile:ns(*path) how:convolver::FileLoad::follow];
    return YES;
}

- (void)watchToggled:(NSMenuItem*)item {
    item.state =
        item.state == NSControlStateValueOn ? NSControlStateValueOff : NSControlStateValueOn;
    watch_.enable(item.state == NSControlStateValueOn);
    if (shown_)
        comparisonNote_.read(*shown_, item.state == NSControlStateValueOn);
    [self showDescription];
}

- (void)reloadFilter:(id)sender {
    static_cast<void>(sender);
    NSString* path = ns(watch_.path());
    if (path.length == 0 || ![self loadFile:path how:convolver::FileLoad::reload])
        NSBeep();
}

- (void)menuNeedsUpdate:(NSMenu*)menu {
    if (menu == _chooseButton.menu) {
        [self updateFilterMenu];
    } else if (menu == _exampleButton.menu) {
        while (menu.numberOfItems > 1) // The first is the button's title.
            [menu removeItemAtIndex:1];
        [self addExamples:menu];
    }
}

// The examples in examplesFolder, or a disabled item that says why there are
// none; returns whether there are any.
- (BOOL)addExamples:(NSMenu*)menu {
    const auto folder = [self examplesFolderPath];
    const auto entries = try_entries(folder);
    for (const auto& entry : entries) {
        NSMenuItem* item = [menu addItemWithTitle:ns(entry.title)
                                           action:@selector(fileChosen:)
                                    keyEquivalent:@""];
        item.target = self;
        item.representedObject = ns(entry.path);
    }
    if (entries.empty())
        [menu addItemWithTitle:ns(no_examples(folder)) action:nil keyEquivalent:@""].enabled = NO;
    return !entries.empty();
}

// Under the file actions, the recent files: "room.cfg — Filters", the
// file's name and its folder's, since several folders often hold a
// filter.cfg; the full path is the item's tooltip.
- (void)updateFilterMenu {
    // REL-46: the shared folder can be missing or unreadable by this host.
    // Name it in the menu itself and check again whenever the menu opens.
    NSString* title = @(words::try_an_example);
    NSMenu* examples = [[NSMenu alloc] initWithTitle:title];
    const BOOL listed = [self addExamples:examples];
    _tryItem.enabled = listed;
    _tryItem.submenu = listed ? examples : nil;
    _tryItem.title = listed ? title
                            : [NSString stringWithFormat:@"%@ — %@", title,
                                                         examples.itemArray.firstObject.title];
    NSMenu* menu = _chooseButton.menu;
    const NSInteger fixed = [menu indexOfItem:_watchItem] + 1; // The title and the file actions.
    while (menu.numberOfItems > fixed)
        [menu removeItemAtIndex:fixed];
    [self addAlignedCopy:menu];
    [self addComparison:menu];
    [menu addItem:[NSMenuItem separatorItem]];
    NSArray<NSMenuItem*>* recent = @[];
    for (const auto& entry : recent_entries(convolver::recent_files())) {
        NSString* path = ns(entry.path);
        NSMenuItem* item = [[NSMenuItem alloc] initWithTitle:ns(entry.title)
                                                      action:@selector(fileChosen:)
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

// EDGE-20: with what is done to the filter's file, greyed when it cannot be.
- (void)addAlignedCopy:(NSMenu*)menu {
    if (!_alignedCopy)
        return;
    const auto copy = shown_ ? aligned_copy_item(*shown_) : AlignedCopyItem{};
    NSMenuItem* item = [menu addItemWithTitle:@(words::save_aligned_copy)
                                       action:@selector(saveAlignedCopy:)
                                keyEquivalent:@""];
    item.target = self;
    item.toolTip = ns(copy.help);
    item.enabled = copy.enabled;
}

// Whether it can be done comes before the file dialog, and whether to use the
// copy after it.
- (void)saveAlignedCopy:(id)sender {
    static_cast<void>(sender);
    NSWindow* own = self.window;
    if (!own || !_alignedCopy || !shown_)
        return;
    if (const auto why = _alignedCopy(@""); !why.empty()) {
        [self showAlignedMessage:aligned_copy_refused(why) path:nil];
        return;
    }
    const NSUInteger request = [self startChoosing]; // Ends an earlier sheet.
    NSString* offered = ns(convolver::aligned_copy_path(shown_->filter_path));
    NSSavePanel* panel = [NSSavePanel savePanel];
    panel_ = panel;
    panel.message = @(words::save_aligned_title);
    panel.nameFieldStringValue = offered.lastPathComponent;
    panel.directoryURL = [NSURL fileURLWithPath:offered.stringByDeletingLastPathComponent
                                    isDirectory:YES];
    __weak CONVOLVER_DIAGNOSTIC_VIEW* weakSelf = self; // As chooseFile:.
    __weak NSSavePanel* weakPanel = panel;
    [panel beginSheetModalForWindow:own
                  completionHandler:^(NSModalResponse response) {
                    CONVOLVER_DIAGNOSTIC_VIEW* view = weakSelf;
                    NSURL* url = response == NSModalResponseOK ? weakPanel.URL : nil;
                    if (view)
                        [view finishSaving:request URL:url];
                  }];
}

- (BOOL)finishSaving:(NSUInteger)request URL:(NSURL*)url {
    if (!choose_.finish(request))
        return NO; // As finishChoosing.
    panel_ = nil;
    if (!url.fileURL || !self.window || !_alignedCopy || !shown_)
        return NO;
    const char* chosen = readable_path(url).UTF8String;
    NSString* path = ns(convolver::named_cfg(chosen ? chosen : ""));
    const auto why = _alignedCopy(path);
    [self refresh];
    [self showAlignedMessage:why.empty() ? aligned_copy_saved(*shown_, path.UTF8String)
                                         : aligned_copy_refused(why)
                        path:path];
    return why.empty();
}

// A sheet, as Speakers' questions are. The copy at `path` is used when its
// button is chosen; it is then a filter chosen like any other, which the
// plug-in recognises.
- (void)showAlignedMessage:(const AlignedCopyMessage&)message path:(NSString*)path {
    NSWindow* window = self.window;
    if (!window || _alignedMessage)
        return;
    NSAlert* alert = [[NSAlert alloc] init];
    alert.messageText = ns(message.title);
    alert.informativeText = ns(message.text);
    const BOOL asks = !message.button.empty();
    [alert addButtonWithTitle:asks ? ns(message.button) : @(words::ok)];
    if (asks)
        [alert addButtonWithTitle:@(words::not_now)].keyEquivalent = @"\033";
    _alignedMessage = alert;
    __weak CONVOLVER_DIAGNOSTIC_VIEW* weakSelf = self;
    __weak NSAlert* asked = alert;
    [alert beginSheetModalForWindow:window
                  completionHandler:^(NSModalResponse response) {
                    CONVOLVER_DIAGNOSTIC_VIEW* view = weakSelf;
                    // Closed meanwhile (stopAlignedMessage), it is no longer the one.
                    if (!view || !asked || view->_alignedMessage != asked)
                        return;
                    view->_alignedMessage = nil;
                    if (asks && response == NSAlertFirstButtonReturn && ![view loadFile:path])
                        NSBeep();
                  }];
}

- (void)stopAlignedMessage {
    NSAlert* alert = _alignedMessage;
    _alignedMessage = nil;
    if (alert && alert.window.sheetParent)
        [alert.window.sheetParent endSheet:alert.window returnCode:NSModalResponseCancel];
}

// EDGE-4: what can be compared with the filter, and done to the two.
- (void)addComparison:(NSMenu*)menu {
    comparisonItems_.clear();
    if (shown_ && _comparisonEdit && loader_)
        comparisonItems_ = comparison_items(*shown_);
    [menu itemAtIndex:1].title =
        @(comparisonItems_.empty() ? words::choose_file : choose_file_title(*shown_));
    for (std::size_t i = 0; i < comparisonItems_.size(); ++i) {
        const auto& c = comparisonItems_[i];
        if (i == 0 || c.separated)
            [menu addItem:[NSMenuItem separatorItem]];
        NSMenuItem* item = [menu addItemWithTitle:ns(c.title)
                                           action:@selector(comparisonChosen:)
                                    keyEquivalent:@""];
        item.target = self;
        item.tag = static_cast<NSInteger>(i);
        item.toolTip = ns(c.help);
        item.enabled = c.enabled;
        item.state = c.checked ? NSControlStateValueOn : NSControlStateValueOff;
    }
}

- (void)comparisonChosen:(NSMenuItem*)item {
    const auto i = static_cast<std::size_t>(item.tag);
    if (item.tag < 0 || i >= comparisonItems_.size())
        return;
    const auto chosen = comparisonItems_[i]; // A refresh may list others meanwhile.
    switch (chosen.does) {
    case ComparisonItem::Does::choose_file:
        [self chooseFile:YES folder:NO];
        break;
    case ComparisonItem::Does::ask_name:
    case ComparisonItem::Does::ask_first:
        [self askComparison:chosen];
        break;
    case ComparisonItem::Does::edit:
        [self sendComparison:chosen.edit];
        break;
    }
}

- (BOOL)chooseComparison:(NSString*)title {
    [self updateFilterMenu];
    NSMenuItem* item = [_chooseButton.menu itemWithTitle:title];
    if (!item.enabled || item.action != @selector(comparisonChosen:))
        return NO;
    [self comparisonChosen:item];
    return YES;
}

// A name for a filter, or the question before Clear Matching, as a sheet on
// the window (as Speakers' questions are). Return sets a name; the question
// has no default button. Escape cancels both.
- (void)askComparison:(const ComparisonItem&)item {
    NSWindow* window = self.window;
    if (!window || !shown_ || _comparisonQuestion)
        return;
    const BOOL naming = item.does == ComparisonItem::Does::ask_name;
    NSAlert* alert = [[NSAlert alloc] init];
    NSTextField* name = nil;
    if (naming) {
        alert.messageText = ns(name_question(item));
        alert.informativeText = @(slot_name_help);
        name = [[NSTextField alloc] initWithFrame:NSMakeRect(0, 0, 260, 24)];
        name.stringValue = ns(item.edit.name);
        name.accessibilityLabel = alert.messageText;
        alert.accessoryView = name;
        alert.window.initialFirstResponder = name;
        [alert addButtonWithTitle:@(slot_name_button)];
    } else {
        const auto question = clear_question(*shown_);
        alert.messageText = ns(question.title);
        alert.informativeText = ns(question.text);
        [alert addButtonWithTitle:ns(question.button)].keyEquivalent = @"";
    }
    [alert addButtonWithTitle:@"Cancel"].keyEquivalent = @"\033";
    _comparisonQuestion = alert;
    _slotNameField = name;
    const auto put = item.edit;
    __weak CONVOLVER_DIAGNOSTIC_VIEW* weakSelf = self;
    __weak NSAlert* asked = alert;
    [alert beginSheetModalForWindow:window
                  completionHandler:^(NSModalResponse response) {
                    CONVOLVER_DIAGNOSTIC_VIEW* view = weakSelf;
                    // Closed meanwhile (stopAskingComparison), it is no longer the one.
                    if (!view || !asked || view->_comparisonQuestion != asked)
                        return;
                    const char* typed = view->_slotNameField.stringValue.UTF8String;
                    auto edit = put;
                    if (naming)
                        edit.name = typed_slot_name(typed ? typed : "");
                    view->_comparisonQuestion = nil;
                    view->_slotNameField = nil;
                    if (response == NSAlertFirstButtonReturn && !(naming && edit == put))
                        [view sendComparison:edit];
                  }];
}

// Start Blind Test, which first offers to match the levels: Return matches
// them, Escape starts nothing.
- (void)startBlind:(const convolver::ComparisonEdit&)edit {
    NSWindow* window = self.window;
    if (!shown_ || _comparisonQuestion)
        return;
    const auto question = blind_question(*shown_);
    if (!question || !window) {
        [self sendComparison:edit];
        return;
    }
    NSAlert* alert = [[NSAlert alloc] init];
    alert.messageText = ns(question->title);
    alert.informativeText = ns(question->text);
    [alert addButtonWithTitle:@(question->match)];
    [alert addButtonWithTitle:@(question->leave)].keyEquivalent = @"";
    [alert addButtonWithTitle:@"Cancel"].keyEquivalent = @"\033";
    _comparisonQuestion = alert;
    const auto matched = edit;
    __weak CONVOLVER_DIAGNOSTIC_VIEW* weakSelf = self;
    __weak NSAlert* asked = alert;
    [alert beginSheetModalForWindow:window
                  completionHandler:^(NSModalResponse response) {
                    CONVOLVER_DIAGNOSTIC_VIEW* view = weakSelf;
                    // Closed meanwhile (stopAskingComparison), it is no longer the one.
                    if (!view || !asked || view->_comparisonQuestion != asked)
                        return;
                    view->_comparisonQuestion = nil;
                    auto starts = matched;
                    starts.on = response == NSAlertFirstButtonReturn;
                    if (starts.on || response == NSAlertSecondButtonReturn)
                        [view sendComparison:starts];
                  }];
}

- (void)stopAskingComparison {
    NSAlert* alert = _comparisonQuestion;
    _comparisonQuestion = nil;
    _slotNameField = nil;
    if (alert && alert.window.sheetParent)
        [alert.window.sheetParent endSheet:alert.window returnCode:NSModalResponseCancel];
}

- (void)fileChosen:(NSMenuItem*)item {
    NSString* path = item.representedObject;
    if (![path isKindOfClass:[NSString class]] || ![self loadFile:path])
        NSBeep();
}

- (std::filesystem::path)examplesFolderPath {
    return self.examplesFolder.length > 0
               ? std::filesystem::path(self.examplesFolder.fileSystemRepresentation)
               : std::filesystem::path();
}

// EDGE-19: the next filter in its folder, or the one before; the first or
// last of `folder` where one is given.
- (BOOL)step:(BOOL)next in:(NSString*)folder {
    // A host told of the new filter may close the window: as sendComparison:.
    CFAutorelease(CFBridgingRetain(self));
    const std::string last = shown_ ? last_step(*shown_) : std::string();
    const BOOL stepped = loader_ && loader_(folder, next ? convolver::FileLoad::next
                                                         : convolver::FileLoad::previous);
    [self refresh];
    if (!stepped || !shown_) {
        NSBeep(); // The window says why, and the next press goes past it.
        return NO;
    }
    if (shown_->filter_path.empty()) // Closed: its report is gone with it.
        return YES;
    if (!is_try_example(shown_->filter_path, [self examplesFolderPath]))
        convolver::remember_recent_step(shown_->filter_path, last);
    say(_stepButtons, ns(shown_->filter_name + ", " + step_note(*shown_).text),
        NSAccessibilityPriorityHigh);
    return YES;
}

- (void)stepClicked:(NSSegmentedControl*)buttons {
    const NSInteger pressed = buttons.selectedSegment;
    if (pressed >= 0) // -1 is neither, not Previous.
        [self step:pressed == 1 in:@""];
}

- (void)stepChosen:(NSMenuItem*)item {
    [self step:item == _nextItem in:@""];
}

- (void)showSteps:(const WindowContent&)c {
    const auto steps = step_controls(c);
    [_stepButtons setToolTip:ns(steps.previous_help) forSegment:0];
    [_stepButtons setToolTip:ns(steps.next_help) forSegment:1];
    for (NSInteger i = 0; i < 2; ++i)
        [_stepButtons setEnabled:steps.enabled forSegment:i];
    _stepButtons.accessibilityHelp = steps.enabled ? nil : ns(steps.next_help);
    _previousItem.enabled = _nextItem.enabled = steps.enabled;
    _previousItem.toolTip = ns(steps.previous_help);
    _nextItem.toolTip = ns(steps.next_help);
}

// Details' table of a list's entries: a tick beside the one that plays, then
// words::list_columns.
- (void)addListTo:(NSStackView*)details {
    listHeading_ = heading(words::rates_in_list);
    listScroll_ = [[NSScrollView alloc] initWithFrame:NSMakeRect(0, 0, inner, 60)];
    listScroll_.borderType = NSBezelBorder;
    listScroll_.verticalScrollElasticity = NSScrollElasticityNone; // The workspace scrolls.
    _listTable = [[NSTableView alloc] initWithFrame:listScroll_.bounds];
    _listTable.allowsColumnReordering = NO;
    _listTable.allowsColumnSelection = NO;
    _listTable.columnAutoresizingStyle = NSTableViewUniformColumnAutoresizingStyle;
    _listTable.rowHeight = ceil(body_font().boundingRectForFont.size.height) + 2;
    _listTable.accessibilityLabel = @(words::rates_in_list);
    NSTableColumn* tick = [[NSTableColumn alloc] initWithIdentifier:@"plays"];
    tick.title = @"";
    tick.width = 18;
    tick.resizingMask = NSTableColumnNoResizing;
    [_listTable addTableColumn:tick];
    for (std::size_t i = 0; i < words::list_columns.size(); ++i) {
        NSTableColumn* column =
            [[NSTableColumn alloc] initWithIdentifier:[NSString stringWithFormat:@"%zu", i]];
        column.title = @(words::list_columns[i]);
        column.resizingMask = i == 0 ? NSTableColumnAutoresizingMask : NSTableColumnNoResizing;
        [_listTable addTableColumn:column];
    }
    _listTable.dataSource = self;
    _listTable.delegate = self;
    listScroll_.documentView = _listTable;
    widths_.view(listScroll_, inner);
    listHeight_ = [listScroll_.heightAnchor constraintEqualToConstant:60];
    listHeight_.active = YES;
    _listNoteField = label(small_font(), secondary_text());
    for (NSView* view in @[ listHeading_, listScroll_, _listNoteField ]) {
        view.hidden = YES;
        [details addArrangedSubview:view];
    }
    [details setCustomSpacing:4 afterView:listHeading_];
    [details setCustomSpacing:5 afterView:listScroll_];
    [details setCustomSpacing:14 afterView:_listNoteField];
}

- (void)showList:(const WindowContent&)c {
    const auto note = list_note(c);
    _listNoteField.stringValue = ns(note);
    _listNoteField.hidden = note.empty();
    if (list_ == c.list)
        return;
    list_ = c.list;
    listHeading_.hidden = listScroll_.hidden = list_.empty();
    // The columns after the file's as wide as what they hold, and the file's
    // the rest.
    NSDictionary* bold = @{
        NSFontAttributeName : [NSFont systemFontOfSize:[NSFont systemFontSize]
                                                weight:NSFontWeightSemibold]
    };
    for (NSUInteger i = 1; i < words::list_columns.size(); ++i) {
        CGFloat wide = [@(words::list_columns[i]) sizeWithAttributes:bold].width;
        for (const auto& row : list_)
            wide = std::max(wide, [ns(i == 1   ? row.rate
                                      : i == 2 ? row.channels
                                               : row.length) sizeWithAttributes:bold]
                                      .width);
        _listTable.tableColumns[i + 1].width = ceil(wide) + 12;
    }
    [_listTable reloadData];
    NSString* plays = nil;
    for (const auto& row : list_)
        if (row.plays)
            plays = ns(row.file + " plays now.");
    _listTable.accessibilityHelp = plays;
    // All its rows, as the workspace scrolls.
    const CGFloat rows = static_cast<CGFloat>(list_.size()) *
                         (_listTable.rowHeight + _listTable.intercellSpacing.height);
    listHeight_.constant =
        [NSScrollView
            frameSizeForContentSize:NSMakeSize(100,
                                               ceil(rows + NSHeight(_listTable.headerView.frame)))
            horizontalScrollerClass:nil
              verticalScrollerClass:nil
                         borderType:listScroll_.borderType
                        controlSize:NSControlSizeRegular
                      scrollerStyle:NSScrollerStyleOverlay]
            .height;
    [_listTable sizeToFit];
}

- (NSInteger)numberOfRowsInTableView:(NSTableView*)table {
    static_cast<void>(table);
    return static_cast<NSInteger>(list_.size());
}

- (nullable NSView*)tableView:(NSTableView*)table
           viewForTableColumn:(nullable NSTableColumn*)column
                          row:(NSInteger)row {
    static_cast<void>(table);
    if (!column || row < 0 || static_cast<std::size_t>(row) >= list_.size())
        return nil;
    const auto& entry = list_[static_cast<std::size_t>(row)];
    NSTextField* field = label(entry.plays ? [NSFont systemFontOfSize:[NSFont systemFontSize]
                                                               weight:NSFontWeightSemibold]
                                           : body_font(),
                               [NSColor labelColor]);
    if ([column.identifier isEqualToString:@"plays"]) {
        field.stringValue = entry.plays ? @"✓" : @"";
        field.textColor = positive_colour();
        field.accessibilityLabel = entry.plays ? @"Plays now" : @"";
    } else {
        const std::array<const std::string*, 4> cells{&entry.file, &entry.rate, &entry.channels,
                                                      &entry.length};
        field.stringValue = ns(*cells.at(static_cast<std::size_t>(column.identifier.integerValue)));
        field.toolTip = field.stringValue;
        field.lineBreakMode = NSLineBreakByTruncatingMiddle;
    }
    NSTableCellView* cell = [[NSTableCellView alloc] initWithFrame:NSZeroRect];
    [cell addSubview:field];
    cell.textField = field;
    [NSLayoutConstraint activateConstraints:@[
        [field.centerYAnchor constraintEqualToAnchor:cell.centerYAnchor],
        [field.leadingAnchor constraintEqualToAnchor:cell.leadingAnchor constant:3],
        [field.trailingAnchor constraintLessThanOrEqualToAnchor:cell.trailingAnchor constant:-3]
    ]];
    return cell;
}

// The entry that plays, on a faint highlight; the tick says it too.
- (void)tableView:(NSTableView*)table didAddRowView:(NSTableRowView*)view forRow:(NSInteger)row {
    static_cast<void>(table);
    if (row >= 0 && static_cast<std::size_t>(row) < list_.size() &&
        list_[static_cast<std::size_t>(row)].plays)
        view.backgroundColor = with_alpha([NSColor controlAccentColor], 0.12);
}

- (BOOL)tableView:(NSTableView*)table shouldSelectRow:(NSInteger)row {
    static_cast<void>(table);
    static_cast<void>(row);
    return NO;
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
    const double value = bypass_.readValue();
    _bypassButton.enabled = !std::isnan(value);
    _bypassButton.state = value >= 0.5 ? NSControlStateValueOn : NSControlStateValueOff;
    if (shown_)
        [self showWatchNote]; // What Bypass leaves in place (EDGE-20).
}

// One click is one edit: begin, set, end, as the VST3 SDK asks of an editor.
- (void)bypassClicked:(NSButton*)button {
    bypass_.beginEdit();
    bypass_.writeValue(button.state == NSControlStateValueOn ? 1.0 : 0.0);
    bypass_.endEdit();
    [self refresh];
}

- (void)referenceToggled:(NSButton*)button {
    [self showReference:button.state == NSControlStateValueOn];
}

- (void)showReference:(BOOL)shown {
    _referenceButton.state = shown ? NSControlStateValueOn : NSControlStateValueOff;
    _referenceField.hidden = !shown;
    [self fit]; // PLUG-110: the workspace grows under the disclosure, which stays put.
}

- (BOOL)loadFile:(NSString*)path {
    return [self loadFile:path how:convolver::FileLoad::chosen];
}

- (BOOL)loadFile:(NSString*)path how:(convolver::FileLoad)how {
    CFAutorelease(CFBridgingRetain(self)); // As step:in:.
    const BOOL accepted = loader_ && path.length > 0 && loader_(path, how);
    // PLUG-45: not the examples, which Try an Example always lists.
    if (accepted && path.UTF8String && !is_try_example(path.UTF8String, [self examplesFolderPath]))
        convolver::remember_recent_file(path.UTF8String);
    [self refresh]; // The report says what plays now, and why a refused file was refused.
    return accepted;
}

- (NSUInteger)startChoosing {
    [self stopChoosing];
    chooseBeside_ = NO;
    return static_cast<NSUInteger>(choose_.start());
}

- (NSUInteger)startComparing {
    const NSUInteger request = [self startChoosing];
    chooseBeside_ = YES;
    return request;
}

- (BOOL)finishChoosing:(NSUInteger)request URL:(NSURL*)url {
    return [self finishChoosing:request URLs:url ? @[ url ] : @[]];
}

- (BOOL)finishChoosing:(NSUInteger)request URLs:(NSArray<NSURL*>*)urls {
    if (!choose_.finish(request))
        return NO; // Forgotten: the window closed, or a newer request replaced it.
    panel_ = nil;
    if (!self.window)
        return NO;
    return
        [self takeFiles:readable_paths(urls)
                    how:chooseBeside_ ? convolver::FileLoad::beside : convolver::FileLoad::chosen];
}

- (BOOL)takeFiles:(NSArray<NSString*>*)paths {
    return [self takeFiles:paths how:convolver::FileLoad::chosen];
}

- (BOOL)takeFiles:(NSArray<NSString*>*)paths how:(convolver::FileLoad)how {
    // The plug-in's own reader, so that a question agrees with the load.
#if defined(CONVOLVER_AU_READER_LIBSNDFILE)
    const auto& reader = convolver::detail::libsndfile_files();
#else
    const auto& reader = convolver::detail::audio_toolbox_files();
#endif
    std::vector<std::string> files;
    for (NSString* path in paths)
        if (const char* text = path.UTF8String)
            files.emplace_back(text);
    if (files.empty())
        return NO;
    [self stopAskingFiles]; // An earlier question is about others.
    const auto choice =
        choose_filter_files(files, shown_ ? host_layout(*shown_) : std::nullopt, reader);
    if (!choice.refusal.empty() || !choice.answers.empty()) {
        [self askFiles:choice how:how];
        return NO;
    }
    if ([self loadFile:ns(choice.path) how:how])
        return YES;
    NSBeep();
    return NO;
}

// A sheet, as Speakers' questions are: what the files leave open, each answer
// loading its path, or why they were refused.
- (void)askFiles:(const convolver::FilterChoice&)choice how:(convolver::FileLoad)how {
    NSWindow* window = self.window;
    if (!window) {
        NSBeep();
        return;
    }
    NSAlert* alert = [[NSAlert alloc] init];
    NSMutableArray<NSString*>* paths = [NSMutableArray array];
    if (!choice.refusal.empty()) {
        const auto message = files_refused(choice.refusal);
        alert.messageText = ns(message.title);
        alert.informativeText = ns(message.text);
        [alert addButtonWithTitle:@(words::ok)];
    } else {
        alert.messageText = ns(choice.title);
        alert.informativeText = ns(choice.text);
        for (const auto& answer : choice.answers) {
            NSButton* button = [alert addButtonWithTitle:ns(answer.label)];
            if (paths.count > 0 || !choice.preset)
                button.keyEquivalent = @"";
            [paths addObject:ns(answer.path)];
        }
        [alert addButtonWithTitle:@(words::cancel)].keyEquivalent = @"\033";
    }
    _filesQuestion = alert;
    __weak CONVOLVER_DIAGNOSTIC_VIEW* weakSelf = self;
    __weak NSAlert* asked = alert;
    [alert beginSheetModalForWindow:window
                  completionHandler:^(NSModalResponse response) {
                    CONVOLVER_DIAGNOSTIC_VIEW* view = weakSelf;
                    // Closed meanwhile (stopAskingFiles), it is no longer the one.
                    if (!view || !asked || view->_filesQuestion != asked)
                        return;
                    view->_filesQuestion = nil;
                    const NSInteger chosen = response - NSAlertFirstButtonReturn;
                    if (chosen >= 0 && chosen < static_cast<NSInteger>(paths.count) &&
                        ![view loadFile:paths[static_cast<NSUInteger>(chosen)] how:how])
                        NSBeep();
                  }];
}

- (void)stopAskingFiles {
    NSAlert* alert = _filesQuestion;
    _filesQuestion = nil;
    if (alert && alert.window.sheetParent)
        [alert.window.sheetParent endSheet:alert.window returnCode:NSModalResponseCancel];
}

// The system's file dialog, as a sheet on Convolver's window, presented
// asynchronously as Apple's file-panel guide describes
// (beginSheetModalForWindow:completionHandler:). In GarageBand, which runs
// the plug-in in a process of its own, a separate dialog window stayed
// behind Convolver's window and took no typing; the sheet takes the keys
// with Convolver's window (jrp's runs of bf7adb6 to abb2edf).
- (void)chooseFilter:(id)sender {
    static_cast<void>(sender);
    [self chooseFile:NO folder:NO];
}

// EDGE-19.
- (void)chooseFolder:(id)sender {
    static_cast<void>(sender);
    [self chooseFile:NO folder:YES];
}

// `beside`: one to compare with the filter that plays (EDGE-4). `folder`: a
// folder of rates.
- (void)chooseFile:(BOOL)beside folder:(BOOL)folder {
    NSWindow* own = self.window;
    if (!own)
        return;                // The button is in the window; nothing to attach to otherwise.
    const NSUInteger request = // Ends an earlier sheet.
        beside ? [self startComparing] : [self startChoosing];
    NSOpenPanel* panel = [NSOpenPanel openPanel];
    panel_ = panel;
    panel.canChooseFiles = !folder;
    panel.canChooseDirectories = folder;
    panel.allowsMultipleSelection = !folder; // Both files of a pair.
    panel.message = folder
                        ? @(words::choose_folder_prompt)
                        : [@(beside ? compare_prompt : choose_prompt) stringByAppendingString:@"."];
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
                    NSArray<NSURL*>* urls = response == NSModalResponseOK ? weakPanel.URLs : nil;
                    if (view)
                        [view finishChoosing:request URLs:urls ? urls : @[]];
                  }];
}

- (NSDragOperation)draggingEntered:(id<NSDraggingInfo>)sender {
    return loader_ && dropped_files(sender).count ? NSDragOperationCopy : NSDragOperationNone;
}

- (BOOL)performDragOperation:(id<NSDraggingInfo>)sender {
    NSArray<NSString*>* files = readable_paths(dropped_files(sender));
    if (files.count == 0)
        return NO;
    [self takeFiles:files];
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
    // PLUG-118: both Copy Diagnostics buttons keep their titles and accessible
    // names; the confirmation shows in the label beside whichever was pressed.
    NSButton* pressed = sender == _problemFixButton ? _problemFixButton : _diagnosticsButton;
    NSTextField* status =
        pressed == _problemFixButton ? _problemFixCopiedField : _diagnosticsCopiedField;
    NSTextField* other =
        pressed == _problemFixButton ? _diagnosticsCopiedField : _problemFixCopiedField;
    other.stringValue = @"";
    status.textColor = copied ? secondary_text() : failure_colour();
    status.stringValue = @(copied ? words::copied : words::copy_failed);
    // DIAG-30: VoiceOver says so too, as the adjacent label alone is silent.
    say(pressed, @(copied ? words::diagnostics_copied : words::diagnostics_not_copied),
        NSAccessibilityPriorityHigh);
    const NSUInteger press = ++copies_;
    __weak NSTextField* weakStatus = status;
    __weak CONVOLVER_DIAGNOSTIC_VIEW* weakSelf = self;
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>(copied_ms) *
                                                        static_cast<int64_t>(NSEC_PER_MSEC)),
                   dispatch_get_main_queue(), ^{
                     CONVOLVER_DIAGNOSTIC_VIEW* view = weakSelf;
                     NSTextField* field = weakStatus;
                     if (view && view->copies_ == press)
                         field.stringValue = @"";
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
