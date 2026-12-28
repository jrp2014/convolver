// SPDX-License-Identifier: GPL-2.0-or-later
// VST3-11: Convolver's window in VST3 hosts on macOS. The view is the Audio
// Unit's (plugins/editor/mac/), so both formats show the same window. It is
// reached the way the VST3 SDK documents for an editor without VSTGUI: the
// controller's createView(ViewType::kEditor) returns an IPlugView, here the
// SDK's EditorView (CPluginView) for kPlatformTypeNSView. The host asks its
// size (getSize), then attaches it to an NSView of its own (attached).
// PLUG-110 (the stable frame): the view opens at the size the user last gave
// a window, or 560 by 640, and never asks the host for another
// (no IPlugFrame::resizeView): what it shows never changes its size. EDGE-2:
// the user can resize it where the host lets them (canResize,
// checkSizeConstraint, onSize). The view talks only to the
// edit controller, on the host's main thread: settings as parameter edits
// (beginEdit, performEdit, endEdit, with setParamNormalized for the
// controller's own copy; Bypass too), the report read from the processor,
// and a chosen file the processor loads (Controller::load_file).
#include "editor.hpp"
#import "diagnostic_view.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "processor.hpp"
#include "public.sdk/source/vst/vsteditcontroller.h"
#import <AppKit/AppKit.h>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>

namespace convolver::vst3 {
namespace {
using namespace Steinberg;
using namespace Steinberg::Vst;

// What the window's blocks reach the controller through. The editor clears
// it when it goes, so nothing the view still does then (a timer that has
// not stopped yet, a file dialog closing) reaches a controller the host may
// have released.
struct Link {
    Controller* controller = nullptr;
};
using SharedLink = std::shared_ptr<Link>;

NSString* ns(const std::string& text) {
    return [[NSString alloc] initWithBytes:text.data()
                                    length:text.size()
                                  encoding:NSUTF8StringEncoding];
}

// One of the settings as the window's slider (setting_rows.h): its range and
// default from the controller's parameter, the value read from the
// controller and changed as the SDK asks of an editor, with a drag as one
// edit (begin and end).
CONVOLVER_SETTING* setting(const SharedLink& link, ParamID tag, ConvolverSettingKind kind) {
    Controller* controller = link->controller;
    Parameter* parameter = controller ? controller->getParameterObject(tag) : nullptr;
    if (!parameter)
        return nil;
    SharedLink held = link;
    ConvolverSettingGetter get = ^double(void) {
      Controller* c = held->controller;
      Parameter* p = c ? c->getParameterObject(tag) : nullptr;
      return p ? p->toPlain(c->getParamNormalized(tag)) : NAN;
    };
    ConvolverSettingSetter set = ^(double plain) {
      Controller* c = held->controller;
      Parameter* p = c ? c->getParameterObject(tag) : nullptr;
      if (!p)
          return;
      c->edit_from_window(tag, p->toNormalized(plain));
    };
    ConvolverSettingGesture begin = ^(void) {
      if (Controller* c = held->controller)
          c->beginEdit(tag);
    };
    ConvolverSettingGesture end = ^(void) {
      if (Controller* c = held->controller)
          c->endEdit(tag);
    };
    CONVOLVER_SETTING* entry = [CONVOLVER_SETTING new];
    entry.kind = kind;
    entry.minimum = parameter->toPlain(0);
    entry.maximum = parameter->toPlain(1);
    entry.initialValue = parameter->toPlain(parameter->getInfo().defaultNormalizedValue);
    entry.readValue = get;
    entry.writeValue = set;
    entry.beginEdit = begin;
    entry.endEdit = end;
    return entry;
}

// A setting chosen from a list (Gain mode, Latency) as the window's menu: the item
// names the controller gives, the value an item's index.
CONVOLVER_SETTING* choice(const SharedLink& link, ParamID tag, ConvolverSettingKind kind) {
    CONVOLVER_SETTING* entry = setting(link, tag, kind);
    Parameter* parameter = link->controller ? link->controller->getParameterObject(tag) : nullptr;
    if (!entry || !parameter)
        return nil;
    NSMutableArray<NSString*>* titles = [NSMutableArray array];
    const int32 count = parameter->getInfo().stepCount + 1;
    for (int32 i = 0; i < count; ++i) {
        String128 text{};
        parameter->toString(parameter->toNormalized(i), text);
        NSUInteger length = 0;
        while (length < 127 && text[length])
            ++length;
        [titles addObject:[NSString stringWithCharacters:reinterpret_cast<const unichar*>(text)
                                                  length:length]];
    }
    entry.choices = titles;
    return entry;
}

class Editor final : public EditorView {
  public:
    explicit Editor(Controller& controller);
    ~Editor() override;
    Editor(const Editor&) = delete;
    Editor& operator=(const Editor&) = delete;
    tresult PLUGIN_API isPlatformTypeSupported(FIDString type) override {
        return type && std::strcmp(type, kPlatformTypeNSView) == 0 ? kResultTrue : kResultFalse;
    }
    tresult PLUGIN_API attached(void* parent, FIDString type) override;
    tresult PLUGIN_API removed() override;
    tresult PLUGIN_API onSize(ViewRect* size) override;
    // EDGE-2: the user can resize the window where the host lets them.
    tresult PLUGIN_API canResize() override {
        return kResultTrue;
    }
    tresult PLUGIN_API checkSizeConstraint(ViewRect* size) override;
    // VST3-47: a key the host offers before using it as its own shortcut,
    // as REAPER does (Space starts playback): kept when the focused control
    // uses it. The key is the event being dispatched, not the arguments,
    // which REAPER fills in its own way.
    tresult PLUGIN_API onKeyDown(char16, int16, int16) override {
        return view_ && [view_ takeHostKey:NSApp.currentEvent] ? kResultTrue : kResultFalse;
    }
    tresult PLUGIN_API onKeyUp(char16, int16, int16) override {
        return view_ && [view_ tookHostKeyUp:NSApp.currentEvent] ? kResultTrue : kResultFalse;
    }

  private:
    // Keeps the view's top at the top of the host's view, whichever way up
    // that is, so the top line stays in sight in a window kept too short.
    void place();
    SharedLink link_;
    CONVOLVER_DIAGNOSTIC_VIEW* view_ = nil;
    ViewRect checked_; // The size checkSizeConstraint() last gave.
};

Editor::Editor(Controller& controller) : EditorView(&controller), link_(std::make_shared<Link>()) {
    link_->controller = &controller;
    SharedLink held = link_;
    ConvolverReportSource report = ^std::optional<convolver::HostReport>(void) {
        Controller* c = held->controller;
        return c ? c->report() : std::nullopt;
    };
    ConvolverDiagnosticsSource diagnostics = ^NSString*(void) {
      Controller* c = held->controller;
      const std::string text = c ? c->diagnostics() : std::string();
      return text.empty() ? nil : ns(text);
    };
    NSMutableArray<CONVOLVER_SETTING*>* settings = [NSMutableArray array];
    if (CONVOLVER_SETTING* gain = setting(link_, gain_id, ConvolverSettingKind::gain))
        [settings addObject:gain];
    if (CONVOLVER_SETTING* mode = choice(link_, gain_mode_id, ConvolverSettingKind::gainMode)) {
        // PLUG-119: the processor takes both together.
        mode.takeManualGain = ^(double gain) {
          if (Controller* c = held->controller)
              c->manual_from_window(gain);
        };
        [settings addObject:mode];
    }
    if (CONVOLVER_SETTING* mix = setting(link_, mix_id, ConvolverSettingKind::mix))
        [settings addObject:mix];
    if (CONVOLVER_SETTING* latency = choice(link_, latency_id, ConvolverSettingKind::latency))
        [settings addObject:latency];
    // EDGE-14, EDGE-26, EDGE-13: Reverb's, and the box beside Latency.
    if (CONVOLVER_SETTING* match =
            setting(link_, match_loudness_id, ConvolverSettingKind::matchLoudness)) {
        match.takeMatchedGain = ^(double gain, BOOL on) {
          if (Controller* c = held->controller)
              c->manual_from_window(gain, on == YES);
        };
        [settings addObject:match];
    }
    if (CONVOLVER_SETTING* width = setting(link_, width_id, ConvolverSettingKind::width))
        [settings addObject:width];
    if (CONVOLVER_SETTING* reports =
            setting(link_, report_filter_delay_id, ConvolverSettingKind::reportFilterDelay))
        [settings addObject:reports];
    // Bypass: the plug-in's bypass parameter, edited as the settings are, so
    // the host's own bypass button, automation and undo follow it.
    CONVOLVER_SETTING* bypass = setting(link_, bypass_id, ConvolverSettingKind::bypass);
    // A chosen or dropped file goes to the processor by path, through the
    // controller: the processor reads it, as for a state the host restores.
    ConvolverFileLoader loader = ^BOOL(NSString* path, BOOL reloaded) {
      Controller* c = held->controller;
      const char* utf8 = path.UTF8String;
      return c && utf8 && c->load_file(utf8, reloaded) ? YES : NO;
    };
    view_ = [[CONVOLVER_DIAGNOSTIC_VIEW alloc] initWithFrame:NSZeroRect
                                                      report:report
                                                 diagnostics:diagnostics
                                                    settings:settings
                                                      bypass:bypass
                                                      loader:loader];
    // PLUG-10: the Output section reads the processor's meters through the
    // controller, as the report does.
    view_.meterSource = ^std::optional<convolver::HostMeters>(void) {
        Controller* c = held->controller;
        return c ? c->meters() : std::nullopt;
    };
    view_.meterReset = ^BOOL {
      if (Controller* c = held->controller)
          c->reset_meters();
      return YES; // The processor waits for its lock.
    };
    // EDGE-20: what the user does to the outputs goes to the processor
    // through the controller, which tells the host that the project changed.
    view_.outputEdit = ^convolver::Advice(const convolver::OutputEdit& edit) {
        Controller* c = held->controller;
        return c ? c->edit_outputs(edit) : convolver::Advice{};
    };
    view_.alignedCopy = ^convolver::Advice(NSString* path) {
        Controller* c = held->controller;
        const char* utf8 = path.UTF8String;
        return c && utf8 ? c->save_aligned_copy(utf8) : convolver::Advice{};
    };
    // EDGE-4: a file to compare with the filter, and what the user does to the
    // two, as above.
    view_.compareLoader = ^BOOL(NSString* path) {
      Controller* c = held->controller;
      const char* utf8 = path.UTF8String;
      return c && utf8 && c->load_file(utf8, false, true) ? YES : NO;
    };
    view_.comparisonEdit = ^convolver::Advice(const convolver::ComparisonEdit& edit) {
        Controller* c = held->controller;
        return c ? c->edit_comparison(edit) : convolver::Advice{};
    };
    // EDGE-2 step 7: Response asks the processor's analysis of its filter
    // through the controller, in-process, and stops it when not shown.
    view_.responseSource = ^convolver::ResponseAnalysis::Answer(void) {
        Controller* c = held->controller;
        return c ? c->response() : convolver::ResponseAnalysis::Answer{};
    };
    view_.responseStop = ^{
      if (Controller* c = held->controller)
          c->stop_response();
    };
    [view_ refresh];
    // The view's opening size: the size the host asks for before attaching
    // it, and the one it keeps until the user or the host changes it.
    const NSSize size = view_.frame.size;
    rect = ViewRect(0, 0, static_cast<int32>(std::lround(size.width)),
                    static_cast<int32>(std::lround(size.height)));
}

Editor::~Editor() {
    [view_ removeFromSuperview];
    view_ = nil;
    link_->controller = nullptr;
}

tresult PLUGIN_API Editor::attached(void* parent, FIDString type) {
    if (!parent || !view_ || isPlatformTypeSupported(type) != kResultTrue)
        return kResultFalse;
    const tresult result = EditorView::attached(parent, type);
    NSView* host = (__bridge NSView*)parent;
    [host addSubview:view_];
    place();
    return result;
}

tresult PLUGIN_API Editor::removed() {
    [view_ removeFromSuperview];
    // EDGE-2: nobody will see the analysis. Here, not in the shared view,
    // which an Audio Unit host may take away after disposing of the unit.
    if (view_.responseStop)
        view_.responseStop();
    return EditorView::removed();
}

// The host's size for the view, which the view takes and lays itself out
// for (PLUG-110). EDGE-2: one the host passed to checkSizeConstraint() first
// is the user's, which the view remembers.
tresult PLUGIN_API Editor::onSize(ViewRect* size) {
    const tresult result = EditorView::onSize(size);
    if (size && view_ && size->getWidth() > 0 && size->getHeight() > 0) {
        const NSSize own = view_.frame.size;
        const bool changed = size->getWidth() != std::lround(own.width) ||
                             size->getHeight() != std::lround(own.height);
        // A host that checks the size it already gave (some do as they
        // open the window) has not had it from the user.
        const bool user = changed && size->getWidth() == checked_.getWidth() &&
                          size->getHeight() == checked_.getHeight();
        if (changed)
            [view_ takeSize:NSMakeSize(size->getWidth(), size->getHeight()) user:user];
    }
    if (view_.superview)
        place();
    return result;
}

// EDGE-2: while the user drags the window's edge, the host asks what size
// it may take: a width from 560 points, and at least the least height,
// which never depends on what the window shows (PLUG-110).
tresult PLUGIN_API Editor::checkSizeConstraint(ViewRect* size) {
    if (!size)
        return kInvalidArgument;
    if (view_) {
        const NSSize within = [view_ sizeWithin:NSMakeSize(size->getWidth(), size->getHeight())];
        size->right = size->left + static_cast<int32>(std::lround(within.width));
        size->bottom = size->top + static_cast<int32>(std::ceil(within.height));
    }
    checked_ = *size;
    return kResultTrue;
}

void Editor::place() {
    NSView* host = view_.superview;
    const CGFloat y = host.isFlipped ? 0 : NSHeight(host.bounds) - NSHeight(view_.frame);
    [view_ setFrameOrigin:NSMakePoint(0, y)];
}

} // namespace

IPlugView* create_editor(Controller& controller) {
    @autoreleasepool {
        return new Editor(controller);
    }
}
bool has_editor() noexcept {
    return true;
}
} // namespace convolver::vst3
