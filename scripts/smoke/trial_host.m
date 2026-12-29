// SPDX-License-Identifier: GPL-2.0-or-later
// HOST-31: a host of the trial's own for the installed Convolver Audio
// Unit, which works the unit's window from inside this program: what a
// person does with the pointer and the keys, done to the window's own
// controls and through the application's own event queue. A program may
// read and work its own windows, so this needs no macOS permission, where
// working the window of another program (REAPER, GarageBand) would need
// the one that overrides the system's protections.
//
// The unit is made through Apple's hosting stack (AUAudioUnit), in this
// process by default, its window asked for with requestViewController, and
// it is started as a host starts one before playing
// (allocateRenderResources). It can also play a clip through the unit, in
// blocks of 512 frames at the pace of a sound device on a thread of its
// own, so that the window shows what it shows in a host that plays, and
// render the clip to a file for comparison with the command-line tool's.
// The sound goes in and out through the unit's own Audio Unit calls (an
// input callback and AudioUnitRender), as the Audio Unit's own tests do: a
// render block's input block did not reach this unit (run 52466986199,
// every block refused for want of an input). No sound device is opened
// and nothing is heard. With --out-of-process the unit and its window
// run in AUHostingService, as GarageBand hosts them: the window can then
// be shown and sized, but not read or worked from here.
//
// The window floats above other programs' windows and takes no keys from
// them. Convolver stops refreshing a window that is not in sight (wholly
// covered, on another desktop, the screen locked or asleep), so what such a
// window shows is old: the commands that read it refuse then, with a reason
// that begins "not in sight".
//
// Build: xcrun clang -fobjc-arc -O -o trial_host trial_host.m -framework AppKit
//            -framework AudioToolbox -framework CoreAudioKit -framework AVFoundation
// Usage: trial_host CODES [--out-of-process] [--seconds N]
//   CODES       the unit's type, subtype and manufacturer, as "aufx,Conv,CONV"
//   --seconds   how long the window stays (default 600)
// Prints "READY pid=N" once the window is up, then takes commands on
// standard input, a line each, its fields separated by tabs:
//   NUMBER <TAB> COMMAND <TAB> ARGUMENT...
// and answers each with its lines and then "== NUMBER ok" or
// "== NUMBER failed: REASON". LABEL is a control's accessibility label.
//   tree                 what accessibility says of the window, a line an element
//   value LABEL          what the control holds
//   choose LABEL ITEM... the first ITEM the menu or row of segments has
//   press LABEL          the button
//   focus LABEL          puts the keys in the control (a text box's text is selected)
//   keys ROUTE           how type and key deliver a key from now on: "window" (as the
//                        application takes one from its queue and sends it to the
//                        window, the default) or "responder" (straight to the control
//                        that has the keys, as a plug-in's host hands one on)
//   type TEXT            TEXT as key presses (digits, minus, full stop, space)
//   key NAME             one key: return, escape, tab or space
//   sight                whether the window is in sight, is the key window, and
//                        whether this program is the one in front
//   drop PATH            the file dropped on the window, as from Finder
//   parameters           the unit's parameters as the host reads them: NAME=VALUE
//   rate HZ              the unit stopped, given that sample rate, and started again;
//                        clicks play on at the new rate, a clip from a file stops
//   play [PATH]          plays the sound file, over and over, through the unit; with
//                        no PATH, a short tone twice a second that the host makes
//   stop                 stops playing
//   levels               the peaks going in and coming out since the last time, how
//                        many blocks were rendered and how many the unit refused
//   render PATH SECONDS  the unit reset, then the clip played once from its start and
//                        silence after it, SECONDS in all, its output written to the
//                        32-bit float WAV file PATH with the unit's own latency left
//                        out; playing then goes on from the clip's start
//   appearance NAME      the window in dark, light or the system's appearance
//   disclose TEXT        clicks the disclosure triangle beside the text TEXT
//   resize W H           the window's content given that size, in points
//   picture PATH         the window's content drawn into a PNG file
//   quit                 ends the program
// It ends when its time is up, when told to quit, or when its standard
// input closes (the program that started it has gone). Exits 0 then, and 2
// when the unit or its window cannot be made.

#import <AVFoundation/AVFoundation.h>
#import <AppKit/AppKit.h>
#import <AudioToolbox/AudioToolbox.h>
#import <CoreAudioKit/CoreAudioKit.h>
#include <math.h>
#include <stdatomic.h>
#include <stddef.h>
#include <time.h>

static AVAudioUnit* gNode; // Keeps the unit, and gives the instance that sound goes through.
static AUAudioUnit* gUnit;
static NSWindow* gWindow;
static BOOL gKeysToResponder = NO;

static void say(NSString* text) {
    printf("%s\n", text.UTF8String);
    fflush(stdout);
}

// Ends at once. The unit's module is still loaded, with its window, timers
// and workers alive: exit() would run the module's static destructors under
// them, and a crash there would leave a report outside the trial's folder.
static void leave(int status) {
    fflush(stdout);
    fflush(stderr);
    _exit(status);
}

static void fail(NSString* message) {
    fprintf(stderr, "trial_host: %s\n", message.UTF8String);
    leave(2);
}

static BOOL in_sight(void) {
    return gWindow.visible && (gWindow.occlusionState & NSWindowOcclusionStateVisible) != 0;
}

static NSString* const kNotInSight =
    @"not in sight: the window is covered, on another desktop, or the screen is locked or asleep, and "
    @"Convolver does not refresh a window nobody can see";

static OSType four_character_code(NSString* text) {
    OSType code = 0;
    const char* bytes = text.UTF8String;
    for (size_t i = 0; bytes[i] != 0; ++i)
        code = (code << 8) | (unsigned char)bytes[i];
    return code;
}

// One line, whatever the text holds.
static NSString* one_line(NSString* text) {
    NSString* flat = [text stringByReplacingOccurrencesOfString:@"\r" withString:@" "];
    flat = [flat stringByReplacingOccurrencesOfString:@"\n" withString:@" / "];
    flat = [flat stringByReplacingOccurrencesOfString:@"\t" withString:@" "];
    // Long enough for Technical details whole: a cut would fall at another
    // place on each Mac, after the folders in front of the filter's name.
    return flat.length > 4000 ? [[flat substringToIndex:4000] stringByAppendingString:@"…"] : flat;
}

// -- the window's views -------------------------------------------------

static void collect(NSView* view, NSMutableArray<NSView*>* found) {
    [found addObject:view];
    for (NSView* child in view.subviews)
        collect(child, found);
}

static NSArray<NSView*>* all_views(void) {
    NSMutableArray<NSView*>* found = [NSMutableArray array];
    if (gWindow.contentView)
        collect(gWindow.contentView, found);
    return found;
}

// The first control on show whose accessibility label is `label`.
static NSView* labelled(NSString* label) {
    for (NSView* view in all_views()) {
        if (!view.hiddenOrHasHiddenAncestor && [view.accessibilityLabel isEqualToString:label])
            return view;
    }
    return nil;
}

static NSString* value_of(NSView* view) {
    if ([view isKindOfClass:NSPopUpButton.class])
        return ((NSPopUpButton*)view).titleOfSelectedItem ?: @"";
    if ([view isKindOfClass:NSSegmentedControl.class]) {
        NSSegmentedControl* bar = (NSSegmentedControl*)view;
        return bar.selectedSegment >= 0 ? ([bar labelForSegment:bar.selectedSegment] ?: @"") : @"";
    }
    if ([view isKindOfClass:NSButton.class]) {
        NSButton* button = (NSButton*)view;
        return [NSString
            stringWithFormat:@"%@ (%@)", button.title, button.state == NSControlStateValueOn ? @"on" : @"off"];
    }
    if ([view isKindOfClass:NSTextView.class])
        return ((NSTextView*)view).string ?: @"";
    if ([view isKindOfClass:NSControl.class])
        return ((NSControl*)view).stringValue ?: @"";
    id value = view.accessibilityValue;
    return value ? [value description] : @"";
}

// -- what accessibility says of the window ------------------------------

static void describe(id element, int depth, NSMutableArray<NSString*>* lines) {
    if (depth > 60 || lines.count > 20000 || ![element conformsToProtocol:@protocol(NSAccessibility)])
        return;
    id<NSAccessibility> part = element;
    NSMutableString* line = [NSMutableString string];
    for (int i = 0; i < depth; ++i)
        [line appendString:@"  "];
    [line appendString:part.accessibilityRole ?: NSStringFromClass([element class])];
    NSString* label = part.accessibilityLabel;
    NSString* title = part.accessibilityTitle;
    id value = part.accessibilityValue;
    if (label.length)
        [line appendFormat:@" label=\"%@\"", one_line(label)];
    if (title.length)
        [line appendFormat:@" title=\"%@\"", one_line(title)];
    if (value)
        [line appendFormat:@" value=\"%@\"", one_line([value description])];
    if (!part.accessibilityEnabled)
        [line appendString:@" disabled"];
    [lines addObject:line];
    for (id child in NSAccessibilityUnignoredChildren(part.accessibilityChildren ?: @[]))
        describe(child, depth + 1, lines);
}

// -- keys, through the application's own queue --------------------------

// The key as the application takes it from its queue, which makes it the
// application's current event (Convolver's Escape looks at that), and then
// sends it on: to the window, whose control with the keys takes it, or
// (gKeysToResponder) straight to that control, as a plug-in's host hands a
// key on. Either way it stays in this program.
static BOOL send_key(NSEventType type, NSString* characters, unsigned short code) {
    [NSApp postEvent:[NSEvent keyEventWithType:type
                                      location:NSZeroPoint
                                 modifierFlags:0
                                     timestamp:NSProcessInfo.processInfo.systemUptime
                                  windowNumber:gWindow.windowNumber
                                       context:nil
                                    characters:characters
                   charactersIgnoringModifiers:characters
                                     isARepeat:NO
                                       keyCode:code]
             atStart:YES];
    NSEvent* event = [NSApp nextEventMatchingMask:NSEventMaskKeyDown | NSEventMaskKeyUp
                                        untilDate:NSDate.distantPast
                                           inMode:NSDefaultRunLoopMode
                                          dequeue:YES];
    if (!event)
        return NO;
    if (!gKeysToResponder) {
        [gWindow sendEvent:event];
        return YES;
    }
    NSResponder* holder = gWindow.firstResponder;
    if (!holder)
        return NO;
    if (type == NSEventTypeKeyDown)
        [holder keyDown:event];
    else
        [holder keyUp:event];
    return YES;
}

static BOOL press_key(NSString* characters, unsigned short code) {
    return send_key(NSEventTypeKeyDown, characters, code) && send_key(NSEventTypeKeyUp, characters, code);
}

// The key codes of an ANSI keyboard for what the trial types.
static int code_of(unichar character) {
    switch (character) {
    case '0': return 29;
    case '1': return 18;
    case '2': return 19;
    case '3': return 20;
    case '4': return 21;
    case '5': return 23;
    case '6': return 22;
    case '7': return 26;
    case '8': return 28;
    case '9': return 25;
    case '-': return 27;
    case '.': return 47;
    case ' ': return 49;
    default: return -1;
    }
}

// -- a file dropped on the window ---------------------------------------

@interface TrialDrop : NSObject <NSDraggingInfo>
@property(strong) NSPasteboard* board;
@property(weak) NSWindow* window;
@property NSPoint place;
@end

@implementation TrialDrop
@synthesize draggingFormation;
@synthesize animatesToDestination;
@synthesize numberOfValidItemsForDrop;
- (NSWindow*)draggingDestinationWindow {
    return self.window;
}
- (NSDragOperation)draggingSourceOperationMask {
    return NSDragOperationCopy | NSDragOperationGeneric;
}
- (NSPoint)draggingLocation {
    return self.place;
}
- (NSPoint)draggedImageLocation {
    return self.place;
}
- (NSImage*)draggedImage {
    return nil;
}
- (NSPasteboard*)draggingPasteboard {
    return self.board;
}
- (id)draggingSource {
    return nil;
}
- (NSInteger)draggingSequenceNumber {
    return 1;
}
- (void)slideDraggedImageTo:(NSPoint)point {
    (void)point;
}
- (NSArray<NSString*>*)namesOfPromisedFilesDroppedAtDestination:(NSURL*)destination {
    (void)destination;
    return nil;
}
- (void)enumerateDraggingItemsWithOptions:(NSDraggingItemEnumerationOptions)options
                                  forView:(NSView*)view
                                  classes:(NSArray<Class>*)classes
                            searchOptions:(NSDictionary<NSPasteboardReadingOptionKey, id>*)searchOptions
                               usingBlock:(void (^)(NSDraggingItem*, NSInteger, BOOL*))block {
    (void)options;
    (void)view;
    (void)classes;
    (void)searchOptions;
    (void)block;
}
- (NSSpringLoadingHighlight)springLoadingHighlight {
    return NSSpringLoadingHighlightNone;
}
- (void)resetSpringLoading {
}
@end

// nil when the window took the file, and otherwise why it did not.
static NSString* drop_file(NSString* path) {
    if (![NSFileManager.defaultManager fileExistsAtPath:path])
        return [NSString stringWithFormat:@"there is no file at %@", path];
    NSView* target = nil;
    for (NSView* view in all_views()) {
        if (!view.hiddenOrHasHiddenAncestor && [view.registeredDraggedTypes containsObject:NSPasteboardTypeFileURL]) {
            target = view;
            break;
        }
    }
    if (!target)
        return @"no view of the window takes dropped files";
    TrialDrop* drop = [[TrialDrop alloc] init];
    drop.board = [NSPasteboard pasteboardWithUniqueName];
    [drop.board clearContents];
    [drop.board writeObjects:@[ [NSURL fileURLWithPath:path] ]];
    drop.window = gWindow;
    drop.place = [target convertPoint:NSMakePoint(NSMidX(target.bounds), NSMidY(target.bounds)) toView:nil];
    NSString* refused = nil;
    NSDragOperation offered = NSDragOperationNone;
    if ([target respondsToSelector:@selector(draggingEntered:)])
        offered = [target draggingEntered:drop];
    if (offered == NSDragOperationNone) {
        refused = @"the window refused the file as it was dragged in";
    } else {
        if ([target respondsToSelector:@selector(prepareForDragOperation:)] && ![target prepareForDragOperation:drop])
            refused = @"the window refused the file as it was let go";
        else if (![target respondsToSelector:@selector(performDragOperation:)] || ![target performDragOperation:drop])
            refused = @"the window did not take the dropped file";
        else if ([target respondsToSelector:@selector(concludeDragOperation:)])
            [target concludeDragOperation:drop];
    }
    [drop.board releaseGlobally];
    if (!refused)
        say([NSString stringWithFormat:@"dropped on %@", NSStringFromClass(target.class)]);
    return refused;
}

// -- the commands -------------------------------------------------------

// nil when the command was done, and otherwise why it was not.
static NSString* choose(NSView* view, NSArray<NSString*>* items) {
    if ([view isKindOfClass:NSPopUpButton.class]) {
        NSPopUpButton* popup = (NSPopUpButton*)view;
        if (!popup.enabled)
            return @"the menu is not enabled";
        NSMenu* menu = popup.menu;
        if ([menu.delegate respondsToSelector:@selector(menuNeedsUpdate:)])
            [menu.delegate menuNeedsUpdate:menu];
        for (NSString* item in items) {
            NSInteger index = [popup indexOfItemWithTitle:item];
            if (index < 0)
                continue;
            if (![popup itemAtIndex:index].enabled)
                return [NSString stringWithFormat:@"%@ is not enabled", item];
            if (popup.pullsDown) {
                [menu performActionForItemAtIndex:index];
            } else {
                [popup selectItemAtIndex:index];
                [popup sendAction:popup.action to:popup.target];
            }
            say([NSString stringWithFormat:@"chose %@ in the menu", item]);
            return nil;
        }
        return [NSString
            stringWithFormat:@"the menu has none of those; it has: %@", [popup.itemTitles componentsJoinedByString:@", "]];
    }
    if ([view isKindOfClass:NSSegmentedControl.class]) {
        NSSegmentedControl* bar = (NSSegmentedControl*)view;
        NSMutableArray<NSString*>* has = [NSMutableArray array];
        for (NSInteger i = 0; i < bar.segmentCount; ++i)
            [has addObject:[bar labelForSegment:i] ?: @""];
        for (NSString* item in items) {
            NSUInteger index = [has indexOfObject:item];
            if (index == NSNotFound)
                continue;
            if (!bar.enabled || ![bar isEnabledForSegment:(NSInteger)index])
                return [NSString stringWithFormat:@"%@ is not enabled", item];
            bar.selectedSegment = (NSInteger)index;
            [bar sendAction:bar.action to:bar.target];
            say([NSString stringWithFormat:@"chose the segment %@", item]);
            return nil;
        }
        return [NSString stringWithFormat:@"the row has none of those; it has: %@", [has componentsJoinedByString:@", "]];
    }
    return [NSString stringWithFormat:@"a %@ is neither a menu nor a row of segments", NSStringFromClass(view.class)];
}

// -- sound ---------------------------------------------------------------

enum { kBlock = 512, kMostChannels = 8 };

// Held around every render and around every change to the unit's format or
// to the clip, so that the thread that plays never renders across one.
static NSLock* gSoundLock;
static BOOL gStarted = NO; // Whether the unit has its render resources.
static NSArray<NSData*>* gClip; // A channel each, 32-bit floats.
static long gClipFrames = 0;
static double gClipRate = 0; // 0 for the tone this host makes.
static long gClipAt = 0;
static double gSampleTime = 0;
static atomic_bool gPlaying = false;
static NSThread* gPlayer;
static float gInput[kMostChannels][kBlock];
static float gOutput[kMostChannels][kBlock];
static float gInputPeak = 0;
static float gOutputPeak = 0;
static long gBlocks = 0;
static long gRefused = 0;
static AUAudioUnitStatus gLastRefusal = noErr;

static double unit_rate(void) {
    return gUnit.outputBusses.count > 0 ? [gUnit.outputBusses objectAtIndexedSubscript:0].format.sampleRate : 0;
}

static unsigned unit_channels(AUAudioUnitBusArray* busses) {
    return busses.count > 0 ? [busses objectAtIndexedSubscript:0].format.channelCount : 0;
}

// A 1 kHz tone for 20 ms twice a second, at half of full scale, on every
// channel: a meter moves and a filter's echo is a second burst.
static void make_tone(double rate) {
    const long frames = lround(rate / 2);
    NSMutableData* channel = [NSMutableData dataWithLength:(NSUInteger)frames * sizeof(float)];
    float* samples = channel.mutableBytes;
    const long burst = lround(rate * 0.02);
    for (long i = 0; i < burst && i < frames; ++i)
        samples[i] = (float)(0.5 * sin(2.0 * M_PI * 1000.0 * (double)i / rate));
    gClip = @[ channel ];
    gClipFrames = frames;
    gClipRate = 0;
    gClipAt = 0;
}

static NSString* load_clip(NSString* path) {
    NSError* error = nil;
    AVAudioFile* file = [[AVAudioFile alloc] initForReading:[NSURL fileURLWithPath:path] error:&error];
    if (!file)
        return [NSString stringWithFormat:@"cannot read %@: %@", path, error.localizedDescription];
    AVAudioFormat* format = file.processingFormat;
    if (file.length <= 0 || file.length > (AVAudioFramePosition)(format.sampleRate * 600))
        return @"the clip is empty or longer than ten minutes";
    if (fabs(format.sampleRate - unit_rate()) > 0.5)
        return [NSString stringWithFormat:@"the clip is at %.0f Hz and the unit runs at %.0f Hz", format.sampleRate,
                                          unit_rate()];
    AVAudioPCMBuffer* buffer = [[AVAudioPCMBuffer alloc] initWithPCMFormat:format
                                                             frameCapacity:(AVAudioFrameCount)file.length];
    if (!buffer || ![file readIntoBuffer:buffer error:&error] || buffer.frameLength == 0 || !buffer.floatChannelData)
        return [NSString stringWithFormat:@"cannot read the sound in %@: %@", path, error.localizedDescription];
    NSMutableArray<NSData*>* channels = [NSMutableArray array];
    for (AVAudioChannelCount channel = 0; channel < format.channelCount && channel < kMostChannels; ++channel)
        [channels addObject:[NSData dataWithBytes:buffer.floatChannelData[channel]
                                           length:buffer.frameLength * sizeof(float)]];
    gClip = channels;
    gClipFrames = buffer.frameLength;
    gClipRate = format.sampleRate;
    gClipAt = 0;
    return nil;
}

// The unit asks for its input: the block that render_block has put in gInput.
static OSStatus supply_input(void* context, AudioUnitRenderActionFlags* flags, const AudioTimeStamp* stamp, UInt32 bus,
                             UInt32 frames, AudioBufferList* data) {
    (void)context;
    (void)flags;
    (void)stamp;
    (void)bus;
    const UInt32 count = MIN(frames, (UInt32)kBlock);
    for (UInt32 channel = 0; channel < data->mNumberBuffers && channel < kMostChannels; ++channel) {
        if (data->mBuffers[channel].mData == NULL)
            data->mBuffers[channel].mData = gInput[channel];
        else
            memcpy(data->mBuffers[channel].mData, gInput[channel], count * sizeof(float));
        data->mBuffers[channel].mDataByteSize = count * sizeof(float);
    }
    return noErr;
}

// One block through the unit. The caller holds gSoundLock. The clip goes
// round again at its end when `loop`, and is followed by silence when not.
// The output is left in gOutput.
static AUAudioUnitStatus render_block(BOOL loop) {
    const unsigned inputs = MIN(unit_channels(gUnit.inputBusses), (unsigned)kMostChannels);
    const unsigned outputs = MIN(unit_channels(gUnit.outputBusses), (unsigned)kMostChannels);
    for (unsigned channel = 0; channel < kMostChannels; ++channel) {
        const float* source =
            gClip.count > 0 && gClipFrames > 0 ? gClip[MIN(channel, (unsigned)gClip.count - 1)].bytes : NULL;
        for (long i = 0; i < kBlock; ++i) {
            const long at = gClipAt + i;
            float sample = 0;
            if (source && (loop || at < gClipFrames))
                sample = source[at % gClipFrames];
            gInput[channel][i] = sample;
            if (channel < inputs)
                gInputPeak = fmaxf(gInputPeak, fabsf(sample));
        }
        memset(gOutput[channel], 0, sizeof gOutput[channel]);
    }
    gClipAt = loop && gClipFrames > 0 ? (gClipAt + kBlock) % gClipFrames : gClipAt + kBlock;

    _Alignas(AudioBufferList) char storage[offsetof(AudioBufferList, mBuffers) + kMostChannels * sizeof(AudioBuffer)];
    AudioBufferList* list = (AudioBufferList*)storage;
    list->mNumberBuffers = outputs;
    for (unsigned channel = 0; channel < outputs; ++channel) {
        list->mBuffers[channel].mNumberChannels = 1;
        list->mBuffers[channel].mDataByteSize = kBlock * sizeof(float);
        list->mBuffers[channel].mData = gOutput[channel];
    }
    AudioTimeStamp stamp = {0};
    stamp.mSampleTime = gSampleTime;
    stamp.mFlags = kAudioTimeStampSampleTimeValid;
    AudioUnitRenderActionFlags flags = 0;
    const OSStatus status = AudioUnitRender(gNode.audioUnit, &flags, &stamp, 0, kBlock, list);
    gSampleTime += kBlock;
    ++gBlocks;
    if (status != noErr) {
        ++gRefused;
        gLastRefusal = status;
        return status;
    }
    for (unsigned channel = 0; channel < outputs; ++channel) {
        // The unit may hand back a buffer of its own.
        const float* out = list->mBuffers[channel].mData;
        if (out && out != gOutput[channel])
            memcpy(gOutput[channel], out, sizeof gOutput[channel]);
        for (long i = 0; i < kBlock; ++i)
            gOutputPeak = fmaxf(gOutputPeak, fabsf(gOutput[channel][i]));
    }
    return noErr;
}

static void play_on(void) {
    uint64_t next = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
    while (atomic_load(&gPlaying)) {
        double rate = 0;
        // A pool for each block: what a block leaves behind does not pile up until playing stops.
        @autoreleasepool {
            [gSoundLock lock];
            if (gStarted && atomic_load(&gPlaying)) {
                rate = unit_rate();
                render_block(YES);
            }
            [gSoundLock unlock];
        }
        next += (uint64_t)(1e9 * kBlock / (rate > 0 ? rate : 48000.0));
        const uint64_t now = clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
        if (next > now) {
            const struct timespec wait = {(time_t)((next - now) / 1000000000ull), (long)((next - now) % 1000000000ull)};
            nanosleep(&wait, NULL);
        } else if (now - next > 500000000ull) {
            next = now; // Fell behind (the machine slept): no burst to catch up.
        }
    }
}

static void stop_playing(void) {
    if (!atomic_exchange(&gPlaying, false))
        return;
    // The thread leaves between blocks: once the lock is ours it renders no more.
    [gSoundLock lock];
    [gSoundLock unlock];
    while (gPlayer && !gPlayer.finished)
        usleep(1000);
    gPlayer = nil;
}

static void start_playing(void) {
    if (atomic_exchange(&gPlaying, true))
        return;
    gPlayer = [[NSThread alloc] initWithBlock:^{
      play_on();
    }];
    gPlayer.name = @"trial_host playing";
    gPlayer.qualityOfService = NSQualityOfServiceUserInteractive;
    [gPlayer start];
}

static NSString* play(NSString* path) {
    if (unit_channels(gUnit.inputBusses) > kMostChannels || unit_channels(gUnit.outputBusses) > kMostChannels)
        return @"the unit has more channels than this host plays";
    if (!gStarted)
        return @"the unit has not started";
    stop_playing();
    [gSoundLock lock];
    NSString* problem = nil;
    if (path)
        problem = load_clip(path);
    else
        make_tone(unit_rate());
    [gSoundLock unlock];
    if (problem)
        return [problem stringByAppendingString:@"; nothing plays now"];
    say([NSString stringWithFormat:@"playing %@: %ld frames at %.0f Hz, %lu channel(s), in blocks of %d",
                                   path ? path.lastPathComponent : @"its own tone", gClipFrames, unit_rate(),
                                   (unsigned long)gClip.count, kBlock]);
    start_playing();
    return nil;
}

static NSString* decibels(float peak) {
    return peak > 0 ? [NSString stringWithFormat:@"%.1f dBFS", 20.0 * log10((double)peak)] : @"silence";
}

static void say_levels(void) {
    [gSoundLock lock];
    NSString* text = [NSString
        stringWithFormat:@"playing: %@; in: %@; out: %@; blocks: %ld; refused: %ld%@",
                         atomic_load(&gPlaying) ? @"yes" : @"no", decibels(gInputPeak), decibels(gOutputPeak), gBlocks,
                         gRefused,
                         gRefused ? [NSString stringWithFormat:@" (the last with status %d)", (int)gLastRefusal] : @""];
    gInputPeak = gOutputPeak = 0;
    gBlocks = gRefused = 0;
    [gSoundLock unlock];
    say(text);
}

static NSString* render_to(NSString* path, double seconds) {
    if (gClip.count == 0 || gClipRate == 0)
        return @"render takes a clip from a file: play one first";
    if (seconds <= 0 || seconds > 600)
        return @"render takes a number of seconds, ten minutes at most";
    const BOOL was = atomic_load(&gPlaying);
    stop_playing();
    NSString* problem = nil;
    [gSoundLock lock];
    @autoreleasepool {
        const double rate = unit_rate();
        // A clip from a file is at one rate; rendered at another it would be a different sound in a file
        // that says nothing of it.
        if (!gStarted)
            problem = @"the unit has not started";
        else if (gClipRate != rate)
            problem = [NSString stringWithFormat:@"the clip is at %.0f Hz and the unit runs at %.0f Hz: play the clip again",
                                                 gClipRate, rate];
        if (!problem)
            [gUnit reset];
        const unsigned outputs = MIN(unit_channels(gUnit.outputBusses), (unsigned)kMostChannels);
        const long latency = lround(gUnit.latency * rate);
        const long total = lround(seconds * rate);
        NSError* error = nil;
        AVAudioFile* file = problem ? nil
                                    : [[AVAudioFile alloc] initForWriting:[NSURL fileURLWithPath:path]
                                                       settings:@{
                                                           AVFormatIDKey : @(kAudioFormatLinearPCM),
                                                           AVSampleRateKey : @(rate),
                                                           AVNumberOfChannelsKey : @(outputs),
                                                           AVLinearPCMBitDepthKey : @32,
                                                           AVLinearPCMIsFloatKey : @YES,
                                                           AVLinearPCMIsBigEndianKey : @NO
                                                       }
                                                   commonFormat:AVAudioPCMFormatFloat32
                                                    interleaved:NO
                                                          error:&error];
        AVAudioPCMBuffer* block = file ? [[AVAudioPCMBuffer alloc] initWithPCMFormat:file.processingFormat
                                                                       frameCapacity:kBlock]
                                       : nil;
        if (problem) {
            // Said below; no file was made.
        } else if (!file || !block || !block.floatChannelData) {
            problem = [NSString stringWithFormat:@"cannot write %@: %@", path, error.localizedDescription];
        } else {
            gClipAt = 0;
            // `at` is where this block begins in the file; the unit's latency comes before 0.
            for (long at = -latency; at < total && !problem; at += kBlock) {
                const AUAudioUnitStatus status = render_block(NO);
                if (status != noErr) {
                    problem = [NSString stringWithFormat:@"the unit refused a block with status %d", (int)status];
                    break;
                }
                const long skip = at < 0 ? MIN(-at, (long)kBlock) : 0;
                const long keep = MIN((long)kBlock - skip, total - (at + skip));
                if (keep <= 0)
                    continue;
                for (unsigned channel = 0; channel < outputs; ++channel)
                    memcpy(block.floatChannelData[channel], gOutput[channel] + skip, (size_t)keep * sizeof(float));
                block.frameLength = (AVAudioFrameCount)keep;
                if (![file writeFromBuffer:block error:&error])
                    problem = [NSString stringWithFormat:@"cannot write %@: %@", path, error.localizedDescription];
            }
            if (!problem)
                say([NSString stringWithFormat:@"%@: %ld frames at %.0f Hz, %u channel(s); the unit's latency of "
                                               @"%ld frame(s) left out",
                                               path.lastPathComponent, total, rate, outputs, latency]);
        }
        file = nil; // Closed before anything reads it.
    }
    gClipAt = 0;
    [gSoundLock unlock];
    if (was)
        start_playing();
    return problem;
}

static NSString* set_rate(double rate) {
    if (rate < 8000 || rate > 768000)
        return @"that is not a sample rate";
    const BOOL was = atomic_load(&gPlaying);
    stop_playing();
    [gSoundLock lock];
    gStarted = NO;
    [gUnit deallocateRenderResources];
    NSError* error = nil;
    BOOL done = YES;
    if (gUnit.inputBusses.count > 0) {
        AUAudioUnitBus* bus = [gUnit.inputBusses objectAtIndexedSubscript:0];
        AVAudioFormat* format = [[AVAudioFormat alloc] initStandardFormatWithSampleRate:rate
                                                                               channels:bus.format.channelCount];
        done = [bus setFormat:format error:&error];
    }
    if (done && gUnit.outputBusses.count > 0) {
        AUAudioUnitBus* bus = [gUnit.outputBusses objectAtIndexedSubscript:0];
        AVAudioFormat* format = [[AVAudioFormat alloc] initStandardFormatWithSampleRate:rate
                                                                               channels:bus.format.channelCount];
        done = [bus setFormat:format error:&error];
    }
    if (done)
        done = [gUnit allocateRenderResourcesAndReturnError:&error];
    if (!done) {
        [gSoundLock unlock];
        return [NSString stringWithFormat:@"the unit did not start at %.0f Hz: %@", rate, error.localizedDescription];
    }
    gStarted = YES;
    AVAudioFormat* now = [gUnit.outputBusses objectAtIndexedSubscript:0].format;
    // Its own tone goes on at the new rate; a clip from a file is at the old one.
    const BOOL tone = gClipRate == 0;
    if (was && tone)
        make_tone(now.sampleRate);
    [gSoundLock unlock];
    say([NSString stringWithFormat:@"started: %.0f Hz, %u output channels", now.sampleRate, now.channelCount]);
    if (was && tone)
        start_playing();
    else if (was)
        say([NSString stringWithFormat:@"stopped playing: the clip is at %.0f Hz", gClipRate]);
    return nil;
}

// The disclosure triangle nearest, in the window's order, to the text.
static NSString* disclose(NSString* text) {
    NSArray<NSView*>* views = all_views();
    NSInteger at = NSNotFound;
    for (NSUInteger i = 0; i < views.count && at == NSNotFound; ++i) {
        NSView* view = views[i];
        if (!view.hiddenOrHasHiddenAncestor && [view isKindOfClass:NSTextField.class] &&
            [((NSTextField*)view).stringValue isEqualToString:text])
            at = (NSInteger)i;
    }
    if (at == NSNotFound)
        return [NSString stringWithFormat:@"the window shows no text %@", text];
    NSButton* nearest = nil;
    NSInteger distance = NSIntegerMax;
    for (NSUInteger i = 0; i < views.count; ++i) {
        NSView* view = views[i];
        if (view.hiddenOrHasHiddenAncestor || ![view isKindOfClass:NSButton.class] ||
            ((NSButton*)view).bezelStyle != NSBezelStyleDisclosure)
            continue;
        const NSInteger away = labs((NSInteger)i - at);
        if (away < distance) {
            distance = away;
            nearest = (NSButton*)view;
        }
    }
    if (!nearest || !nearest.enabled)
        return [NSString stringWithFormat:@"no disclosure triangle is beside %@", text];
    [nearest performClick:nil];
    say([NSString stringWithFormat:@"%@ is now %@", text, nearest.state == NSControlStateValueOn ? @"open" : @"closed"]);
    return nil;
}

static NSString* take_picture(NSString* path) {
    NSView* view = gWindow.contentView;
    NSBitmapImageRep* drawn = [view bitmapImageRepForCachingDisplayInRect:view.bounds];
    if (!drawn)
        return @"the window gave nothing to draw into";
    // The window's own background first, in its light or dark appearance:
    // the views draw none, and a picture with nothing behind light text reads
    // wrongly wherever it is shown.
    NSGraphicsContext* context = [NSGraphicsContext graphicsContextWithBitmapImageRep:drawn];
    if (context) {
        [view.effectiveAppearance performAsCurrentDrawingAppearance:^{
          [NSGraphicsContext saveGraphicsState];
          NSGraphicsContext.currentContext = context;
          [(gWindow.backgroundColor ?: NSColor.windowBackgroundColor) setFill];
          NSRectFill(NSMakeRect(0, 0, drawn.pixelsWide, drawn.pixelsHigh));
          [context flushGraphics];
          [NSGraphicsContext restoreGraphicsState];
        }];
    }
    [view cacheDisplayInRect:view.bounds toBitmapImageRep:drawn];
    NSData* png = [drawn representationUsingType:NSBitmapImageFileTypePNG properties:@{}];
    if (!png || ![png writeToFile:path atomically:YES])
        return [NSString stringWithFormat:@"could not write %@", path];
    say([NSString stringWithFormat:@"%@: %lu bytes, %ld by %ld pixels", path.lastPathComponent,
                                   (unsigned long)png.length, (long)drawn.pixelsWide, (long)drawn.pixelsHigh]);
    return nil;
}

static NSString* run_command(NSString* command, NSArray<NSString*>* arguments) {
    if ([command isEqualToString:@"quit"]) {
        return nil; // The caller ends the program once this is answered.
    }
    if (!gWindow)
        return @"the window is not up yet";
    NSString* first = arguments.count > 0 ? arguments[0] : nil;
    if ([command isEqualToString:@"sight"]) {
        say([NSString stringWithFormat:@"in sight: %@; key window: %@; this program in front: %@; the keys are in %@",
                                       in_sight() ? @"yes" : @"no", gWindow.keyWindow ? @"yes" : @"no",
                                       NSApp.active ? @"yes" : @"no",
                                       NSStringFromClass([gWindow.firstResponder class])]);
        return nil;
    }
    if ([command isEqualToString:@"keys"]) {
        if (![first isEqualToString:@"window"] && ![first isEqualToString:@"responder"])
            return @"keys takes window or responder";
        gKeysToResponder = [first isEqualToString:@"responder"];
        return nil;
    }
    // What the window shows is read only while Convolver refreshes it.
    if (([command isEqualToString:@"tree"] || [command isEqualToString:@"value"] ||
         [command isEqualToString:@"picture"]) &&
        !in_sight())
        return kNotInSight;
    if ([command isEqualToString:@"tree"]) {
        NSMutableArray<NSString*>* lines = [NSMutableArray array];
        if (gWindow.attachedSheet)
            [lines addObject:[NSString stringWithFormat:@"(a sheet is open over the window: %@)",
                                                        NSStringFromClass(gWindow.attachedSheet.class)]];
        describe(gWindow, 0, lines);
        for (NSString* line in lines)
            say(line);
        return nil;
    }
    if ([command isEqualToString:@"parameters"]) {
        for (AUParameter* parameter in gUnit.parameterTree.allParameters)
            say([NSString stringWithFormat:@"%@=%g", one_line(parameter.displayName), parameter.value]);
        return nil;
    }
    if ([command isEqualToString:@"type"]) {
        if (!first)
            return @"type takes the text";
        for (NSUInteger i = 0; i < first.length; ++i) {
            const unichar character = [first characterAtIndex:i];
            const int code = code_of(character);
            if (code < 0)
                return [NSString stringWithFormat:@"no key is known here for the character %C", character];
            if (!press_key([NSString stringWithCharacters:&character length:1], (unsigned short)code))
                return @"the application took no key from its queue";
        }
        return nil;
    }
    if ([command isEqualToString:@"key"]) {
        NSDictionary<NSString*, NSArray*>* keys =
            @{@"return" : @[ @"\r", @36 ], @"escape" : @[ @"\033", @53 ], @"tab" : @[ @"\t", @48 ], @"space" : @[ @" ", @49 ]};
        NSArray* key = first ? keys[first] : nil;
        if (!key)
            return @"key takes return, escape, tab or space";
        return press_key(key[0], [key[1] unsignedShortValue]) ? nil : @"the application took no key from its queue";
    }
    if ([command isEqualToString:@"drop"])
        return first ? drop_file(first) : @"drop takes a file's path";
    if ([command isEqualToString:@"rate"])
        return first ? set_rate(first.doubleValue) : @"rate takes a sample rate";
    if ([command isEqualToString:@"play"])
        return play(first.length ? first : nil);
    if ([command isEqualToString:@"stop"]) {
        stop_playing();
        return nil;
    }
    if ([command isEqualToString:@"levels"]) {
        say_levels();
        return nil;
    }
    if ([command isEqualToString:@"render"])
        return arguments.count >= 2 ? render_to(first, arguments[1].doubleValue)
                                    : @"render takes a file's path and a number of seconds";
    if ([command isEqualToString:@"appearance"]) {
        NSDictionary<NSString*, NSAppearanceName>* names =
            @{@"dark" : NSAppearanceNameDarkAqua, @"light" : NSAppearanceNameAqua};
        if (!first || (!names[first] && ![first isEqualToString:@"system"]))
            return @"appearance takes dark, light or system";
        NSApp.appearance = names[first] ? [NSAppearance appearanceNamed:names[first]] : nil;
        [gWindow.contentView setNeedsDisplay:YES];
        say([NSString stringWithFormat:@"the window's appearance is %@", gWindow.effectiveAppearance.name]);
        return nil;
    }
    if ([command isEqualToString:@"disclose"])
        return first ? disclose(first) : @"disclose takes the text beside the triangle";
    if ([command isEqualToString:@"picture"])
        return first ? take_picture(first) : @"picture takes a file's path";
    if ([command isEqualToString:@"resize"]) {
        if (arguments.count < 2 || arguments[0].doubleValue < 100 || arguments[1].doubleValue < 100)
            return @"resize takes a width and a height in points";
        [gWindow setContentSize:NSMakeSize(arguments[0].doubleValue, arguments[1].doubleValue)];
        const NSSize now = gWindow.contentLayoutRect.size;
        say([NSString stringWithFormat:@"content now %.0f by %.0f", now.width, now.height]);
        return nil;
    }
    // The rest name a control.
    if (!first)
        return [NSString stringWithFormat:@"%@ takes a control's label", command];
    NSView* view = labelled(first);
    if (!view)
        return [NSString stringWithFormat:@"the window shows no control labelled %@", first];
    if ([command isEqualToString:@"value"]) {
        say(one_line(value_of(view)));
        return nil;
    }
    if ([command isEqualToString:@"choose"])
        return choose(view, [arguments subarrayWithRange:NSMakeRange(1, arguments.count - 1)]);
    if ([command isEqualToString:@"press"]) {
        if (![view isKindOfClass:NSButton.class] || !((NSButton*)view).enabled)
            return @"that is not a button that can be pressed now";
        [(NSButton*)view performClick:nil];
        return nil;
    }
    if ([command isEqualToString:@"focus"]) {
        if (![gWindow makeFirstResponder:view])
            return @"the control did not take the keys";
        say([NSString stringWithFormat:@"the keys are in %@ (%@), which holds \"%@\"; key window: %@; this "
                                       @"program in front: %@",
                                       NSStringFromClass(view.class),
                                       NSStringFromClass([gWindow.firstResponder class]), one_line(value_of(view)),
                                       gWindow.keyWindow ? @"yes" : @"no", NSApp.active ? @"yes" : @"no"]);
        return nil;
    }
    return [NSString stringWithFormat:@"there is no command named %@", command];
}

static void handle_line(NSString* line) {
    NSArray<NSString*>* fields = [line componentsSeparatedByString:@"\t"];
    if (fields.count < 2)
        return;
    NSString* number = fields[0];
    NSString* command = fields[1];
    NSString* problem = nil;
    @try {
        problem = run_command(command, [fields subarrayWithRange:NSMakeRange(2, fields.count - 2)]);
    } @catch (NSException* exception) {
        problem = [NSString stringWithFormat:@"%@: %@", exception.name, exception.reason];
    }
    if (problem)
        say([NSString stringWithFormat:@"== %@ failed: %@", number, one_line(problem)]);
    else
        say([NSString stringWithFormat:@"== %@ ok", number]);
    if ([command isEqualToString:@"quit"])
        leave(0);
}

// -- the unit and its window --------------------------------------------

static void show(AUAudioUnit* unit, NSViewController* controller) {
    gUnit = unit;
    NSWindow* window = [NSWindow windowWithContentViewController:controller];
    window.styleMask |= NSWindowStyleMaskResizable;
    window.title = @"Convolver trial host";
    window.releasedWhenClosed = NO;
    // Above other programs' windows and on every desktop, so that it stays
    // in sight and Convolver keeps refreshing it; shown without taking the
    // keys from whichever program has them.
    window.level = NSFloatingWindowLevel;
    window.collectionBehavior =
        NSWindowCollectionBehaviorCanJoinAllSpaces | NSWindowCollectionBehaviorFullScreenAuxiliary;
    window.hidesOnDeactivate = NO;
    [window orderFrontRegardless];
    NSError* error = nil;
    gSoundLock = [[NSLock alloc] init];
    unit.maximumFramesToRender = kBlock;
    // The unit takes its input from this host, a block at a time.
    AURenderCallbackStruct callback = {supply_input, NULL};
    const OSStatus connected = AudioUnitSetProperty(gNode.audioUnit, kAudioUnitProperty_SetRenderCallback,
                                                    kAudioUnitScope_Input, 0, &callback, sizeof callback);
    if (connected != noErr)
        say([NSString stringWithFormat:@"the unit took no input callback: status %d", (int)connected]);
    if ([unit allocateRenderResourcesAndReturnError:&error]) {
        gStarted = YES;
        AVAudioFormat* format = [unit.outputBusses objectAtIndexedSubscript:0].format;
        say([NSString stringWithFormat:@"started: %.0f Hz, %u output channels", format.sampleRate, format.channelCount]);
    } else {
        say([NSString stringWithFormat:@"not started: allocateRenderResources failed: %@", error.localizedDescription]);
    }
    // A view in another process sizes itself after the window shows.
    dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(1.5 * NSEC_PER_SEC)), dispatch_get_main_queue(), ^{
        gWindow = window;
        const NSSize content = window.contentLayoutRect.size;
        say([NSString stringWithFormat:@"window: content %.0f x %.0f", content.width, content.height]);
        say([NSString stringWithFormat:@"in sight: %@", in_sight() ? @"yes" : @"no"]);
        say([NSString stringWithFormat:@"this program in front: %@", NSApp.active ? @"yes" : @"no"]);
        say([NSString stringWithFormat:@"READY pid=%d", getpid()]);
    });
}

int main(int argc, const char** argv) {
    @autoreleasepool {
        setvbuf(stdout, NULL, _IOLBF, 0);
        NSMutableArray<NSString*>* arguments = [NSMutableArray array];
        for (int i = 1; i < argc; ++i)
            [arguments addObject:@(argv[i])];
        NSArray<NSString*>* codes = arguments.count > 0 ? [arguments[0] componentsSeparatedByString:@","] : @[];
        if (codes.count != 3)
            fail(@"usage: trial_host TYPE,SUBTYPE,MANUFACTURER [--out-of-process] [--seconds N]");
        const BOOL outOfProcess = [arguments containsObject:@"--out-of-process"];
        double seconds = 600;
        const NSUInteger at = [arguments indexOfObject:@"--seconds"];
        if (at != NSNotFound) {
            seconds = at + 1 < arguments.count ? arguments[at + 1].doubleValue : 0;
            if (seconds <= 0)
                fail(@"--seconds takes a number of seconds");
        }

        [NSApplication sharedApplication];
        // An accessory, with no Dock icon. As a regular application it was the
        // front program, with the keys, while it ran on macOS 27.3.1 (and not
        // on a macOS 26 runner); that macOS put it there as it started is
        // suspected, and that an accessory stays behind there is not yet shown.
        [NSApp setActivationPolicy:NSApplicationActivationPolicyAccessory];
        AudioComponentDescription description = {0};
        description.componentType = four_character_code(codes[0]);
        description.componentSubType = four_character_code(codes[1]);
        description.componentManufacturer = four_character_code(codes[2]);
        say([NSString stringWithFormat:@"making the unit %@ %@", arguments[0],
                                       outOfProcess ? @"out of process" : @"in process"]);
        [AVAudioUnit instantiateWithComponentDescription:description
                                                 options:outOfProcess ? kAudioComponentInstantiation_LoadOutOfProcess
                                                                      : kAudioComponentInstantiation_LoadInProcess
                                       completionHandler:^(AVAudioUnit* node, NSError* error) {
                                         AUAudioUnit* unit = node.AUAudioUnit;
                                         if (!unit)
                                             fail([NSString stringWithFormat:@"cannot instantiate the unit: %@", error]);
                                         gNode = node;
                                         [unit requestViewControllerWithCompletionHandler:^(
                                                   NSViewController* controller) {
                                           dispatch_async(dispatch_get_main_queue(), ^{
                                             if (!controller)
                                                 fail(@"the unit gave no view controller");
                                             show(unit, controller);
                                           });
                                         }];
                                       }];
        // Its time, and the end of its commands below, end it from another
        // thread than the window's, so that it goes also when that one is stuck.
        dispatch_after(dispatch_time(DISPATCH_TIME_NOW, (int64_t)(seconds * NSEC_PER_SEC)),
                       dispatch_get_global_queue(QOS_CLASS_UTILITY, 0), ^{
                         say([NSString stringWithFormat:@"trial_host: its %.0f seconds are up", seconds]);
                         leave(0);
                       });

        // Commands, a line each; the end of the input ends the program.
        NSMutableData* pending = [NSMutableData data];
        NSFileHandle.fileHandleWithStandardInput.readabilityHandler = ^(NSFileHandle* input) {
          NSData* data = input.availableData;
          if (data.length == 0) {
              say(@"trial_host: its commands ended");
              leave(0);
          }
          [pending appendData:data];
          for (;;) {
              const NSRange end = [pending rangeOfData:[NSData dataWithBytes:"\n" length:1]
                                               options:0
                                                 range:NSMakeRange(0, pending.length)];
              if (end.location == NSNotFound)
                  break;
              NSString* line = [[NSString alloc] initWithData:[pending subdataWithRange:NSMakeRange(0, end.location)]
                                                     encoding:NSUTF8StringEncoding];
              [pending replaceBytesInRange:NSMakeRange(0, end.location + 1) withBytes:NULL length:0];
              if (line.length)
                  dispatch_async(dispatch_get_main_queue(), ^{
                    handle_line(line);
                  });
          }
        };
        [NSApp run];
    }
    return 0;
}
