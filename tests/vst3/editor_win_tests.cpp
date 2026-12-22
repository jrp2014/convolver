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
// controls; that Tab moves between them; and that a taller window asks the
// host to resize. With a path argument it keeps a picture of the window
// there (a .bmp), for CI to keep with the run. The test plays the host
// with the same handler and frame as editor_tests.mm (view_host.hpp).
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "editor_win.hpp"
#include "host_log.hpp"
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
#include <shlobj.h>
#include <uiautomation.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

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
HWND item(HWND view, int id) {
    HWND control = GetDlgItem(view, id);
    require(control != nullptr, "no control " + std::to_string(id));
    return control;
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
// PLUG-102: shows a workspace, as a click on its button in the bar does.
void show_workspace(HWND view, convolver::view::Workspace workspace) {
    const auto at = std::ranges::find(convolver::view::workspaces, workspace) -
                    convolver::view::workspaces.begin();
    click(item(view, win::workspace_first + static_cast<int>(at)));
}
// Plays `blocks` blocks of 512 frames at `level` through the mono
// processor, as a host's audio thread does, so the meters move. With the
// Latency of 1024 the window sets, a level reaches the outputs two blocks
// later: three blocks show it.
void play(Processor& p, float level, int blocks = 1) {
    std::vector<float> in(512, level), out(512, 0.f);
    float* ins[] = {in.data()};
    float* outs[] = {out.data()};
    AudioBusBuffers input{}, output{};
    input.numChannels = output.numChannels = 1;
    input.channelBuffers32 = ins;
    output.channelBuffers32 = outs;
    ProcessData data{};
    data.processMode = kRealtime;
    data.symbolicSampleSize = kSample32;
    data.numSamples = 512;
    data.numInputs = data.numOutputs = 1;
    data.inputs = &input;
    data.outputs = &output;
    for (int i = 0; i < blocks; ++i)
        require(p.process(data) == kResultOk, "process");
}
// The bar's name for Speakers: Outputs while no output has a speaker's
// name, as the rows show (a speaker's column makes two tabs on a line).
std::wstring speakers_word(HWND view) {
    const auto rows = text(item(view, win::output_rows));
    const auto first = rows.substr(0, rows.find(L'\r'));
    return std::ranges::count(first, L'\t') >= 2 ? L"Speakers" : L"Outputs";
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
// Whether a static control's text, wrapped at its width in its own font,
// fits its height, so no line is cut off.
bool fits(HWND control) {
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
    return need.bottom - need.top <= client.bottom - client.top;
}

// A file dropped on the window from File Explorer.
void drop(HWND view, const fs::path& file) {
    const std::wstring path = file.wstring();
    const std::size_t bytes = sizeof(DROPFILES) + (path.size() + 2) * sizeof(wchar_t);
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, bytes);
    require(memory != nullptr, "drop memory");
    auto* files = static_cast<DROPFILES*>(GlobalLock(memory));
    files->pFiles = sizeof(DROPFILES);
    files->fWide = TRUE;
    std::memcpy(reinterpret_cast<char*>(files) + sizeof(DROPFILES), path.c_str(),
                path.size() * sizeof(wchar_t));
    GlobalUnlock(memory);
    SendMessageW(view, WM_DROPFILES, reinterpret_cast<WPARAM>(memory), 0); // The window frees it.
    pump();
}

std::wstring clipboard() {
    std::wstring out;
    if (!OpenClipboard(nullptr))
        return out;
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

// VST3-33: the value UI Automation gives a trackbar, as Narrator reads it,
// and the one through its MSAA bridge, as NVDA reads it, joined as "value |
// MSAA value", so a failure shows both; "(none)" for one that gives no text.
std::wstring spoken_value(HWND control) {
    IUIAutomation* automation = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER,
                                __uuidof(IUIAutomation), reinterpret_cast<void**>(&automation))))
        return L"(no UI Automation)";
    std::wstring spoken;
    IUIAutomationElement* element = nullptr;
    if (SUCCEEDED(automation->ElementFromHandle(control, &element)) && element) {
        for (const PROPERTYID id :
             {UIA_ValueValuePropertyId, UIA_LegacyIAccessibleValuePropertyId}) {
            VARIANT value;
            VariantInit(&value);
            if (id != UIA_ValueValuePropertyId)
                spoken += L" | ";
            if (SUCCEEDED(element->GetCurrentPropertyValue(id, &value)) && value.vt == VT_BSTR &&
                value.bstrVal)
                spoken += value.bstrVal;
            else
                spoken += L"(none)";
            VariantClear(&value);
        }
        element->Release();
    }
    automation->Release();
    return spoken;
}

bool under_wine() {
    const HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    return ntdll && GetProcAddress(ntdll, "wine_get_version");
}

// The host's window as it is on screen, as a 32-bit .bmp.
void keep_picture(HWND host, const fs::path& file) {
    RECT r;
    GetClientRect(host, &r);
    const int w = r.right, h = r.bottom;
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
    if (under_wine()) {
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

    // The recent files beside this test's log (CMake sets CONVOLVER_LOG).
    convolver::forget_recent_files();
    // EDGE-2: the Response view's remembered choices start afresh, whatever
    // an earlier run left.
    {
        std::error_code ignored;
        std::filesystem::remove(convolver::view::response_preferences_path(), ignored);
    }
    // PLUG-45: the Try an Example filters where a window looks for them,
    // Resources/Examples beside the folder that holds its module: the
    // plug-in's DLL in a bundle, this program here.
    std::wstring program(32768, L'\0');
    program.resize(GetModuleFileNameW(nullptr, program.data(), static_cast<DWORD>(program.size())));
    const auto examples =
        fs::path(program).parent_path().parent_path() / L"Resources" / L"Examples";
    std::error_code stale;
    fs::remove_all(examples, stale);
    // Removed afterwards only if this test made it.
    const bool made_resources = fs::create_directories(examples.parent_path());
    fs::copy(fs::path(reinterpret_cast<const char8_t*>(CONVOLVER_TRY_EXAMPLES_DIR)), examples,
             fs::copy_options::recursive);
    require(c.createView("other") == nullptr, "a view for another name");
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
    // EDGE-2 step 7: the window opens on Response (decision 24), which
    // says what will appear while no filter plays.
    require(checked(item(shown, win::workspace_first)) &&
                text(item(shown, win::workspace_first)) == L"Response" &&
                IsWindowVisible(item(shown, win::response_plot)) &&
                IsWindowVisible(item(shown, win::response_view)) &&
                !IsWindowVisible(item(shown, win::response_headline)) &&
                !IsWindowVisible(item(shown, win::output_summary)),
            "the window opens on Response");
    // PLUG-10, PLUG-102: Speakers, with Reset Peaks, reads the processor's
    // meters at every refresh; a plug-in the host has started has them.
    // Details is folded away meanwhile.
    show_workspace(shown, convolver::view::Workspace::speakers);
    {
        const auto summary = text(item(shown, win::output_summary));
        require(checked(item(shown, win::workspace_first + 1)) &&
                    text(item(shown, win::workspace_first + 1)) == speakers_word(shown) &&
                    text(item(shown, win::workspace_first + 2)) == L"Details" &&
                    !IsWindowVisible(item(shown, win::reference_toggle)) &&
                    IsWindowVisible(item(shown, win::clear_peaks)) &&
                    IsWindowEnabled(item(shown, win::clear_peaks)) &&
                    summary.find(L"no samples over full scale") != std::wstring::npos &&
                    text(item(shown, win::output_rows)).find(L"Out 1\t") == 0 &&
                    IsWindowVisible(item(shown, win::output_advice)) &&
                    !text(item(shown, win::output_advice)).empty(),
                "Speakers: " + utf8(summary) + " | " + utf8(text(item(shown, win::output_rows))));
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
    SendMessageW(mode, CB_SETCURSEL, 2, 0);
    SendMessageW(shown, WM_COMMAND,
                 MAKEWPARAM(win::settings + win::setting_stride + win::control, CBN_SELCHANGE),
                 reinterpret_cast<LPARAM>(mode));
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
    // The host's Manual (its generic controls, or a preset): the note goes
    // and the rows below close up over it, as on macOS; the host's No
    // clipping brings both back.
    HWND gain_note = setting(shown, 1, win::value);
    const auto mix_top = [&] {
        RECT r{};
        GetWindowRect(setting(shown, 2, win::control), &r);
        return r.top;
    };
    const LONG with_note = mix_top();
    c.setParamNormalized(gain_mode_id, 0.0);
    tick(shown, win::refresh_timer);
    require(text(gain_note).empty() && !IsWindowVisible(gain_note) && mix_top() < with_note,
            "the host's Manual left the note's space: " + utf8(text(gain_note)));
    c.setParamNormalized(gain_mode_id, 1.0);
    tick(shown, win::refresh_timer);
    require(text(gain_note) == L"Each filter gets its own gain when it loads." &&
                IsWindowVisible(gain_note) && fits(gain_note) && mix_top() == with_note,
            "the host's No clipping did not bring the note back: " + utf8(text(gain_note)));
    const auto check_delay = [&](convolver::GainMode next) {
        const auto refresh = [&] { tick(shown, win::refresh_timer); };
        const auto current = delayed_gain_report(p, c, next, refresh, [&] {
            const bool had_note = IsWindowVisible(gain_note) != FALSE;
            const LONG before = mix_top();
            refresh();
            require(SendMessageW(mode, CB_GETCURSEL, 0, 0) == static_cast<LRESULT>(next) &&
                        text(gain_box) == L"\u2026" &&
                        (GetWindowLongPtrW(gain_box, GWL_STYLE) & ES_READONLY) &&
                        !IsWindowEnabled(gain) && text(gain_note).empty() &&
                        !IsWindowVisible(gain_note) && (!had_note || mix_top() < before),
                    "pending Gain: " + utf8(text(gain_box)) + " | " + utf8(text(gain_note)));
            reads(gain, wide(convolver::view::pending_gain_help), "pending Gain");
        });
        require(utf8(text(gain_box)) == current.gain_played &&
                    utf8(text(gain_note)) == current.gain_note &&
                    (IsWindowVisible(gain_note) != FALSE) == !current.gain_note.empty(),
                "Gain did not follow the matching report: " + utf8(text(gain_box)));
    };
    check_delay(convolver::GainMode::estimate); // Hide the old note until the report arrives.
    SendMessageW(mode, CB_SETCURSEL, 0, 0);
    SendMessageW(shown, WM_COMMAND,
                 MAKEWPARAM(win::settings + win::setting_stride + win::control, CBN_SELCHANGE),
                 reinterpret_cast<LPARAM>(mode));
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
    require(convolver::recent_files().size() == 1, "not in the recent files");
    // EDGE-2 step 7: Response shows the dropped filter's analysis, which
    // runs on its own thread: its plot and the finding about the selected
    // speaker; Routing puts a table in the plot's place.
    show_workspace(shown, convolver::view::Workspace::response);
    for (int i = 0; i < 200 && !IsWindowVisible(item(shown, win::response_headline)); ++i) {
        Sleep(50);
        tick(shown, win::refresh_timer);
    }
    {
        const auto headline = text(item(shown, win::response_headline));
        require(checked(item(shown, win::workspace_first)) &&
                    IsWindowVisible(item(shown, win::response_plot)) &&
                    IsWindowVisible(item(shown, win::response_caption)) &&
                    headline.find(L": ") != std::wstring::npos &&
                    !IsWindowVisible(item(shown, win::output_summary)),
                "Response after the analysis: " + utf8(headline));
        HWND views = item(shown, win::response_view);
        SendMessageW(views, CB_SETCURSEL, 4, 0); // Routing.
        SendMessageW(shown, WM_COMMAND, MAKEWPARAM(win::response_view, CBN_SELCHANGE),
                     reinterpret_cast<LPARAM>(views));
        HWND table = item(shown, win::response_routing);
        require(IsWindowVisible(table) && !IsWindowVisible(item(shown, win::response_plot)) &&
                    SendMessageW(table, LVM_GETITEMCOUNT, 0, 0) > 0,
                "the Routing table");
        SendMessageW(views, CB_SETCURSEL, 1, 0); // Frequency again.
        SendMessageW(shown, WM_COMMAND, MAKEWPARAM(win::response_view, CBN_SELCHANGE),
                     reinterpret_cast<LPARAM>(views));
        require(IsWindowVisible(item(shown, win::response_plot)), "Frequency again");
        // Plot options and Show Cursor change no content, but each shows its
        // controls at once.
        require(!checked(item(shown, win::response_options)) &&
                    !IsWindowVisible(item(shown, win::response_copy)),
                "options start closed");
        click(item(shown, win::response_options));
        require(IsWindowVisible(item(shown, win::response_copy)) &&
                    IsWindowVisible(item(shown, win::response_smoothing)),
                "Plot options did not open");
        click(item(shown, win::response_cursor_toggle));
        require(IsWindowVisible(item(shown, win::response_cursor)), "Show Cursor");
        click(item(shown, win::response_cursor_toggle));
        require(!IsWindowVisible(item(shown, win::response_cursor)), "Show Cursor off");
        click(item(shown, win::response_options));
        require(!IsWindowVisible(item(shown, win::response_copy)), "Plot options did not close");
        // PLUG-76: Mix and Bypass add a sentence to the caption and move
        // nothing, in a view with a note under it (Impulse) and without.
        const auto mix_before = c.getParamNormalized(mix_id);
        for (const int view_index : {1, 0}) {
            SendMessageW(views, CB_SETCURSEL, static_cast<WPARAM>(view_index), 0);
            SendMessageW(shown, WM_COMMAND, MAKEWPARAM(win::response_view, CBN_SELCHANGE),
                         reinterpret_cast<LPARAM>(views));
            tick(shown, win::refresh_timer);
            const RECT steady = own_rect(shown);
            const RECT headline_at = own_rect(item(shown, win::response_headline));
            const auto caption = text(item(shown, win::response_caption));
            for (const auto& [mix, bypassed] : {std::pair{0.5, 0.0}, std::pair{0.5, 1.0},
                                                std::pair{0.01, 0.0}, std::pair{mix_before, 0.0}}) {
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
            }
        }
        SendMessageW(views, CB_SETCURSEL, 1, 0);
        SendMessageW(shown, WM_COMMAND, MAKEWPARAM(win::response_view, CBN_SELCHANGE),
                     reinterpret_cast<LPARAM>(views));
    }
    show_workspace(shown, convolver::view::Workspace::speakers);
    const auto manual = text(gain_box);
    const auto choose_gain = [&](WPARAM index) {
        SendMessageW(mode, CB_SETCURSEL, index, 0);
        SendMessageW(shown, WM_COMMAND,
                     MAKEWPARAM(win::settings + win::setting_stride + win::control, CBN_SELCHANGE),
                     reinterpret_cast<LPARAM>(mode));
    };
    choose_gain(1);
    const auto calculated = c.report();
    require(calculated && !calculated->gain_played.empty() &&
                utf8(text(gain_box)) == calculated->gain_played && IsWindowEnabled(gain_box) &&
                (GetWindowLongPtrW(gain_box, GWL_STYLE) & ES_READONLY) && !IsWindowEnabled(gain),
            "automatic gain must be readable, current and read-only before the timer");
    choose_gain(0);
    require(!(GetWindowLongPtrW(gain_box, GWL_STYLE) & ES_READONLY) && text(gain_box) == manual &&
                IsWindowEnabled(gain),
            "Manual must restore the editable gain immediately");

    // Reconnecting adopts the processor's values. This test host recorded
    // the earlier Gain and Mix edits without sending them in an audio block.
    const auto saved_gain = c.getParamNormalized(gain_id);
    const auto saved_mix = c.getParamNormalized(mix_id);
    choose_gain(1);
    check_delay(convolver::GainMode::no_clipping); // Hide Estimated's number this time.
    c.setParamNormalized(gain_id, saved_gain);
    c.setParamNormalized(mix_id, saved_mix);
    choose_gain(0);

    const auto active_tip = tip_text(shown, item(shown, win::status));
    require(!active_tip.empty() && active_tip != no_filter_tip,
            "the status word's tooltip did not follow the status: " + utf8(active_tip));
    // PLUG-73: as on macOS, the name's tooltip has all of it, the
    // description's gives the taps, and each Audio fact's label and value
    // give its help.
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
    // Speakers' words. The window keeps its size and place, a selection
    // in the rows holds their words back until it goes, and samples over
    // full scale show in Speakers and on its button in the bar, moving
    // nothing; Clear Peaks puts it back.
    {
        HWND rows = item(shown, win::output_rows);
        HWND speakers = item(shown, win::workspace_first + 1);
        play(p, 0.25f, 3);
        tick(shown, win::refresh_timer);
        const RECT steady = own_rect(shown);
        require(text(rows).find(L"dBFS now") != std::wstring::npos &&
                    text(rows).find(L'\t') != std::wstring::npos,
                "Speakers while playing: " + utf8(text(rows)));
        SetFocus(rows);
        SendMessageW(rows, EM_SETSEL, 0, 3);
        const auto held = text(rows);
        play(p, 0.5f, 3);
        tick(shown, win::refresh_timer);
        tick(shown, win::refresh_timer);
        require(text(rows) == held && selection(rows) == std::pair<DWORD, DWORD>{0, 3} &&
                    same_rect(own_rect(shown), steady),
                "a meter refresh replaced selected rows or moved the window: " + utf8(text(rows)));
        // The focus goes back to the host: the box keeps its selection,
        // hidden, and the rows are no longer held back for it.
        SetFocus(shown);
        tick(shown, win::refresh_timer); // The readings have not changed since.
        require(text(rows) != held,
                "rows held back while selected stayed stale after it: " + utf8(text(rows)));
        play(p, 4.f, 3);
        tick(shown, win::refresh_timer);
        require(text(item(shown, win::output_summary)).find(L"\u26A0 ") == 0 &&
                    text(item(shown, win::output_advice)).find(L"Clip-safe") !=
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
                    text(item(shown, win::output_advice)).find(L"Clip-safe") == std::wstring::npos,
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
    // the clipboard.
    show_workspace(shown, convolver::view::Workspace::details);
    require(IsWindowVisible(item(shown, win::diagnostics)) &&
                !IsWindowVisible(item(shown, win::output_rows)),
            "Details does not show Copy Diagnostics, or shows Speakers");
    click(item(shown, win::diagnostics));
    require(clipboard().find(L"Recent Convolver log lines for VST3 #") != std::wstring::npos,
            "diagnostics: " + utf8(clipboard().substr(0, 200)));
    require(text(item(shown, win::diagnostics)) == L"Copied", "the button does not say Copied");
    tick(shown, win::copied_timer);
    require(text(item(shown, win::diagnostics)) == L"Copy Diagnostics", "Copied stays");

    // What a screen reader reads, through UI Automation. Wine (where a
    // Linux session can run this test) does not give the names a window
    // sets through IAccPropServices, so it skips this part there.
    const auto bar_word = speakers_word(shown);
    for (const auto& [control, name] :
         {std::pair{gain, L"Gain"}, std::pair{gain_box, L"Gain (dB)"},
          std::pair{latency, L"Latency"}, std::pair{item(shown, win::choose), L"Choose Filter"},
          std::pair{item(shown, win::bypass), L"Bypass"},
          std::pair{item(shown, win::workspace_first + 1), bar_word.c_str()},
          std::pair{item(shown, win::output_rows), L"Output levels"}}) {
        if (under_wine())
            break;
        const auto spoken = spoken_name(control);
        require(spoken == name, "UI Automation name " + utf8(spoken) + ", not " + utf8(name));
    }

    // Tab moves from control to control, in reading order: Choose Filter,
    // Bypass; the Gain row's Gain mode list, its trackbar and its box.
    SetFocus(item(shown, win::choose));
    SendMessageW(item(shown, win::choose), WM_KEYDOWN, VK_TAB, 0);
    require(GetFocus() == item(shown, win::bypass), "Tab from Choose Filter");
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

    SendMessageW(shown, WM_KEYDOWN, VK_TAB, 0);
    require(GetFocus() == GetNextDlgTabItem(shown, nullptr, FALSE), "Tab from the background");
    require(GetWindowLongW(item(shown, win::reference), GWL_STYLE) & WS_VSCROLL,
            "Technical details need a scrollbar");

    // Showing the file, software and log lines (in Details) makes the
    // window taller: it asks the host for the new size.
    show_workspace(shown, convolver::view::Workspace::details);
    frame.asked.clear();
    click(item(shown, win::reference_toggle));
    RECT own;
    GetWindowRect(shown, &own);
    require(IsWindowVisible(item(shown, win::reference)) && !frame.asked.empty() &&
                frame.asked.back().getHeight() == own.bottom - own.top &&
                frame.asked.back().getWidth() == 560,
            "no resize request for a taller window");
    ViewRect now_size;
    require(view->getSize(&now_size) == kResultTrue &&
                now_size.getHeight() == frame.asked.back().getHeight(),
            "the host's size was not kept");
    // PLUG-102: Processing time lines arriving with audio (EDGE-23) scroll
    // in the details' height rather than resize the window (decision 25).
    {
        const RECT before = own_rect(shown);
        const auto asks = frame.asked.size();
        play(p, 0.25f, 4);
        tick(shown, win::refresh_timer);
        require(same_rect(own_rect(shown), before) && frame.asked.size() == asks &&
                    text(item(shown, win::reference)).find(L"Average block") != std::wstring::npos,
                "Processing time resized the window or was not shown: " +
                    utf8(text(item(shown, win::reference))));
    }
    // PLUG-102: a host that keeps the window shorter than it asks. The
    // window gives way: Technical details scroll in less height, down to
    // a few lines (least_part in window_model.hpp, 48 at 96 DPI), and the top
    // line stays at the top of the host's window. A host that then gives
    // more room has it taken.
    {
        const auto height = [](const RECT& r) { return r.bottom - r.top; };
        click(item(shown, win::reference_toggle)); // Folded again.
        const RECT folded = own_rect(shown);
        const double scale = (folded.right - folded.left) / 560.0;
        const auto least = static_cast<int>(std::lround(48 * scale));
        frame.refuse = true;
        frame.asked.clear();
        click(item(shown, win::reference_toggle));
        const RECT kept = own_rect(shown);
        const int details = height(own_rect(item(shown, win::reference)));
        RECT area{};
        GetClientRect(host, &area);
        MapWindowPoints(host, nullptr, reinterpret_cast<POINT*>(&area), 2);
        const int asked = frame.asked.empty() ? 0 : frame.asked.back().getHeight();
        require(asked > height(folded) && height(kept) < asked &&
                    IsWindowVisible(item(shown, win::reference)) && details >= least - 1 &&
                    (details <= least + 1 || height(kept) <= height(folded)) &&
                    own_rect(item(shown, win::choose)).top >= area.top &&
                    own_rect(item(shown, win::bypass)).right <= area.right,
                "a host that keeps the window short: " + std::to_string(height(kept)) +
                    " high, asked " + std::to_string(asked) + ", the host's " +
                    std::to_string(height(folded)) + ", Technical details " +
                    std::to_string(details));
        ViewRect roomier(0, 0, 560, asked + 400);
        require(view->onSize(&roomier) == kResultTrue, "onSize");
        require(height(own_rect(shown)) == asked &&
                    height(own_rect(item(shown, win::reference))) > details,
                "more room from the host was not taken: " +
                    std::to_string(height(own_rect(shown))) + ", asked " + std::to_string(asked));
        frame.refuse = false;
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
    }

    const auto tips_open = tip_windows().size();
    require(view->removed() == kResultOk &&
                FindWindowExW(host, nullptr, win::window_class, nullptr) == nullptr,
            "remove");
    // PLUG-67: closing the view takes its tooltips with it; they belong to
    // the host's window, which stays. Two: the window's, and the one the
    // Routing table makes for its cut-short cells (EDGE-2).
    require(tip_windows().size() + 2 == tips_open,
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
                checked(item(shown, win::workspace_first + 2)),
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
    // PLUG-102: the top line (Choose Filter, then the filter's name), the
    // problems area under it, then the description with the watch note at
    // the end of its line; on recovery the problems area goes and the top
    // line stays put.
    const RECT window_then = own_rect(shown), name_then = own_rect(item(shown, win::filter_name)),
               choose_then = own_rect(item(shown, win::choose)),
               watch_then = own_rect(item(shown, win::watch_note)),
               description_then = own_rect(item(shown, win::description)),
               headline_then = own_rect(item(shown, win::problem_headline)),
               message_then = own_rect(item(shown, win::message));
    require(name_then.left > choose_then.right && name_then.top < choose_then.bottom &&
                headline_then.top > choose_then.bottom && message_then.top > headline_then.top &&
                description_then.top > message_then.bottom &&
                watch_then.left > description_then.right &&
                watch_then.bottom >= description_then.top &&
                watch_then.top <= description_then.bottom,
            "PLUG-102 order and alignment");
    menu(win::menu_reload);
    tick(shown, win::refresh_timer);
    const RECT window_now = own_rect(shown), choose_now = own_rect(item(shown, win::choose));
    require(text(item(shown, win::status)) == L"Active" &&
                window_now.bottom - window_now.top < window_then.bottom - window_then.top &&
                choose_now.top - window_now.top == choose_then.top - window_then.top &&
                !IsWindowVisible(item(shown, win::problem_headline)) &&
                !IsWindowVisible(item(shown, win::message)),
            "recovery did not collapse message space or moved Choose Filter: " +
                utf8(text(item(shown, win::status))) + ", height " +
                std::to_string(window_now.bottom - window_now.top) + ", was " +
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
    // fixed while it was closed, opens as tall as a new window showing what
    // plays now, without the refusal's height as a blank gap.
    drop(shown, broken);
    require(text(item(shown, win::status)) == L"Active", "the refusal again");
    const RECT refused_window = own_rect(shown);
    require(view->removed() == kResultOk, "remove while refused");
    require(c.load_file(file.string()), "the filter fixed while the window was closed");
    require(view->attached(host, kPlatformTypeHWND) == kResultOk, "attach after the fix");
    pump();
    shown = FindWindowExW(host, nullptr, win::window_class, nullptr);
    require(shown != nullptr && text(item(shown, win::status)) == L"Active",
            "not Active when attached after the fix");
    const RECT fixed_window = own_rect(shown);
    require(fixed_window.bottom - fixed_window.top < refused_window.bottom - refused_window.top,
            "the window opened with the closed refusal's height: " +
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
    // A host that destroys its window before removing the view.
    DestroyWindow(host);
    pump();
    require(view->removed() == kResultOk, "remove after the host's window went");
    view->setFrame(nullptr);
    view->release();
    std::error_code ignored;
    fs::remove_all(folder, ignored);
    fs::remove_all(examples, ignored);
    if (made_resources)
        fs::remove(examples.parent_path(), ignored);
    convolver::forget_recent_files();
    p.setActive(false);
    p.disconnect(&c);
    c.disconnect(&p);
    c.terminate();
    p.terminate();
}

// PLUG-50: the note under the Gain row is in the size a view asks for
// before it is attached, before any control holds its text: a project
// restored in No clipping, with no filter, opens taller than one in Manual.
// (Other parts, such as Details' Audio facts, still arrive after opening,
// so the opening size is not compared with the size the window then asks.)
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
    require(with_note > manual,
            "the opening size has no room for the Gain note: " + std::to_string(with_note) +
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
        if (HWND fact = GetDlgItem(shown, id))
            ignored = ignored || text(fact).find(L"inputs 3\u20136 ignored") != std::wstring::npos;
    require(ignored, "Host channels does not name the ignored inputs");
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
    // even on a 5.1 bus. Windows indents each route with a tab.
    show_workspace(shown, convolver::view::Workspace::speakers);
    const auto rows = utf8(text(item(shown, win::output_rows)));
    const auto button = text(item(shown, win::workspace_first + 1));
    require(button == L"Outputs" && rows == SurroundCrossover::expected_rows("\r\n", "\t"),
            "Outputs for a 2 to 6 crossover: " + rows + " | " + utf8(button));
    c.setParamNormalized(bypass_id, 0.0);
    tick(shown, win::refresh_timer);
    require(view->removed() == kResultOk, "mix note remove");
    view->release();
    DestroyWindow(host);
    session.close();
}

// EDGE-2: the user resizes the window where the host lets them. The host
// asks checkSizeConstraint() for each size while the edge is dragged, then
// gives it (onSize): the window takes a width of 560 units or more and
// a height no shorter than its content at its least; the plot takes the
// extra height and width, and gives up height first, down to its least;
// where the window is wide enough, Show Cursor and Copy Data stand beside
// Plot shows; the size is remembered for the next window.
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
    show_workspace(shown, convolver::view::Workspace::response);
    for (int i = 0; i < 200 && !IsWindowVisible(item(shown, win::response_headline)); ++i) {
        Sleep(50);
        tick(shown, win::refresh_timer);
    }
    HWND plot = item(shown, win::response_plot);
    require(IsWindowVisible(plot), "resizing: no plot");
    const auto width_of = [](const RECT& r) { return r.right - r.left; };
    const auto height_of = [](const RECT& r) { return r.bottom - r.top; };
    const RECT opened = own_rect(shown);
    const double scale = width_of(opened) / 560.0;
    const auto units = [&](double u) { return static_cast<int>(std::lround(u * scale)); };
    const RECT plot_opened = own_rect(plot);
    require(width_of(opened) == units(560) &&
                std::abs(height_of(plot_opened) - units(convolver::view::plot_height)) <= 1,
            "resizing: opened " + std::to_string(width_of(opened)) + " wide, plot " +
                std::to_string(height_of(plot_opened)) + " high");
    // At the smallest width, Show Cursor and Copy Data are Plot options'.
    require(!IsWindowVisible(item(shown, win::response_cursor_toggle)) &&
                !IsWindowVisible(item(shown, win::response_copy)) &&
                IsWindowVisible(item(shown, win::response_options)),
            "resizing: the options at 560 units");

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

    // A drag that changes only the width: the window asks the host for
    // the height its content then takes, so the two never differ.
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

    // Wider and taller: the plot takes all of it, and the controls join
    // Plot shows' line, in the order they stand on screen.
    ViewRect larger(0, 0, units(760), height_of(opened) + units(200));
    require(view->checkSizeConstraint(&larger) == kResultTrue && larger.getWidth() == units(760) &&
                larger.getHeight() == height_of(opened) + units(200),
            "resizing: 760 refused");
    require(view->onSize(&larger) == kResultTrue, "resizing: onSize");
    pump();
    const RECT wide = own_rect(shown), plot_wide = own_rect(plot);
    HWND cursor_toggle = item(shown, win::response_cursor_toggle);
    HWND copy = item(shown, win::response_copy);
    HWND options = item(shown, win::response_options);
    require(width_of(wide) == units(760) && height_of(wide) == larger.getHeight() &&
                std::abs(width_of(plot_wide) - width_of(plot_opened) - units(200)) <= 1 &&
                height_of(plot_wide) >= height_of(plot_opened) + units(200) - 2,
            "resizing: at 760, window " + std::to_string(width_of(wide)) + " x " +
                std::to_string(height_of(wide)) + ", plot " + std::to_string(width_of(plot_wide)) +
                " x " + std::to_string(height_of(plot_wide)));
    require(!checked(options) && IsWindowVisible(cursor_toggle) && IsWindowVisible(copy) &&
                IsWindowVisible(options) &&
                own_rect(cursor_toggle).top < own_rect(item(shown, win::response_shows)).bottom &&
                own_rect(cursor_toggle).right <= own_rect(copy).left &&
                own_rect(copy).right <= own_rect(options).left &&
                own_rect(options).right <= wide.right,
            "resizing: Show Cursor and Copy Data beside Plot shows");
    require(GetNextDlgTabItem(shown, item(shown, win::response_shows), FALSE) == cursor_toggle &&
                GetNextDlgTabItem(shown, cursor_toggle, FALSE) == copy &&
                GetNextDlgTabItem(shown, copy, FALSE) == options,
            "resizing: Tab does not follow Plot shows' line");
    click(cursor_toggle);
    require(IsWindowVisible(item(shown, win::response_cursor)) && same_rect(own_rect(shown), wide),
            "resizing: Show Cursor beside Plot shows");
    click(cursor_toggle);
    // Impulse has no options left to show: the toggle goes.
    HWND views = item(shown, win::response_view);
    SendMessageW(views, CB_SETCURSEL, 0, 0);
    SendMessageW(shown, WM_COMMAND, MAKEWPARAM(win::response_view, CBN_SELCHANGE),
                 reinterpret_cast<LPARAM>(views));
    require(!IsWindowVisible(options) && IsWindowVisible(copy) && same_rect(own_rect(shown), wide),
            "resizing: Impulse kept the options' toggle");
    // Routing's output columns share the width the window has.
    SendMessageW(views, CB_SETCURSEL, 4, 0);
    SendMessageW(shown, WM_COMMAND, MAKEWPARAM(win::response_view, CBN_SELCHANGE),
                 reinterpret_cast<LPARAM>(views));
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
    }
    SendMessageW(views, CB_SETCURSEL, 1, 0);
    SendMessageW(shown, WM_COMMAND, MAKEWPARAM(win::response_view, CBN_SELCHANGE),
                 reinterpret_cast<LPARAM>(views));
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

    // Shorter than the content: the plot gives up height first, down to
    // its least, and every control stays inside the window.
    ViewRect shortest(0, 0, units(760), 10);
    require(view->checkSizeConstraint(&shortest) == kResultTrue && shortest.getHeight() <= least,
            "resizing: wider is not shorter at least");
    require(view->onSize(&shortest) == kResultTrue, "resizing: onSize short");
    pump();
    const RECT short_window = own_rect(shown);
    require(height_of(short_window) == shortest.getHeight() &&
                std::abs(height_of(own_rect(plot)) - units(convolver::view::least_plot)) <= 1 &&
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
    require(next && next->getSize(&next_size) == kResultTrue &&
                next_size.getWidth() == units(960) && next_size.getHeight() >= units(800) - 1,
            "resizing: the next window opens at " + std::to_string(next_size.getWidth()) + " x " +
                std::to_string(next_size.getHeight()));
    next->release();
    std::filesystem::remove(convolver::view::response_preferences_path(), ignored);
    session.close();
}
} // namespace

int main(int argc, char** argv) {
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    int status = 0;
    try {
        window(argc > 1 ? fs::path(argv[1]) : fs::path());
        mix_note();
        gain_note_in_opening_size();
        window_resizing();
        std::cout << "VST3 window checks passed\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        status = 1;
    }
    if (SUCCEEDED(com))
        CoUninitialize();
    return status;
}
