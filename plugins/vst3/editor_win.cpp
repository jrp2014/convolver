// SPDX-License-Identifier: GPL-2.0-or-later
// VST3-12: Convolver's window in VST3 hosts on Windows, the same window as on
// macOS (docs/use/plugin-window.md) built from Win32's standard
// controls, as the windows plan chose
// (docs/project/plans/2026-11-10-windows-linux-plugin-windows.md#the-win32-window).
// What it shows and what a user's action means come from the shared window
// model (portable/window_model.hpp), so both windows behave the same; this
// file keeps the controls and their layout.
//
// The view is the SDK's EditorView for kPlatformTypeHWND: the host asks its
// size (getSize), then attaches it to an HWND of its own (attached), where
// the view adds a child window holding the controls. The view asks the host
// to resize when its content changes height (IPlugFrame::resizeView) and is
// not resizable by the user. It talks only to the edit controller, on the
// host's UI thread, as editor.mm does on macOS: settings as parameter edits
// (beginEdit, performEdit, endEdit), the report read from the processor,
// and a chosen file the processor loads (Controller::load_file).
//
// The rest, as the plan describes it:
// - Common Controls 6: a DLL gets the current control styles only through an
//   activation context of its own, from the manifest built into it
//   (editor_win.manifest); the window creates its controls inside it.
// - Screen scaling: everything is laid out in units of 1/96 inch and scaled
//   to the window's DPI (GetDpiForWindow), with the system's message font at
//   that DPI; WM_DPICHANGED_AFTERPARENT, or the host's
//   IPlugViewContentScaleSupport, lays it out again.
// - Keyboard: the window is a control parent (WS_EX_CONTROLPARENT) and every
//   control moves the focus on Tab itself, since a plug-in does not run the
//   message loop that would call IsDialogMessage.
// - Light only: Win32's standard controls have no supported dark theme. In
//   high-contrast mode the window uses the system's colours only.
// - Accessibility: each trackbar, box and list is named by its setting
//   (IAccPropServices), so Narrator and NVDA read "Gain" through UI
//   Automation; the Gain and Mix trackbars' values are their settings' ("-6
//   dB", "50% wet"), not their positions (VST3-33); the status is a word,
//   never only a colour.
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00 // Windows 10: GetDpiForWindow and the rest.
#endif
#ifndef WINVER
#define WINVER _WIN32_WINNT
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "editor_win.hpp"
#include "editor.hpp"
#include "host_log.hpp"
#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"
#include "processor.hpp"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "recent_files.hpp"
#include "utf8.hpp"
#include "window_model.hpp"
#include <windows.h>

#include <commctrl.h>
// Instantiate the property GUIDs declared with DEFINE_GUID in oleacc.h.
#include <initguid.h>
#include <oleacc.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#ifdef _MSC_VER
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "oleacc.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "ole32.lib")
#endif

namespace convolver::vst3 {
namespace {
// DIAG-32: an HRESULT as Windows' documentation writes it (0x80070005), not
// as a signed number.
std::string hresult_text(HRESULT result) {
    char text[16];
    std::snprintf(text, sizeof text, "0x%08lX",
                  static_cast<unsigned long>(static_cast<std::uint32_t>(result)));
    return text;
}
using namespace Steinberg;
using namespace Steinberg::Vst;
using namespace convolver::view;

// IAccPropServices takes the object and child IDs as DWORD, while winuser.h
// defines OBJID_CLIENT as a (negative) LONG: the same 32 bits, as the DWORD
// the interface expects.
constexpr DWORD client_object = static_cast<DWORD>(OBJID_CLIENT);
constexpr DWORD self_child = CHILDID_SELF;

// The layout, in units of 1/96 inch, as the macOS window's points (the
// AppKit window VST3 and the Audio Unit share): a fixed width and a height
// that fits the content, one column top to bottom in reading and Tab order,
// the form's labels right-aligned with a colon. PLUG-73: the sizes both
// windows use come from the window model (layout in window_model.hpp); the
// rest are Win32's own controls'.
constexpr double width = layout::width;
constexpr double margin = layout::margin;
constexpr double inner = layout::inner;
constexpr double form_label = layout::form_label;
constexpr double form_gap = layout::form_gap;
constexpr double fact_label = layout::fact_label;
constexpr double padding = layout::padding;
// PLUG-76: the message grows to its text and note up to most_text, then
// scrolls, and collapses when empty (reverses PLUG-52's fixed slot).
constexpr double most_text = layout::most_text;
constexpr double value_box = layout::value_box;
constexpr double unit_width = layout::unit_width;
constexpr double button_height = 23;
constexpr double box_height = 21; // A typed value's box.
constexpr double check_height = 17;
constexpr double trackbar_height = 26;
constexpr double dot = 10; // The status's dot.

// Text between the shared model's UTF-8 and Win32's UTF-16; line ends as an
// edit box wants them.
std::wstring wide(const std::string& text) {
    if (text.empty())
        return {};
    const int n =
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring out(static_cast<std::size_t>(std::max(n, 0)), L'\0');
    if (n > 0)
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), n);
    return out;
}

// PLUG-10: the Output section's texts, as the controls show them and as
// arrange() measures them (also before the view is attached, for getSize).
// Samples over full scale: the summary after a warning sign.
std::wstring meter_summary_text(const OutputMeterContent& c) {
    return c.over ? L"\u26A0 " + wide(c.summary) : wide(c.summary);
}
std::wstring meter_rows_text(const OutputMeterContent& c) {
    std::wstring rows;
    for (const auto& row : c.rows)
        rows += (rows.empty() ? L"" : L"\r\n") + wide(row.text);
    return rows;
}
std::string utf8(const std::wstring& text) {
    if (text.empty())
        return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()),
                                      nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(std::max(n, 0)), '\0');
    if (n > 0)
        WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), out.data(), n,
                            nullptr, nullptr);
    return out;
}
std::wstring crlf(const std::wstring& text) {
    std::wstring out;
    out.reserve(text.size());
    for (const wchar_t c : text) {
        if (c == L'\n')
            out += L'\r';
        out += c;
    }
    return out;
}
std::wstring window_text(HWND control) {
    const int n = GetWindowTextLengthW(control);
    std::wstring text(static_cast<std::size_t>(std::max(n, 0)) + 1, L'\0');
    text.resize(static_cast<std::size_t>(GetWindowTextW(control, text.data(), n + 1)));
    return text;
}
void set_text(HWND control, const std::wstring& text) {
    if (control && window_text(control) != text)
        SetWindowTextW(control, text.c_str());
}

// This DLL, for its window class, its manifest and its activation context.
HMODULE own_module() {
    HMODULE module = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                           GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&own_module), &module);
    return module;
}

// PLUG-45: Try an Example's folder in this bundle, Contents/Resources/Examples
// beside the Contents/<architecture> folder that holds this DLL; empty when
// the DLL's name cannot be read.
std::filesystem::path examples_folder() {
    std::wstring name(MAX_PATH, L'\0');
    for (;;) {
        const DWORD length =
            GetModuleFileNameW(own_module(), name.data(), static_cast<DWORD>(name.size()));
        if (length == 0)
            return {};
        if (length < name.size()) {
            name.resize(length);
            break;
        }
        if (name.size() >= 32768) // Windows' longest path.
            return {};
        name.resize(name.size() * 2);
    }
    return std::filesystem::path(name).parent_path().parent_path() / L"Resources" /
           detail::utf8_path(try_examples_folder);
}

// What every open window shares: the window class and the activation
// context for Common Controls 6, made by the first window and released by
// the last, since a DLL's classes outlive it otherwise.
struct Shared {
    int windows = 0;
    HANDLE context = INVALID_HANDLE_VALUE;
    ATOM window_class = 0;
};
Shared& shared() {
    static Shared s;
    return s;
}

// Controls created while this is alive take Common Controls 6's styles.
class Styles {
  public:
    Styles() {
        if (shared().context != INVALID_HANDLE_VALUE)
            active_ = ActivateActCtx(shared().context, &cookie_) != FALSE;
    }
    ~Styles() {
        if (active_)
            DeactivateActCtx(0, cookie_);
    }
    Styles(const Styles&) = delete;
    Styles& operator=(const Styles&) = delete;

  private:
    ULONG_PTR cookie_ = 0;
    bool active_ = false;
};

// COM on this thread for the file dialog, Explorer and the accessible names;
// hosts have usually started it already.
class Com {
  public:
    Com() : started_(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) {}
    ~Com() {
        if (started_)
            CoUninitialize();
    }
    Com(const Com&) = delete;
    Com& operator=(const Com&) = delete;

  private:
    bool started_;
};

bool high_contrast() {
    HIGHCONTRASTW contrast{};
    contrast.cbSize = sizeof contrast;
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof contrast, &contrast, 0) &&
           (contrast.dwFlags & HCF_HIGHCONTRASTON);
}

COLORREF blend(COLORREF over, COLORREF under, double alpha) {
    const auto mix = [&](int a, int b) {
        return static_cast<BYTE>(std::lround(a * alpha + b * (1 - alpha)));
    };
    return RGB(mix(GetRValue(over), GetRValue(under)), mix(GetGValue(over), GetGValue(under)),
               mix(GetBValue(over), GetBValue(under)));
}

// The status ring can be wider than a stock DC pen. Keep the most recent
// pen for this editor; its key includes both the DPI-scaled width and the
// actual colour, including system colours used in high contrast.
class StatusPen {
  public:
    StatusPen() = default;
    StatusPen(const StatusPen&) = delete;
    StatusPen& operator=(const StatusPen&) = delete;
    ~StatusPen() {
        if (pen_)
            DeleteObject(pen_);
    }
    HPEN get(int width, COLORREF colour) {
        if (!pen_ || width != width_ || colour != colour_) {
            if (pen_)
                DeleteObject(pen_);
            pen_ = CreatePen(PS_SOLID, width, colour);
            width_ = width;
            colour_ = colour;
        }
        return pen_;
    }

  private:
    HPEN pen_ = nullptr;
    int width_ = 0;
    COLORREF colour_ = 0;
};

// DIAG-2's message as the window's text: the problem and what plays, then
// the cause and the fix on lines of their own.
std::wstring message_text(const WindowContent& c) {
    std::wstring text = wide(c.problem);
    if (!c.plays.empty())
        text += (text.empty() ? L"" : L" ") + wide(c.plays);
    if (!c.cause.empty())
        text += (text.empty() ? L"" : L"\r\n") + std::wstring(L"Cause: ") + wide(c.cause);
    if (!c.fix.empty())
        text += (text.empty() ? L"" : L"\r\n") + std::wstring(L"Fix: ") + wide(c.fix);
    return text;
}
// The file, software and log lines, "Label: value" each.
std::wstring reference_text(const std::vector<convolver::HostReference>& lines) {
    std::wstring text;
    for (const auto& [label, value] : lines)
        text += wide(label.empty() ? value : label + ": " + value) + L"\r\n";
    return text;
}
// The filter's facts' headings (made when asked, not as the DLL loads).
std::array<std::wstring, 4> fact_names() {
    return {wide(words::sample_rate), wide(words::channels), wide(words::length),
            wide(words::speakers)};
}
// DIAG-30: what screen readers call each fact's value, with its value after
// it: the Host and signal rows have a sample rate and channels too.
constexpr std::array<const wchar_t*, 4> fact_spoken{L"Filter sample rate", L"Filter channels",
                                                    L"Filter length", L"Filter speakers"};
// A unit without the space that leads it (" dB" reads as "dB").
std::wstring trimmed(const std::wstring& text) {
    const auto first = text.find_first_not_of(L' ');
    if (first == std::wstring::npos)
        return {};
    return text.substr(first, text.find_last_not_of(L' ') - first + 1);
}

// One of the settings (Gain, Gain mode, Mix, Latency) as a row of the form.
struct Setting {
    ParamID tag = 0;
    std::wstring name, unit, low, high;
    bool list = false;  // Gain mode, Latency: a list whose value is the item's index.
    bool taper = false; // PLUG-52: Gain's trackbar follows gain_position(), in thousandths.
    double minimum = 0, maximum = 1, initial = 0;
    std::vector<std::wstring> choices;
    HWND label = nullptr, control = nullptr, value = nullptr, unit_label = nullptr;
    HWND low_label = nullptr, high_label = nullptr;
    std::wstring spoken; // VST3-33: the trackbar's value as screen readers last got it.
};

// One Audio fact's row.
struct AudioRow {
    HWND label = nullptr, value = nullptr, note = nullptr;
};

class Editor final : public EditorView, public IPlugViewContentScaleSupport {
  public:
    explicit Editor(Controller& controller);
    ~Editor() override;
    Editor(const Editor&) = delete;
    Editor& operator=(const Editor&) = delete;

    tresult PLUGIN_API isPlatformTypeSupported(FIDString type) override {
        return type && std::strcmp(type, kPlatformTypeHWND) == 0 ? kResultTrue : kResultFalse;
    }
    tresult PLUGIN_API attached(void* parent, FIDString type) override;
    tresult PLUGIN_API removed() override;
    tresult PLUGIN_API setContentScaleFactor(ScaleFactor factor) override;

    OBJ_METHODS(Editor, EditorView)
    DEFINE_INTERFACES
    DEF_INTERFACE(IPlugViewContentScaleSupport)
    END_DEFINE_INTERFACES(EditorView)
    REFCOUNT_METHODS(EditorView)

  private:
    static LRESULT CALLBACK window_proc(HWND, UINT, WPARAM, LPARAM);
    static LRESULT CALLBACK control_proc(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    LRESULT handle(UINT, WPARAM, LPARAM);
    bool control_key(HWND control, UINT message, WPARAM key);

    Controller& owner() {
        return *static_cast<Controller*>(controller.get());
    }
    Parameter* parameter(ParamID tag) {
        return controller ? controller->getParameterObject(tag) : nullptr;
    }
    void add_setting(ParamID tag, const char* name, const char* unit);

    // Building, measuring and placing the controls.
    void create_controls();
    HWND make(const wchar_t* type, const std::wstring& text, DWORD style, int id,
              DWORD extended = 0);
    IAccPropServices* accessibility_service();
    void name_for_screen_readers(HWND control, const std::wstring& name);
    void describe_for_screen_readers(HWND control, const std::wstring& description);
    void tell_screen_readers(HWND control, const MSAAPROPID& property, const std::wstring& text);
    void value_for_screen_readers(Setting& s, const std::string& text);
    void scale_to(double scale);
    void make_fonts();
    void delete_fonts();
    COLORREF tone_colour(StatusTone) const;
    void make_tint();
    void add_tip(HWND control, const std::wstring& text);
    void set_tip(HWND control, const std::wstring& text);
    void drop_tip(HWND control);
    void close_window();
    void forget_controls();
    int px(double units) const {
        return static_cast<int>(std::lround(units * scale_));
    }
    struct Extent {
        int cx = 0, cy = 0;
    };
    Extent extent(HFONT font, const std::wstring& text) const;
    int wrapped_height(HFONT font, const std::wstring& text, int wide) const;
    int arrange(bool place, bool defer = true);
    void follow_size();

    // Reading the report and the settings.
    void refresh();
    WindowContent read_content();
    void show(const WindowContent& c);
    void rebuild_audio(const std::vector<convolver::HostFact>& facts);
    void show_meters(); // PLUG-10: the Output section, read at every refresh.
    void read_settings();
    void read_bypass();
    double plain(const Setting& s);
    int position(const Setting& s, double value) const;
    double value_at(const Setting& s, LRESULT position) const;
    std::wstring watch_note_text() const;

    // What the user does.
    void command(int id, int code, HWND control);
    void scrolled(HWND control, int code);
    SettingEdits::Host host_edits();
    void reset_setting(std::size_t i);
    void apply_typed(std::size_t i);
    bool load(const std::string& path);
    void choose_filter();
    void stop_choosing();
    void filter_menu();
    void menu_command(int id);
    void reload();
    void check_files();
    void copy_diagnostics();
    // DIAG-34: under this instance's tag, so its Copy Diagnostics has it.
    void log(const std::string& line) {
        if (controller)
            owner().log(line);
        else
            host_log("VST3", line);
    }
    void show_log();
    void dropped(HDROP drop);

    HWND parent_ = nullptr, hwnd_ = nullptr;
    double scale_ = 1;
    std::optional<double> host_scale_; // From setContentScaleFactor, until attached.
    HFONT body_ = nullptr, small_ = nullptr, heading_ = nullptr, strong_ = nullptr;
    HBRUSH tint_ = nullptr;
    COLORREF tint_colour_ = 0;
    COLORREF grey_ =
        0; // Secondary text: the system's grey text colour when the controls were made.
    HDC measure_ = nullptr;

    HWND title_ = nullptr, bypass_ = nullptr, name_ = nullptr, status_ = nullptr;
    std::array<HWND, 4> fact_headings_{}, fact_values_{};
    HWND choose_ = nullptr; // PLUG-50: Choose Filter, a split button with the file actions.
    HWND watch_note_ = nullptr;
    std::string shown_bypass_help_; // DIAG-30: what screen readers last got for Bypass.
    HWND filter_note_ = nullptr, message_ = nullptr, note_label_ = nullptr, note_ = nullptr;
    HWND mix_note_ = nullptr, audio_heading_ = nullptr;
    HWND reference_toggle_ = nullptr, diagnostics_ = nullptr, log_ = nullptr, reference_ = nullptr;
    // PLUG-10: the Output section, and what it showed last.
    HWND output_heading_ = nullptr, reset_peaks_ = nullptr, output_summary_ = nullptr;
    HWND output_advice_ = nullptr, output_rows_ = nullptr;
    OutputMeterReader meter_reader_;
    // What the Output section's controls show; before the first read (and
    // before the view is attached), what it shows before the host starts.
    std::optional<OutputMeterContent> meters_;
    OutputMeterContent meter_content() const {
        return meters_ ? *meters_ : OutputMeterReader().read(std::nullopt);
    }
    std::vector<Setting> settings_;
    std::size_t mix_ = SIZE_MAX;
    std::size_t gain_mode_ = SIZE_MAX; // PLUG-50: in the Gain row (the setting before it).
    std::vector<AudioRow> audio_;
    // Owned by the HWND's UI thread from attachment through WM_DESTROY or removal.
    std::optional<Com> accessibility_com_;
    IAccPropServices* accessibility_ = nullptr;
    std::vector<HWND> named_; // Controls with a name for screen readers, cleared on close.

    WindowContent content_; // What the window shows.
    std::optional<WindowContent>
        shown_; // What the controls show, so equal content keeps a selection.
    // The report shown_ was made from (PERF-33): an unchanged report is not
    // made into text again.
    std::optional<HostReport> read_;
    std::map<HWND, COLORREF> colours_; // Text colours other than the window's text colour.
    bool contrast_ = false;
    bool reference_shown_ = false;
    bool setting_text_ = false; // The window is writing a box's text, not the user.
    // Where the window paints: the status's dot, the message's box and the
    // separators.
    RECT dot_{}, box_{};
    StatusPen status_pen_;
    std::vector<int> separators_;
    HWND tips_ = nullptr; // The tooltips, made with the controls.
    // The status's colour, for its dot and the message's box; the word
    // itself is in the window's text colour (PLUG-73, as on macOS).
    COLORREF status_colour_ = 0;
    bool status_coloured_ = false; // False: No filter, Waiting for host, Bypassed.

    // PLUG-93: the open edit and the typed box, as the macOS window keeps them.
    SettingEdits edits_{host_edits()};
    ChooseRequests choose_requests_;
    IFileDialog* dialog_ = nullptr; // Choose File…'s dialog while it is open.
    int modal_ = 0;                 // The file dialog or the menu is open (ROBUST-21).
    FileWatch watch_;
    bool watching_ = true; // Auto-Reload While Window Is Open, in the Choose Filter menu.
    const std::filesystem::path examples_ = examples_folder(); // PLUG-45: Try an Example's.
};

Editor::Editor(Controller& controller) : EditorView(&controller) {
    auto& s = shared();
    if (s.windows++ == 0) {
        const HMODULE module = own_module();
        ACTCTXW context{};
        context.cbSize = sizeof context;
        context.dwFlags = ACTCTX_FLAG_HMODULE_VALID | ACTCTX_FLAG_RESOURCE_NAME_VALID;
        context.hModule = module;
        context.lpResourceName = MAKEINTRESOURCEW(2); // ISOLATIONAWARE_MANIFEST_RESOURCE_ID
        wchar_t path[MAX_PATH] = {};
        GetModuleFileNameW(module, path, MAX_PATH);
        context.lpSource = path;
        s.context = CreateActCtxW(&context);
        WNDCLASSEXW window_class{};
        window_class.cbSize = sizeof window_class;
        window_class.style = CS_HREDRAW | CS_VREDRAW;
        window_class.lpfnWndProc = window_proc;
        window_class.hInstance = module;
        window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        window_class.lpszClassName = win::window_class;
        s.window_class = RegisterClassExW(&window_class);
    }
    {
        Styles styles;
        INITCOMMONCONTROLSEX classes{};
        classes.dwSize = sizeof classes;
        classes.dwICC = ICC_STANDARD_CLASSES | ICC_BAR_CLASSES;
        InitCommonControlsEx(&classes);
    }
    add_setting(gain_id, words::gain, words::gain_unit);
    add_setting(gain_mode_id, words::gain_mode, "");
    add_setting(mix_id, words::mix, words::mix_unit);
    add_setting(latency_id, words::latency, "");
    for (std::size_t i = 0; i < settings_.size(); ++i) {
        if (settings_[i].tag == gain_id)
            settings_[i].taper = true;
        if (settings_[i].tag == mix_id) {
            mix_ = i;
            settings_[i].low = wide(words::dry); // As reverbs label a wet/dry slider.
            settings_[i].high = wide(words::wet);
        }
        if (settings_[i].tag == gain_mode_id && i > 0 && !settings_[i - 1].list)
            gain_mode_ = i;
    }
    measure_ = CreateCompatibleDC(nullptr);
    // The size the host asks for before attaching: at the host's scale if it
    // gave one, else the system's.
    content_ = read_content();
    scale_to(GetDpiForSystem() / 96.0);
}

Editor::~Editor() {
    stop_choosing();
    edits_.close();
    close_window();
    delete_fonts();
    if (tint_)
        DeleteObject(tint_);
    if (measure_)
        DeleteDC(measure_);
    auto& s = shared();
    if (--s.windows == 0) {
        if (s.window_class)
            UnregisterClassW(win::window_class, own_module());
        s.window_class = 0;
        if (s.context != INVALID_HANDLE_VALUE)
            ReleaseActCtx(s.context);
        s.context = INVALID_HANDLE_VALUE;
    }
}

// The host's side of the settings' edits: VST3's beginEdit, performEdit and
// endEdit, as the SDK asks of an editor.
SettingEdits::Host Editor::host_edits() {
    return {[this](std::size_t i) {
                if (controller && i < settings_.size())
                    controller->beginEdit(settings_[i].tag);
            },
            [this](std::size_t i) {
                if (controller && i < settings_.size())
                    controller->endEdit(settings_[i].tag);
            },
            [this](std::size_t i, double value) {
                Parameter* p = i < settings_.size() ? parameter(settings_[i].tag) : nullptr;
                if (!p)
                    return;
                const ParamValue normalized = p->toNormalized(value);
                owner().setParamNormalized(settings_[i].tag, normalized);
                controller->performEdit(settings_[i].tag, normalized);
            }};
}

void Editor::add_setting(ParamID tag, const char* name, const char* unit) {
    Parameter* p = parameter(tag);
    if (!p)
        return;
    Setting s;
    s.tag = tag;
    s.name = wide(name);
    s.unit = trimmed(wide(unit)); // " dB" reads as "dB" in its own label.
    s.minimum = p->toPlain(0);
    s.maximum = p->toPlain(1);
    s.initial = p->toPlain(p->getInfo().defaultNormalizedValue);
    if (p->getInfo().flags & ParameterInfo::kIsList) {
        s.list = true;
        for (int32 i = 0; i <= p->getInfo().stepCount; ++i) {
            String128 text{};
            p->toString(p->toNormalized(i), text);
            // Unit for unit: Windows' wchar_t is UTF-16 too, so accents and
            // surrogate pairs pass unchanged (VST3-35).
            std::wstring item;
            for (std::size_t c = 0; c < 128 && text[c]; ++c)
                item += static_cast<wchar_t>(text[c]);
            s.choices.push_back(item);
        }
    }
    settings_.push_back(std::move(s));
}

// The window is made when the host attaches the view, and goes when it
// removes it. ROBUST-21: no exception (memory running out) leaves a call
// the host makes on the view; a window that could not be made whole is
// closed, and the host told the view did not attach.
tresult PLUGIN_API Editor::attached(void* parent, FIDString type) try {
    if (!parent || isPlatformTypeSupported(type) != kResultTrue || !shared().window_class)
        return kResultFalse;
    if (hwnd_)
        removed();     // A host that attaches again without removing first.
    forget_controls(); // What a window the host closed first left behind.
    parent_ = static_cast<HWND>(parent);
    hwnd_ =
        CreateWindowExW(WS_EX_CONTROLPARENT | WS_EX_ACCEPTFILES, win::window_class, L"Convolver",
                        WS_CHILD | WS_CLIPCHILDREN | WS_TABSTOP, 0, 0, rect.getWidth(),
                        rect.getHeight(), parent_, nullptr, own_module(), this);
    if (!hwnd_)
        return kResultFalse;
    const tresult result = EditorView::attached(parent, type);
    contrast_ = high_contrast();
    accessibility_com_.emplace();
    create_controls();
    // Read before scale_to() lays it out, so the initial size matches what
    // the window shows now.
    content_ = read_content();
    scale_to(GetDpiForWindow(hwnd_) / 96.0);
    shown_.reset();
    refresh();
    ShowWindow(hwnd_, SW_SHOWNA);
    // PERF-33: a tenth of each interval's leeway, so Windows can wake for
    // these timers together with others.
    SetCoalescableTimer(hwnd_, win::refresh_timer, static_cast<UINT>(refresh_ms), nullptr,
                        static_cast<ULONG>(refresh_ms / 10));
    SetCoalescableTimer(hwnd_, win::files_timer, static_cast<UINT>(files_ms), nullptr,
                        static_cast<ULONG>(files_ms / 10));
    return result;
} catch (...) {
    close_window();
    parent_ = nullptr;
    EditorView::removed();
    return kResultFalse;
}

tresult PLUGIN_API Editor::removed() try {
    // A file chosen for this window, or a drag it no longer sees, ends here.
    stop_choosing();
    edits_.close();
    close_window();
    parent_ = nullptr;
    return EditorView::removed();
} catch (...) { // ROBUST-21: the window goes all the same.
    close_window();
    parent_ = nullptr;
    return EditorView::removed();
}

// The window and its controls go; the view stays, ready to be attached
// again with everything made afresh.
void Editor::close_window() {
    if (!hwnd_)
        return;
    forget_controls(); // The tooltips too (PLUG-67).
    HWND window = hwnd_;
    hwnd_ = nullptr; // What the closing controls send no longer reaches the view.
    DestroyWindow(window);
}

// Forgets what belonged to the window's controls: its timers, the names
// given to screen readers, the Audio rows, the colours, what the controls
// show and where the window paints.
void Editor::forget_controls() {
    watch_.enable(false);
    if (hwnd_) {
        KillTimer(hwnd_, win::refresh_timer);
        KillTimer(hwnd_, win::files_timer);
        KillTimer(hwnd_, win::copied_timer);
    }
    if (accessibility_) {
        const std::array<MSAAPROPID, 3> props{PROPID_ACC_NAME, PROPID_ACC_VALUE,
                                              PROPID_ACC_DESCRIPTION};
        for (HWND control : named_)
            accessibility_->ClearHwndProps(control, client_object, self_child, props.data(),
                                           static_cast<int>(props.size()));
        accessibility_->Release();
        accessibility_ = nullptr;
    }
    named_.clear();
    accessibility_com_.reset();
    for (auto& s : settings_)
        s.spoken.clear(); // The next window's trackbars have no value yet.
    shown_bypass_help_.clear();
    audio_.clear();
    colours_.clear();
    separators_.clear();
    dot_ = {};
    box_ = {};
    reference_shown_ = false;
    shown_.reset();
    meters_.reset();
    meter_reader_ = {};
    // The tooltips belong to the host's top-level window, not the view (a
    // child window cannot own one), so the view going leaves them unless
    // destroyed here (PLUG-67): when the view is removed, and (ROBUST-18)
    // when the host destroys a window between its top level and the view,
    // which reaches the view's WM_DESTROY. A host that destroys its top-level
    // window has destroyed them first, its owned windows.
    if (tips_ && IsWindow(tips_))
        DestroyWindow(tips_);
    tips_ = nullptr;
    // ROBUST-21: the controls went with the window, so no handle to one is
    // kept: Windows may give it to another window, which a layout before
    // the next attach (setContentScaleFactor()) would read or move. What
    // was typed in a box went with it, so the next window's box is not
    // taken for typed in.
    title_ = bypass_ = name_ = status_ = nullptr;
    fact_headings_ = {};
    fact_values_ = {};
    choose_ = watch_note_ = nullptr;
    filter_note_ = message_ = note_label_ = note_ = nullptr;
    mix_note_ = audio_heading_ = nullptr;
    reference_toggle_ = diagnostics_ = log_ = reference_ = nullptr;
    output_heading_ = reset_peaks_ = output_summary_ = output_advice_ = output_rows_ = nullptr;
    for (std::size_t i = 0; i < settings_.size(); ++i) {
        auto& s = settings_[i];
        s.label = s.control = s.value = s.unit_label = s.low_label = s.high_label = nullptr;
        edits_.drop_typing(i);
    }
}

tresult PLUGIN_API Editor::setContentScaleFactor(ScaleFactor factor) try {
    if (!(factor > 0) || !std::isfinite(factor)) // ROBUST-21: nor infinite.
        return kInvalidArgument;
    host_scale_ = factor;
    // A window that knows its DPI follows the DPI; the host's factor sizes
    // the view before it is attached. PLUG-93: on purpose, since hosts
    // differ in what they send: some send 1 whatever the screen's scaling
    // (Cubase 10 and REAPER, as JUCE's forum reports), others the screen's
    // own, which the DPI already gives. An unchanged scale makes no fonts
    // and lays nothing out again (ROBUST-21).
    const double scale = hwnd_ ? GetDpiForWindow(hwnd_) / 96.0 : factor;
    if (!hwnd_ || scale != scale_)
        scale_to(scale);
    return kResultTrue;
} catch (...) { // ROBUST-21: out of memory laying the window out.
    return kInternalError;
}

// ROBUST-21: no exception (memory running out) leaves a window procedure,
// which would unwind through Windows' own code into the host; the message
// gets Windows' default handling instead.
LRESULT CALLBACK Editor::window_proc(HWND window, UINT message, WPARAM w, LPARAM l) try {
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<CREATESTRUCTW*>(l);
        SetWindowLongPtrW(window, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto* editor = reinterpret_cast<Editor*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCDESTROY) {
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        // A host that destroyed its own window before removing the view:
        // the view no longer has a window.
        if (editor && editor->hwnd_ == window) {
            editor->hwnd_ = nullptr;
            editor->parent_ = nullptr;
        }
        return DefWindowProcW(window, message, w, l);
    }
    if (!editor || editor->hwnd_ != window)
        return DefWindowProcW(window, message, w, l);
    return editor->handle(message, w, l);
} catch (...) {
    return DefWindowProcW(window, message, w, l);
}

LRESULT Editor::handle(UINT message, WPARAM w, LPARAM l) {
    switch (message) {
    case WM_TIMER:
        // ROBUST-21: nothing loads or resizes the view under the file
        // dialog or the menu, whose modal loops still deliver timers; the
        // next tick after they close does it.
        if (modal_ && (w == win::refresh_timer || w == win::files_timer))
            return 0;
        if (w == win::refresh_timer) {
            // The report only while the window is on screen: a host that
            // keeps a hidden window does not have it polled.
            if (IsWindowVisible(hwnd_) && !IsIconic(GetAncestor(hwnd_, GA_ROOT)))
                refresh();
        } else if (w == win::files_timer) {
            check_files();
        } else if (w == win::copied_timer) {
            KillTimer(hwnd_, win::copied_timer);
            set_text(diagnostics_, wide(words::copy_diagnostics));
        }
        return 0;
    case WM_COMMAND:
        command(LOWORD(w), HIWORD(w), reinterpret_cast<HWND>(l));
        return 0;
    case WM_NOTIFY:
        if (reinterpret_cast<const NMHDR*>(l)->code == BCN_DROPDOWN &&
            reinterpret_cast<const NMHDR*>(l)->hwndFrom == choose_)
            filter_menu(); // May release this view: nothing after it.
        return 0;
    case WM_HSCROLL:
        scrolled(reinterpret_cast<HWND>(l), LOWORD(w));
        return 0;
    case WM_DROPFILES:
        dropped(reinterpret_cast<HDROP>(w));
        return 0;
    case WM_DPICHANGED_AFTERPARENT:
        scale_to(GetDpiForWindow(hwnd_) / 96.0);
        return 0;
    case WM_SETTINGCHANGE:
    case WM_SYSCOLORCHANGE: {
        contrast_ = high_contrast();
        const COLORREF grey = GetSysColor(COLOR_GRAYTEXT);
        for (auto& entry : colours_)
            if (entry.second == grey_)
                entry.second = grey;
        grey_ = grey;
        make_tint();
        scale_to(GetDpiForWindow(hwnd_) / 96.0); // The message font may have changed too.
        InvalidateRect(hwnd_, nullptr, TRUE);
        return 0;
    }
    case WM_CTLCOLORSTATIC:
    case WM_CTLCOLOREDIT:
    case WM_CTLCOLORBTN: {
        // Text colours other than the window's (secondary text, a problem),
        // unless high contrast is on; the box's tint behind the message.
        const auto dc = reinterpret_cast<HDC>(w);
        const auto control = reinterpret_cast<HWND>(l);
        const auto found = colours_.find(control);
        SetTextColor(dc, found != colours_.end() && !contrast_ ? found->second
                                                               : GetSysColor(COLOR_WINDOWTEXT));
        const bool boxed = !contrast_ && content_.boxed() && tint_ &&
                           (control == message_ || control == note_label_ || control == note_);
        SetBkColor(dc, boxed ? tint_colour_ : GetSysColor(COLOR_WINDOW));
        return reinterpret_cast<LRESULT>(boxed ? tint_ : GetSysColorBrush(COLOR_WINDOW));
    }
    case WM_ERASEBKGND: {
        RECT all;
        GetClientRect(hwnd_, &all);
        FillRect(reinterpret_cast<HDC>(w), &all, GetSysColorBrush(COLOR_WINDOW));
        return 1;
    }
    case WM_PAINT: {
        PAINTSTRUCT paint;
        const HDC dc = BeginPaint(hwnd_, &paint);
        // The separators.
        const auto old_pen = SelectObject(dc, GetStockObject(DC_PEN));
        const auto old_pen_colour = SetDCPenColor(dc, GetSysColor(COLOR_3DSHADOW));
        for (const int y : separators_) {
            MoveToEx(dc, px(margin), y, nullptr);
            LineTo(dc, px(margin + inner), y);
        }
        // The message's box, tinted with the status colour, round a problem.
        if (content_.boxed() && tint_ && !IsRectEmpty(&box_)) {
            const COLORREF edge = contrast_ ? GetSysColor(COLOR_WINDOWTEXT)
                                            : blend(tone_colour(content_.message_tone()),
                                                    GetSysColor(COLOR_WINDOW), 0.4);
            SetDCPenColor(dc, edge);
            // ROBUST-21: in high contrast the box is the window's colour, as
            // the text inside it is (WM_CTLCOLORSTATIC), not the tint.
            const auto old_brush =
                SelectObject(dc, contrast_ ? GetSysColorBrush(COLOR_WINDOW) : tint_);
            RoundRect(dc, box_.left, box_.top, box_.right, box_.bottom, px(8), px(8));
            SelectObject(dc, old_brush);
        }
        // The status's dot, filled in its colour where macOS draws a filled
        // symbol (Active, Load failed, Audio fault) and a ring where it draws
        // an outline (Waiting for host, Mismatch, Bypassed, No filter); the
        // status word beside it
        // says the same. The plain statuses' ring is grey, as macOS draws
        // their symbol in the secondary colour.
        if (!IsRectEmpty(&dot_)) {
            const COLORREF colour = contrast_          ? GetSysColor(COLOR_WINDOWTEXT)
                                    : status_coloured_ ? status_colour_
                                                       : grey_;
            SelectObject(dc, status_pen_.get(std::max(1, px(1.5)), colour));
            const bool filled = content_.symbol == StatusSymbol::active ||
                                content_.symbol == StatusSymbol::failed ||
                                content_.symbol == StatusSymbol::fault;
            const auto old_brush =
                SelectObject(dc, GetStockObject(filled ? DC_BRUSH : HOLLOW_BRUSH));
            const auto old_brush_colour = filled ? SetDCBrushColor(dc, colour) : CLR_INVALID;
            Ellipse(dc, dot_.left, dot_.top, dot_.right, dot_.bottom);
            SelectObject(dc, old_brush);
            if (filled)
                SetDCBrushColor(dc, old_brush_colour);
        }
        SelectObject(dc, old_pen);
        SetDCPenColor(dc, old_pen_colour);
        EndPaint(hwnd_, &paint);
        return 0;
    }
    case WM_LBUTTONDOWN:
        SetFocus(hwnd_); // A click beside the controls ends typing in a box.
        return 0;
    case WM_DESTROY: // Only when the host destroys its window first (removed() forgets first).
        stop_choosing();
        edits_.close();
        forget_controls();
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd_, message, w, l);
}

// Every control moves the focus on Tab, a setting's box takes Return (set
// the value) and Escape (show the setting again), a click on a slider drops
// what was typed in its box, and Ctrl-click puts its default back.
LRESULT CALLBACK Editor::control_proc(HWND control, UINT message, WPARAM w, LPARAM l, UINT_PTR,
                                      DWORD_PTR data) try {
    auto* editor = reinterpret_cast<Editor*>(data);
    if (message == WM_NCDESTROY)
        RemoveWindowSubclass(control, control_proc, 1);
    else if (editor && editor->hwnd_ && editor->control_key(control, message, w))
        return 0;
    return DefSubclassProc(control, message, w, l);
} catch (...) { // ROBUST-21, as window_proc().
    return DefSubclassProc(control, message, w, l);
}

bool Editor::control_key(HWND control, UINT message, WPARAM key) {
    if (message == WM_LBUTTONDOWN) {
        for (std::size_t i = 0; i < settings_.size(); ++i) {
            if (settings_[i].list || control != settings_[i].control)
                continue;
            // PLUG-67, PLUG-68: a click on the slider drops what was typed
            // in its box and not set with Return, as on the Mac, before the
            // trackbar takes the focus from the box: leaving the box would
            // otherwise set it (an edit of its own, or a beep) before the
            // click's own change.
            edits_.drop_typing(i);
            // PLUG-52: Ctrl-click puts the default back (the whole click:
            // the trackbar does not see it, so the thumb does not jump).
            if (!(key & MK_CONTROL))
                break;
            SetFocus(control);
            reset_setting(i);
            return true;
        }
    }
    if (message == WM_KEYDOWN && key == VK_TAB) {
        const bool back = GetKeyState(VK_SHIFT) < 0;
        if (HWND next = GetNextDlgTabItem(hwnd_, control, back ? TRUE : FALSE))
            SetFocus(next);
        return true;
    }
    for (std::size_t i = 0; i < settings_.size(); ++i) {
        Setting& s = settings_[i];
        if (s.list || control != s.value)
            continue;
        if (message == WM_KEYDOWN && key == VK_RETURN) {
            apply_typed(i);
            SendMessageW(control, EM_SETSEL, 0, -1);
            return true;
        }
        if (message == WM_KEYDOWN && key == VK_ESCAPE) {
            edits_.drop_typing(i);
            read_settings();
            SendMessageW(control, EM_SETSEL, 0, -1);
            return true;
        }
    }
    // A single-line box beeps at these characters; the keys above did it.
    return message == WM_CHAR && (key == L'\t' || key == L'\r' || key == 0x1b);
}

HWND Editor::make(const wchar_t* type, const std::wstring& text, DWORD style, int id,
                  DWORD extended) {
    HWND control =
        CreateWindowExW(extended, type, text.c_str(), WS_CHILD | style, 0, 0, 0, 0, hwnd_,
                        reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), own_module(), nullptr);
    if (control)
        SetWindowSubclass(control, control_proc, 1, reinterpret_cast<DWORD_PTR>(this));
    return control;
}

// An attachment reuses one COM service. If creation failed, the next
// annotation can try again on the same window thread.
IAccPropServices* Editor::accessibility_service() {
    if (!accessibility_ && accessibility_com_)
        CoCreateInstance(CLSID_AccPropServices, nullptr, CLSCTX_INPROC_SERVER, IID_IAccPropServices,
                         reinterpret_cast<void**>(&accessibility_));
    return accessibility_;
}

// The name Narrator and NVDA read for a control whose own text is not its
// name (a trackbar, a box, a list), through UI Automation's MSAA bridge.
void Editor::name_for_screen_readers(HWND control, const std::wstring& name) {
    tell_screen_readers(control, PROPID_ACC_NAME, name);
}

// DIAG-30: what a control does, read after its name, where a tooltip alone
// says it (Bypass, whose help changes with what bypass plays).
void Editor::describe_for_screen_readers(HWND control, const std::wstring& description) {
    tell_screen_readers(control, PROPID_ACC_DESCRIPTION, description);
}

void Editor::tell_screen_readers(HWND control, const MSAAPROPID& property,
                                 const std::wstring& text) {
    if (!control)
        return;
    auto* service = accessibility_service();
    if (!service)
        return;
    // Some of these change while the window is open (the filter facts, the
    // bypass help), so a control is recorded once, to be cleared with the rest.
    if (SUCCEEDED(
            service->SetHwndPropStr(control, client_object, self_child, property, text.c_str())) &&
        std::find(named_.begin(), named_.end(), control) == named_.end())
        named_.push_back(control);
}

// VST3-33: the value Narrator and NVDA read for the Gain or Mix trackbar, its
// setting with the unit ("-6 dB", "50% wet"), not the trackbar's position,
// which for Gain is not even in decibels (PLUG-52's taper). Set whenever the
// value changes, from the keyboard, a drag, the box or the host's
// automation; the trackbar's own notice of a move can come first, so a
// screen reader is told again once the value is in place.
void Editor::value_for_screen_readers(Setting& s, const std::string& text) {
    if (!s.control)
        return;
    const std::wstring spoken = wide(text);
    if (spoken == s.spoken)
        return;
    auto* service = accessibility_service();
    if (!service)
        return;
    const MSAAPROPID value = PROPID_ACC_VALUE;
    const HRESULT set =
        spoken.empty()
            ? service->ClearHwndProps(s.control, client_object, self_child, &value, 1)
            : service->SetHwndPropStr(s.control, client_object, self_child, value, spoken.c_str());
    if (FAILED(set))
        return;
    s.spoken = spoken;
    NotifyWinEvent(EVENT_OBJECT_VALUECHANGE, s.control, OBJID_CLIENT, CHILDID_SELF);
}

void Editor::create_controls() {
    Styles styles;
    grey_ = GetSysColor(COLOR_GRAYTEXT);
    const DWORD label = SS_LEFT | SS_NOPREFIX;
    const DWORD shown = WS_VISIBLE;
    // Which instance this is, with Bypass at the end of the same line.
    title_ = make(L"STATIC", L"", shown | label | SS_ENDELLIPSIS, win::title);
    bypass_ =
        make(L"BUTTON", wide(words::bypass), shown | WS_TABSTOP | BS_AUTOCHECKBOX, win::bypass);
    // The heading: the filter's file name (a long one loses its middle, so
    // the extension stays, and its tooltip has all of it), the status beside
    // it as a dot and a word. SS_NOTIFY: a static control has a tooltip only
    // if it takes the mouse.
    name_ = make(L"STATIC", L"", shown | label | SS_PATHELLIPSIS | SS_NOTIFY, win::filter_name);
    status_ = make(L"STATIC", L"", shown | SS_RIGHT | SS_NOPREFIX | SS_NOTIFY, win::status);
    const auto headings = fact_names();
    for (std::size_t i = 0; i < headings.size(); ++i) {
        fact_headings_[i] = make(L"STATIC", headings[i], label | SS_NOTIFY,
                                 win::fact_headings + static_cast<int>(i));
        fact_values_[i] = make(L"STATIC", L"", label | SS_ENDELLIPSIS | SS_NOTIFY,
                               win::fact_values + static_cast<int>(i));
        colours_[fact_headings_[i]] = grey_;
        name_for_screen_readers(fact_values_[i], fact_spoken[i]);
    }
    // PLUG-50, PLUG-76: Choose Filter directly below the filter facts, aligned
    // with the filter's name, holding every file action; the single-line watch
    // note sits beside it with the full filename in its tooltip and window text.
    choose_ = make(L"BUTTON", wide(words::choose_filter), shown | WS_TABSTOP | BS_SPLITBUTTON,
                   win::choose);
    name_for_screen_readers(choose_, wide(words::choose_filter));
    watch_note_ = make(L"STATIC", L"", label | SS_ENDELLIPSIS | SS_NOTIFY, win::watch_note);
    colours_[watch_note_] = grey_;
    filter_note_ = make(L"STATIC", L"", label | SS_NOTIFY, win::filter_note);
    colours_[filter_note_] = grey_;
    // DIAG-2's message: read-only text the user can select and copy, in a
    // box tinted with the status colour when it states a problem; hidden when empty.
    message_ =
        make(L"EDIT", L"", WS_TABSTOP | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, win::message);
    name_for_screen_readers(message_, wide(words::status_details));
    note_label_ = make(L"STATIC", L"Note:", SS_RIGHT | SS_NOPREFIX, win::note_label);
    note_ = make(L"STATIC", L"", label, win::note);
    colours_[note_label_] = colours_[note_] = grey_;
    // The settings, each a row of the form; Gain mode's list first in Tab
    // order, since it leads the Gain row.
    std::vector<std::size_t> order;
    for (std::size_t i = 0; i < settings_.size(); ++i)
        order.push_back(i);
    if (gain_mode_ != SIZE_MAX)
        std::swap(order[gain_mode_ - 1], order[gain_mode_]);
    for (const std::size_t i : order) {
        Setting& s = settings_[i];
        const int id = win::settings + win::setting_stride * static_cast<int>(i);
        s.label = make(L"STATIC", s.name + L":",
                       (i == gain_mode_ ? 0 : shown) | SS_RIGHT | SS_NOPREFIX, id + win::label);
        if (s.list) {
            s.control = make(WC_COMBOBOXW, L"", shown | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
                             id + win::control);
            for (const auto& item : s.choices)
                SendMessageW(s.control, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item.c_str()));
            // Latency's time; the note under the Gain row comes after
            // Gain's controls (below), in reading order.
            if (i != gain_mode_) {
                s.value = make(L"STATIC", L"", shown | label, id + win::value);
                colours_[s.value] = grey_;
            }
        } else {
            s.control = make(TRACKBAR_CLASSW, L"", shown | WS_TABSTOP | TBS_HORZ | TBS_NOTICKS,
                             id + win::control);
            const int steps = position(s, s.maximum);
            SendMessageW(s.control, TBM_SETRANGEMIN, FALSE, 0);
            SendMessageW(s.control, TBM_SETRANGEMAX, FALSE, steps);
            // Mix: 1% and 10%. Gain: 1% and 10% of its travel (PLUG-52).
            SendMessageW(s.control, TBM_SETLINESIZE, 0, 10);
            SendMessageW(s.control, TBM_SETPAGESIZE, 0, 100);
            s.value = make(L"EDIT", L"", shown | WS_TABSTOP | WS_BORDER | ES_RIGHT | ES_AUTOHSCROLL,
                           id + win::value);
            // DIAG-30: not the trackbar's name alone, and with the unit
            // the box leaves to the label after it ("Gain (dB)").
            name_for_screen_readers(
                s.value, s.unit.empty() ? s.name : s.name + L" (" + trimmed(s.unit) + L")");
            s.unit_label = make(L"STATIC", s.unit, shown | label, id + win::unit);
            colours_[s.unit_label] = grey_;
            if (!s.low.empty()) {
                s.low_label = make(L"STATIC", s.low, shown | label, id + win::low);
                s.high_label =
                    make(L"STATIC", s.high, shown | SS_RIGHT | SS_NOPREFIX, id + win::high);
                colours_[s.low_label] = colours_[s.high_label] = grey_;
            }
        }
        name_for_screen_readers(s.control, s.name);
        if (i + 1 == gain_mode_) { // The note under the Gain row, after the row.
            Setting& m = settings_[gain_mode_];
            m.value = make(L"STATIC", L"", shown | label,
                           win::settings + win::setting_stride * static_cast<int>(gain_mode_) +
                               win::value);
            colours_[m.value] = grey_;
        }
    }
    if (mix_ != SIZE_MAX) {
        mix_note_ = make(L"STATIC", L"", label, win::mix_note);
        colours_[mix_note_] = grey_;
    }
    audio_heading_ =
        make(L"STATIC", wide(words::host_and_signal), shown | label, win::audio_heading);
    // PLUG-10: what the outputs actually played, under the Audio facts.
    output_heading_ = make(L"STATIC", wide(words::output), shown | label, win::output_heading);
    reset_peaks_ = make(L"BUTTON", wide(words::reset_peaks), shown | WS_TABSTOP | BS_PUSHBUTTON,
                        win::reset_peaks);
    output_summary_ = make(L"STATIC", L"", shown | label | SS_NOTIFY, win::output_summary);
    output_advice_ = make(L"STATIC", L"", label, win::output_advice);
    colours_[output_advice_] = RGB(196, 43, 28);
    // Its own text is what a screen reader reads: a name set for it would
    // hide every output's reading.
    output_rows_ = make(L"STATIC", L"", shown | label | SS_NOTIFY, win::output_rows);
    // The file, software and log lines, folded away, with Copy Diagnostics
    // and Show Log on their row.
    reference_toggle_ = make(L"BUTTON", L"Show technical details",
                             shown | WS_TABSTOP | BS_AUTOCHECKBOX, win::reference_toggle);
    diagnostics_ = make(L"BUTTON", wide(words::copy_diagnostics),
                        shown | WS_TABSTOP | BS_PUSHBUTTON, win::diagnostics);
    log_ = make(L"BUTTON", L"Show Log in Explorer", shown | WS_TABSTOP | BS_PUSHBUTTON, win::log);
    reference_ = make(L"EDIT", L"", WS_TABSTOP | ES_MULTILINE | ES_READONLY, win::reference);
    name_for_screen_readers(reference_, wide(words::technical_details));

    // Tooltips, as the macOS window has them, from the shared window model
    // (PLUG-73). The width tips wrap at is set in scale_to(), for each DPI.
    tips_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
                            WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, CW_USEDEFAULT, CW_USEDEFAULT,
                            CW_USEDEFAULT, CW_USEDEFAULT, hwnd_, nullptr, own_module(), nullptr);
    add_tip(bypass_, wide(bypass_help));
    add_tip(choose_, wide(choose_help(true))); // The split button's arrow opens the menu.
    add_tip(diagnostics_, wide(diagnostics_help));
    add_tip(reset_peaks_, L"Starts the peaks and the counts of samples over full scale afresh.");
    add_tip(output_summary_, L"");
    add_tip(output_rows_, L"");
    add_tip(log_, wide(log_help("File Explorer")));
    for (const auto& s : settings_) {
        if (s.list) { // PLUG-65: Gain mode's and Latency's, shared with macOS.
            add_tip(s.control, wide(choice_help(utf8(s.name))));
            continue;
        }
        // PLUG-52: what Gain and Mix do, the Ctrl-click reset, and the box.
        add_tip(s.control, wide(slider_help(utf8(s.name), "Ctrl-click")));
        add_tip(s.value, wide(value_box_help));
    }
    // The filter's own facts, not the host's. The status word's tip, the
    // name's, the length's (its taps) and the speakers' are set with what
    // they show (show()); a tip with no text does not appear.
    for (std::size_t i = 0; i + 1 < fact_headings_.size(); ++i)
        add_tip(fact_headings_[i], wide(facts_help));
    for (HWND control :
         {status_, name_, fact_values_[2], fact_values_[3], watch_note_, filter_note_})
        add_tip(control, L"");
}

// A tooltip for `control`, found again by its window handle (TTF_IDISHWND)
// to change its text; the tooltip control keeps its own copy of the text.
void Editor::add_tip(HWND control, const std::wstring& text) {
    if (!tips_ || !control)
        return;
    TOOLINFOW info{};
    info.cbSize = sizeof info;
    info.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
    info.hwnd = hwnd_;
    info.uId = reinterpret_cast<UINT_PTR>(control);
    info.lpszText = const_cast<wchar_t*>(text.c_str());
    SendMessageW(tips_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&info));
}

// PLUG-67 (jrp's first-pass review of 0.18.27 to 0.18.34): the tool was
// added by its window handle, and is found by it only with TTF_IDISHWND;
// without it the tip kept the empty text it was added with.
void Editor::set_tip(HWND control, const std::wstring& text) {
    if (!tips_ || !control)
        return;
    TOOLINFOW info{};
    info.cbSize = sizeof info;
    info.uFlags = TTF_IDISHWND;
    info.hwnd = hwnd_;
    info.uId = reinterpret_cast<UINT_PTR>(control);
    info.lpszText = const_cast<wchar_t*>(text.c_str());
    SendMessageW(tips_, TTM_UPDATETIPTEXTW, 0, reinterpret_cast<LPARAM>(&info));
}

// Before `control` is destroyed, so a later control given the same handle
// does not inherit its tip.
void Editor::drop_tip(HWND control) {
    if (!tips_ || !control)
        return;
    TOOLINFOW info{};
    info.cbSize = sizeof info;
    info.uFlags = TTF_IDISHWND;
    info.hwnd = hwnd_;
    info.uId = reinterpret_cast<UINT_PTR>(control);
    SendMessageW(tips_, TTM_DELTOOLW, 0, reinterpret_cast<LPARAM>(&info));
}

void Editor::delete_fonts() {
    for (HFONT* font : {&body_, &small_, &heading_, &strong_}) {
        if (*font)
            DeleteObject(*font);
        *font = nullptr;
    }
}

// The system's message font at the window's DPI: the body text, a smaller
// size for secondary text, a bold heading and a semibold status word.
void Editor::make_fonts() {
    const UINT dpi = static_cast<UINT>(std::lround(96 * scale_));
    NONCLIENTMETRICSW metrics{};
    metrics.cbSize = sizeof metrics;
    LOGFONTW base{};
    if (SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0, dpi))
        base = metrics.lfMessageFont;
    else {
        base.lfHeight = -px(12);
        wcscpy_s(base.lfFaceName, LF_FACESIZE, L"Segoe UI");
    }
    body_ = CreateFontIndirectW(&base);
    LOGFONTW font = base;
    font.lfHeight = static_cast<LONG>(std::lround(base.lfHeight * 11.0 / 12));
    small_ = CreateFontIndirectW(&font);
    font = base;
    font.lfHeight = static_cast<LONG>(std::lround(base.lfHeight * 17.0 / 12));
    font.lfWeight = FW_BOLD;
    heading_ = CreateFontIndirectW(&font);
    font = base;
    font.lfWeight = FW_SEMIBOLD;
    strong_ = CreateFontIndirectW(&font);
}

void Editor::scale_to(double scale) {
    scale_ = scale > 0 ? scale : 1;
    if (!hwnd_ && host_scale_)
        scale_ = *host_scale_;
    // The old fonts stay until no control uses them.
    const std::array<HFONT, 4> old{body_, small_, heading_, strong_};
    make_fonts();
    // PLUG-67: tips wrap at the same width in points at every DPI; set
    // after scale_ changed, as px() reads it.
    if (tips_)
        SendMessageW(tips_, TTM_SETMAXTIPWIDTH, 0, px(360));
    if (hwnd_) {
        const auto font = [](HWND control, HFONT f) {
            if (control)
                SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(f), FALSE);
        };
        font(title_, small_);
        font(bypass_, body_);
        font(name_, heading_);
        font(status_, strong_);
        for (std::size_t i = 0; i < fact_values_.size(); ++i) {
            font(fact_headings_[i], small_);
            font(fact_values_[i], small_);
        }
        for (HWND control : {watch_note_, filter_note_, note_label_, note_, mix_note_, reference_})
            font(control, small_);
        for (HWND control : {message_, choose_, reference_toggle_, diagnostics_, log_})
            font(control, body_);
        font(audio_heading_, strong_);
        font(output_heading_, strong_);
        for (HWND control : {reset_peaks_, output_summary_})
            font(control, body_);
        for (HWND control : {output_advice_, output_rows_})
            font(control, small_);
        for (auto& s : settings_) {
            for (HWND control : {s.label, s.control, s.value, s.unit_label})
                font(control, body_);
            font(s.low_label, small_);
            font(s.high_label, small_);
            if (s.list && s.control)
                SendMessageW(s.control, CB_SETMINVISIBLE, s.choices.size(), 0);
        }
        // VST3-21: Gain mode's value is the note under the Gain row, in the
        // small type arrange() measures it in, as Mix's note is.
        if (gain_mode_ != SIZE_MAX)
            font(settings_[gain_mode_].value, small_);
        for (const auto& row : audio_) {
            font(row.label, body_);
            font(row.value, body_);
            font(row.note, body_);
        }
    }
    for (HGDIOBJ object : old)
        if (object)
            DeleteObject(object);
    const int height = arrange(hwnd_ != nullptr);
    if (!hwnd_) {
        rect = ViewRect(0, 0, px(width), height);
        return;
    }
    InvalidateRect(hwnd_, nullptr, TRUE);
    follow_size();
}

Editor::Extent Editor::extent(HFONT font, const std::wstring& text) const {
    SIZE size{0, 0};
    const auto old = SelectObject(measure_, font);
    const std::wstring measured = text.empty() ? L"X" : text;
    GetTextExtentPoint32W(measure_, measured.c_str(), static_cast<int>(measured.size()), &size);
    SelectObject(measure_, old);
    return {text.empty() ? 0 : static_cast<int>(size.cx), static_cast<int>(size.cy)};
}

int Editor::wrapped_height(HFONT font, const std::wstring& text, int wide) const {
    if (text.empty())
        return 0;
    RECT r{0, 0, std::max(wide, 1), 0};
    const auto old = SelectObject(measure_, font);
    DrawTextW(measure_, text.c_str(), static_cast<int>(text.size()), &r,
              DT_CALCRECT | DT_WORDBREAK | DT_EDITCONTROL | DT_NOPREFIX);
    SelectObject(measure_, old);
    return r.bottom - r.top;
}

// Lays out the controls for content_ from the top, as the macOS window's
// stack does, and returns the height the content takes. Without `place`
// it only measures (for getSize before the host attaches the view).
int Editor::arrange(bool place_controls, bool defer) {
    HDWP batch = place_controls && defer ? BeginDeferWindowPos(0) : nullptr;
    const bool batching = batch != nullptr;
    const auto put = [&](HWND control, int x, int y, int w, int h, bool shown = true) {
        if (!place_controls || !control)
            return;
        const UINT flags =
            SWP_NOZORDER | SWP_NOACTIVATE | (shown ? SWP_SHOWWINDOW : SWP_HIDEWINDOW);
        if (batch)
            batch = DeferWindowPos(batch, control, nullptr, x, y, std::max(w, 0), std::max(h, 0),
                                   flags);
        else if (!batching)
            SetWindowPos(control, nullptr, x, y, std::max(w, 0), std::max(h, 0), flags);
    };
    const WindowContent& c = content_;
    const int left = px(margin), full = px(inner);
    const int line = extent(body_, L"Xg").cy;
    const int small_line = extent(small_, L"Xg").cy;
    const int heading_line = extent(heading_, L"Xg").cy;
    const int button = std::max(px(button_height), line + px(8));
    const int form = px(form_label), gap = px(form_gap);
    const int content_left = left + form + gap, content_wide = full - form - gap;
    const auto button_wide = [&](const std::wstring& text) {
        return std::max(extent(body_, text).cx + px(24), px(75));
    };
    const auto check_wide = [&](const std::wstring& text) {
        return extent(body_, text).cx + px(24);
    };
    separators_.clear();
    int y = px(14);

    // The title line, Bypass at its end.
    const int bypass_wide = check_wide(wide(words::bypass));
    const int title_row = std::max(px(check_height), small_line);
    put(title_, left, y + (title_row - small_line) / 2, full - bypass_wide - px(8), small_line);
    put(bypass_, left + full - bypass_wide, y, bypass_wide, title_row);
    y += title_row + px(6);

    // The filter's name and the status's dot and word.
    const std::wstring status = wide(c.status_name);
    const int status_wide = extent(strong_, status).cx + px(2);
    const int dot_size = px(dot);
    const int status_left = left + full - status_wide;
    put(name_, left, y, full - status_wide - dot_size - px(16), heading_line);
    put(status_, status_left, y + (heading_line - line) / 2, status_wide, line);
    const int dot_top = y + (heading_line - dot_size) / 2;
    dot_ = c.symbol == StatusSymbol::none ? RECT{}
                                          : RECT{status_left - dot_size - px(5), dot_top,
                                                 status_left - px(5), dot_top + dot_size};
    y += heading_line + px(4);

    // The filter's own facts, as labelled columns.
    if (c.facts_shown) {
        const std::array<std::string, 4> values{c.filter_rate, c.filter_channels, c.filter_length,
                                                c.filter_speakers};
        const auto headings = fact_names();
        int x = left;
        for (std::size_t i = 0; i < values.size(); ++i) {
            const bool shown = i < 3 || !values[i].empty();
            int column =
                std::max(extent(small_, headings[i]).cx, extent(small_, wide(values[i])).cx);
            if (i == 3)
                column = std::max(left + full - x, 0); // The speakers take the rest.
            put(fact_headings_[i], x, y, column, small_line, shown);
            put(fact_values_[i], x, y + small_line + px(1), column, small_line, shown);
            x += column + px(22);
        }
    } else {
        for (std::size_t i = 0; i < fact_values_.size(); ++i) {
            put(fact_headings_[i], 0, 0, 0, 0, false);
            put(fact_values_[i], 0, 0, 0, 0, false);
        }
    }
    // PLUG-52: their place is kept while they are not known, so nothing
    // under them moves.
    y += 2 * small_line + px(1) + px(10);

    // PLUG-76: Choose Filter directly below the filter facts, aligned with the
    // filter's name, with the single-line watch note beside it.
    const int choose_wide = button_wide(wide(words::choose_filter)) + px(16);
    put(choose_, left, y, choose_wide, button);
    const std::wstring watched = watch_note_text();
    const int watch_left = left + choose_wide + px(10);
    const int watch_wide = std::max(left + full - watch_left, 0);
    put(watch_note_, watch_left, y + (button - small_line) / 2, watch_wide, small_line,
        !watched.empty());
    const std::wstring refused = wide(c.filter_note);
    const bool has_refusal = !refused.empty();
    const bool has_message = c.message_shown();
    y += button + px((has_refusal || has_message) ? 8 : 12);

    // A refused file's note immediately below Choose Filter, hidden when empty.
    if (has_refusal) {
        const int note_height = wrapped_height(small_, refused, full);
        put(filter_note_, left, y, full, note_height, true);
        y += note_height + px(has_message ? 8 : 12);
    } else {
        put(filter_note_, 0, 0, 0, 0, false);
    }

    // The message below Choose Filter, in a box tinted with the status colour
    // when it states a problem, plain text for a notice, hidden when empty.
    box_ = RECT{};
    if (has_message) {
        const std::wstring message = message_text(c);
        const bool text = !message.empty();
        const bool note = !c.note.empty();
        const int inset = px(padding);
        const int top = y;
        y += inset;
        const int text_wide = full - 2 * inset;
        const int note_wide = text_wide - form - gap;
        const int note_h = note ? wrapped_height(small_, wide(c.note), note_wide) : 0;
        const int note_extra = note ? note_h + (text ? px(8) : 0) : 0;
        const int needed = text ? wrapped_height(body_, message, text_wide - px(4)) + px(4) : 0;
        const int slot =
            static_cast<int>(std::lround(message_height(needed + note_extra, px(most_text))));
        const int shown = text ? std::max(slot - note_extra, line) : 0;
        if (text) {
            if (place_controls && message_) {
                // A scroll bar only when the message is longer than it shows.
                const LONG_PTR style = GetWindowLongPtrW(message_, GWL_STYLE);
                const LONG_PTR wanted =
                    needed > shown ? (style | WS_VSCROLL) : (style & ~LONG_PTR{WS_VSCROLL});
                if (wanted != style) {
                    SetWindowLongPtrW(message_, GWL_STYLE, wanted);
                    SetWindowPos(message_, nullptr, 0, 0, 0, 0,
                                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
                }
            }
            put(message_, left + inset, y, text_wide, shown, true);
            y += shown + (note ? px(8) : 0);
        } else {
            put(message_, 0, 0, 0, 0, false);
        }
        if (note) {
            put(note_label_, left + inset, y, form, small_line, true);
            put(note_, left + inset + form + gap, y, note_wide, note_h, true);
            y += note_h;
        } else {
            put(note_label_, 0, 0, 0, 0, false);
            put(note_, 0, 0, 0, 0, false);
        }
        y += inset;
        if (c.boxed())
            box_ = RECT{left, top, left + full, y};
        y += px(12);
    } else {
        put(message_, 0, 0, 0, 0, false);
        put(note_label_, 0, 0, 0, 0, false);
        put(note_, 0, 0, 0, 0, false);
    }
    separators_.push_back(y);
    y += px(12);

    // The settings.
    const auto menu_wide = [&](const Setting& s) {
        int menu = px(110);
        for (const auto& item : s.choices)
            menu = std::max(menu, extent(body_, item).cx + px(40));
        return menu;
    };
    for (std::size_t i = 0; i < settings_.size(); ++i) {
        const Setting& s = settings_[i];
        if (i == gain_mode_)
            continue; // In the Gain row, below.
        if (s.list) {
            const int menu = menu_wide(s);
            put(s.label, left, y + (button - line) / 2, form, line);
            // A drop-down list's height includes its open list.
            put(s.control, content_left, y, menu,
                button + line * static_cast<int>(s.choices.size() + 1));
            // DIAG-28: the Latency note ("Adds 21.3 ms; applies when the
            // host next starts the plug-in") wraps rather than being cut.
            const int note_wide = content_wide - menu - px(12);
            const int note_h =
                std::max(line, wrapped_height(body_, window_text(s.value), note_wide));
            put(s.value, content_left + menu + px(12), y + (button - line) / 2, note_wide, note_h);
            y += std::max(button, (button - line) / 2 + note_h) + px(12);
            continue;
        }
        // PLUG-50: Gain mode's list leads the Gain row.
        const Setting* mode = i + 1 == gain_mode_ ? &settings_[gain_mode_] : nullptr;
        const int lead = mode ? menu_wide(*mode) + px(8) : 0;
        const int row = std::max({px(trackbar_height), px(box_height), mode ? button : 0});
        const int track = content_wide - lead - px(value_box) - px(unit_width) - px(16);
        const int track_left = content_left + lead;
        put(s.label, left, y + (row - line) / 2, form, line);
        if (mode) {
            put(mode->label, 0, 0, 0, 0, false);
            put(mode->control, content_left, y + (row - button) / 2, lead - px(8),
                button + line * static_cast<int>(mode->choices.size() + 1));
        }
        put(s.control, track_left, y + (row - px(trackbar_height)) / 2, track, px(trackbar_height));
        put(s.value, track_left + track + px(8), y + (row - px(box_height)) / 2, px(value_box),
            px(box_height));
        put(s.unit_label, track_left + track + px(8) + px(value_box) + px(8), y + (row - line) / 2,
            px(unit_width), line);
        y += row;
        if (mode) {
            // What the box cannot say in Estimated or Clip-safe.
            const int h = wrapped_height(small_, wide(c.gain_note), content_wide);
            put(mode->value, content_left, y + px(4), content_wide, h, h > 0);
            y += h > 0 ? h + px(4) : 0;
        }
        if (s.low_label) {
            const int end = extent(small_, s.high).cx + px(2);
            put(s.low_label, track_left + px(4), y, track / 2, small_line);
            put(s.high_label, track_left + track - end - px(4), y, end, small_line);
            y += small_line;
        }
        if (i == mix_) {
            const int h = wrapped_height(small_, wide(c.mix_note), content_wide);
            put(mix_note_, content_left, y + px(4), content_wide, h, h > 0);
            y += h > 0 ? h + px(4) : 0;
        }
        y += px(12);
    }
    y += px(2);
    separators_.push_back(y);
    y += px(12);

    // The Audio facts.
    put(audio_heading_, left, y, full, line);
    y += line + px(4);
    const int facts = px(fact_label);
    for (std::size_t i = 0; i < audio_.size() && i < c.audio.size(); ++i) {
        const auto& fact = c.audio[i];
        const auto& row = audio_[i];
        const int value_left = left + facts + gap, value_wide = full - facts - gap;
        const int value = std::min(extent(body_, wide(fact.value)).cx + px(2), value_wide);
        const std::wstring note_text = wide(fact.note);
        const int note_left = value_left + value + px(6);
        const int note_wide = std::max(left + full - note_left, 0);
        const int note_h = wrapped_height(body_, note_text, note_wide);
        const int h = std::max(line, note_h);
        put(row.label, left, y, facts, line);
        put(row.value, value_left, y, value, line);
        put(row.note, note_left, y, note_wide, note_h, note_h > 0);
        y += h + px(3);
    }
    y += px(12);

    // PLUG-10: the Output section, Reset Peaks at the end of its heading.
    {
        const int reset_wide = button_wide(wide(words::reset_peaks));
        const int title = std::max(line, button);
        put(output_heading_, left, y + (title - line) / 2, full - reset_wide - px(8), line);
        put(reset_peaks_, left + full - reset_wide, y, reset_wide, button);
        y += title + px(4);
        const auto meters = meter_content();
        const int summary = wrapped_height(body_, meter_summary_text(meters), full);
        put(output_summary_, left, y, full, summary);
        y += summary + px(4);
        const int advice = wrapped_height(small_, wide(meters.advice), full);
        put(output_advice_, left, y, full, advice, advice > 0);
        y += advice > 0 ? advice + px(4) : 0;
        const int rows = wrapped_height(small_, meter_rows_text(meters), full);
        put(output_rows_, left, y, full, rows, rows > 0);
        y += rows;
    }
    y += px(12);

    // The file, software and log lines' row, and the lines when shown.
    {
        const int log_wide = button_wide(L"Show Log in Explorer");
        const int copy_wide = button_wide(wide(words::copy_diagnostics));
        put(log_, left + full - log_wide, y, log_wide, button);
        put(diagnostics_, left + full - log_wide - px(12) - copy_wide, y, copy_wide, button);
        const std::wstring toggle = L"Show technical details";
        put(reference_toggle_, left, y + (button - px(check_height)) / 2, check_wide(toggle),
            px(check_height));
        y += button + px(8);
        const int h =
            reference_shown_
                ? wrapped_height(small_, reference_text(c.reference), full - px(4)) + px(4)
                : 0;
        put(reference_, left, y, full, h, reference_shown_);
        y += h;
    }
    y += px(margin);
    // A failed DeferWindowPos discards every queued move. Repeat the layout
    // with immediate positioning so every child still gets its intended bounds.
    if (batching && (!batch || !EndDeferWindowPos(batch)))
        return arrange(true, false);
    if (place_controls && hwnd_)
        SetWindowPos(hwnd_, nullptr, 0, 0, px(width), y,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    return y;
}

// Asks the host for the window's own size when it differs from the last
// size the host gave.
void Editor::follow_size() {
    if (!hwnd_)
        return;
    RECT own;
    GetWindowRect(hwnd_, &own);
    ViewRect wanted(0, 0, own.right - own.left, own.bottom - own.top);
    if (wanted.getWidth() == rect.getWidth() && wanted.getHeight() == rect.getHeight())
        return;
    if (plugFrame)
        plugFrame->resizeView(this, &wanted);
    else
        rect = wanted;
}

WindowContent Editor::read_content() {
    const auto report = controller ? owner().report() : std::nullopt;
    return window_content(report ? &*report : nullptr, true, !try_entries(examples_).empty());
}

void Editor::refresh() {
    if (!hwnd_)
        return;
    // What to show comes from the shared model, so every system's window
    // shows the same for the same report. PERF-33: the window reads the
    // report every half second, and it seldom changes; an unchanged one
    // formats no text and sets no control but the settings and Bypass, which
    // the host changes without changing the report.
    std::optional<HostReport> report = controller ? owner().report() : std::nullopt;
    read_bypass();
    show_meters(); // PLUG-10: they change while audio plays, the report seldom.
    if (shown_ && report == read_) {
        read_settings();
        return;
    }
    // PLUG-94: Try an Example named only when the menu lists it, and a
    // bundled example neither watched nor reloaded.
    const WindowContent c =
        window_content(report ? &*report : nullptr, true, !try_entries(examples_).empty());
    // Enable first: a disabled watch drops the loader's stamps, and every
    // attach starts disabled (forget_controls), as the macOS view enables
    // before its first refresh.
    watch_.enable(hwnd_ && watching_);
    watch_.follow(c.filter_path, c.filter_files, c.filter_request, c.filter_stamps, examples_);
    EnableWindow(log_, !c.log_path.empty());
    // The settings once a refresh (PLUG-73): show() reads them for new
    // content, once content_ holds it (the Latency row's note uses the rate).
    if (shown_ && *shown_ == c)
        read_settings();
    else
        show(c);
    // A failed refresh must retry follow() before any pending reload.
    read_ = std::move(report);
}

// PLUG-10: the Output section from the meters as they are now, read at
// every refresh since they change while audio plays; the window is laid out
// again only when a text needs another wrapped height.
void Editor::show_meters() {
    if (!hwnd_)
        return;
    const auto c = meter_reader_.read(controller ? owner().meters() : std::nullopt);
    if (meters_ && c == *meters_)
        return;
    meters_ = c;
    // Samples over full scale: in red after a warning sign; the summary
    // says how many in words too.
    set_text(output_summary_, meter_summary_text(c));
    if (c.over)
        colours_[output_summary_] = RGB(196, 43, 28);
    else
        colours_.erase(output_summary_);
    set_tip(output_summary_, wide(c.help));
    set_text(output_advice_, wide(c.advice));
    set_text(output_rows_, meter_rows_text(c));
    set_tip(output_rows_, wide(c.help));
    EnableWindow(reset_peaks_, c.available);
    // Laid out again only when a text now needs another height (more rows,
    // advice shown or gone, or a summary that wraps differently), as
    // arrange() gives each its wrapped height.
    const auto needs = [&](HWND control, HFONT font) {
        RECT r{};
        GetWindowRect(control, &r);
        const auto text = window_text(control);
        const int height = text.empty() ? 0 : wrapped_height(font, text, r.right - r.left);
        const bool shown = (GetWindowLongPtrW(control, GWL_STYLE) & WS_VISIBLE) != 0;
        return shown ? height != r.bottom - r.top : height > 0;
    };
    if (needs(output_summary_, body_) || needs(output_advice_, small_) ||
        needs(output_rows_, small_)) {
        arrange(true);
        follow_size();
    }
    InvalidateRect(output_summary_, nullptr, TRUE);
}

void Editor::show(const WindowContent& c) {
    content_ = c;
    shown_ = c;
    set_text(title_, wide(c.title));
    set_text(status_, wide(c.status_name));
    set_tip(status_, wide(c.status_help)); // PLUG-52: what the status word means.
    set_tip(bypass_, wide(c.bypass_help)); // DIAG-17: what bypass plays now.
    if (c.bypass_help != shown_bypass_help_) {
        describe_for_screen_readers(bypass_, wide(c.bypass_help)); // DIAG-30: and read aloud.
        shown_bypass_help_ = c.bypass_help;
    }
    // PLUG-73: the colour is the dot's and the box's; the word stays in the
    // window's text colour, which reads at any tone, as macOS has it since
    // jrp's look at its window on 26 November 2026.
    status_coloured_ = c.tone != StatusTone::plain;
    status_colour_ = tone_colour(c.tone);
    make_tint();
    set_text(name_, wide(c.filter_name));
    set_tip(name_, wide(c.filter_name)); // PLUG-73: all of a long name, as on macOS.
    const std::wstring watched = watch_note_text();
    set_text(watch_note_, watched);
    set_tip(watch_note_, watched);
    const std::wstring refused = wide(c.filter_note);
    set_text(filter_note_, refused);
    set_tip(filter_note_, refused);
    const std::array<std::string, 4> facts{c.filter_rate, c.filter_channels, c.filter_length,
                                           c.filter_speakers};
    for (std::size_t i = 0; i < facts.size(); ++i) {
        const std::wstring value = wide(facts[i]);
        if (window_text(fact_values_[i]) != value)
            name_for_screen_readers(fact_values_[i],
                                    value.empty() ? std::wstring(fact_spoken[i])
                                                  : fact_spoken[i] + std::wstring(L": ") + value);
        set_text(fact_values_[i], value);
    }
    // PLUG-73: the length's tip gives the taps, and the speakers' all of a
    // long list, as on macOS.
    set_tip(fact_values_[2], wide(c.filter_taps));
    set_tip(fact_values_[3], wide(c.filter_speakers));
    set_text(message_, message_text(c));
    set_text(note_, wide(c.note));
    // The button that carries out the fix is drawn as the default button,
    // without being one: Return still goes to the host.
    SendMessageW(choose_, BM_SETSTYLE,
                 c.action == WindowAction::choose_filter ? BS_DEFSPLITBUTTON : BS_SPLITBUTTON,
                 TRUE);
    SendMessageW(diagnostics_, BM_SETSTYLE,
                 c.action == WindowAction::copy_diagnostics ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON,
                 TRUE);
    // PLUG-23: Mix has no effect without a dry signal: its controls dim and
    // the note under it says why.
    if (mix_ != SIZE_MAX) {
        Setting& mix = settings_[mix_];
        const bool applies = c.mix_note.empty();
        set_text(mix_note_, wide(c.mix_note));
        for (HWND control : {mix.control, mix.value})
            EnableWindow(control, applies);
        if (applies)
            colours_.erase(mix.label);
        else
            colours_[mix.label] = grey_;
    }
    set_text(reference_, reference_text(c.reference));
    rebuild_audio(c.audio);
    read_settings(); // The Latency row's note uses the rate.
    arrange(true);
    InvalidateRect(hwnd_, nullptr, TRUE);
    follow_size();
}

// The box's tint: the status colour over the window's, faintly.
COLORREF Editor::tone_colour(StatusTone tone) const {
    switch (tone) {
    case StatusTone::positive:
        return RGB(16, 124, 16);
    case StatusTone::failure:
        return RGB(196, 43, 28);
    case StatusTone::warning:
        return RGB(157, 93, 0);
    case StatusTone::plain:
        return grey_;
    }
    return grey_;
}

void Editor::make_tint() {
    if (tint_)
        DeleteObject(tint_);
    tint_colour_ = blend(tone_colour(content_.message_tone()), GetSysColor(COLOR_WINDOW), 0.08);
    tint_ = CreateSolidBrush(tint_colour_);
}

// The Audio rows, made again when the facts change.
void Editor::rebuild_audio(const std::vector<convolver::HostFact>& facts) {
    while (audio_.size() > facts.size()) {
        for (HWND control : {audio_.back().label, audio_.back().value, audio_.back().note}) {
            colours_.erase(control);
            drop_tip(control);
            DestroyWindow(control);
        }
        audio_.pop_back();
    }
    Styles styles;
    while (audio_.size() < facts.size()) {
        const int id = win::audio_rows + 3 * static_cast<int>(audio_.size());
        AudioRow row;
        // SS_NOTIFY: each part of the row shows the fact's help (PLUG-73).
        const DWORD style = WS_VISIBLE | SS_LEFT | SS_NOPREFIX | SS_NOTIFY;
        row.label = make(L"STATIC", L"", style | SS_ENDELLIPSIS, id);
        row.value = make(L"STATIC", L"", style, id + 1);
        row.note = make(L"STATIC", L"", style, id + 2);
        for (HWND control : {row.label, row.value, row.note}) {
            SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(body_), FALSE);
            add_tip(control, L"");
        }
        colours_[row.label] = grey_;
        audio_.push_back(row);
    }
    for (std::size_t i = 0; i < facts.size(); ++i) {
        const auto& fact = facts[i];
        // PLUG-73: what the fact means, as macOS shows over its label and value.
        const std::wstring help = wide(fact.help);
        for (HWND control : {audio_[i].label, audio_[i].value, audio_[i].note})
            set_tip(control, help);
        set_text(audio_[i].label, wide(fact.label));
        set_text(audio_[i].value, wide(fact.value));
        // A problem's note in red after a warning sign, so the words say it
        // too; another note in the secondary colour.
        set_text(audio_[i].note,
                 fact.note.empty() ? L"" : (fact.problem ? L"\u26A0 " : L"") + wide(fact.note));
        colours_[audio_[i].note] = fact.problem ? RGB(196, 43, 28) : grey_;
    }
}

double Editor::plain(const Setting& s) {
    Parameter* p = parameter(s.tag);
    return p ? p->toPlain(controller->getParamNormalized(s.tag)) : NAN;
}

int Editor::position(const Setting& s, double value) const {
    // PLUG-52: Gain along its taper, in thousandths of the travel.
    if (s.taper)
        return static_cast<int>(std::lround(gain_position(value) * 1000));
    // Tenths of a percent.
    return static_cast<int>(
        std::lround((std::clamp(value, s.minimum, s.maximum) - s.minimum) * 10));
}

// The value at a trackbar's position: position()'s inverse.
double Editor::value_at(const Setting& s, LRESULT at) const {
    const double value = s.taper ? gain_at_position(static_cast<double>(at) / 1000)
                                 : s.minimum + static_cast<double>(at) / 10;
    return std::clamp(value, s.minimum, s.maximum);
}

// Beside Choose Filter while Auto-Reload While Window Is Open is on, the file it
// watches ("Reloads when room.cfg changes.", PLUG-76).
std::wstring Editor::watch_note_text() const {
    return wide(watch_note(watch_.path(), watching_));
}

// Shows the settings as the host has them now (automation, its own
// controls), except the one the user is dragging or typing.
void Editor::read_settings() {
    // PLUG-50: in any Gain mode but Manual (0), Gain's trackbar and box dim and
    // the box shows the gain the mode plays; the Gain setting is kept for Manual.
    // Only once the report says what the mode plays: until the plug-in has
    // applied a new mode, Gain stays as it was (gain_moded(), PLUG-73).
    const bool moded = gain_moded(gain_mode_ != SIZE_MAX ? plain(settings_[gain_mode_]) : NAN,
                                  content_.gain_played, content_.gain_note);
    for (std::size_t i = 0; i < settings_.size(); ++i) {
        Setting& s = settings_[i];
        const double value = plain(s);
        if (std::isnan(value) || !s.control)
            continue;
        if (i + 1 == gain_mode_) {
            EnableWindow(s.control, !moded);
            EnableWindow(s.value, !moded);
            if (moded) {
                edits_.hold(i);
                const std::string& played = content_.gain_played;
                // The number, not the box's text, which strtod would read in
                // the host's locale (PLUG-55).
                if (content_.gain_played_db)
                    SendMessageW(s.control, TBM_SETPOS, TRUE,
                                 position(s, *content_.gain_played_db));
                setting_text_ = true;
                set_text(s.value, wide(played));
                setting_text_ = false;
                // Or, with no figure, what the mode cannot say (PLUG-50), as
                // the macOS window has it.
                value_for_screen_readers(s, played.empty() ? content_.gain_note
                                                           : spoken_setting(played, utf8(s.unit)));
                continue;
            }
        }
        if (s.list) {
            const auto index = static_cast<LRESULT>(std::lround(value));
            if (SendMessageW(s.control, CB_GETCURSEL, 0, 0) != index)
                SendMessageW(s.control, CB_SETCURSEL, static_cast<WPARAM>(index), 0);
            if (i == gain_mode_) { // PLUG-50: under the Gain row.
                set_text(s.value, wide(content_.gain_note));
                continue;
            }
            set_text(s.value,
                     wide(latency_choice_note(index, content_.sample_rate, content_.latency_waits,
                                              content_.latency_next_start)));
            continue;
        }
        if (!edits_.open(i))
            SendMessageW(s.control, TBM_SETPOS, TRUE, position(s, value));
        const auto number = setting_text(value, s.minimum, s.maximum);
        if (!(edits_.typed(i) && GetFocus() == s.value)) {
            edits_.drop_typing(i);
            setting_text_ = true;
            set_text(s.value, wide(number));
            setting_text_ = false;
        }
        value_for_screen_readers(s, spoken_setting(number, utf8(s.unit)));
    }
}

void Editor::read_bypass() {
    Parameter* p = parameter(bypass_id);
    if (!p || !bypass_) {
        if (bypass_)
            ShowWindow(bypass_, SW_HIDE);
        return;
    }
    const bool on = controller->getParamNormalized(bypass_id) >= 0.5;
    SendMessageW(bypass_, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
}

// PLUG-52: Ctrl-click on a slider puts its default back, as Option-click
// does on the Mac; one edit of its own.
void Editor::reset_setting(std::size_t i) {
    edits_.reset(i, settings_[i].initial);
    read_settings();
}

// Return or leaving a box (SettingEdits::commit()).
void Editor::apply_typed(std::size_t i) {
    const Setting& s = settings_[i];
    if (!edits_.typed(i))
        return;
    const auto typed = edits_.commit(i, utf8(window_text(s.value)), s.minimum, s.maximum);
    if (typed.outcome == SettingEdits::Typed::Outcome::refused)
        MessageBeep(MB_OK);
    read_settings();
}

// A trackbar moved: a drag is one edit, from the thumb's first move to its
// release; a key or a click on the track is an edit of its own.
void Editor::scrolled(HWND control, int code) {
    for (std::size_t i = 0; i < settings_.size(); ++i) {
        Setting& s = settings_[i];
        if (s.list || control != s.control)
            continue;
        if (code == TB_ENDTRACK) {
            edits_.close();
            read_settings();
            return;
        }
        if (code == TB_THUMBTRACK)
            edits_.begin(i);
        // A click on the thumb that did not move it leaves the value: the
        // tapered Gain's steps are coarser than its decibels, so writing the
        // step back would change a typed -40 dB (independent review).
        const auto at = SendMessageW(control, TBM_GETPOS, 0, 0);
        if (const double now = plain(s); std::isfinite(now) && at == position(s, now))
            return;
        edits_.drop_typing(i);
        edits_.set(i, value_at(s, at));
        const auto number = setting_text(plain(s), s.minimum, s.maximum);
        setting_text_ = true;
        set_text(s.value, wide(number));
        setting_text_ = false;
        value_for_screen_readers(s, spoken_setting(number, utf8(s.unit)));
        return;
    }
}

void Editor::command(int id, int code, HWND control) {
    // A setting's box or list.
    for (std::size_t i = 0; i < settings_.size(); ++i) {
        Setting& s = settings_[i];
        // Latency changes when a choice is made: a click or Return in the
        // open list, or an arrow key or the wheel on the closed one, not
        // each item the arrow keys pass in the open list (each change
        // rebuilds the engine); Escape in the open list puts it back.
        if (s.list && control == s.control && code == CBN_SELENDCANCEL) {
            read_settings();
            return;
        }
        if (s.list && control == s.control &&
            (code == CBN_SELENDOK ||
             (code == CBN_SELCHANGE && !SendMessageW(control, CB_GETDROPPEDSTATE, 0, 0)))) {
            const auto index = SendMessageW(control, CB_GETCURSEL, 0, 0);
            if (index >= 0 && plain(s) == static_cast<double>(index))
                return; // The choice it already had.
            if (index >= 0)
                edits_.set(i, static_cast<double>(index));
            refresh(); // The report says when a new Latency takes effect; reads the settings.
            return;
        }
        if (!s.list && control == s.value) {
            if (code == EN_CHANGE && !setting_text_)
                edits_.typing(i);
            else if (code == EN_KILLFOCUS)
                apply_typed(i);
            return;
        }
    }
    if (code != BN_CLICKED)
        return;
    if (!control && id >= win::menu_choose) {
        menu_command(id); // May release this view: nothing after it.
        return;
    }
    switch (id) {
    case win::bypass:
        if (parameter(bypass_id)) {
            // One click is one edit, so the host records it as one change.
            const bool on = SendMessageW(bypass_, BM_GETCHECK, 0, 0) == BST_CHECKED;
            controller->beginEdit(bypass_id);
            owner().setParamNormalized(bypass_id, on ? 1.0 : 0.0);
            controller->performEdit(bypass_id, on ? 1.0 : 0.0);
            controller->endEdit(bypass_id);
        }
        refresh();
        break;
    case win::choose:
        choose_filter(); // May release this view: nothing after it.
        break;
    case win::reference_toggle:
        reference_shown_ = SendMessageW(reference_toggle_, BM_GETCHECK, 0, 0) == BST_CHECKED;
        arrange(true);
        InvalidateRect(hwnd_, nullptr, TRUE);
        follow_size();
        break;
    case win::diagnostics:
        copy_diagnostics();
        break;
    case win::reset_peaks:
        if (controller)
            owner().reset_meters();
        show_meters();
        break;
    case win::log:
        show_log();
        break;
    default:
        // A label that takes the mouse only for its tooltip (SS_NOTIFY,
        // PLUG-73: the name, the facts' values, the Audio rows) still ends
        // typing in a box, as a click beside the controls does and did
        // before it took the mouse. A click on the status word or a fact's
        // heading does nothing, as before. ROBUST-12: so does a command sent
        // with no control.
        if (control && control != status_ &&
            std::find(fact_headings_.begin(), fact_headings_.end(), control) ==
                fact_headings_.end())
            SetFocus(hwnd_);
        break;
    }
}

bool Editor::load(const std::string& path) {
    const bool accepted = controller && !path.empty() && owner().load_file(path);
    // PLUG-45: not the examples, which Try an Example always lists.
    if (accepted && !is_try_example(path, examples_))
        remember_recent_file(path);
    shown_.reset();
    refresh(); // The report says what plays now, and why a refused file was refused.
    return accepted;
}

// The system's file dialog, owned by the host's window. Show runs a modal
// loop in which the host may remove and release this view: the view holds a
// reference meanwhile, removing it closes the dialog, and a file chosen for
// a window that has gone is not loaded.
void Editor::choose_filter() {
    if (!hwnd_)
        return;
    stop_choosing();
    const auto request = choose_requests_.start();
    Com com;
    IFileOpenDialog* dialog = nullptr;
    auto result = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_IFileOpenDialog, reinterpret_cast<void**>(&dialog));
    if (FAILED(result)) {
        log("Cannot open Choose Filter. Windows error " + hresult_text(result));
        MessageBeep(MB_OK);
        return;
    }
    FILEOPENDIALOGOPTIONS options = 0;
    dialog->GetOptions(&options);
    dialog->SetOptions(options | FOS_FORCEFILESYSTEM | FOS_FILEMUSTEXIST | FOS_PATHMUSTEXIST);
    // DIAG-30: the title bar cut the whole prompt short, so it holds a short
    // title, and the file name box says which files will do.
    dialog->SetTitle(wide(words::choose_filter).c_str());
    dialog->SetFileNameLabel(L"IR file, .cfg, list or .vstpreset:");
    dialog->SetOkButtonLabel(wide(choose_button).c_str());
    dialog_ = dialog;
    addRef();
    std::wstring path;
    ++modal_;
    result = dialog->Show(GetAncestor(hwnd_, GA_ROOT));
    --modal_;
    if (SUCCEEDED(result)) {
        IShellItem* item = nullptr;
        result = dialog->GetResult(&item);
        if (SUCCEEDED(result) && item) {
            PWSTR chosen = nullptr;
            result = item->GetDisplayName(SIGDN_FILESYSPATH, &chosen);
            if (SUCCEEDED(result) && chosen) {
                path = chosen;
                CoTaskMemFree(chosen);
            }
            item->Release();
        }
    }
    if (dialog_ == dialog)
        dialog_ = nullptr;
    dialog->Release();
    // Forgotten: the window closed, or a newer request replaced it.
    if (choose_requests_.finish(request) && hwnd_ &&
        result != HRESULT_FROM_WIN32(ERROR_CANCELLED)) {
        if (path.empty()) {
            log("Choose Filter returned no file. Windows result " + hresult_text(result));
            MessageBeep(MB_OK);
        } else if (!load(utf8(path)))
            MessageBeep(MB_OK);
    }
    release();
}

void Editor::stop_choosing() {
    choose_requests_.stop();
    if (IFileDialog* dialog = dialog_) {
        dialog_ = nullptr;
        dialog->Close(HRESULT_FROM_WIN32(ERROR_CANCELLED));
    }
}

// PLUG-50: the Choose Filter menu, under its button: Choose File…, Try an
// Example (PLUG-45), Reload (named for the file, as "Reload room.cfg"),
// Auto-Reload While Window Is Open, then the recent files ("room.cfg —
// Filters") and Clear Recent Filters.
void Editor::filter_menu() {
    HMENU menu = CreatePopupMenu();
    if (!menu)
        return;
    const std::string path = watch_.path();
    const UINT reloadable = path.empty() ? MF_GRAYED : 0;
    const std::wstring reload = wide(reload_title(path));
    AppendMenuW(menu, MF_STRING, win::menu_choose, wide(words::choose_file).c_str());
    // PLUG-45: Try an Example, a submenu of the examples in this bundle;
    // none without them.
    const auto examples = try_entries(examples_);
    if (HMENU tries = examples.empty() ? nullptr : CreatePopupMenu()) {
        for (std::size_t i = 0; i < examples.size(); ++i)
            AppendMenuW(tries, MF_STRING, win::menu_example_first + i,
                        wide(examples[i].title).c_str());
        if (!AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(tries),
                         wide(words::try_an_example).c_str()))
            DestroyMenu(tries);
    }
    AppendMenuW(menu, MF_STRING | reloadable, win::menu_reload, reload.c_str());
    AppendMenuW(menu, MF_STRING | reloadable | (watching_ ? MF_CHECKED : 0), win::menu_watch,
                wide(words::auto_reload).c_str());
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    const auto entries = recent_entries(recent_files());
    if (entries.empty()) {
        AppendMenuW(menu, MF_STRING | MF_GRAYED, 0, wide(words::no_recent_filters).c_str());
    } else {
        AppendMenuW(menu, MF_STRING | MF_GRAYED, 0,
                    wide(words::recent_filters).c_str()); // A heading.
        for (std::size_t i = 0; i < entries.size(); ++i)
            AppendMenuW(menu, MF_STRING, win::menu_recent_first + i,
                        wide(entries[i].title).c_str());
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, win::menu_clear_recent,
                    wide(words::clear_recent_filters).c_str());
    }
    RECT button;
    GetWindowRect(choose_, &button);
    addRef(); // The menu runs a modal loop, as the file dialog does.
    ++modal_;
    const int chosen = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_LEFTALIGN,
                                      button.left, button.bottom, 0, hwnd_, nullptr);
    --modal_;
    DestroyMenu(menu);
    if (hwnd_ && chosen >= win::menu_recent_first &&
        static_cast<std::size_t>(chosen - win::menu_recent_first) < entries.size()) {
        // The file shown, even if another window changed the list meanwhile.
        if (!load(entries[static_cast<std::size_t>(chosen - win::menu_recent_first)].path))
            MessageBeep(MB_OK);
    } else if (hwnd_ && chosen >= win::menu_example_first &&
               static_cast<std::size_t>(chosen - win::menu_example_first) < examples.size()) {
        // PLUG-45: the example shown.
        if (!load(examples[static_cast<std::size_t>(chosen - win::menu_example_first)].path))
            MessageBeep(MB_OK);
    } else if (hwnd_ && chosen) {
        menu_command(chosen);
    }
    release();
}

// A Choose Filter menu command, sent as WM_COMMAND or chosen in the menu (a
// recent file chosen there loads the entry the menu showed, above).
void Editor::menu_command(int id) {
    switch (id) {
    case win::menu_choose:
        choose_filter(); // May release this view: nothing after it.
        return;
    case win::menu_reload:
        reload();
        return;
    case win::menu_watch:
        watching_ = !watching_;
        watch_.enable(watching_);
        if (shown_) {
            const WindowContent c = *shown_;
            show(c); // The note beside Choose Filter says so (PLUG-76).
        }
        return;
    case win::menu_clear_recent:
        if (!forget_recent_files())
            MessageBeep(MB_OK);
        return;
    default:
        break;
    }
    if (id >= win::menu_example_first) { // PLUG-45: Try an Example.
        const auto examples = try_entries(examples_);
        const auto i = static_cast<std::size_t>(id - win::menu_example_first);
        if (i < examples.size() && !load(examples[i].path))
            MessageBeep(MB_OK);
        return;
    }
    const auto entries = recent_entries(recent_files());
    if (id >= win::menu_recent_first &&
        static_cast<std::size_t>(id - win::menu_recent_first) < entries.size()) {
        if (!load(entries[static_cast<std::size_t>(id - win::menu_recent_first)].path))
            MessageBeep(MB_OK);
    }
}

void Editor::reload() {
    const std::string path = watch_.path();
    if (path.empty() || !load(path))
        MessageBeep(MB_OK);
}

// Once a second while the window is open, even behind another window (the
// program that changes the files is then in front), and Reload When the
// File Changes is ticked.
void Editor::check_files() {
    if (!hwnd_ || !IsWindowVisible(hwnd_) || !watching_)
        return;
    // The host may have replaced the filter (a preset, an undo) while the
    // window was not reading the report: reload_due() reads it again and
    // gives only the file that still plays.
    if (const auto path = watch_.reload_due([this] { refresh(); }))
        load(*path);
}

void Editor::copy_diagnostics() {
    const std::string text = controller ? owner().diagnostics() : std::string();
    const std::wstring copied = crlf(wide(text));
    bool success = false;
    if (!copied.empty() && OpenClipboard(hwnd_)) {
        const std::size_t bytes = (copied.size() + 1) * sizeof(wchar_t);
        if (HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes)) {
            if (void* to = GlobalLock(memory)) {
                std::memcpy(to, copied.c_str(), bytes);
                GlobalUnlock(memory);
                success = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, memory);
            }
            if (!success)
                GlobalFree(memory);
        }
        CloseClipboard();
    }
    if (!success)
        MessageBeep(MB_OK);
    // The button says so for two seconds.
    set_text(diagnostics_, wide(success ? words::copied : words::copy_failed));
    SetTimer(hwnd_, win::copied_timer, static_cast<UINT>(copied_ms), nullptr);
}

// Selects the log in File Explorer, or opens its folder when the file is not
// there yet.
void Editor::show_log() {
    const std::string log = content_.log_path;
    if (log.empty()) {
        MessageBeep(MB_OK);
        return;
    }
    const auto file = detail::utf8_path(log);
    std::error_code error;
    Com com;
    if (std::filesystem::exists(file, error)) {
        if (PIDLIST_ABSOLUTE item = ILCreateFromPathW(file.c_str())) {
            const HRESULT shown = SHOpenFolderAndSelectItems(item, 0, nullptr, 0);
            ILFree(item);
            if (SUCCEEDED(shown))
                return;
        }
    }
    const auto folder = file.parent_path();
    if (reinterpret_cast<INT_PTR>(
            ShellExecuteW(hwnd_, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL)) <= 32)
        MessageBeep(MB_OK);
}

// The first file dropped on the window, as if chosen.
void Editor::dropped(HDROP drop) {
    std::wstring path;
    if (DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0) > 0) {
        const UINT n = DragQueryFileW(drop, 0, nullptr, 0);
        path.resize(n + 1);
        path.resize(DragQueryFileW(drop, 0, path.data(), n + 1));
    }
    DragFinish(drop);
    if (!path.empty() && !load(utf8(path)))
        MessageBeep(MB_OK); // Taken, even if refused: the window says why.
}
} // namespace

IPlugView* create_editor(Controller& controller) {
    return new Editor(controller);
}
bool has_editor() noexcept {
    return true;
}
} // namespace convolver::vst3
