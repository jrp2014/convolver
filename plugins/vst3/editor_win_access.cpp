// SPDX-License-Identifier: GPL-2.0-or-later
// PLUG-105: screen readers for Convolver's Windows window
// (editor_win_access.hpp).
#include "editor_win_target.hpp"

#include "editor_win_access.hpp"

#include <initguid.h>
#include <oleacc.h>
#include <uiautomation.h> // LiveSetting_Property_GUID: PLUG-102's announcements.

#include <commctrl.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <utility>

#ifdef _MSC_VER
#pragma comment(lib, "oleacc.lib")
#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "oleaut32.lib")
#pragma comment(lib, "uiautomationcore.lib")
#endif

namespace convolver::vst3::win {
namespace {
// IAccPropServices takes the object and child IDs as DWORD, while winuser.h
// defines OBJID_CLIENT as a (negative) LONG: the same 32 bits, as the DWORD
// the interface expects.
constexpr DWORD client_object = static_cast<DWORD>(OBJID_CLIENT);
constexpr DWORD self_child = CHILDID_SELF;

// VST3-33, VST3-48: a control's own UI Automation element, where Windows'
// element for it cannot give a screen reader what it needs: a slider whose
// value is its setting's text (Narrator reads a Value before a RangeValue,
// a trackbar's position, which it gives as a percentage), a button that
// drops a menu (PLUG-111: a push button's own element says neither that it
// does nor whether the menu is open), or where announcements come from.
// Its window answers UI Automation with it
// (WM_GETOBJECT, element_proc); where it is, whether it is enabled and the
// rest come from the window (the host element). As OSARA does for REAPER's
// own parameter slider.
class Element final : public IRawElementProviderSimple,
                      public IValueProvider,
                      public IExpandCollapseProvider {
  public:
    // A focusable slider with a name and value; a focusable button with a
    // name, whose menu opens and closes; or an element screen readers do
    // not stop at, for announcements.
    enum class Kind { slider, menu_button, announcer };
    Element(HWND window, Kind kind) : window_(window), kind_(kind) {}
    Element(const Element&) = delete;
    Element& operator=(const Element&) = delete;

    ULONG STDMETHODCALLTYPE AddRef() override {
        return ++references_;
    }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG left = --references_;
        if (left == 0)
            delete this;
        return left;
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (!out)
            return E_INVALIDARG;
        *out = nullptr;
        if (id == __uuidof(IUnknown) || id == __uuidof(IRawElementProviderSimple))
            *out = static_cast<IRawElementProviderSimple*>(this);
        else if (kind_ == Kind::slider && id == __uuidof(IValueProvider))
            *out = static_cast<IValueProvider*>(this);
        else if (kind_ == Kind::menu_button && id == __uuidof(IExpandCollapseProvider))
            *out = static_cast<IExpandCollapseProvider*>(this);
        else
            return E_NOINTERFACE;
        AddRef();
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE get_ProviderOptions(ProviderOptions* options) override {
        if (!options)
            return E_INVALIDARG;
        *options = static_cast<ProviderOptions>(ProviderOptions_ServerSideProvider |
                                                ProviderOptions_UseComThreading);
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPatternProvider(PATTERNID pattern, IUnknown** out) override {
        if (!out)
            return E_INVALIDARG;
        *out = nullptr;
        if (kind_ == Kind::slider && pattern == UIA_ValuePatternId) {
            *out = static_cast<IValueProvider*>(this);
            AddRef();
        } else if (kind_ == Kind::menu_button && pattern == UIA_ExpandCollapsePatternId) {
            *out = static_cast<IExpandCollapseProvider*>(this);
            AddRef();
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPropertyValue(PROPERTYID property, VARIANT* out) override {
        if (!out)
            return E_INVALIDARG;
        VariantInit(out);
        switch (property) {
        case UIA_ControlTypePropertyId:
            out->vt = VT_I4;
            out->lVal = kind_ == Kind::slider        ? UIA_SliderControlTypeId
                        : kind_ == Kind::menu_button ? UIA_ButtonControlTypeId
                                                     : UIA_CustomControlTypeId;
            break;
        case UIA_LocalizedControlTypePropertyId: // Read in place of "button".
            if (kind_ == Kind::menu_button) {
                out->vt = VT_BSTR;
                out->bstrVal = SysAllocString(L"menu button");
            }
            break;
        case UIA_IsControlElementPropertyId:
        case UIA_IsContentElementPropertyId:
        case UIA_IsKeyboardFocusablePropertyId:
            out->vt = VT_BOOL;
            out->boolVal = kind_ == Kind::announcer ? VARIANT_FALSE : VARIANT_TRUE;
            break;
        case UIA_NamePropertyId:
            if (kind_ != Kind::announcer && !name_.empty()) {
                out->vt = VT_BSTR;
                out->bstrVal = SysAllocString(name_.c_str());
            }
            break;
        case UIA_ProviderDescriptionPropertyId:
            out->vt = VT_BSTR;
            out->bstrVal = SysAllocString(L"Convolver");
            break;
        default:
            break; // From the host element, or none.
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_HostRawElementProvider(IRawElementProviderSimple** out) override {
        if (!out)
            return E_INVALIDARG;
        *out = nullptr;
        return window_ ? UiaHostProviderFromHwnd(window_, out) : S_OK;
    }

    // The value is set from the window (its setting), not by a screen
    // reader, which moves the trackbar with its keys.
    HRESULT STDMETHODCALLTYPE SetValue(LPCWSTR) override {
        return static_cast<HRESULT>(UIA_E_INVALIDOPERATION);
    }
    HRESULT STDMETHODCALLTYPE get_Value(BSTR* out) override {
        if (!out)
            return E_INVALIDARG;
        *out = SysAllocString(value_.c_str());
        return *out ? S_OK : E_OUTOFMEMORY;
    }
    HRESULT STDMETHODCALLTYPE get_IsReadOnly(BOOL* out) override {
        if (!out)
            return E_INVALIDARG;
        *out = FALSE; // A slider the keyboard moves, as OSARA's.
        return S_OK;
    }

    // A menu button's menu, opened as a click opens it: posted, since the
    // menu runs a modal loop and the screen reader waits for this answer.
    // No Invoke beside it: a control whose Invoke would only expand it
    // offers ExpandCollapse alone (Microsoft's IInvokeProvider reference).
    HRESULT STDMETHODCALLTYPE Expand() override {
        if (!window_ || !IsWindowEnabled(window_))
            return static_cast<HRESULT>(UIA_E_ELEMENTNOTENABLED);
        if (!open_)
            PostMessageW(GetParent(window_), WM_COMMAND,
                         MAKEWPARAM(GetDlgCtrlID(window_), BN_CLICKED),
                         reinterpret_cast<LPARAM>(window_));
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Collapse() override {
        if (open_)
            EndMenu();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE get_ExpandCollapseState(ExpandCollapseState* out) override {
        if (!out)
            return E_INVALIDARG;
        *out = state();
        return S_OK;
    }
    // Screen readers listening are told its menu opened or closed.
    void open(bool now) {
        if (now == open_)
            return;
        VARIANT before, after;
        VariantInit(&before);
        VariantInit(&after);
        before.vt = after.vt = VT_I4;
        before.lVal = state();
        open_ = now;
        after.lVal = state();
        UiaRaiseAutomationPropertyChangedEvent(
            this, UIA_ExpandCollapseExpandCollapseStatePropertyId, before, after);
    }

    void name(const std::wstring& words) {
        name_ = words;
    }
    // Screen readers listening are told of a new value.
    void value(const std::wstring& text) {
        if (text == value_)
            return;
        VARIANT before, after;
        VariantInit(&before);
        VariantInit(&after);
        before.vt = after.vt = VT_BSTR;
        before.bstrVal = SysAllocString(value_.c_str());
        after.bstrVal = SysAllocString(text.c_str());
        value_ = text;
        UiaRaiseAutomationPropertyChangedEvent(this, UIA_ValueValuePropertyId, before, after);
        VariantClear(&before);
        VariantClear(&after);
    }
    // The window is going: UI Automation lets go of the element, which it
    // finds by the element's window, so that goes after (VST3-51). One it
    // still held could be released after the host unloads the plug-in.
    void disconnect() {
        UiaDisconnectProvider(this);
        window_ = nullptr;
    }
    bool connected() const noexcept {
        return window_ != nullptr;
    }

  private:
    ~Element() = default; // Release() deletes it.
    ExpandCollapseState state() const {
        return open_ ? ExpandCollapseState_Expanded : ExpandCollapseState_Collapsed;
    }

    HWND window_;
    const Kind kind_;
    bool open_ = false;
    std::wstring name_, value_;
    // VST3-50: atomic, should another thread ever hold the element. With
    // UseComThreading, UI Automation makes every call on the window's own
    // thread (a single-threaded apartment), as the members above need.
    std::atomic<ULONG> references_ = 1;
};

constexpr UINT_PTR element_subclass = 7;

// The element's window gives UI Automation the element, says when a control
// takes the focus (as its own element would) and lets go of the element as
// it goes.
LRESULT CALLBACK element_proc(HWND window, UINT message, WPARAM w, LPARAM l, UINT_PTR,
                              DWORD_PTR data) {
    auto* element = reinterpret_cast<Element*>(data);
    switch (message) {
    case WM_GETOBJECT:
        if (static_cast<long>(l) == static_cast<long>(UiaRootObjectId))
            return UiaReturnRawElementProvider(window, w, l, element);
        break;
    case WM_SETFOCUS: {
        // DefSubclassProc may tear down the window and release `element`.
        element->AddRef();
        struct Hold {
            Element* e;
            explicit Hold(Element* p) : e(p) {}
            Hold(const Hold&) = delete;
            Hold& operator=(const Hold&) = delete;
            ~Hold() {
                e->Release();
            }
        } hold{element};
        const LRESULT done = DefSubclassProc(window, message, w, l);
        if (element->connected())
            UiaRaiseAutomationEvent(element, UIA_AutomationFocusChangedEventId);
        return done;
    }
    case WM_DESTROY:
        UiaReturnRawElementProvider(window, 0, 0, nullptr);
        break;
    case WM_NCDESTROY:
        RemoveWindowSubclass(window, element_proc, element_subclass);
        break;
    default:
        break;
    }
    return DefSubclassProc(window, message, w, l);
}

Element* own_element(HWND window, Element::Kind kind) {
    auto* element = new (std::nothrow) Element(window, kind);
    if (element && !SetWindowSubclass(window, element_proc, element_subclass,
                                      reinterpret_cast<DWORD_PTR>(element))) {
        element->Release();
        element = nullptr;
    }
    return element;
}

// Windows 10 1709 and later: UiaRaiseNotificationEvent, looked up so that
// the plug-in still loads on an earlier Windows.
using RaiseNotification = HRESULT(WINAPI*)(IRawElementProviderSimple*, NotificationKind,
                                           NotificationProcessing, BSTR, BSTR);
RaiseNotification raise_notification() {
    static const RaiseNotification found = [] {
        HMODULE core = GetModuleHandleW(L"UIAutomationCore.dll");
        return core ? reinterpret_cast<RaiseNotification>(reinterpret_cast<void*>(
                          GetProcAddress(core, "UiaRaiseNotificationEvent")))
                    : nullptr;
    }();
    return found;
}
} // namespace

void ScreenReaders::start(HWND window, UINT_PTR timer) {
    com_.emplace();
    window_ = window;
    timer_ = timer;
}

void ScreenReaders::stop() {
    for (auto& [control, element] : elements_) {
        RemoveWindowSubclass(control, element_proc, element_subclass);
        static_cast<Element*>(element)->disconnect();
        element->Release();
    }
    elements_.clear();
    if (announcing_) {
        if (announcer_)
            RemoveWindowSubclass(announcer_, element_proc, element_subclass);
        static_cast<Element*>(announcing_)->disconnect();
        announcing_->Release();
        announcing_ = nullptr;
    }
    if (window_)
        KillTimer(window_, timer_);
    held_.clear();
    quiet_until_ = 0;
    window_ = nullptr;
    if (service_) {
        const std::array<MSAAPROPID, 6> props{PROPID_ACC_NAME,        PROPID_ACC_VALUE,
                                              PROPID_ACC_DESCRIPTION, PROPID_ACC_ROLE,
                                              PROPID_ACC_STATE,       LiveSetting_Property_GUID};
        for (HWND control : named_)
            service_->ClearHwndProps(control, client_object, self_child, props.data(),
                                     static_cast<int>(props.size()));
        service_->Release();
        service_ = nullptr;
    }
    named_.clear();
    if (announcer_)
        DestroyWindow(announcer_);
    announcer_ = nullptr;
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

IRawElementProviderSimple* ScreenReaders::element(HWND control) const {
    const auto found =
        std::ranges::find(elements_, control, &decltype(elements_)::value_type::first);
    return found == elements_.end() ? nullptr : found->second;
}

void ScreenReaders::slider(HWND control, const std::wstring& words) {
    name_element(control, words, false);
}

void ScreenReaders::menu_button(HWND control, const std::wstring& words) {
    name_element(control, words, true);
}

void ScreenReaders::name_element(HWND control, const std::wstring& words, bool menu) {
    if (!control)
        return;
    name(control, words); // MSAA's name and role too, which NVDA may read.
    if (menu)
        role(control, ROLE_SYSTEM_BUTTONMENU);
    auto* own = static_cast<Element*>(element(control));
    if (!own) {
        elements_.reserve(elements_.size() + 1);
        own = own_element(control, menu ? Element::Kind::menu_button : Element::Kind::slider);
        if (!own)
            return;
        elements_.emplace_back(control, own);
    }
    own->name(words);
}

void ScreenReaders::menu_open(HWND control, bool open) {
    if (auto* own = static_cast<Element*>(element(control)))
        own->open(open);
}

void ScreenReaders::menu_opening() {
    if (!window_)
        return;
    KillTimer(window_, timer_);
    quiet_until_ = menu_shows;
}

void ScreenReaders::menu_closed() {
    if (!window_)
        return; // The window closed under the menu.
    quiet_until_ = GetTickCount64() + after_menu_ms;
    const bool timed = held_.empty() || SetTimer(window_, timer_, after_menu_ms, nullptr);
    if (auto* own = element(GetFocus()))
        UiaRaiseAutomationEvent(own, UIA_AutomationFocusChangedEventId);
    if (!timed) { // Said now rather than never.
        quiet_until_ = 0;
        say_held();
    }
}

void ScreenReaders::say_held() {
    // The timer's message can be one from before a menu, or a moment early.
    const auto now = GetTickCount64();
    if (quiet_until_ == menu_shows)
        return;
    if (window_ && now < quiet_until_ &&
        SetTimer(window_, timer_, static_cast<UINT>(quiet_until_ - now), nullptr))
        return;
    if (window_)
        KillTimer(window_, timer_);
    quiet_until_ = 0;
    for (const auto& h : std::exchange(held_, {}))
        say(h.control, h.words, h.whole);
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
    if (!text.empty())
        remember(control);
    if (auto* own = static_cast<Element*>(element(control)))
        own->value(text);
    NotifyWinEvent(EVENT_OBJECT_VALUECHANGE, control, OBJID_CLIENT, CHILDID_SELF);
    return true;
}

void ScreenReaders::announce(HWND control, const std::wstring& words, bool whole) {
    if (!control || words.empty())
        return;
    const auto now = GetTickCount64();
    const bool waiting = !held_.empty(); // Behind those, in order.
    if (window_ && (waiting || now < quiet_until_)) {
        // The latest replaces the one before, as when it is said at once.
        if (!whole)
            std::erase_if(held_, [](const Held& h) { return !h.whole; });
        held_.push_back({control, words, whole});
        if (waiting || quiet_until_ == menu_shows ||
            SetTimer(window_, timer_, static_cast<UINT>(quiet_until_ - now), nullptr))
            return;
        held_.pop_back(); // No timer: said now rather than never.
    }
    say(control, words, whole);
}

void ScreenReaders::say(HWND control, const std::wstring& words, bool whole) {
    if (RaiseNotification raise = raise_notification(); raise && window_) {
        // The announcer: a disabled window of one pixel in the corner (a
        // notification from an element with no size is not delivered),
        // hidden from MSAA and passed over by screen readers.
        if (!announcer_) {
            announcer_ = CreateWindowExW(WS_EX_TRANSPARENT, L"STATIC", L"",
                                         WS_CHILD | WS_VISIBLE | WS_DISABLED, 0, 0, 1, 1, window_,
                                         nullptr, GetModuleHandleW(nullptr), nullptr);
            if (announcer_) {
                if (auto* s = service()) {
                    VARIANT hidden;
                    VariantInit(&hidden);
                    hidden.vt = VT_I4;
                    hidden.lVal = STATE_SYSTEM_INVISIBLE;
                    if (SUCCEEDED(s->SetHwndProp(announcer_, client_object, self_child,
                                                 PROPID_ACC_STATE, hidden)))
                        remember(announcer_);
                }
                announcing_ = own_element(announcer_, Element::Kind::announcer);
            }
        }
        if (announcing_) {
            BSTR said = SysAllocString(words.c_str());
            BSTR activity = SysAllocString(whole ? L"Convolver problem" : L"Convolver");
            const HRESULT done = raise(announcing_, NotificationKind_Other,
                                       whole ? NotificationProcessing_ImportantAll
                                             : NotificationProcessing_ImportantMostRecent,
                                       said, activity);
            SysFreeString(said);
            SysFreeString(activity);
            if (SUCCEEDED(done))
                return;
        }
    }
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
