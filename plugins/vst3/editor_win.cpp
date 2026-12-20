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
#include "editor_win_resources.hpp"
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
#include <uiautomation.h> // LiveSetting_Property_GUID: PLUG-102's announcements.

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
#include <span>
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
using namespace convolver::vst3::resources;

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
constexpr double dot = 10;  // The status's dot.
constexpr double icon = 20; // The problems area's symbol.
// The scrolling parts (the problem's text, Speakers' rows, Technical
// details) give up height to a host that keeps the window short, down to
// this.
constexpr double least_text = 48;

// PLUG-102: the colours that say what a status or a problem is, each
// at least 4.5:1 against the window's white, as the words beside them say
// it too: red for a failure (Load failed, a refused file), orange for a
// warning (Mismatch, Silent, Audio fault), blue for a notice, green for
// Active (jrp, 19 December 2026).
constexpr COLORREF failure_colour = RGB(196, 43, 28);
constexpr COLORREF warning_colour = RGB(157, 93, 0);
constexpr COLORREF notice_colour = RGB(0, 95, 184);
constexpr COLORREF positive_colour = RGB(16, 124, 16);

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

// PLUG-102: Speakers' rows as their box shows them: each output's name, the
// speaker it is labelled for (where any output has one) and its level on
// one line, which the box never wraps (a meter refresh then never changes
// its height), and what feeds it (PLUG-51's route) on the next, under the
// speaker. Tab stops make the columns (Editor::set_rows_tabs()). Past
// meter_rows the last row counts the rest, a line of its own.
std::wstring speaker_rows_text(const std::vector<SpeakerRow>& rows) {
    const bool named = speakers_named(rows);
    std::wstring text;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const auto& r = rows[i];
        if (!text.empty())
            text += L"\r\n";
        if (i >= meter_rows) {
            text += wide(r.name + ": " + r.level);
            continue;
        }
        text += wide(r.name + (named ? "\t" + r.speaker : std::string()) + "\t" + r.level);
        if (!r.feed.empty())
            text += L"\r\n\t" + wide(r.feed);
    }
    return text;
}
std::size_t text_lines(const std::wstring& text) {
    return text.empty() ? 0 : 1 + static_cast<std::size_t>(std::ranges::count(text, L'\n'));
}
// Whether two Speakers have the same rows apart from their levels, so the
// window keeps its layout.
bool same_outputs(const SpeakersContent& a, const SpeakersContent& b) {
    return std::ranges::equal(a.rows, b.rows, [](const SpeakerRow& x, const SpeakerRow& y) {
        return x.name == y.name && x.speaker == y.speaker && x.feed == y.feed;
    });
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

// PLUG-102: the problems area's text under its headline (DIAG-2, DIAG-44),
// as on macOS: what plays and why, then Fix and Cause, each labelled on a
// line of its own, then the note.
std::wstring message_text(const TopMessage& m) {
    std::wstring text;
    const auto add = [&](const std::wstring& label, const std::string& words) {
        if (words.empty())
            return;
        text += (text.empty() ? L"" : L"\r\n") + label + crlf(wide(words));
    };
    add(L"", m.plays);
    add(L"", m.reason);
    add(L"Fix: ", m.fix); // Before the cause, so it shows before the text scrolls.
    add(L"Cause: ", m.cause);
    add(L"", m.note);
    return text;
}
// The headline's kind, as screen readers say it before the headline (the
// symbol's shape and colour say it on screen).
const wchar_t* kind_word(TopKind kind) {
    switch (kind) {
    case TopKind::failure:
        return L"Problem";
    case TopKind::warning:
        return L"Warning";
    case TopKind::notice:
        break;
    }
    return L"Notice";
}
COLORREF kind_colour(TopKind kind) {
    switch (kind) {
    case TopKind::failure:
        return failure_colour;
    case TopKind::warning:
        return warning_colour;
    case TopKind::notice:
        break;
    }
    return notice_colour;
}
// The fix's button: what it does, in the same words as the menu item.
std::wstring fix_title(WindowAction action) {
    switch (action) {
    case WindowAction::choose_filter:
        return wide(words::choose_file);
    case WindowAction::copy_diagnostics:
        return wide(words::copy_diagnostics);
    case WindowAction::none:
        break;
    }
    return {};
}
// PLUG-102: the workspace the bar shows, kept for the next window this
// program opens, as on macOS (decision 21).
Workspace& chosen_workspace() {
    static Workspace chosen = workspaces.front();
    return chosen;
}
// The file, software and log lines, "Label: value" each.
std::wstring reference_text(const std::vector<convolver::HostReference>& lines) {
    std::wstring text;
    for (const auto& [label, value] : lines)
        text += wide(label.empty() ? value : label + ": " + value) + L"\r\n";
    return text;
}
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
    tresult PLUGIN_API onSize(ViewRect* size) override;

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
    void make_icon();
    void set_rows_tabs(const std::vector<SpeakerRow>& rows);
    void announce(HWND control);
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
    void show_message(const std::optional<TopMessage>& m, bool announce);
    void show_speakers();
    void select_workspace(Workspace workspace);
    void rebuild_audio(const std::vector<convolver::HostFact>& facts);
    void show_meters(); // PLUG-10: Speakers' levels, read at every refresh.
    void show_time(const std::vector<HostReference>&); // EDGE-23.
    bool selecting(HWND box) const;
    void read_settings();
    void read_bypass();
    double plain(const Setting& s);
    std::wstring gain_note_shown();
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
    void copy_diagnostics(HWND pressed);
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

    // The top line.
    HWND choose_ = nullptr; // PLUG-50: Choose Filter, a split button with the file actions.
    HWND name_ = nullptr, status_ = nullptr, bypass_ = nullptr;
    std::string shown_bypass_help_; // DIAG-30: what screen readers last got for Bypass.
    // PLUG-102: the problems area, what it shows (set only when that
    // changes, so a selection in its text and the fix's "Copied" stay), the
    // fix its button carries out and the symbol drawn beside the headline.
    HWND headline_ = nullptr, message_ = nullptr, problem_fix_ = nullptr;
    std::optional<TopMessage> message_shown_;
    WindowAction fix_action_ = WindowAction::none;
    HICON problem_icon_ = nullptr;
    TopKind icon_kind_ = TopKind::notice;
    int icon_size_ = 0;
    HWND copied_ = nullptr; // The button that says "Copied" for copied_ms.
    HWND description_ = nullptr, watch_note_ = nullptr;
    // The bar: "Show:" and a button for each workspace, in workspaces' order.
    HWND show_label_ = nullptr;
    std::array<HWND, workspaces.size()> workspace_buttons_{};
    Workspace workspace_ = chosen_workspace();
    // Speakers (PLUG-10, PLUG-102), and what it shows.
    HWND output_summary_ = nullptr, clear_peaks_ = nullptr, output_rows_ = nullptr;
    HWND output_advice_ = nullptr;
    std::optional<SpeakersContent> speakers_shown_;
    // Details.
    HWND title_ = nullptr, audio_heading_ = nullptr;
    HWND reference_toggle_ = nullptr, diagnostics_ = nullptr, log_ = nullptr, reference_ = nullptr;
    HWND mix_note_ = nullptr;
    OutputMeterReader meter_reader_;
    // The meters as last read; before the first read (and before the view
    // is attached), what they say before the host starts.
    std::optional<OutputMeterContent> meters_;
    OutputMeterContent meter_content() const {
        return meters_ ? *meters_ : OutputMeterReader().read(std::nullopt);
    }
    // What Speakers shows, or would show before its controls are made.
    SpeakersContent speakers_view() const {
        return speakers_shown_ ? *speakers_shown_ : speakers_content(content_, meter_content());
    }
    // show() lays the window out once for all it changes.
    bool arrange_held_ = false;
    // PLUG-102: a host that keeps the window shorter than its content
    // (refused resizeView, or onSize smaller): the height it gives, in
    // pixels, until the content fits it again; 0 for none.
    int available_ = 0;
    // EDGE-23: the Processing time lines Technical details show, and the
    // details with them.
    std::vector<HostReference> shown_time_;
    std::wstring details_text() const {
        return reference_text(technical_details(content_.reference, shown_time_));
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
    // Where the window paints: the status's dot, the problems area's box
    // and its symbol, and the separator above the settings.
    RECT dot_{}, box_{}, icon_rect_{};
    StatusPen status_pen_;
    std::vector<int> separators_;
    HWND tips_ = nullptr; // The tooltips, made with the controls.
    // The status's colour, for its dot; the word itself is in the window's
    // text colour (PLUG-73, as on macOS).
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

Editor::Editor(Controller& owner) : EditorView(&owner) {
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
    if (problem_icon_)
        DestroyIcon(problem_icon_);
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
                owner().edit_from_window(settings_[i].tag, p->toNormalized(value));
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
        const std::array<MSAAPROPID, 4> props{PROPID_ACC_NAME, PROPID_ACC_VALUE,
                                              PROPID_ACC_DESCRIPTION, LiveSetting_Property_GUID};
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
    icon_rect_ = {};
    reference_shown_ = false;
    shown_.reset();
    message_shown_.reset();
    fix_action_ = WindowAction::none;
    speakers_shown_.reset();
    copied_ = nullptr;
    available_ = 0;
    meters_.reset();
    shown_time_.clear();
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
    choose_ = name_ = status_ = bypass_ = nullptr;
    headline_ = message_ = problem_fix_ = nullptr;
    description_ = watch_note_ = show_label_ = nullptr;
    workspace_buttons_ = {};
    output_summary_ = clear_peaks_ = output_rows_ = output_advice_ = nullptr;
    title_ = audio_heading_ = nullptr;
    reference_toggle_ = diagnostics_ = log_ = reference_ = nullptr;
    mix_note_ = nullptr;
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
    case WM_KEYDOWN:
        // Clicking the background or a label ends a text edit and leaves
        // focus on the parent. Tab must still enter the control sequence.
        if (w == VK_TAB && control_key(nullptr, message, w))
            return 0;
        break;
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
            copied_ = nullptr;
            set_text(diagnostics_, wide(words::copy_diagnostics));
            set_text(problem_fix_, fix_title(fix_action_));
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
        // unless high contrast is on; the box's tint behind the problems
        // area's controls.
        const auto dc = reinterpret_cast<HDC>(w);
        const auto control = reinterpret_cast<HWND>(l);
        const auto found = colours_.find(control);
        SetTextColor(dc, found != colours_.end() && !contrast_ ? found->second
                                                               : GetSysColor(COLOR_WINDOWTEXT));
        const bool boxed = !contrast_ && message_shown_ && tint_ &&
                           (control == headline_ || control == message_ || control == problem_fix_);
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
        // The separator above the settings.
        const auto old_pen = SelectObject(dc, GetStockObject(DC_PEN));
        const auto old_pen_colour = SetDCPenColor(dc, GetSysColor(COLOR_3DSHADOW));
        for (const int y : separators_) {
            MoveToEx(dc, px(margin), y, nullptr);
            LineTo(dc, px(margin + inner), y);
        }
        // The problems area's box, tinted with its kind's colour (the
        // Status's), and its symbol.
        if (message_shown_ && tint_ && !IsRectEmpty(&box_)) {
            const COLORREF edge = contrast_ ? GetSysColor(COLOR_WINDOWTEXT)
                                            : blend(kind_colour(message_shown_->kind),
                                                    GetSysColor(COLOR_WINDOW), 0.4);
            SetDCPenColor(dc, edge);
            // ROBUST-21: in high contrast the box is the window's colour, as
            // the text inside it is (WM_CTLCOLORSTATIC), not the tint.
            const auto old_brush =
                SelectObject(dc, contrast_ ? GetSysColorBrush(COLOR_WINDOW) : tint_);
            RoundRect(dc, box_.left, box_.top, box_.right, box_.bottom, px(8), px(8));
            SelectObject(dc, old_brush);
            if (problem_icon_ && !IsRectEmpty(&icon_rect_))
                DrawIconEx(dc, icon_rect_.left, icon_rect_.top, problem_icon_,
                           icon_rect_.right - icon_rect_.left, icon_rect_.bottom - icon_rect_.top,
                           0, nullptr, DI_NORMAL);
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
        std::ranges::find(named_, control) == named_.end())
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
    // PLUG-102: made in reading order, which is the Tab order: the top line,
    // the problems area, the description, the bar, Speakers, Details, then
    // the settings.
    // The top line: Choose Filter (PLUG-50, holding every file action), the
    // filter's file name (a long one loses its middle, so the extension
    // stays, and its tooltip has all of it), the status as a dot and a
    // word, and Bypass at the end. SS_NOTIFY: a static control has a
    // tooltip only if it takes the mouse.
    choose_ = make(L"BUTTON", wide(words::choose_filter), shown | WS_TABSTOP | BS_SPLITBUTTON,
                   win::choose);
    name_for_screen_readers(choose_, wide(words::choose_filter));
    name_ = make(L"STATIC", L"", shown | label | SS_PATHELLIPSIS | SS_NOTIFY, win::filter_name);
    status_ = make(L"STATIC", L"", shown | SS_RIGHT | SS_NOPREFIX | SS_NOTIFY, win::status);
    bypass_ =
        make(L"BUTTON", wide(words::bypass), shown | WS_TABSTOP | BS_AUTOCHECKBOX, win::bypass);
    // The problems area: the headline, then read-only text the user can
    // select and copy (what plays and why, Cause and Fix, the note), which
    // scrolls past most_text, and the button that carries out the fix,
    // drawn as the default button without being one (Return still goes to
    // the host). Hidden with nothing to say.
    headline_ = make(L"STATIC", L"", label, win::problem_headline);
    message_ =
        make(L"EDIT", L"", WS_TABSTOP | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, win::message);
    name_for_screen_readers(message_, wide(words::status_details));
    problem_fix_ = make(L"BUTTON", L"", WS_TABSTOP | BS_DEFPUSHBUTTON, win::problem_fix);
    // The filter described, with the watch note (PLUG-76) at the end of the
    // same line, its whole text in its tooltip.
    description_ = make(L"STATIC", L"", label | SS_ENDELLIPSIS | SS_NOTIFY, win::description);
    watch_note_ = make(L"STATIC", L"", label | SS_ENDELLIPSIS | SS_NOTIFY, win::watch_note);
    colours_[watch_note_] = grey_;
    // The bar (decisions 22 and 24): "Show:" and a push-like radio button
    // for each workspace, of equal width, with room for the warning sign
    // Speakers carries while samples have gone over full scale. Each takes
    // Tab, as the window has no dialog loop for a group's arrow keys.
    show_label_ = make(L"STATIC", wide(words::show), shown | label, win::show_label);
    for (std::size_t i = 0; i < workspaces.size(); ++i)
        workspace_buttons_[i] = make(L"BUTTON", wide(workspace_name(workspaces[i], true)),
                                     shown | WS_TABSTOP | BS_RADIOBUTTON | BS_PUSHLIKE,
                                     win::workspace_first + static_cast<int>(i));
    // Speakers (PLUG-10): the summary with Clear Peaks at its end; a row for
    // each output in read-only text that does not wrap (selectable, and
    // scrolling past most_text); then a slot of fixed height that says what
    // the levels measure, or while samples have gone over full scale what
    // to do. A meter refresh sets only their text.
    output_summary_ = make(L"STATIC", L"", label | SS_ENDELLIPSIS | SS_NOTIFY, win::output_summary);
    clear_peaks_ =
        make(L"BUTTON", wide(words::clear_peaks), WS_TABSTOP | BS_PUSHBUTTON, win::clear_peaks);
    output_rows_ = make(L"EDIT", L"", WS_TABSTOP | ES_MULTILINE | ES_READONLY | ES_AUTOHSCROLL,
                        win::output_rows);
    name_for_screen_readers(output_rows_, L"Output levels");
    output_advice_ = make(L"STATIC", L"", label, win::output_advice);
    colours_[output_advice_] = grey_;
    // Details: which instance this is, Host and signal (rebuild_audio()
    // makes its rows), and the file, software and log lines, folded away,
    // with Copy Diagnostics and Show Log on their row.
    title_ = make(L"STATIC", L"", label | SS_ENDELLIPSIS, win::title);
    colours_[title_] = grey_;
    audio_heading_ = make(L"STATIC", wide(words::host_and_signal), label, win::audio_heading);
    reference_toggle_ = make(L"BUTTON", L"Show technical details", WS_TABSTOP | BS_AUTOCHECKBOX,
                             win::reference_toggle);
    diagnostics_ = make(L"BUTTON", wide(words::copy_diagnostics), WS_TABSTOP | BS_PUSHBUTTON,
                        win::diagnostics);
    log_ = make(L"BUTTON", L"Show Log in Explorer", WS_TABSTOP | BS_PUSHBUTTON, win::log);
    reference_ =
        make(L"EDIT", L"", WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
             win::reference);
    name_for_screen_readers(reference_, wide(words::technical_details));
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
    for (std::size_t i = 0; i < workspaces.size(); ++i)
        SendMessageW(workspace_buttons_[i], BM_SETCHECK,
                     workspaces[i] == workspace_ ? BST_CHECKED : BST_UNCHECKED, 0);

    // Tooltips, as the macOS window has them, from the shared window model
    // (PLUG-73). The width tips wrap at is set in scale_to(), for each DPI.
    tips_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr,
                            WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, CW_USEDEFAULT, CW_USEDEFAULT,
                            CW_USEDEFAULT, CW_USEDEFAULT, hwnd_, nullptr, own_module(), nullptr);
    if (tips_)
        SendMessageW(tips_, TTM_SETDELAYTIME, TTDT_AUTOPOP, MAKELPARAM(20000, 0));
    add_tip(bypass_, wide(bypass_help));
    add_tip(choose_, wide(choose_help(true))); // The split button's arrow opens the menu.
    add_tip(diagnostics_, wide(diagnostics_help));
    add_tip(clear_peaks_, wide(clear_peaks_help));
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
    // Set with what they show (show(), show_speakers()): the status word's
    // tip, the name's, the description's (the taps), the watch note's, the
    // levels' and the Speakers button's while samples are over full scale;
    // a tip with no text does not appear.
    for (HWND control :
         {status_, name_, description_, watch_note_, output_summary_, output_rows_, output_advice_})
        add_tip(control, L"");
    for (HWND button : workspace_buttons_)
        add_tip(button, L"");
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
        font(name_, heading_);
        font(status_, strong_);
        font(headline_, strong_);
        font(audio_heading_, strong_);
        for (HWND control : {choose_, bypass_, message_, problem_fix_, description_, show_label_,
                             output_summary_, clear_peaks_, reference_toggle_, diagnostics_, log_})
            font(control, body_);
        for (HWND button : workspace_buttons_)
            font(button, body_);
        // Speakers' rows in the text size (jrp's review of #675).
        font(output_rows_, body_);
        for (HWND control : {watch_note_, output_advice_, title_, mix_note_, reference_})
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
    // The symbol and the rows' columns at this DPI; the host's limit is
    // found again at this size (follow_size()).
    make_icon();
    if (speakers_shown_)
        set_rows_tabs(speakers_shown_->rows);
    available_ = 0;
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
// PLUG-102: the problem's text, Speakers' rows and Technical details each
// grow to their text up to most_text, then scroll; where a host keeps the
// window shorter (available_), they give up height, tallest first, down to
// least_text each, so everything stays in reach.
int Editor::arrange(bool place_controls, bool defer) {
    HDWP batch = place_controls && defer ? BeginDeferWindowPos(0) : nullptr;
    const bool batching = batch != nullptr;
    bool placing = false; // Only the last of the passes below moves anything.
    const auto put = [&](HWND control, int x, int y, int w, int h, bool shown = true) {
        if (!placing || !control)
            return;
        const UINT flags =
            SWP_NOZORDER | SWP_NOACTIVATE | (shown ? SWP_SHOWWINDOW : SWP_HIDEWINDOW);
        if (batch)
            batch = DeferWindowPos(batch, control, nullptr, x, y, std::max(w, 0), std::max(h, 0),
                                   flags);
        else if (!batching)
            SetWindowPos(control, nullptr, x, y, std::max(w, 0), std::max(h, 0), flags);
    };
    // A box's scroll bar only while its text is longer than it shows.
    const auto scroll_bar = [&](HWND box, bool wanted) {
        if (!placing || !box)
            return;
        const LONG_PTR style = GetWindowLongPtrW(box, GWL_STYLE);
        const LONG_PTR now = wanted ? (style | WS_VSCROLL) : (style & ~LONG_PTR{WS_VSCROLL});
        if (now == style)
            return;
        SetWindowLongPtrW(box, GWL_STYLE, now);
        SetWindowPos(box, nullptr, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_FRAMECHANGED);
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
    const auto dpi = static_cast<UINT>(px(96));
    const int bar_wide = GetSystemMetricsForDpi(SM_CXVSCROLL, dpi);
    const bool on_speakers = workspace_ == Workspace::speakers;

    // What each part needs. The problems area: the symbol, the words and
    // the widest fix, inside the box's border.
    const auto top = top_message(c);
    const int inset = px(padding), symbol = px(icon);
    const int fix_wide =
        std::max(button_wide(wide(words::copy_diagnostics)), button_wide(wide(words::choose_file)));
    const int words_left = left + 1 + inset + symbol + px(8);
    const int words_wide = full - 2 - 2 * inset - symbol - px(8) - fix_wide - px(8);
    const std::wstring headline = top ? crlf(wide(top->headline)) : std::wstring();
    const std::wstring explanation = top ? message_text(*top) : std::wstring();
    const int headline_h = top ? std::max(line, wrapped_height(strong_, headline, words_wide)) : 0;
    const int explanation_needs =
        explanation.empty() ? 0 : wrapped_height(body_, explanation, words_wide - px(4)) + px(4);
    // Speakers' rows, one line each (they do not wrap), and the slot under
    // them: the height of the longer of its two texts.
    const auto speakers = speakers_view();
    const int rows_needs =
        static_cast<int>(text_lines(speaker_rows_text(speakers.rows))) * line + px(4);
    const int slot = std::max(wrapped_height(small_, wide(meter_note()), full),
                              wrapped_height(small_, L"\u26A0 " + wide(clip_note()), full));
    // Technical details, when shown.
    const bool details_shown = !on_speakers && reference_shown_;
    const int details_needs =
        details_shown ? wrapped_height(small_, details_text(), full - px(4) - bar_wide) + px(4) : 0;
    // The heights the three take: their text's up to most_text.
    const auto at_most = [&](int needs) {
        return static_cast<int>(std::lround(message_height(needs, px(most_text))));
    };
    int explanation_h = at_most(explanation_needs);
    int rows_h = on_speakers && !speakers.rows.empty() ? at_most(rows_needs) : 0;
    int details_h = at_most(details_needs);

    const auto lay = [&] {
        separators_.clear();
        dot_ = box_ = icon_rect_ = RECT{};
        int y = px(14);

        // The top line: Choose Filter, the filter's name, the status's dot
        // and word, and Bypass at the end.
        const int top_line = std::max(button, heading_line);
        const int choose_wide = button_wide(wide(words::choose_filter)) + px(16);
        put(choose_, left, y + (top_line - button) / 2, choose_wide, button);
        const bool bypassable = parameter(bypass_id) != nullptr;
        const int bypass_wide = check_wide(wide(words::bypass));
        const int bypass_left = left + full - bypass_wide;
        put(bypass_, bypass_left, y + (top_line - px(check_height)) / 2, bypass_wide,
            px(check_height), bypassable);
        const std::wstring status = wide(c.status_name);
        const int status_wide = extent(strong_, status).cx + px(2);
        const int status_left = (bypassable ? bypass_left - px(14) : left + full) - status_wide;
        put(status_, status_left, y + (top_line - line) / 2, status_wide, line);
        const int dot_size = px(dot);
        const int dot_top = y + (top_line - dot_size) / 2;
        if (c.symbol != StatusSymbol::none)
            dot_ = RECT{status_left - dot_size - px(5), dot_top, status_left - px(5),
                        dot_top + dot_size};
        const int name_left = left + choose_wide + px(10);
        put(name_, name_left, y + (top_line - heading_line) / 2,
            std::max(status_left - dot_size - px(16) - name_left, 0), heading_line);
        y += top_line + px(8);

        // The problems area, hidden with nothing to say.
        if (top) {
            const int box_top = y;
            const int inside = y + 1 + inset;
            icon_rect_ = RECT{left + 1 + inset, inside, left + 1 + inset + symbol, inside + symbol};
            put(headline_, words_left, inside, words_wide, headline_h);
            int words_end = inside + headline_h;
            if (explanation_h > 0) {
                scroll_bar(message_, explanation_needs > explanation_h);
                put(message_, words_left, words_end + px(4), words_wide, explanation_h);
                words_end += px(4) + explanation_h;
            } else {
                put(message_, 0, 0, 0, 0, false);
            }
            const bool fixable = top->action != WindowAction::none;
            put(problem_fix_, left + full - 1 - inset - fix_wide, inside, fix_wide, button,
                fixable);
            const int bottom =
                std::max({words_end, inside + symbol, fixable ? inside + button : 0}) + inset + 1;
            box_ = RECT{left, box_top, left + full, bottom};
            y = bottom + px(10);
        } else {
            for (HWND control : {headline_, message_, problem_fix_})
                put(control, 0, 0, 0, 0, false);
        }

        // The filter described, and the watch note at the end of its line.
        const std::wstring description = wide(filter_description(c));
        const std::wstring watched = watch_note_text();
        if (!description.empty() || !watched.empty()) {
            const int watch_needs = watched.empty() ? 0 : extent(small_, watched).cx + px(2);
            const int keep = watched.empty() ? 0 : std::min(watch_needs, full / 3) + px(10);
            const int description_wide =
                std::min(extent(body_, description).cx + px(2), full - keep);
            const int watch_wide =
                watched.empty() ? 0 : std::min(watch_needs, full - description_wide - px(10));
            put(description_, left, y, description_wide, line, !description.empty());
            put(watch_note_, left + full - watch_wide, y + line - small_line, watch_wide,
                small_line, !watched.empty());
            y += line + px(10);
        } else {
            put(description_, 0, 0, 0, 0, false);
            put(watch_note_, 0, 0, 0, 0, false);
        }

        // The bar, centred: "Show:" and the workspaces' buttons, each as
        // wide as the widest with the warning sign.
        {
            const std::wstring show = wide(words::show);
            const int show_wide = extent(body_, show).cx + px(2);
            int segment = 0;
            for (const auto workspace : workspaces)
                for (const bool named : {true, false})
                    segment = std::max(
                        segment,
                        extent(body_, L"\u26A0 " + wide(workspace_name(workspace, named))).cx);
            segment += px(24);
            const int bar =
                show_wide + px(8) + segment * static_cast<int>(workspace_buttons_.size());
            int x = left + (full - bar) / 2;
            put(show_label_, x, y + (button - line) / 2, show_wide, line);
            x += show_wide + px(8);
            for (HWND b : workspace_buttons_) {
                put(b, x, y, segment, button);
                x += segment;
            }
            y += button + px(12);
        }

        // Speakers.
        {
            const int reset_wide = button_wide(wide(words::clear_peaks));
            put(output_summary_, left, y + (button - line) / 2, full - reset_wide - px(8), line,
                on_speakers);
            put(clear_peaks_, left + full - reset_wide, y, reset_wide, button, on_speakers);
            if (on_speakers)
                y += button + px(6);
            if (rows_h > 0) {
                scroll_bar(output_rows_, rows_needs > rows_h);
                put(output_rows_, left, y, full, rows_h);
                y += rows_h + px(8);
            } else {
                put(output_rows_, 0, 0, 0, 0, false);
            }
            put(output_advice_, left, y, full, slot, on_speakers);
            if (on_speakers)
                y += slot;
        }

        // Details: which instance this is, Host and signal, and Technical
        // details.
        {
            const bool d = !on_speakers;
            put(title_, left, y, full, small_line, d);
            if (d)
                y += small_line + px(8);
            put(audio_heading_, left, y, full, line, d);
            if (d)
                y += line + px(4);
            const int facts = px(fact_label);
            for (std::size_t i = 0; i < audio_.size(); ++i) {
                const auto& row = audio_[i];
                if (!d || i >= c.audio.size()) {
                    for (HWND control : {row.label, row.value, row.note})
                        put(control, 0, 0, 0, 0, false);
                    continue;
                }
                const auto& fact = c.audio[i];
                const int value_left = left + facts + gap, value_wide = full - facts - gap;
                const int value = std::min(extent(body_, wide(fact.value)).cx + px(2), value_wide);
                const std::wstring note_text = window_text(row.note);
                const int note_left = value_left + value + px(6);
                const int note_wide = std::max(left + full - note_left, 0);
                const int note_h = wrapped_height(body_, note_text, note_wide);
                put(row.label, left, y, facts, line);
                put(row.value, value_left, y, value, line);
                put(row.note, note_left, y, note_wide, note_h, note_h > 0);
                y += std::max(line, note_h) + px(3);
            }
            if (d)
                y += px(9);
            const int log_wide = button_wide(L"Show Log in Explorer");
            const int copy_wide = button_wide(wide(words::copy_diagnostics));
            const std::wstring toggle = L"Show technical details";
            put(reference_toggle_, left, y + (button - px(check_height)) / 2, check_wide(toggle),
                px(check_height), d);
            put(diagnostics_, left + full - log_wide - px(12) - copy_wide, y, copy_wide, button, d);
            put(log_, left + full - log_wide, y, log_wide, button, d);
            if (d)
                y += button + px(8);
            put(reference_, left, y, full, details_h, details_shown);
            if (details_shown)
                y += details_h;
        }
        y += px(12);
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
                put(s.value, content_left + menu + px(12), y + (button - line) / 2, note_wide,
                    note_h);
                y += std::max(button, (button - line) / 2 + note_h) + px(12);
                continue;
            }
            // PLUG-50: Gain mode's list leads the Gain row.
            const Setting* mode = i + 1 == gain_mode_ ? &settings_[gain_mode_] : nullptr;
            const int lead = mode ? menu_wide(*mode) + px(8) : 0;
            const int row_h = std::max({px(trackbar_height), px(box_height), mode ? button : 0});
            const int track = content_wide - lead - px(value_box) - px(unit_width) - px(16);
            const int track_left = content_left + lead;
            put(s.label, left, y + (row_h - line) / 2, form, line);
            if (mode) {
                put(mode->label, 0, 0, 0, 0, false);
                put(mode->control, content_left, y + (row_h - button) / 2, lead - px(8),
                    button + line * static_cast<int>(mode->choices.size() + 1));
            }
            put(s.control, track_left, y + (row_h - px(trackbar_height)) / 2, track,
                px(trackbar_height));
            put(s.value, track_left + track + px(8), y + (row_h - px(box_height)) / 2,
                px(value_box), px(box_height));
            put(s.unit_label, track_left + track + px(8) + px(value_box) + px(8),
                y + (row_h - line) / 2, px(unit_width), line);
            y += row_h;
            if (mode) {
                // What the box cannot say in Estimated or Clip-safe, none
                // while the mode is pending: from the content and the
                // parameter, so the size asked for before the controls exist
                // has it.
                const int h = wrapped_height(small_, gain_note_shown(), content_wide);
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
        return y; // 12 under the last setting, as on macOS.
    };

    int height = lay();
    if (available_ > 0 && height <= available_)
        available_ = 0; // It fits whole: the host's limit no longer applies.
    if (available_ > 0 && height > available_) {
        // The most room first from the tallest part, none below least_text.
        const int least = px(least_text);
        int excess = height - available_;
        std::array<int*, 3> parts{&explanation_h, &rows_h, &details_h};
        while (excess > 0) {
            int* tallest = nullptr;
            for (int* part : parts)
                if (*part > least && (!tallest || *part > *tallest))
                    tallest = part;
            if (!tallest)
                break;
            const int give = std::min(excess, *tallest - least);
            *tallest -= give;
            excess -= give;
        }
    }
    placing = place_controls;
    height = lay();
    // A failed DeferWindowPos discards every queued move. Repeat the layout
    // with immediate positioning so every child still gets its intended bounds.
    if (batching && (!batch || !EndDeferWindowPos(batch)))
        return arrange(true, false);
    if (place_controls && hwnd_)
        SetWindowPos(hwnd_, nullptr, 0, 0, px(width), height,
                     SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    return height;
}

// Asks the host for the window's own size when it differs from the last
// size the host gave. PLUG-102: a host that refuses a taller window keeps
// it to the height it has (available_), the long parts scrolling, until
// the content fits it again or the host gives more room (onSize()).
void Editor::follow_size() {
    if (!hwnd_)
        return;
    RECT own;
    GetWindowRect(hwnd_, &own);
    ViewRect wanted(0, 0, own.right - own.left, own.bottom - own.top);
    if (wanted.getWidth() == rect.getWidth() && wanted.getHeight() == rect.getHeight())
        return;
    if (!plugFrame) {
        rect = wanted;
        return;
    }
    if (plugFrame->resizeView(this, &wanted) != kResultTrue &&
        wanted.getHeight() > rect.getHeight() && rect.getHeight() > 0) {
        available_ = rect.getHeight();
        arrange(true);
        InvalidateRect(hwnd_, nullptr, TRUE);
    }
}

// The host's size for the view: one shorter than the window keeps the
// window to it; one taller than a kept height gives the window that room.
tresult PLUGIN_API Editor::onSize(ViewRect* size) try {
    const tresult result = EditorView::onSize(size);
    if (!size || !hwnd_)
        return result;
    RECT own;
    GetWindowRect(hwnd_, &own);
    const int height = size->getHeight();
    if (height > 0 && height < own.bottom - own.top)
        available_ = height; // Kept shorter than asked.
    else if (available_ > 0 && height > available_)
        available_ = height; // More room: the window takes it.
    else
        return result;
    arrange(true);
    InvalidateRect(hwnd_, nullptr, TRUE);
    return result;
} catch (...) { // ROBUST-21: out of memory laying the window out.
    return kInternalError;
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
    // attach starts disabled (forget_controls).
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

// EDGE-23: the Processing time lines in Technical details, which the meter
// reader changes at most every 2 seconds. Remembered as shown (shown_time_),
// not as read: while the reader has text selected there they wait, as a new
// text would drop the selection, and are tried again at the next refresh.
// Otherwise the details stay at the line the reader scrolled to. PLUG-102:
// never laid out from here, so a refresh never resizes the window (decision
// 25): lines that need more room scroll in the height the details have,
// and take it at the next layout (a report, or opening them).
void Editor::show_time(const std::vector<HostReference>& lines) {
    if (lines == shown_time_ || selecting(reference_))
        return;
    shown_time_ = lines;
    const auto first = SendMessageW(reference_, EM_GETFIRSTVISIBLELINE, 0, 0);
    set_text(reference_, details_text());
    if (first > 0)
        SendMessageW(reference_, EM_LINESCROLL, 0, first);
}

// Whether the reader is selecting text in `box`: a selection it keeps once
// the focus has gone elsewhere is hidden and counts as none, so what was
// held back for it is shown at the next refresh.
bool Editor::selecting(HWND box) const {
    if (GetFocus() != box)
        return false;
    DWORD from = 0, to = 0;
    SendMessageW(box, EM_GETSEL, reinterpret_cast<WPARAM>(&from), reinterpret_cast<LPARAM>(&to));
    return from != to;
}

// PLUG-10, PLUG-102: Speakers' levels from the meters as they are now, read
// at every refresh since they change while audio plays. Speakers is asked
// even when the readings are unchanged, as show_time() is, so figures and
// rows held back while text was selected are shown once it is not, even
// if playback has stopped; each changes nothing when what it shows is
// current.
void Editor::show_meters() {
    if (!hwnd_)
        return;
    const auto c = meter_reader_.read(controller ? owner().meters() : std::nullopt);
    show_time(c.processing_time);
    meters_ = c;
    show_speakers();
}

// PLUG-102: Speakers from the report's outputs and the meters
// (speakers_content()). The rows are laid out again, and the window
// resized, only when the outputs themselves change (a new report, or the
// host starting or stopping the plug-in); otherwise only the words change,
// and not the rows' while the reader has some of them selected.
void Editor::show_speakers() {
    if (!hwnd_)
        return;
    const auto meters = meter_content();
    const auto s = speakers_content(content_, meters);
    if (speakers_shown_ && *speakers_shown_ == s)
        return;
    const bool laid_out = speakers_shown_ && same_outputs(*speakers_shown_, s);
    // Not when the window opens on it: only as it happens.
    const bool newly_over = s.over && speakers_shown_ && !speakers_shown_->over;
    // Rows held back while selected are remembered as not shown, so they
    // are shown at the first refresh after.
    auto shown = s;
    if (!laid_out || !selecting(output_rows_)) {
        if (!laid_out)
            set_rows_tabs(s.rows);
        // Where the reader scrolled to stays.
        const auto first = SendMessageW(output_rows_, EM_GETFIRSTVISIBLELINE, 0, 0);
        set_text(output_rows_, speaker_rows_text(s.rows));
        if (laid_out && first > 0)
            SendMessageW(output_rows_, EM_LINESCROLL, 0, first);
    } else {
        shown.rows = speakers_shown_->rows;
    }
    // Samples over full scale: a warning sign before the summary, which
    // says how many in words too; the slot says what to do; and the bar's
    // Speakers carries the sign, seen from Details too.
    set_text(output_summary_, (s.over ? L"\u26A0 " : L"") + wide(s.summary));
    if (s.over)
        colours_[output_summary_] = warning_colour;
    else
        colours_.erase(output_summary_);
    set_tip(output_summary_, wide(meters.help));
    set_tip(output_rows_, wide(meters.help));
    if (!speakers_shown_ || speakers_shown_->over != s.over) {
        // Short; the whole advice is its tooltip.
        set_text(output_advice_, s.over ? L"\u26A0 " + wide(clip_note()) : wide(meter_note()));
        set_tip(output_advice_, wide(s.over ? clip_advice() : meter_help()));
        colours_[output_advice_] = s.over ? warning_colour : grey_;
        InvalidateRect(output_advice_, nullptr, TRUE);
    }
    // The bar's button: Outputs while no output has a speaker's name, with
    // the warning sign while samples are over full scale. Its width allows
    // for every name, so nothing moves.
    const auto at = static_cast<std::size_t>(std::ranges::find(workspaces, Workspace::speakers) -
                                             workspaces.begin());
    const std::wstring name = wide(workspace_name(Workspace::speakers, speakers_named(s.rows)));
    set_text(workspace_buttons_[at], s.over ? L"\u26A0 " + name : name);
    set_tip(workspace_buttons_[at],
            s.over ? L"Samples went over full scale: " + name + L" says what to do." : L"");
    EnableWindow(clear_peaks_, meters.available);
    speakers_shown_ = std::move(shown);
    if (!laid_out && !arrange_held_) {
        arrange(true);
        follow_size();
    }
    InvalidateRect(output_summary_, nullptr, TRUE);
    // Said once as it happens, as a new problem is.
    if (newly_over)
        announce(output_summary_);
}

// Speakers' columns: the name, the speaker (where any output has one),
// then the level, each as wide as its widest words. An edit box takes tab
// stops in quarters of its font's average character width.
void Editor::set_rows_tabs(const std::vector<SpeakerRow>& rows) {
    if (!output_rows_ || !measure_)
        return;
    const std::size_t listed = std::min(rows.size(), meter_rows);
    const auto widest = [&](std::string SpeakerRow::* part) {
        int wide_most = 0;
        for (const auto& r : std::span(rows).first(listed))
            wide_most = std::max(wide_most, extent(body_, wide(r.*part)).cx);
        return wide_most > 0 ? wide_most + px(12) : 0;
    };
    const int name_column = widest(&SpeakerRow::name);
    const int speaker_column = speakers_named(rows) ? widest(&SpeakerRow::speaker) : 0;
    TEXTMETRICW metrics{};
    const auto old = SelectObject(measure_, body_);
    GetTextMetricsW(measure_, &metrics);
    SelectObject(measure_, old);
    const int average = std::max<int>(metrics.tmAveCharWidth, 1);
    std::array<int, 2> stops{(name_column * 4 + average - 1) / average,
                             ((name_column + speaker_column) * 4 + average - 1) / average};
    SendMessageW(output_rows_, EM_SETTABSTOPS, speaker_column > 0 ? 2 : 1,
                 reinterpret_cast<LPARAM>(speaker_column > 0 ? stops.data() : stops.data() + 1));
}

void Editor::show(const WindowContent& c) {
    const bool opened = !shown_; // What a window opens with is not announced.
    content_ = c;
    shown_ = c;
    // One layout for all the parts a new report changes.
    arrange_held_ = true;
    set_text(title_, wide(c.title));
    set_text(status_, wide(c.status_name));
    set_tip(status_, wide(c.status_help)); // PLUG-52: what the status word means.
    set_tip(bypass_, wide(c.bypass_help)); // DIAG-17: what bypass plays now.
    if (c.bypass_help != shown_bypass_help_) {
        describe_for_screen_readers(bypass_, wide(c.bypass_help)); // DIAG-30: and read aloud.
        shown_bypass_help_ = c.bypass_help;
    }
    // PLUG-73: the colour is the dot's; the word stays in the window's text
    // colour, which reads at any tone, as on macOS.
    status_coloured_ = c.tone != StatusTone::plain;
    status_colour_ = tone_colour(c.tone);
    set_text(name_, wide(c.filter_name));
    set_tip(name_, wide(c.filter_name)); // PLUG-73: all of a long name, as on macOS.
    // The filter in one line, its taps in the tooltip, as on macOS.
    set_text(description_, wide(filter_description(c)));
    set_tip(description_, wide(c.filter_taps));
    const std::wstring watched = watch_note_text();
    set_text(watch_note_, watched);
    set_tip(watch_note_, watched);
    show_message(top_message(c), !opened);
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
    set_text(reference_, details_text());
    rebuild_audio(c.audio);
    show_speakers(); // The outputs, from the report.
    read_settings(); // The Latency row's note uses the rate.
    arrange_held_ = false;
    arrange(true);
    InvalidateRect(hwnd_, nullptr, TRUE);
    follow_size();
}

// PLUG-102: the problems area, from the report alone (top_message()), set
// only when the message changes, so a selection in its text and the fix
// button's "Copied" stay while the window refreshes. The layout follows
// in show().
void Editor::show_message(const std::optional<TopMessage>& m, bool announce_it) {
    if (message_shown_ == m)
        return;
    const auto before = message_shown_;
    message_shown_ = m;
    if (!m)
        return;
    const std::wstring headline = crlf(wide(m->headline));
    set_text(headline_, headline);
    // Screen readers say which kind it is, as the symbol's shape and
    // colour do.
    name_for_screen_readers(headline_, std::wstring(kind_word(m->kind)) + L": " + headline);
    set_text(message_, message_text(*m));
    if (!before || before->action != m->action) {
        fix_action_ = m->action;
        set_text(problem_fix_, fix_title(m->action));
        if (copied_ == problem_fix_)
            copied_ = nullptr;
    }
    make_icon();
    make_tint();
    // A new problem while the window is open is said once, as it is shown;
    // a notice, or the same problem again, is not.
    const bool problem = m->kind != TopKind::notice;
    const bool same = before && before->kind == m->kind && before->headline == m->headline;
    if (problem && !same && announce_it)
        announce(headline_);
}

// The bar: shows `workspace`, remembered for the next window.
void Editor::select_workspace(Workspace workspace) {
    workspace_ = workspace;
    chosen_workspace() = workspace;
    for (std::size_t i = 0; i < workspaces.size(); ++i)
        SendMessageW(workspace_buttons_[i], BM_SETCHECK,
                     workspaces[i] == workspace ? BST_CHECKED : BST_UNCHECKED, 0);
    arrange(true);
    InvalidateRect(hwnd_, nullptr, TRUE);
    follow_size();
}

// PLUG-102: the problems area's symbol, the system's own error, warning or
// information icon at the window's DPI.
void Editor::make_icon() {
    const int size = px(icon);
    const TopKind kind = message_shown_ ? message_shown_->kind : TopKind::notice;
    if (problem_icon_ && kind == icon_kind_ && size == icon_size_)
        return;
    if (problem_icon_)
        DestroyIcon(problem_icon_);
    problem_icon_ = nullptr;
    const wchar_t* name = kind == TopKind::failure   ? IDI_ERROR
                          : kind == TopKind::warning ? IDI_WARNING
                                                     : IDI_INFORMATION;
    if (FAILED(LoadIconWithScaleDown(nullptr, name, size, size, &problem_icon_)))
        problem_icon_ = nullptr;
    icon_kind_ = kind;
    icon_size_ = size;
}

// PLUG-102: Narrator and NVDA read `control`'s text at once, as VoiceOver
// does an announcement: a UI Automation live region, assertive.
void Editor::announce(HWND control) {
    if (!control)
        return;
    if (auto* service = accessibility_service()) {
        VARIANT assertive;
        VariantInit(&assertive);
        assertive.vt = VT_I4;
        assertive.lVal = 2; // LiveSetting's Assertive.
        if (SUCCEEDED(service->SetHwndProp(control, client_object, self_child,
                                           LiveSetting_Property_GUID, assertive)) &&
            std::ranges::find(named_, control) == named_.end())
            named_.push_back(control);
    }
    NotifyWinEvent(EVENT_OBJECT_LIVEREGIONCHANGED, control, OBJID_CLIENT, CHILDID_SELF);
}

// The status dot's colour.
COLORREF Editor::tone_colour(StatusTone tone) const {
    switch (tone) {
    case StatusTone::positive:
        return positive_colour;
    case StatusTone::failure:
        return failure_colour;
    case StatusTone::warning:
        return warning_colour;
    case StatusTone::plain:
        return grey_;
    }
    return grey_;
}

// The problems area's tint: its kind's colour over the window's, faintly.
void Editor::make_tint() {
    if (tint_)
        DeleteObject(tint_);
    const TopKind kind = message_shown_ ? message_shown_->kind : TopKind::notice;
    tint_colour_ = blend(kind_colour(kind), GetSysColor(COLOR_WINDOW), 0.08);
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
        const DWORD style = SS_LEFT | SS_NOPREFIX | SS_NOTIFY; // arrange() shows them in Details.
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
        // A problem's note in orange after a warning sign, so the words say
        // it too; another note in the secondary colour.
        set_text(audio_[i].note,
                 fact.note.empty() ? L"" : (fact.problem ? L"\u26A0 " : L"") + wide(fact.note));
        colours_[audio_[i].note] = fact.problem ? warning_colour : grey_;
    }
}

double Editor::plain(const Setting& s) {
    Parameter* p = parameter(s.tag);
    return p ? p->toPlain(controller->getParamNormalized(s.tag)) : NAN;
}

// PLUG-50: the note under the Gain row, only while the report is for the
// mode the parameter has (gain_display()); read_settings() shows it and
// arrange() makes room for it.
std::wstring Editor::gain_note_shown() {
    const double choice = gain_mode_ != SIZE_MAX ? plain(settings_[gain_mode_]) : NAN;
    return gain_display(choice, content_.reported_gain_mode) == GainDisplay::automatic
               ? wide(content_.gain_note)
               : L"";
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
    const double choice = gain_mode_ != SIZE_MAX ? plain(settings_[gain_mode_]) : NAN;
    const auto display = gain_display(choice, content_.reported_gain_mode);
    const bool automatic = display != GainDisplay::manual;
    const bool pending = display == GainDisplay::pending;
    bool note_changed = false;
    for (std::size_t i = 0; i < settings_.size(); ++i) {
        Setting& s = settings_[i];
        const double value = i == gain_mode_ ? choice : plain(s);
        if (std::isnan(value) || !s.control)
            continue;
        if (i + 1 == gain_mode_) {
            EnableWindow(s.control, !automatic);
            // A disabled edit dims the number. Read-only keeps the system
            // text colour (WM_CTLCOLORSTATIC), including in high contrast.
            if (((GetWindowLongPtrW(s.value, GWL_STYLE) & ES_READONLY) != 0) != automatic)
                SendMessageW(s.value, EM_SETREADONLY, automatic, 0);
            EnableWindow(s.value, !automatic || pending || !content_.gain_played.empty());
            set_tip(s.value, wide(pending     ? pending_gain_help
                                  : automatic ? automatic_gain_help
                                              : value_box_help));
            if (automatic) {
                edits_.hold(i);
                const std::string& played = content_.gain_played;
                // The number, not the box's text, which strtod would read in
                // the host's locale (PLUG-55).
                if (!pending && content_.gain_played_db)
                    SendMessageW(s.control, TBM_SETPOS, TRUE,
                                 position(s, *content_.gain_played_db));
                setting_text_ = true;
                set_text(s.value, pending ? L"…" : wide(played));
                setting_text_ = false;
                // Or, with no figure, what the mode cannot say (PLUG-50), as
                // the macOS window has it.
                value_for_screen_readers(s, pending ? pending_gain_help
                                            : played.empty()
                                                ? content_.gain_note
                                                : spoken_setting(played, utf8(s.unit)));
                continue;
            }
        }
        if (s.list) {
            const auto index = static_cast<LRESULT>(std::lround(value));
            if (SendMessageW(s.control, CB_GETCURSEL, 0, 0) != index)
                SendMessageW(s.control, CB_SETCURSEL, static_cast<WPARAM>(index), 0);
            // PLUG-50: under the Gain row, what its box cannot say; beside
            // Latency, the time it adds. arrange() sizes both to their text.
            const std::wstring note =
                i == gain_mode_
                    ? gain_note_shown()
                    : wide(latency_choice_note(index, content_.sample_rate, content_.latency_waits,
                                               content_.latency_next_start));
            if (window_text(s.value) != note) {
                SetWindowTextW(s.value, note.c_str());
                note_changed = true;
            }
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
    // A note the host's change of mode or Latency showed, hid or rewrapped
    // (the report may not have changed): the rows move to fit it, as the
    // macOS window's stack does. show() lays out once after it instead.
    if (note_changed && hwnd_ && !arrange_held_) {
        arrange(true);
        follow_size();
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
            owner().edit_from_window(bypass_id, on ? 1.0 : 0.0);
            controller->endEdit(bypass_id);
        }
        refresh();
        break;
    case win::choose:
        choose_filter(); // May release this view: nothing after it.
        break;
    case win::problem_fix: // PLUG-102: the problem's fix.
        if (fix_action_ == WindowAction::copy_diagnostics)
            copy_diagnostics(problem_fix_);
        else if (fix_action_ == WindowAction::choose_filter)
            choose_filter(); // May release this view: nothing after it.
        break;
    case win::reference_toggle:
        reference_shown_ = SendMessageW(reference_toggle_, BM_GETCHECK, 0, 0) == BST_CHECKED;
        arrange(true);
        InvalidateRect(hwnd_, nullptr, TRUE);
        follow_size();
        break;
    case win::diagnostics:
        copy_diagnostics(diagnostics_);
        break;
    case win::clear_peaks:
        if (controller)
            owner().reset_meters();
        show_meters();
        break;
    case win::log:
        show_log();
        break;
    default:
        // PLUG-102: the bar's buttons.
        if (id >= win::workspace_first &&
            id < win::workspace_first + static_cast<int>(workspaces.size()) && control) {
            select_workspace(workspaces[static_cast<std::size_t>(id - win::workspace_first)]);
            break;
        }
        // A label that takes the mouse only for its tooltip (SS_NOTIFY,
        // PLUG-73: the name, the description, the Audio rows) still ends
        // typing in a box, as a click beside the controls does and did
        // before it took the mouse. A click on the status word does
        // nothing, as before. ROBUST-12: so does a command sent with no
        // control.
        if (control && control != status_)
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
    // A list can have any extension. Keep all files available by default.
    constexpr COMDLG_FILTERSPEC types[] = {
        {L"All files", L"*.*"},
        {L"Configurations and lists", L"*.cfg;*.txt"},
        {L"Impulse responses", L"*.wav;*.wave;*.aif;*.aiff;*.caf;*.w64;*.rf64"},
        {L"Convolver presets", L"*.vstpreset"}};
    dialog->SetFileTypes(static_cast<UINT>(std::size(types)), types);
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

// Copy Diagnostics, from its own button or the problem's fix (`pressed`).
void Editor::copy_diagnostics(HWND pressed) {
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
    // The button pressed says so for two seconds.
    if (copied_ && copied_ != pressed)
        set_text(copied_,
                 copied_ == problem_fix_ ? fix_title(fix_action_) : wide(words::copy_diagnostics));
    copied_ = pressed;
    set_text(pressed, wide(success ? words::copied : words::copy_failed));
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
