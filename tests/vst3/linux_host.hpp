// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-112: what the tests of the Linux view play the host with
// (editor_linux_tests.cpp, and x11_host.cpp, which gives the view a real
// X11 window): a frame with the run loop VST3 hosts give plug-ins on
// Linux, a plug-in set up for a stereo track, and its state saved and
// restored as a host does with a project.
#pragma once
#include "pluginterfaces/gui/iplugview.h"
#include "public.sdk/source/common/memorystream.h"
#include "view_host.hpp"
#include <algorithm>
#include <chrono>
#include <functional>
#include <poll.h>
#include <string>
#include <utility>
#include <vector>

namespace convolver::vst3::test {
using Clock = std::chrono::steady_clock;

// The host's frame for a plug-in window, with the run loop.
class Host final : public IPlugFrame, public Linux::IRunLoop {
  public:
    tresult PLUGIN_API resizeView(IPlugView* view, ViewRect* size) override {
        if (!view || !size)
            return kInvalidArgument;
        asked.push_back(*size);
        if (refuses)
            return kResultFalse;
        return tells ? view->onSize(size) : kResultTrue;
    }
    tresult PLUGIN_API registerEventHandler(Linux::IEventHandler* handler,
                                            Linux::FileDescriptor fd) override {
        if (!handler)
            return kInvalidArgument;
        if (refuses_socket || events.size() >= most_events)
            return kResultFalse;
        if (before_socket)
            before_socket();
        events.push_back({handler, fd});
        return kResultOk;
    }
    tresult PLUGIN_API unregisterEventHandler(Linux::IEventHandler* handler) override {
        const auto removed =
            std::erase_if(events, [&](const auto& e) { return e.first == handler; });
        return removed ? kResultOk : kResultFalse;
    }
    tresult PLUGIN_API registerTimer(Linux::ITimerHandler* handler,
                                     Linux::TimerInterval milliseconds) override {
        if (!handler)
            return kInvalidArgument;
        if (refuses_timer)
            return kResultFalse;
        timers.push_back({handler, std::chrono::milliseconds(milliseconds), Clock::now()});
        return kResultOk;
    }
    tresult PLUGIN_API unregisterTimer(Linux::ITimerHandler* handler) override {
        const auto removed =
            std::erase_if(timers, [&](const auto& t) { return t.handler == handler; });
        return removed ? kResultOk : kResultFalse;
    }
    tresult PLUGIN_API queryInterface(const TUID _iid, void** obj) override {
        QUERY_INTERFACE(_iid, obj, FUnknown::iid, IPlugFrame)
        QUERY_INTERFACE(_iid, obj, IPlugFrame::iid, IPlugFrame)
        if (offers_loop) {
            QUERY_INTERFACE(_iid, obj, Linux::IRunLoop::iid, Linux::IRunLoop)
        }
        *obj = nullptr;
        return kNoInterface;
    }
    uint32 PLUGIN_API addRef() override {
        return 1;
    }
    uint32 PLUGIN_API release() override {
        return 1;
    }
    // One turn of the loop: the handlers whose descriptors can be read,
    // then the timers that are due. A handler may leave the loop meanwhile.
    void turn() {
        const auto readable = events;
        for (const auto& [handler, fd] : readable) {
            pollfd waiting{fd, POLLIN, 0};
            const bool still =
                std::find(events.begin(), events.end(), std::pair{handler, fd}) != events.end();
            if (still && fd != unheard && ::poll(&waiting, 1, 0) > 0)
                handler->onFDIsSet(fd);
        }
        const auto now = Clock::now();
        for (std::size_t i = 0; i < timers.size(); ++i) {
            if (now - timers[i].last < timers[i].interval)
                continue;
            timers[i].last = now;
            timers[i].handler->onTimer();
        }
    }
    struct Timer {
        Linux::ITimerHandler* handler;
        std::chrono::milliseconds interval;
        Clock::time_point last;
    };
    std::vector<std::pair<Linux::IEventHandler*, Linux::FileDescriptor>> events;
    std::vector<Timer> timers;
    bool offers_loop = true;
    bool refuses_socket = false; // A run loop that takes no descriptor to watch.
    // A run loop that takes only so many descriptors.
    std::size_t most_events = static_cast<std::size_t>(-1);
    // A descriptor that the loop never says can be read: what a library
    // does that has already read, while it waited for something else, what
    // was to be read there.
    Linux::FileDescriptor unheard = -1;
    // Called before a descriptor is taken: a host that is slow just then.
    std::function<void()> before_socket;
    bool refuses_timer = false;  // A run loop that takes no timer.
    std::vector<ViewRect> asked; // The sizes the view asked for.
    bool refuses = false;        // A host that keeps its window's size.
    bool tells = true;           // Whether the host calls onSize when it resizes.
};

// A plug-in as a host sets it up for a stereo track at 48 kHz.
struct PlugIn {
    PlugIn() {
        require(p.initialize(&context) == kResultOk && c.initialize(&context) == kResultOk &&
                    c.setComponentHandler(&handler) == kResultOk && p.connect(&c) == kResultOk &&
                    c.connect(&p) == kResultOk,
                "initialize");
        SpeakerArrangement stereo = SpeakerArr::kStereo;
        require(p.setBusArrangements(&stereo, 1, &stereo, 1) == kResultOk, "buses");
        p.activateBus(kAudio, kInput, 0, true);
        p.activateBus(kAudio, kOutput, 0, true);
        ProcessSetup setup{kRealtime, kSample32, 512, 48000};
        require(p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk,
                "activate");
    }
    ~PlugIn() {
        p.setActive(false);
        p.disconnect(&c);
        c.disconnect(&p);
        c.terminate();
        p.terminate();
    }
    PlugIn(const PlugIn&) = delete;
    PlugIn& operator=(const PlugIn&) = delete;
    IPlugView* view() {
        return c.createView(ViewType::kEditor);
    }
    HostApplication context;
    Handler handler; // Outlives the controller and the view, which hold it.
    Processor p;
    Controller c;
};

// The processor's saved state, as a host saves it with a project.
inline std::string saved(PlugIn& plug) {
    MemoryStream stream;
    require(plug.p.getState(&stream) == kResultOk, "getState");
    return {stream.getData(), static_cast<std::size_t>(stream.getSize())};
}

// What a host saves with a project: the processor's state and the
// controller's (the filter's name is the controller's).
struct Project {
    std::string processor, controller;
};
inline Project project_of(PlugIn& plug) {
    MemoryStream stream;
    require(plug.c.getState(&stream) == kResultOk, "the controller's getState");
    return {saved(plug), {stream.getData(), static_cast<std::size_t>(stream.getSize())}};
}

// The host restores a project, as hosts do: the processor's state, the
// same to the controller, then the controller's own.
inline void restore(PlugIn& plug, const Project& project) {
    Project copy = project;
    const auto stream = [](std::string& bytes) {
        return MemoryStream(bytes.data(), static_cast<TSize>(bytes.size()));
    };
    MemoryStream to_processor = stream(copy.processor);
    require(plug.p.setState(&to_processor) == kResultOk, "setState");
    MemoryStream to_controller = stream(copy.processor);
    require(plug.c.setComponentState(&to_controller) == kResultOk, "setComponentState");
    MemoryStream own = stream(copy.controller);
    require(plug.c.setState(&own) == kResultOk, "the controller's setState");
}
} // namespace convolver::vst3::test
