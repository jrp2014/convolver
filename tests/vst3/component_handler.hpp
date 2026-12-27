// SPDX-License-Identifier: GPL-2.0-or-later
// VST3 adapter and window tests share the host's edit, dirty and restart records.
#pragma once
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include <algorithm>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace convolver::vst3::test {
using namespace Steinberg;
using namespace Steinberg::Vst;

class Handler final : public IComponentHandler, public IComponentHandler2 {
  public:
    tresult PLUGIN_API beginEdit(ParamID id) override {
        edits.push_back({'b', id, 0});
        return kResultOk;
    }
    tresult PLUGIN_API performEdit(ParamID id, ParamValue value) override {
        edits.push_back({'p', id, value});
        if (on_edit)
            on_edit();
        return edit_result;
    }
    tresult PLUGIN_API endEdit(ParamID id) override {
        edits.push_back({'e', id, 0});
        if (on_end)
            on_end();
        return kResultOk;
    }
    tresult PLUGIN_API restartComponent(int32 flags) override {
        restarts.push_back(flags);
        if (on_restart)
            on_restart(flags);
        return kResultOk;
    }
    tresult PLUGIN_API setDirty(TBool state) override {
        dirty += state ? 1 : 0;
        if (on_dirty) // Once.
            std::exchange(on_dirty, nullptr)();
        return dirty_result;
    }
    tresult PLUGIN_API requestOpenEditor(FIDString) override {
        return kNotImplemented;
    }
    tresult PLUGIN_API startGroupEdit() override {
        return kNotImplemented;
    }
    tresult PLUGIN_API finishGroupEdit() override {
        return kNotImplemented;
    }
    tresult PLUGIN_API queryInterface(const TUID _iid, void** obj) override {
        QUERY_INTERFACE(_iid, obj, FUnknown::iid, IComponentHandler)
        QUERY_INTERFACE(_iid, obj, IComponentHandler::iid, IComponentHandler)
        if (offers_dirty) {
            QUERY_INTERFACE(_iid, obj, IComponentHandler2::iid, IComponentHandler2)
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
    // False: a host without IComponentHandler2 (Audacity 4.0.2, VST3-17).
    // Set before setComponentHandler, which asks for it once.
    bool offers_dirty = true;
    tresult edit_result = kResultOk;
    std::function<void()> on_edit, on_dirty;
    std::function<void()> on_end;     // What a host does when told an edit has ended.
    tresult dirty_result = kResultOk; // What setDirty answers.
    struct Edit {
        char kind;
        ParamID id;
        ParamValue value;
    };
    // The edits of one parameter as the kinds in order ("bpe").
    std::string kinds(ParamID id) const {
        std::string out;
        for (const auto& e : edits)
            if (e.id == id)
                out += e.kind;
        return out;
    }
    std::vector<Edit> edits;
    // How many restart requests asked the host to read the latency again;
    // the Status text asks for kParamValuesChanged on every change.
    std::size_t latency_restarts() const {
        return static_cast<std::size_t>(std::count_if(
            restarts.begin(), restarts.end(), [](int32 f) { return (f & kLatencyChanged) != 0; }));
    }
    std::vector<int32> restarts;
    std::function<void(int32)> on_restart; // What a host does when asked to restart.
    int dirty = 0;
};
} // namespace convolver::vst3::test
