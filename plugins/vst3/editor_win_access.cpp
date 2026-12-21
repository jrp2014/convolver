// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-105: screen readers for Convolver's Windows window
// (editor_win_access.hpp).
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00 // Windows 10, as editor_win.cpp.
#endif
#ifndef WINVER
#define WINVER _WIN32_WINNT
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "editor_win_access.hpp"

#include <initguid.h>
#include <oleacc.h>
#include <uiautomation.h> // LiveSetting_Property_GUID: PLUG-102's announcements.

#include <algorithm>
#include <array>

#ifdef _MSC_VER
#pragma comment(lib, "oleacc.lib")
#pragma comment(lib, "ole32.lib")
#endif

namespace convolver::vst3::win {
namespace {
// IAccPropServices takes the object and child IDs as DWORD, while winuser.h
// defines OBJID_CLIENT as a (negative) LONG: the same 32 bits, as the DWORD
// the interface expects.
constexpr DWORD client_object = static_cast<DWORD>(OBJID_CLIENT);
constexpr DWORD self_child = CHILDID_SELF;
} // namespace

void ScreenReaders::start() {
    com_.emplace();
}

void ScreenReaders::stop() {
    if (service_) {
        const std::array<MSAAPROPID, 5> props{PROPID_ACC_NAME, PROPID_ACC_VALUE,
                                              PROPID_ACC_DESCRIPTION, PROPID_ACC_ROLE,
                                              LiveSetting_Property_GUID};
        for (HWND control : named_)
            service_->ClearHwndProps(control, client_object, self_child, props.data(),
                                     static_cast<int>(props.size()));
        service_->Release();
        service_ = nullptr;
    }
    named_.clear();
    com_.reset();
}

// An attachment reuses one COM service. If creation failed, the next
// annotation can try again on the same window thread.
IAccPropServices* ScreenReaders::service() {
    if (!service_ && com_)
        CoCreateInstance(CLSID_AccPropServices, nullptr, CLSCTX_INPROC_SERVER, IID_IAccPropServices,
                         reinterpret_cast<void**>(&service_));
    return service_;
}

// Some of these change while the window is open (the filter facts, the
// bypass help), so a control is recorded once, to be cleared with the rest.
void ScreenReaders::remember(HWND control) {
    if (std::ranges::find(named_, control) == named_.end())
        named_.push_back(control);
}

void ScreenReaders::name(HWND control, const std::wstring& words) {
    if (!control)
        return;
    if (auto* s = service(); s && SUCCEEDED(s->SetHwndPropStr(control, client_object, self_child,
                                                              PROPID_ACC_NAME, words.c_str())))
        remember(control);
}

void ScreenReaders::describe(HWND control, const std::wstring& words) {
    if (!control)
        return;
    if (auto* s = service();
        s && SUCCEEDED(s->SetHwndPropStr(control, client_object, self_child, PROPID_ACC_DESCRIPTION,
                                         words.c_str())))
        remember(control);
}

// The trackbar's own notice of a move can come first, so a screen reader
// is told again once the value is in place.
bool ScreenReaders::value(HWND control, const std::wstring& text) {
    auto* s = control ? service() : nullptr;
    if (!s)
        return false;
    const MSAAPROPID property = PROPID_ACC_VALUE;
    const HRESULT set =
        text.empty()
            ? s->ClearHwndProps(control, client_object, self_child, &property, 1)
            : s->SetHwndPropStr(control, client_object, self_child, property, text.c_str());
    if (FAILED(set))
        return false;
    NotifyWinEvent(EVENT_OBJECT_VALUECHANGE, control, OBJID_CLIENT, CHILDID_SELF);
    return true;
}

void ScreenReaders::announce(HWND control) {
    if (!control)
        return;
    if (auto* s = service()) {
        VARIANT assertive;
        VariantInit(&assertive);
        assertive.vt = VT_I4;
        assertive.lVal = 2; // LiveSetting's Assertive.
        if (SUCCEEDED(s->SetHwndProp(control, client_object, self_child, LiveSetting_Property_GUID,
                                     assertive)))
            remember(control);
    }
    NotifyWinEvent(EVENT_OBJECT_LIVEREGIONCHANGED, control, OBJID_CLIENT, CHILDID_SELF);
}
void ScreenReaders::role(HWND control, long role) {
    if (!control)
        return;
    if (auto* s = service()) {
        VARIANT value;
        VariantInit(&value);
        value.vt = VT_I4;
        value.lVal = role;
        if (SUCCEEDED(s->SetHwndProp(control, client_object, self_child, PROPID_ACC_ROLE, value)))
            remember(control);
    }
}
} // namespace convolver::vst3::win
