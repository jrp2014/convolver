// SPDX-License-Identifier: GPL-2.0-or-later
// VST3-12: Convolver's window in VST3 on Windows, as a host opens it: the
// controller's createView("editor") gives an IPlugView for HWND, which is
// sized (getSize, also at a host's content scale), attached to a host
// window on the desktop and removed again. Checks, through the window's
// controls as a user reaches them, that it shows the processor's report,
// that its settings edit the parameters as the SDK asks (beginEdit,
// performEdit, endEdit) when typed in, moved with a key or chosen from the
// list, Bypass too; that a dropped file loads, marks the project changed and
// is reloaded by hand and when it changes; that Copy Diagnostics fills the
// clipboard; that UI Automation (what Narrator and NVDA read) names the
// controls; that Tab moves between them; and that the window follows the
// host's size. With a path argument it keeps a picture of the window
// there (a .bmp), for CI to keep with the run. The test plays the host
// with the same handler and frame as editor_tests.mm (view_host.hpp).
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "../native/editor_log.hpp"
#include "../native/usable_sizes.hpp"
#include "editor_win.hpp"
#include "host_log.hpp"
#include "pluginterfaces/base/keycodes.h"
#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"
#include "processor.hpp"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "recent_files.hpp"
#include "response_view.hpp"
#include "view_host.hpp"
#include "window_model.hpp"
#include <windows.h>

#include <commctrl.h>
#include <oleacc.h>
#include <shlobj.h>
#include <uiautomation.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <mutex>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "editor_win_plot.hpp" // After the SDK, which asks for wide characters.

using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace convolver::vst3;
using namespace convolver::vst3::test;

namespace {
namespace fs = std::filesystem;

std::string utf8(const std::wstring& text) {
    if (text.empty())
        return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                      nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), n,
                        nullptr, nullptr);
    return out;
}
std::wstring wide(const std::string& text) {
    if (text.empty())
        return {};
    const int n =
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), n);
    return out;
}
std::wstring text(HWND control) {
    const int n = GetWindowTextLengthW(control);
    std::wstring out(static_cast<std::size_t>(n) + 1, L'\0');
    out.resize(static_cast<std::size_t>(GetWindowTextW(control, out.data(), n + 1)));
    return out;
}
void pump() {
    MSG message;
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}
// The control with identifier `id` in the window, or null: PLUG-110, in
// the window itself (the top line), or in its body or workspace pane.
HWND find_item(HWND view, int id) {
    if (HWND control = GetDlgItem(view, id))
        return control;
    struct Search {
        int id;
        HWND found;
    } search{id, nullptr};
    EnumChildWindows(
        view,
        [](HWND child, LPARAM l) -> BOOL {
            auto* s = reinterpret_cast<Search*>(l);
            if (GetDlgCtrlID(child) != s->id)
                return TRUE;
            s->found = child;
            return FALSE;
        },
        reinterpret_cast<LPARAM>(&search));
    return search.found;
}
HWND item(HWND view, int id) {
    HWND control = find_item(view, id);
    require(control != nullptr, "no control " + std::to_string(id));
    return control;
}
// PLUG-110: a pane's vertical (or sideways) scroll bar: whether it has
// more than it shows, and where it is.
SCROLLINFO scroll_of(HWND pane, int bar = SB_VERT) {
    SCROLLINFO info{};
    info.cbSize = sizeof info;
    info.fMask = SIF_ALL;
    GetScrollInfo(pane, bar, &info);
    return info;
}
bool scrolls(HWND pane, int bar = SB_VERT) {
    const auto info = scroll_of(pane, bar);
    return info.nPage > 0 && info.nMax + 1 > static_cast<int>(info.nPage);
}
// Whether `control` lies inside `pane`'s client area, as scrolled.
bool in_view(HWND control, HWND pane) {
    RECT r{}, room{};
    GetWindowRect(control, &r);
    MapWindowPoints(nullptr, pane, reinterpret_cast<POINT*>(&r), 2);
    GetClientRect(pane, &room);
    return r.top >= room.top && r.bottom <= room.bottom && r.left >= room.left &&
           r.right <= room.right;
}
HWND setting(HWND view, int row, int part) {
    return item(view, win::settings + win::setting_stride * row + part);
}
void click(HWND button) {
    SendMessageW(button, BM_CLICK, 0, 0);
    pump();
}
// What the window does on its timers, without waiting for them.
void tick(HWND view, unsigned timer) {
    SendMessageW(view, WM_TIMER, timer, 0);
    pump();
}
// The tooltip windows on this thread. Each belongs to the host's top-level
// window, not the view: a child window cannot own one (PLUG-67).
std::vector<HWND> tip_windows() {
    std::vector<HWND> found;
    EnumThreadWindows(
        GetCurrentThreadId(),
        [](HWND window, LPARAM list) -> BOOL {
            wchar_t kind[64] = {};
            GetClassNameW(window, kind, 64);
            if (std::wstring(kind) == TOOLTIPS_CLASSW)
                reinterpret_cast<std::vector<HWND>*>(list)->push_back(window);
            return TRUE;
        },
        reinterpret_cast<LPARAM>(&found));
    return found;
}
// The text of the tooltip that `view`'s window gives `control`, from the
// tooltip window that knows that tool (PLUG-67); empty if none does.
std::wstring tip_text(HWND view, HWND control) {
    for (HWND tips : tip_windows()) {
        std::wstring buffer(1024, L'\0'); // TTM_GETTOOLINFOW may copy the text.
        TOOLINFOW info{};
        info.cbSize = sizeof info;
        info.uFlags = TTF_IDISHWND;
        info.hwnd = view;
        info.uId = reinterpret_cast<UINT_PTR>(control);
        info.lpszText = buffer.data();
        if (!SendMessageW(tips, TTM_GETTOOLINFOW, 0, reinterpret_cast<LPARAM>(&info)))
            continue;
        info.lpszText = buffer.data();
        SendMessageW(tips, TTM_GETTEXTW, buffer.size(), reinterpret_cast<LPARAM>(&info));
        return buffer.c_str();
    }
    return {};
}
// PLUG-102: a workspace's button in the bar.
HWND workspace_button(HWND view, convolver::view::Workspace workspace) {
    const auto at = std::ranges::find(convolver::view::workspaces, workspace) -
                    convolver::view::workspaces.begin();
    return item(view, win::workspace_first + static_cast<int>(at));
}
// Shows a workspace, as a click on its button does.
void show_workspace(HWND view, convolver::view::Workspace workspace) {
    click(workspace_button(view, workspace));
}
// The analysis runs on a worker. Refresh until its headline appears.
void show_and_wait_for_response(HWND shown) {
    show_workspace(shown, convolver::view::Workspace::response);
    for (int i = 0; i < 200 && !IsWindowVisible(item(shown, win::response_headline)); ++i) {
        Sleep(50);
        tick(shown, win::refresh_timer);
    }
}
void select_response_view(HWND shown, HWND views, WPARAM index) {
    SendMessageW(views, CB_SETCURSEL, index, 0);
    SendMessageW(shown, WM_COMMAND, MAKEWPARAM(win::response_view, CBN_SELCHANGE),
                 reinterpret_cast<LPARAM>(views));
}
// EDGE-20: a part of Speakers' row `i`, and what is painted under its name,
// as its tooltip and screen readers have it: the level, then the details.
HWND output_part(HWND view, int i, int part) {
    return item(view, win::outputs_first + win::output_stride * i + part);
}
std::wstring row_words(HWND view, int i) {
    return tip_text(view, output_part(view, i, win::output_select));
}
// The bar's name for Speakers: Outputs while no output has a speaker's
// name, as the rows show ("Front left · Out 1").
std::wstring speakers_word(HWND view) {
    return text(output_part(view, 0, win::output_select)).find(L'\u00B7') != std::wstring::npos
               ? L"Speakers"
               : L"Outputs";
}
RECT own_rect(HWND control) {
    RECT r{};
    GetWindowRect(control, &r);
    return r;
}
// EDGE-2: the first shown control that is not within `view` from side to
// side, or none.
HWND outside(HWND view) {
    struct Search {
        RECT bounds;
        HWND found = nullptr;
    } search{own_rect(view)};
    EnumChildWindows(
        view,
        [](HWND control, LPARAM to) -> BOOL {
            auto& s = *reinterpret_cast<Search*>(to);
            if (!IsWindowVisible(control))
                return TRUE;
            const RECT r = own_rect(control);
            if (r.left >= s.bounds.left && r.right <= s.bounds.right)
                return TRUE;
            s.found = control;
            return FALSE;
        },
        reinterpret_cast<LPARAM>(&search));
    return search.found;
}
bool same_rect(const RECT& a, const RECT& b) {
    return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
}
std::pair<DWORD, DWORD> selection(HWND box) {
    DWORD from = 0, to = 0;
    SendMessageW(box, EM_GETSEL, reinterpret_cast<WPARAM>(&from), reinterpret_cast<LPARAM>(&to));
    return {from, to};
}

// Types `typed` in a setting's box and presses Return.
void type(HWND box, const std::wstring& typed) {
    SetFocus(box);
    SetWindowTextW(box, typed.c_str());
    SendMessageW(box, WM_KEYDOWN, VK_RETURN, 0);
    pump();
}
bool checked(HWND box) {
    return SendMessageW(box, BM_GETCHECK, 0, 0) == BST_CHECKED;
}
HFONT font_of(HWND control) {
    return reinterpret_cast<HFONT>(SendMessageW(control, WM_GETFONT, 0, 0));
}
// The size a static control's text needs, wrapped at its width in its own
// font.
SIZE needs(HWND control) {
    RECT client{};
    GetClientRect(control, &client);
    const auto words = text(control);
    HDC dc = GetDC(control);
    const auto old = SelectObject(dc, font_of(control));
    RECT need{0, 0, std::max<LONG>(client.right, 1), 0};
    DrawTextW(dc, words.c_str(), static_cast<int>(words.size()), &need,
              DT_CALCRECT | DT_WORDBREAK | DT_EDITCONTROL | DT_NOPREFIX);
    SelectObject(dc, old);
    ReleaseDC(control, dc);
    return {need.right, words.empty() ? 0 : need.bottom - need.top};
}
// Whether a static control's text fits its height and width, so no line is
// cut off, nor any end given an ellipsis.
bool fits(HWND control) {
    RECT client{};
    GetClientRect(control, &client);
    const SIZE need = needs(control);
    return !(GetWindowLongPtrW(control, GWL_STYLE) & SS_ELLIPSISMASK) && need.cx <= client.right &&
           need.cy <= client.bottom - client.top;
}

// Whether a read-only multi-line box shows the last line of its text whole,
// as the box itself wraps it (DrawText can wrap a hyphenated name
// differently).
bool shows_last_line(HWND box) {
    const int length = GetWindowTextLengthW(box);
    if (length == 0)
        return true;
    const LRESULT at = SendMessageW(box, EM_POSFROMCHAR, static_cast<WPARAM>(length - 1), 0);
    HDC dc = GetDC(box);
    const auto old = SelectObject(dc, font_of(box));
    TEXTMETRICW metrics{};
    GetTextMetricsW(dc, &metrics);
    SelectObject(dc, old);
    ReleaseDC(box, dc);
    RECT client{};
    GetClientRect(box, &client);
    return at != -1 && SendMessageW(box, EM_GETFIRSTVISIBLELINE, 0, 0) == 0 &&
           static_cast<short>(HIWORD(at)) + metrics.tmHeight <= client.bottom;
}

// PLUG-110: what of the window's height each part takes, in the test's log
// for jrp's question of 22 December 2026, what the notes' full-height slots
// cost: playback, each slot with what of it stands blank, the workspace,
// the plot and the problem's explanation.
void print_heights(HWND shown, const std::string& when) {
    const auto height = [](HWND control) {
        const RECT r = own_rect(control);
        return IsWindowVisible(control) ? r.bottom - r.top : 0;
    };
    HWND workspace = item(shown, win::workspace_pane);
    std::cout << "window heights, " << when << ": window " << height(shown) << ", explanation "
              << height(item(shown, win::message)) << ", workspace " << height(workspace)
              << " (holds " << height(item(shown, win::workspace_sheet)) << "), plot "
              << height(item(shown, win::response_plot)) << ", playback "
              << own_rect(shown).bottom - own_rect(workspace).bottom;
    for (const auto& [name, note] : {std::pair{"Gain", setting(shown, 1, win::value)},
                                     std::pair{"Mix", item(shown, win::mix_note)},
                                     std::pair{"Latency", setting(shown, 3, win::value)}})
        std::cout << ", " << name << " note " << height(note) << " ("
                  << height(note) - std::min<LONG>(height(note), needs(note).cy) << " blank)";
    std::cout << '\n';
}

// Files dropped on the window from File Explorer.
void drop(HWND view, const std::vector<fs::path>& dropped) {
    std::wstring paths;
    for (const auto& file : dropped)
        paths += file.wstring() + L'\0';
    const std::size_t bytes = sizeof(DROPFILES) + (paths.size() + 1) * sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, bytes);
    require(memory != nullptr, "drop memory");
    auto* files = static_cast<DROPFILES*>(GlobalLock(memory));
    files->pFiles = sizeof(DROPFILES);
    files->fWide = TRUE;
    std::memcpy(reinterpret_cast<char*>(files) + sizeof(DROPFILES), paths.c_str(),
                paths.size() * sizeof(wchar_t));
    GlobalUnlock(memory);
    SendMessageW(view, WM_DROPFILES, reinterpret_cast<WPARAM>(memory), 0); // The window frees it.
    pump();
}
void drop(HWND view, const fs::path& file) {
    drop(view, std::vector{file});
}

std::wstring clipboard() {
    std::wstring out;
    // Another program may hold it for a moment.
    for (int i = 0; !OpenClipboard(nullptr); ++i) {
        if (i == 40)
            return out;
        Sleep(25);
    }
    if (HANDLE data = GetClipboardData(CF_UNICODETEXT)) {
        if (const auto* chars = static_cast<const wchar_t*>(GlobalLock(data))) {
            out = chars;
            GlobalUnlock(data);
        }
    }
    CloseClipboard();
    return out;
}

// The name UI Automation gives a control: what a screen reader reads.
std::wstring spoken_name(HWND control) {
    IUIAutomation* automation = nullptr;
    std::wstring name;
    if (FAILED(CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER,
                                __uuidof(IUIAutomation), reinterpret_cast<void**>(&automation))))
        return L"(no UI Automation)";
    IUIAutomationElement* element = nullptr;
    if (SUCCEEDED(automation->ElementFromHandle(control, &element)) && element) {
        BSTR value = nullptr;
        if (SUCCEEDED(element->get_CurrentName(&value)) && value) {
            name = value;
            SysFreeString(value);
        }
        element->Release();
    }
    automation->Release();
    return name;
}

// VST3-33: the value UI Automation gives a trackbar, as Narrator reads it
// (its Value pattern: Narrator reads a RangeValue, the trackbar's own, as a
// percentage of its travel), and its value through MSAA, as NVDA may read
// it, joined as "value | MSAA value", so a failure shows both; "(none)"
// for one that gives no text, and "(not a slider)" for an element that is
// not one.
std::wstring spoken_value(HWND control) {
    IUIAutomation* automation = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER,
                                __uuidof(IUIAutomation), reinterpret_cast<void**>(&automation))))
        return L"(no UI Automation)";
    std::wstring spoken;
    IUIAutomationElement* element = nullptr;
    if (SUCCEEDED(automation->ElementFromHandle(control, &element)) && element) {
        CONTROLTYPEID type = 0;
        IUIAutomationValuePattern* value = nullptr;
        BSTR text = nullptr;
        if (FAILED(element->get_CurrentControlType(&type)) || type != UIA_SliderControlTypeId)
            spoken += L"(not a slider) ";
        if (SUCCEEDED(element->GetCurrentPatternAs(UIA_ValuePatternId,
                                                   __uuidof(IUIAutomationValuePattern),
                                                   reinterpret_cast<void**>(&value))) &&
            value && SUCCEEDED(value->get_CurrentValue(&text)) && text)
            spoken += text;
        else
            spoken += L"(none)";
        SysFreeString(text);
        if (value)
            value->Release();
        element->Release();
    }
    automation->Release();
    spoken += L" | ";
    IAccessible* msaa = nullptr;
    VARIANT self;
    VariantInit(&self);
    self.vt = VT_I4;
    self.lVal = CHILDID_SELF;
    BSTR text = nullptr;
    if (SUCCEEDED(AccessibleObjectFromWindow(control, static_cast<DWORD>(OBJID_CLIENT),
                                             IID_IAccessible, reinterpret_cast<void**>(&msaa))) &&
        msaa && SUCCEEDED(msaa->get_accValue(self, &text)) && text)
        spoken += text;
    else
        spoken += L"(none)";
    SysFreeString(text);
    if (msaa)
        msaa->Release();
    return spoken;
}

// The name set for a control, as a screen reader finds it through MSAA.
std::wstring msaa_name(HWND control) {
    IAccessible* msaa = nullptr;
    VARIANT self;
    VariantInit(&self);
    self.vt = VT_I4;
    self.lVal = CHILDID_SELF;
    BSTR name = nullptr;
    std::wstring found = L"(none)";
    if (SUCCEEDED(AccessibleObjectFromWindow(control, static_cast<DWORD>(OBJID_CLIENT),
                                             IID_IAccessible, reinterpret_cast<void**>(&msaa))) &&
        msaa && SUCCEEDED(msaa->get_accName(self, &name)) && name)
        found = name;
    SysFreeString(name);
    if (msaa)
        msaa->Release();
    return found;
}

// PLUG-111: what UI Automation gives a screen reader for a button: its
// name, its kind as Narrator says it, and whether what it opens is open,
// as "name, kind, open" or "name, kind, closed". `ask`: what a screen
// reader then asks of it.
enum class Ask { nothing, open, close };
std::wstring spoken_button(HWND control, Ask ask = Ask::nothing) {
    IUIAutomation* automation = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER,
                                __uuidof(IUIAutomation), reinterpret_cast<void**>(&automation))))
        return L"(no UI Automation)";
    std::wstring spoken = L"(no element)";
    IUIAutomationElement* element = nullptr;
    if (SUCCEEDED(automation->ElementFromHandle(control, &element)) && element) {
        const auto words = [](HRESULT got, BSTR text) {
            const std::wstring said = SUCCEEDED(got) && text ? text : L"(none)";
            SysFreeString(text);
            return said;
        };
        BSTR text = nullptr;
        const HRESULT named = element->get_CurrentName(&text);
        spoken = words(named, text) + L", ";
        text = nullptr;
        const HRESULT kind = element->get_CurrentLocalizedControlType(&text);
        spoken += words(kind, text);
        CONTROLTYPEID type = 0;
        if (FAILED(element->get_CurrentControlType(&type)) || type != UIA_ButtonControlTypeId)
            spoken += L" (not a button)";
        IUIAutomationExpandCollapsePattern* menu = nullptr;
        ExpandCollapseState state = ExpandCollapseState_LeafNode;
        if (SUCCEEDED(element->GetCurrentPatternAs(UIA_ExpandCollapsePatternId,
                                                   __uuidof(IUIAutomationExpandCollapsePattern),
                                                   reinterpret_cast<void**>(&menu))) &&
            menu && SUCCEEDED(menu->get_CurrentExpandCollapseState(&state)))
            spoken += state == ExpandCollapseState_Expanded    ? L", open"
                      : state == ExpandCollapseState_Collapsed ? L", closed"
                                                               : L", (another state)";
        else
            spoken += L", (opens nothing)";
        if (ask != Ask::nothing)
            require(menu && SUCCEEDED(ask == Ask::open ? menu->Expand() : menu->Collapse()),
                    "a screen reader could not open or close the menu");
        if (menu)
            menu->Release();
        element->Release();
    }
    automation->Release();
    return spoken;
}

// PLUG-111: a menu's items as a screen reader reads them, one a line: each
// name, with "submenu", "checked" and "unavailable" where they apply. A
// separator is "-".
std::wstring spoken_items(HWND menu) {
    IAccessible* items = nullptr;
    if (FAILED(AccessibleObjectFromWindow(menu, static_cast<DWORD>(OBJID_CLIENT), IID_IAccessible,
                                          reinterpret_cast<void**>(&items))) ||
        !items)
        return L"(no menu)";
    std::wstring spoken;
    long count = 0;
    items->get_accChildCount(&count);
    for (long i = 1; i <= count; ++i) {
        VARIANT child, role, state;
        VariantInit(&child);
        VariantInit(&role);
        VariantInit(&state);
        child.vt = VT_I4;
        child.lVal = i;
        BSTR name = nullptr;
        items->get_accName(child, &name);
        items->get_accRole(child, &role);
        items->get_accState(child, &state);
        if (role.vt == VT_I4 && role.lVal == ROLE_SYSTEM_SEPARATOR)
            spoken += L"-";
        else
            spoken += name ? name : L"(no name)";
        SysFreeString(name);
        const long is = state.vt == VT_I4 ? state.lVal : 0;
        if (is & STATE_SYSTEM_HASPOPUP)
            spoken += L", submenu";
        if (is & STATE_SYSTEM_CHECKED)
            spoken += L", checked";
        if ((is & STATE_SYSTEM_UNAVAILABLE) && role.lVal != ROLE_SYSTEM_SEPARATOR)
            spoken += L", unavailable";
        spoken += L"\n";
        VariantClear(&role);
        VariantClear(&state);
    }
    items->Release();
    return spoken;
}

// PLUG-45: the Try an Example filters where a window looks for them,
// Resources/Examples beside the folder that holds its module: the plug-in's
// DLL in a bundle, this program here. None until fill(), and gone with this.
struct ExamplesFolder {
    ExamplesFolder() {
        std::wstring program(32768, L'\0');
        program.resize(
            GetModuleFileNameW(nullptr, program.data(), static_cast<DWORD>(program.size())));
        path = fs::path(program).parent_path().parent_path() / L"Resources" / L"Examples";
        std::error_code ignored;
        fs::remove_all(path, ignored);
        // Removed afterwards only if this made it.
        made_parent_ = fs::create_directories(path.parent_path());
    }
    ~ExamplesFolder() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
        if (made_parent_)
            fs::remove(path.parent_path(), ignored);
    }
    ExamplesFolder(const ExamplesFolder&) = delete;
    ExamplesFolder& operator=(const ExamplesFolder&) = delete;
    void fill() const {
        fs::copy(fs::path(reinterpret_cast<const char8_t*>(CONVOLVER_TRY_EXAMPLES_DIR)), path,
                 fs::copy_options::recursive);
    }
    fs::path path;

  private:
    bool made_parent_ = false;
};

// Response's finding: its headline, and what More about this filter holds.
std::wstring finding(HWND shown) {
    return text(item(shown, win::response_headline)) + L"\n" +
           text(item(shown, win::response_more));
}

// What has the test's keyboard focus, and which window Windows shows as
// active: another program that opens a window takes the focus from this one.
std::string focus_now() {
    const auto described = [](HWND window) {
        if (!window)
            return std::string("no window");
        wchar_t kind[64] = {}, title[64] = {};
        GetClassNameW(window, kind, 64);
        GetWindowTextW(window, title, 64);
        DWORD process = 0;
        GetWindowThreadProcessId(window, &process);
        std::wstring program(MAX_PATH, L'\0');
        auto length = static_cast<DWORD>(program.size());
        HANDLE opened = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, process);
        if (!opened || !QueryFullProcessImageNameW(opened, 0, program.data(), &length))
            length = 0;
        if (opened)
            CloseHandle(opened);
        program.resize(length);
        return utf8(kind) + " '" + utf8(title) + "', control " +
               std::to_string(GetDlgCtrlID(window)) + ", of " +
               (length ? utf8(fs::path(program).filename().wstring()) : "an unknown program");
    };
    return "the focus is on " + described(GetFocus()) + "; the active window is " +
           described(GetForegroundWindow());
}

// PLUG-111: does what opens a menu, which runs the menu's own loop until it
// closes, and calls `seen` with the menu's window once it is open; then
// `keys` go to it, as a person presses them. A timer does both, since its
// messages reach the loop. A menu not seen, or still open, after five
// seconds is closed, and fails the test.
class OpenMenu {
  public:
    OpenMenu(std::function<void(HWND)> seen, std::vector<WPARAM> keys)
        : seen_(std::move(seen)), keys_(std::move(keys)) {
        current_ = this;
        timer_ = SetTimer(nullptr, 0, 20, look);
    }
    ~OpenMenu() {
        KillTimer(nullptr, timer_);
        current_ = nullptr;
    }
    OpenMenu(const OpenMenu&) = delete;
    OpenMenu& operator=(const OpenMenu&) = delete;

    // After what opens the menu returns, or is asked for.
    void check(const std::string& what) {
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        while (!opened_ && std::chrono::steady_clock::now() < until) {
            pump();
            Sleep(5);
        }
        require(opened_, what + " did not open the menu");
        require(failed_.empty(), what + ": " + failed_);
    }

  private:
    static void CALLBACK look(HWND, UINT, UINT_PTR, DWORD) {
        OpenMenu* open = current_;
        if (!open)
            return;
        HWND menu = nullptr;
        EnumThreadWindows(
            GetCurrentThreadId(),
            [](HWND window, LPARAM found) -> BOOL {
                wchar_t kind[16] = {};
                GetClassNameW(window, kind, 16);
                if (std::wstring(kind) != L"#32768" || !IsWindowVisible(window))
                    return TRUE;
                *reinterpret_cast<HWND*>(found) = window;
                return FALSE;
            },
            reinterpret_cast<LPARAM>(&menu));
        if (!menu || open->opened_) {
            if (std::chrono::steady_clock::now() - open->since_ > std::chrono::seconds(5)) {
                if (menu && open->failed_.empty())
                    open->failed_ = "the menu stayed open";
                EndMenu();
            }
            return;
        }
        open->opened_ = true;
        open->since_ = std::chrono::steady_clock::now();
        try { // Nothing may be thrown through the menu's loop.
            open->seen_(menu);
            for (const WPARAM key : open->keys_)
                PostMessageW(menu, WM_KEYDOWN, key, 1);
        } catch (const std::exception& e) {
            open->failed_ = e.what();
            EndMenu();
        }
    }

    static inline OpenMenu* current_ = nullptr;
    std::function<void(HWND)> seen_;
    std::vector<WPARAM> keys_;
    std::string failed_;
    std::chrono::steady_clock::time_point since_ = std::chrono::steady_clock::now();
    UINT_PTR timer_ = 0;
    bool opened_ = false;
};

// TEST-6: a program that std::terminate ends says so first; Windows gives
// 0xc0000409 for that and for a corrupted stack or a bad call alike. The
// handler belongs to the thread that sets it.
[[noreturn]] void say_terminated() {
    std::cerr << "the test was ended by std::terminate";
    if (const auto thrown = std::current_exception()) {
        try {
            std::rethrow_exception(thrown);
        } catch (const std::exception& e) {
            std::cerr << ": " << e.what();
        } catch (...) {
            std::cerr << ": an exception of another type";
        }
    }
    std::cerr << std::endl;
    std::abort();
}

// VST3-48: the UI Automation notifications the window raises, as Narrator
// hears them, and (VST3-53) where it hears the focus go. The handler runs on
// a thread of its own, as a screen reader's would: UI Automation's client
// asks the window's thread for its elements, which the test keeps pumping
// meanwhile (wait()).
//
// TEST-6: a listener that is slow to start, or cannot, says which
// operation it was in and for how long. The thread is always stopped and
// joined: a running std::thread that is destroyed ends the program without
// a message (std::terminate).
class Heard final : public IUIAutomationNotificationEventHandler,
                    public IUIAutomationFocusChangedEventHandler {
  public:
    using Clock = std::chrono::steady_clock;
    using Milliseconds = std::chrono::milliseconds;

    // UI Automation may start slowly on a busy machine, so `limit` is long.
    // `late` delays the first operation: slow_listener() only. As it
    // delegates to Heard(), the destructor runs when this throws.
    explicit Heard(HWND window, Milliseconds limit = std::chrono::seconds(30),
                   Milliseconds late = Milliseconds(0))
        : Heard() {
        late_ = late;
        worker_ = std::thread([this, window] { listen(window); });
        ++running_;
        // The limit starts with the operation held up, which the thread may
        // itself be slow to reach.
        if (late.count() > 0)
            wait([&] { return held_.load(); }, std::chrono::seconds(30));
        if (!wait([&] { return started_.load(); }, limit)) {
            const std::string why = "the notification listener did not start within " +
                                    std::to_string(limit.count()) + " ms: after " + elapsed() +
                                    " it was still in " + doing_.load();
            std::cerr << why << '\n'; // Now, in case the thread never ends.
            throw std::runtime_error(why);
        }
        std::cout << "the notification listener started after " << elapsed() << '\n';
    }
    ~Heard() {
        if (!worker_.joinable())
            return;
        {
            std::lock_guard lock(mutex_);
            stopping_ = true;
        }
        stop_.notify_one();
        // It asks the window's thread to let go. If it never ends, the log
        // says where it is before CTest's time limit ends the test.
        if (!wait([&] { return stopped_.load(); }, std::chrono::seconds(10)))
            std::cerr << "the notification listener has not stopped 10 s after it was asked to: "
                         "after "
                      << elapsed() << " it is still in " << doing_.load() << '\n';
        while (!wait([&] { return stopped_.load(); })) {
        }
        worker_.join();
        --running_;
    }
    Heard(const Heard&) = delete;
    Heard& operator=(const Heard&) = delete;

    // What was said, each announcement once.
    std::vector<std::wstring> said() {
        std::lock_guard lock(mutex_);
        return said_;
    }
    // The names of what took the focus, in order.
    std::vector<std::wstring> focused() {
        std::lock_guard lock(mutex_);
        return focused_;
    }
    bool listening() const {
        return listening_;
    }
    // Why it is not listening: the operation that failed, its result and
    // how long after the start.
    const std::string& problem() const {
        return problem_;
    }
    // How many listeners' threads were started and not yet joined.
    static int running() {
        return running_;
    }
    // Pumps the window's messages until `done` or `limit` passes.
    template <typename Done>
    static bool wait(Done done, Milliseconds limit = std::chrono::seconds(2)) {
        const auto until = Clock::now() + limit;
        while (!done()) {
            if (Clock::now() > until)
                return false;
            pump();
            Sleep(10);
        }
        return true;
    }

    // Waits for words the test expects, however late a busy machine brings
    // them, and says how long they took. The caller checks what was said.
    template <typename Done> static void wait_for_words(Done done) {
        const auto from = Clock::now();
        const bool came = wait(done, std::chrono::seconds(30));
        std::cout << "the notification " << (came ? "was heard" : "had not been heard") << " after "
                  << std::chrono::duration_cast<Milliseconds>(Clock::now() - from).count()
                  << " ms\n";
    }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (!out)
            return E_INVALIDARG;
        if (id == __uuidof(IUnknown) || id == __uuidof(IUIAutomationNotificationEventHandler)) {
            *out = static_cast<IUIAutomationNotificationEventHandler*>(this);
            return S_OK;
        }
        if (id == __uuidof(IUIAutomationFocusChangedEventHandler)) {
            *out = static_cast<IUIAutomationFocusChangedEventHandler*>(this);
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override {
        return 1; // It outlives its registration.
    }
    ULONG STDMETHODCALLTYPE Release() override {
        return 1;
    }
    HRESULT STDMETHODCALLTYPE HandleNotificationEvent(IUIAutomationElement*, NotificationKind,
                                                      NotificationProcessing, BSTR words,
                                                      BSTR) override {
        std::lock_guard lock(mutex_);
        said_.emplace_back(words ? words : L"");
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE HandleFocusChangedEvent(IUIAutomationElement* element) override {
        BSTR name = nullptr;
        if (element)
            element->get_CurrentName(&name);
        {
            std::lock_guard lock(mutex_);
            focused_.emplace_back(name ? name : L"");
        }
        SysFreeString(name);
        return S_OK;
    }

  private:
    Heard() = default;

    std::string elapsed() const {
        return std::to_string(
                   std::chrono::duration_cast<Milliseconds>(Clock::now() - began_).count()) +
               " ms";
    }
    // One operation of the start, on the listener's thread: false when it
    // failed, with why in problem_, or when the test no longer waits.
    template <typename Call> bool start(const char* operation, Call call) {
        doing_ = operation;
        {
            std::unique_lock lock(mutex_);
            held_ = true;
            if (stop_.wait_for(lock, std::exchange(late_, Milliseconds(0)),
                               [&] { return stopping_; }))
                return false;
        }
        const HRESULT result = call();
        if (SUCCEEDED(result))
            return true;
        std::ostringstream why;
        why << operation << " failed with 0x" << std::hex << static_cast<unsigned long>(result)
            << " after " << elapsed();
        problem_ = why.str();
        return false;
    }
    void listen(HWND window) {
        std::set_terminate(say_terminated);
        doing_ = "CoInitializeEx";
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        IUIAutomation5* automation = nullptr;
        IUIAutomationElement* element = nullptr;
        IUIAutomationCacheRequest* cache = nullptr;
        IUIAutomationCondition* raw = nullptr;
        // In the raw view: the default (the control view) leaves out an
        // element that only announces.
        listening_ =
            start("CoCreateInstance(CUIAutomation8)",
                  [&] {
                      return CoCreateInstance(__uuidof(CUIAutomation8), nullptr,
                                              CLSCTX_INPROC_SERVER, __uuidof(IUIAutomation5),
                                              reinterpret_cast<void**>(&automation));
                  }) &&
            start("CreateCacheRequest", [&] { return automation->CreateCacheRequest(&cache); }) &&
            start("get_RawViewCondition", [&] { return automation->get_RawViewCondition(&raw); }) &&
            start("put_TreeFilter", [&] { return cache->put_TreeFilter(raw); }) &&
            start("ElementFromHandle",
                  [&] {
                      const HRESULT found = automation->ElementFromHandle(window, &element);
                      return SUCCEEDED(found) && !element ? E_POINTER : found;
                  }) &&
            start("AddNotificationEventHandler",
                  [&] {
                      return automation->AddNotificationEventHandler(
                          element,
                          static_cast<TreeScope>(TreeScope_Element | TreeScope_Descendants), cache,
                          this);
                  }) &&
            start("AddFocusChangedEventHandler",
                  [&] { return automation->AddFocusChangedEventHandler(nullptr, this); });
        if (listening_)
            doing_ = "listening";
        started_ = true;
        {
            std::unique_lock lock(mutex_);
            stop_.wait(lock, [&] { return stopping_; });
        }
        if (automation) { // Whichever were added.
            doing_ = "RemoveAllEventHandlers";
            automation->RemoveAllEventHandlers();
        }
        doing_ = "letting go of UI Automation";
        if (element)
            element->Release();
        if (raw)
            raw->Release();
        if (cache)
            cache->Release();
        if (automation)
            automation->Release();
        if (SUCCEEDED(com))
            CoUninitialize();
        stopped_ = true;
    }

    const Clock::time_point began_ = Clock::now();
    Milliseconds late_{0};
    std::atomic<const char*> doing_ = "starting its thread"; // What it does now.
    std::mutex mutex_;
    std::condition_variable stop_;
    bool stopping_ = false;
    std::atomic<bool> held_ = false, started_ = false, stopped_ = false;
    bool listening_ = false; // Set before started_, as problem_ is.
    std::string problem_;
    std::vector<std::wstring> said_, focused_;
    inline static int running_ = 0; // Only the test's own thread counts.
    std::thread worker_;            // Last: it uses the rest.
};

// TEST-6: a listener made to start late, on purpose, is reported with what
// it was doing and for how long, and its thread has been joined by then. It
// would wait for ten minutes, but ends when the test gives up, before it
// asks UI Automation for anything, so Wine runs this too.
void slow_listener() {
    std::string said = "nothing";
    std::cerr << "expected next, as a listener is held up on purpose:\n";
    try {
        const Heard late(GetDesktopWindow(), Heard::Milliseconds(100), std::chrono::minutes(10));
    } catch (const std::runtime_error& e) {
        said = e.what();
    }
    const std::string start = "the notification listener did not start within 100 ms: after ";
    const std::string end = " ms it was still in CoCreateInstance(CUIAutomation8)";
    require(said.starts_with(start) && said.ends_with(end) &&
                std::stoi(said.substr(start.size())) >= 100,
            "a late notification listener was reported as: " + said);
    require(Heard::running() == 0, "a late notification listener's thread was not joined");
}

bool under_wine() {
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    return ntdll && GetProcAddress(ntdll, "wine_get_version");
}

// The host's window as it is on screen, as a 32-bit .bmp; with `menu`, the
// part of the screen that holds both, as only the screen shows an open menu
// over the window.
void keep_picture(HWND host, const fs::path& file, HWND menu = nullptr) {
    RECT r;
    GetClientRect(host, &r);
    if (menu) {
        MapWindowPoints(host, nullptr, reinterpret_cast<POINT*>(&r), 2);
        const RECT window = r, over = own_rect(menu);
        UnionRect(&r, &window, &over);
    }
    const int w = r.right - r.left, h = r.bottom - r.top;
    const HDC screen = GetDC(nullptr);
    const HDC dc = CreateCompatibleDC(screen);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h; // Top down.
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    void* pixels = nullptr;
    const HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &pixels, nullptr, 0);
    const auto old = SelectObject(dc, bitmap);
    // Windows draws the window and its controls even when it is covered;
    // Wine's PrintWindow draws no child windows, so there it is copied from
    // the screen.
    if (menu) {
        BitBlt(dc, 0, 0, w, h, screen, r.left, r.top, SRCCOPY | CAPTUREBLT);
    } else if (under_wine()) {
        const HDC window_dc = GetDC(host);
        BitBlt(dc, 0, 0, w, h, window_dc, 0, 0, SRCCOPY);
        ReleaseDC(host, window_dc);
    } else {
        PrintWindow(host, dc, PW_CLIENTONLY | 2 /* PW_RENDERFULLCONTENT */);
    }
    GdiFlush();
    BITMAPFILEHEADER header{};
    header.bfType = 0x4D42; // "BM"
    header.bfOffBits = sizeof header + sizeof info.bmiHeader;
    const auto size = static_cast<DWORD>(w) * static_cast<DWORD>(h) * 4;
    header.bfSize = header.bfOffBits + size;
    std::ofstream out(file, std::ios::binary);
    out.write(reinterpret_cast<const char*>(&header), sizeof header);
    out.write(reinterpret_cast<const char*>(&info.bmiHeader), sizeof info.bmiHeader);
    out.write(static_cast<const char*>(pixels), static_cast<std::streamsize>(size));
    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
    require(static_cast<bool>(out), "could not write the picture " + file.string());
    std::cout << "the window's picture: " << file.string() << '\n';
}

// A picture's file beside `picture`, named after it and `part`.
fs::path beside(const fs::path& picture, const std::string& part) {
    auto file = picture;
    return file.replace_filename(picture.stem().string() + part + picture.extension().string());
}

// A plain top-level window, as a host's plug-in window.
HWND host_window(int w, int h) {
    static const ATOM host_class = [] {
        WNDCLASSEXW c{};
        c.cbSize = sizeof c;
        c.lpfnWndProc = DefWindowProcW;
        c.hInstance = GetModuleHandleW(nullptr);
        c.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        c.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
        c.lpszClassName = L"ConvolverTestHost";
        return RegisterClassExW(&c);
    }();
    require(host_class != 0, "host window class");
    RECT r{0, 0, w, h};
    AdjustWindowRectEx(&r, WS_OVERLAPPEDWINDOW, FALSE, 0);
    HWND host =
        CreateWindowExW(0, L"ConvolverTestHost", L"Convolver test host",
                        WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, 40, 40, r.right - r.left,
                        r.bottom - r.top, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    require(host != nullptr, "host window");
    ShowWindow(host, SW_SHOWNOACTIVATE);
    pump();
    return host;
}

// Gives the host's window the size the view asks for, as hosts do.
class Resizing final : public IPlugFrame {
  public:
    explicit Resizing(Frame& recorded) : recorded_(recorded) {}
    HWND host = nullptr;
    tresult PLUGIN_API resizeView(IPlugView* view, ViewRect* size) override {
        if (host && size && !recorded_.refuse) {
            RECT r{0, 0, size->getWidth(), size->getHeight()};
            AdjustWindowRectEx(&r, WS_OVERLAPPEDWINDOW, FALSE, 0);
            SetWindowPos(host, nullptr, 0, 0, r.right - r.left, r.bottom - r.top,
                         SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        }
        return recorded_.resizeView(view, size);
    }
    tresult PLUGIN_API queryInterface(const TUID _iid, void** obj) override {
        return recorded_.queryInterface(_iid, obj);
    }
    uint32 PLUGIN_API addRef() override {
        return 1;
    }
    uint32 PLUGIN_API release() override {
        return 1;
    }

  private:
    Frame& recorded_;
};

void window(const fs::path& picture) {
    HostApplication context;
    Handler handler; // Outlive the controller and the view, which hold them.
    Frame frame;
    Resizing resizing(frame);
    Processor p;
    Controller c;
    require(p.initialize(&context) == kResultOk && c.initialize(&context) == kResultOk &&
                c.setComponentHandler(&handler) == kResultOk,
            "initialize");
    require(p.connect(&c) == kResultOk && c.connect(&p) == kResultOk, "connect");
    SpeakerArrangement mono = SpeakerArr::kMono;
    require(p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk, "buses");
    p.activateBus(kAudio, kInput, 0, true);
    p.activateBus(kAudio, kOutput, 0, true);
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    require(p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk, "activate");

    // The recent files beside this test's isolated log.
    convolver::forget_recent_files();
    // EDGE-2: the Response view's remembered choices start afresh, whatever
    // an earlier run left.
    {
        std::error_code ignored;
        std::filesystem::remove(convolver::view::response_preferences_path(), ignored);
    }
    ExamplesFolder examples_there;
    examples_there.fill();
    const fs::path& examples = examples_there.path;
    require(c.createView("other") == nullptr, "a view for another name");
    const auto tips_before = tip_windows().size();
    IPlugView* view = c.createView(ViewType::kEditor);
    require(view != nullptr, "no editor view");
    require(view->isPlatformTypeSupported(kPlatformTypeHWND) == kResultTrue &&
                view->isPlatformTypeSupported(kPlatformTypeNSView) != kResultTrue,
            "platform types");
    require(view->canResize() == kResultTrue, "the view says it cannot be resized");

    // A host's content scale sizes the view before it is attached.
    IPlugViewContentScaleSupport* scaling = nullptr;
    require(view->queryInterface(IPlugViewContentScaleSupport::iid,
                                 reinterpret_cast<void**>(&scaling)) == kResultOk &&
                scaling,
            "no IPlugViewContentScaleSupport");
    ViewRect size;
    require(scaling->setContentScaleFactor(2) == kResultTrue &&
                view->getSize(&size) == kResultTrue && size.getWidth() == 1120,
            "at twice the size: " + std::to_string(size.getWidth()));
    require(
        scaling->setContentScaleFactor(1) == kResultTrue && view->getSize(&size) == kResultTrue &&
            size.getWidth() == 560 && size.getHeight() > 100 && size.getHeight() < 1000,
        "view size " + std::to_string(size.getWidth()) + " x " + std::to_string(size.getHeight()));
    scaling->release();
    require(view->setFrame(&resizing) == kResultTrue, "set frame");

    HWND host = host_window(size.getWidth(), size.getHeight());
    resizing.host = host;
    require(view->attached(host, kPlatformTypeHWND) == kResultOk, "attach");
    pump();
    HWND shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    require(shown != nullptr && IsWindowVisible(shown),
            "the Convolver window is not in the host's");
    // The test makes each file check itself (tick): the window's own
    // once-a-second check, dispatched by any later pump(), would be a second
    // check, so on a slow runner a changed file reloaded after one tick
    // (CI on f5fa715).
    require(KillTimer(shown, win::files_timer) != FALSE, "the file check timer");
    require(text(item(shown, win::status)) == L"No filter",
            "status " + utf8(text(item(shown, win::status))));
    // PLUG-67 (jrp's first-pass review of 0.18.27 to 0.18.34): the status
    // word's tooltip says what the status means, and follows it.
    const auto no_filter_tip = tip_text(shown, item(shown, win::status));
    require(!no_filter_tip.empty(), "the status word has no tooltip");
    require(text(item(shown, win::title)).find(L"VST3 #") != std::wstring::npos,
            "title " + utf8(text(item(shown, win::title))));
    // PLUG-110: the description's line keeps its room with no filter, so
    // the first one loaded moves the bar not at all (below).
    const RECT bar_opened = own_rect(item(shown, win::workspace_first));
    // EDGE-2 step 7: the window opens on Response (decision 24), which
    // says what will appear while no filter plays, with nothing to choose
    // there yet (PLUG-119).
    require(checked(item(shown, win::workspace_first)) &&
                text(item(shown, win::workspace_first)) == L"Response" &&
                IsWindowVisible(item(shown, win::response_plot)) &&
                !IsWindowVisible(item(shown, win::response_view)) &&
                !IsWindowVisible(item(shown, win::response_options)) &&
                !IsWindowVisible(item(shown, win::response_headline)) &&
                !IsWindowVisible(item(shown, win::output_summary)),
            "the window opens on Response");
    // PLUG-119: the box says what to do first: its words take its width, and
    // Choose File… and Try an Example stand side by side under them, in that
    // order in Tab order too. The example button lists the same filters as
    // the Choose Filter menu.
    {
        HWND choose_file = item(shown, win::problem_fix);
        HWND example = item(shown, win::problem_example);
        const RECT words = own_rect(item(shown, win::message));
        const RECT first = own_rect(choose_file), second = own_rect(example);
        require(text(item(shown, win::problem_headline)) == L"Choose a filter to start." &&
                    text(choose_file) == L"Choose File\u2026" &&
                    text(example) == L"Try an Example \u25BC" && IsWindowVisible(choose_file) &&
                    IsWindowVisible(example) && shows_last_line(item(shown, win::message)),
                "nothing loaded: " + utf8(text(item(shown, win::problem_headline))) + " | " +
                    utf8(text(item(shown, win::message))) + " | " + utf8(text(choose_file)) +
                    " | " + utf8(text(example)));
        require(first.top > words.bottom - 1 && first.top == second.top &&
                    first.right < second.left && words.right > second.right &&
                    GetNextDlgTabItem(shown, choose_file, FALSE) == example,
                "nothing loaded: the box's buttons are not in a row under its words");
        if (!picture.empty()) {
            auto file = picture;
            file.replace_filename(picture.stem().string() + "-empty" +
                                  picture.extension().string());
            keep_picture(host, file);
        }
        if (!under_wine())
            require(spoken_button(example) == L"Try an Example, menu button, closed",
                    "a screen reader hears " + utf8(spoken_button(example)));
        SetFocus(example);
        OpenMenu menu(
            [&](HWND window) {
                const auto items = GetMenuItemCount(
                    reinterpret_cast<HMENU>(SendMessageW(window, MN_GETHMENU, 0, 0)));
                const auto listed = convolver::view::try_entries(examples).size();
                require(items > 1 && static_cast<std::size_t>(items) == listed,
                        "Try an Example lists " + std::to_string(items) + " filters, not " +
                            std::to_string(listed));
            },
            {VK_ESCAPE});
        SendMessageW(example, WM_KEYDOWN, VK_RETURN, 1);
        SendMessageW(example, WM_KEYUP, VK_RETURN, static_cast<LPARAM>(0xC0000001u));
        menu.check("Return on Try an Example");
        pump();
        require(text(item(shown, win::status)) == L"No filter", "Escape chose an example");
        SetFocus(shown);
    }
    // PLUG-10, PLUG-102: Speakers, with Reset Peaks, reads the processor's
    // meters at every refresh; a plug-in the host has started has them.
    // Details is folded away meanwhile.
    show_workspace(shown, convolver::view::Workspace::speakers);
    {
        const auto summary = text(item(shown, win::output_summary));
        require(checked(item(shown, win::workspace_first + 1)) &&
                    text(item(shown, win::workspace_first + 1)) == speakers_word(shown) &&
                    text(item(shown, win::workspace_first + 2)) == L"Reverb" &&
                    text(item(shown, win::workspace_first + 3)) == L"Details" &&
                    !IsWindowVisible(item(shown, win::reference_toggle)) &&
                    IsWindowVisible(item(shown, win::clear_peaks)) &&
                    IsWindowEnabled(item(shown, win::clear_peaks)) &&
                    summary.find(L"no samples over full scale") != std::wstring::npos &&
                    text(output_part(shown, 0, win::output_select)).ends_with(L"Out 1") &&
                    IsWindowVisible(item(shown, win::output_line)) &&
                    !text(item(shown, win::output_line)).empty(),
                "Speakers: " + utf8(summary) + " | " + utf8(row_words(shown, 0)));
        click(item(shown, win::clear_peaks));
        pump();
        require(text(item(shown, win::output_summary)).find(L" in 0.0 s;") != std::wstring::npos,
                "Clear Peaks: " + utf8(text(item(shown, win::output_summary))));
    }
    HWND gain = setting(shown, 0, win::control);
    HWND gain_box = setting(shown, 0, win::value);
    HWND latency = setting(shown, 3, win::control);
    wchar_t kind[64] = {};
    GetClassNameW(gain, kind, 64);
    require(std::wstring(kind) == TRACKBAR_CLASSW && SendMessageW(latency, CB_GETCOUNT, 0, 0) == 8,
            "settings rows");
    require(text(setting(shown, 2, win::low)) == L"Dry" &&
                text(setting(shown, 2, win::high)) == L"Wet",
            "Mix's ends");
    // PLUG-50: the Gain mode list leads the Gain row (its own label is not
    // shown), with a note under the row only when the Gain box cannot say
    // what plays.
    HWND mode = setting(shown, 1, win::control);
    RECT mode_rect{}, gain_rect{};
    GetWindowRect(mode, &mode_rect);
    GetWindowRect(gain, &gain_rect);
    require(SendMessageW(mode, CB_GETCOUNT, 0, 0) == 3 &&
                SendMessageW(mode, CB_GETCURSEL, 0, 0) == 0 &&
                text(setting(shown, 1, win::value)).empty() &&
                !IsWindowVisible(setting(shown, 1, win::label)) &&
                mode_rect.right <= gain_rect.left && mode_rect.top < gain_rect.bottom &&
                gain_rect.top < mode_rect.bottom && IsWindowEnabled(gain),
            "Gain mode in the Gain row");
    // VST3-33: a screen reader reads the setting, not the trackbar's
    // position (Wine does not give values set through IAccPropServices).
    const auto reads = [&](HWND control, const std::wstring& value, const std::string& what) {
        if (under_wine())
            return;
        const auto spoken = spoken_value(control);
        require(spoken == value + L" | " + value,
                what + ": a screen reader reads " + utf8(spoken) + ", not " + utf8(value));
    };
    handler.edits.clear();
    const auto choose_gain = [&](WPARAM index) {
        SendMessageW(mode, CB_SETCURSEL, index, 0);
        SendMessageW(shown, WM_COMMAND,
                     MAKEWPARAM(win::settings + win::setting_stride + win::control, CBN_SELCHANGE),
                     reinterpret_cast<LPARAM>(mode));
    };
    choose_gain(2);
    pump();
    tick(shown, win::refresh_timer);
    require(handler.kinds(gain_mode_id) == "bpe" &&
                p.settings().gain_mode == convolver::GainMode::no_clipping &&
                text(setting(shown, 1, win::value)) ==
                    L"Each filter gets its own gain when it loads." &&
                IsWindowVisible(setting(shown, 1, win::value)) && !IsWindowEnabled(gain) &&
                !IsWindowEnabled(gain_box) && text(gain_box).empty(),
            "Gain mode choice: " + handler.kinds(gain_mode_id) + ", " +
                utf8(text(setting(shown, 1, win::value))));
    // VST3-21 (jrp's review of 0.18.14): the note is in the small type of
    // Mix's note, which its height was measured in; in the larger type it
    // was cut off.
    require(font_of(setting(shown, 1, win::value)) == font_of(item(shown, win::mix_note)) &&
                fits(setting(shown, 1, win::value)),
            "the note under the Gain row is not in the notes' small type, or is cut off");
    reads(gain, L"Each filter gets its own gain when it loads.", "Gain in No clipping");
    // The host's Manual (its generic controls, or a preset): the note goes,
    // and (PLUG-110) its slot stays, so nothing under it moves; the host's
    // No clipping brings it back.
    HWND gain_note = setting(shown, 1, win::value);
    const auto mix_top = [&] { return own_rect(setting(shown, 2, win::control)).top; };
    const LONG with_note = mix_top();
    c.setParamNormalized(gain_mode_id, 0.0);
    tick(shown, win::refresh_timer);
    require(text(gain_note).empty() && mix_top() == with_note,
            "the host's Manual moved Mix: " + utf8(text(gain_note)));
    c.setParamNormalized(gain_mode_id, 1.0);
    tick(shown, win::refresh_timer);
    require(text(gain_note) == L"Each filter gets its own gain when it loads." &&
                IsWindowVisible(gain_note) && fits(gain_note) && mix_top() == with_note,
            "the host's No clipping did not bring the note back: " + utf8(text(gain_note)));
    const auto check_delay = [&](convolver::GainMode next) {
        const auto refresh = [&] { tick(shown, win::refresh_timer); };
        const auto current = delayed_gain_report(p, c, next, refresh, [&] {
            const LONG before = mix_top();
            refresh();
            require(SendMessageW(mode, CB_GETCURSEL, 0, 0) == static_cast<LRESULT>(next) &&
                        text(gain_box) == L"\u2026" &&
                        (GetWindowLongPtrW(gain_box, GWL_STYLE) & ES_READONLY) &&
                        !IsWindowEnabled(gain) && text(gain_note).empty() && mix_top() == before,
                    "pending Gain: " + utf8(text(gain_box)) + " | " + utf8(text(gain_note)));
            reads(gain, wide(convolver::view::pending_gain_help), "pending Gain");
        });
        require(utf8(text(gain_box)) == current.gain_played &&
                    utf8(text(gain_note)) == current.gain_note && fits(gain_note),
                "Gain did not follow the matching report: " + utf8(text(gain_box)));
    };
    check_delay(convolver::GainMode::estimate); // Hide the old note until the report arrives.
    choose_gain(0);
    pump();
    require(p.settings().gain_mode == convolver::GainMode::set && IsWindowEnabled(gain) &&
                IsWindowEnabled(gain_box) && text(gain_box) == L"0",
            "Gain mode back to Manual: " + utf8(text(gain_box)));
    reads(gain, L"0 dB", "Gain back in Manual");

    // A Gain the host set shows in the window, the trackbar on Gain's taper
    // (PLUG-52: thousandths of its travel, along gain_position()).
    const auto track = [](double db) {
        return static_cast<LRESULT>(std::lround(convolver::view::gain_position(db) * 1000));
    };
    c.setParamNormalized(gain_id, normalized_gain(-6));
    tick(shown, win::refresh_timer);
    require(text(gain_box) == L"-6" && SendMessageW(gain, TBM_GETPOS, 0, 0) == track(-6),
            "Gain from the host: " + utf8(text(gain_box)));
    reads(gain, L"-6 dB", "Gain from the host");
    // A typed value, with a decimal comma: one edit.
    handler.edits.clear();
    type(gain_box, L"-3,5");
    require(handler.kinds(gain_id) == "bpe" &&
                std::abs(c.getParamNormalized(gain_id) - normalized_gain(-3.5)) < 1e-12 &&
                text(gain_box) == L"-3.5",
            "typed Gain: " + handler.kinds(gain_id) + ", " + utf8(text(gain_box)));
    reads(gain, L"-3.5 dB", "typed Gain");
    require(c.diagnostics().find("Gain: last edit -3.5 dB (OK), received none, last audio none, "
                                 "window -3.5 dB") != std::string::npos,
            "typed Gain missing from diagnostics");
    handler.edit_result = kResultFalse;
    type(gain_box, L"-6");
    require(
        text(gain_box) == L"-3.5" &&
            c.diagnostics().find("Gain: last edit -6 dB (failed), received none, last audio none, "
                                 "window -3.5 dB") != std::string::npos,
        "rejected Gain missing from diagnostics");
    handler.edit_result = kResultOk;
    // A key on the trackbar: one edit, 1% of its travel.
    handler.edits.clear();
    SetFocus(gain);
    SendMessageW(gain, WM_KEYDOWN, VK_RIGHT, 0);
    SendMessageW(gain, WM_KEYUP, VK_RIGHT, 0);
    pump();
    const double stepped =
        convolver::view::gain_at_position(static_cast<double>(track(-3.5) + 10) / 1000);
    require(handler.kinds(gain_id) == "bpe" &&
                std::abs(c.getParamNormalized(gain_id) - normalized_gain(stepped)) < 1e-9 &&
                utf8(text(gain_box)) == convolver::setting_text(stepped, -100, 24),
            "Gain from a key: " + handler.kinds(gain_id) + ", " + utf8(text(gain_box)));
    reads(gain, text(gain_box) + L" dB", "Gain from a key");
    c.setParamNormalized(mix_id, 0.5);
    tick(shown, win::refresh_timer);
    reads(setting(shown, 2, win::control), L"50% wet", "Mix from the host");
    handler.edit_result = kResultFalse;
    handler.edits.clear();
    type(setting(shown, 2, win::value), L"0");
    require(handler.kinds(mix_id) == "bpe" && text(setting(shown, 2, win::value)) == L"50" &&
                SendMessageW(setting(shown, 2, win::control), TBM_GETPOS, 0, 0) == 500,
            "rejected Mix changed the box or slider");
    handler.edit_result = kResultOk;
    // PLUG-52: Ctrl-click puts the default back, as Option-click does on
    // the Mac: one edit, and the trackbar does not take the click. PLUG-67:
    // also while a value typed in the box was not set with Return: the
    // typing is dropped, neither set first nor refused with a beep.
    for (const wchar_t* typed : {L"", L"-6", L"abc"}) {
        c.setParamNormalized(gain_id, normalized_gain(-3));
        tick(shown, win::refresh_timer);
        if (*typed) {
            SetFocus(gain_box);
            SetWindowTextW(gain_box, typed); // Not set: no Return.
            pump();
        }
        handler.edits.clear();
        SendMessageW(gain, WM_LBUTTONDOWN, MK_CONTROL, MAKELPARAM(2, 2));
        SendMessageW(gain, WM_LBUTTONUP, 0, MAKELPARAM(2, 2));
        pump();
        require(handler.kinds(gain_id) == "bpe" &&
                    std::abs(c.getParamNormalized(gain_id) - normalized_gain(0)) < 1e-12 &&
                    text(gain_box) == L"0" && SendMessageW(gain, TBM_GETPOS, 0, 0) == track(0),
                "Ctrl-click on Gain after typing \"" + utf8(typed) +
                    "\": " + handler.kinds(gain_id) + ", " + utf8(text(gain_box)));
        reads(gain, L"0 dB", "Gain after Ctrl-click");
    }
    // PLUG-68 (pre-1.0 review of 0.19.21): a plain click on the track
    // after typing in the box without Return drops the typing too: nothing
    // is set for the typed text when the trackbar takes the focus, so the
    // only edit is the click's own change, if it makes one (whether the
    // trackbar pages at once for a sent click differs between Windows
    // versions; CI's did not), and the box then shows the setting again.
    RECT channel{};
    SendMessageW(gain, TBM_GETCHANNELRECT, 0, reinterpret_cast<LPARAM>(&channel));
    const LPARAM on_track = MAKELPARAM(channel.left + 2, (channel.top + channel.bottom) / 2);
    for (const wchar_t* typed : {L"-6", L"abc"}) {
        c.setParamNormalized(gain_id, normalized_gain(-3));
        tick(shown, win::refresh_timer);
        SetFocus(gain_box);
        SetWindowTextW(gain_box, typed); // Not set: no Return.
        pump();
        handler.edits.clear();
        SendMessageW(gain, WM_LBUTTONDOWN, 0, on_track);
        SetFocus(gain); // As the trackbar does on a click.
        SendMessageW(gain, WM_LBUTTONUP, 0, on_track);
        pump();
        tick(shown, win::refresh_timer);
        const auto at = SendMessageW(gain, TBM_GETPOS, 0, 0);
        const double now = convolver::view::gain_at_position(static_cast<double>(at) / 1000);
        const auto kinds = handler.kinds(gain_id);
        require((kinds.empty() || kinds == "bpe") &&
                    std::abs(c.getParamNormalized(gain_id) - normalized_gain(-6)) > 1e-6 &&
                    (kinds.empty()
                         ? std::abs(c.getParamNormalized(gain_id) - normalized_gain(-3)) < 1e-12
                         : at < track(-3) && std::abs(c.getParamNormalized(gain_id) -
                                                      normalized_gain(now)) < 1e-9) &&
                    utf8(text(gain_box)) ==
                        convolver::setting_text(kinds.empty() ? -3.0 : now, -100, 24),
                "a click on the Gain track after typing \"" + utf8(typed) + "\": " + kinds + ", " +
                    utf8(text(gain_box)));
    }

    // A Latency choice: one edit, the processor plays it at once (VST3-16),
    // the host is asked to restart, and the row shows the time it adds.
    handler.edits.clear();
    SendMessageW(latency, CB_SETCURSEL, 5, 0);
    SendMessageW(shown, WM_COMMAND,
                 MAKEWPARAM(win::settings + 3 * win::setting_stride + win::control, CBN_SELCHANGE),
                 reinterpret_cast<LPARAM>(latency));
    pump();
    require(handler.kinds(latency_id) == "bpe" && p.settings().latency == 1024 &&
                p.getLatencySamples() == 1024 && handler.latency_restarts() == 1,
            "Latency choice: " + handler.kinds(latency_id));
    require(text(setting(shown, 3, win::value)) == L"Adds 21.3 ms",
            "Latency note " + utf8(text(setting(shown, 3, win::value))));
    // In the open list, the items the arrow keys pass are not choices (each
    // would rebuild the engine), and Escape puts the list back.
    handler.edits.clear();
    SendMessageW(latency, CB_SHOWDROPDOWN, TRUE, 0);
    require(SendMessageW(latency, CB_GETDROPPEDSTATE, 0, 0) != FALSE, "the Latency list opens");
    SendMessageW(latency, CB_SETCURSEL, 4, 0);
    const WPARAM latency_id_code =
        MAKEWPARAM(win::settings + 3 * win::setting_stride + win::control, 0);
    SendMessageW(shown, WM_COMMAND, latency_id_code | (CBN_SELCHANGE << 16),
                 reinterpret_cast<LPARAM>(latency));
    require(handler.edits.empty() && p.settings().latency == 1024,
            "an item passed in the open Latency list was chosen: " + handler.kinds(latency_id));
    SendMessageW(shown, WM_COMMAND, latency_id_code | (CBN_SELENDCANCEL << 16),
                 reinterpret_cast<LPARAM>(latency));
    require(SendMessageW(latency, CB_GETCURSEL, 0, 0) == 5,
            "Escape did not put the Latency list back");
    SendMessageW(latency, CB_SHOWDROPDOWN, FALSE, 0);
    pump();
    require(handler.edits.empty() && p.settings().latency == 1024,
            "closing the Latency list changed it: " + handler.kinds(latency_id));

    // Bypass: a click is one edit, and the host's own bypass shows.
    HWND bypass = item(shown, win::bypass);
    require(IsWindowVisible(bypass) && !checked(bypass) && text(bypass) == L"Bypass",
            "Bypass checkbox");
    handler.edit_result = kResultFalse;
    handler.edits.clear();
    click(bypass);
    require(!checked(bypass) && handler.kinds(bypass_id) == "bpe" &&
                c.diagnostics().find("Bypass: last edit on (failed)") != std::string::npos,
            "rejected Bypass click");
    handler.edit_result = kResultOk;
    handler.edits.clear();
    click(bypass);
    require(handler.kinds(bypass_id) == "bpe" && c.getParamNormalized(bypass_id) == 1.0 &&
                checked(bypass),
            "Bypass click edits: " + handler.kinds(bypass_id));
    require(c.diagnostics().find("Bypass: last edit on (OK), received none, last audio none") !=
                std::string::npos,
            "Bypass click missing from diagnostics");
    c.setParamNormalized(bypass_id, 0.0);
    tick(shown, win::refresh_timer);
    require(!checked(bypass), "Bypass from the host");

    // A file dropped on the window loads and marks the project changed.
    const auto folder = fs::temp_directory_path() /
                        ("convolver-vst3-editor-" + std::to_string(std::random_device{}()));
    fs::create_directories(folder);
    const auto file = folder / "room.wav";
    write_impulse_wav(file, 48000, 1, 8);
    drop(shown, file);
    require(handler.dirty == 1, "dropped file not loaded");
    require(text(item(shown, win::status)) == L"Active" &&
                text(item(shown, win::filter_name)) == L"room.wav" &&
                IsWindowVisible(item(shown, win::description)) &&
                text(item(shown, win::description)).find(L" long") != std::wstring::npos,
            "after loading: " + utf8(text(item(shown, win::status))) + ", " +
                utf8(text(item(shown, win::filter_name))) + ", " +
                utf8(text(item(shown, win::description))));
    require(same_rect(own_rect(item(shown, win::workspace_first)), bar_opened),
            "the first filter moved the bar");
    require(convolver::recent_files().size() == 1, "not in the recent files");
    // EDGE-2 step 7: Response shows the dropped filter's analysis, which
    // runs on its own thread: its plot and the finding about the selected
    // speaker; Routing puts a table in the plot's place.
    show_and_wait_for_response(shown);
    {
        const auto headline = text(item(shown, win::response_headline));
        require(checked(item(shown, win::workspace_first)) &&
                    IsWindowVisible(item(shown, win::response_plot)) &&
                    IsWindowVisible(item(shown, win::response_caption)) && // At Mix 50 %.
                    headline.find(L": ") != std::wstring::npos &&
                    !IsWindowVisible(item(shown, win::output_summary)),
                "Response after the analysis: " + utf8(headline) + " | " +
                    utf8(text(item(shown, win::response_caption))));
        HWND views = item(shown, win::response_view);
        select_response_view(shown, views, 4); // Routing.
        HWND table = item(shown, win::response_routing);
        require(IsWindowVisible(table) && !IsWindowVisible(item(shown, win::response_plot)) &&
                    SendMessageW(table, LVM_GETITEMCOUNT, 0, 0) > 0,
                "the Routing table");
        select_response_view(shown, views, 1); // Frequency again.
        require(IsWindowVisible(item(shown, win::response_plot)), "Frequency again");
        // PLUG-111: Plot options is a button that drops a menu; its
        // commands come as WM_COMMAND, as the menu sends them.
        HWND options = item(shown, win::response_options);
        require(IsWindowVisible(options) &&
                    (GetWindowLongW(options, GWL_STYLE) & BS_TYPEMASK) == BS_PUSHBUTTON,
                "Plot options' button");
        const auto plot_command = [&](int id) {
            SendMessageW(shown, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), 0);
        };
        // A smoothing chosen there is named with the finding.
        plot_command(win::plot_smoothing_first + 3);
        require(finding(shown).find(L"1/3-octave smoothing") != std::wstring::npos,
                "Smoothing: " + utf8(finding(shown)));
        plot_command(win::plot_smoothing_first + 2);
        // PLUG-110: Show Cursor moves neither Plot options nor the plot: the
        // readout's line keeps its room while it is hidden.
        const RECT options_then = own_rect(options);
        const RECT plot_then = own_rect(item(shown, win::response_plot));
        for (const bool on : {true, false}) {
            plot_command(win::plot_cursor);
            require((IsWindowVisible(item(shown, win::response_cursor)) != FALSE) == on &&
                        same_rect(own_rect(options), options_then) &&
                        same_rect(own_rect(item(shown, win::response_plot)), plot_then),
                    on ? "Show Cursor, or it moved Plot options or the plot"
                       : "Show Cursor off, or it moved Plot options or the plot");
        }
        // PLUG-118: Copy Data's answer shows beside Plot options; the button
        // keeps its title and its place.
        HWND response_copied = item(shown, win::response_copied);
        plot_command(win::plot_copy);
        require(
            IsWindowVisible(response_copied) &&
                (text(response_copied) == L"Copied" || text(response_copied) == L"Copy failed") &&
                text(options) == L"Plot options \u25BC" &&
                same_rect(own_rect(options), options_then),
            "Copy Data: label '" + utf8(text(response_copied)) + "', button '" +
                utf8(text(options)) + "'");
        tick(shown, win::data_copied_timer);
        require(!IsWindowVisible(response_copied) && text(response_copied).empty() &&
                    text(options) == L"Plot options \u25BC",
                "Copy Data's answer stayed");
        // PLUG-76, PLUG-119: Mix and Bypass bring the caption, whose room the
        // plot gives, and move nothing under it.
        const auto mix_before = c.getParamNormalized(mix_id);
        for (const int view_index : {1, 0}) {
            select_response_view(shown, views, static_cast<WPARAM>(view_index));
            tick(shown, win::refresh_timer);
            const RECT steady = own_rect(shown);
            const RECT headline_at = own_rect(item(shown, win::response_headline));
            const auto caption = text(item(shown, win::response_caption));
            const auto plot_high = [&] {
                const RECT plot = own_rect(item(shown, win::response_plot));
                return plot.bottom - plot.top;
            };
            const LONG with_caption = plot_high();
            for (const auto& [mix, bypassed] :
                 {std::pair{0.5, 0.0}, std::pair{0.5, 1.0}, std::pair{1.0, 0.0},
                  std::pair{1.0, 1.0}, std::pair{0.01, 0.0}, std::pair{mix_before, 0.0}}) {
                c.setParamNormalized(mix_id, mix);
                c.setParamNormalized(bypass_id, bypassed);
                tick(shown, win::refresh_timer);
                const RECT now = own_rect(shown);
                const RECT headline_now = own_rect(item(shown, win::response_headline));
                require(now.bottom - now.top == steady.bottom - steady.top &&
                            headline_now.top == headline_at.top,
                        "Mix " + std::to_string(mix) + ", Bypass " + std::to_string(bypassed) +
                            " moved Response: " + utf8(text(item(shown, win::response_caption))) +
                            " (was " + utf8(caption) + ")");
                const bool heard = mix < 1 || bypassed > 0;
                require((IsWindowVisible(item(shown, win::response_caption)) != FALSE) == heard &&
                            (heard ? plot_high() == with_caption : plot_high() > with_caption),
                        "Mix " + std::to_string(mix) + ", Bypass " + std::to_string(bypassed) +
                            ": the caption '" + utf8(text(item(shown, win::response_caption))) +
                            "', the plot " + std::to_string(plot_high()) + " high, was " +
                            std::to_string(with_caption));
            }
        }
        select_response_view(shown, views, 1);
    }
    show_workspace(shown, convolver::view::Workspace::speakers);
    const auto manual = c.getParamNormalized(gain_id);
    choose_gain(1);
    const auto calculated = c.report();
    require(calculated && !calculated->gain_played.empty() &&
                utf8(text(gain_box)) == calculated->gain_played && IsWindowEnabled(gain_box) &&
                (GetWindowLongPtrW(gain_box, GWL_STYLE) & ES_READONLY) && !IsWindowEnabled(gain),
            "automatic gain must be readable, current and read-only before the timer");
    choose_gain(0);
    // PLUG-119: Manual starts from the gain that played.
    require(!(GetWindowLongPtrW(gain_box, GWL_STYLE) & ES_READONLY) &&
                std::abs(gain_db(c.getParamNormalized(gain_id)) - *calculated->gain_played_db) <
                    1e-4 &&
                IsWindowEnabled(gain) && text(gain_note).starts_with(L"Taken from Auto."),
            "Manual must make the gain editable at the calculated one immediately: " +
                utf8(text(gain_box)) + ", " + utf8(text(gain_note)));
    c.setParamNormalized(gain_id, manual);

    // Reconnecting adopts the processor's values. This test host recorded
    // the earlier Gain and Mix edits without sending them in an audio block.
    const auto saved_gain = c.getParamNormalized(gain_id);
    const auto saved_mix = c.getParamNormalized(mix_id);
    choose_gain(1);
    check_delay(convolver::GainMode::no_clipping); // Hide Estimated's number this time.
    choose_gain(0);
    c.setParamNormalized(gain_id, saved_gain);
    c.setParamNormalized(mix_id, saved_mix);

    const auto active_tip = tip_text(shown, item(shown, win::status));
    require(!active_tip.empty() && active_tip != no_filter_tip,
            "the status word's tooltip did not follow the status: " + utf8(active_tip));
    // PLUG-73: as on macOS, the name's tooltip has all of it, the
    // description's gives the taps, and each Audio fact's label and value
    // give its help.
    for (HWND tool : {gain, latency, item(shown, win::diagnostics)})
        require(!tip_text(shown, tool).empty(), "missing setting or Copy Diagnostics tooltip");
    const auto length_tip = tip_text(shown, item(shown, win::description));
    const auto fact_tip = tip_text(shown, item(shown, win::audio_rows));
    require(tip_text(shown, item(shown, win::filter_name)) == L"room.wav" &&
                length_tip.find(L"taps") != std::wstring::npos && !fact_tip.empty() &&
                tip_text(shown, item(shown, win::audio_rows + 1)) == fact_tip,
            "tooltips with a filter: name " + utf8(tip_text(shown, item(shown, win::filter_name))) +
                ", length " + utf8(length_tip) + ", first Audio fact " + utf8(fact_tip));

    // PERF-33: a refresh with the report unchanged sets no control the
    // report fills (text put in the title and Status stays), and one with
    // a changed report shows it. The window already skipped equal content
    // before PERF-33, so this guards against a regression. Nothing plays
    // here, so nothing in the report changes between the refreshes.
    SetWindowTextW(item(shown, win::title), L"kept");
    SetWindowTextW(item(shown, win::status), L"kept");
    tick(shown, win::refresh_timer);
    require(text(item(shown, win::title)) == L"kept" && text(item(shown, win::status)) == L"kept",
            "an unchanged report was shown again: " + utf8(text(item(shown, win::status))));
    c.setParamNormalized(bypass_id, 1.0);
    tick(shown, win::refresh_timer);
    require(text(item(shown, win::status)) == L"Bypassed" &&
                text(item(shown, win::title)).find(L"VST3 #") != std::wstring::npos,
            "a changed report was not shown: " + utf8(text(item(shown, win::title))) + ", " +
                utf8(text(item(shown, win::status))));
    c.setParamNormalized(bypass_id, 0.0);
    tick(shown, win::refresh_timer);
    require(text(item(shown, win::status)) == L"Active",
            "after bypass: " + utf8(text(item(shown, win::status))));

    // PLUG-102 (jrp's review of #675): a meter refresh changes only
    // Speakers' words. The window keeps its size and place, and samples over
    // full scale show in Speakers and on its button in the bar, moving
    // nothing; Clear Peaks puts it back.
    {
        HWND row = output_part(shown, 0, win::output_select);
        HWND speakers = item(shown, win::workspace_first + 1);
        play(p, 0.25f, 3);
        tick(shown, win::refresh_timer);
        const RECT steady = own_rect(shown);
        const auto quiet = row_words(shown, 0);
        const RECT at = own_rect(row);
        require(quiet.find(L"dBFS now") != std::wstring::npos,
                "Speakers while playing: " + utf8(quiet));
        SetFocus(row);
        play(p, 0.5f, 3);
        tick(shown, win::refresh_timer);
        require(row_words(shown, 0) != quiet && GetFocus() == row && same_rect(own_rect(row), at) &&
                    same_rect(own_rect(shown), steady),
                "a meter refresh moved the row or its focus: " + utf8(row_words(shown, 0)));
        SetFocus(shown);
        play(p, 4.f, 3);
        tick(shown, win::refresh_timer);
        require(text(item(shown, win::output_summary)).find(L"\u26A0 ") == 0 &&
                    text(item(shown, win::output_line)).find(L"The input is over full scale") !=
                        std::wstring::npos &&
                    text(speakers).find(L"\u26A0 ") == 0 && !tip_text(shown, speakers).empty() &&
                    same_rect(own_rect(shown), steady),
                "clipping: " + utf8(text(item(shown, win::output_summary))));
        show_workspace(shown, convolver::view::Workspace::details);
        play(p, 4.f, 3);
        tick(shown, win::refresh_timer);
        require(text(speakers).find(L"\u26A0 ") == 0, "clipping not shown from Details");
        show_workspace(shown, convolver::view::Workspace::speakers);
        require(same_rect(own_rect(shown), steady), "Speakers came back at another size");
        click(item(shown, win::clear_peaks));
        tick(shown, win::refresh_timer);
        require(text(item(shown, win::output_summary)).find(L"\u26A0") == std::wstring::npos &&
                    text(speakers) == speakers_word(shown) &&
                    text(item(shown, win::output_line)).find(L"\u26A0") == std::wstring::npos,
                "after Clear Peaks: " + utf8(text(item(shown, win::output_summary))));
        SetFocus(shown);
    }

    // PLUG-50: the Choose Filter menu's Reload reads it again; a change to
    // the file reloads it once the change has settled for one check; with
    // Auto-Reload While Window Is Open unticked it does not. The window takes
    // the menu's commands as WM_COMMAND, so the menu need not open.
    const auto menu = [&](int command) {
        SendMessageW(shown, WM_COMMAND, MAKEWPARAM(command, 0), 0);
        pump();
    };
    menu(win::menu_reload);
    require(handler.dirty == 2, "Reload did not load the file again");
    const auto now = fs::file_time_type::clock::now();
    fs::last_write_time(file, now + std::chrono::minutes(1));
    tick(shown, win::files_timer);
    require(handler.dirty == 2, "reloaded before the change settled");
    for (int i = 0; i < 500 && handler.dirty == 2; ++i) {
        Sleep(2);
        tick(shown, win::files_timer);
    }
    require(handler.dirty == 3, "a changed file was not reloaded");
    tick(shown, win::files_timer);
    require(handler.dirty == 3, "reloaded again without a change");
    menu(win::menu_watch); // Off.
    fs::last_write_time(file, now + std::chrono::minutes(2));
    tick(shown, win::files_timer);
    tick(shown, win::files_timer);
    require(handler.dirty == 3, "reloaded with the automatic reload unticked");
    menu(win::menu_watch); // On again: the change made while off is not reloaded.
    tick(shown, win::files_timer);
    tick(shown, win::files_timer);
    require(handler.dirty == 3, "reloaded a change made while the automatic reload was unticked");
    // PLUG-96, as the macOS test checks (ROBUST-22): a fresh view reads the
    // playing filter for sizing before the host attaches it, and its first
    // check still sees an edit made since the file was loaded.
    {
        // Loaded again first, so the only edit since the load is the one
        // made between sizing and attachment.
        const int reloaded = handler.dirty;
        menu(win::menu_reload);
        require(handler.dirty == reloaded + 1, "Reload before the second view");
        IPlugView* second = c.createView(ViewType::kEditor);
        ViewRect second_size;
        require(second && second->getSize(&second_size) == kResultTrue, "size the second view");
        fs::last_write_time(file, now + std::chrono::minutes(3));
        HWND second_host = host_window(second_size.getWidth(), second_size.getHeight());
        require(second->attached(second_host, kPlatformTypeHWND) == kResultOk,
                "attach the second view");
        pump();
        HWND opened = FindWindowExW(second_host, nullptr, win::window_class, nullptr);
        require(opened != nullptr && KillTimer(opened, win::files_timer) != FALSE,
                "the second view's file check timer");
        const int before = handler.dirty;
        tick(opened, win::files_timer);
        require(handler.dirty == before, "the second view reloaded before the edit settled");
        for (int i = 0; i < 500 && handler.dirty == before; ++i) {
            Sleep(2);
            tick(opened, win::files_timer);
        }
        tick(opened, win::files_timer);
        require(handler.dirty == before + 1,
                "lost or repeated an edit between sizing and first attachment: " +
                    std::to_string(handler.dirty - before) + " reloads");
        require(second->removed() == kResultOk, "remove the second view");
        second->release();
        DestroyWindow(second_host);
    }
    // A recent file from the menu loads it.
    const int before_recent = handler.dirty;
    menu(win::menu_recent_first);
    require(handler.dirty == before_recent + 1, "the recent file did not load");

    // Copy Diagnostics, in Details, puts the report and the log lines on
    // the clipboard. PLUG-118: the button keeps its title, accessible name and
    // place; confirmation shows beside it and Narrator hears it.
    show_workspace(shown, convolver::view::Workspace::details);
    HWND diagnostics = item(shown, win::diagnostics);
    HWND diagnostics_copied = item(shown, win::diagnostics_copied);
    require(IsWindowVisible(diagnostics) && !IsWindowVisible(item(shown, win::outputs_list)),
            "Details does not show Copy Diagnostics, or shows Speakers");
    const RECT diagnostics_then = own_rect(diagnostics);
    {
        std::optional<Heard> copied_heard;
        if (!under_wine()) {
            copied_heard.emplace(host);
            require(copied_heard->listening(),
                    "Copy Diagnostics: could not listen for notifications: " +
                        copied_heard->problem());
        }
        click(diagnostics);
        require(clipboard().find(L"Recent Convolver log lines for VST3 #") != std::wstring::npos,
                "diagnostics: " + utf8(clipboard().substr(0, 200)));
        require(text(diagnostics) == L"Copy Diagnostics" &&
                    same_rect(own_rect(diagnostics), diagnostics_then) &&
                    IsWindowVisible(diagnostics_copied) && text(diagnostics_copied) == L"Copied",
                "Copy Diagnostics: button '" + utf8(text(diagnostics)) + "', label '" +
                    utf8(text(diagnostics_copied)) + "'");
        if (!under_wine()) {
            require(spoken_name(diagnostics) == L"Copy Diagnostics",
                    "Copy Diagnostics spoken name: " + utf8(spoken_name(diagnostics)));
        }
        if (copied_heard) {
            Heard::wait_for_words([&] { return !copied_heard->said().empty(); });
            const auto said = copied_heard->said();
            require(said.size() == 1 && said.front() == L"Diagnostics copied",
                    "Copy Diagnostics announcement: " + std::to_string(said.size()) +
                        (said.empty() ? "" : ": " + utf8(said.front())));
        }
    }
    tick(shown, win::copied_timer);
    require(!IsWindowVisible(diagnostics_copied) && text(diagnostics_copied).empty() &&
                text(diagnostics) == L"Copy Diagnostics",
            "Copied stays");

    // PLUG-118: the problem box's Copy Diagnostics fix button keeps its title,
    // accessible name and place, shows Copied below it with the problem box
    // tint, announces it to Narrator, and mutually excludes Details' Copied.
    {
        SendMessageW(shown, win::test_copy_fix, 1, 0);
        HWND fix = item(shown, win::problem_fix);
        HWND fix_copied = item(shown, win::problem_fix_copied);
        require(IsWindowVisible(fix) && text(fix) == L"Copy Diagnostics" &&
                    !IsWindowVisible(fix_copied),
                "problem_fix copy setup: '" + utf8(text(fix)) + "'");
        const RECT fix_then = own_rect(fix);
        {
            std::optional<Heard> fix_heard;
            if (!under_wine()) {
                fix_heard.emplace(host);
                require(fix_heard->listening(),
                        "problem_fix Copy Diagnostics: could not listen for notifications: " +
                            fix_heard->problem());
            }
            click(fix);
            require(text(fix) == L"Copy Diagnostics" && same_rect(own_rect(fix), fix_then) &&
                        IsWindowVisible(fix_copied) && text(fix_copied) == L"Copied",
                    "problem_fix Copy Diagnostics: button '" + utf8(text(fix)) + "', label '" +
                        utf8(text(fix_copied)) + "'");
            if (!under_wine()) {
                require(spoken_name(fix) == L"Copy Diagnostics",
                        "problem_fix Copy Diagnostics spoken name: " + utf8(spoken_name(fix)));
            }
            if (fix_heard) {
                Heard::wait_for_words([&] { return !fix_heard->said().empty(); });
                const auto said = fix_heard->said();
                require(
                    said.size() == 1 && said.front() == L"Diagnostics copied",
                    "problem_fix Copy Diagnostics announcement: " + std::to_string(said.size()) +
                        (said.empty() ? "" : ": " + utf8(said.front())));
            }
        }
        HIGHCONTRASTW hc{};
        hc.cbSize = sizeof hc;
        const bool hc_on = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof hc, &hc, 0) &&
                           (hc.dwFlags & HCF_HIGHCONTRASTON);
        if (!hc_on) {
            HDC msg_dc = GetDC(item(shown, win::message));
            SendMessageW(shown, WM_CTLCOLORSTATIC, reinterpret_cast<WPARAM>(msg_dc),
                         reinterpret_cast<LPARAM>(item(shown, win::message)));
            const COLORREF box_bg = GetBkColor(msg_dc);
            ReleaseDC(item(shown, win::message), msg_dc);
            HDC fix_dc = GetDC(fix_copied);
            SendMessageW(shown, WM_CTLCOLORSTATIC, reinterpret_cast<WPARAM>(fix_dc),
                         reinterpret_cast<LPARAM>(fix_copied));
            const COLORREF copied_bg = GetBkColor(fix_dc);
            ReleaseDC(fix_copied, fix_dc);
            require(copied_bg == box_bg && copied_bg != GetSysColor(COLOR_WINDOW),
                    "problem_fix_copied did not paint with the problem box tint");
        }
        // Pressing Details' Copy Diagnostics clears problem_fix_copied and vice
        // versa. The clipboard is held for a moment first, as another program
        // can hold it: the copy waits.
        std::atomic<int> taken = 0;
        std::thread holder([&] {
            taken = OpenClipboard(nullptr) ? 1 : -1;
            Sleep(100);
            if (taken == 1)
                CloseClipboard();
        });
        while (!taken)
            Sleep(1);
        click(diagnostics);
        holder.join();
        require(IsWindowVisible(diagnostics_copied) && text(diagnostics_copied) == L"Copied" &&
                    !IsWindowVisible(fix_copied) && text(fix_copied).empty(),
                "Details Copy Diagnostics did not clear problem_fix_copied: it says '" +
                    utf8(text(diagnostics_copied)) + "', the other '" + utf8(text(fix_copied)) +
                    "'");
        click(fix);
        require(IsWindowVisible(fix_copied) && text(fix_copied) == L"Copied" &&
                    !IsWindowVisible(diagnostics_copied) && text(diagnostics_copied).empty(),
                "problem_fix Copy Diagnostics did not clear diagnostics_copied: it says '" +
                    utf8(text(fix_copied)) + "', the other '" + utf8(text(diagnostics_copied)) +
                    "'");
        tick(shown, win::copied_timer);
        require(!IsWindowVisible(fix_copied) && text(fix_copied).empty() &&
                    !IsWindowVisible(diagnostics_copied) && text(diagnostics_copied).empty(),
                "copied_timer did not clear problem_fix_copied");
        SendMessageW(shown, win::test_copy_fix, 0, 0);
    }

    // What a screen reader reads, through UI Automation. Wine (where a
    // Linux session can run this test) does not give the names a window
    // sets through IAccPropServices, so it skips this part there.
    const auto bar_word = speakers_word(shown);
    for (const auto& [control, name] :
         {std::pair{gain, L"Gain"}, std::pair{gain_box, L"Gain (dB)"},
          std::pair{latency, L"Latency"}, std::pair{item(shown, win::choose), L"Choose Filter"},
          std::pair{item(shown, win::bypass), L"Bypass"},
          std::pair{item(shown, win::workspace_first + 1), bar_word.c_str()},
          std::pair{item(shown, win::outputs_list), L"Speakers"}}) {
        if (under_wine())
            break;
        const auto spoken = spoken_name(control);
        require(spoken == name, "UI Automation name " + utf8(spoken) + ", not " + utf8(name));
    }

    // Tab moves from control to control, in reading order: Choose Filter,
    // Previous and Next (EDGE-19), Bypass; the Gain row's Gain mode list, its
    // trackbar and its box.
    SetFocus(item(shown, win::choose));
    for (const int id : {win::previous_step, win::next_step, win::bypass}) {
        SendMessageW(GetFocus(), WM_KEYDOWN, VK_TAB, 0);
        require(GetFocus() == item(shown, id), "Tab from Choose Filter to " + std::to_string(id));
    }
    SetFocus(mode);
    SendMessageW(mode, WM_KEYDOWN, VK_TAB, 0);
    require(GetFocus() == gain, "Tab from Gain mode");
    SendMessageW(gain, WM_KEYDOWN, VK_TAB, 0);
    require(GetFocus() == gain_box, "Tab from the Gain trackbar");
    // ROBUST-12: a command sent with no control leaves the focus where it
    // is; a click on a label that takes the mouse (PLUG-73: the filter's
    // name) moves it to the window, which ends typing in a box.
    SendMessageW(shown, WM_COMMAND, MAKEWPARAM(win::audio_heading, 0), 0);
    pump();
    require(GetFocus() == gain_box, "a command sent with no control moved the focus");
    SendMessageW(shown, WM_COMMAND, MAKEWPARAM(win::filter_name, STN_CLICKED),
                 reinterpret_cast<LPARAM>(item(shown, win::filter_name)));
    pump();
    require(GetFocus() == shown, "a click on the filter's name did not end typing in a box");
    // Response's words too (PLUG-127).
    for (const int id : {win::response_headline, win::response_caption}) {
        SetFocus(gain_box);
        SendMessageW(shown, WM_COMMAND, MAKEWPARAM(id, STN_CLICKED),
                     reinterpret_cast<LPARAM>(item(shown, id)));
        pump();
        require(GetFocus() == shown,
                "a click on Response's words did not end typing in a box: " + std::to_string(id));
    }

    SendMessageW(shown, WM_KEYDOWN, VK_TAB, 0);
    require(GetFocus() == GetNextDlgTabItem(shown, nullptr, FALSE), "Tab from the background");
    // PLUG-110: Technical details are whole, with no scroll bar of their
    // own: the workspace scrolls as one.
    require(!(GetWindowLongW(item(shown, win::reference), GWL_STYLE) & WS_VSCROLL),
            "Technical details scroll on their own");

    // Showing the file, software and log lines (in Details) never changes
    // the window's size or asks the host for another; the workspace
    // scrolls, its scroll bar in sight (PLUG-109), and nothing outside it
    // moves.
    show_workspace(shown, convolver::view::Workspace::details);
    frame.asked.clear();
    HWND workspace = item(shown, win::workspace_pane);
    HWND body = item(shown, win::body_pane);
    const RECT window_before = own_rect(shown);
    const RECT gain_before = own_rect(setting(shown, 0, win::control));
    const RECT bypass_before = own_rect(item(shown, win::bypass));
    const auto workspace_text = [&] {
        const auto info = scroll_of(workspace);
        return "workspace " + std::to_string(info.nMax + 1) + " in " + std::to_string(info.nPage) +
               " at " + std::to_string(info.nPos);
    };
    click(item(shown, win::reference_toggle));
    require(
        IsWindowVisible(item(shown, win::reference)) && frame.asked.empty() &&
            same_rect(own_rect(shown), window_before) &&
            same_rect(own_rect(setting(shown, 0, win::control)), gain_before) &&
            same_rect(own_rect(item(shown, win::bypass)), bypass_before) && !scrolls(body),
        "Technical details moved the window: " + std::to_string(frame.asked.size()) +
            " resize requests, window " +
            (same_rect(own_rect(shown), window_before) ? "kept" : "moved") + ", Gain " +
            (same_rect(own_rect(setting(shown, 0, win::control)), gain_before) ? "kept" : "moved") +
            ", Bypass " +
            (same_rect(own_rect(item(shown, win::bypass)), bypass_before) ? "kept" : "moved") +
            ", " + workspace_text() + ", details " +
            (IsWindowVisible(item(shown, win::reference)) ? "shown" : "hidden") +
            (scrolls(body) ? ", the body scrolls" : ""));
    {
        // Technical details are as tall as the lines the box shows, with no
        // empty line under them (a long path once measured a line too many).
        HWND box = item(shown, win::reference);
        const HDC dc = GetDC(box);
        const auto old =
            SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(box, WM_GETFONT, 0, 0)));
        TEXTMETRICW metrics{};
        GetTextMetricsW(dc, &metrics);
        SelectObject(dc, old);
        ReleaseDC(box, dc);
        // The last line with text: where its last character is drawn.
        const auto last = text(box).find_last_not_of(L"\r\n");
        require(last != std::wstring::npos, "Technical details are empty");
        const auto at = SendMessageW(box, EM_POSFROMCHAR, last, 0);
        const int text_bottom = static_cast<short>(HIWORD(at)) + metrics.tmHeight;
        RECT client{};
        GetClientRect(box, &client);
        const int spare = client.bottom - text_bottom;
        require(spare >= 0 && spare < metrics.tmHeight,
                "Technical details' last line ends at " + std::to_string(text_bottom) +
                    " in a box " + std::to_string(client.bottom) + " high, with lines of " +
                    std::to_string(metrics.tmHeight));
    }
    // A host size a little above the least height, so Details is longer
    // than the workspace whatever the runner's fonts: it scrolls, with its
    // scroll bar in sight (PLUG-109).
    ViewRect least_size(0, 0, window_before.right - window_before.left, 10);
    require(view->checkSizeConstraint(&least_size) == kResultTrue, "the least height");
    ViewRect shorter(0, 0, least_size.getWidth(), least_size.getHeight() + 20);
    require(view->onSize(&shorter) == kResultTrue && scrolls(workspace) && !scrolls(body),
            "Technical details in a short window: " + workspace_text());
    // Scrolling moves the workspace's sheet, as the Mac's scroll view
    // moves its document: each control keeps its place in the sheet and
    // moves on screen by just the scroll, and nothing outside it moves.
    HWND sheet = item(shown, win::workspace_sheet);
    HWND toggle = item(shown, win::reference_toggle);
    require(GetParent(sheet) == workspace && GetParent(toggle) == sheet &&
                GetParent(workspace) == item(shown, win::body_sheet),
            "the workspace's controls are not in its sheet");
    const auto in_sheet = [&](HWND control) {
        RECT r = own_rect(control);
        MapWindowPoints(nullptr, sheet, reinterpret_cast<POINT*>(&r), 2);
        return r;
    };
    const RECT toggle_in_sheet = in_sheet(toggle);
    const RECT toggle_before = own_rect(toggle);
    const RECT gain_now = own_rect(setting(shown, 0, win::control));
    const int from = scroll_of(workspace).nPos;
    // Scrolled to the end, then Details shown again from elsewhere: each
    // workspace keeps its place.
    SendMessageW(workspace, WM_VSCROLL, SB_BOTTOM, 0);
    pump();
    const int place = scroll_of(workspace).nPos;
    require(place > 0, "the workspace did not scroll: " + std::to_string(place));
    require(same_rect(in_sheet(toggle), toggle_in_sheet) &&
                own_rect(toggle).top == toggle_before.top - (place - from) &&
                same_rect(own_rect(setting(shown, 0, win::control)), gain_now),
            "scrolling did more than move the sheet: the toggle at " +
                std::to_string(own_rect(toggle).top) + ", was " +
                std::to_string(toggle_before.top) + ", scrolled " + std::to_string(place - from));
    show_workspace(shown, convolver::view::Workspace::speakers);
    require(scroll_of(workspace).nPos == 0, "Speakers did not open at its own top");
    show_workspace(shown, convolver::view::Workspace::details);
    require(scroll_of(workspace).nPos == place,
            "Details lost its place: " + std::to_string(scroll_of(workspace).nPos));
    // A control out of sight that takes the focus (Tab) comes into view.
    // The toggle can still hold the focus from its click above (a click on
    // a workspace button gives it back), and a control that already has it
    // gets no WM_SETFOCUS: move the focus away first, as Tab would.
    if (!in_view(item(shown, win::reference_toggle), workspace)) {
        SetFocus(shown);
        pump();
        SetFocus(item(shown, win::reference_toggle));
        pump();
        require(GetFocus() == item(shown, win::reference_toggle) &&
                    in_view(item(shown, win::reference_toggle), workspace),
                "the focused control is out of sight");
    }
    // A click in Technical details, its top out of sight, scrolls nothing
    // under the pointer (only a focus from the keyboard brings a control
    // into view).
    HWND reference = item(shown, win::reference);
    SetFocus(item(shown, win::bypass));
    SendMessageW(workspace, WM_VSCROLL, SB_BOTTOM, 0);
    pump();
    {
        RECT box{}, room{};
        GetWindowRect(reference, &box);
        MapWindowPoints(nullptr, workspace, reinterpret_cast<POINT*>(&box), 2);
        GetClientRect(workspace, &room);
        if (box.top < 0 && box.bottom > room.bottom / 2) {
            const int at = scroll_of(workspace).nPos;
            POINT inside{12, room.bottom - 8};
            MapWindowPoints(workspace, reference, &inside, 1);
            SendMessageW(reference, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(inside.x, inside.y));
            SendMessageW(reference, WM_LBUTTONUP, 0, MAKELPARAM(inside.x, inside.y));
            pump();
            require(GetFocus() == reference && scroll_of(workspace).nPos == at,
                    "a click scrolled the workspace from " + std::to_string(at) + " to " +
                        std::to_string(scroll_of(workspace).nPos));
        }
    }
    // A click on the bar, whose button takes the focus as the mouse goes
    // down, gives each workspace the control it had focused, at its place.
    SetFocus(reference);
    SendMessageW(workspace, WM_VSCROLL, SB_BOTTOM, 0);
    pump();
    {
        const auto press = [&](convolver::view::Workspace w) {
            HWND button = workspace_button(shown, w);
            RECT r{};
            GetClientRect(button, &r);
            const LPARAM middle = MAKELPARAM(r.right / 2, r.bottom / 2);
            SendMessageW(button, WM_LBUTTONDOWN, MK_LBUTTON, middle);
            const bool took = GetFocus() == button;
            SendMessageW(button, WM_LBUTTONUP, 0, middle);
            pump();
            return took;
        };
        const int at = scroll_of(workspace).nPos;
        require(press(convolver::view::Workspace::speakers) && !IsWindowVisible(reference) &&
                    !IsChild(workspace, GetFocus()),
                "a click on Speakers");
        require(press(convolver::view::Workspace::details) && GetFocus() == reference &&
                    scroll_of(workspace).nPos == at,
                "Details did not get its focus back at " + std::to_string(at) + ": " +
                    std::to_string(scroll_of(workspace).nPos));
    }
    // From the keyboard the workspace follows Technical details' caret, and
    // Page Down and Page Up scroll it a page.
    SetFocus(reference);
    SendMessageW(workspace, WM_VSCROLL, SB_TOP, 0);
    pump();
    SendMessageW(reference, EM_SETSEL, GetWindowTextLengthW(reference),
                 GetWindowTextLengthW(reference));
    SendMessageW(reference, WM_KEYDOWN, VK_DOWN, 0);
    pump();
    {
        // The caret on the last line: the box's bottom edge in view, but
        // for its border and margin.
        RECT box = own_rect(reference), room{};
        MapWindowPoints(nullptr, workspace, reinterpret_cast<POINT*>(&box), 2);
        GetClientRect(workspace, &room);
        require(scroll_of(workspace).nPos > 0 && box.bottom > 0 && box.bottom - 8 <= room.bottom,
                "the caret at the end of Technical details is out of sight: the box ends at " +
                    std::to_string(box.bottom) + " in " + std::to_string(room.bottom) + ", " +
                    workspace_text());
    }
    SendMessageW(workspace, WM_VSCROLL, SB_TOP, 0);
    pump();
    SendMessageW(reference, WM_KEYDOWN, VK_NEXT, 0);
    pump();
    const int paged = scroll_of(workspace).nPos;
    // The caret came along: the next arrow key goes on from the page shown
    // rather than taking the pane back.
    SendMessageW(reference, WM_KEYDOWN, VK_DOWN, 0);
    pump();
    require(scroll_of(workspace).nPos == paged, "an arrow key after Page Down took the pane from " +
                                                    std::to_string(paged) + " to " +
                                                    std::to_string(scroll_of(workspace).nPos));
    SendMessageW(reference, WM_KEYDOWN, VK_PRIOR, 0);
    pump();
    require(paged > 0 && scroll_of(workspace).nPos == 0,
            "Page Down and Page Up: " + std::to_string(paged) + ", then " +
                std::to_string(scroll_of(workspace).nPos));
    // The wheel over a list not in use scrolls (or passes on) and never
    // changes the list's choice.
    {
        HWND latency_list = setting(shown, 3, win::control);
        SetFocus(item(shown, win::bypass));
        const LRESULT chosen = SendMessageW(latency_list, CB_GETCURSEL, 0, 0);
        RECT list_box{};
        GetWindowRect(latency_list, &list_box);
        SendMessageW(latency_list, WM_MOUSEWHEEL, MAKEWPARAM(0, static_cast<WORD>(-WHEEL_DELTA)),
                     MAKELPARAM(list_box.left + 4, list_box.top + 4));
        pump();
        require(SendMessageW(latency_list, CB_GETCURSEL, 0, 0) == chosen,
                "the wheel changed Latency's choice");
    }
    ViewRect opened_size(0, 0, window_before.right - window_before.left,
                         window_before.bottom - window_before.top);
    require(view->onSize(&opened_size) == kResultTrue &&
                same_rect(own_rect(setting(shown, 0, win::control)), gain_before),
            "the opening size given back");
    ViewRect now_size;
    require(view->getSize(&now_size) == kResultTrue &&
                now_size.getHeight() == window_before.bottom - window_before.top,
            "the view's size changed");
    // PLUG-102: Processing time lines arriving with audio (EDGE-23) never
    // resize the window (decision 25).
    {
        const RECT before = own_rect(shown);
        play(p, 0.25f, 4);
        tick(shown, win::refresh_timer);
        require(same_rect(own_rect(shown), before) && frame.asked.empty() &&
                    text(item(shown, win::reference)).find(L"Average block") != std::wstring::npos,
                "Processing time resized the window or was not shown: " +
                    utf8(text(item(shown, win::reference))));
    }
    // PLUG-110: a host that forces the window far below its least height
    // (half of it: the least height allows for a two-line problem this
    // window does not show, so a little under it still fits with the
    // workspace scrolling). Everything stays reachable: the body scrolls
    // under the top line, Bypass in sight; given its size back, the body
    // no longer scrolls.
    {
        const auto height = [](const RECT& r) { return r.bottom - r.top; };
        const RECT given = own_rect(shown);
        ViewRect least(0, 0, given.right - given.left, 10);
        require(view->checkSizeConstraint(&least) == kResultTrue, "the least height");
        ViewRect squeezed(0, 0, given.right - given.left, least.getHeight() / 2);
        require(view->onSize(&squeezed) == kResultTrue, "onSize short");
        pump();
        RECT area{};
        GetClientRect(host, &area);
        MapWindowPoints(host, nullptr, reinterpret_cast<POINT*>(&area), 2);
        require(height(own_rect(shown)) == squeezed.getHeight() && scrolls(body) &&
                    !scrolls(workspace) && in_view(item(shown, win::bypass), shown) &&
                    own_rect(item(shown, win::bypass)).bottom <= area.bottom,
                "a host that forces the window short: " + std::to_string(height(own_rect(shown))) +
                    " of least " + std::to_string(least.getHeight()) +
                    (scrolls(body) ? ", the body scrolls" : ", the body does not scroll") +
                    (scrolls(workspace) ? ", the workspace scrolls" : "") +
                    (in_view(item(shown, win::bypass), shown) ? "" : ", Bypass out of view") +
                    (own_rect(item(shown, win::bypass)).bottom <= area.bottom
                         ? ""
                         : ", Bypass below the host"));
        SendMessageW(body, WM_VSCROLL, SB_BOTTOM, 0);
        pump();
        require(in_view(setting(shown, 3, win::control), body) &&
                    in_view(item(shown, win::bypass), shown),
                "Latency out of reach in a short window");
        ViewRect back(0, 0, given.right - given.left, height(given));
        require(view->onSize(&back) == kResultTrue && !scrolls(body) &&
                    same_rect(own_rect(setting(shown, 0, win::control)), gain_before),
                "the size given back");
        require(frame.asked.empty(), "the window asked the host for a size");
    }
    RedrawWindow(host, nullptr, nullptr,
                 RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
    pump();
    if (!picture.empty())
        keep_picture(host, picture);

    // A refused file: the earlier filter still plays; the problems area
    // says which file was refused, what still plays and why, and its
    // button is the fix (DIAG-44, PLUG-102).
    // Seen from Speakers, with Technical details folded, so only the
    // problems area can change the window's height.
    click(item(shown, win::reference_toggle));
    show_workspace(shown, convolver::view::Workspace::speakers);
    const auto broken = folder / "broken.wav";
    std::ofstream(broken) << "not a sound file";
    // VST3-48: Narrator hears a UI Automation notification (Wine has none),
    // here from anything in the host's window, which outlasts the view's
    // window as it is closed and opened again below.
    std::optional<Heard> heard;
    if (!under_wine()) {
        heard.emplace(host);
        require(heard->listening(),
                "could not listen for UI Automation's notifications: " + heard->problem());
    }
    // How many times the refusal was said, and all that was said.
    const auto refusals = [&] {
        return heard
                   ? std::ranges::count_if(heard->said(),
                                           [](const std::wstring& words) {
                                               return words.find(L"Could not load “broken.wav”.") !=
                                                      std::wstring::npos;
                                           })
                   : 0;
    };
    const auto all_heard = [&] {
        std::string all;
        if (heard)
            for (const auto& words : heard->said())
                all += " \"" + utf8(words) + "\"";
        return all;
    };
    HWND focus = GetFocus();
    drop(shown, broken);
    HWND message = item(shown, win::message);
    HWND headline = item(shown, win::problem_headline);
    HWND fix = item(shown, win::problem_fix);
    require(text(item(shown, win::status)) == L"Active" && IsWindowVisible(message) &&
                IsWindowVisible(headline) && text(headline) == L"Could not load “broken.wav”." &&
                text(message).find(L"Still playing “room.wav”.") == 0 && IsWindowVisible(fix) &&
                text(fix) == L"Choose File…" &&
                own_rect(headline).top > own_rect(item(shown, win::choose)).bottom &&
                own_rect(fix).right <= own_rect(shown).right,
            "a refused file: " + utf8(text(item(shown, win::status))) + ", " +
                utf8(text(headline)) + " | " + utf8(text(message)) + " | " + utf8(text(fix)));
    // The new refusal is said once, as it is shown, and the focus stays
    // where it was; refreshing the same message says nothing more.
    if (heard) {
        Heard::wait_for_words([&] { return refusals() > 0; });
        tick(shown, win::refresh_timer);
        Heard::wait([] { return false; }); // Two seconds for any second one.
        require(refusals() == 1 && GetFocus() == focus,
                "Narrator heard the refusal " + std::to_string(refusals()) +
                    " times, or the focus moved; all it heard:" + all_heard());
    }
    // A meter refresh keeps a selection in the problem's text.
    SendMessageW(message, EM_SETSEL, 0, 5);
    const RECT before_ticks = own_rect(shown);
    play(p, 0.3f);
    tick(shown, win::refresh_timer);
    tick(shown, win::refresh_timer);
    require(selection(message) == std::pair<DWORD, DWORD>{0, 5} &&
                same_rect(own_rect(shown), before_ticks),
            "a meter refresh dropped the problem's selection or moved the window");
    show_workspace(shown, convolver::view::Workspace::details);
    if (!picture.empty()) {
        RedrawWindow(host, nullptr, nullptr,
                     RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
        pump();
        auto refused = picture;
        refused.replace_filename(picture.stem().string() + "-refused" +
                                 picture.extension().string());
        keep_picture(host, refused);
    }
    // The box keeps its tint when the system's settings change (a font,
    // the colours, a DPI change make the fonts again).
    const auto tinted = [&] {
        HDC dc = GetDC(message);
        SendMessageW(shown, WM_CTLCOLORSTATIC, reinterpret_cast<WPARAM>(dc),
                     reinterpret_cast<LPARAM>(message));
        const auto background = GetSysColor(COLOR_WINDOW), colour = GetBkColor(dc);
        const auto tint = [](int red_component, int background_component) {
            return std::lround(0.08 * red_component + 0.92 * background_component);
        };
        const bool refusal_tint =
            colour == RGB(tint(196, GetRValue(background)), tint(43, GetGValue(background)),
                          tint(28, GetBValue(background)));
        ReleaseDC(message, dc);
        return refusal_tint;
    };
    HIGHCONTRASTW contrast{};
    contrast.cbSize = sizeof contrast;
    const bool high = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof contrast, &contrast, 0) &&
                      (contrast.dwFlags & HCF_HIGHCONTRASTON);
    if (!high) {
        require(tinted(), "the problem's box is not tinted");
        SendMessageW(shown, WM_SETTINGCHANGE, SPI_SETNONCLIENTMETRICS, 0);
        SendMessageW(shown, WM_SYSCOLORCHANGE, 0, 0);
        require(tinted(), "the problem's box lost its tint after a settings change");
        // PLUG-127: high contrast turned off, in a host that passes neither
        // message on: Windows' message to every window, or the next refresh.
        for (const bool themed : {true, false}) {
            SendMessageW(shown, win::test_contrast, 1, 0);
            require(!tinted(), "the problem's box is tinted in high contrast");
            if (themed)
                SendMessageW(shown, WM_THEMECHANGED, 0, 0);
            else
                tick(shown, win::refresh_timer);
            require(tinted(), std::string("high contrast turned off was not noticed ") +
                                  (themed ? "from WM_THEMECHANGED" : "at a refresh"));
        }
    }

    const auto tips_open = tip_windows().size();
    require(view->removed() == kResultOk &&
                FindWindowExW(host, nullptr, win::window_class, nullptr) == nullptr,
            "remove");
    // PLUG-67: closing the view takes its tooltips with it; they belong to
    // the host's window, which stays: the window's, and those the tables
    // make for their cut-short cells (EDGE-2, EDGE-19).
    require(tip_windows().size() == tips_before && tips_open > tips_before,
            "closing the window left its tooltips: " + std::to_string(tip_windows().size()) +
                " tooltip windows, " + std::to_string(tips_open) + " while open");
    // Attached again, the same view makes everything afresh: the Audio rows,
    // the folded file lines, the problem in its box.
    require(view->attached(host, kPlatformTypeHWND) == kResultOk, "attach again");
    pump();
    shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    require(shown != nullptr && IsWindowVisible(shown), "no window when attached again");
    // PLUG-102: on the workspace it showed last (Details).
    HWND first_fact = item(shown, win::audio_rows + 1);
    require(first_fact != nullptr && IsWindowVisible(first_fact) && !text(first_fact).empty() &&
                checked(workspace_button(shown, convolver::view::Workspace::details)),
            "no Audio rows, or not Details, when attached again");
    // VST3-33: the new trackbars read their settings too, though the values
    // are those the closed window last gave screen readers.
    require(!text(setting(shown, 0, win::value)).empty(), "no Gain when attached again");
    reads(setting(shown, 0, win::control), text(setting(shown, 0, win::value)) + L" dB",
          "Gain when attached again");
    reads(setting(shown, 2, win::control), text(setting(shown, 2, win::value)) + L"% wet",
          "Mix when attached again");
    require(!checked(item(shown, win::reference_toggle)) &&
                !IsWindowVisible(item(shown, win::reference)),
            "the file lines show while their box is unticked");
    require(text(item(shown, win::status)) == L"Active" &&
                IsWindowVisible(item(shown, win::message)),
            "the problem is not shown when attached again");
    require(text(item(shown, win::problem_headline)) == L"Could not load “broken.wav”." &&
                IsWindowVisible(item(shown, win::problem_headline)),
            "the refused file's headline: " + utf8(text(item(shown, win::problem_headline))));
    require(text(item(shown, win::watch_note)) == L"Reloads when room.wav changes." &&
                IsWindowVisible(item(shown, win::watch_note)),
            "watch note while refused: " + utf8(text(item(shown, win::watch_note))));
    // PLUG-102, PLUG-110: the top line (Choose Filter, then the filter's
    // name), the description under it with the watch note at the end of its
    // line, the bar, then the problems area; on recovery the problems area
    // goes and everything above it stays put.
    const RECT window_then = own_rect(shown), name_then = own_rect(item(shown, win::filter_name)),
               choose_then = own_rect(item(shown, win::choose)),
               watch_then = own_rect(item(shown, win::watch_note)),
               description_then = own_rect(item(shown, win::description)),
               headline_then = own_rect(item(shown, win::problem_headline)),
               message_then = own_rect(item(shown, win::message)),
               bar_then = own_rect(item(shown, win::workspace_first));
    require(name_then.left > choose_then.right && name_then.top < choose_then.bottom &&
                description_then.top > choose_then.bottom &&
                bar_then.top > description_then.bottom && headline_then.top > bar_then.bottom &&
                message_then.top > headline_then.top && watch_then.left > description_then.right &&
                watch_then.bottom >= description_then.top &&
                watch_then.top <= description_then.bottom,
            "PLUG-102 order and alignment");
    menu(win::menu_reload);
    tick(shown, win::refresh_timer);
    const RECT window_now = own_rect(shown), choose_now = own_rect(item(shown, win::choose));
    require(text(item(shown, win::status)) == L"Active" && same_rect(window_now, window_then) &&
                choose_now.top - window_now.top == choose_then.top - window_then.top &&
                same_rect(own_rect(item(shown, win::description)), description_then) &&
                same_rect(own_rect(item(shown, win::workspace_first)), bar_then) &&
                !IsWindowVisible(item(shown, win::problem_headline)) &&
                !IsWindowVisible(item(shown, win::message)),
            "recovery moved the window or Choose Filter: " + utf8(text(item(shown, win::status))) +
                ", height " + std::to_string(window_now.bottom - window_now.top) + ", was " +
                std::to_string(window_then.bottom - window_then.top));
    require(text(item(shown, win::watch_note)) == L"Reloads when room.wav changes." &&
                IsWindowVisible(item(shown, win::watch_note)),
            "watch note: " + utf8(text(item(shown, win::watch_note))));
    menu(win::menu_watch); // Off: watch note hides without changing height.
    require(text(item(shown, win::watch_note)).empty() &&
                !IsWindowVisible(item(shown, win::watch_note)) &&
                own_rect(shown).bottom - own_rect(shown).top == window_now.bottom - window_now.top,
            "watch note while off: " + utf8(text(item(shown, win::watch_note))));
    menu(win::menu_watch);
    // Ordinary stereo bypass keeps the message collapsed and height steady.
    c.setParamNormalized(bypass_id, 1.0);
    tick(shown, win::refresh_timer);
    require(text(item(shown, win::status)) == L"Bypassed" &&
                !IsWindowVisible(item(shown, win::message)) &&
                own_rect(shown).bottom - own_rect(shown).top == window_now.bottom - window_now.top,
            "ordinary stereo bypass moved the window or showed a message");
    c.setParamNormalized(bypass_id, 0.0);
    tick(shown, win::refresh_timer);
    // PLUG-67: a window closed while it showed a refusal, whose filter was
    // fixed while it was closed, opens showing what plays now, without the
    // refusal's room as a blank gap; PLUG-110: at the host's size.
    focus = GetFocus();
    drop(shown, broken);
    require(text(item(shown, win::status)) == L"Active" &&
                IsWindowVisible(item(shown, win::problem_headline)) &&
                text(item(shown, win::problem_headline)) == L"Could not load “broken.wav”.",
            "the refusal again: " + utf8(text(item(shown, win::status))) + ", " +
                utf8(text(item(shown, win::problem_headline))) +
                (IsWindowVisible(item(shown, win::problem_headline)) ? "" : " (hidden)"));
    // VST3-48: once the filter loaded again (Reload, above), the same file
    // refused again is new, and said once more, without moving the focus.
    if (heard) {
        Heard::wait_for_words([&] { return refusals() > 1; });
        require(refusals() == 2 && GetFocus() == focus,
                "after a recovery Narrator heard the refusal " + std::to_string(refusals()) +
                    " times in all, or the focus moved; all it heard:" + all_heard());
        heard.reset();
    }
    const RECT refused_window = own_rect(shown);
    require(view->removed() == kResultOk, "remove while refused");
    require(c.load_file(file.string()), "the filter fixed while the window was closed");
    require(view->attached(host, kPlatformTypeHWND) == kResultOk, "attach after the fix");
    pump();
    shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    require(shown != nullptr && text(item(shown, win::status)) == L"Active",
            "not Active when attached after the fix");
    const RECT fixed_window = own_rect(shown);
    require(same_rect(fixed_window, refused_window) &&
                !IsWindowVisible(item(shown, win::problem_headline)) &&
                same_rect(own_rect(item(shown, win::workspace_first)), bar_then) &&
                own_rect(item(shown, win::workspace_pane)).top < headline_then.bottom,
            "the window opened with the closed refusal's room: " +
                std::to_string(fixed_window.bottom - fixed_window.top) + ", refused " +
                std::to_string(refused_window.bottom - refused_window.top));
    // PLUG-45: an example from Try an Example loads its list, which plays
    // an entry for any channels at 48 kHz, and stays out of Recent Filters;
    // a number past the examples loads nothing.
    const auto recent = convolver::recent_files();
    const int tried = handler.dirty;
    menu(win::menu_example_first);
    require(handler.dirty == tried + 1 && text(item(shown, win::status)) == L"Active",
            "Echo from Try an Example: " + utf8(text(item(shown, win::status))));
    require(convolver::recent_files() == recent, "an example joined Recent Filters");
    // PLUG-94: the bundled list never changes, so it is not watched.
    require(text(item(shown, win::watch_note)).empty(),
            "an example is watched: " + utf8(text(item(shown, win::watch_note))));
    menu(win::menu_example_first + 100);
    require(handler.dirty == tried + 1, "an example the menu lacks loaded");
    // PLUG-110: the size the window opens at, on Response with that example,
    // playing and then with a file refused: what each part of the height
    // gets, and their pictures.
    show_and_wait_for_response(shown);
    const auto keep_response = [&](const char* name) {
        if (picture.empty())
            return;
        RedrawWindow(host, nullptr, nullptr,
                     RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN | RDW_UPDATENOW);
        pump();
        auto file_name = picture;
        file_name.replace_filename(picture.stem().string() + name + picture.extension().string());
        keep_picture(host, file_name);
    };
    require(!IsWindowVisible(item(shown, win::message)), "a problem with the example");
    print_heights(shown, "no problem");
    keep_response("-response");
    const RECT bar_playing = own_rect(item(shown, win::workspace_first));
    drop(shown, broken);
    require(IsWindowVisible(item(shown, win::message)) &&
                same_rect(own_rect(item(shown, win::workspace_first)), bar_playing) &&
                IsWindowVisible(item(shown, win::response_plot)),
            "a refusal moved the bar on Response");
    print_heights(shown, "a refused file");
    keep_response("-response-refused");
    show_workspace(shown, convolver::view::Workspace::details);
    // A host that destroys its window before removing the view.
    DestroyWindow(host);
    pump();
    require(view->removed() == kResultOk, "remove after the host's window went");
    view->setFrame(nullptr);
    view->release();
    std::error_code ignored;
    fs::remove_all(folder, ignored);
    convolver::forget_recent_files();
    p.setActive(false);
    p.disconnect(&c);
    c.disconnect(&p);
    c.terminate();
    p.terminate();
}

// PLUG-50: the note under the Gain row has room in the window as it opens,
// before any control holds its text. PLUG-110: in a slot of its own, so a
// project restored in No clipping, with no filter, opens at the same size
// as one in Manual, and the note fits.
void gain_note_in_opening_size() {
    HostApplication context;
    Handler handler; // Outlive the controller and the view, which hold them.
    Frame frame;
    Processor p;
    Controller c;
    require(p.initialize(&context) == kResultOk && c.initialize(&context) == kResultOk &&
                c.setComponentHandler(&handler) == kResultOk && p.connect(&c) == kResultOk &&
                c.connect(&p) == kResultOk,
            "opening size: initialize");
    SpeakerArrangement mono = SpeakerArr::kMono;
    require(p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk, "opening size: buses");
    p.activateBus(kAudio, kInput, 0, true);
    p.activateBus(kAudio, kOutput, 0, true);
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    require(p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk,
            "opening size: activate");
    const auto opening_height = [&] {
        IPlugView* unattached = c.createView(ViewType::kEditor);
        ViewRect asked;
        require(unattached && unattached->getSize(&asked) == kResultTrue, "opening size: view");
        unattached->release();
        return asked.getHeight();
    };
    const int32 manual = opening_height();
    c.setParamNormalized(gain_mode_id, 1.0); // No clipping, with no filter.
    const int32 with_note = opening_height();
    require(with_note == manual,
            "the Gain note changed the opening size: " + std::to_string(with_note) +
                " in No clipping, " + std::to_string(manual) + " in Manual");
    IPlugView* view = c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue && view->setFrame(&frame) == kResultTrue,
            "opening size: view");
    HWND host = host_window(size.getWidth(), size.getHeight());
    require(view->attached(host, kPlatformTypeHWND) == kResultOk, "opening size: attach");
    pump();
    HWND shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    require(shown != nullptr, "opening size: no window");
    tick(shown, win::refresh_timer);
    HWND note = setting(shown, 1, win::value);
    require(text(note) == L"Each filter gets its own gain when it loads." &&
                IsWindowVisible(note) && fits(note),
            "the Gain note in No clipping: " + utf8(text(note)));
    require(view->removed() == kResultOk, "opening size: remove");
    view->release();
    DestroyWindow(host);
    p.setActive(false);
    p.disconnect(&c);
    c.disconnect(&p);
    c.terminate();
    p.terminate();
}

// PLUG-119: a file chosen in the window that would play far too loud at the
// default 0 dB turns Gain mode to Auto and says so under Gain; Manual chosen
// there takes over the calculated gain and names the one it replaced; Reload
// respects the user's Manual at 0 dB. Host changes do neither.
void gain_from_the_window() {
    HostApplication context;
    Handler handler; // Outlive the controller and the view, which hold them.
    Frame frame;
    Processor p;
    Controller c;
    require(p.initialize(&context) == kResultOk && c.initialize(&context) == kResultOk &&
                c.setComponentHandler(&handler) == kResultOk && p.connect(&c) == kResultOk &&
                c.connect(&p) == kResultOk,
            "window Gain: initialize");
    SpeakerArrangement mono = SpeakerArr::kMono;
    require(p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk, "window Gain: buses");
    p.activateBus(kAudio, kInput, 0, true);
    p.activateBus(kAudio, kOutput, 0, true);
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    require(p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk,
            "window Gain: activate");
    IPlugView* view = c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue && view->setFrame(&frame) == kResultTrue,
            "window Gain: view");
    HWND host = host_window(size.getWidth(), size.getHeight());
    require(view->attached(host, kPlatformTypeHWND) == kResultOk, "window Gain: attach");
    pump();
    HWND shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    require(shown != nullptr, "window Gain: no window");
    HWND note = setting(shown, 1, win::value), box = setting(shown, 0, win::value),
         mode = setting(shown, 1, win::control);
    const auto mix_top = [&] { return own_rect(setting(shown, 2, win::control)).top; };
    const LONG opened_at = mix_top();
    const auto expect = [&](convolver::GainMode expected, std::string_view starts,
                            const std::string& what) {
        tick(shown, win::refresh_timer);
        const auto says = utf8(text(note));
        require(SendMessageW(mode, CB_GETCURSEL, 0, 0) == static_cast<LRESULT>(expected) &&
                    p.settings().gain_mode == expected &&
                    (starts.empty() ? says.empty() : says.starts_with(starts)) &&
                    (says.empty() || (IsWindowVisible(note) && fits(note))) &&
                    mix_top() == opened_at,
                "window Gain: " + what + ": mode " +
                    std::to_string(SendMessageW(mode, CB_GETCURSEL, 0, 0)) + ", Gain " +
                    utf8(text(box)) + ", note \"" + says + "\"");
    };
    const auto choose_mode = [&](WPARAM index) {
        SendMessageW(mode, CB_SETCURSEL, index, 0);
        SendMessageW(shown, WM_COMMAND,
                     MAKEWPARAM(win::settings + win::setting_stride + win::control, CBN_SELCHANGE),
                     reinterpret_cast<LPARAM>(mode));
        pump();
    };
    const auto folder = fs::temp_directory_path() /
                        ("convolver-vst3-gain-" + std::to_string(std::random_device{}()));
    fs::create_directories(folder);
    const auto loud = folder / "loud.wav", quiet = folder / "quiet.wav";
    write_impulse_wav(loud, 48000, 1, 400, 400); // 46 dB at 0 Hz.
    write_impulse_wav(quiet, 48000, 1, 8);
    constexpr auto manual = convolver::GainMode::set, automatic = convolver::GainMode::estimate,
                   safe = convolver::GainMode::no_clipping;

    handler.edits.clear();
    drop(shown, loud);
    expect(automatic, "Set to Auto: this filter would play about ", "a loud file");
    require(handler.kinds(gain_mode_id) == "bpe" && handler.kinds(gain_id).empty(),
            "window Gain: a loud file told the host " + handler.kinds(gain_mode_id));

    // Manual takes over what Auto played, at 0 dB before: no old value named.
    const auto calculated = c.report()->gain_played_db;
    require(calculated && *calculated < -12, "window Gain: no calculated gain");
    handler.edits.clear();
    choose_mode(0);
    expect(manual, "Taken from Auto.", "Manual after Auto");
    const auto gain = [&] { return gain_db(c.getParamNormalized(gain_id)); };
    require(text(note) == L"Taken from Auto." && std::abs(gain() - *calculated) < 1e-4 &&
                gain() <= *calculated && handler.kinds(gain_id) == "bpe" &&
                handler.kinds(gain_mode_id) == "bpe" && IsWindowEnabled(box),
            "window Gain: Manual after Auto took " + std::to_string(gain()) + ", note \"" +
                utf8(text(note)) + "\"");
    // The next change of Gain ends the note.
    c.setParamNormalized(gain_id, normalized_gain(-6));
    expect(manual, "", "a new Gain");

    // From Clip-safe with a Manual gain of the user's own.
    choose_mode(2);
    choose_mode(0);
    expect(manual, "Taken from Clip-safe. Your earlier Manual gain was \u22126.0 dB.",
           "Manual after Clip-safe");
    require(gain() < -20, "window Gain: Clip-safe's gain was not taken: " + std::to_string(gain()));
    // Another filter ends the note, and a Gain the user set stays.
    const double set = gain();
    drop(shown, quiet);
    expect(manual, "", "another file");
    drop(shown, loud);
    expect(manual, "", "a loud file with a Gain of the user's own");
    require(gain() == set, "window Gain: a file changed Gain");

    // The host's own menu leaves Gain alone, and Reload the user's 0 dB.
    c.setParamNormalized(gain_mode_id, 1.0);
    expect(safe, "Plays far quieter than music needs: ", "Clip-safe from the host");
    c.setParamNormalized(gain_id, normalized_gain(0));
    c.setParamNormalized(gain_mode_id, 0.0);
    expect(manual, "", "Manual from the host");
    require(gain() == 0, "window Gain: the host's Manual changed Gain");
    SendMessageW(shown, WM_COMMAND, MAKEWPARAM(win::menu_reload, 0), 0);
    pump();
    expect(manual, "", "Reload at 0 dB");
    // Chosen again, it is a new choice.
    drop(shown, loud);
    expect(automatic, "Set to Auto: ", "the loud file chosen again");

    require(view->removed() == kResultOk, "window Gain: remove");
    view->release();
    DestroyWindow(host);
    std::error_code ignored;
    fs::remove_all(folder, ignored);
    convolver::forget_recent_files();
    p.setActive(false);
    p.disconnect(&c);
    c.disconnect(&p);
    c.terminate();
    p.terminate();
}

// EDGE-14, EDGE-26, EDGE-13: the Reverb view and the box beside Latency.
// Ticking Match loudness makes Gain Manual at 0 dB and clearing it keeps the
// level heard, while the host's own control changes nothing else; Width is a
// slider like Mix; and nothing moves under the pointer.
void reverb_from_the_window(const fs::path& picture) {
    HostApplication context;
    Handler handler; // Outlive the controller and the view, which hold them.
    Frame frame;
    Processor p;
    Controller c;
    require(p.initialize(&context) == kResultOk && c.initialize(&context) == kResultOk &&
                c.setComponentHandler(&handler) == kResultOk && p.connect(&c) == kResultOk &&
                c.connect(&p) == kResultOk,
            "Reverb: initialize");
    SpeakerArrangement stereo = SpeakerArr::kStereo;
    require(p.setBusArrangements(&stereo, 1, &stereo, 1) == kResultOk, "Reverb: buses");
    p.activateBus(kAudio, kInput, 0, true);
    p.activateBus(kAudio, kOutput, 0, true);
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    require(p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk,
            "Reverb: activate");
    IPlugView* view = c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue && view->setFrame(&frame) == kResultTrue,
            "Reverb: view");
    HWND host = host_window(size.getWidth(), size.getHeight());
    require(view->attached(host, kPlatformTypeHWND) == kResultOk, "Reverb: attach");
    pump();
    HWND shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    require(shown != nullptr, "Reverb: no window");
    const auto folder = fs::temp_directory_path() /
                        ("convolver-vst3-reverb-" + std::to_string(std::random_device{}()));
    fs::create_directories(folder);
    const auto loud = folder / "loud.wav";
    write_impulse_wav(loud, 48000, 2, 400, 400); // Centred between frames 199 and 200.
    show_workspace(shown, convolver::view::Workspace::reverb);
    drop(shown, loud);
    HWND match = item(shown, win::match_loudness), said = item(shown, win::match_note),
         note = setting(shown, 1, win::value), width = setting(shown, 4, win::control),
         width_box = setting(shown, 4, win::value), gain_box = setting(shown, 0, win::value),
         reports = item(shown, win::report_filter_delay),
         latency_note = setting(shown, 3, win::value),
         delay_note = item(shown, win::filter_delay_note);
    const auto gain = [&] { return gain_db(c.getParamNormalized(gain_id)); };
    c.setParamNormalized(gain_id, normalized_gain(-6));
    c.setParamNormalized(gain_mode_id, 1.0); // Clip-safe.
    tick(shown, win::refresh_timer);
    const auto level = std::optional(c.report()->reverb.match_gain.keeps_db);
    require(*level < -12 && IsWindowVisible(match) && !checked(match) &&
                !IsWindowVisible(item(shown, win::reference_toggle)) &&
                !IsWindowVisible(item(shown, win::output_summary)),
            "Reverb: no level to match, or the box is ticked");
    const RECT width_then = own_rect(width), gain_then = own_rect(gain_box),
               box_then = own_rect(reports);

    handler.edits.clear();
    click(match);
    tick(shown, win::refresh_timer);
    require(checked(match) && c.getParamNormalized(match_loudness_id) == 1 &&
                std::abs(gain()) < 1e-6 && c.getParamNormalized(gain_mode_id) == 0 &&
                p.settings().match_loudness && handler.kinds(match_loudness_id) == "bpe" &&
                handler.kinds(gain_id) == "bpe" && handler.kinds(gain_mode_id) == "bpe",
            "Reverb: ticking the box did not make Gain Manual at 0 dB");
    require(text(note) == L"Match loudness set Gain to 0 dB. It was set to Clip-safe." &&
                fits(note) && IsWindowVisible(said) && fits(said) &&
                text(said).find(L"to play as loud as the sound going in") != std::wstring::npos &&
                fits(item(shown, win::match_advice)),
            "Reverb: ticked: " + utf8(text(note)) + " | " + utf8(text(said)));
    require(same_rect(own_rect(width), width_then) && same_rect(own_rect(gain_box), gain_then),
            "Reverb: ticking the box moved what is under it");
    if (!picture.empty()) {
        auto file = picture;
        file.replace_filename(picture.stem().string() + "-reverb-view" +
                              picture.extension().string());
        keep_picture(host, file);
    }
    click(match);
    tick(shown, win::refresh_timer);
    require(!checked(match) && std::abs(gain() - *level) < 1e-3 &&
                c.getParamNormalized(match_loudness_id) == 0 &&
                text(note).starts_with(L"Gain is \u2212"),
            "Reverb: clearing the box did not keep the level: " + utf8(text(note)));
    // The host's own control leaves Gain alone.
    c.setParamNormalized(match_loudness_id, 1);
    tick(shown, win::refresh_timer);
    require(checked(match) && std::abs(gain() - *level) < 1e-3 &&
                text(note).find(L"Match loudness takes off") != std::wstring::npos && fits(note),
            "Reverb: the host's Match loudness: " + utf8(text(note)));
    c.setParamNormalized(gain_id, normalized_gain(-100));
    tick(shown, win::refresh_timer);
    handler.edits.clear();
    click(match);
    tick(shown, win::refresh_timer);
    require(checked(match) && c.getParamNormalized(match_loudness_id) == 1 && gain() == -100 &&
                handler.edits.empty() && text(note).starts_with(L"Match loudness stays on") &&
                fits(note),
            "Reverb: removing attenuation at minimum Gain: " + utf8(text(note)));
    c.setParamNormalized(gain_id, normalized_gain(*level));
    c.setParamNormalized(match_loudness_id, 0);
    tick(shown, win::refresh_timer);

    require(IsWindowEnabled(width) && SendMessageW(width, TBM_GETPOS, 0, 0) == 1000 &&
                SendMessageW(width, TBM_GETRANGEMAX, 0, 0) == 2000 &&
                SendMessageW(width, TBM_GETTIC, 0, 0) == 1000 && text(width_box) == L"100" &&
                text(setting(shown, 4, win::middle)) == L"As recorded" &&
                fits(setting(shown, 4, win::low)) && fits(setting(shown, 4, win::middle)) &&
                fits(setting(shown, 4, win::high)) &&
                text(item(shown, win::width_note)) == L"The dry sound does not change.",
            "Reverb: Width at its default: " + utf8(text(width_box)));
    handler.edits.clear();
    SetFocus(width_box);
    type(width_box, L"140 %");
    SendMessageW(width_box, WM_KEYDOWN, VK_RETURN, 1);
    pump();
    require(std::abs(c.getParamNormalized(width_id) - 0.7) < 1e-9 &&
                handler.kinds(width_id) == "bpe" && text(width_box) == L"140" &&
                SendMessageW(width, TBM_GETPOS, 0, 0) == 1400,
            "Reverb: Width typed: " + utf8(text(width_box)));
    SendMessageW(width, WM_LBUTTONDOWN, MK_LBUTTON | MK_CONTROL, MAKELPARAM(4, 4));
    SendMessageW(width, WM_LBUTTONUP, MK_CONTROL, MAKELPARAM(4, 4));
    pump();
    require(c.getParamNormalized(width_id) == 0.5 && text(width_box) == L"100",
            "Reverb: Ctrl-click on Width: " + utf8(text(width_box)));

    // The filter's delay, in its place whatever Latency says.
    require(IsWindowVisible(reports) && !checked(reports) && fits(latency_note) &&
                own_rect(latency_note).right <= box_then.left && text(delay_note).empty(),
            "Reverb: the box beside Latency");
    click(reports);
    for (int i = 0; i < 50 && !c.report()->reverb.delay_ms; ++i) {
        Sleep(20);
        tick(shown, win::refresh_timer);
    }
    tick(shown, win::refresh_timer);
    require(checked(reports) && c.getParamNormalized(report_filter_delay_id) == 1 &&
                text(latency_note).starts_with(L"Reports 4.1 ms") && fits(latency_note) &&
                text(delay_note).empty() && same_rect(own_rect(reports), box_then) &&
                same_rect(own_rect(gain_box), gain_then),
            "Reverb: the filter's delay beside Latency: " + utf8(text(latency_note)) + " | " +
                utf8(text(delay_note)));

    require(view->removed() == kResultOk, "Reverb: remove");
    view->release();
    DestroyWindow(host);
    std::error_code ignored;
    fs::remove_all(folder, ignored);
    convolver::forget_recent_files();
    p.setActive(false);
    p.disconnect(&c);
    c.disconnect(&p);
    c.terminate();
    p.terminate();
    // The next test's window opens on Response.
    convolver::view::chosen_workspace() = convolver::view::Workspace::response;
}

// PLUG-119: Response's first view of a hall reverb in the smallest window:
// the words on what is heard only while it differs from the plot, the cues
// where the workspace has more, a disclosure's first lines scrolled into
// view, Latency's quiet line at the foot, and the notice of late blocks.
void first_view(const fs::path& picture) {
    std::error_code ignored;
    std::filesystem::remove(convolver::view::response_preferences_path(), ignored);
    HostApplication context;
    Handler handler;
    Frame frame;
    Processor p;
    Controller c;
    require(p.initialize(&context) == kResultOk && c.initialize(&context) == kResultOk &&
                c.setComponentHandler(&handler) == kResultOk && p.connect(&c) == kResultOk &&
                c.connect(&p) == kResultOk,
            "first view: initialize");
    SpeakerArrangement stereo = SpeakerArr::kStereo;
    require(p.setBusArrangements(&stereo, 1, &stereo, 1) == kResultOk, "first view: buses");
    p.activateBus(kAudio, kInput, 0, true);
    p.activateBus(kAudio, kOutput, 0, true);
    // One frame a block at 96 kHz, so that blocks run late on a fast computer
    // too: each has 10 us, and the hall has twice the taps of its 48 kHz one.
    ProcessSetup setup{kRealtime, kSample32, 1, 96000};
    require(p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk,
            "first view: activate");
    IPlugView* view = c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue && view->setFrame(&frame) == kResultTrue,
            "first view: view");
    HWND host = host_window(size.getWidth(), size.getHeight());
    require(view->attached(host, kPlatformTypeHWND) == kResultOk, "first view: attach");
    HWND shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    require(shown != nullptr, "first view: no window");
    // Not the workspace an earlier window showed last: Details may scroll.
    show_workspace(shown, convolver::view::Workspace::response);
    // Everything that is wrong at once: a run on CI's machines is slow.
    std::string wrong;
    const auto expect = [&](bool right, const std::string& what) {
        if (right)
            return;
        std::cerr << what << std::endl; // At once: a check after it may end the test.
        wrong += "\n  " + what;
    };
    // A first file refused: the reason, and both ways to start stay.
    HWND start_file = item(shown, win::problem_fix), start = item(shown, win::problem_example);
    drop(shown, fs::temp_directory_path() / "convolver-no-such-filter.wav");
    expect(text(item(shown, win::status)) == L"Load failed" &&
               text(item(shown, win::problem_headline)).find(L"convolver-no-such-filter.wav") !=
                   std::wstring::npos &&
               IsWindowVisible(start_file) && IsWindowVisible(start),
           "first view: a first file refused: " + utf8(text(item(shown, win::status))) + " | " +
               utf8(text(item(shown, win::problem_headline))));
    // Without the examples, Try an Example names the folder it checked.
    ExamplesFolder examples;
    {
        OpenMenu menu(
            [&](HWND window) {
                const auto items = reinterpret_cast<HMENU>(SendMessageW(window, MN_GETHMENU, 0, 0));
                std::array<wchar_t, 1024> said{};
                GetMenuStringW(items, 0, said.data(), static_cast<int>(said.size()), MF_BYPOSITION);
                expect(GetMenuItemCount(items) == 1 &&
                           (GetMenuState(items, 0, MF_BYPOSITION) & MF_GRAYED) &&
                           said.data() == L"No examples found in " + examples.path.wstring(),
                       "without examples, Try an Example says " + utf8(said.data()));
            },
            {VK_ESCAPE});
        click(start);
        menu.check("a click on Try an Example without examples");
        pump();
    }
    // An example chosen with a click on the box's button and the menu's keys.
    examples.fill();
    {
        OpenMenu menu([](HWND) {}, {VK_DOWN, VK_DOWN, VK_DOWN, VK_DOWN, VK_RETURN});
        click(start);
        menu.check("a click on Try an Example");
        pump();
    }
    expect(text(item(shown, win::filter_name)) == L"concert-hall.txt" &&
               !IsWindowVisible(start_file) && !IsWindowVisible(start),
           "first view: Concert hall chosen: " + utf8(text(item(shown, win::filter_name))) + " | " +
               utf8(text(item(shown, win::problem_headline))));
    // Its first row is there at once, whether or not the answer is.
    expect(!scrolls(item(shown, win::workspace_pane)),
           "first view: Response scrolls as a first filter loads");
    show_and_wait_for_response(shown);
    const auto kept = [&](const char* part) {
        if (picture.empty())
            return;
        auto file = picture;
        file.replace_filename(picture.stem().string() + part + picture.extension().string());
        keep_picture(host, file);
    };
    const auto command = [&](int id) {
        SendMessageW(shown, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), 0);
        pump();
    };
    HWND caption = item(shown, win::response_caption), more = item(shown, win::response_more);
    HWND headline = item(shown, win::response_headline), plot = item(shown, win::response_plot);
    HWND views = item(shown, win::response_view), pane = item(shown, win::workspace_pane);
    const auto decay = SendMessageW(views, CB_FINDSTRINGEXACT, static_cast<WPARAM>(-1),
                                    reinterpret_cast<LPARAM>(L"Decay"));
    expect(decay != CB_ERR, "first view: no Decay");
    select_response_view(shown, views, static_cast<WPARAM>(decay));
    pump();
    expect(text(headline).find(L"ades by 60 dB in ") != std::wstring::npos &&
               !IsWindowVisible(caption),
           "first view: the reverb's finding: " + utf8(text(headline)) + " | " +
               utf8(text(caption)));
    const RECT more_box = own_rect(item(shown, win::response_more_toggle));
    const RECT decay_box = own_rect(item(shown, win::response_decay_toggle));
    expect(more_box.top == decay_box.top && more_box.right < decay_box.left,
           "first view: the disclosures are not side by side");
    kept("-reverb");

    // Filter only, from Plot options: the plot gives the words their room.
    const RECT plot_then = own_rect(plot), headline_then = own_rect(headline);
    command(win::plot_filter_only);
    expect(IsWindowVisible(caption) && fits(caption) && !text(caption).empty() &&
               own_rect(headline).top == headline_then.top &&
               own_rect(plot).bottom < plot_then.bottom,
           "first view: Filter only: " + utf8(text(caption)));
    kept("-filter-only");
    command(win::plot_effective);
    expect(!IsWindowVisible(caption) && same_rect(own_rect(plot), plot_then),
           "first view: Effective response again: " + utf8(text(caption)));

    // The cues, in the shortest window.
    const auto cue = [&](int id) {
        const HWND found = find_item(shown, id);
        return found && IsWindowVisible(found);
    };
    expect(!scrolls(pane) && !cue(win::more_above) && !cue(win::more_below),
           "first view: a cue with nothing beyond");
    ViewRect shortest(0, 0, size.getWidth(), 10);
    expect(view->checkSizeConstraint(&shortest) == kResultTrue &&
               view->onSize(&shortest) == kResultTrue,
           "first view: the least height");
    pump();
    click(item(shown, win::response_more_toggle));
    RECT first = own_rect(more), room = own_rect(pane);
    expect(IsWindowVisible(more) && scrolls(pane) && first.top >= room.top &&
               std::min<LONG>(first.bottom, first.top + 20) <= room.bottom,
           "first view: More's first line is out of view: " + std::to_string(first.top) + " in " +
               std::to_string(room.top) + " to " + std::to_string(room.bottom));
    SendMessageW(pane, WM_VSCROLL, SB_TOP, 0);
    pump();
    expect(!cue(win::more_above) && cue(win::more_below) &&
               own_rect(find_item(shown, win::more_below)).bottom == room.bottom,
           "first view: the cue at the top");
    kept("-more-below");
    SendMessageW(pane, WM_VSCROLL, SB_LINEDOWN, 0);
    pump();
    expect(cue(win::more_above) && cue(win::more_below) &&
               own_rect(find_item(shown, win::more_above)).top == room.top,
           "first view: the cues in the middle");
    kept("-both");
    // A click on a cue is the workspace's own.
    const RECT over = own_rect(find_item(shown, win::more_below));
    const POINT at{over.left + 5, (over.top + over.bottom) / 2};
    expect(WindowFromPoint(at) != find_item(shown, win::more_below),
           "first view: the cue takes the mouse");
    // On Windows the plot's left edge, a line down the window, fades out
    // towards the workspace's (Wine has a plain line).
    if (!under_wine()) {
        for (int i = 0; i < 20 && own_rect(plot).top > room.top - 5; ++i)
            SendMessageW(pane, WM_VSCROLL, SB_LINEDOWN, 0);
        pump();
        const auto file = std::filesystem::temp_directory_path() /
                          ("convolver-cue-" + std::to_string(std::random_device{}()) + ".bmp");
        keep_picture(host, file); // As composed: a cue is not in any window's own picture.
        std::ifstream in(file, std::ios::binary);
        const std::string bytes((std::istreambuf_iterator<char>(in)), {});
        in.close();
        std::filesystem::remove(file, ignored);
        RECT area{};
        GetClientRect(host, &area);
        POINT origin{0, 0};
        ClientToScreen(host, &origin);
        const RECT edge = own_rect(find_item(shown, win::more_above)), line = own_rect(plot);
        const auto darkness = [&](LONG y) {
            int darkest = 255;
            for (LONG x = line.left; x < line.left + 3; ++x) {
                const auto at =
                    54 + 4 * static_cast<std::size_t>((y - origin.y) * area.right + x - origin.x);
                darkest = std::min(darkest, static_cast<int>(static_cast<unsigned char>(
                                                bytes.at(at + 1)))); // Its green.
            }
            return 255 - darkest;
        };
        const int clear = darkness(edge.bottom + 5), faded = darkness(edge.top + 1);
        std::cout << "the cue: the plot's edge is " << clear << " dark, then " << faded << '\n';
        expect(line.top < edge.top && clear > 40 && faded < clear / 2,
               "first view: the workspace does not fade at its edge: " + std::to_string(clear) +
                   ", then " + std::to_string(faded));
    }
    SendMessageW(pane, WM_VSCROLL, SB_BOTTOM, 0);
    pump();
    expect(cue(win::more_above) && !cue(win::more_below), "first view: the cue at the end");
    click(item(shown, win::response_more_toggle));
    expect(view->onSize(&size) == kResultTrue, "first view: the size given back");
    pump();
    expect(!cue(win::more_above) && !cue(win::more_below), "first view: a cue stayed");

    // Latency: the last row, in smaller words, its menu as tall as Gain
    // mode's and after Mix in Tab order.
    HWND latency = setting(shown, 3, win::control);
    const RECT menu = own_rect(latency), mode = own_rect(setting(shown, 1, win::control));
    expect(menu.top > own_rect(item(shown, win::mix_note)).top &&
               menu.bottom - menu.top >= mode.bottom - mode.top - 1 &&
               GetNextDlgTabItem(shown, setting(shown, 2, win::value), FALSE) == latency,
           "first view: Latency's menu is " + std::to_string(menu.bottom - menu.top) +
               " high, Gain mode's " + std::to_string(mode.bottom - mode.top));
    if (!under_wine())
        expect(spoken_name(latency) == L"Latency",
               "first view: Latency is named " + utf8(spoken_name(latency)));

    // Late blocks: a notice once there are three, which moves no setting and
    // goes with Clear Peaks, or by itself ten seconds after the last.
    expect(!IsWindowVisible(item(shown, win::problem_headline)), "first view: a problem");
    auto last = GetTickCount64(); // Before the newest reading.
    const auto play_late = [&] {
        for (int i = 0; i < 400 && !IsWindowVisible(item(shown, win::problem_headline)); ++i) {
            play(p, 0.1F, 1024, 2, 1);
            last = GetTickCount64();
            tick(shown, win::refresh_timer);
        }
        pump();
    };
    play_late();
    kept("-late");
    expect(text(item(shown, win::problem_headline)) ==
                   L"Convolver has run late, so the sound may have clicked." &&
               IsWindowVisible(item(shown, win::problem_headline)) &&
               shows_last_line(item(shown, win::message)) &&
               text(item(shown, win::status)) == L"Active" &&
               own_rect(setting(shown, 3, win::control)).top == menu.top,
           "first view: late blocks: " + utf8(text(item(shown, win::problem_headline))) + " | " +
               utf8(text(item(shown, win::message))) + " | " +
               utf8(text(item(shown, win::status))));
    kept("-late");
    SendMessageW(shown, WM_COMMAND, MAKEWPARAM(win::clear_peaks, BN_CLICKED), 0);
    tick(shown, win::refresh_timer);
    pump();
    expect(!IsWindowVisible(item(shown, win::problem_headline)),
           "first view: Clear Peaks left the notice of late blocks");
    play_late();
    while (IsWindowVisible(item(shown, win::problem_headline)) && GetTickCount64() - last < 20000) {
        Sleep(250);
        tick(shown, win::refresh_timer);
        pump();
    }
    const auto took = GetTickCount64() - last;
    expect(!IsWindowVisible(item(shown, win::problem_headline)) && took > 9500,
           "first view: the notice of late blocks after " + std::to_string(took) + " ms");

    require(wrong.empty(), "first view:" + wrong);
    require(view->removed() == kResultOk, "first view: remove");
    view->release();
    DestroyWindow(host);
    std::filesystem::remove(convolver::view::response_preferences_path(), ignored);
    convolver::forget_recent_files();
    p.setActive(false);
    p.disconnect(&c);
    c.disconnect(&p);
    c.terminate();
    p.terminate();
}

// PLUG-22 with PLUG-23: a 2->6 crossover on a six-channel track has no dry
// signal, so Mix is dimmed with the report's note under it, across
// refreshes, and the Audio section names the ignored inputs.
void mix_note() {
    SurroundCrossover session;
    Controller& c = session.c;
    Frame& frame = session.frame;
    IPlugView* view = c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue && view->setFrame(&frame) == kResultTrue,
            "mix note view");
    HWND host = host_window(size.getWidth(), size.getHeight());
    require(view->attached(host, kPlatformTypeHWND) == kResultOk, "mix note attach");
    HWND shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    require(shown != nullptr, "mix note: no window");
    for (int i = 0; i < 3; ++i) {
        tick(shown, win::refresh_timer);
        HWND note = item(shown, win::mix_note);
        require(text(item(shown, win::status)) == L"Active" && IsWindowVisible(note) &&
                    text(note).find(L"Mix has no effect") != std::wstring::npos &&
                    !IsWindowEnabled(setting(shown, 2, win::control)) &&
                    !IsWindowEnabled(setting(shown, 2, win::value)) &&
                    IsWindowEnabled(setting(shown, 0, win::control)),
                "Mix not dimmed with a note, refresh " + std::to_string(i) + ": " +
                    utf8(text(note)));
    }
    bool ignored = false;
    for (int id = win::audio_rows; id < win::audio_rows + 60; ++id)
        if (HWND fact = find_item(shown, id))
            ignored = ignored || text(fact).find(L"inputs 3\u20136 ignored") != std::wstring::npos;
    require(ignored, "Host channels does not name the ignored inputs");
    // EDGE-14, EDGE-26: neither of Reverb's settings acts on a crossover, and
    // the view says so.
    show_workspace(shown, convolver::view::Workspace::reverb);
    HWND width = item(shown, win::width_note);
    require(IsWindowVisible(width) && text(width).starts_with(L"Width is off for this filter:") &&
                fits(width) && !IsWindowEnabled(setting(shown, 4, win::control)) &&
                !IsWindowEnabled(setting(shown, 4, win::value)) &&
                IsWindowEnabled(item(shown, win::match_loudness)) &&
                text(item(shown, win::match_note)).ends_with(L"so it plays as it was designed."),
            "Reverb for a crossover: " + utf8(text(width)) + " | " +
                utf8(text(item(shown, win::match_note))));
    // PLUG-76: bypassing a crossover with no dry signal shows the visible
    // silence explanation in the window.
    c.setParamNormalized(bypass_id, 1.0);
    tick(shown, win::refresh_timer);
    const auto said =
        text(item(shown, win::problem_headline)) + L" | " + text(item(shown, win::message));
    require(text(item(shown, win::status)) == L"Bypassed" &&
                IsWindowVisible(item(shown, win::problem_headline)) &&
                said.find(L"The outputs are silent") != std::wstring::npos,
            "crossover bypass message: " + utf8(said));
    // PLUG-102: the six crossover bands have routes but no speaker names,
    // even on a 5.1 bus.
    show_workspace(shown, convolver::view::Workspace::speakers);
    const auto button = text(item(shown, win::workspace_first + 1));
    require(button == L"Outputs", "Outputs for a 2 to 6 crossover: " + utf8(button));
    for (int i = 0; i < 6; ++i)
        require(
            text(output_part(shown, i, win::output_select)) == L"Out " + std::to_wstring(i + 1) &&
                row_words(shown, i) == (i % 2 == 0 ? L"no audio yet\nIn 1" : L"no audio yet\nIn 2"),
            "a crossover's row: " + utf8(row_words(shown, i)));
    c.setParamNormalized(bypass_id, 0.0);
    tick(shown, win::refresh_timer);
    require(view->removed() == kResultOk, "mix note remove");
    view->release();
    DestroyWindow(host);
    session.close();
}

// VST3-52: the columns of `control` that hold text as the screen shows it
// now, read from its window (not painted for the test): the first and one
// past the last column with a dark pixel, or {0, 0}.
std::pair<int, int> ink(HWND control) {
    RECT r{};
    GetClientRect(control, &r);
    const HDC screen = GetDC(control);
    const HDC memory = CreateCompatibleDC(screen);
    const HBITMAP bitmap = CreateCompatibleBitmap(screen, r.right, r.bottom);
    const auto old = SelectObject(memory, bitmap);
    BitBlt(memory, 0, 0, r.right, r.bottom, screen, 0, 0, SRCCOPY);
    int first = r.right, last = -1;
    for (int x = 0; x < r.right; ++x)
        for (int y = 0; y < r.bottom; ++y) {
            const COLORREF c = GetPixel(memory, x, y);
            if (GetRValue(c) + GetGValue(c) + GetBValue(c) < 3 * 128) {
                first = std::min(first, x);
                last = std::max(last, x);
                break;
            }
        }
    SelectObject(memory, old);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(control, screen);
    return last < 0 ? std::pair{0, 0} : std::pair{first, last + 1};
}

// VST3-52 (jrp's 1.4.68 walkthrough): the status word shows whole after a
// longer word. Its label, right-aligned and as wide as the word, narrowed
// from the left; moved with its old pixels, it kept the longer word's
// place, so REAPER showed "Acti" after Bypassed and Audacity nothing after
// Waiting for host. PLUG-116 gave it a slot that does not move. What the
// screen shows must be what the label paints.
void status_word() {
    SurroundCrossover session;
    Controller& c = session.c;
    Frame& frame = session.frame;
    IPlugView* view = c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue && view->setFrame(&frame) == kResultTrue,
            "status word: view");
    HWND host = host_window(size.getWidth(), size.getHeight());
    require(view->attached(host, kPlatformTypeHWND) == kResultOk, "status word: attach");
    HWND shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    require(shown != nullptr, "status word: no window");
    HWND status = item(shown, win::status);
    const auto shows_whole = [&](const wchar_t* word) {
        tick(shown, win::refresh_timer);
        pump();
        const auto seen = ink(status);
        RedrawWindow(status, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
        const auto painted = ink(status);
        require(text(status) == word && painted.second > painted.first && seen == painted,
                "status word " + utf8(text(status)) + ": the screen shows columns " +
                    std::to_string(seen.first) + " to " + std::to_string(seen.second) +
                    ", the label paints " + std::to_string(painted.first) + " to " +
                    std::to_string(painted.second));
    };
    shows_whole(L"Active");
    c.setParamNormalized(bypass_id, 1.0);
    shows_whole(L"Bypassed"); // Wider.
    c.setParamNormalized(bypass_id, 0.0);
    shows_whole(L"Active"); // Narrower again.
    // PLUG-116 (jrp's review of 1.4.70): a change of status moves nothing
    // on the top line. Choose Filter, the filter's name, the status's slot
    // and Bypass keep their places, at the opening width and in a window a
    // host keeps narrower than the least width.
    // A named size: MSVC does not take top_line.size() in a lambda as a
    // constant.
    constexpr std::size_t parts = 4;
    const std::array<HWND, parts> top_line{item(shown, win::choose), item(shown, win::filter_name),
                                           status, item(shown, win::bypass)};
    const auto places = [&] {
        std::array<RECT, parts> r{};
        for (std::size_t i = 0; i < parts; ++i)
            r[i] = own_rect(top_line[i]);
        return r;
    };
    const auto same = [](const auto& a, const auto& b) {
        return std::ranges::equal(
            a, b, [](const RECT& x, const RECT& y) { return EqualRect(&x, &y) != FALSE; });
    };
    for (const int width : {size.getWidth(), size.getWidth() * 5 / 7}) {
        ViewRect given(0, 0, width, size.getHeight());
        require(view->onSize(&given) == kResultTrue, "status word: onSize");
        pump();
        shows_whole(L"Active");
        const auto active = places();
        const auto unmoved = [&](const wchar_t* word) {
            shows_whole(word);
            require(same(places(), active), "status word: " + utf8(word) +
                                                " moved the top line at " + std::to_string(width));
        };
        session.p.setActive(false);
        unmoved(L"Waiting for host"); // The widest.
        session.p.setActive(true);
        unmoved(L"Active");
        c.setParamNormalized(bypass_id, 1.0);
        unmoved(L"Bypassed");
        c.setParamNormalized(bypass_id, 0.0);
        unmoved(L"Active");
    }
    require(view->removed() == kResultOk, "status word: remove");
    view->release();
    DestroyWindow(host);
    session.close();
}

// TEST-8 (jrp's review of 1.4.70): the window is usable, not only the right
// size, at 560 by 640, 760 by 680, 1280 by 800 and 3440 by 1440 units and
// in a window a host forces smaller (420 by 360), through no filter, Waiting
// for host, Bypass, a filter, a refusal and each workspace: Choose Filter,
// the whole status word (as the screen shows it, VST3-52), Bypass, the
// workspace bar, the workspace and playback are in the window, nothing
// shown crosses its sides, and the problem's notice shows whole or scrolls.
// Forced smaller, Bypass stays in view; the rest scrolls (PLUG-110). At the
// test machine's display scaling: the window follows its monitor's DPI once
// attached (PLUG-93), and CI's machines have one at 100%.
void usable_everywhere() {
    HostApplication context;
    Handler handler;
    Frame frame;
    Processor p;
    Controller c;
    require(p.initialize(&context) == kResultOk && c.initialize(&context) == kResultOk &&
                c.setComponentHandler(&handler) == kResultOk && p.connect(&c) == kResultOk &&
                c.connect(&p) == kResultOk,
            "usable: initialize");
    SpeakerArrangement mono = SpeakerArr::kMono;
    require(p.setBusArrangements(&mono, 1, &mono, 1) == kResultOk, "usable: buses");
    p.activateBus(kAudio, kInput, 0, true);
    p.activateBus(kAudio, kOutput, 0, true);
    ProcessSetup setup{kRealtime, kSample32, 512, 48000};
    require(p.setupProcessing(setup) == kResultOk && p.setActive(true) == kResultOk,
            "usable: activate");
    const auto folder = fs::temp_directory_path() /
                        ("convolver-vst3-usable-" + std::to_string(std::random_device{}()));
    fs::create_directories(folder);
    const auto room = folder / "room.wav", broken = folder / "broken.wav";
    // A long hyphenated name, which the message box and DrawText can wrap
    // differently.
    const auto hyphenated =
        folder / "listening-room-correction-left-right-minimum-phase-44100-hz-v2-final.wav";
    write_impulse_wav(room, 48000, 1, 64);
    std::ofstream(broken) << "not a sound file";
    std::ofstream(hyphenated) << "not a sound file";
    IPlugView* view = c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue && view->setFrame(&frame) == kResultTrue,
            "usable: view");
    HWND host = host_window(size.getWidth(), size.getHeight());
    require(view->attached(host, kPlatformTypeHWND) == kResultOk, "usable: attach");
    HWND shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    require(shown != nullptr, "usable: no window");
    double scale = (own_rect(shown).right - own_rect(shown).left) / 560.0;
    HWND status = item(shown, win::status);
    const auto usable = [&](const std::string& state) {
        for (const auto& s : convolver::test::usable_sizes) {
            ViewRect given(0, 0, static_cast<int32>(std::lround(s.width * scale)),
                           static_cast<int32>(std::lround(s.height * scale)));
            require(view->onSize(&given) == kResultTrue, "usable: onSize");
            tick(shown, win::refresh_timer);
            pump();
            const std::string at = "usable: " + state + " at " + std::to_string(s.width) + " x " +
                                   std::to_string(s.height);
            const RECT bounds = own_rect(shown);
            require(bounds.right - bounds.left == given.getWidth() &&
                        bounds.bottom - bounds.top == given.getHeight(),
                    at + ": the window is " + std::to_string(bounds.right - bounds.left) + " x " +
                        std::to_string(bounds.bottom - bounds.top));
            const auto in_window = [&](HWND control) {
                const RECT r = own_rect(control);
                return IsWindowVisible(control) && r.left >= bounds.left &&
                       r.right <= bounds.right && r.top >= bounds.top && r.bottom <= bounds.bottom;
            };
            require(in_window(item(shown, win::bypass)), at + ": Bypass");
            if (s.forced)
                continue;
            require(in_window(item(shown, win::choose)) && in_window(status) && fits(status),
                    at + ": Choose Filter or the whole status word, " + utf8(text(status)));
            const auto seen = ink(status);
            RedrawWindow(status, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_UPDATENOW);
            require(seen == ink(status), at + ": the screen does not show the status word " +
                                             utf8(text(status)) + " as it paints it");
            require(in_window(item(shown, win::workspace_first)) &&
                        in_window(item(shown, win::workspace_pane)) &&
                        own_rect(item(shown, win::workspace_pane)).bottom -
                                own_rect(item(shown, win::workspace_pane)).top >=
                            std::lround(40 * scale),
                    at + ": the workspace bar or the workspace");
            // Playback: each setting's control shown in the window (Gain,
            // Gain mode, Mix and Latency), never hidden.
            for (int row = 0; row < 4; ++row)
                require(in_window(setting(shown, row, win::control)),
                        at + ": playback row " + std::to_string(row) +
                            " hidden or outside the window");
            if (HWND crossing = outside(shown))
                require(false, at + ": control " + std::to_string(GetDlgCtrlID(crossing)) +
                                   " crosses the window's side");
            if (HWND headline = item(shown, win::problem_headline); IsWindowVisible(headline)) {
                HWND message = item(shown, win::message);
                SCROLLBARINFO bar{};
                bar.cbSize = sizeof bar;
                const bool scrolling =
                    GetScrollBarInfo(message, OBJID_VSCROLL, &bar) &&
                    !(bar.rgstate[0] & (STATE_SYSTEM_INVISIBLE | STATE_SYSTEM_UNAVAILABLE));
                require(fits(headline) && in_window(headline) &&
                            (!IsWindowVisible(message) ||
                             (in_window(message) && (scrolling || shows_last_line(message)))),
                        at + ": the notice is cut: " + utf8(text(headline)));
            }
        }
    };
    usable("no filter");
    p.setActive(false);
    usable("Waiting for host");
    p.setActive(true);
    c.setParamNormalized(bypass_id, 1.0);
    usable("Bypass");
    c.setParamNormalized(bypass_id, 0.0);
    drop(shown, room);
    require(text(item(shown, win::filter_name)) == L"room.wav", "usable: room.wav not loaded");
    usable("a filter");
    drop(shown, broken);
    require(IsWindowVisible(item(shown, win::problem_headline)), "usable: no refusal");
    usable("a refusal");
    drop(shown, hyphenated);
    usable("a refusal naming a long hyphenated file");
    for (const auto workspace :
         {convolver::view::Workspace::speakers, convolver::view::Workspace::reverb,
          convolver::view::Workspace::details, convolver::view::Workspace::response}) {
        show_workspace(shown, workspace);
        usable("workspace " + std::to_string(static_cast<int>(workspace)));
    }
    // At 125 to 250% display scaling, through the test adapter's DPI
    // (HOST-28): the states with the most text, the long refusal with
    // Bypass on and off, and the other workspaces.
    for (const unsigned dpi : {120U, 144U, 192U, 240U}) {
        SendMessageW(shown, win::test_dpi, dpi, 0);
        pump();
        scale = dpi / 96.0;
        const auto at = " at " + std::to_string(dpi) + " dpi";
        usable("a refusal naming a long hyphenated file" + at);
        c.setParamNormalized(bypass_id, 1.0);
        usable("Bypass" + at);
        c.setParamNormalized(bypass_id, 0.0);
        for (const auto workspace :
             {convolver::view::Workspace::speakers, convolver::view::Workspace::reverb,
              convolver::view::Workspace::details, convolver::view::Workspace::response}) {
            show_workspace(shown, workspace);
            usable("workspace " + std::to_string(static_cast<int>(workspace)) + at);
        }
    }
    require(view->removed() == kResultOk, "usable: remove");
    view->release();
    DestroyWindow(host);
    p.setActive(false);
    p.disconnect(&c);
    c.disconnect(&p);
    c.terminate();
    p.terminate();
    std::error_code ignored;
    fs::remove_all(folder, ignored);
}

// VST3-51: a screen reader that still holds an element of the window when
// it closes is told that it is gone; UI Automation has let go of it, so
// nothing calls it once the host unloads the plug-in.
void closed_window_lets_go() {
    if (under_wine()) // Its UI Automation has none of this.
        return;
    SurroundCrossover session;
    IPlugView* view = session.c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue, "letting go: view");
    HWND host = host_window(size.getWidth(), size.getHeight());
    require(view->attached(host, kPlatformTypeHWND) == kResultOk, "letting go: attach");
    HWND shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    require(shown != nullptr, "letting go: no window");
    tick(shown, win::refresh_timer);

    // On a thread of its own, as a screen reader is in its own process: one
    // on the window's thread would hold the element itself, not through UI
    // Automation. Nothing here throws until that thread is joined (TEST-6).
    HRESULT before = E_FAIL, after = E_FAIL;
    std::atomic<bool> read = false, closed = false, done = false;
    HWND gain = setting(shown, 0, win::control);
    std::thread reader([&] {
        const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        IUIAutomation* automation = nullptr;
        IUIAutomationElement* element = nullptr;
        IUIAutomationValuePattern* value = nullptr;
        const auto read_value = [&] {
            BSTR text = nullptr;
            const HRESULT got = value ? value->get_CurrentValue(&text) : E_POINTER;
            SysFreeString(text);
            return got;
        };
        if (SUCCEEDED(CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER,
                                       __uuidof(IUIAutomation),
                                       reinterpret_cast<void**>(&automation))) &&
            SUCCEEDED(automation->ElementFromHandle(gain, &element)) && element)
            element->GetCurrentPatternAs(UIA_ValuePatternId, __uuidof(IUIAutomationValuePattern),
                                         reinterpret_cast<void**>(&value));
        before = read_value();
        read = true;
        while (!closed)
            Sleep(10);
        after = read_value();
        if (value)
            value->Release();
        if (element)
            element->Release();
        if (automation)
            automation->Release();
        if (SUCCEEDED(com))
            CoUninitialize();
        done = true;
    });
    const bool in_time = Heard::wait([&] { return read.load(); }, std::chrono::seconds(30));
    const bool removed = view->removed() == kResultOk;
    closed = true;
    while (!Heard::wait([&] { return done.load(); }, std::chrono::seconds(10)))
        std::cout << "Still waiting for the reader's thread to finish with UI Automation"
                  << std::endl;
    reader.join();
    std::ostringstream answers;
    answers << std::hex << "0x" << static_cast<unsigned long>(before) << " while it was open, 0x"
            << static_cast<unsigned long>(after) << " once it had closed";
    std::cout << "UI Automation's answers for the Gain of a window: " << answers.str() << '\n';
    require(in_time && removed && SUCCEEDED(before) && FAILED(after),
            "UI Automation did not let go of a closed window's Gain: " + answers.str());
    view->release();
    DestroyWindow(host);
    session.close();
}

// VST3-47: REAPER offers keys to the view first (IPlugView::onKeyDown) and
// routes the rest as a dialog does, so Space started playback from a focused
// button, Return left a typed Gain pending and Escape closed the window,
// setting it. The view keeps a key the focused control uses and passes it
// on, once even where a host sends it to the control as well; it leaves
// every other key, and any with Ctrl or Alt, to the host.
void host_keys() {
    SurroundCrossover session;
    Controller& c = session.c;
    Handler& handler = session.handler;
    IPlugView* view = c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue &&
                view->setFrame(&session.frame) == kResultTrue,
            "keys view");
    HWND host = host_window(size.getWidth(), size.getHeight());
    require(view->attached(host, kPlatformTypeHWND) == kResultOk, "keys attach");
    HWND shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    require(shown != nullptr, "keys: no window");
    tick(shown, win::refresh_timer);
    HWND box = setting(shown, 0, win::value), slider = setting(shown, 0, win::control);
    HWND bypass = item(shown, win::bypass);
    const std::wstring before = text(box);
    const auto key_down = [&](char16 key, int16 code, int16 modifiers = 0) {
        return view->onKeyDown(key, code, modifiers);
    };
    const auto key_up = [&](char16 key, int16 code, int16 modifiers = 0) {
        return view->onKeyUp(key, code, modifiers);
    };
    const auto typed = [&](const wchar_t* value) {
        SetFocus(box);
        SetWindowTextW(box, value); // EN_CHANGE: typed, not yet set.
        pump();
        handler.edits.clear();
    };
    // Escape puts the setting back in the box and sets nothing, the press
    // the host also sends the box included.
    typed(L"-3");
    require(key_down(0x1b, KEY_ESCAPE) == kResultTrue, "Escape in the Gain box is not kept");
    SendMessageW(box, WM_KEYDOWN, VK_ESCAPE, 1);
    SendMessageW(box, WM_CHAR, 0x1b, 1);
    require(key_up(0x1b, KEY_ESCAPE) == kResultTrue, "Escape's release is not kept");
    pump();
    require(text(box) == before && handler.kinds(gain_id).empty(),
            "Escape: the box shows " + utf8(text(box)) + ", edits " + handler.kinds(gain_id));
    // Return sets what was typed, as one edit.
    typed(L"-3");
    require(key_down(u'\r', KEY_RETURN) == kResultTrue, "Return in the Gain box is not kept");
    SendMessageW(box, WM_KEYDOWN, VK_RETURN, 1);
    require(key_up(u'\r', KEY_RETURN) == kResultTrue, "Return's release is not kept");
    pump();
    require(handler.kinds(gain_id) == "bpe" && text(box) == L"-3",
            "Return: edits " + handler.kinds(gain_id) + ", the box shows " + utf8(text(box)));
    // Leaving the box sets what was typed, for the host (a click in its
    // window, another program) as for another control of the window, and
    // a refresh keeps it.
    typed(L"-4");
    SetFocus(host);
    pump();
    tick(shown, win::refresh_timer);
    require(handler.kinds(gain_id) == "bpe" && text(box) == L"-4",
            "the focus going to the host: edits " + handler.kinds(gain_id) + ", the box shows " +
                utf8(text(box)));
    typed(L"-6");
    SetFocus(bypass);
    pump();
    require(handler.kinds(gain_id) == "bpe" && text(box) == L"-6",
            "leaving the box for Bypass did not set the typed Gain: " + handler.kinds(gain_id));
    // A host that routes keys as a dialog does gives the box Escape, which
    // would otherwise close its window (IDCANCEL), and the box every other
    // key; a button gets Space, and a trackbar nothing more.
    typed(L"-9");
    MSG escape{box, WM_KEYDOWN, VK_ESCAPE, 1, 0, {}};
    require(IsDialogMessageW(host, &escape) && text(box) == L"-6" && handler.kinds(gain_id).empty(),
            "Escape through a dialog's keys: the box shows " + utf8(text(box)));
    const auto wants = [](HWND control, UINT key) {
        MSG pressed{control, WM_KEYDOWN, key, 1, 0, {}};
        return SendMessageW(control, WM_GETDLGCODE, key, reinterpret_cast<LPARAM>(&pressed));
    };
    require((wants(box, VK_TAB) & DLGC_WANTALLKEYS) &&
                (wants(bypass, VK_SPACE) & DLGC_WANTALLKEYS) &&
                !(wants(bypass, VK_RETURN) & DLGC_WANTALLKEYS) &&
                !(wants(slider, VK_SPACE) & DLGC_WANTALLKEYS),
            "the controls' dialog codes");
    // Space presses a focused button once, on its release.
    SetFocus(bypass);
    const bool was = checked(bypass);
    handler.edits.clear();
    require(key_down(u' ', KEY_SPACE) == kResultTrue && checked(bypass) == was,
            "Space on Bypass is not kept, or acted before its release");
    require(key_up(u' ', KEY_SPACE) == kResultTrue && checked(bypass) != was &&
                handler.kinds(bypass_id) == "bpe",
            "Space on Bypass: edits " + handler.kinds(bypass_id));
    require(key_down(u' ', KEY_SPACE) == kResultTrue, "Space on Bypass, again");
    SendMessageW(bypass, WM_KEYDOWN, VK_SPACE, 1);
    SendMessageW(bypass, WM_KEYUP, VK_SPACE, static_cast<LPARAM>(0xC0000001u));
    require(key_up(u' ', KEY_SPACE) == kResultTrue && checked(bypass) == was &&
                handler.kinds(bypass_id) == "bpebpe",
            "Space on Bypass that the host also sent it: edits " + handler.kinds(bypass_id));
    pump();
    // The host keeps the keys no focused control uses, and shortcuts.
    require(key_down(u' ', KEY_SPACE, kCommandKey) == kResultFalse &&
                key_down(0x1b, KEY_ESCAPE) == kResultFalse &&
                key_down(u'\r', KEY_RETURN) == kResultFalse,
            "a key Bypass does not use was kept");
    SetFocus(slider);
    require(key_down(u' ', KEY_SPACE) == kResultFalse && key_up(u' ', KEY_SPACE) == kResultFalse,
            "Space on the Gain trackbar was kept");
    SetFocus(box);
    require(key_down(u'a', 0) == kResultFalse, "a letter in the Gain box was kept");
    // With nothing typed, Escape is the host's: a second one closes its window.
    require(key_down(0x1b, KEY_ESCAPE) == kResultFalse &&
                !(wants(box, VK_ESCAPE) & DLGC_WANTALLKEYS),
            "Escape in the Gain box with nothing typed was kept");
    SetFocus(host);
    require(key_down(u' ', KEY_SPACE) == kResultFalse, "Space outside the window was kept");
    // The window closed with the focus still in a box drops what was typed.
    typed(L"-2");
    require(view->removed() == kResultOk && handler.kinds(gain_id).empty(),
            "closing the window with a typed Gain set it: edits " + handler.kinds(gain_id));
    view->release();
    DestroyWindow(host);
    session.close();
}

// PLUG-111: Plot options' own menu, opened as people open it: with Return and
// Space as REAPER offers them (IPlugView::onKeyDown, onKeyUp), with a key a
// host sends the button, and by a screen reader. It hears a menu button,
// open or closed, each item with its state, and Copy Data's answer; what is
// chosen with the menu's keys takes effect. PLUG-113: a level's bar shrinks
// with it. `picture`: where to keep the window with its menu open.
void plot_options(const fs::path& picture) {
    std::error_code ignored;
    std::filesystem::remove(convolver::view::response_preferences_path(), ignored);
    SurroundCrossover session;
    IPlugView* view = session.c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue &&
                view->setFrame(&session.frame) == kResultTrue,
            "options: view");
    HWND host = host_window(size.getWidth(), size.getHeight());
    require(view->attached(host, kPlatformTypeHWND) == kResultOk, "options: attach");
    HWND shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    require(shown != nullptr, "options: no window");
    show_and_wait_for_response(shown);
    HWND options = item(shown, win::response_options);
    require(IsWindowVisible(options), "options: no Plot options");
    SetFocus(options);
    require(GetFocus() == options, "options: Plot options took no focus: " + focus_now());

    // Return and Space are the button's, however a host routes keys; every
    // other key stays the host's.
    const auto wants = [&](UINT key) {
        MSG pressed{options, WM_KEYDOWN, key, 1, 0, {}};
        return (SendMessageW(options, WM_GETDLGCODE, key, reinterpret_cast<LPARAM>(&pressed)) &
                DLGC_WANTALLKEYS) != 0;
    };
    require(wants(VK_RETURN) && wants(VK_SPACE) && !wants(VK_TAB) && !wants(VK_ESCAPE) &&
                !wants(VK_DOWN),
            "options: the button's dialog codes");
    require(view->onKeyDown(0x1b, KEY_ESCAPE, 0) == kResultFalse &&
                view->onKeyDown(u'\r', KEY_RETURN, kCommandKey) == kResultFalse,
            "options: a key Plot options does not use was kept");

    // Wine has UI Automation's interfaces, not enough of it to ask.
    const auto closed = [&](const char* when) {
        if (under_wine())
            return;
        const auto spoken = spoken_button(options);
        require(spoken == L"Plot options, menu button, closed",
                std::string("options, ") + when + ": a screen reader hears " + utf8(spoken));
    };
    // The menu, as a screen reader reads it once it is open.
    const auto reads = [&](const std::wstring& items) {
        return [&, items](HWND menu) {
            if (under_wine()) // Nor does it give a menu's items through MSAA.
                return;
            const auto spoken = spoken_button(options);
            require(spoken == L"Plot options, menu button, open",
                    "a screen reader hears " + utf8(spoken) + " while the menu is open");
            require(spoken_items(menu) == items,
                    "a screen reader reads " + utf8(spoken_items(menu)) + "not " + utf8(items));
        };
    };
    const auto smoothed = [&](const wchar_t* octaves) {
        return finding(shown).find(std::wstring(octaves) + L"-octave smoothing") !=
               std::wstring::npos;
    };
    closed("at first");

    // Return, as REAPER offers it: Smoothing's submenu, its last choice.
    {
        const auto items = reads(L"Plot shows: Effective response, submenu\n"
                                 L"Smoothing: 1/6 octave, submenu\nShow Cursor\n"
                                 L"Show Difference, checked, unavailable\n"
                                 L"Show Paths, unavailable\n-\nCopy Data\n");
        OpenMenu menu(
            [&](HWND window) {
                items(window);
                if (!picture.empty()) {
                    auto file = picture;
                    file.replace_filename(picture.stem().string() + "-plot-options" +
                                          picture.extension().string());
                    keep_picture(host, file, window);
                }
            },
            {VK_DOWN, VK_DOWN, VK_RIGHT, VK_DOWN, VK_DOWN, VK_DOWN, VK_RETURN});
        require(view->onKeyDown(u'\r', KEY_RETURN, 0) == kResultTrue,
                "options: Return was left to the host");
        require(view->onKeyUp(u'\r', KEY_RETURN, 0) == kResultTrue,
                "options: Return's release was left to the host");
        menu.check("Return");
    }
    pump();
    require(smoothed(L"1/3"), "options: a smoothing chosen with the keys: " + utf8(finding(shown)));
    require(GetFocus() == options,
            "options: the button lost the focus after its menu closed: " + focus_now());
    closed("after a choice");

    // Space, as REAPER offers it: Show Cursor.
    {
        OpenMenu menu(reads(L"Plot shows: Effective response, submenu\n"
                            L"Smoothing: 1/3 octave, submenu\nShow Cursor\n"
                            L"Show Difference, checked, unavailable\n"
                            L"Show Paths, unavailable\n-\nCopy Data\n"),
                      {VK_DOWN, VK_DOWN, VK_DOWN, VK_RETURN});
        require(view->onKeyDown(u' ', KEY_SPACE, 0) == kResultTrue &&
                    view->onKeyUp(u' ', KEY_SPACE, 0) == kResultTrue,
                "options: Space was left to the host");
        menu.check("Space");
    }
    pump();
    require(IsWindowVisible(item(shown, win::response_cursor)), "options: Show Cursor, by keys");

    // Return sent to the button by the host: Escape closes the menu and
    // changes nothing.
    const std::wstring ticked = L"Plot shows: Effective response, submenu\n"
                                L"Smoothing: 1/3 octave, submenu\nShow Cursor, checked\n"
                                L"Show Difference, checked, unavailable\n"
                                L"Show Paths, unavailable\n-\nCopy Data\n";
    {
        OpenMenu menu(reads(ticked), {VK_ESCAPE});
        SendMessageW(options, WM_KEYDOWN, VK_RETURN, 1);
        SendMessageW(options, WM_KEYUP, VK_RETURN, static_cast<LPARAM>(0xC0000001u));
        menu.check("Return sent to the button");
    }
    // A screen reader opens it, and closes it.
    if (!under_wine()) {
        const auto items = reads(ticked);
        OpenMenu menu(
            [&](HWND window) {
                items(window);
                spoken_button(options, Ask::close);
            },
            {});
        spoken_button(options, Ask::open);
        menu.check("a screen reader");
        pump();
    }
    closed("after a screen reader closed it");
    require(IsWindowVisible(item(shown, win::response_cursor)) && smoothed(L"1/3"),
            "options: a menu closed without a choice changed something");

    // Routing greys all but Copy Data, whose answer is spoken; the button
    // keeps its name while it shows it.
    HWND views = item(shown, win::response_view);
    const auto choose_view = [&](const wchar_t* name) {
        const auto at = SendMessageW(views, CB_FINDSTRINGEXACT, static_cast<WPARAM>(-1),
                                     reinterpret_cast<LPARAM>(name));
        require(at != CB_ERR, "options: no view " + utf8(name));
        select_response_view(shown, views, static_cast<WPARAM>(at));
        pump();
    };
    choose_view(L"Routing");
    std::optional<Heard> heard;
    if (!under_wine()) {
        heard.emplace(host);
        require(heard->listening(),
                "options: could not listen for notifications: " + heard->problem());
    }
    std::size_t before = 0; // Where the focus was heard until the menu was open.
    {
        const auto items =
            reads(L"Plot shows: Effective response, submenu, unavailable\n"
                  L"Smoothing: 1/3 octave, submenu, unavailable\n"
                  L"Show Cursor, checked, unavailable\n"
                  L"Show Difference, checked, unavailable\nShow Paths, unavailable\n-\n"
                  L"Copy Data\n");
        OpenMenu menu(
            [&](HWND shows) {
                items(shows);
                if (heard)
                    before = heard->focused().size();
            },
            {VK_UP, VK_RETURN});
        click(options);
        menu.check("a click");
    }
    HWND response_copied = item(shown, win::response_copied);
    const bool copied = text(response_copied) == L"Copied";
    require(IsWindowVisible(response_copied) &&
                (copied || text(response_copied) == L"Copy failed") &&
                text(options) == L"Plot options \u25BC",
            "options: Copy Data, by keys: label '" + utf8(text(response_copied)) + "', button '" +
                utf8(text(options)) + "'");
    if (!under_wine()) {
        require(spoken_name(options) == L"Plot options",
                "options: Copy Data changed spoken name to " + utf8(spoken_name(options)));
    }
    closed("showing Copy Data's answer");
    if (heard) {
        const std::wstring answer =
            copied ? L"Data copied" : L"Could not copy the data. Try again.";
        Heard::wait_for_words([&] { return !heard->said().empty(); });
        const auto said = heard->said();
        require(said.size() == 1 && said.front() == answer,
                "options: Copy Data's answer was said " + std::to_string(said.size()) +
                    " times: " + (said.empty() ? "" : utf8(said.front())));
        // VST3-53: the focus is heard back on the button too, after the menu
        // opened. The desktop's other windows are heard as well, and an item's
        // name may be gone with its menu by the time it is asked for.
        const auto back = [&] {
            const auto focused = heard->focused();
            return std::find(focused.begin() + static_cast<std::ptrdiff_t>(before), focused.end(),
                             L"Plot options") != focused.end();
        };
        if (!Heard::wait(back, std::chrono::seconds(30))) {
            std::string all;
            for (const auto& name : heard->focused())
                all += " '" + utf8(name) + "'";
            throw std::runtime_error("options: the focus was not heard back on the button; " +
                                     std::to_string(before) + " before the menu, of:" + all);
        }
        heard.reset();
    }
    tick(shown, win::data_copied_timer);
    require(!IsWindowVisible(response_copied) && text(response_copied).empty(),
            "options: Copy Data's answer stayed");
    choose_view(L"Frequency");

    require(view->removed() == kResultOk, "options: remove");
    view->release();
    DestroyWindow(host);
    std::filesystem::remove(convolver::view::response_preferences_path(), ignored);
    session.close();
}

// PLUG-132: the name beside a plot's curve, as Decay's Show Bands draws it for
// a named output. At every width and scale it ends before the plot's edge,
// drawn as Windows draws the name alone where its room is enough, and
// otherwise cut, ending in an ellipsis.
void curve_names() {
    const HMODULE module = GetModuleHandleW(nullptr);
    win::ResponsePlot::register_class(module);
    HWND host = host_window(1300, 300);
    // The columns `draw` leaves dark in a picture of `size`.
    const auto inked = [&](SIZE size, auto draw) {
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof info.bmiHeader;
        info.bmiHeader.biWidth = size.cx;
        info.bmiHeader.biHeight = -size.cy; // Top down.
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        void* bits = nullptr; // Read here: GetPixel() is slow.
        const HDC memory = CreateCompatibleDC(nullptr);
        const HBITMAP bitmap = CreateDIBSection(memory, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
        require(bitmap != nullptr, "curve names: no picture");
        const auto old = SelectObject(memory, bitmap);
        const RECT all{0, 0, size.cx, size.cy};
        FillRect(memory, &all, GetSysColorBrush(COLOR_WINDOW));
        draw(memory);
        GdiFlush();
        const auto* pixels = static_cast<const RGBQUAD*>(bits);
        std::vector<bool> columns(static_cast<std::size_t>(size.cx));
        for (int y = 2; y < size.cy - 2; ++y)
            for (int x = 0; x < size.cx; ++x) {
                const RGBQUAD& c = pixels[y * size.cx + x];
                if (c.rgbRed + c.rgbGreen + c.rgbBlue < 3 * 160)
                    columns[static_cast<std::size_t>(x)] = true;
            }
        SelectObject(memory, old);
        DeleteObject(bitmap);
        DeleteDC(memory);
        return columns;
    };
    for (const std::wstring name : {L"Right", L"Front left, all frequencies"}) {
        convolver::view::ResponseContent content;
        convolver::view::PlotPanel panel;
        panel.y.from = -60;
        panel.y.to = 0;
        convolver::view::PlotCurve curve;
        curve.label = utf8(name);
        curve.colour = convolver::view::CurveColour::band;
        curve.x = {0, 1};
        curve.y = {-30, -30};
        panel.curves.push_back(std::move(curve));
        content.panels.push_back(std::move(panel));
        for (const double scale : {1.0, 1.25, 1.5, 1.75, 2.0, 2.25}) {
            const auto units = [&](double n) { return static_cast<int>(std::lround(n * scale)); };
            const HFONT font = CreateFontW(-units(11), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                           DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                                           ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
            SIZE needs{};
            const auto alone = inked({units(300), units(40)}, [&](HDC dc) {
                const auto old = SelectObject(dc, font);
                GetTextExtentPoint32W(dc, name.c_str(), static_cast<int>(name.size()), &needs);
                SetBkMode(dc, TRANSPARENT);
                SetTextColor(dc, GetSysColor(COLOR_WINDOWTEXT));
                TextOutW(dc, 0, units(10), name.c_str(), static_cast<int>(name.size()));
                SelectObject(dc, old);
            });
            // Narrower than any window's plot, the least window's, a wide one.
            for (const int width : {400, 520, 1200}) {
                HWND window =
                    CreateWindowExW(0, win::plot_class, L"", WS_CHILD | WS_VISIBLE, 0, 0,
                                    units(width), units(200), host, nullptr, module, nullptr);
                require(window != nullptr, "curve names: no plot");
                win::ResponsePlot plot;
                plot.attach(window, {});
                plot.set_style(font, scale, false);
                plot.show(content);
                // As it paints, whatever part of it the screen shows.
                const auto drawn = inked({units(width), units(200)}, [&](HDC dc) {
                    SendMessageW(window, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT);
                });
                plot.detach();
                DestroyWindow(window);
                // A name with room for all of it starts its own width, and 6
                // units of space, before the edge: clear of its line's sample.
                const bool fits =
                    convolver::view::end_label_room(needs.cx / scale, width) * scale > needs.cx - 1;
                const int edge = units(width) - units(6), from = edge - needs.cx;
                int last = units(width) - 3;
                while (last > 0 && !drawn[static_cast<std::size_t>(last)])
                    --last;
                const std::string at = "curve names: '" + utf8(name) + "' at " +
                                       std::to_string(width) + " wide and " +
                                       std::to_string(scale) + ", needing " +
                                       std::to_string(needs.cx) + (fits ? ", whole" : ", cut");
                std::cout << at << '\n';
                require(last < edge && last > edge - units(14), at + ": its last column is " +
                                                                    std::to_string(last) + " of " +
                                                                    std::to_string(units(width)));
                require(fits || (width < 1200 && name != L"Right"), at + ": cut where it has room");
                bool same = true;
                for (int x = 0; fits && x < needs.cx; ++x)
                    same = same && drawn[static_cast<std::size_t>(from + x)] ==
                                       alone[static_cast<std::size_t>(x)];
                require(same, at + ": not drawn as the whole name is");
            }
            DeleteObject(font);
        }
    }
    DestroyWindow(host);
    win::ResponsePlot::unregister_class(module);
}

// PLUG-125: Tab reaches every radio button, the ones not chosen included. A
// speaker chosen in Response's legend from the keyboard keeps the focus, and
// Tab goes on from it; when the legend changes to other speakers, Tab still
// finds the window's controls.
void radio_keys() {
    std::error_code ignored;
    std::filesystem::remove(convolver::view::response_preferences_path(), ignored);
    SurroundCrossover session; // In 1 reaches Out 1, 3 and 5, and In 2 the others.
    IPlugView* view = session.c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue &&
                view->setFrame(&session.frame) == kResultTrue,
            "legend: view");
    HWND host = host_window(size.getWidth(), size.getHeight());
    require(view->attached(host, kPlatformTypeHWND) == kResultOk, "legend: attach");
    HWND shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    require(shown != nullptr, "legend: no window");
    show_and_wait_for_response(shown);
    const auto entry = [&](int i) { return item(shown, win::response_legend_first + i); };
    HWND first = entry(0), second = entry(1), third = entry(2);
    require(IsWindowVisible(second) && checked(first) && !checked(second),
            "legend: the first speaker is not the one selected");
    SetFocus(second);
    SendMessageW(second, WM_KEYDOWN, VK_SPACE, 1);
    SendMessageW(second, WM_KEYUP, VK_SPACE, static_cast<LPARAM>(0xC0000001u));
    pump();
    require(text(item(shown, win::response_headline)).starts_with(L"Out 3: "),
            "legend: Space chose " + utf8(text(item(shown, win::response_headline))));
    require(entry(1) == second && GetFocus() == second,
            "legend: the chosen speaker's button lost the focus");
    require(checked(second) && !checked(first) && !checked(third),
            "legend: more than the chosen speaker is selected, or not that one");
    SendMessageW(second, WM_KEYDOWN, VK_TAB, 0);
    pump();
    require(GetFocus() == third, "legend: Tab from the chosen speaker");

    // PLUG-119: Plot options ends the row above the legend.
    SetFocus(item(shown, win::response_input));
    for (HWND next : {item(shown, win::response_options), first, second, third}) {
        SendMessageW(GetFocus(), WM_KEYDOWN, VK_TAB, 0);
        pump();
        require(GetFocus() == next, "legend: Tab does not reach every speaker");
    }
    require(checked(second) && !checked(first) && !checked(third) &&
                text(item(shown, win::response_headline)).starts_with(L"Out 3: "),
            "legend: Tab alone chose " + utf8(text(item(shown, win::response_headline))));

    // In 2 reaches other speakers: their buttons replace the focused one.
    HWND inputs = item(shown, win::response_input);
    SendMessageW(inputs, CB_SETCURSEL, 1, 0);
    SendMessageW(shown, WM_COMMAND, MAKEWPARAM(win::response_input, CBN_SELCHANGE),
                 reinterpret_cast<LPARAM>(inputs));
    pump();
    require(!IsWindow(third) && text(entry(0)) == L"Out 2" && checked(entry(0)),
            "legend: Input 2's speakers: " + utf8(text(entry(0))));
    HWND left = GetFocus();
    require(left != nullptr, "legend: the focus left the window");
    SendMessageW(left, WM_KEYDOWN, VK_TAB, 0);
    require(GetFocus() == GetNextDlgTabItem(shown, nullptr, FALSE),
            "legend: Tab after the focused speaker went");

    // Impulse's Start and Whole are two such buttons.
    HWND views = item(shown, win::response_view), start = item(shown, win::response_start);
    const auto impulse =
        std::ranges::find(convolver::view::response_views, convolver::view::ResponseView::impulse);
    select_response_view(shown, views,
                         static_cast<WPARAM>(impulse - convolver::view::response_views.begin()));
    pump();
    HWND whole = item(shown, win::response_whole);
    SetFocus(start);
    SendMessageW(start, WM_KEYDOWN, VK_TAB, 0);
    pump();
    require(IsWindowVisible(start) && GetFocus() == whole, "legend: Tab from Start to Whole");
    require(checked(start) && !checked(whole), "legend: Tab alone chose Whole");
    click(whole);
    require(checked(whole) && !checked(start) && checked(entry(0)),
            "legend: Whole cleared the chosen speaker");
    // So are the bar's workspaces.
    HWND bar = item(shown, win::workspace_first);
    SetFocus(bar);
    for (int i = 1; i < static_cast<int>(convolver::view::workspaces.size()); ++i) {
        SendMessageW(GetFocus(), WM_KEYDOWN, VK_TAB, 0);
        pump();
        require(GetFocus() == item(shown, win::workspace_first + i),
                "Tab does not reach workspace " + std::to_string(i + 1));
    }
    require(checked(bar) && IsWindowVisible(start), "Tab alone changed the workspace");

    require(view->removed() == kResultOk, "legend: remove");
    view->release();
    DestroyWindow(host);
    std::filesystem::remove(convolver::view::response_preferences_path(), ignored);
    session.close();
}

// EDGE-2: the user resizes the window where the host lets them. The host
// asks checkSizeConstraint() for each size while the edge is dragged, then
// gives it (onSize): the window takes a width of 560 units or more and
// a height no shorter than its least (PLUG-110: from its controls, never
// from what they show); the plot takes the extra height and width, and
// gives up height first, down to its least; the user's size is remembered for the next window, a
// host's is not.
// Presses `button` in the next dialog this thread shows, once it is up, as
// the user does; `shown` says that there was one.
struct Answer {
    explicit Answer(int button) {
        pressed = button;
        shown = false;
        timer = SetTimer(nullptr, 0, 20, press);
    }
    ~Answer() {
        KillTimer(nullptr, timer);
    }
    Answer(const Answer&) = delete;
    Answer& operator=(const Answer&) = delete;
    static void CALLBACK press(HWND, UINT, UINT_PTR, DWORD) {
        EnumThreadWindows(
            GetCurrentThreadId(),
            [](HWND window, LPARAM) -> BOOL {
                wchar_t kind[16] = {};
                GetClassNameW(window, kind, 16);
                if (std::wstring(kind) != L"#32770" || !IsWindowVisible(window))
                    return TRUE;
                shown = true;
                PostMessageW(window, TDM_CLICK_BUTTON, static_cast<WPARAM>(pressed), 0);
                if (const auto change = std::exchange(meanwhile, nullptr))
                    change();
                return FALSE;
            },
            0);
    }
    UINT_PTR timer = 0;
    static inline int pressed = 0;
    static inline bool shown = false;
    static inline std::function<void()> meanwhile; // Once, before the first answer arrives.
};

// Closes the view `open` from inside a modal loop, as a host may.
struct Closing {
    static void CALLBACK close(HWND, UINT, UINT_PTR id, DWORD) {
        KillTimer(nullptr, id);
        if (IPlugView* going = std::exchange(open, nullptr)) {
            going->removed();
            going->release();
        }
    }
    static inline IPlugView* open = nullptr;
};

// EDGE-20: the Outputs panel. Each control sends the plug-in one change, which
// the row, the Adjust box, the bar and the other views then show, and nothing
// moves under the pointer.
void outputs_panel(const fs::path& picture) {
    std::error_code ignored;
    fs::remove(convolver::view::response_preferences_path(), ignored);
    SurroundCrossover session;
    Resizing frame(session.frame);
    IPlugView* view = session.c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue && view->setFrame(&frame) == kResultTrue,
            "outputs: view");
    HWND host = host_window(size.getWidth(), size.getHeight());
    frame.host = host;
    require(view->attached(host, kPlatformTypeHWND) == kResultOk, "outputs: attach");
    HWND shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    require(shown != nullptr, "outputs: no window");
    show_workspace(shown, convolver::view::Workspace::speakers);
    play(session.p, .25f, 3, 6);
    tick(shown, win::refresh_timer);
    const auto part = [&](int i, int which) { return output_part(shown, i, which); };
    const auto held = [&] {
        const auto report = session.c.report();
        require(report.has_value(), "outputs: no report");
        return report->speaker_settings;
    };
    const auto line = [&] { return text(item(shown, win::output_line)); };
    HWND heading = item(shown, win::adjust_heading), trim = item(shown, win::adjust_trim);
    HWND delay = item(shown, win::adjust_delay), name = item(shown, win::adjust_name);
    HWND list = item(shown, win::outputs_list), reset_one = item(shown, win::reset_one);
    HWND reset_all = item(shown, win::reset_all), clear_solo = item(shown, win::clear_solo);
    require(checked(part(0, win::output_select)) && text(heading) == L"Adjust Out 1" &&
                text(trim) == L"0.0" && !IsWindowEnabled(reset_one) &&
                !IsWindowEnabled(reset_all) && !IsWindowEnabled(clear_solo),
            "outputs: at first: " + utf8(text(heading)));
    require(row_words(shown, 0).find(L"dBFS now") != std::wstring::npos &&
                row_words(shown, 0).ends_with(L"\nIn 1"),
            "outputs: a row: " + utf8(row_words(shown, 0)));

    // Selecting: the button, or anywhere on the row.
    click(part(4, win::output_select));
    require(checked(part(4, win::output_select)) && !checked(part(0, win::output_select)) &&
                text(heading) == L"Adjust Out 5",
            "outputs: selecting: " + utf8(text(heading)));
    RECT second = own_rect(part(1, win::output_select));
    MapWindowPoints(nullptr, list, reinterpret_cast<POINT*>(&second), 2);
    SendMessageW(list, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(150, second.bottom + 10));
    pump();
    require(checked(part(1, win::output_select)) && GetFocus() == part(1, win::output_select),
            "outputs: a click on a row's words");

    // Tab goes through a row, to the next one, scrolling the list to it, and
    // from the last to the Adjust box; it selects nothing.
    SetFocus(part(1, win::output_select));
    for (HWND next :
         {part(1, win::output_mute), part(1, win::output_solo), part(2, win::output_select)}) {
        SendMessageW(GetFocus(), WM_KEYDOWN, VK_TAB, 0);
        pump();
        require(GetFocus() == next, "outputs: Tab through the rows");
    }
    require(!in_view(part(5, win::output_solo), list), "outputs: six rows without scrolling");
    SetFocus(part(5, win::output_solo));
    pump();
    require(in_view(part(5, win::output_solo), list) && !in_view(part(0, win::output_solo), list),
            "outputs: the list did not scroll to the focus");
    SendMessageW(GetFocus(), WM_KEYDOWN, VK_TAB, 0);
    pump();
    require(GetFocus() == name && checked(part(1, win::output_select)),
            "outputs: Tab from the last row");

    // Mute and Solo.
    const RECT mute_at = own_rect(part(4, win::output_mute));
    click(part(4, win::output_mute));
    require(checked(part(4, win::output_mute)) && held().settings && (*held().settings)[4].muted &&
                row_words(shown, 4).find(L"muted") != std::wstring::npos &&
                text(item(shown, win::workspace_first + 1)) == L"\u2022 Outputs" &&
                tip_text(shown, item(shown, win::workspace_first + 1)) == L"Out 5 is muted.",
            "outputs: Mute: " + utf8(row_words(shown, 4)));
    click(part(5, win::output_solo));
    require(held().soloed == std::vector<std::size_t>{5} && IsWindowEnabled(clear_solo) &&
                line().find(L"Out 6 is soloed") != std::wstring::npos &&
                !IsWindowVisible(item(shown, win::problem_headline)) &&
                same_rect(own_rect(part(4, win::output_mute)), mute_at) &&
                row_words(shown, 0).find(L"another is soloed") != std::wstring::npos,
            "outputs: Solo: " + utf8(line()));
    if (!picture.empty())
        keep_picture(host, beside(picture, "-outputs"));
    // Every other view says so in the problems area, with its button.
    show_workspace(shown, convolver::view::Workspace::details);
    require(IsWindowVisible(item(shown, win::problem_headline)) &&
                text(item(shown, win::problem_headline)).find(L"Out 6 is soloed") == 0 &&
                text(item(shown, win::problem_fix)) == L"Clear Solo",
            "outputs: a solo from Details: " + utf8(text(item(shown, win::problem_headline))));
    if (!picture.empty())
        keep_picture(host, beside(picture, "-solo"));
    click(item(shown, win::problem_fix));
    require(held().soloed.empty() && !IsWindowVisible(item(shown, win::problem_headline)),
            "outputs: Clear Solo in the problems area");
    show_workspace(shown, convolver::view::Workspace::speakers);
    click(part(5, win::output_solo));
    SetFocus(clear_solo);
    click(clear_solo);
    require(held().soloed.empty() && !IsWindowEnabled(clear_solo) && GetFocus() != clear_solo &&
                GetFocus() != nullptr,
            "outputs: Clear Solo kept the focus it can no longer use");

    // The speaker chosen in Response's legend is the row selected here, and in
    // view.
    SendMessageW(list, WM_VSCROLL, SB_PAGEUP, 0);
    SendMessageW(list, WM_VSCROLL, SB_PAGEUP, 0);
    require(!in_view(part(4, win::output_solo), list), "outputs: the list did not scroll up");
    show_and_wait_for_response(shown);
    click(item(shown, win::response_legend_first + 2)); // In 1 reaches Out 1, 3 and 5.
    show_workspace(shown, convolver::view::Workspace::speakers);
    require(text(heading) == L"Adjust Out 5" && checked(part(4, win::output_select)) &&
                in_view(part(4, win::output_solo), list),
            "outputs: the legend's speaker: " + utf8(text(heading)));

    // The Adjust box: Return sets, Escape puts back, a refusal says why.
    type(trim, L"-3");
    require((*held().settings)[4].trim_db == -3 && text(trim) == L"\u22123.0" &&
                row_words(shown, 4).find(L"\u22123.0 dB") != std::wstring::npos,
            "outputs: Trim: " + utf8(text(trim)));
    type(trim, L"2");
    require((*held().settings)[4].trim_db == -3 && text(trim) == L"\u22123.0" &&
                line().find(L"Trim only lowers a speaker") != std::wstring::npos,
            "outputs: a trim above 0: " + utf8(line()));
    if (!picture.empty())
        keep_picture(host, beside(picture, "-trim"));
    SetWindowTextW(trim, L"-9");
    SendMessageW(trim, WM_KEYDOWN, VK_ESCAPE, 0);
    pump();
    require((*held().settings)[4].trim_db == -3 && text(trim) == L"\u22123.0" &&
                line().find(L"Trim only") == std::wstring::npos,
            "outputs: Escape: " + utf8(text(trim)));
    // Leaving the box sets it for the speaker it was typed for.
    SetFocus(delay);
    SetWindowTextW(delay, L"0.5");
    click(part(0, win::output_select));
    require((*held().settings)[4].delay_ms == .5 && (*held().settings)[0].delay_ms == 0 &&
                text(delay) == L"0",
            "outputs: a delay left for another row: " + utf8(text(delay)));
    // Refused as the box is left, it is said until the next thing done.
    SetFocus(trim);
    SetWindowTextW(trim, L"4");
    click(part(3, win::output_select));
    require(text(heading) == L"Adjust Out 4" &&
                line().find(L"Trim only lowers a speaker") != std::wstring::npos,
            "outputs: a refusal lost with the click that caused it: " + utf8(line()));
    click(part(4, win::output_select));
    require(line().find(L"Trim only") == std::wstring::npos, "outputs: a refusal stayed");
    require(text(delay) == L"0.5" && text(item(shown, win::adjust_delay_other)) == L"24 samples",
            "outputs: Delay: " + utf8(text(delay)));
    const auto choose = [&](int id, int choice) {
        HWND menu = item(shown, id);
        SendMessageW(menu, CB_SETCURSEL, static_cast<WPARAM>(choice), 0);
        SendMessageW(GetParent(menu), WM_COMMAND, MAKEWPARAM(id, CBN_SELCHANGE),
                     reinterpret_cast<LPARAM>(menu));
        pump();
    };
    choose(win::adjust_delay_unit, 1);
    require(text(delay) == L"24" && text(item(shown, win::adjust_delay_other)) == L"0.5 ms",
            "outputs: in samples: " + utf8(text(item(shown, win::adjust_delay_other))));
    type(delay, L"48");
    require((*held().settings)[4].delay_ms == 1, "outputs: 48 samples");
    choose(win::adjust_delay_unit, 0);
    choose(win::adjust_polarity, 1);
    require((*held().settings)[4].inverted &&
                row_words(shown, 4).find(L"inverted") != std::wstring::npos,
            "outputs: Polarity: " + utf8(row_words(shown, 4)));
    // A list left open while another output comes to be adjusted.
    {
        HWND menu = item(shown, win::adjust_polarity);
        const auto notify = [&](int code) {
            SendMessageW(GetParent(menu), WM_COMMAND, MAKEWPARAM(win::adjust_polarity, code),
                         reinterpret_cast<LPARAM>(menu));
        };
        notify(CBN_DROPDOWN);
        click(part(0, win::output_select));
        SendMessageW(menu, CB_SETCURSEL, 1, 0);
        notify(CBN_SELENDOK);
        notify(CBN_CLOSEUP);
        require(!(*held().settings)[0].inverted && SendMessageW(menu, CB_GETCURSEL, 0, 0) == 0,
                "outputs: Polarity chosen for another output");
        click(part(4, win::output_select));
    }
    type(name, L"Left treble");
    require(text(heading) == L"Adjust Left treble" &&
                text(part(4, win::output_select)) == L"Left treble \u00B7 Out 5" &&
                text(item(shown, win::workspace_first + 1)) == L"\u2022 Speakers",
            "outputs: Name: " + utf8(text(heading)));
    // Renamed with nothing else in its row changed.
    type(name, L"Right treble");
    type(name, L"Left treble");
    require(msaa_name(part(4, win::output_select)) == text(part(4, win::output_select)),
            "outputs: a renamed speaker is read as " +
                utf8(msaa_name(part(4, win::output_select))));
    if (!picture.empty())
        keep_picture(host, beside(picture, "-adjusted"));

    // Reset asks first; Cancel leaves everything.
    {
        const Answer cancel(IDCANCEL);
        click(reset_one);
        require(Answer::shown && (*held().settings)[4].inverted, "outputs: Cancel reset it");
    }
    // What the question named changed before the answer: asked again.
    {
        const Answer yes(IDYES);
        Answer::meanwhile = [&] {
            Answer::pressed = IDCANCEL;
            convolver::OutputEdit edit;
            edit.kind = convolver::OutputEdit::Kind::mute;
            edit.output = 3;
            edit.on = true;
            require(session.c.edit_outputs(edit).empty(), "outputs: a mute under a question");
        };
        click(reset_all);
        require(!Answer::meanwhile && (*held().settings)[3].muted && (*held().settings)[4].inverted,
                "outputs: a reset lifted a mute it had not named");
    }
    {
        const Answer yes(IDYES);
        click(reset_one);
        require(Answer::shown && !(*held().settings)[4].inverted && !(*held().settings)[4].muted &&
                    (*held().settings)[4].name == "Left treble" && !IsWindowEnabled(reset_one),
                "outputs: Reset Alignment");
    }
    // The box: ticking it is one click, unticking it asks.
    HWND never = item(shown, win::never_unfiltered);
    click(never);
    require(checked(never) && held().never_unfiltered == true, "outputs: the box");
    {
        const Answer cancel(IDCANCEL);
        click(never);
        require(Answer::shown && checked(never) && held().never_unfiltered == true,
                "outputs: Cancel unticked the box");
    }
    {
        const Answer yes(IDYES);
        click(never);
        require(Answer::shown && !checked(never) && held().never_unfiltered == false,
                "outputs: the box unticked");
    }
    // Refused (here the processor is out of reach), it must not stay ticked.
    session.p.disconnect(&session.c);
    session.c.disconnect(&session.p);
    click(never);
    require(!checked(never) && !line().empty(), "outputs: a refused box stayed ticked");
    require(session.p.connect(&session.c) == kResultOk &&
                session.c.connect(&session.p) == kResultOk,
            "outputs: connecting again");
    tick(shown, win::refresh_timer);
    // While Bypass is on, the description's line says the alignment stays.
    click(part(2, win::output_mute));
    session.c.setParamNormalized(bypass_id, 1.0);
    tick(shown, win::refresh_timer);
    require(text(item(shown, win::watch_note)).find(L"still applies while bypassed") !=
                std::wstring::npos,
            "outputs: under Bypass: " + utf8(text(item(shown, win::watch_note))));
    session.c.setParamNormalized(bypass_id, 0.0);
    tick(shown, win::refresh_timer);

    // Closing the window while a question shows answers it with Cancel.
    {
        Closing::open = view;
        SetTimer(nullptr, 0, 50, Closing::close);
        SendMessageW(reset_all, BM_CLICK, 0, 0);
        pump();
        require(!Closing::open && (*held().settings)[2].muted,
                "outputs: the window closed under a question");
    }
    DestroyWindow(host);
    fs::remove(convolver::view::response_preferences_path(), ignored);
    session.close();
}

// EDGE-2: Speakers in a column of its own beside Response, where the user asks
// for it and both fit: from the box at the bar's end, through widths across
// the one where they fit, with the selection, the focus and the scroll
// positions kept, and at several display scales. EDGE-20: the input's peak.
void speakers_beside(const fs::path& picture) {
    using convolver::view::Workspace;
    std::error_code ignored;
    fs::remove(convolver::view::response_preferences_path(), ignored);
    SurroundCrossover session;
    Resizing frame(session.frame);
    IPlugView* view = nullptr;
    HWND host = nullptr, shown = nullptr;
    const auto open = [&] {
        ViewRect size;
        view = session.c.createView(ViewType::kEditor);
        require(view && view->getSize(&size) == kResultTrue &&
                    view->setFrame(&frame) == kResultTrue,
                "beside: view");
        host = host_window(size.getWidth(), size.getHeight());
        frame.host = host;
        require(view->attached(host, kPlatformTypeHWND) == kResultOk, "beside: attach");
        shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
        require(shown != nullptr, "beside: no window");
    };
    open();
    double scale = GetDpiForWindow(shown) / 96.0;
    const auto units = [&](double u) { return static_cast<int>(std::lround(u * scale)); };
    const auto resize = [&](double wide, double high) {
        ViewRect asked(0, 0, units(wide), units(high));
        require(view->checkSizeConstraint(&asked) == kResultTrue &&
                    frame.resizeView(view, &asked) == kResultTrue,
                "beside: resize");
        pump();
    };
    const auto at = [&](int id) { return own_rect(item(shown, id)); };
    const auto visible = [&](int id) { return IsWindowVisible(item(shown, id)) != FALSE; };
    const int response = win::workspace_first, speakers = response + 1, reverb = speakers + 1,
              details = reverb + 1;
    const auto both = [&] { return visible(win::response_plot) && visible(win::outputs_list); };
    const auto pane = [&] { return item(shown, win::workspace_pane); };
    HWND box = item(shown, win::speakers_beside);
    const auto trim = [&] { return item(shown, win::adjust_trim); };

    // Not offered where both do not fit.
    show_and_wait_for_response(shown);
    require(!visible(win::speakers_beside) && visible(speakers), "beside: offered at 560 units");
    resize(1200, 760);
    require(visible(win::speakers_beside) && !checked(box) && visible(win::response_plot) &&
                !visible(win::outputs_list),
            "beside: not offered at 1,200 units");
    const RECT box_then = at(win::speakers_beside), alone = at(win::response_plot);
    require(text(box) == L"Outputs beside Response" && box_then.left > at(details).right &&
                box_then.right <= own_rect(shown).right,
            "beside: the box: " + utf8(text(box)));

    // Ticked: both, each in its own column; the bar without Speakers; the box
    // where it was.
    click(box);
    require(checked(box) && both() && !visible(speakers) && visible(details) &&
                checked(item(shown, response)) && same_rect(at(win::speakers_beside), box_then),
            "beside: ticked");
    play(session.p, .25f, 3, 6);
    tick(shown, win::refresh_timer);
    require(text(item(shown, win::output_input)) == L"Input peak \u221212.0 dBFS on In 1" &&
                visible(win::output_input),
            "beside: the input's peak: " + utf8(text(item(shown, win::output_input))));
    if (!picture.empty())
        keep_picture(host, beside(picture, "-beside"));
    // Every control of Speakers right of Response's, and nothing over another
    // or past the margin.
    const auto columns = [&](const std::string& where) {
        const RECT plot = at(win::response_plot), list = at(win::outputs_list);
        const RECT room = own_rect(pane());
        require(both() && plot.right < list.left && plot.right - plot.left >= units(520) - 1 &&
                    std::abs(plot.right + units(20) - list.left) <= 1,
                "beside: the columns " + where + ": the plot " +
                    std::to_string(plot.right - plot.left) + " wide, the list from " +
                    std::to_string(list.left) + " after " + std::to_string(plot.right));
        std::vector<int> ids{win::output_summary,
                             win::clear_peaks,
                             win::output_input,
                             win::never_unfiltered,
                             win::clear_solo,
                             win::reset_all,
                             win::outputs_list,
                             win::output_line,
                             win::adjust_heading,
                             win::reset_one,
                             win::adjust_name_label,
                             win::adjust_name,
                             win::adjust_polarity_label,
                             win::adjust_polarity,
                             win::adjust_trim_label,
                             win::adjust_trim,
                             win::adjust_trim_unit,
                             win::adjust_delay_label,
                             win::adjust_delay,
                             win::adjust_delay_unit,
                             win::adjust_delay_other};
        for (std::size_t i = 0; i < ids.size(); ++i) {
            const RECT a = at(ids[i]);
            require(a.left >= list.left && a.right <= list.right && a.right > a.left &&
                        a.right <= room.right,
                    "beside: control " + std::to_string(ids[i]) + " outside its column " + where);
            for (std::size_t k = 0; k < i; ++k) {
                RECT over{};
                const RECT b = at(ids[k]);
                require(!IntersectRect(&over, &a, &b),
                        "beside: controls " + std::to_string(ids[i]) + " and " +
                            std::to_string(ids[k]) + " overlap " + where);
            }
        }
        for (const int id : {win::never_unfiltered, win::clear_solo, win::reset_all,
                             win::clear_peaks, win::reset_one, win::speakers_beside}) {
            SIZE needs{};
            SendMessageW(item(shown, id), BCM_GETIDEALSIZE, 0, reinterpret_cast<LPARAM>(&needs));
            const RECT r = at(id);
            require(needs.cx <= r.right - r.left + 1,
                    "beside: " + std::to_string(id) + " is cut " + where);
        }
    };
    columns("at 1,200 units");

    // What Response opens or closes, and another view, move nothing in Speakers.
    const RECT adjust = at(win::adjust_heading), list_then = at(win::outputs_list);
    click(item(shown, win::response_more_toggle));
    select_response_view(shown, item(shown, win::response_view), 0);
    tick(shown, win::refresh_timer);
    SendMessageW(pane(), WM_VSCROLL, SB_TOP, 0);
    require(same_rect(at(win::adjust_heading), adjust) &&
                same_rect(at(win::outputs_list), list_then),
            "beside: Response moved Speakers");
    select_response_view(shown, item(shown, win::response_view), 1);
    click(item(shown, win::response_more_toggle));

    // The two show one selection.
    click(output_part(shown, 4, win::output_select));
    require(text(item(shown, win::adjust_heading)) == L"Adjust Out 5" &&
                checked(item(shown, win::response_legend_first + 2)),
            "beside: a row chosen");
    // A filter whose In 1 does not reach that row: it stays the one in both.
    const auto after_filter = [&](int input) {
        const HWND inputs = item(shown, win::response_input);
        const auto now = [&] { return SendMessageW(inputs, CB_GETCURSEL, 0, 0); };
        for (int i = 0; i < 400 && now() != input; ++i) {
            Sleep(25);
            pump();
            tick(shown, win::refresh_timer);
        }
        require(now() == input && text(item(shown, win::adjust_heading)) == L"Adjust Out 5",
                "beside: a new filter: In " + std::to_string(now() + 1) + ", " +
                    utf8(text(item(shown, win::adjust_heading))));
    };
    session.restore({0, 0, 1, 1, 1, 1});
    after_filter(1);
    require(checked(item(shown, win::response_legend_first + 2)), "beside: Out 5 not in both");
    resize(700, 760);
    resize(1200, 760);
    after_filter(1);
    // An Input chosen while too narrow for both stays as the window widens.
    resize(700, 760);
    const HWND inputs = item(shown, win::response_input);
    SendMessageW(inputs, CB_SETCURSEL, 0, 0);
    SendMessageW(shown, WM_COMMAND, MAKEWPARAM(win::response_input, CBN_SELCHANGE),
                 reinterpret_cast<LPARAM>(inputs));
    resize(1200, 760);
    tick(shown, win::refresh_timer);
    require(both() && SendMessageW(item(shown, win::response_input), CB_GETCURSEL, 0, 0) == 0 &&
                checked(item(shown, win::response_legend_first)) &&
                text(item(shown, win::adjust_heading)) == L"Adjust Out 1",
            "beside: an Input chosen while narrow: " +
                utf8(text(item(shown, win::adjust_heading))));
    click(output_part(shown, 4, win::output_select));
    session.restore({0, 1, 0, 1, 0, 1});
    after_filter(0);
    click(item(shown, win::response_legend_first + 1));
    require(text(item(shown, win::adjust_heading)) == L"Adjust Out 3" &&
                checked(output_part(shown, 2, win::output_select)),
            "beside: a curve chosen");

    // Across the width where both fit and back, with the focus in Speakers:
    // the workspace chosen stays, the focus waits on Speakers' button, and
    // what the column had comes back with it.
    SetFocus(trim());
    resize(700, 760);
    require(visible(win::response_plot) && !visible(win::outputs_list) && visible(speakers) &&
                checked(item(shown, response)) && !visible(win::speakers_beside) &&
                GetFocus() == item(shown, speakers),
            "beside: too narrow for both");
    resize(1200, 760);
    require(both() && GetFocus() == trim() && !visible(speakers) &&
                same_rect(at(win::speakers_beside), box_then) &&
                text(item(shown, win::adjust_heading)) == L"Adjust Out 3",
            "beside: wide again");
    columns("wide again");
    // With the focus elsewhere it stays there.
    HWND gain = setting(shown, 0, win::value);
    SetFocus(gain);
    resize(700, 760);
    resize(1200, 760);
    require(GetFocus() == gain, "beside: resizing took the focus");
    // The place each is scrolled to.
    resize(1200, 560);
    const auto place = [&] { return scroll_of(pane()).nPos; };
    require(scrolls(pane()), "beside: nothing to scroll at 560 units high");
    SendMessageW(pane(), WM_VSCROLL, SB_LINEDOWN, 0);
    const int beside_at = place();
    resize(700, 560);
    SendMessageW(pane(), WM_VSCROLL, SB_TOP, 0);
    resize(1200, 560);
    require(beside_at > 0 && place() == beside_at, "beside: scrolled to " +
                                                       std::to_string(place()) + ", not " +
                                                       std::to_string(beside_at));
    SendMessageW(pane(), WM_VSCROLL, SB_BOTTOM, 0);
    require(in_view(item(shown, win::output_line), pane()), "beside: the end out of reach");
    resize(1200, 760);

    // Reverb and Details have the workspace to themselves, and the bar stays as
    // it was.
    click(item(shown, reverb));
    require(!visible(win::response_plot) && !visible(win::outputs_list) && !visible(speakers) &&
                visible(win::match_loudness) && checked(item(shown, reverb)) &&
                same_rect(at(win::speakers_beside), box_then),
            "beside: Reverb");
    click(item(shown, details));
    require(!visible(win::response_plot) && !visible(win::outputs_list) && !visible(speakers) &&
                visible(win::title) && same_rect(at(win::speakers_beside), box_then),
            "beside: Details");
    // The sign Speakers' button carries is on Response's meanwhile.
    play(session.p, 4.f, 3, 6);
    tick(shown, win::refresh_timer);
    require(text(item(shown, response)) == L"\u26A0 Response" &&
                tip_text(shown, item(shown, response)).find(L"over full scale") !=
                    std::wstring::npos,
            "beside: the sign: " + utf8(text(item(shown, response))));
    click(item(shown, response));
    require(
        both() &&
            text(item(shown, win::output_input)).find(L"\u26A0 Input peak +12.0 dBFS on In 1") ==
                0 &&
            text(item(shown, win::output_line)).find(L"The input is over full scale too.") !=
                std::wstring::npos,
        "beside: the input over: " + utf8(text(item(shown, win::output_input))) + "; " +
            utf8(text(item(shown, win::output_line))));
    if (!picture.empty())
        keep_picture(host, beside(picture, "-beside-over"));
    click(item(shown, win::clear_peaks));

    // Every display scale, at the width where both just fit and well over it.
    const auto dpi = GetDpiForWindow(shown);
    for (const unsigned other : {120U, 144U, 192U, 216U}) {
        SendMessageW(shown, win::test_dpi, other, 0);
        pump();
        scale = other / 96.0;
        const auto where = "at " + std::to_string(other) + " dpi";
        columns(where);
        double without = 950, with = 1200;
        while (with - without > 1) {
            const double middle = std::round((with + without) / 2);
            resize(middle, 760);
            (both() ? with : without) = middle;
        }
        require(without > 950 && with < 1150,
                "beside: both fit from " + std::to_string(with) + " units " + where);
        resize(with, 760);
        columns("just fitting " + where);
        if (!picture.empty() && other == 144)
            keep_picture(host, beside(picture, "-beside-least"));
        resize(1200, 760);
    }
    SendMessageW(shown, win::test_dpi, dpi, 0);
    pump();
    scale = dpi / 96.0;
    resize(1200, 760);

    // Speakers chosen before the box is ticked comes back when it is cleared.
    click(box);
    require(!checked(box) && visible(win::response_plot) && !visible(win::outputs_list) &&
                std::abs(at(win::response_plot).right - alone.right) <= 1 && visible(speakers),
            "beside: cleared");
    // A plot this wide marks the other speakers too, and says their settings.
    convolver::OutputEdit lower;
    lower.kind = convolver::OutputEdit::Kind::trim;
    lower.output = 0;
    lower.value = -3;
    require(session.c.edit_outputs(lower).empty(), "beside: Trim");
    tick(shown, win::refresh_timer);
    if (!picture.empty())
        keep_picture(host, beside(picture, "-wide"));
    click(item(shown, speakers));
    click(box);
    require(both() && checked(item(shown, response)), "beside: ticked from Speakers");
    resize(700, 760);
    require(visible(win::outputs_list) && !visible(win::response_plot) &&
                checked(item(shown, speakers)),
            "beside: Speakers, chosen, in a narrow window");
    resize(1200, 760);

    // The next window opens so.
    view->removed();
    view->release();
    DestroyWindow(host);
    open();
    box = item(shown, win::speakers_beside);
    resize(1200, 760); // A small screen opens it narrower.
    require(checked(box) && both(), "beside: not remembered");
    click(box);
    require(
        !convolver::view::read_response_preferences(convolver::view::response_preferences_path())
             .beside,
        "beside: clearing it is not saved");
    view->removed();
    view->release();
    DestroyWindow(host);
    fs::remove(convolver::view::response_preferences_path(), ignored);
    session.close();
}

// The Choose Filter menu's items, each as it reads and is; a separator is
// empty.
struct FilterMenu {
    struct Item {
        int id = 0;
        std::wstring title;
        bool enabled = false, ticked = false;
    };
    std::vector<Item> items;
    // Or that of another button, `id`; `keys` choose from it.
    explicit FilterMenu(HWND shown, int id = win::choose,
                        const std::vector<WPARAM>& keys = {VK_ESCAPE}) {
        OpenMenu open(
            [this](HWND menu) {
                const auto handle = reinterpret_cast<HMENU>(SendMessageW(menu, MN_GETHMENU, 0, 0));
                for (int i = 0; i < GetMenuItemCount(handle); ++i) {
                    wchar_t title[256] = {};
                    const UINT at = static_cast<UINT>(i);
                    GetMenuStringW(handle, at, title, 256, MF_BYPOSITION);
                    const UINT state = GetMenuState(handle, at, MF_BYPOSITION);
                    items.push_back({static_cast<int>(GetMenuItemID(handle, i)), title,
                                     !(state & (MF_GRAYED | MF_DISABLED)),
                                     (state & MF_CHECKED) != 0});
                }
            },
            keys);
        if (id != win::choose) {
            click(item(shown, id));
            open.check("comparison: a button's menu");
            return;
        }
        // As the split button's arrow does.
        NMBCDROPDOWN arrow{};
        arrow.hdr = {item(shown, win::choose), win::choose, BCN_DROPDOWN};
        SendMessageW(shown, WM_NOTIFY, win::choose, reinterpret_cast<LPARAM>(&arrow));
        open.check("comparison: Choose Filter's arrow");
    }
    // The item whose title starts so, or null.
    const Item* find(const std::wstring& title) const {
        const auto found = std::ranges::find_if(
            items, [&](const Item& each) { return each.title.starts_with(title); });
        return found == items.end() ? nullptr : &*found;
    }
};

// Types `name` in the box for a filter's name once it shows, and presses
// `button`; `was` is what it held.
struct NameBox {
    NameBox(std::wstring name, int button) {
        typed = std::move(name);
        pressed = button;
        was.clear();
        timer = SetTimer(nullptr, 0, 20, answer);
    }
    ~NameBox() {
        KillTimer(nullptr, timer);
    }
    NameBox(const NameBox&) = delete;
    NameBox& operator=(const NameBox&) = delete;
    static void CALLBACK answer(HWND, UINT, UINT_PTR, DWORD) {
        HWND box = nullptr;
        EnumThreadWindows(
            GetCurrentThreadId(),
            [](HWND window, LPARAM found) -> BOOL {
                HWND edit = FindWindowExW(window, nullptr, L"EDIT", nullptr);
                if (!edit || GetParent(edit) != window || !IsWindowVisible(window) ||
                    !GetDlgItem(window, IDCANCEL))
                    return TRUE;
                *reinterpret_cast<HWND*>(found) = edit;
                return FALSE;
            },
            reinterpret_cast<LPARAM>(&box));
        if (!box || !was.empty())
            return;
        was = text(box);
        focused = GetFocus() == box;
        SetWindowTextW(box, typed.c_str());
        // Return presses the button that names, Escape Cancel.
        PostMessageW(box, WM_KEYDOWN, pressed == IDOK ? VK_RETURN : VK_ESCAPE, 1);
    }
    UINT_PTR timer = 0;
    static inline std::wstring typed, was;
    static inline int pressed = 0;
    static inline bool focused = false;
};

// EDGE-4: two filters compared in the window a host opens, from the menu that
// adds the second to the one that removes it: each is heard by pressing its
// side, what the window says is what the processor reports, a refusal says
// why, and nothing is cut or moves as they switch. editor_tests.mm has the
// Mac window's.
void comparison(const fs::path& picture) {
    std::error_code ignored;
    fs::remove(convolver::view::response_preferences_path(), ignored);
    TwoFilters session(fs::path("vst3-window-comparison"));
    Controller& c = session.c;
    IPlugView* view = c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue &&
                view->setFrame(&session.frame) == kResultTrue,
            "comparison: view");
    HWND host = host_window(size.getWidth(), size.getHeight());
    require(view->attached(host, kPlatformTypeHWND) == kResultOk, "comparison: attach");
    HWND shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    require(shown != nullptr, "comparison: no window");
    const auto settle = [&] {
        play(session.p, .25f, 40, 2);
        tick(shown, win::refresh_timer);
    };
    settle();
    const std::array<HWND, 2> play_side{item(shown, win::compare_play_first),
                                        item(shown, win::compare_play_first + 1)};
    const std::array<HWND, 2> playing{item(shown, win::compare_playing_first),
                                      item(shown, win::compare_playing_first + 1)};
    const std::array<HWND, 2> detail{item(shown, win::compare_detail_first),
                                     item(shown, win::compare_detail_first + 1)};
    HWND question = item(shown, win::compare_question), levels = item(shown, win::match_levels);
    HWND timing = item(shown, win::match_timing);
    const auto line = [&] { return text(item(shown, win::description)); };
    const auto says = [&](const std::string& what) {
        return "comparison: " + what + ": " + utf8(text(playing[0])) + " | " +
               utf8(text(play_side[0])) + " | " + utf8(text(playing[1])) + " | " +
               utf8(text(play_side[1])) + " | " + utf8(line());
    };
    const auto choose = [&](const std::wstring& title) {
        const FilterMenu menu(shown);
        const auto* found = menu.find(title);
        require(found && found->enabled, "comparison: no item " + utf8(title));
        SendMessageW(shown, WM_COMMAND, static_cast<WPARAM>(found->id), 0);
        pump();
    };
    const auto keep = [&](const char* part) {
        if (!picture.empty())
            keep_picture(host, beside(picture, part));
    };
    {
        const FilterMenu menu(shown);
        const auto* add = menu.find(L"Compare With Another Filter\u2026");
        const auto* none = menu.find(L"Compare With No Filter");
        require(add && add->enabled && none && none->enabled && !menu.find(L"Remove") &&
                    menu.find(L"Choose File\u2026"),
                "comparison: the menu with one filter");
    }
    const RECT opened = own_rect(shown);
    require(!IsWindowVisible(question) && !IsWindowVisible(play_side[1]),
            "comparison: shown with one filter");

    // The second, beside the first, which plays on.
    const auto two = session.two.u8string();
    require(c.load_file({two.begin(), two.end()}, convolver::FileLoad::beside),
            "comparison: the second");
    settle();
    require(IsWindowVisible(question) && session.plays() == "A" &&
                text(question) == L"Which do you prefer?" &&
                text(playing[0]) == L"\u2713 Playing A \u00B7 one.wav" &&
                IsWindowVisible(playing[0]) && !IsWindowVisible(play_side[0]) &&
                text(play_side[1]) == L"Play B \u00B7 two.wav" && IsWindowVisible(play_side[1]) &&
                IsWindowEnabled(play_side[1]) && !IsWindowVisible(playing[1]),
            says("two filters"));
    require(line().starts_with(L"Click A or B to hear it."), says("what to do"));
    require(checked(levels) && !IsWindowVisible(timing) &&
                text(detail[1]).starts_with(L"matched \u2212"),
            "comparison: matched: " + utf8(text(detail[1])));
    require(tip_text(shown, play_side[1]).find(L"two.wav") != std::wstring::npos &&
                !tip_text(shown, levels).empty(),
            "comparison: tooltips");
    keep("-comparison");

    // Everything has its room, and keeps its place as the filters switch.
    HWND bar = item(shown, win::workspace_first);
    const auto room = [&] {
        std::vector<HWND> parts{question, levels, item(shown, win::description), bar};
        for (std::size_t i = 0; i < 2; ++i) {
            parts.push_back(IsWindowVisible(playing[i]) ? playing[i] : play_side[i]);
            parts.push_back(detail[i]);
        }
        for (HWND part : parts) {
            const RECT at = own_rect(part), whole = own_rect(shown);
            require(at.left >= whole.left && at.right <= whole.right && at.bottom <= whole.bottom &&
                        needs(part).cx <= at.right - at.left,
                    "comparison: cut: " + utf8(text(part)));
            for (HWND other : parts) {
                const RECT next = own_rect(other);
                RECT both{};
                require(part == other || !IntersectRect(&both, &at, &next),
                        "comparison: overlap: " + utf8(text(part)) + " and " + utf8(text(other)));
            }
        }
    };
    room();
    const RECT side = own_rect(play_side[1]), bar_at = own_rect(bar);

    // So it does in the least window, without scrolling.
    {
        ViewRect least(0, 0, size.getWidth(), 10);
        require(view->checkSizeConstraint(&least) == kResultTrue &&
                    view->onSize(&least) == kResultTrue,
                "comparison: the least height");
        pump();
        room();
        require(!scrolls(item(shown, win::body_pane)), "comparison: the least window scrolls");
        keep("-comparison-least");
        require(view->onSize(&size) == kResultTrue && same_rect(own_rect(bar), bar_at),
                "comparison: the height back");
        pump();
    }

    // Pressing a side plays it, with the keyboard too. The focus stays on the
    // pair, so pressing again goes back.
    SetFocus(play_side[1]);
    SendMessageW(play_side[1], WM_KEYDOWN, VK_SPACE, 1);
    SendMessageW(play_side[1], WM_KEYUP, VK_SPACE, 1);
    settle();
    require(session.plays() == "B" && text(playing[1]) == L"\u2713 Playing B \u00B7 two.wav" &&
                IsWindowVisible(playing[1]) && text(play_side[0]) == L"Play A \u00B7 one.wav" &&
                GetFocus() == play_side[0],
            says("B"));
    require(text(item(shown, win::filter_name)) == L"two.wav" && !line().empty() &&
                !line().starts_with(L"Click"),
            says("the name and the line once pressed"));
    room();
    const RECT other_side = own_rect(play_side[0]);
    require(same_rect(own_rect(bar), bar_at) && other_side.top == side.top &&
                other_side.right - other_side.left == side.right - side.left &&
                other_side.right < side.left,
            "comparison: moved as it switched");
    keep("-comparison-b");
    click(play_side[0]);
    settle();
    require(session.plays() == "A" && GetFocus() == play_side[1], says("A again"));

    // Match levels, off and on.
    click(levels);
    require(!session.held().match_levels && !checked(levels) &&
                text(detail[1]).starts_with(L"plays at"),
            "comparison: not matched: " + utf8(text(detail[1])));
    click(levels);
    require(session.held().match_levels && checked(levels), "comparison: matched again");

    // A name, in a box of its own: Escape leaves it, Return sets it.
    for (const int button : {IDCANCEL, IDOK}) {
        const NameBox box(L" Night & Day ", button);
        choose(L"Rename A");
        require(NameBox::was == L"one.wav" && NameBox::focused,
                "comparison: the box for a name held " + utf8(NameBox::was));
        require(text(playing[0]) == (button == IDCANCEL ? L"\u2713 Playing A \u00B7 one.wav"
                                                        : L"\u2713 Playing A \u00B7 Night & Day"),
                says("named"));
    }
    // The uncorrected reference changes the question.
    choose(L"Mark A as Uncorrected Reference");
    {
        const FilterMenu menu(shown);
        const auto* marked = menu.find(L"Mark A as Uncorrected Reference");
        require(text(question) == L"Which correction do you prefer?" && marked && marked->ticked &&
                    menu.find(L"Replace This Filter\u2026") && !menu.find(L"Choose File"),
                "comparison: the reference: " + utf8(text(question)));
    }

    // One that cannot be read is refused: both filters stay.
    const auto broken = fs::path("vst3-window-comparison") / "broken.wav";
    std::ofstream(broken) << "no sound";
    require(!c.load_file(broken.string(), convolver::FileLoad::beside),
            "comparison: a broken file was taken");
    tick(shown, win::refresh_timer);
    require(IsWindowVisible(item(shown, win::problem_headline)) && session.plays() == "A" &&
                session.held().sides[1].title == "two.wav",
            "comparison: a broken file");
    // So is a change the processor cannot take.
    session.p.disconnect(&c);
    c.disconnect(&session.p);
    click(play_side[1]);
    require(text(playing[0]) == L"\u2713 Playing A \u00B7 Night & Day" &&
                line().find(L"connection") != std::wstring::npos,
            says("refused"));
    click(levels);
    require(checked(levels), "comparison: a refused box stayed as clicked");
    require(session.p.connect(&c) == kResultOk && c.connect(&session.p) == kResultOk,
            "comparison: connecting again");
    settle();

    // Removing A leaves B as loud as it was, which Gain then says; Put Back
    // undoes both. A button takes an ampersand for the letter to press.
    click(play_side[1]);
    settle();
    require(text(play_side[0]) == L"Play A \u00B7 Night && Day", says("an ampersand"));
    choose(L"Remove A \u00B7 Night && Day");
    HWND gain_note = setting(shown, 1, win::value);
    require(!IsWindowVisible(question) && !session.held().active &&
                same_rect(own_rect(shown), opened) &&
                text(item(shown, win::filter_name)) == L"two.wav" &&
                text(gain_note).find(L"the level you compared at") != std::wstring::npos,
            "comparison: removed: " + utf8(text(gain_note)));
    keep("-comparison-kept");
    choose(L"Put Back Night && Day");
    require(IsWindowVisible(question) && session.plays() == "B" &&
                text(gain_note).find(L"compared") == std::wstring::npos,
            says("Put Back"));
    // No filter takes the other side's place.
    choose(L"Compare With No Filter");
    require(text(play_side[0]).find(L"No filter") != std::wstring::npos, says("No filter"));
    settle();
    click(play_side[0]);
    settle();
    require(session.plays() == "A" && !FilterMenu(shown).find(L"Rename A"),
            says("No filter plays"));

    // A name too long for its side is cut in the middle, and read whole.
    click(play_side[1]);
    settle();
    {
        const std::wstring name = L"A very long name for a filter, with what matters at its end";
        const NameBox box(name, IDOK);
        choose(L"Rename B");
        const auto cut = text(playing[1]);
        require(cut.starts_with(L"\u2713 Playing B \u00B7 A ") && cut.ends_with(L"its end") &&
                    cut.find(L'\u2026') != std::wstring::npos &&
                    tip_text(shown, playing[1]).find(name) != std::wstring::npos,
                says("a long name"));
        room();
    }

    // Closing the window under the box for a name answers it with Cancel.
    {
        const FilterMenu menu(shown);
        const auto* rename = menu.find(L"Rename B");
        require(rename != nullptr, "comparison: Rename B");
        Closing::open = view;
        SetTimer(nullptr, 0, 200, Closing::close);
        SendMessageW(shown, WM_COMMAND, static_cast<WPARAM>(rename->id), 0);
        pump();
        require(!Closing::open && session.held().sides[1].title.starts_with("A very"),
                "comparison: the window closed under a question");
    }
    // One opened with two filters says nothing of how to compare. The host may
    // close it as it is told of a switch.
    view = c.createView(ViewType::kEditor);
    require(view && view->getSize(&size) == kResultTrue &&
                view->attached(host, kPlatformTypeHWND) == kResultOk,
            "comparison: attach again");
    shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    tick(shown, win::refresh_timer);
    require(IsWindowVisible(item(shown, win::compare_question)) && !line().starts_with(L"Click"),
            "comparison: opened with two");
    uint32 left = 0;
    session.handler.on_dirty = [&] {
        require(view->removed() == kResultOk, "comparison: remove in an edit");
        left = view->release();
    };
    SendMessageW(item(shown, win::compare_play_first), BM_CLICK, 0, 0);
    require(!session.handler.on_dirty && left > 0 && !IsWindow(shown),
            "comparison: the view went under its own switch");
    play(session.p, .25f, 40, 2);
    require(session.plays() == "A", "comparison: the switch was lost");

    // And under the question before Clear Matching, which then clears nothing.
    session.below_gain();
    view = c.createView(ViewType::kEditor);
    require(view && view->attached(host, kPlatformTypeHWND) == kResultOk,
            "comparison: attach for a question");
    shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    tick(shown, win::refresh_timer);
    {
        const FilterMenu menu(shown);
        const auto* clear = menu.find(L"Clear Matching");
        require(clear && clear->enabled, "comparison: Clear Matching");
        Closing::open = view;
        SetTimer(nullptr, 0, 200, Closing::close);
        SendMessageW(shown, WM_COMMAND, static_cast<WPARAM>(clear->id), 0);
        pump();
        require(!Closing::open && !IsWindow(shown) && session.held().own_offset_db == -12.,
                "comparison: the window closed under Clear Matching");
    }
    DestroyWindow(host);
    fs::remove(convolver::view::response_preferences_path(), ignored);
    session.close();
}

// EDGE-4: a file saved again while the window is open. Auto-Reload plays the
// new version and keeps the one before: each is heard by pressing its side and
// kept by the button under it, and the version set aside can be compared again.
// file_versions() in editor_tests.mm is the Mac window's.
void file_versions(const fs::path& picture) {
    std::error_code ignored;
    fs::remove(convolver::view::response_preferences_path(), ignored);
    TwoFilters session(fs::path("vst3-window-versions"));
    IPlugView* view = session.c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue &&
                view->setFrame(&session.frame) == kResultTrue,
            "versions: view");
    HWND host = host_window(size.getWidth(), size.getHeight());
    require(view->attached(host, kPlatformTypeHWND) == kResultOk, "versions: attach");
    HWND shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    require(shown != nullptr, "versions: no window");
    const auto settle = [&] {
        play(session.p, .25f, 40, 2);
        tick(shown, win::refresh_timer);
    };
    const auto both = [&](int first) {
        return std::array<HWND, 2>{item(shown, first), item(shown, first + 1)};
    };
    const auto play_side = both(win::compare_play_first);
    const auto playing = both(win::compare_playing_first);
    const auto detail = both(win::compare_detail_first);
    const auto kept = both(win::compare_keep_first);
    const auto line = [&] { return text(item(shown, win::description)); };
    const auto says = [&](const std::string& what) {
        return "versions: " + what + ": " + utf8(text(playing[0])) + " | " +
               utf8(text(play_side[0])) + " | " + utf8(text(playing[1])) + " | " +
               utf8(text(play_side[1])) + " | " + utf8(line());
    };
    const auto keep = [&](const char* part) {
        if (!picture.empty())
            keep_picture(host, beside(picture, part));
    };
    const auto command = [&](int id) {
        SendMessageW(shown, WM_COMMAND, static_cast<WPARAM>(id), 0);
        pump();
        settle();
    };
    // Saved, and read once it has stayed the same for one check.
    const auto save = [&](int held, int minutes) {
        const auto before = session.c.report()->filter_watched;
        session.save_again(held, minutes);
        for (int i = 0; i < 500 && session.c.report()->filter_watched == before; ++i) {
            Sleep(2);
            tick(shown, win::files_timer);
        }
        require(session.c.report()->filter_watched != before, says("not read again"));
        settle();
    };
    // An earlier step can have left another workspace chosen.
    show_workspace(shown, convolver::view::Workspace::response);
    settle();
    HWND bar = item(shown, win::workspace_first);
    save(4, 1);
    require(session.held().versions && text(playing[1]).starts_with(L"\u2713 Playing Now (") &&
                IsWindowVisible(playing[1]) && text(play_side[0]).starts_with(L"Play Before (") &&
                IsWindowVisible(play_side[0]) && IsWindowEnabled(play_side[0]),
            says("saved"));
    require(text(kept[0]) == L"Keep Before" && text(kept[1]) == L"Keep Now" &&
                IsWindowVisible(kept[0]) && IsWindowVisible(kept[1]) &&
                !tip_text(shown, kept[0]).empty(),
            says("the buttons that keep one"));
    require(line().starts_with(L"Changed at ") && line().ends_with(L"Each save replaces Now."),
            says("why there are two"));
    require(checked(item(shown, win::match_levels)) &&
                text(detail[1]).starts_with(L"matched \u2212"),
            says("matched: " + utf8(text(detail[1]))));
    // Response draws both, and says how they differ in the same words
    // whichever plays.
    const auto headline = [&] { return text(item(shown, win::response_headline)); };
    HWND plot = item(shown, win::response_plot);
    const auto compared = [&] {
        for (int i = 0; i < 500 && headline().find(L"than Before") == std::wstring::npos; ++i) {
            Sleep(10);
            tick(shown, win::refresh_timer);
        }
        return headline();
    };
    const auto differs = compared();
    require(differs.starts_with(L"Front left: Now is ") &&
                differs.find(L" than Before at ") != std::wstring::npos &&
                text(item(shown, win::response_more_toggle)) == L"More about this difference" &&
                text(item(shown, win::response_try))
                    .starts_with(L"Try: Switch between Now and Before during "),
            "versions: how they differ: " + utf8(differs));
    keep("-versions");
    {
        const RECT plot_at = own_rect(plot);
        const auto difference = [] {
            return convolver::view::read_response_preferences(
                       convolver::view::response_preferences_path())
                .difference;
        };
        command(win::plot_difference);
        keep("-versions-no-difference");
        require(!difference(), "versions: Show Difference did nothing");
        require(same_rect(own_rect(plot), plot_at) && headline() == differs,
                "versions: Show Difference moved the plot");
        command(win::plot_difference);
        require(difference() && same_rect(own_rect(plot), plot_at), "versions: and back");
        for (int view_at = 0; view_at < 5; ++view_at) {
            select_response_view(shown, item(shown, win::response_view),
                                 static_cast<WPARAM>(view_at));
            settle();
            keep(("-versions-view" + std::to_string(view_at)).c_str());
        }
        select_response_view(shown, item(shown, win::response_view), 1);
        settle();
        require(same_rect(own_rect(plot), plot_at) && headline() == differs, "versions: Frequency");
    }
    // Everything has its room, in the least window too, without scrolling.
    const auto room = [&] {
        std::vector<HWND> parts{item(shown, win::compare_question), item(shown, win::match_levels),
                                item(shown, win::description), bar};
        for (std::size_t i = 0; i < 2; ++i) {
            parts.push_back(IsWindowVisible(playing[i]) ? playing[i] : play_side[i]);
            parts.push_back(detail[i]);
            parts.push_back(kept[i]);
        }
        for (HWND part : parts) {
            const RECT at = own_rect(part), whole = own_rect(shown);
            require(at.left >= whole.left && at.right <= whole.right && at.bottom <= whole.bottom &&
                        needs(part).cx <= at.right - at.left,
                    "versions: cut: " + utf8(text(part)));
            for (HWND other : parts) {
                const RECT next = own_rect(other);
                RECT shared{};
                require(part == other || !IntersectRect(&shared, &at, &next),
                        "versions: overlap: " + utf8(text(part)) + " and " + utf8(text(other)));
            }
        }
    };
    room();
    const RECT bar_at = own_rect(bar), keep_at = own_rect(kept[0]);
    {
        ViewRect least(0, 0, size.getWidth(), 10);
        require(view->checkSizeConstraint(&least) == kResultTrue &&
                    view->onSize(&least) == kResultTrue,
                "versions: the least height");
        pump();
        room();
        require(!scrolls(item(shown, win::body_pane)), "versions: the least window scrolls");
        keep("-versions-least");
        require(view->onSize(&size) == kResultTrue && same_rect(own_rect(bar), bar_at),
                "versions: the height back");
        pump();
    }

    // Before, which plays on as the file is saved again; nothing moves.
    click(play_side[0]);
    settle();
    require(text(playing[0]).starts_with(L"\u2713 Playing Before (") &&
                text(play_side[1]).starts_with(L"Play Now (") && GetFocus() == play_side[1],
            says("Before"));
    require(headline() == differs, "versions: a switch changed the words: " + utf8(headline()));
    const auto now = text(play_side[1]);
    save(8, 3);
    require(IsWindowVisible(playing[0]) && text(play_side[1]) != now, says("saved as it plays"));
    require(same_rect(own_rect(bar), bar_at) && same_rect(own_rect(kept[0]), keep_at),
            says("moved"));
    {
        const FilterMenu menu(shown);
        const auto* add = menu.find(L"Compare With Another Filter\u2026");
        require(add && !add->enabled && menu.find(L"Choose File\u2026") && !menu.find(L"Rename") &&
                    !menu.find(L"Remove"),
                says("the menu"));
    }
    command(win::menu_watch); // Off.
    require(line().ends_with(L"Each reload replaces Now."), says("without Auto-Reload"));
    command(win::menu_watch);

    // Kept with the keyboard. The focus goes where the file can be read again.
    SetFocus(kept[0]);
    SendMessageW(kept[0], WM_KEYDOWN, VK_SPACE, 1);
    SendMessageW(kept[0], WM_KEYUP, VK_SPACE, 1);
    settle();
    require(!session.held().active && !IsWindowVisible(kept[0]) && !IsWindowVisible(kept[1]) &&
                line().starts_with(L"Playing Before (") &&
                line().ends_with(L" is on disk: Reload compares it again.") &&
                GetFocus() == item(shown, win::choose),
            says("Keep Before"));
    keep("-versions-kept");
    // Not read again by itself, and compared again when asked.
    const auto loads = session.handler.dirty;
    for (int i = 0; i < 3; ++i)
        tick(shown, win::files_timer);
    require(session.handler.dirty == loads, says("the version set aside came back"));
    command(win::menu_reload);
    require(session.held().versions && IsWindowVisible(playing[1]) && IsWindowVisible(kept[0]),
            says("Reload"));
    click(kept[1]);
    settle();
    require(!session.held().active && !session.held().newer &&
                line().starts_with(L"The version now plays on."),
            says("Keep Now"));
    {
        const FilterMenu menu(shown);
        require(menu.find(L"Put Back Before ("), says("Put Back"));
    }
    // Another filter chosen ends a comparison.
    save(2, 5);
    require(session.held().versions, says("saved after Keep Now"));
    const auto two = session.two.u8string();
    require(session.c.load_file({two.begin(), two.end()}), "versions: another filter");
    settle();
    require(!session.held().active && !IsWindowVisible(kept[0]) && !line().starts_with(L"Changed"),
            says("another filter"));

    // Beside another filter, which waits, the two are of one slot.
    const auto one = session.one.u8string();
    require(session.c.load_file({one.begin(), one.end()}), "versions: the first again");
    session.beside("two.wav", 4);
    settle();
    save(16, 7);
    require(session.held().versions && session.held().others.size() == 1 &&
                text(playing[1]).starts_with(L"\u2713 Playing A \u00B7 Now (") &&
                text(play_side[0]).starts_with(L"Play A \u00B7 Before (") &&
                IsWindowVisible(kept[0]) && IsWindowVisible(kept[1]) &&
                !IsWindowVisible(item(shown, win::compare_with)),
            says("in a bank"));
    keep("-versions-bank");
    SetFocus(kept[1]);
    SendMessageW(kept[1], WM_KEYDOWN, VK_SPACE, 1);
    SendMessageW(kept[1], WM_KEYUP, VK_SPACE, 1);
    settle();
    require(session.held().active && !session.held().holds_versions && !IsWindowVisible(kept[1]) &&
                IsWindowVisible(playing[1]) && // Where it was.
                text(playing[1]) == L"\u2713 Playing A \u00B7 one.wav" &&
                text(play_side[0]) == L"Play B \u00B7 two.wav" && GetFocus() == play_side[0] &&
                line().starts_with(L"The version now plays on."),
            says("Keep Now in a bank"));
    require(view->removed() == kResultOk && view->release() == 0, "versions: remove");
    DestroyWindow(host);
    fs::remove(convolver::view::response_preferences_path(), ignored);
    session.close();
}

// Answers the dialogs this thread shows, one after another: the file dialog
// with the name it offers, or `typed`, a message with the button given, or
// with Return for its default button (`press_return`). One with no answer
// left closes the view `Closing::open`, as a host may. A dialog that stays
// would hold the whole test, so it ends with what is on the screen.
struct Dialogs {
    explicit Dialogs(std::vector<int> buttons) {
        answers = std::move(buttons);
        seen.clear();
        since = GetTickCount64();
        timer = SetTimer(nullptr, 0, 50, answer);
    }
    ~Dialogs() {
        KillTimer(nullptr, timer);
        typed.clear();
    }
    Dialogs(const Dialogs&) = delete;
    Dialogs& operator=(const Dialogs&) = delete;
    static void CALLBACK answer(HWND, UINT, UINT_PTR, DWORD) {
        HWND dialog = nullptr;
        EnumThreadWindows(
            GetCurrentThreadId(),
            [](HWND window, LPARAM found) -> BOOL {
                wchar_t kind[16] = {};
                GetClassNameW(window, kind, 16);
                if (std::wstring(kind) != L"#32770" || !IsWindowVisible(window))
                    return TRUE;
                *reinterpret_cast<HWND*>(found) = window;
                return FALSE;
            },
            reinterpret_cast<LPARAM>(&dialog));
        if (GetTickCount64() - since > 30'000)
            stuck();
        if (!dialog)
            return;
        if (seen.empty() || seen.back().first != dialog) {
            seen.emplace_back(dialog, std::wstring{});
            since = GetTickCount64();
        }
        // A file dialog can be on the screen before it has its title.
        seen.back().second = text(dialog);
        // Again until it closes: it may not have been ready.
        if (seen.size() > answers.size())
            Closing::close(nullptr, 0, 0, 0);
        else if (seen.back().second == L"Convolver" && answers[seen.size() - 1] == press_return)
            PostMessageW(GetFocus() ? GetFocus() : dialog, WM_KEYDOWN, VK_RETURN, 0);
        else if (seen.back().second == L"Convolver")
            PostMessageW(dialog, TDM_CLICK_BUTTON, static_cast<WPARAM>(answers[seen.size() - 1]),
                         0);
        else {
            if (typed.empty() || type(dialog))
                PostMessageW(dialog, WM_COMMAND, IDOK, 0);
        }
    }
    // Puts `typed` in the dialog's box. Windows' folder dialog goes into a
    // folder typed there, and takes it at the next press unless the box still
    // holds the whole path. False while the box is not there yet.
    static bool type(HWND dialog) {
        struct Parts {
            HWND box = nullptr;
            bool inside = false; // The address bar has the folder.
        } parts;
        EnumChildWindows(
            dialog,
            [](HWND window, LPARAM found) -> BOOL {
                auto& p = *reinterpret_cast<Parts*>(found);
                wchar_t kind[8] = {};
                GetClassNameW(window, kind, 8);
                if (std::wstring(kind) != L"Edit")
                    p.inside = p.inside || text(window).ends_with(typed);
                else if (IsWindowVisible(window))
                    p.box = window;
                return TRUE;
            },
            reinterpret_cast<LPARAM>(&parts));
        if (!parts.box)
            return false;
        if (!parts.inside || text(parts.box) == typed)
            SendMessageW(parts.box, WM_SETTEXT, 0,
                         reinterpret_cast<LPARAM>(parts.inside ? L"" : typed.c_str()));
        return true;
    }
    static constexpr int press_return = 0;
    [[noreturn]] static void stuck() {
        std::cerr << "a dialog stayed for 30 s, after " << seen.size() << " of " << answers.size()
                  << " answers. This thread's windows:\n";
        const auto print = [](HWND window, LPARAM inside) -> BOOL {
            wchar_t kind[64] = {};
            GetClassNameW(window, kind, 64);
            if (inside == 0 || IsWindowVisible(window))
                std::cerr << (inside ? "    " : "  ") << utf8(kind) << " \"" << utf8(text(window))
                          << "\"" << (IsWindowVisible(window) ? "" : " hidden")
                          << (IsWindowEnabled(window) ? "" : " disabled") << '\n';
            return TRUE;
        };
        EnumThreadWindows(GetCurrentThreadId(), print, 0);
        if (!seen.empty())
            EnumChildWindows(seen.back().first, print, 1);
        std::cerr.flush();
        std::cout.flush();
        std::_Exit(1);
    }
    UINT_PTR timer = 0;
    static inline ULONGLONG since = 0; // When the last dialog came.
    static inline std::vector<int> answers;
    static inline std::wstring typed;                              // In a file dialog's box.
    static inline std::vector<std::pair<HWND, std::wstring>> seen; // Each with its title.
};

// EDGE-20: Save Aligned Copy…, from the menu through the system's file dialog
// to the question whether to use the copy, which leaves the speakers' settings
// neutral. editor_tests.mm has the Mac window's.
void aligned_copy(const fs::path& picture) {
    std::error_code ignored;
    fs::remove(convolver::view::response_preferences_path(), ignored);
    const auto folder = fs::path("vst3-window-aligned");
    fs::remove_all(folder, ignored);
    TwoFilters session(fs::absolute(folder));
    IPlugView* view = session.c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue &&
                view->setFrame(&session.frame) == kResultTrue,
            "aligned copy: view");
    HWND host = host_window(size.getWidth(), size.getHeight());
    require(view->attached(host, kPlatformTypeHWND) == kResultOk, "aligned copy: attach");
    HWND shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    require(shown != nullptr, "aligned copy: no window");
    const auto settle = [&] {
        play(session.p, .25f, 40, 2);
        tick(shown, win::refresh_timer);
    };
    const auto offers = [&](const std::wstring& title, bool enabled) {
        const FilterMenu menu(shown);
        const auto* found = menu.find(L"Save Aligned Copy");
        require(found && found->title == title && found->enabled == enabled,
                "aligned copy: the menu says " + (found ? utf8(found->title) : "nothing"));
    };
    // Chooses it, and answers what it then shows.
    const auto save = [&](std::vector<int> answers, std::size_t dialogs) {
        const Dialogs answered(std::move(answers));
        SendMessageW(shown, WM_COMMAND, win::menu_save_aligned, 0);
        pump();
        require(Dialogs::seen.size() == dialogs, "aligned copy: showed " +
                                                     std::to_string(Dialogs::seen.size()) +
                                                     " dialogs, not " + std::to_string(dialogs));
    };
    const auto settings = [&] { return session.c.report()->speaker_settings.settings; };
    settle();
    offers(L"Save Aligned Copy\u2026 \u2014 choose a .cfg first", false);
    const auto main = session.aligned();
    settle();
    offers(L"Save Aligned Copy\u2026", true);
    const auto set = settings();

    // Saved and not used: everything stays.
    save({IDOK, IDCANCEL}, 2);
    const auto first = folder / "main aligned.cfg", second = folder / "main aligned 2.cfg";
    require(fs::exists(first) && settings() == set && session.c.report()->filter_path == main,
            "aligned copy: Not Now");
    // One that cannot be made says why, before any file dialog.
    fs::rename(folder / "one.wav", folder / "gone.wav");
    save({IDCANCEL}, 1);
    fs::rename(folder / "gone.wav", folder / "one.wav");
    require(Dialogs::seen[0].second == L"Convolver" && !fs::exists(second),
            "aligned copy: a refusal");
    // The window closed under either dialog: the copy, if saved, is not used.
    for (const bool file : {true, false}) {
        Closing::open = view;
        save(file ? std::vector<int>{} : std::vector<int>{IDOK}, file ? 1 : 2);
        require(!Closing::open && !IsWindow(shown) && fs::exists(second) == !file &&
                    settings() == set,
                "aligned copy: the window closed under a dialog");
        view = session.c.createView(ViewType::kEditor);
        require(view && view->attached(host, kPlatformTypeHWND) == kResultOk,
                "aligned copy: attach again");
        shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
        settle();
    }
    // Used: it is the filter, its settings are neutral, and Gain is in Manual.
    save({IDOK, IDYES}, 2);
    settle();
    const auto now = session.c.report();
    require(fs::exists(folder / "main aligned 3.cfg") &&
                text(item(shown, win::filter_name)) == L"main aligned 3.cfg" && now &&
                now->speaker_settings.settings->front() == convolver::HostOutputSettings{} &&
                gain_mode(session.c.getParamNormalized(gain_mode_id)) == convolver::GainMode::set,
            "aligned copy: Use the Copy: " + utf8(text(item(shown, win::filter_name))));
    offers(L"Save Aligned Copy\u2026 \u2014 set a trim, delay or polarity in Speakers first",
           false);
    if (!picture.empty())
        keep_picture(host, beside(picture, "-aligned-copy"));
    require(view->removed() == kResultOk, "aligned copy: remove");
    view->release();
    DestroyWindow(host);
    fs::remove(convolver::view::response_preferences_path(), ignored);
    session.close();
}

// EDGE-4: with three filters or more, Compare with… chooses which is beside the
// one that plays, up to eight; it plays none, and moves nothing but itself.
void comparison_among_eight(const fs::path& picture) {
    TwoFilters session(fs::path("vst3-window-bank"));
    Controller& c = session.c;
    session.beside("two.wav", 4);
    IPlugView* view = c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue, "bank: view");
    HWND host = host_window(size.getWidth(), size.getHeight());
    require(view->attached(host, kPlatformTypeHWND) == kResultOk, "bank: attach");
    HWND shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    const auto settle = [&] {
        play(session.p, .25f, 40, 2);
        tick(shown, win::refresh_timer);
    };
    settle();
    const std::array<HWND, 2> play_side{item(shown, win::compare_play_first),
                                        item(shown, win::compare_play_first + 1)};
    const std::array<HWND, 2> playing{item(shown, win::compare_playing_first),
                                      item(shown, win::compare_playing_first + 1)};
    HWND with = item(shown, win::compare_with);
    const auto line = [&] { return text(item(shown, win::description)); };
    // The titles of the two sides, the one that plays first.
    const auto sides = [&] {
        const std::size_t plays = IsWindowVisible(playing[0]) ? 0 : 1;
        return utf8(text(playing[plays])) + " | " + utf8(text(play_side[1 - plays]));
    };
    const auto shows = [&](const std::string& wanted) {
        require(sides() == wanted, "bank: \"" + sides() + "\", not \"" + wanted + "\"");
    };
    require(!IsWindowVisible(with), "bank: Compare with\u2026 for two filters");
    const RECT opened = own_rect(shown);

    session.beside("three.wav", 8);
    settle();
    shows("\u2713 Playing A \u00B7 one.wav | Play C \u00B7 three.wav");
    require(IsWindowVisible(with) && IsWindowEnabled(with) &&
                text(with).starts_with(L"Compare with\u2026") &&
                same_rect(own_rect(shown), opened) &&
                line() == L"3 filters are held. Press Compare with\u2026 to choose which to hear "
                          L"next.",
            "bank: a third filter: " + utf8(line()));
    require(tip_text(shown, with).find(L"not heard until you press Play") != std::wstring::npos,
            "bank: its tooltip");
    // Under the middle of the side that does not play, clear of its button.
    const auto under = [&](std::size_t side) {
        const RECT at = own_rect(with), over = own_rect(play_side[side]),
                   bar = own_rect(item(shown, win::workspace_first));
        require(at.top > over.bottom && at.left >= over.left && at.right <= over.right &&
                    at.bottom < bar.top && needs(with).cx <= at.right - at.left,
                "bank: where Compare with\u2026 is");
    };
    under(1);
    if (!picture.empty())
        keep_picture(host, beside(picture, "-comparison-three"));

    // Return opens it from the keyboard; the one there now is ticked.
    SetFocus(with);
    {
        const FilterMenu menu(shown, win::compare_with, {VK_DOWN, VK_RETURN});
        require(menu.items.size() == 2 && menu.items[0].title == L"B \u00B7 two.wav" &&
                    !menu.items[0].ticked && menu.items[1].title == L"C \u00B7 three.wav" &&
                    menu.items[1].ticked,
                "bank: the menu of three");
    }
    require(session.held().sides[0].plays && session.held().sides[1].letter == 1,
            "bank: B was not chosen, or was played");
    settle();
    shows("\u2713 Playing A \u00B7 one.wav | Play B \u00B7 two.wav");
    require(GetFocus() == with, "bank: the focus left Compare with\u2026");
    // Each keeps its side as B plays, and the menu is under A's.
    click(play_side[1]);
    settle();
    shows("\u2713 Playing B \u00B7 two.wav | Play A \u00B7 one.wav");
    under(0);

    // The filter menu adds up to eight, and then says why not.
    for (int i = 4; i <= 8; ++i)
        session.beside(std::to_string(i) + ".wav");
    settle();
    shows("\u2713 Playing B \u00B7 two.wav | Play H \u00B7 8.wav");
    {
        const FilterMenu menu(shown);
        const auto* add = menu.find(L"Add Filter to Compare\u2026");
        const auto* none = menu.find(L"Compare With No Filter");
        require(add && !add->enabled && add->title.find(L"Eight filters") != std::wstring::npos &&
                    none && !none->enabled && menu.find(L"Remove B") && menu.find(L"Remove H") &&
                    !menu.find(L"Remove A"),
                "bank: the menu of eight");
        const FilterMenu among(shown, win::compare_with);
        require(among.items.size() == 7 && among.items.back().ticked, "bank: seven to choose from");
    }
    if (!picture.empty())
        keep_picture(host, beside(picture, "-comparison-eight"));
    // As chosen from the menu, by a command.
    SendMessageW(shown, WM_COMMAND, win::menu_with_first + 2, 0); // A, C, D.
    settle();
    shows("\u2713 Playing B \u00B7 two.wav | Play D \u00B7 4.wav");

    // Down to two, it goes, and gives the focus to what is left to press.
    SetFocus(with);
    for (int left = 8; left > 2; --left) {
        const FilterMenu menu(shown);
        const auto* remove =
            menu.find(L"Remove " +
                      std::wstring(1, static_cast<wchar_t>(L'A' + session.held().sides[0].letter)));
        require(remove && remove->enabled, "bank: no Remove");
        SendMessageW(shown, WM_COMMAND, static_cast<WPARAM>(remove->id), 0);
        settle();
        require(session.held().active && session.held().sides[1].plays, "bank: B went");
    }
    require(!IsWindowVisible(with) && GetFocus() == play_side[0], "bank: the focus was lost");
    require(view->removed() == kResultOk && view->release() == 0, "bank: remove");
    DestroyWindow(host);
    session.close();
}

// EDGE-4: a blind comparison, from Start Blind Test to Reveal, with nothing in
// the window that names a filter in between. blind_comparison() in
// editor_tests.mm is the Mac window's.
void blind_comparison(const fs::path& picture) {
    std::error_code ignored;
    fs::remove(convolver::view::response_preferences_path(), ignored);
    TwoFilters session(fs::path("vst3-window-blind"));
    Controller& c = session.c;
    const auto two = session.two.u8string();
    require(c.load_file({two.begin(), two.end()}, convolver::FileLoad::beside),
            "blind: the second");
    IPlugView* view = c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue &&
                view->setFrame(&session.frame) == kResultTrue,
            "blind: view");
    HWND host = host_window(size.getWidth(), size.getHeight());
    require(view->attached(host, kPlatformTypeHWND) == kResultOk, "blind: attach");
    HWND shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    require(shown != nullptr, "blind: no window");
    show_workspace(shown, convolver::view::Workspace::response);
    const auto settle = [&] {
        play(session.p, .25f, 60, 2);
        tick(shown, win::refresh_timer);
    };
    settle();
    HWND start = item(shown, win::compare_blind_start), levels = item(shown, win::match_levels);
    std::array<HWND, 4> buttons{};
    for (int i = 0; i < 4; ++i)
        buttons[static_cast<std::size_t>(i)] = item(shown, win::compare_blind_first + i);
    const auto& [prefer, neither, again, reveal] = buttons;
    const auto pair = [&](int first) {
        return std::array<HWND, 2>{item(shown, first), item(shown, first + 1)};
    };
    const auto play_side = pair(win::compare_play_first),
               playing = pair(win::compare_playing_first);
    const auto line = [&] { return text(item(shown, win::description)); };
    const auto says = [&](const std::string& what) {
        return "blind: " + what + ": " + utf8(line());
    };
    const auto keep = [&](const char* part) {
        if (!picture.empty())
            keep_picture(host, beside(picture, part));
    };
    require(IsWindowVisible(start) && IsWindowEnabled(start) &&
                text(start) == L"Start Blind Test" && !IsWindowVisible(reveal),
            "blind: the button that starts it");
    const RECT before = own_rect(shown);

    // It asks first when the levels are not matched, and Cancel starts nothing.
    click(levels);
    for (const int answer : {IDCANCEL, IDNO, IDYES}) {
        {
            const Dialogs answers({answer});
            click(start);
            require(Dialogs::seen.size() == 1, "blind: the question");
        }
        const auto held = session.held();
        require(held.blind == (answer != IDCANCEL), "blind: answered");
        if (held.blind)
            click(reveal);
        require(!session.held().blind && !session.held().match_levels, "blind: put back");
    }
    click(levels);
    settle();

    SetFocus(start);
    click(start); // Matched, it needs no question.
    settle();
    require(session.held().blind && !IsWindowVisible(start) && !IsWindowVisible(levels) &&
                IsWindowVisible(prefer) && IsWindowVisible(neither) && IsWindowVisible(again) &&
                IsWindowVisible(reveal) && IsWindowEnabled(prefer) && !IsWindowEnabled(again) &&
                text(playing[0]) == L"\u2713 Playing 1" && text(play_side[1]) == L"Play 2" &&
                GetFocus() == play_side[1],
            says("started"));
    require(line() == L"Click 1 or 2 to hear it, then say which you prefer.", says("how"));
    require(text(item(shown, win::filter_name)) == L"Blind comparison", says("the name"));
    require(!IsWindowEnabled(item(shown, win::previous_step)) &&
                !IsWindowEnabled(item(shown, win::next_step)),
            "blind: Previous or Next");

    // Nothing in any workspace names a filter, or its file, length or level.
    const auto hidden = [&](const std::string& when) {
        static std::vector<std::wstring> words;
        for (const auto workspace :
             {convolver::view::Workspace::speakers, convolver::view::Workspace::reverb,
              convolver::view::Workspace::details, convolver::view::Workspace::response}) {
            show_workspace(shown, workspace);
            settle();
            words.clear();
            EnumChildWindows(
                shown,
                [](HWND child, LPARAM) -> BOOL {
                    if (IsWindowVisible(child))
                        words.push_back(text(child));
                    return TRUE;
                },
                0);
            for (HWND control : {playing[0], playing[1], play_side[0], play_side[1],
                                 item(shown, win::filter_name), item(shown, win::description)})
                words.push_back(tip_text(shown, control));
            for (const auto& said : words)
                for (const wchar_t* told : {L"one", L"two.", L"taps", L"matched", L"Playing A",
                                            L"Play A", L"Play B", L"Now", L"Reload", L"dBFS"})
                    require(said.find(told) == std::wstring::npos ||
                                said.find(L"One of the two") != std::wstring::npos,
                            "blind: " + when + ", it says: " + utf8(said));
        }
        for (const int part :
             {win::response_headline, win::response_try, win::response_more_toggle})
            require(!IsWindowVisible(item(shown, part)), "blind: Response says something");
    };
    hidden("on 1");
    keep("-blind");
    const FilterMenu menu(shown);
    require(!menu.find(L"Compare With") && !menu.find(L"Rename") && !menu.find(L"Remove"),
            "blind: the menu");
    for (HWND button : buttons)
        require(needs(button).cx <= own_rect(button).right - own_rect(button).left &&
                    own_rect(button).right <= own_rect(shown).right,
                "blind: cut: " + utf8(text(button)));
    const RECT bar = own_rect(item(shown, win::workspace_first));
    click(play_side[1]);
    settle();
    require(text(playing[1]) == L"\u2713 Playing 2" && GetFocus() == play_side[0], says("2"));
    hidden("on 2");

    // An answer ends the round; the next step has the focus; nothing moves.
    SetFocus(prefer);
    click(prefer);
    require(!IsWindowEnabled(prefer) && !IsWindowEnabled(neither) && IsWindowEnabled(again) &&
                GetFocus() == again &&
                line() == L"1 round done. Click Again for another, or Reveal.",
            says("answered"));
    click(again);
    settle();
    require(text(playing[0]) == L"\u2713 Playing 1" && GetFocus() == prefer &&
                line().starts_with(L"1 round done. Click 1 or 2"),
            says("another round"));
    click(neither);
    require(same_rect(own_rect(item(shown, win::workspace_first)), bar), "blind: moved");
    keep("-blind-answered");
    SetFocus(reveal);
    click(reveal);
    settle();
    require(IsWindowEnabled(item(shown, win::next_step)) != FALSE, "blind: Next after Reveal");
    require(!session.held().blind && IsWindowVisible(start) && GetFocus() == start &&
                !IsWindowVisible(reveal) && line().starts_with(L"You preferred ") &&
                line().ends_with(L" in 1 of 2 rounds, with no preference in 1.") &&
                needs(item(shown, win::description)).cx <=
                    own_rect(item(shown, win::description)).right -
                        own_rect(item(shown, win::description)).left &&
                tip_text(shown, item(shown, win::description))
                    .starts_with(L"In the last round, 1 was ") &&
                text(item(shown, win::compare_detail_first)).find(L"was ") != std::wstring::npos,
            says("revealed"));
    require(same_rect(own_rect(shown), before), "blind: the window's size");
    keep("-blind-revealed");
    click(IsWindowVisible(play_side[0]) ? play_side[0] : play_side[1]);
    require(line().find(L"round") == std::wstring::npos, says("and then"));

    // Greyed, it says why: Windows gives its own tip no mouse messages, so an
    // area of its parent carries the words.
    const auto greyed_tip = [&] {
        HWND parent = GetParent(start);
        std::pair<std::wstring, RECT> found;
        for (HWND tips : tip_windows()) {
            std::wstring buffer(1024, L'\0');
            TOOLINFOW info{};
            info.cbSize = sizeof info;
            info.hwnd = parent;
            info.uId = win::compare_blind_start;
            info.lpszText = buffer.data();
            if (!SendMessageW(tips, TTM_GETTOOLINFOW, 0, reinterpret_cast<LPARAM>(&info)))
                continue;
            found.second = info.rect;
            MapWindowPoints(parent, nullptr, reinterpret_cast<POINT*>(&found.second), 2);
            info.lpszText = buffer.data();
            SendMessageW(tips, TTM_GETTEXTW, buffer.size(), reinterpret_cast<LPARAM>(&info));
            found.first = buffer.c_str();
        }
        return found;
    };
    RECT none = greyed_tip().second;
    require(IsRectEmpty(&none), "blind: the tip of a button that is not greyed");
    const fs::path late = session.two.parent_path() / "late.cfg";
    std::ofstream(late)
        << "48000 2 2 3\n0 0\n2500 2500\none.wav\n0\n0.0\n0.0\none.wav\n1\n1.0\n1.0\n";
    const auto distant = late.u8string();
    require(c.load_file({distant.begin(), distant.end()}, convolver::FileLoad::beside),
            "blind: far apart");
    settle();
    require(!IsWindowEnabled(start) && same_rect(greyed_tip().second, own_rect(start)) &&
                greyed_tip().first.find(L"more than 2 seconds apart") != std::wstring::npos,
            "blind: why it is greyed: " + utf8(greyed_tip().first));
    require(c.load_file({two.begin(), two.end()}, convolver::FileLoad::beside),
            "blind: the second again");
    settle();
    none = greyed_tip().second;
    require(IsWindowEnabled(start) && IsRectEmpty(&none), "blind: the tip stayed");

    // Closed under its question, it starts nothing.
    click(levels);
    Closing::open = view;
    SetTimer(nullptr, 0, 200, Closing::close);
    click(start);
    require(!Closing::open && !IsWindow(shown) && !session.held().blind,
            "blind: the window closed under the question");
    DestroyWindow(host);
    fs::remove(convolver::view::response_preferences_path(), ignored);
    session.close();
}

// EDGE-19: the ways of bringing filters in: stepping through a folder, a left
// and a right file, and a folder of rates.
void bringing_filters_in(const fs::path& picture) {
    std::error_code ignored;
    fs::remove(convolver::view::response_preferences_path(), ignored);
    const auto folder = fs::absolute("vst3-window-imports");
    fs::remove_all(folder, ignored);
    const auto reverbs = folder / "Reverbs";
    TwoFilters session(reverbs);
    write_impulse_wav(reverbs / "other rate.wav", 44100, 2, 4800);
    std::ofstream(reverbs / "three.wav") << "not a sound file";
    require(convolver::forget_recent_files(), "imports: recent files");
    IPlugView* view = session.c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue &&
                view->setFrame(&session.frame) == kResultTrue,
            "imports: view");
    HWND host = host_window(size.getWidth(), size.getHeight());
    require(view->attached(host, kPlatformTypeHWND) == kResultOk, "imports: attach");
    HWND shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    require(shown != nullptr, "imports: no window");
    play(session.p, .25f, 4, 2); // The host has settled.
    tick(shown, win::refresh_timer);
    HWND previous = item(shown, win::previous_step), next = item(shown, win::next_step);
    const auto name = [&] { return text(item(shown, win::filter_name)); };
    const auto note = [&] { return text(item(shown, win::watch_note)); };
    const auto says = [&](const std::string& what) {
        return "imports: " + what + ": " + utf8(name()) + " | " + utf8(note()) + " | " +
               utf8(text(item(shown, win::problem_headline))) + " | " + utf8(tip_text(shown, next));
    };
    const auto keep = [&](const char* part) {
        play(session.p, .25f, 40, 2);
        tick(shown, win::refresh_timer);
        if (!picture.empty())
            keep_picture(host, beside(picture, part));
    };
    const auto refused = [&](const wchar_t* headline) {
        HWND shows = item(shown, win::problem_headline);
        return IsWindowVisible(shows) && text(shows) == headline;
    };

    // Through the folder: what does not suit the track is passed over, a
    // damaged file is not, and nothing on the top line moves.
    const RECT next_at = own_rect(next), name_at = own_rect(item(shown, win::filter_name));
    const RECT choose_at = own_rect(item(shown, win::choose));
    require(IsWindowVisible(previous) && IsWindowEnabled(previous) && IsWindowEnabled(next) &&
                own_rect(previous).left > choose_at.right &&
                own_rect(previous).right == next_at.left && next_at.right < name_at.left &&
                !tip_text(shown, previous).empty() && note() == L"Reloads when one.wav changes.",
            says("the buttons"));
    // In one a host keeps narrower than the least, the name has the arrows'
    // room once they have gone.
    const double scale = (own_rect(shown).right - own_rect(shown).left) / 560.0;
    const auto narrowed = [&](int units) {
        ViewRect given(0, 0, static_cast<int32>(std::lround(units * scale)), size.getHeight());
        require(view->onSize(&given) == kResultTrue, "imports: onSize");
        pump();
    };
    bool went = false;
    for (int units = 550; units > 380; units -= 10) {
        narrowed(units);
        const RECT named = own_rect(item(shown, win::filter_name));
        const bool arrows = IsWindowVisible(next),
                   status = IsWindowVisible(item(shown, win::status));
        require(!arrows || status, says("the status went first at " + std::to_string(units)));
        if (arrows || !status)
            continue;
        if (!went)
            require(IsWindowVisible(item(shown, win::filter_name)) &&
                        named.right - named.left >= std::lround(40 * scale) &&
                        named.left - choose_at.right < std::lround(26 * scale),
                    says("the name without the arrows, at " + std::to_string(units)));
        went = true;
    }
    require(went, says("the arrows stayed in a narrow window"));
    narrowed(560);

    SetFocus(next);
    click(next);
    require(refused(L"Could not load “three.wav”.") && name() == L"one.wav",
            says("a damaged file"));
    click(next);
    require(name() == L"two.wav" && note() == L"4 of 4 in Reverbs" &&
                !IsWindowVisible(item(shown, win::problem_headline)) && GetFocus() == next &&
                same_rect(own_rect(next), next_at) &&
                same_rect(own_rect(item(shown, win::filter_name)), name_at),
            says("past it"));
    click(previous);
    click(previous);
    HWND noted = item(shown, win::watch_note);
    require(name() == L"one.wav" && note() == L"1 of 4 in Reverbs · 1 skipped" &&
                needs(noted).cx <= own_rect(noted).right - own_rect(noted).left &&
                tip_text(shown, noted).find(L"other rate.wav: ") != std::wstring::npos,
            says("back, past the one of another rate: " + utf8(tip_text(shown, noted))));
    keep("-step");
    require(convolver::recent_files().size() == 1, says("Recent Filters"));
    {
        const FilterMenu menu(shown);
        std::vector<int> first;
        for (const auto& each : menu.items)
            first.push_back(each.id);
        first.resize(4);
        require(first == std::vector<int>{win::menu_choose, win::menu_folder, win::menu_previous,
                                          win::menu_next} &&
                    menu.items[2].enabled && menu.items[3].enabled &&
                    menu.items[1].title == L"Choose Folder of Rates\u2026",
                says("the menu"));
    }
    SendMessageW(shown, WM_COMMAND, win::menu_next, 0);
    SendMessageW(shown, WM_COMMAND, win::menu_next, 0);
    require(name() == L"two.wav", says("Next Filter File"));

    // A left and a right file: both together, or one, with what to do asked
    // where they leave it open. None of the answers is the default for which
    // is the left side.
    const auto sides = folder / "Sides";
    fs::create_directories(sides);
    for (const char* file : {"Hall L.wav", "Hall R.wav", "a.wav", "b.wav"})
        write_impulse_wav(sides / file, 48000, 1, 4800);
    write_impulse_wav(sides / "Alone L.wav", 48000, 1, 4800);
    const auto dropped = [&](const std::vector<fs::path>& files, std::vector<int> answers,
                             std::size_t asked) {
        const Dialogs answered(std::move(answers));
        drop(shown, files);
        require(Dialogs::seen.size() == asked,
                says("asked " + std::to_string(Dialogs::seen.size()) + " questions"));
    };
    dropped({sides / "Hall R.wav", sides / "Hall L.wav"}, {}, 0);
    require(name() == L"Hall (L + R).wav" && note() == L"Reloads when its files change.",
            says("a pair"));
    dropped({sides / "Hall R.wav"}, {101}, 1);
    require(name() == L"Hall R.wav", says("Only This File"));
    dropped({sides / "Hall R.wav"}, {Dialogs::press_return}, 1);
    require(name() == L"Hall (L + R).wav", says("Use Both"));
    dropped({sides / "Alone L.wav"}, {IDCANCEL}, 1);
    require(name() == L"Hall (L + R).wav", says("Cancel"));
    dropped({sides / "a.wav", sides / "b.wav"}, {Dialogs::press_return}, 1);
    require(name() == L"Hall (L + R).wav", says("Return took a side"));
    dropped({sides / "a.wav", sides / "b.wav"}, {101}, 1);
    const auto pair = session.c.report()->filter_path;
    require(pair.ends_with("b.wav + a.wav"), says("b on the left: " + pair));
    dropped({sides / "a.wav", sides / "b.wav", sides / "Hall L.wav"}, {IDCANCEL}, 1);
    require(session.c.report()->filter_path == pair, says("three files"));
    {
        // Chosen together in Choose File….
        const Dialogs answered({IDOK});
        Dialogs::typed = L"\"" + (sides / "Hall L.wav").wstring() + L"\" \"" +
                         (sides / "Hall R.wav").wstring() + L"\"";
        SendMessageW(shown, WM_COMMAND, win::menu_choose, 0);
        pump();
        require(name() == L"Hall (L + R).wav", says("both in Choose File"));
    }

    // A folder of rates: one filter, with nothing to step through.
    const auto room = folder / "Living room";
    fs::create_directories(room);
    for (const int rate : {44100, 48000, 88200, 96000})
        write_impulse_wav(room / ("Room " + std::to_string(rate / 1000) + "k.wav"), rate, 2,
                          rate / 10);
    {
        const Dialogs answered({IDOK});
        Dialogs::typed = room.wstring();
        SendMessageW(shown, WM_COMMAND, win::menu_folder, 0);
        pump();
        require(Dialogs::seen.size() == 1 && Dialogs::seen[0].second == L"Choose Folder of Rates",
                says("the folder dialog"));
    }
    require(name() == L"Living room" && note() == L"Reloads when its files change." &&
                text(item(shown, win::description)).find(L", 1 of 4 rates") != std::wstring::npos &&
                !IsWindowEnabled(next) && !IsWindowEnabled(previous) && IsWindowVisible(next) &&
                tip_text(shown, next).starts_with(L"This folder plays as one filter"),
            says("a folder of rates"));
    {
        const FilterMenu menu(shown);
        const auto* found = menu.find(L"Next Filter File \u2014 this folder plays as one filter");
        require(found && !found->enabled, says("Next Filter File, greyed"));
        require(menu.find(L"Living room \u2014 vst3-window-imports"), says("the recent folder"));
    }
    show_workspace(shown, convolver::view::Workspace::details);
    keep("-rates");
    HWND list = item(shown, win::list_table);
    const auto rows = SendMessageW(list, LVM_GETITEMCOUNT, 0, 0);
    const auto cell = [&](int row, int column) {
        wchar_t buffer[64] = {};
        LVITEMW at{};
        at.iSubItem = column;
        at.pszText = buffer;
        at.cchTextMax = 64;
        SendMessageW(list, LVM_GETITEMTEXTW, static_cast<WPARAM>(row),
                     reinterpret_cast<LPARAM>(&at));
        return std::wstring(buffer);
    };
    RECT last{LVIR_BOUNDS, 0, 0, 0}, inside{};
    SendMessageW(list, LVM_GETITEMRECT, 3, reinterpret_cast<LPARAM>(&last));
    GetClientRect(list, &inside);
    require(IsWindowVisible(list) && rows == 4 && cell(1, 0) == L"Room 48k.wav" &&
                cell(1, 1) == L"48000 Hz" && cell(1, 2) == L"2 in, 2 out" &&
                cell(1, 3) == L"100.0 ms" && cell(1, 4) == L"\u2713" && cell(0, 4).empty() &&
                last.bottom <= inside.bottom && last.right <= inside.right &&
                !(GetWindowLongPtrW(list, GWL_STYLE) & (WS_HSCROLL | WS_VSCROLL)) &&
                own_rect(list).bottom < own_rect(item(shown, win::audio_heading)).top &&
                text(item(shown, win::list_line)).starts_with(L"\u2713 plays now. If the host"),
            says("the table: " + std::to_string(rows) + " rows, " + utf8(cell(1, 0)) + ", " +
                 utf8(cell(1, 1)) + ", " + utf8(cell(1, 2)) + ", " + utf8(cell(1, 3)) +
                 ", the last to " + std::to_string(last.right) + ", " +
                 std::to_string(last.bottom) + " of " + std::to_string(inside.right) + ", " +
                 std::to_string(inside.bottom)));

    // A folder of several filters is refused, and can be stepped through.
    const auto filters = folder / "Filters";
    fs::create_directories(filters);
    for (const char* file : {"Church.wav", "Hall.wav", "Plate.wav"})
        write_impulse_wav(filters / file, 48000, 2, 4800);
    drop(shown, filters);
    HWND fix = item(shown, win::problem_fix), other = item(shown, win::problem_choose);
    require(refused(L"Could not load the folder “Filters” as one filter.") &&
                name() == L"Living room" && text(fix) == L"Step Through Them" &&
                IsWindowVisible(fix) && IsWindowVisible(other) &&
                text(other) == L"Choose File\u2026" && own_rect(fix).top == own_rect(other).top &&
                own_rect(fix).right < own_rect(other).left &&
                own_rect(fix).top >= own_rect(item(shown, win::message)).bottom &&
                !tip_text(shown, fix).empty(),
            says("several filters"));
    keep("-several");
    click(fix);
    require(name() == L"Church.wav" && note() == L"1 of 3 in Filters" && !IsWindowVisible(fix) &&
                !IsWindowVisible(other) && !IsWindowVisible(list) && IsWindowEnabled(next),
            says("Step Through Them"));

    // While two are compared, a step replaces the one that plays.
    {
        const FilterMenu menu(shown);
        const auto* found = menu.find(L"Compare With No Filter");
        require(found && found->enabled, says("Compare With No Filter"));
        SendMessageW(shown, WM_COMMAND, static_cast<WPARAM>(found->id), 0);
    }
    play(session.p, .25f, 40, 2);
    tick(shown, win::refresh_timer);
    const auto compared = [&] { return session.c.report()->comparison; };
    require(compared().active && compared().sides[0].plays, says("two filters"));
    const auto beside_it = compared().sides[1].title;
    click(next);
    play(session.p, .25f, 40, 2);
    require(compared().active && compared().sides[0].title == "Hall.wav" &&
                compared().sides[1].title == beside_it && !beside_it.empty(),
            says("a step while comparing: " + compared().sides[0].title + ", " +
                 compared().sides[1].title));

    // The host may close the window as it is told of a step, and under a
    // question, which then loads nothing.
    const auto attached = [&] {
        view = session.c.createView(ViewType::kEditor);
        require(view && view->attached(host, kPlatformTypeHWND) == kResultOk,
                "imports: attach again");
        shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
        tick(shown, win::refresh_timer);
    };
    uint32 left = 0;
    session.handler.on_dirty = [&] {
        require(view->removed() == kResultOk, "imports: remove in a step");
        left = view->release();
    };
    SendMessageW(item(shown, win::next_step), BM_CLICK, 0, 0);
    require(!session.handler.on_dirty && left > 0 && !IsWindow(shown),
            "imports: the view went under its own step");
    const auto stepped = (filters / "Plate.wav").string();
    require(session.c.report()->filter_path == stepped &&
                convolver::recent_files().front() == stepped,
            "imports: the step that closed the window was lost");
    attached();
    {
        Closing::open = view;
        const Dialogs unanswered({});
        drop(shown, {sides / "Hall R.wav"});
        require(!Closing::open && Dialogs::seen.size() == 1 && !IsWindow(shown) &&
                    session.c.report()->filter_path == stepped,
                "imports: the window closed under a question");
    }
    DestroyWindow(host);
    fs::remove(convolver::view::response_preferences_path(), ignored);
    session.close();
    fs::remove_all(folder, ignored);
}

// A host told that the project changed may close the window at once: the view
// lives until the edit that told it is done.
void outputs_closed_by_the_host() {
    SurroundCrossover session;
    for (const bool typed : {false, true}) {
        IPlugView* view = session.c.createView(ViewType::kEditor);
        ViewRect size;
        require(view && view->getSize(&size) == kResultTrue, "outputs closed: view");
        HWND host = host_window(size.getWidth(), size.getHeight());
        require(view->attached(host, kPlatformTypeHWND) == kResultOk, "outputs closed: attach");
        HWND shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
        SendMessageW(item(shown, win::workspace_first + 1), BM_CLICK, 0, 0);
        tick(shown, win::refresh_timer);
        HWND trim = item(shown, win::adjust_trim);
        HWND mute = output_part(shown, 1, win::output_mute);
        require(trim && mute, "outputs closed: no Trim or Mute");
        if (typed) {
            SetFocus(trim);
            SetWindowTextW(trim, L"-3");
        }
        uint32 left = 0;
        session.handler.on_dirty = [&] {
            require(view->removed() == kResultOk, "outputs closed: remove");
            left = view->release();
        };
        if (typed)
            SetFocus(host); // Leaving the box sets it.
        else
            SendMessageW(mute, BM_CLICK, 0, 0);
        require(!session.handler.on_dirty && left > 0 && !IsWindow(shown),
                std::string("outputs closed: the view went under its own ") +
                    (typed ? "Trim" : "Mute"));
        const auto report = session.c.report();
        require(report && report->speaker_settings.settings &&
                    (typed ? (*report->speaker_settings.settings)[0].trim_db == -3
                           : (*report->speaker_settings.settings)[1].muted),
                "outputs closed: the edit was lost");
        DestroyWindow(host);
    }
    session.close();
}

void window_resizing() {
    std::error_code ignored;
    std::filesystem::remove(convolver::view::response_preferences_path(), ignored);
    SurroundCrossover session;
    Controller& c = session.c;
    Frame& frame = session.frame;
    Resizing resizing(frame);
    IPlugView* view = c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue && view->setFrame(&resizing) == kResultTrue,
            "resizing: view");
    HWND host = host_window(size.getWidth(), size.getHeight());
    resizing.host = host;
    require(view->attached(host, kPlatformTypeHWND) == kResultOk, "resizing: attach");
    HWND shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    require(shown != nullptr, "resizing: no window");
    show_and_wait_for_response(shown);
    HWND plot = item(shown, win::response_plot);
    require(IsWindowVisible(plot), "resizing: no plot");
    const auto width_of = [](const RECT& r) { return r.right - r.left; };
    const auto height_of = [](const RECT& r) { return r.bottom - r.top; };
    const RECT opened = own_rect(shown);
    const double scale = GetDpiForWindow(shown) / 96.0; // Not from the width it checks.
    const auto units = [&](double u) { return static_cast<int>(std::lround(u * scale)); };
    const RECT plot_opened = own_rect(plot);
    // PLUG-110: the plot as tall as the opening size leaves it, no shorter
    // than its least.
    require(width_of(opened) == units(560) &&
                height_of(plot_opened) >= units(convolver::view::least_plot) - 1,
            "resizing: opened " + std::to_string(width_of(opened)) + " wide, plot " +
                std::to_string(height_of(plot_opened)) + " high");
    // PLUG-110 (jrp, 22 December 2026): at the smallest width, every note
    // under Gain and Mix and beside Latency shows whole in its slot.
    for (const auto& [note, texts] :
         {std::pair{setting(shown, 1, win::value), convolver::view::gain_note_texts()},
          std::pair{item(shown, win::mix_note), convolver::view::mix_note_texts()},
          std::pair{setting(shown, 3, win::value), convolver::view::latency_note_texts()}}) {
        const auto before = text(note);
        for (const auto& words : texts) {
            SetWindowTextW(note, wide(words).c_str());
            require(IsWindowVisible(note) && fits(note), "a note is cut at 560 units: " + words);
        }
        SetWindowTextW(note, before.c_str());
    }
    // PLUG-111, PLUG-119: Plot options at the end of View's line, at every
    // width (radio_keys() has the Tab order).
    const auto options_at_end = [&](const char* at) {
        HWND options = item(shown, win::response_options);
        const RECT o = own_rect(options), views = own_rect(item(shown, win::response_view));
        require(IsWindowVisible(options) && o.left >= views.right && o.top < views.bottom &&
                    o.bottom > views.top && o.bottom <= own_rect(plot).top &&
                    std::abs(o.right - own_rect(plot).right) <= 1,
                std::string("resizing: Plot options at ") + at);
    };
    options_at_end("560 units");

    // The host asks; the view gives the nearest size it can take.
    ViewRect narrow(0, 0, units(300), 100);
    require(view->checkSizeConstraint(&narrow) == kResultTrue && narrow.getWidth() == units(560) &&
                narrow.getHeight() > 100 && narrow.getHeight() < height_of(opened),
            "resizing: too small became " + std::to_string(narrow.getWidth()) + " x " +
                std::to_string(narrow.getHeight()));
    const int least = narrow.getHeight();
    // No widest (jrp, 21 December 2026).
    ViewRect huge(0, 0, units(5000), units(900));
    require(view->checkSizeConstraint(&huge) == kResultTrue && huge.getWidth() == units(5000) &&
                huge.getHeight() == units(900),
            "resizing: 5,000 units became " + std::to_string(huge.getWidth()));

    // A drag that changes only the width: the window keeps the height it
    // has (PLUG-110: it never asks the host for another).
    ViewRect wider(0, 0, units(760), height_of(opened));
    require(view->checkSizeConstraint(&wider) == kResultTrue &&
                wider.getHeight() == height_of(opened) && view->onSize(&wider) == kResultTrue,
            "resizing: width alone");
    pump();
    ViewRect given;
    require(view->getSize(&given) == kResultTrue && given.getWidth() == units(760) &&
                height_of(own_rect(shown)) == given.getHeight(),
            "resizing: after a width alone, window " + std::to_string(height_of(own_rect(shown))) +
                " high in a frame " + std::to_string(given.getHeight()) + " high");

    // Wider and taller: the plot takes all of it.
    ViewRect larger(0, 0, units(760), height_of(opened) + units(200));
    require(view->checkSizeConstraint(&larger) == kResultTrue && larger.getWidth() == units(760) &&
                larger.getHeight() == height_of(opened) + units(200),
            "resizing: 760 refused");
    require(view->onSize(&larger) == kResultTrue, "resizing: onSize");
    pump();
    const RECT wide = own_rect(shown), plot_wide = own_rect(plot);
    HWND options = item(shown, win::response_options);
    require(width_of(wide) == units(760) && height_of(wide) == larger.getHeight() &&
                std::abs(width_of(plot_wide) - width_of(plot_opened) - units(200)) <= 1 &&
                (height_of(plot_wide) >= height_of(plot_opened) + units(200) - 2 ||
                 (height_of(plot_opened) <= units(convolver::view::least_plot) + 1 &&
                  height_of(plot_wide) > height_of(plot_opened))),
            "resizing: at 760, window " + std::to_string(width_of(wide)) + " x " +
                std::to_string(height_of(wide)) + ", plot " + std::to_string(width_of(plot_wide)) +
                " x " + std::to_string(height_of(plot_wide)));
    options_at_end("760 units");
    // PLUG-110: Show Cursor, and the focus on the plot, move neither the plot
    // nor Plot options: the readout's line keeps its room.
    const RECT options_then = own_rect(options);
    const auto cursor_line = [&](const char* what, bool reads) {
        require((IsWindowVisible(item(shown, win::response_cursor)) != FALSE) == reads &&
                    same_rect(own_rect(shown), wide) && same_rect(own_rect(plot), plot_wide) &&
                    same_rect(own_rect(options), options_then),
                std::string("resizing: ") + what + ": the readout, or the plot or Plot " +
                    "options moved: " + std::to_string(own_rect(options).top) + " from " +
                    std::to_string(options_then.top));
    };
    const auto plot_command = [&](int id) {
        SendMessageW(shown, WM_COMMAND, MAKEWPARAM(id, BN_CLICKED), 0);
    };
    plot_command(win::plot_cursor);
    cursor_line("Show Cursor on", true);
    plot_command(win::plot_cursor);
    cursor_line("Show Cursor off", false);
    SetFocus(plot);
    cursor_line("the focus on the plot", true);
    SetFocus(shown);
    cursor_line("the focus off the plot", false);
    // PLUG-111: Impulse keeps Plot options at the end of its line (which
    // moves with the plot's height as a view chosen above it fills the room);
    // a greyed item's command (here Smoothing) does nothing.
    HWND views = item(shown, win::response_view);
    select_response_view(shown, views, 0);
    options_at_end("760 units, in Impulse");
    require(width_of(own_rect(options)) == width_of(options_then) &&
                same_rect(own_rect(shown), wide),
            "resizing: Impulse resized Plot options or the window");
    plot_command(win::plot_smoothing_first);
    select_response_view(shown, views, 1);
    require(finding(shown).find(L"1/6-octave smoothing") != std::wstring::npos,
            "a greyed Smoothing acted: " + utf8(finding(shown)));
    select_response_view(shown, views, 0);
    // PLUG-110: another view, chosen above the plot, fills the plot's room
    // again: no blank under Response, and nothing to scroll.
    {
        const auto info = scroll_of(item(shown, win::workspace_pane));
        require(std::abs(info.nMax + 1 - static_cast<int>(info.nPage)) <= 1,
                "resizing: Impulse is " + std::to_string(info.nMax + 1) + " high in " +
                    std::to_string(info.nPage));
    }
    // Routing's output columns share the width the window has.
    select_response_view(shown, views, 4);
    {
        HWND table = item(shown, win::response_routing);
        const auto column = [&] {
            return static_cast<int>(SendMessageW(table, LVM_GETCOLUMNWIDTH, 1, 0));
        };
        const int at_760 = column();
        ViewRect wider_still(0, 0, units(960), height_of(wide));
        require(IsWindowVisible(table) && at_760 > 0 &&
                    view->checkSizeConstraint(&wider_still) == kResultTrue &&
                    view->onSize(&wider_still) == kResultTrue && column() > at_760,
                "resizing: Routing's columns stayed " + std::to_string(at_760) + " wide");
        ViewRect back(0, 0, units(760), height_of(wide));
        require(view->checkSizeConstraint(&back) == kResultTrue &&
                    view->onSize(&back) == kResultTrue && column() == at_760,
                "resizing: Routing's columns at 760 again " + std::to_string(column()));
        // PLUG-127: at another display scale they grow with the text.
        const auto inputs = [&] {
            return static_cast<int>(SendMessageW(table, LVM_GETCOLUMNWIDTH, 0, 0));
        };
        const auto dpi = GetDpiForWindow(shown);
        const int inputs_before = inputs();
        SendMessageW(shown, win::test_dpi, 2 * dpi, 0);
        pump();
        const int inputs_scaled = inputs(), scaled = column();
        SendMessageW(shown, win::test_dpi, dpi, 0);
        pump();
        require(std::abs(inputs_scaled - 2 * inputs_before) <= 1 && scaled > at_760 &&
                    inputs() == inputs_before && column() == at_760,
                "resizing: at twice the scale Routing's columns are " +
                    std::to_string(inputs_scaled) + " and " + std::to_string(scaled) + ", then " +
                    std::to_string(inputs()) + " and " + std::to_string(column()) + "; before " +
                    std::to_string(inputs_before) + " and " + std::to_string(at_760));
        frame.asked.clear(); // A new scale asks, and only that.
    }
    select_response_view(shown, views, 1);
    // A shorter workspace keeps the height the user gave, the room left
    // above playback, whose last row stays at the bottom.
    {
        const RECT latency_at = own_rect(setting(shown, 3, win::label));
        show_workspace(shown, convolver::view::Workspace::speakers);
        require(same_rect(own_rect(shown), wide) &&
                    own_rect(setting(shown, 3, win::label)).top == latency_at.top,
                "resizing: Speakers moved playback or the window");
        show_workspace(shown, convolver::view::Workspace::response);
    }

    // Shorter than the content: the plot gives up height first, and the
    // workspace scrolls only once the plot is at its least; every control
    // stays inside the window.
    ViewRect shortest(0, 0, units(760), 10);
    require(view->checkSizeConstraint(&shortest) == kResultTrue && shortest.getHeight() <= least,
            "resizing: wider is not shorter at least");
    require(view->onSize(&shortest) == kResultTrue, "resizing: onSize short");
    pump();
    const RECT short_window = own_rect(shown);
    const int plot_short = height_of(own_rect(plot)),
              plot_least = units(convolver::view::least_plot);
    require(height_of(short_window) == shortest.getHeight() && plot_short >= plot_least - 1 &&
                (!scrolls(item(shown, win::workspace_pane)) || plot_short <= plot_least + 1) &&
                own_rect(setting(shown, 3, win::label)).bottom <= short_window.bottom,
            "resizing: at the least height, window " + std::to_string(height_of(short_window)) +
                ", plot " + std::to_string(height_of(own_rect(plot))));

    // Wider, as on a laptop, a desktop and an ultrawide screen: never
    // harder to read or operate (jrp, 21 December 2026). The plot takes the
    // width; prose and the Gain row keep a readable width, the row's
    // trackbar and value together; buttons keep their own size; nothing
    // leaves the window.
    int plot_width = 0, least_track = 0, least_headline = 0, least_choose = 0, least_bypass = 0;
    // Prose and the settings' parts: where each ends, from the window's
    // left, in the smallest window.
    const std::vector<HWND> readable{
        item(shown, win::response_headline), item(shown, win::response_caption),
        setting(shown, 0, win::value),       setting(shown, 1, win::value),
        setting(shown, 3, win::value),       item(shown, win::mix_note)};
    std::vector<int> least_ends(readable.size());
    for (const int w : {560, 760, 1280, 1920, 3440}) {
        ViewRect at(0, 0, units(w), units(900));
        require(view->checkSizeConstraint(&at) == kResultTrue && view->onSize(&at) == kResultTrue,
                "resizing: to " + std::to_string(w));
        pump();
        const RECT track = own_rect(setting(shown, 0, win::control));
        const RECT value = own_rect(setting(shown, 0, win::value));
        const int now = width_of(own_rect(plot));
        const int headline = width_of(own_rect(item(shown, win::response_headline)));
        const int choose = width_of(own_rect(item(shown, win::choose)));
        const int bypass = width_of(own_rect(item(shown, win::bypass)));
        if (w == 560) {
            least_track = width_of(track);
            least_headline = headline;
            least_choose = choose;
            least_bypass = bypass;
        }
        const std::string at_w = " at " + std::to_string(w);
        require(std::abs(now - width_of(plot_opened) - units(w - 560)) <= 2 && now > plot_width,
                "resizing: the plot " + std::to_string(now) + " wide" + at_w);
        for (std::size_t k = 0; k < readable.size(); ++k) {
            const RECT r = own_rect(readable[k]);
            const int ends = r.right - own_rect(shown).left;
            if (w == 560)
                least_ends[k] = ends;
            require(!IsWindowVisible(readable[k]) || ends <= std::max(least_ends[k], units(660)),
                    "resizing: control " + std::to_string(GetDlgCtrlID(readable[k])) + " ends " +
                        std::to_string(ends) + " from the left" + at_w);
        }
        require(width_of(track) <= least_track + units(100) &&
                    value.left - track.right <= units(16) &&
                    headline <= std::max(least_headline, units(640)),
                "resizing: Gain's trackbar " + std::to_string(width_of(track)) + ", the headline " +
                    std::to_string(headline) + " wide" + at_w);
        require(choose == least_choose && bypass == least_bypass,
                "resizing: buttons resized" + at_w);
        HWND out = outside(shown);
        require(out == nullptr, "resizing: control " + std::to_string(GetDlgCtrlID(out)) +
                                    " outside the window" + at_w);
        plot_width = now;
    }

    // The size the user gave is the next window's.
    ViewRect kept(0, 0, units(960), units(800));
    require(view->checkSizeConstraint(&kept) == kResultTrue && view->onSize(&kept) == kResultTrue,
            "resizing: 960");
    // PLUG-110: a size the host gives without asking first (a host or a
    // screen limit) is taken, never remembered.
    ViewRect hosts(0, 0, units(1000), units(700));
    require(view->onSize(&hosts) == kResultTrue && width_of(own_rect(shown)) == units(1000) &&
                height_of(own_rect(shown)) == units(700),
            "resizing: the host's size");
    require(frame.asked.empty(), "resizing asked the host for a size");
    // HOST-28: the real controls and fonts, with the monitor DPI supplied
    // by the test. The host grants each new size through resizeView.
    show_workspace(shown, convolver::view::Workspace::details);
    for (const unsigned dpi : {96U, 120U, 144U, 192U, 96U}) {
        SendMessageW(shown, win::test_dpi, dpi, 0);
        const auto at = " at " + std::to_string(dpi) + " dpi";
        const auto expected_width = static_cast<int>(1000 * dpi / 96);
        require(std::abs(width_of(own_rect(shown)) - expected_width) <= 2 && !outside(shown),
                "wrong frame or clipped control" + at);
        HWND status = item(shown, win::status);
        require(IsWindowVisible(status) && !text(status).empty() && fits(status),
                "clipped status" + at + ": " + utf8(text(status)));
        const auto tips = tip_windows();
        require(!tips.empty() && std::any_of(tips.begin(), tips.end(),
                                             [&](HWND tip) {
                                                 return SendMessageW(tip, TTM_GETMAXTIPWIDTH, 0,
                                                                     0) ==
                                                        static_cast<LRESULT>(360 * dpi / 96);
                                             }),
                "tooltip wrap width" + at);
    }
    // Remembered even where the host destroys its window first.
    DestroyWindow(host);
    require(view->removed() == kResultOk, "resizing: remove");
    view->release();
    const auto remembered =
        convolver::view::read_response_preferences(convolver::view::response_preferences_path());
    require(remembered.window_width == 960 && remembered.window_height == 800,
            "resizing: remembered " + std::to_string(remembered.window_width) + " x " +
                std::to_string(remembered.window_height));
    IPlugView* next = c.createView(ViewType::kEditor);
    ViewRect next_size;
    // Within the work area less the host's frame, as the window opens (the
    // test machine has one monitor, so the host window's is the primary).
    RECT work{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
    const auto expected = convolver::view::opening_size(
        {960, 800}, {(work.right - work.left) / scale, (work.bottom - work.top) / scale}, 0);
    require(next && next->getSize(&next_size) == kResultTrue &&
                std::abs(next_size.getWidth() - units(expected.width)) <= 1 &&
                std::abs(next_size.getHeight() - units(expected.height)) <= 1,
            "resizing: the next window opens at " + std::to_string(next_size.getWidth()) + " x " +
                std::to_string(next_size.getHeight()));
    next->release();

    // PLUG-124: opening on a monitor at another scale than the system's (for
    // example a 100% second monitor beside a 200% primary, or a 150%/200%
    // monitor beside a 100% primary) must size getSize() in the target
    // monitor's pixels and fit wholly in its work area.
    {
        struct MonitorGuard {
            ~MonitorGuard() {
                win::set_test_monitor({});
            }
        } guard;
        const auto check_monitor = [&](long work_w, long work_h, unsigned dpi, double want_w,
                                       double want_h, const char* label) {
            win::set_test_monitor({work_w, work_h, dpi});
            IPlugView* other = c.createView(ViewType::kEditor);
            const double target_scale = dpi / 96.0;
            ViewRect other_size;
            ViewRect min_rect(0, 0, static_cast<int32>(std::lround(want_w * target_scale)), 1);
            require(other && other->getSize(&other_size) == kResultTrue &&
                        other->checkSizeConstraint(&min_rect) == kResultTrue,
                    std::string("PLUG-124: getSize on ") + label);
            other->release();
            const auto opened = convolver::view::opening_size(
                {want_w, want_h}, {work_w / target_scale, work_h / target_scale},
                min_rect.getHeight() / target_scale);
            const int expect_w = static_cast<int>(std::lround(opened.width * target_scale));
            const int expect_h = static_cast<int>(std::lround(opened.height * target_scale));
            require(std::abs(other_size.getWidth() - expect_w) <= 1 &&
                        std::abs(other_size.getHeight() - expect_h) <= 1 &&
                        other_size.getWidth() <= work_w && other_size.getHeight() <= work_h,
                    std::string("PLUG-124 ") + label + ": got " +
                        std::to_string(other_size.getWidth()) + " x " +
                        std::to_string(other_size.getHeight()) + ", expected " +
                        std::to_string(expect_w) + " x " + std::to_string(expect_h) + " within " +
                        std::to_string(work_w) + " x " + std::to_string(work_h));
        };
        // With remembered 960 x 800 units.
        check_monitor(3840, 2080, 192, 960, 800, "200% large");
        check_monitor(2880, 1560, 144, 960, 800, "150% large");
        check_monitor(1280, 700, 96, 960, 800, "100% small");
        check_monitor(1600, 1050, 144, 960, 800, "150% small");
        // With default 560 x 640 units (no remembered size).
        std::filesystem::remove(convolver::view::response_preferences_path(), ignored);
        check_monitor(3840, 2080, 192, convolver::view::layout::width,
                      convolver::view::opening_height, "200% default");
        check_monitor(1920, 1040, 96, convolver::view::layout::width,
                      convolver::view::opening_height, "100% default");
    }
    std::filesystem::remove(convolver::view::response_preferences_path(), ignored);
    session.close();
}
} // namespace

// PLUG-134, PLUG-136: in a low window, whatever stands over it, the plot is
// whole in the workspace or whole under its edge, where words say how to reach
// it. PLUG-137: of the reload line only a long file name is shortened, and
// its tooltip and a screen reader have all of it.
void small_window(const fs::path& picture) {
    std::error_code ignored;
    fs::remove(convolver::view::response_preferences_path(), ignored);
    const auto folder = fs::absolute("vst3-window-small");
    fs::remove_all(folder, ignored);
    TwoFilters session(folder);
    IPlugView* view = session.c.createView(ViewType::kEditor);
    ViewRect size;
    require(view && view->getSize(&size) == kResultTrue &&
                view->setFrame(&session.frame) == kResultTrue,
            "small: view");
    HWND host = host_window(size.getWidth(), size.getHeight());
    require(view->attached(host, kPlatformTypeHWND) == kResultOk, "small: attach");
    HWND shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    require(shown != nullptr, "small: no window");
    play(session.p, .25f, 4, 2);
    show_and_wait_for_response(shown);
    const double scale = size.getWidth() / 560.0;
    const auto units = [&](double u) { return static_cast<int>(std::lround(u * scale)); };
    const auto high = [](const RECT& r) { return static_cast<int>(r.bottom - r.top); };
    HWND pane = item(shown, win::workspace_pane), plot = item(shown, win::response_plot),
         words = item(shown, win::response_plot_below), noted = item(shown, win::watch_note);
    const auto resize = [&](int w, int h) {
        ViewRect given(0, 0, units(w), units(h));
        require(view->onSize(&given) == kResultTrue, "small: onSize");
        pump();
    };
    int scrolled_to = 0;
    // Whether the plot is in view: whole, or not at all.
    const auto seen = [&](const std::string& when) {
        RECT room{};
        GetClientRect(pane, &room);
        MapWindowPoints(pane, nullptr, reinterpret_cast<POINT*>(&room), 2);
        const RECT at = own_rect(plot);
        const auto where = "small: " + when + ": the plot from " +
                           std::to_string(at.top - room.top) + ", " + std::to_string(high(at)) +
                           " high, in " + std::to_string(high(room));
        // With its axis's labels above the cue that there is more.
        const bool in =
            in_view(plot, pane) &&
            (!scrolls(pane) || room.bottom - at.bottom >= units(convolver::view::more_fade) - 1);
        require(in || at.top >= room.bottom, where + ", is cut");
        // The least its labels stand apart at, in this text size.
        const RECT placed = own_rect(words); // Though hidden.
        const double line = high(placed) / scale;
        require(high(at) >= units(4 * line + 10) - 2 &&
                    high(at) <= std::max(high(room), units(110)),
                where + ", cannot be seen whole");
        const bool said = IsWindowVisible(words);
        // The cue's height, lower where the plot leaves no room for two.
        const double fade = std::clamp((high(room) - high(at)) / 2 / scale, 1.0,
                                       static_cast<double>(convolver::view::more_fade));
        require(!said || (!in && in_view(words, pane) &&
                          room.bottom - own_rect(words).bottom >= units(fade) - 2),
                where + ", the words not in view");
        require(in || said || room.bottom - placed.top < high(placed) + units(fade) + 2,
                where + ", without the words");
        // Scrolled to, as the focus from the keyboard does, all of it stands
        // between the cues at the edges, unless the room is lower than it.
        if (!in && high(room) >= high(at) + 2) {
            SetFocus(plot);
            pump();
            const RECT now = own_rect(plot);
            const HWND above = find_item(shown, win::more_above),
                       under = find_item(shown, win::more_below);
            const auto reached =
                where + ", scrolled to " + std::to_string(now.top - room.top) + ", cues " +
                (above && IsWindowVisible(above) ? std::to_string(high(own_rect(above))) : "none") +
                " and " +
                (under && IsWindowVisible(under) ? std::to_string(high(own_rect(under))) : "none");
            require(
                in_view(plot, pane) &&
                    (!above || !IsWindowVisible(above) || own_rect(above).bottom <= now.top + 1) &&
                    (!under || !IsWindowVisible(under) || own_rect(under).top >= now.bottom - 1),
                reached + ", is under a cue");
            ++scrolled_to;
            SetFocus(host);
            SendMessageW(pane, WM_VSCROLL, SB_TOP, 0);
        }
        return in;
    };
    // Down to where a host's lower window has the whole body scroll instead.
    const auto body_scrolls = [&] { return scrolls(item(shown, win::body_pane)); };
    for (int h = 640; h >= 420; h -= 20) {
        resize(560, h);
        if (body_scrolls())
            break;
        require(seen(std::to_string(h) + " high"), "small: no plot at " + std::to_string(h));
    }
    if (!picture.empty())
        keep_picture(host, beside(picture, "-small"));

    // A list with nothing for the host's rate: a notice of several lines.
    write_impulse_wav(folder / "at 48.wav", 48000, 2, 4800);
    write_impulse_wav(folder / "at 96.wav", 96000, 2, 9600);
    std::ofstream(folder / "rates.txt") << "at 48.wav\nat 96.wav\n";
    drop(shown, folder / "rates.txt");
    require(text(item(shown, win::filter_name)) == L"rates.txt", "small: the list");
    session.p.setActive(false);
    ProcessSetup setup{kRealtime, kSample32, 512, 44100};
    require(session.p.setupProcessing(setup) == kResultOk && session.p.setActive(true) == kResultOk,
            "small: 44100 Hz");
    play(session.p, .25f, 4, 2);
    tick(shown, win::refresh_timer);
    require(IsWindowVisible(item(shown, win::problem_headline)),
            "small: no notice at 44100 Hz: " + utf8(text(item(shown, win::status))));
    bool below = false;
    for (int h = 760; h >= 420; h -= 20) {
        resize(560, h);
        if (body_scrolls())
            break;
        const bool now_below = !seen("the notice, " + std::to_string(h) + " high");
        if (now_below && !below && !picture.empty())
            keep_picture(host, beside(picture, "-small-notice"));
        below = now_below || below;
    }
    require(below, "small: the notice left room at every height");
    require(scrolled_to > 0, "small: no plot to scroll to");
    resize(560, 580);

    // The reload line.
    const std::wstring whole =
        L"Reloads when a measured room correction for the listening seat at 48000.wav changes.";
    const auto file = folder / "a measured room correction for the listening seat at 48000.wav";
    write_impulse_wav(file, 48000, 2, 4800);
    drop(shown, file);
    const auto line = [&] {
        const auto now = text(noted);
        require(needs(noted).cx <= own_rect(noted).right - own_rect(noted).left &&
                    tip_text(shown, noted) == whole &&
                    (under_wine() || spoken_name(noted) == whole),
                "small: the reload line: " + utf8(now) + " | " + utf8(tip_text(shown, noted)));
        return now;
    };
    const auto cut = line();
    require(cut != whole && cut.starts_with(L"Reloads when a me") &&
                cut.ends_with(L".wav changes.") && cut.find(L'\u2026') != std::wstring::npos,
            "small: the reload line's own words: " + utf8(cut));
    if (!picture.empty())
        keep_picture(host, beside(picture, "-small-note"));
    resize(1100, 640);
    require(line() == whole, "small: room for the whole name: " + utf8(line()));
    resize(560, 640);
    require(line() == cut, "small: back at the least width: " + utf8(line()));

    require(view->removed() == kResultOk, "small: remove");
    view->release();
    DestroyWindow(host);
    session.close();
    fs::remove_all(folder, ignored);
}

int main(int argc, char** argv) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    int status = 0;
    const fs::path picture = argc > 1 ? fs::path(argv[1]) : fs::path();
    std::set_terminate(say_terminated);
    // TEST-6: written at once, so that a crash leaves the step it was in.
    std::cout << std::unitbuf;
    const auto step = [](const char* name, const auto& check) {
        std::cout << "step: " << name << '\n';
        check();
    };
    try {
        convolver::test::isolate_editor_preferences("vst3.editor");
        step("slow_listener", slow_listener);
        step("window", [&] { window(picture); });
        step("first_view", [&] { first_view(picture); });
        step("mix_note", mix_note);
        step("status_word", status_word);
        step("usable_everywhere", usable_everywhere);
        step("closed_window_lets_go", closed_window_lets_go);
        step("host_keys", host_keys);
        step("plot_options", [&] { plot_options(picture); });
        step("curve_names", curve_names);
        step("radio_keys", radio_keys);
        step("outputs_panel", [&] { outputs_panel(picture); });
        step("speakers_beside", [&] { speakers_beside(picture); });
        step("outputs_closed_by_the_host", outputs_closed_by_the_host);
        step("comparison", [&] { comparison(picture); });
        step("comparison_among_eight", [&] { comparison_among_eight(picture); });
        step("file_versions", [&] { file_versions(picture); });
        step("blind_comparison", [&] { blind_comparison(picture); });
        step("aligned_copy", [&] { aligned_copy(picture); });
        step("bringing_filters_in", [&] { bringing_filters_in(picture); });
        step("gain_note_in_opening_size", gain_note_in_opening_size);
        step("gain_from_the_window", gain_from_the_window);
        step("reverb_from_the_window", [&] { reverb_from_the_window(picture); });
        step("window_resizing", window_resizing);
        step("small_window", [&] { small_window(picture); });
        std::cout << "VST3 window checks passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        status = 1;
    }
    if (SUCCEEDED(com))
        CoUninitialize();
    return status;
}
