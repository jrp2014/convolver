// SPDX-License-Identifier: GPL-2.0-or-later
// VST3-53, temporary: a window with Plot options' button and the plug-in's
// own announcements, and what Narrator said after each choice, read back from
// Narrator itself (Narrator+Ctrl+X, and its speech recap). It also prints when
// UI Automation's clients hear the announcement and the focus.
#include "editor_win_target.hpp"

#include "editor_win_access.hpp"

#include <uiautomation.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace {
using Clock = std::chrono::steady_clock;
Clock::time_point zero = Clock::now();
std::mutex printing;
std::string utf8(const std::wstring& w) {
    std::string s(static_cast<std::size_t>(w.size()) * 4 + 1, '\0');
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), s.data(),
                                      static_cast<int>(s.size()), nullptr, nullptr);
    s.resize(static_cast<std::size_t>(n));
    return s;
}
void say(const std::string& line) {
    std::lock_guard lock(printing);
    const auto ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - zero).count();
    std::printf("%7lld ms  %s\n", static_cast<long long>(ms), line.c_str());
    std::fflush(stdout);
}
void pump_for(int ms) {
    const auto until = Clock::now() + std::chrono::milliseconds(ms);
    while (Clock::now() < until) {
        MSG m;
        while (PeekMessageW(&m, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
        Sleep(5);
    }
}
void press(std::initializer_list<WORD> keys) {
    std::vector<INPUT> in;
    const auto add = [&](WORD key, DWORD flags) {
        INPUT i{};
        i.type = INPUT_KEYBOARD;
        i.ki.wVk = key;
        i.ki.wScan = static_cast<WORD>(MapVirtualKeyW(key, MAPVK_VK_TO_VSC));
        i.ki.dwFlags = flags | (key == VK_INSERT || key == VK_DOWN || key == VK_UP
                                    ? static_cast<DWORD>(KEYEVENTF_EXTENDEDKEY)
                                    : 0u);
        SendInput(1, &i, sizeof(INPUT));
        Sleep(30);
    };
    for (const WORD k : keys)
        add(k, 0);
    for (auto k = keys.end(); k != keys.begin();)
        add(*--k, KEYEVENTF_KEYUP);
}
std::wstring clipboard() {
    std::wstring text;
    for (int i = 0; i < 20 && !OpenClipboard(nullptr); ++i)
        Sleep(20);
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
        if (const auto* p = static_cast<const wchar_t*>(GlobalLock(h)))
            text = p;
        GlobalUnlock(h);
    }
    CloseClipboard();
    return text;
}
void clipboard(const std::wstring& text) {
    for (int i = 0; i < 20 && !OpenClipboard(nullptr); ++i)
        Sleep(20);
    EmptyClipboard();
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE, (text.size() + 1) * sizeof(wchar_t));
    std::copy(text.c_str(), text.c_str() + text.size() + 1, static_cast<wchar_t*>(GlobalLock(h)));
    GlobalUnlock(h);
    SetClipboardData(CF_UNICODETEXT, h);
    CloseClipboard();
}
WORD narrator_key = VK_CAPITAL;
std::wstring last_phrase() {
    clipboard(L"(nothing)");
    press({narrator_key, VK_CONTROL, 'X'});
    pump_for(900);
    return clipboard();
}

class Events final : public IUIAutomationNotificationEventHandler,
                     public IUIAutomationFocusChangedEventHandler {
  public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (id == __uuidof(IUnknown) || id == __uuidof(IUIAutomationNotificationEventHandler))
            *out = static_cast<IUIAutomationNotificationEventHandler*>(this);
        else if (id == __uuidof(IUIAutomationFocusChangedEventHandler))
            *out = static_cast<IUIAutomationFocusChangedEventHandler*>(this);
        else {
            *out = nullptr;
            return E_NOINTERFACE;
        }
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {
        return 1;
    }
    ULONG STDMETHODCALLTYPE Release() override {
        return 1;
    }
    HRESULT STDMETHODCALLTYPE HandleNotificationEvent(IUIAutomationElement*, NotificationKind,
                                                      NotificationProcessing, BSTR words,
                                                      BSTR) override {
        say("    event: notification '" + utf8(words ? words : L"") + "'");
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE HandleFocusChangedEvent(IUIAutomationElement* e) override {
        BSTR name = nullptr, kind = nullptr;
        if (e) {
            e->get_CurrentName(&name);
            e->get_CurrentLocalizedControlType(&kind);
        }
        say("    event: focus '" + utf8(name ? name : L"") + "' " + utf8(kind ? kind : L""));
        SysFreeString(name);
        SysFreeString(kind);
        return S_OK;
    }
};

// Every text of the window whose title holds `title`.
void dump(IUIAutomation* automation, const wchar_t* title) {
    struct Find {
        const wchar_t* title;
        std::vector<HWND> found;
    } find{title, {}};
    EnumWindows(
        [](HWND h, LPARAM l) -> BOOL {
            auto& f = *reinterpret_cast<Find*>(l);
            wchar_t t[256] = {};
            GetWindowTextW(h, t, 256);
            if (IsWindowVisible(h) && *t) {
                say("  window '" + utf8(t) + "'");
                if (std::wstring(t).find(f.title) != std::wstring::npos)
                    f.found.push_back(h);
            }
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&find));
    for (HWND h : find.found) {
        IUIAutomationElement* root = nullptr;
        IUIAutomationCondition* all = nullptr;
        IUIAutomationElementArray* items = nullptr;
        automation->CreateTrueCondition(&all);
        if (FAILED(automation->ElementFromHandle(h, &root)) || !root)
            continue;
        root->FindAll(TreeScope_Descendants, all, &items);
        int n = 0;
        if (items)
            items->get_Length(&n);
        for (int i = 0; i < n; ++i) {
            IUIAutomationElement* e = nullptr;
            items->GetElement(i, &e);
            BSTR name = nullptr;
            e->get_CurrentName(&name);
            IUIAutomationTextPattern* pattern = nullptr;
            e->GetCurrentPatternAs(UIA_TextPatternId, __uuidof(IUIAutomationTextPattern),
                                   reinterpret_cast<void**>(&pattern));
            std::string line = "  recap: " + utf8(name ? name : L"");
            if (pattern) {
                IUIAutomationTextRange* range = nullptr;
                BSTR text = nullptr;
                if (SUCCEEDED(pattern->get_DocumentRange(&range)) && range &&
                    SUCCEEDED(range->GetText(-1, &text)) && text)
                    line += " | " + utf8(text);
                SysFreeString(text);
            }
            say(line);
            SysFreeString(name);
            e->Release();
        }
    }
}
} // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string(argv[1]) == "insert")
        narrator_key = VK_INSERT;
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    WNDCLASSW c{};
    static convolver::vst3::win::ScreenReaders* held = nullptr;
    c.lpfnWndProc = [](HWND h, UINT m, WPARAM w, LPARAM l) -> LRESULT {
        if (m == WM_TIMER && w == 9 && held)
            held->say_held();
        return DefWindowProcW(h, m, w, l);
    };
    c.hInstance = GetModuleHandleW(nullptr);
    c.lpszClassName = L"NarratorTry";
    c.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    RegisterClassW(&c);
    HWND window = CreateWindowW(c.lpszClassName, L"Narrator try", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                                100, 100, 500, 300, nullptr, nullptr, c.hInstance, nullptr);
    // Over the machine's own first-run windows, which the mouse must not reach.
    SetWindowPos(window, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);
    const auto button = [&](const wchar_t* text, int y) {
        return CreateWindowW(L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP, 20, y, 200, 30,
                             window, nullptr, c.hInstance, nullptr);
    };
    HWND diagnostics = button(L"Copy Diagnostics", 20), options = button(L"Plot options", 70);
    convolver::vst3::win::ScreenReaders readers;
    readers.start(window, 9);
    readers.menu_button(options, L"Plot options");
    held = &readers;

    std::atomic<bool> ready = false, stop = false;
    std::thread listener([&] {
        CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        IUIAutomation5* automation = nullptr;
        CoCreateInstance(__uuidof(CUIAutomation8), nullptr, CLSCTX_INPROC_SERVER,
                         __uuidof(IUIAutomation5), reinterpret_cast<void**>(&automation));
        Events events;
        IUIAutomationElement* root = nullptr;
        IUIAutomationCacheRequest* cache = nullptr;
        IUIAutomationCondition* raw = nullptr;
        automation->CreateCacheRequest(&cache);
        automation->get_RawViewCondition(&raw);
        cache->put_TreeFilter(raw);
        automation->ElementFromHandle(window, &root);
        automation->AddNotificationEventHandler(
            root, static_cast<TreeScope>(TreeScope_Element | TreeScope_Descendants), cache,
            &events);
        automation->AddFocusChangedEventHandler(nullptr, &events);
        ready = true;
        while (!stop)
            Sleep(20);
        automation->RemoveAllEventHandlers();
        dump(automation, L"ecap");
        automation->Release();
        CoUninitialize();
    });
    while (!ready)
        pump_for(20);
    SetForegroundWindow(window);
    SetFocus(diagnostics);
    say(std::string("foreground: ") + (GetForegroundWindow() == window ? "yes" : "no"));
    pump_for(4000);
    say("at first Narrator's last phrase: " + utf8(last_phrase()));

    int turn = 0;
    const auto words = [&](const wchar_t* what) {
        return std::wstring(what) + L" " + std::to_wstring(++turn);
    };
    // Copy Diagnostics: no menu.
    for (int i = 0; i < 2; ++i) {
        SetFocus(diagnostics);
        pump_for(2500);
        const auto w = words(L"Diagnostics copied");
        readers.announce(diagnostics, w);
        pump_for(2500);
        say("no menu, '" + utf8(w) + "': last phrase '" + utf8(last_phrase()) + "'");
    }
    // As the window does it now: Copy Data by the keyboard and by the mouse,
    // Escape, and a refusal after a plain button's menu (Choose Filter's).
    HWND plain = button(L"Choose Filter", 120);
    for (const char* t :
         {"keys", "mouse", "escape", "refusal", "keys", "mouse", "refusal", "keys"}) {
        const std::string what = t;
        HWND from = what == "refusal" ? plain : options;
        SetForegroundWindow(window);
        SetFocus(diagnostics);
        pump_for(2000);
        SetFocus(from);
        pump_for(1500);
        HMENU menu = CreatePopupMenu();
        AppendMenuW(menu, MF_STRING, 1, L"Show Cursor");
        AppendMenuW(menu, MF_STRING, 2, L"Copy Data");
        RECT r;
        GetWindowRect(from, &r);
        std::thread keys([&] {
            Sleep(700);
            if (what == "mouse") {
                SetCursorPos(r.left + 30, r.bottom + 40);
                Sleep(900);
                for (const DWORD flags : {MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_LEFTUP}) {
                    INPUT i{};
                    i.type = INPUT_MOUSE;
                    i.mi.dwFlags = flags;
                    SendInput(1, &i, sizeof(INPUT));
                    Sleep(40);
                }
                return;
            }
            press({VK_DOWN});
            Sleep(400);
            press({VK_DOWN});
            Sleep(900);
            press({static_cast<WORD>(what == "escape" ? VK_ESCAPE : VK_RETURN)});
        });
        const UINT_PTR limit =
            SetTimer(nullptr, 0, 6000, [](HWND, UINT, UINT_PTR, DWORD) { EndMenu(); });
        readers.menu_open(from, true);
        const int chosen = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, r.left, r.bottom, 0,
                                          window, nullptr);
        readers.menu_open(from, false);
        readers.menu_closed();
        KillTimer(nullptr, limit);
        DestroyMenu(menu);
        const auto w = words(what == "refusal" ? L"Not loaded" : L"Data copied");
        say("menu closed by " + what + ", chosen " + std::to_string(chosen));
        if (what == "refusal")
            pump_for(400); // The load.
        if (chosen)
            readers.announce(from, w, what == "refusal");
        keys.join();
        pump_for(5000);
        say("RESULT " + what + ", '" + utf8(w) + "': last phrase '" + utf8(last_phrase()) + "'");
    }
    press({narrator_key, VK_MENU, 'X'});
    pump_for(3000);
    stop = true;
    while (listener.joinable()) {
        pump_for(500);
        if (WaitForSingleObject(listener.native_handle(), 0) == WAIT_OBJECT_0)
            listener.join();
    }
    readers.stop();
    say("done");
    return 0;
}
